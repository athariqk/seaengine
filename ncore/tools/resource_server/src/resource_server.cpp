// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: resource_server.cpp

#include "resource_server.h"

#include <algorithm>
#include <chrono>
#include <format>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include <ncore/utils/config.h>
#include <ncore/utils/log.h>
#include <ncore_tools/filesystem/path.h>
#include <ncore_tools/resources/compiler_registry.h>

#include "resource_worker.h"

namespace nc {

namespace {

double now_seconds()
{
    using clock             = std::chrono::steady_clock;
    static const auto start = clock::now();
    return std::chrono::duration<double>( clock::now() - start ).count();
}

bool has_extension( const std::filesystem::path& p_path, StringView p_extension )
{
    const std::string extension = p_path.extension().string();
    if (extension.empty())
        return false;
    return str::to_lower_copy( extension ) == p_extension;
}

bool is_sidecar( const std::filesystem::path& p_path )
{
    return has_extension( p_path, ".descriptor" );
}

std::filesystem::path without_sidecar( const std::filesystem::path& p_path )
{
    std::filesystem::path source = p_path;
    source.replace_extension();
    return source;
}

std::filesystem::path source_path_from_key( const std::filesystem::path& p_source_root, const String& p_key )
{
    if (p_source_root.empty() || p_key.empty())
        return {};

    const std::filesystem::path relative( std::string( p_key.c_str(), p_key.size() ) );
    return tools::normalize_absolute( ( p_source_root / relative ).lexically_normal() );
}

bool is_under( const std::filesystem::path& p_path, const std::filesystem::path& p_root )
{
    if (p_path.empty() || p_root.empty())
        return false;

    const auto relative = tools::normalize_absolute( p_path ).lexically_relative( tools::normalize_absolute( p_root ) );
    if (relative.empty() || relative.is_absolute())
        return false;

    const auto first = relative.begin();
    return first != relative.end() && *first != ".." && *first != ".";
}

String compute_file_fingerprint( const std::filesystem::path& p_file )
{
    if (p_file.empty())
        return {};

    std::error_code ec;
    const auto size = std::filesystem::file_size( p_file, ec );
    if (ec)
        return {};

    const auto mtime = std::filesystem::last_write_time( p_file, ec );
    if (ec)
        return {};

    return String( std::format( "{}:{}", size, static_cast<int64_t>( mtime.time_since_epoch().count() ) ).c_str() );
}

} // namespace

ResourceServer::ResourceServer() = default;

ResourceServer::~ResourceServer() {}

Error ResourceServer::init( const Ref<ConfigFile>& p_cfg_file )
{
    p_cfg_file->read( _settings );

    if (_settings.source_root.empty() || _settings.output_root.empty() || _settings.compiler_path.empty()) {
        NC_LOG_ERROR_C( log::IO, "root, outdir and compiler must be provided" );
        return Error::ERR_INVALID_PARAMETER;
    }

    std::error_code ec;

    _source_root = std::filesystem::weakly_canonical( _settings.source_root, ec );
    if (ec) {
        ec.clear();
        _source_root = tools::normalize_absolute( _settings.source_root );
    }

    if (!std::filesystem::is_directory( _source_root, ec )) {
        NC_LOG_ERROR_C( log::IO, "source root '{}' is not a directory", _source_root.string() );
        return Error::ERR_FILE_NOT_FOUND;
    }

    _output_root = std::filesystem::weakly_canonical( _settings.output_root, ec );
    if (ec) {
        ec.clear();
        _output_root = tools::normalize_absolute( _output_root );
    }

    std::filesystem::create_directories( _output_root, ec );
    if (ec) {
        NC_LOG_ERROR_C( log::IO, "failed to create output root '{}': {}", _output_root.string(), ec.message() );
        return Error::ERR_FILE_CANT_WRITE;
    }

    _compiler_path = std::filesystem::weakly_canonical( _settings.compiler_path, ec );
    if (ec) {
        ec.clear();
        _compiler_path = tools::normalize_absolute( _compiler_path );
    }

    if (!std::filesystem::is_regular_file( _compiler_path, ec )) {
        NC_LOG_ERROR_C( log::IO, "compiler '{}' not found", _compiler_path.string() );
        return Error::ERR_FILE_NOT_FOUND;
    }

    _settings.workers          = std::clamp( _settings.workers, 1, 16 );
    _settings.debounce_seconds = std::max( _settings.debounce_seconds, 0.0 );

    const String db_setting =
        _settings.db_path.empty() ? p_cfg_file->get_string( "user_dir", "./.temp/" ) : _settings.db_path;
    _db_path = std::filesystem::weakly_canonical( db_setting.c_str(), ec );
    if (ec) {
        ec.clear();
        _db_path = tools::normalize_absolute( db_setting.c_str() );
    }
    if (_settings.db_path.empty())
        _db_path /= "asset_cache.db";

    if (auto err = _database.open( _db_path ); NC_FAILED( err ))
        return err;

    _compiler_fingerprint = compute_file_fingerprint( _compiler_path );

    String stored_schema;
    const bool schema_changed = !_database.get_meta( "schema_version", stored_schema ) ||
                                stored_schema != String( tools::ResourceCompileDatabase::SCHEMA_VERSION );

    String stored_fingerprint;
    const bool fingerprint_changed =
        !_compiler_fingerprint.empty() && ( !_database.get_meta( "compiler_fingerprint", stored_fingerprint ) ||
                                            stored_fingerprint != _compiler_fingerprint );

    if (schema_changed || fingerprint_changed) {
        const int cleared = _database.record_count();
        _database.clear_records();

        if (!_compiler_fingerprint.empty())
            _database.set_meta( "compiler_fingerprint", _compiler_fingerprint );

        NC_LOG_INFO_C(
            log::IO, "compilation cache invalidated ({} record(s), {}); rebuilding on demand", cleared,
            schema_changed ? "schema changed" : "compiler changed"
        );
    }

    if (!_compiler_fingerprint.empty())
        _database.set_meta( "compiler_fingerprint", _compiler_fingerprint );
    _database.set_meta( "schema_version", tools::ResourceCompileDatabase::SCHEMA_VERSION );

    // Arm the watcher before spawning workers: worker startup is the slow part
    // of init, and any change made while it runs must still be observed because
    // there is no startup rescan. Events simply buffer until update() polls.
    _watcher.on_massive_change( [this] { on_massive_change(); } );

    if (!_watcher.start_watching( _source_root )) {
        NC_LOG_ERROR_C( log::IO, "failed to watch '{}'", _source_root.string() );
        return Error::ERR_FILE_CANT_OPEN;
    }

    _workers.clear();
    _workers.reserve( static_cast<size_t>( _settings.workers ) );

    ResourceWorker::LaunchOptions worker_options;
    worker_options.compiler_path        = _compiler_path;
    worker_options.db_path              = _db_path;
    worker_options.compiler_fingerprint = _compiler_fingerprint;

    int started = 0;
    for (int i = 0; i < _settings.workers; ++i) {
        auto worker = std::make_unique<ResourceWorker>();
        if (worker->start( worker_options ))
            ++started;

        _workers.emplace_back( std::move( worker ) );
    }

    if (started == 0) {
        NC_LOG_ERROR_C( log::IO, "no compiler workers could be started" );
        _watcher.stop_watching();
        return Error::FAIL;
    }

    _now     = now_seconds();
    _running = true;

    _events.clear();
    _sources.clear();
    refresh_sources( true );

    NC_LOG_INFO_C( log::IO, "watching '{}'", _source_root.string() );
    NC_LOG_INFO_C( log::IO, "output   '{}'", _output_root.string() );
    NC_LOG_INFO_C( log::IO, "compiler '{}'", _compiler_path.string() );
    NC_LOG_INFO_C( log::IO, "cache    '{}' ({} record(s))", _db_path.string(), _database.record_count() );
    NC_LOG_INFO_C( log::IO, "workers  {} (debounce {:.2f}s)", _settings.workers, _settings.debounce_seconds );

    return Error::OK;
}

void ResourceServer::update( double p_delta_time )
{
    ( void ) p_delta_time;

    if (!_running)
        return;

    _now           = now_seconds();
    _stats.pending = static_cast<int>( _pending.size() );

    update_filesystem_watcher();
    if (_sources_dirty)
        refresh_sources();
    process_pending_requests();
    update_workers();

    _stats.pending = static_cast<int>( _pending.size() );
}

void ResourceServer::shutdown()
{
    if (!_running && !_watcher.is_watching() && _workers.empty())
        return;

    _running          = false;
    _rescan_requested = false;
    _was_busy         = false;

    _watcher.stop_watching();

    for (auto& worker : _workers) {
        if (!worker)
            continue;

        // A compile killed mid-write can leave a partial output. Its record is
        // erased so the next run rebuilds instead of trusting the file.
        const bool was_busy = worker->is_busy();
        const String key    = was_busy ? worker->get_request().key : String();

        worker->stop();

        if (was_busy && !key.empty())
            _database.erase_record( key );
    }

    _workers.clear();
    _pending.clear();
    _events.clear();
    _fanout_done.clear();
    _sources.clear();
    _sources_dirty = false;
    _database.close();

    _stats.pending   = 0;
    _stats.compiling = 0;
}

void ResourceServer::request_compile( const std::filesystem::path& p_source, RequestOrigin p_origin, bool p_force )
{
    enqueue_one( resolve_source_path( p_source ), p_origin, p_force );
}

void ResourceServer::request_compile_all( bool p_force )
{
    enqueue_all( p_force );
}

bool ResourceServer::pop_event( Event& p_out )
{
    if (_events.empty())
        return false;

    p_out = std::move( _events[0] );
    _events.erase( _events.begin() );
    return true;
}

void ResourceServer::update_filesystem_watcher()
{
    if (!_watcher.is_watching())
        return;

    if (_watcher.update()) {
        for (const auto& fs_event : _watcher.get_events()) {
            if (fs_event.is_directory_event())
                continue;

            // The compiler writes loose files; never treat them as source input.
            if (is_under( fs_event.path, _output_root ))
                continue;

            switch (fs_event.type) {
                case tools::FileSystemWatcher::Event::Type::FileDeleted:
                    handle_removed( fs_event.path );
                    break;

                case tools::FileSystemWatcher::Event::Type::FileRenamed:
                    if (!fs_event.old_path.empty())
                        handle_removed( fs_event.old_path );
                    if (!fs_event.path.empty())
                        handle_changed( fs_event.path, RequestOrigin::FILE_WATCHER );
                    break;

                default:
                    if (!fs_event.path.empty())
                        handle_changed( fs_event.path, RequestOrigin::FILE_WATCHER );
                    break;
            }
        }
    }

    if (_rescan_requested) {
        _rescan_requested = false;
        enqueue_all();
    }
}

void ResourceServer::refresh_sources( bool p_force_event )
{
    _sources_dirty = false;

    DynamicArray<String> keys;
    std::error_code ec;
    if (!std::filesystem::is_directory( _source_root, ec ))
        return;

    for (auto it = std::filesystem::recursive_directory_iterator(
             _source_root, std::filesystem::directory_options::skip_permission_denied, ec
         );
         !ec && it != std::filesystem::recursive_directory_iterator(); it.increment( ec )) {
        if (!it->is_regular_file( ec ) || ec) {
            ec.clear();
            continue;
        }

        const std::filesystem::path& path = it->path();
        if (is_under( path, _output_root ))
            continue;
        if (is_sidecar( path ) || !recognizes_extension( path ) || !has_sidecar( path ))
            continue;

        String key;
        if (source_key( path, key ))
            keys.emplace_back( std::move( key ) );
    }

    std::sort( keys.begin(), keys.end(), []( const String& p_a, const String& p_b ) {
        return std::strcmp( p_a.c_str(), p_b.c_str() ) < 0;
    } );

    bool changed = keys.size() != _sources.size();
    if (!changed) {
        for (size_t i = 0; i < keys.size(); ++i) {
            if (std::strcmp( keys[i].c_str(), _sources[i].c_str() ) != 0) {
                changed = true;
                break;
            }
        }
    }

    if (!changed && !p_force_event)
        return;

    _sources = std::move( keys );

    Event event;
    event.type    = Event::Type::SOURCES_CHANGED;
    event.sources = _sources;
    _events.emplace_back( std::move( event ) );
}

void ResourceServer::handle_changed( const std::filesystem::path& p_path, RequestOrigin p_origin )
{
    if (p_path.empty() || is_under( p_path, _output_root ))
        return;

    _sources_dirty = true;

    const std::filesystem::path path = resolve_source_path( p_path );

    if (is_sidecar( path )) {
        enqueue_one( without_sidecar( path ), p_origin );
        return;
    }

    std::error_code ec;
    if (!std::filesystem::is_regular_file( path, ec ))
        return;

    if (!recognizes_extension( path ))
        return;

    String key;
    if (!source_key( path, key ))
        return;

    if (has_sidecar( path ))
        enqueue_one( path, p_origin );

    DynamicArray<String> dependents;
    if (_database.dependents_of( key, dependents )) {
        for (const String& dependent : dependents) {
            if (dependent == key)
                continue;
            const std::filesystem::path dependent_path = source_path_from_key( _source_root, dependent );
            enqueue_one( dependent_path, p_origin );
        }
        return;
    }

    fan_out_cold( path, key, p_origin );
}

void ResourceServer::handle_removed( const std::filesystem::path& p_path )
{
    if (p_path.empty() || is_under( p_path, _output_root ))
        return;

    _sources_dirty = true;

    const std::filesystem::path path = resolve_source_path( p_path );
    if (is_sidecar( path )) {
        handle_removed_source( without_sidecar( path ), false );
        return;
    }

    handle_removed_source( path, true );
}

void ResourceServer::handle_removed_source( const std::filesystem::path& p_source, bool p_requeue_dependents )
{
    if (p_source.empty() || is_under( p_source, _output_root ))
        return;

    String key;
    if (!source_key( p_source, key ))
        return;

    DynamicArray<String> dependents;
    if (p_requeue_dependents)
        _database.dependents_of( key, dependents );

    tools::ResourceCompileDatabase::Record record;
    if (_database.find( key, record ) && !record.output.empty()) {
        std::error_code ec;
        std::filesystem::remove( _output_root / tools::PlatformPath( record.output.c_str() ), ec );
    }

    _database.remove( key );

    if (p_requeue_dependents) {
        for (const String& dependent : dependents) {
            if (dependent == key)
                continue;
            enqueue_one( source_path_from_key( _source_root, dependent ), RequestOrigin::FILE_WATCHER );
        }
    }

    NC_LOG_INFO_C( log::IO, "removed '{}' from the compilation cache", key.c_str() );
}

void ResourceServer::enqueue_one( const std::filesystem::path& p_source, RequestOrigin p_origin, bool p_force )
{
    if (p_source.empty())
        return;

    const std::filesystem::path source = resolve_source_path( p_source );
    std::error_code ec;
    if (!std::filesystem::is_regular_file( source, ec ) || is_under( source, _output_root ))
        return;

    String key;
    if (!source_key( source, key ))
        return;

    const bool force        = p_force || _settings.force;
    const double not_before = _now + _settings.debounce_seconds;

    for (auto& request : _pending) {
        if (request.key == key) {
            request.not_before = not_before;
            request.origin     = p_origin;
            request.force      = request.force || force;
            return;
        }
    }

    for (auto& worker : _workers) {
        if (!worker || !worker->is_busy())
            continue;

        auto& request = worker->get_request();
        if (request.key == key) {
            request.dirty = true;
            request.force = request.force || force;
            return;
        }
    }

    CompileRequest request;
    request.source      = source;
    request.source_root = _source_root;
    request.output_root = _output_root;
    request.key         = std::move( key );
    request.origin      = p_origin;
    request.status      = RequestStatus::PENDING;
    request.not_before  = not_before;
    request.force       = force;

    _pending.emplace_back( std::move( request ) );
}

void ResourceServer::fan_out_cold( const std::filesystem::path& p_source, const String& p_key, RequestOrigin p_origin )
{
    ( void ) p_source;

    String prefix;
    if (const size_t slash = p_key.find( '/' ); slash != String::npos)
        prefix = p_key.substr( 0, slash + 1 );

    if (_fanout_done.contains( prefix ))
        return;

    tools::ResourceCompileDatabase::Record record;
    if (_database.find( p_key, record ))
        return;

    // `has_records_under` treats an empty prefix as already warm; use the
    // non-empty top-level directory key, or the total record count at the root.
    const bool has_records = prefix.empty() ? _database.record_count() > 0 : _database.has_records_under( prefix );
    if (has_records)
        return;

    _fanout_done.insert( prefix );

    const std::filesystem::path directory = prefix.empty() ? _source_root : ( _source_root / prefix.c_str() );
    const size_t count                    = scan_directory( directory, p_origin );

    NC_LOG_INFO_C(
        log::IO, "compilation cache cold for '{}'; queued {} source(s) to build the dependency graph",
        directory.string(), count
    );
}

size_t ResourceServer::scan_directory( const std::filesystem::path& p_directory, RequestOrigin p_origin, bool p_force )
{
    std::error_code ec;
    if (!std::filesystem::is_directory( p_directory, ec ))
        return 0;

    size_t count = 0;
    for (auto it = std::filesystem::recursive_directory_iterator(
             p_directory, std::filesystem::directory_options::skip_permission_denied, ec
         );
         !ec && it != std::filesystem::recursive_directory_iterator(); it.increment( ec )) {
        if (!it->is_regular_file( ec ) || ec) {
            ec.clear();
            continue;
        }

        const std::filesystem::path& path = it->path();
        if (is_under( path, _output_root ))
            continue;
        if (is_sidecar( path ) || !recognizes_extension( path ) || !has_sidecar( path ))
            continue;

        enqueue_one( path, p_origin, p_force );
        ++count;
    }

    if (ec)
        NC_LOG_WARN_C( log::IO, "source scan failed for '{}': {}", p_directory.string(), ec.message() );

    return count;
}

void ResourceServer::enqueue_all( bool p_force )
{
    const size_t count = scan_directory( _source_root, RequestOrigin::RECOMPILE_ALL, p_force );
    NC_LOG_INFO_C( log::IO, "queued {} source(s)", count );
}

bool ResourceServer::source_key( const std::filesystem::path& p_source, String& p_key ) const
{
    if (p_source.empty() || _source_root.empty())
        return false;

    const std::filesystem::path source   = resolve_source_path( p_source );
    const std::filesystem::path relative = source.lexically_relative( _source_root );
    if (relative.empty() || relative.is_absolute())
        return false;

    const auto first = relative.begin();
    if (first == relative.end() || *first == "." || *first == "..")
        return false;

    p_key = str::to_lower_copy( relative.generic_string() );
    return !p_key.empty();
}

bool ResourceServer::has_sidecar( const std::filesystem::path& p_source ) const
{
    std::error_code ec;
    std::filesystem::path sidecar = p_source;
    sidecar += ".descriptor";
    return std::filesystem::is_regular_file( sidecar, ec ) && !ec;
}

std::filesystem::path ResourceServer::resolve_source_path( const std::filesystem::path& p_path ) const
{
    if (p_path.empty())
        return {};
    if (p_path.is_relative())
        return ( _source_root / p_path ).lexically_normal();
    return tools::normalize_absolute( p_path );
}

void ResourceServer::on_massive_change()
{
    NC_LOG_WARN_C( log::IO, "too many filesystem changes, scheduling a full rescan" );
    _rescan_requested = true;
}

bool ResourceServer::recognizes_extension( const std::filesystem::path& p_path )
{
    return _compiler_registry.recognizes_extension( p_path.extension().string() );
}

void ResourceServer::process_pending_requests()
{
    for (auto& worker : _workers) {
        if (!worker || !worker->is_idle())
            continue;

        size_t best = _pending.size();
        for (size_t i = 0; i < _pending.size(); ++i) {
            if (_pending[i].not_before > _now)
                continue;

            if (best == _pending.size() || _pending[i].not_before < _pending[best].not_before)
                best = i;
        }

        if (best == _pending.size())
            break; // Nothing is ready; later workers will not find one either.

        CompileRequest request = std::move( _pending[best] );
        _pending.erase( _pending.begin() + static_cast<std::ptrdiff_t>( best ) );

        request.status     = RequestStatus::COMPILING;
        request.started_at = _now;

        const std::filesystem::path source = request.source;

        if (!worker->dispatch( std::move( request ) )) {
            NC_LOG_ERROR_C( log::IO, "failed to send compiler request for '{}'", source.string() );
            ++_stats.failed;
            continue;
        }

        ++_stats.compiling;
        NC_LOG_DEBUG_C( log::IO, "compiling '{}'", worker->get_request().source.string() );

        Event started;
        started.type = Event::Type::COMPILE_STARTED;
        started.key  = worker->get_request().key;
        _events.emplace_back( std::move( started ) );
    }
}

void ResourceServer::update_workers()
{
    for (auto& worker : _workers) {
        if (!worker)
            continue;

        const auto poll_result = worker->poll();

        if (!poll_result.finished)
            continue;

        CompileRequest& request = worker->get_request();
        request.duration_ms     = ( _now - request.started_at ) * 1000.0;
        request.log             = worker->get_output();

        // A deleted source may have finished compiling after the delete event;
        // drop the record/output it just resurrected.
        std::error_code ec;
        const bool removed = !std::filesystem::is_regular_file( request.source, ec );
        if (removed && !request.key.empty()) {
            tools::ResourceCompileDatabase::Record record;
            if (_database.find( request.key, record ) && !record.output.empty())
                std::filesystem::remove( _output_root / tools::PlatformPath( record.output.c_str() ), ec );

            _database.remove( request.key );
        }

        Event finished;
        finished.type = Event::Type::COMPILE_FINISHED;
        finished.key  = request.key;

        if (poll_result.crashed) {
            request.status = RequestStatus::FAILED;
            ++_stats.failed;
            request.dirty = false;

            // The worker never returned a result, so its record may describe a
            // partially written output. Force a rebuild next time.
            if (!request.key.empty())
                _database.erase_record( request.key );

            NC_LOG_ERROR_C(
                log::IO, "compiler worker crashed while compiling '{}' (exit {})", request.source.string(),
                poll_result.exit_code
            );

            if (!request.log.empty())
                NC_LOG_ERROR_C( log::IO, "{}", request.log.c_str() );

            finished.success     = false;
            finished.diagnostics = request.log.empty() ? String( "compiler worker crashed" ) : request.log;
        } else if (removed) {
            request.status = RequestStatus::FAILED;
            ++_stats.failed;
            request.dirty = false;

            NC_LOG_DEBUG_C( log::IO, "discarded result for deleted '{}'", request.key.c_str() );

            finished.success     = false;
            finished.diagnostics = "source was removed";
        } else if (poll_result.result.result == Error::OK) {
            request.status = RequestStatus::SUCCEEDED;
            ++_stats.succeeded;

            finished.success = true;
            finished.skipped = poll_result.result.skipped;

            tools::ResourceCompileDatabase::Record record;
            if (_database.find( request.key, record ))
                finished.output = record.output;

            if (poll_result.result.skipped) {
                NC_LOG_DEBUG_C(
                    log::IO, "up to date '{}' in {:.0f} ms", request.source.filename().string(), request.duration_ms
                );
            } else {
                NC_LOG_INFO_C(
                    log::IO, "compiled '{}' in {:.0f} ms", request.source.filename().string(), request.duration_ms
                );
            }

            if (!request.log.empty())
                NC_LOG_DEBUG_C( log::IO, "{}", request.log.c_str() );
        } else {
            request.status = RequestStatus::FAILED;
            ++_stats.failed;

            const String& detail = poll_result.result.diagnostics;
            if (!detail.empty())
                NC_LOG_ERROR_C( log::IO, "failed '{}' ({})", request.source.string(), detail.c_str() );
            else
                NC_LOG_ERROR_C(
                    log::IO, "failed '{}' ({})", request.source.string(), get_error_string( poll_result.result.result )
                );

            if (!request.log.empty())
                NC_LOG_ERROR_C( log::IO, "{}", request.log.c_str() );

            finished.success = false;
            if (!detail.empty())
                finished.diagnostics = detail;
            else if (!request.log.empty())
                finished.diagnostics = request.log;
            else
                finished.diagnostics = get_error_string( poll_result.result.result );
        }

        _events.emplace_back( std::move( finished ) );

        if (_stats.compiling > 0)
            --_stats.compiling;

        if (request.dirty) {
            request.status     = RequestStatus::PENDING;
            request.dirty      = false;
            request.not_before = _now + _settings.debounce_seconds;
            request.started_at = 0.0;
            request.log.clear();
            request.duration_ms = 0.0;

            _pending.emplace_back( std::move( request ) );
        }

        worker->finish();
    }

    const bool busy = !_pending.empty() || _stats.compiling > 0;
    if (_was_busy && !busy)
        NC_LOG_INFO_C( log::IO, "idle ({} compiled, {} failed)", _stats.succeeded, _stats.failed );

    _was_busy = busy;
}

} // namespace nc
