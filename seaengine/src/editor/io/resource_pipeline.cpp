// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: resource_pipeline.cpp

#include "resource_pipeline.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <string>
#include <system_error>
#include <thread>
#include <utility>

#if defined( _WIN32 )
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>
#endif

#include <ncore/app_context.h>
#include <ncore/filesystem/path.h>
#include <ncore/runtime/scene.h>
#include <ncore/services/io/resource_loader.h>
#include <ncore/utils/config.h>
#include <ncore/utils/log.h>
#include <ncore_tools/external/subprocess/subprocess.h>
#include <ncore_tools/resources/server_protocol.h>

namespace sea::editor {

namespace {

constexpr int MAX_STDERR_TAIL               = 4096;
constexpr const char* DEFAULT_SOURCE_ROOT   = "../../../../seaengine/data";
constexpr const char* DEFAULT_OUTPUT_ROOT   = "data";
constexpr const char* DEFAULT_COMPILER_PATH = "ncore-resourcec.exe";
constexpr const char* RESOURCE_SERVER_EXE   = "ncore-resourced.exe";

std::filesystem::path get_executable_directory()
{
#if defined( _WIN32 )
    wchar_t buffer[MAX_PATH];
    const DWORD length = GetModuleFileNameW( nullptr, buffer, MAX_PATH );
    if (length == 0 || length == MAX_PATH)
        return {};

    std::error_code ec;
    const std::filesystem::path directory = std::filesystem::path( buffer, buffer + length ).parent_path();
    return std::filesystem::weakly_canonical( directory, ec );
#else
    return {};
#endif
}

/**
 * @brief Resolve a tool path against CWD first, then the executable directory.
 */
std::filesystem::path resolve_tool_path( const nc::String& p_path )
{
    std::filesystem::path path( p_path.c_str() );
    std::error_code ec;

    if (path.is_absolute())
        return path;

    if (std::filesystem::is_regular_file( path, ec ))
        return std::filesystem::absolute( path, ec );

    const auto exe_dir = get_executable_directory();
    if (!exe_dir.empty()) {
        const auto candidate = exe_dir / path;
        if (std::filesystem::is_regular_file( candidate, ec ))
            return candidate;
    }

    return path;
}

/**
 * @brief Resolve the source root against CWD, then the executable directory.
 */
nc::String resolve_source_root( const nc::String& p_configured )
{
    std::filesystem::path configured( p_configured.c_str() );
    std::error_code ec;

    if (!configured.is_absolute()) {
        if (std::filesystem::is_directory( configured, ec ))
            return p_configured;

        ec.clear();
        const auto exe_dir = get_executable_directory();
        if (!exe_dir.empty()) {
            const auto candidate = exe_dir / configured;
            if (std::filesystem::is_directory( candidate, ec ))
                return candidate.lexically_normal().string().c_str();
        }
    }

    return p_configured;
}

nc::String last_non_empty_line( const nc::String& p_text )
{
    size_t end = p_text.size();
    while (end > 0 &&
           ( p_text[end - 1] == '\n' || p_text[end - 1] == '\r' || p_text[end - 1] == ' ' || p_text[end - 1] == '\t' ))
        --end;
    if (end == 0)
        return {};

    size_t begin = end;
    while (begin > 0 && p_text[begin - 1] != '\n' && p_text[begin - 1] != '\r')
        --begin;

    return nc::String( p_text.data() + begin, end - begin );
}

} // namespace

struct ResourcePipeline::Impl {
    nc::String source_root;
    nc::String output_root;
    nc::String compiler_path;
    nc::String db_path;
    int workers             = 2;
    double debounce_seconds = 0.15;

    bool enabled = false;

    subprocess_s process{};
    bool process_active = false;

    nc::tools::ServerFrameReader reader;

    bool hello_received              = false;
    bool sources_received            = false;
    bool initial_compile_all_pending = false;
    bool initial_compile_all_force   = false;
    bool fatal_received              = false;

    nc::HashSet<nc::String> pending_keys;
    nc::HashSet<nc::String> in_flight;
    nc::HashMap<nc::String, nc::String> entries;

    nc::String stderr_tail;

    bool read_config( nc::Scene& p_scene )
    {
        source_root   = DEFAULT_SOURCE_ROOT;
        output_root   = DEFAULT_OUTPUT_ROOT;
        compiler_path = DEFAULT_COMPILER_PATH;
        db_path.clear();
        workers          = 2;
        debounce_seconds = 0.15;

        nc::AppContext* app = p_scene.get_app_ctx();
        if (!app || !app->config)
            return false;

        const nc::Ref<nc::ConfigFile>& cfg = app->config;
        const bool enabled_value           = cfg->get_bool( "Resources.enabled", false );
        source_root                        = cfg->get_string( "Resources.source_root", source_root );
        output_root                        = cfg->get_string( "Resources.output_root", output_root );
        compiler_path                      = cfg->get_string( "Resources.compiler_path", compiler_path );
        db_path                            = cfg->get_string( "Resources.db_path", db_path );
        workers                            = std::clamp( cfg->get_int( "Resources.workers", workers ), 1, 16 );
        debounce_seconds                   = std::max(
            0.0, static_cast<double>(
                     cfg->get_float( "Resources.debounce_seconds", static_cast<float>( debounce_seconds ) )
                 )
        );
        return enabled_value;
    }

    void reset_session()
    {
        reader.clear();
        hello_received              = false;
        sources_received            = false;
        initial_compile_all_pending = false;
        initial_compile_all_force   = false;
        fatal_received              = false;
        pending_keys.clear();
        in_flight.clear();
        entries.clear();
        stderr_tail.clear();
    }

    bool write_frame( const nc::tools::ServerFrame& p_frame )
    {
        nc::Blob bytes;
        nc::tools::encode_server_frame( p_frame, bytes );

        FILE* in = subprocess_stdin( &process );
        if (!in)
            return false;
        if (std::fwrite( bytes.data(), 1, bytes.size(), in ) != bytes.size())
            return false;
        return std::fflush( in ) == 0;
    }

    bool spawn( ResourcePipeline& p_pipeline )
    {
        if (process_active)
            return true;

        reset_session();

        const std::filesystem::path daemon   = resolve_tool_path( RESOURCE_SERVER_EXE );
        const std::filesystem::path compiler = resolve_tool_path( compiler_path );
        const nc::String source_arg          = resolve_source_root( source_root );

        const std::string daemon_text   = daemon.string();
        const std::string compiler_text = compiler.string();
        const std::string source_text( source_arg.c_str(), source_arg.size() );
        const std::string output_text( output_root.c_str(), output_root.size() );
        const std::string db_text( db_path.c_str(), db_path.size() );
        const std::string workers_text  = std::to_string( std::clamp( workers, 1, 16 ) );
        const std::string debounce_text = std::to_string( debounce_seconds );

        nc::DynamicArray<std::string> args;
        args.push_back( daemon_text );
        args.push_back( "--ipc" );
        args.push_back( "--root" );
        args.push_back( source_text );
        args.push_back( "--outdir" );
        args.push_back( output_text );
        args.push_back( "--compiler" );
        args.push_back( compiler_text );
        if (!db_text.empty()) {
            args.push_back( "--db" );
            args.push_back( db_text );
        }
        args.push_back( "--workers" );
        args.push_back( workers_text );
        args.push_back( "--debounce" );
        args.push_back( debounce_text );

        nc::DynamicArray<const char*> argv;
        argv.reserve( args.size() + 1 );
        for (const std::string& arg : args)
            argv.push_back( arg.c_str() );
        argv.push_back( nullptr );

        constexpr int process_options = subprocess_option_inherit_environment | subprocess_option_enable_async |
                                        subprocess_option_no_window | subprocess_option_enable_async_no_wait;

        if (subprocess_create( argv.data(), process_options, &process ) != 0) {
            process_active                  = false;
            p_pipeline._status.last_ok      = false;
            p_pipeline._status.last_message = "Failed to start resource server: ";
            p_pipeline._status.last_message += nc::String( daemon_text.c_str() );
            return false;
        }

        process_active = true;
        return true;
    }

    void stop_process()
    {
        if (!process_active)
            return;

        nc::tools::ServerFrame quit;
        quit.type = nc::tools::ServerMessageType::QUIT;
        write_frame( quit );

        char discard[4096];
        for (int i = 0; i < 300 && subprocess_alive( &process ) != 0; ++i) {
            while (subprocess_read_stdout( &process, discard, sizeof( discard ) ) > 0) {
            }
            while (subprocess_read_stderr( &process, discard, sizeof( discard ) ) > 0) {
            }
            std::this_thread::sleep_for( std::chrono::milliseconds( 5 ) );
        }

        if (subprocess_alive( &process ) != 0)
            subprocess_terminate( &process );

        int code = -1;
        subprocess_join( &process, &code );
        subprocess_destroy( &process );

        process_active = false;
        reset_session();
    }

    void drain_stdout( ResourcePipeline& p_pipeline )
    {
        char buffer[4096];
        for (;;) {
            const unsigned read = subprocess_read_stdout( &process, buffer, static_cast<unsigned>( sizeof( buffer ) ) );
            if (read == 0)
                break;
            reader.append( buffer, read );
        }

        nc::tools::ServerFrame frame;
        while (reader.next( frame ))
            handle_frame( p_pipeline, frame );
    }

    void append_stderr( const char* p_data, size_t p_size )
    {
        stderr_tail.append( p_data, p_size );
        if (stderr_tail.size() > MAX_STDERR_TAIL)
            stderr_tail.erase( 0, stderr_tail.size() - MAX_STDERR_TAIL );
    }

    void drain_stderr()
    {
        char buffer[4096];
        for (;;) {
            const unsigned read = subprocess_read_stderr( &process, buffer, static_cast<unsigned>( sizeof( buffer ) ) );
            if (read == 0)
                break;
            append_stderr( buffer, read );
        }
    }

    void handle_frame( ResourcePipeline& p_pipeline, nc::tools::ServerFrame& p_frame )
    {
        using Type = nc::tools::ServerMessageType;

        switch (p_frame.type) {
            case Type::HELLO:
                if (p_frame.hello.version != nc::tools::SERVER_PROTOCOL_VERSION) {
                    p_pipeline._status.last_ok      = false;
                    p_pipeline._status.last_message = "Resource server protocol version mismatch";
                    NC_LOG_ERROR_C(
                        nc::log::IO, "resource server speaks protocol {} (expected {})", p_frame.hello.version,
                        nc::tools::SERVER_PROTOCOL_VERSION
                    );
                    return;
                }

                hello_received                  = true;
                initial_compile_all_pending     = true;
                initial_compile_all_force       = false;
                p_pipeline._status.last_ok      = true;
                p_pipeline._status.last_message = "Resource server ready";
                NC_LOG_INFO_C( nc::log::IO, "resource server ready" );
                break;

            case Type::SOURCES:
                p_pipeline._source_keys = std::move( p_frame.sources.keys );
                sources_received        = true;
                break;

            case Type::COMPILE_STARTED:
                pending_keys.erase( p_frame.started.key );
                in_flight.insert( p_frame.started.key );
                break;

            case Type::COMPILE_FINISHED: {
                nc::tools::ServerCompileFinished& finished = p_frame.finished;
                pending_keys.erase( finished.key );
                in_flight.erase( finished.key );

                if (finished.success) {
                    if (!finished.output.empty())
                        entries[finished.key] = finished.output;

                    if (finished.skipped)
                        break;

                    ++p_pipeline._status.compiled;
                    p_pipeline._status.last_ok      = true;
                    p_pipeline._status.last_message = "Compiled ";
                    p_pipeline._status.last_message += finished.key;
                    if (!finished.output.empty() && reload_if_cached( p_pipeline, finished.output )) {
                        ++p_pipeline._status.reloaded;
                        p_pipeline._status.last_message += " (hot-reloaded)";
                    }
                } else {
                    p_pipeline._status.last_ok = false;
                    if (!finished.diagnostics.empty()) {
                        p_pipeline._status.last_message = finished.diagnostics;
                    } else {
                        p_pipeline._status.last_message = "Compile failed: ";
                        p_pipeline._status.last_message += finished.key;
                    }
                    NC_LOG_ERROR_C(
                        nc::log::IO, "resource compile failed '{}': {}", finished.key.c_str(),
                        p_pipeline._status.last_message.c_str()
                    );
                }
                break;
            }

            case Type::FATAL:
                fatal_received             = true;
                p_pipeline._status.last_ok = false;
                p_pipeline._status.last_message =
                    p_frame.fatal.message.empty() ? "Resource server fatal error" : p_frame.fatal.message;
                NC_LOG_ERROR_C( nc::log::IO, "resource server fatal: {}", p_pipeline._status.last_message.c_str() );
                break;

            default:
                break;
        }
    }

    bool reload_if_cached( ResourcePipeline& p_pipeline, const nc::String& p_output )
    {
        nc::AppContext* app = p_pipeline._scene.get_app_ctx();
        if (!app)
            return false;

        nc::ResourceLoader* loader = app->services.resolve<nc::ResourceLoader>();
        if (!loader)
            return false;

        nc::String logical;
        logical.reserve( 5 + p_output.size() );
        logical.append( "data/" );
        logical.append( p_output );

        const nc::fs::Path path( logical );
        if (!path.is_valid())
            return false;
        if (!loader->find( path ).is_valid())
            return false;

        const nc::RID handle = loader->load( path, nc::ResourceLoader::LoadMode::REFRESH );
        if (!handle.is_valid()) {
            p_pipeline._status.last_ok      = false;
            p_pipeline._status.last_message = "Reload failed for data/";
            p_pipeline._status.last_message += p_output;
            return false;
        }

        return true;
    }
};

ResourcePipeline::ResourcePipeline( nc::Scene& p_scene ) : _scene( p_scene ), _impl( std::make_unique<Impl>() )
{
    const bool start_enabled = _impl->read_config( _scene );
    if (!start_enabled) {
        _impl->enabled       = false;
        _status.last_message = "Resource watcher disabled";
        _status.last_ok      = true;
        return;
    }

    set_enabled( true );
}

ResourcePipeline::~ResourcePipeline()
{
    stop();
}

bool ResourcePipeline::is_enabled() const
{
    return _impl && _impl->enabled;
}

void ResourcePipeline::update()
{
    if (!_impl || !_impl->enabled || !_impl->process_active)
        return;

    _impl->drain_stdout( *this );
    _impl->drain_stderr();

    if (_impl->hello_received && _impl->sources_received && _impl->initial_compile_all_pending) {
        _impl->initial_compile_all_pending = false;

        nc::tools::ServerFrame command;
        command.type                     = nc::tools::ServerMessageType::COMPILE_ALL;
        command.compile_all.force        = _impl->initial_compile_all_force;
        _impl->initial_compile_all_force = false;

        if (_impl->write_frame( command )) {
            for (const nc::String& key : _source_keys) {
                if (!_impl->in_flight.contains( key ))
                    _impl->pending_keys.insert( key );
            }
        } else {
            _status.last_ok      = false;
            _status.last_message = "Failed to request resource compile";
        }
    }

    if (subprocess_alive( &_impl->process ) == 0) {
        int exit_code = -1;
        if (subprocess_join( &_impl->process, &exit_code ) != 0)
            exit_code = -1;
        subprocess_destroy( &_impl->process );

        _impl->process_active   = false;
        _impl->hello_received   = false;
        _impl->sources_received = false;
        _impl->pending_keys.clear();
        _impl->in_flight.clear();
        _impl->reader.clear();
        _source_keys.clear();
        _status.compiling = false;
        _status.pending   = 0;

        if (!_impl->fatal_received) {
            _status.last_ok    = false;
            nc::String message = "Resource server exited";
            if (exit_code >= 0) {
                message += " (code ";
                message += std::to_string( exit_code ).c_str();
                message += ")";
            }
            const nc::String tail = last_non_empty_line( _impl->stderr_tail );
            if (!tail.empty()) {
                message += ": ";
                message += tail;
            }
            _status.last_message = std::move( message );
        }

        _impl->enabled = false;
        return;
    }

    _status.pending   = static_cast<int>( _impl->pending_keys.size() );
    _status.compiling = !_impl->in_flight.empty() || _status.pending > 0;
}

void ResourcePipeline::set_enabled( bool p_enabled )
{
    if (!_impl)
        return;

    if (p_enabled) {
        if (_impl->enabled && _impl->process_active)
            return;

        _impl->enabled = true;
        _source_keys.clear();
        _status.compiled     = 0;
        _status.reloaded     = 0;
        _status.compiling    = false;
        _status.pending      = 0;
        _status.last_ok      = true;
        _status.last_message = "Starting resource server";

        if (!_impl->spawn( *this )) {
            _impl->enabled = false;
            return;
        }
        return;
    }

    _impl->enabled = false;
    _impl->stop_process();
    _source_keys.clear();
    _status.compiling    = false;
    _status.pending      = 0;
    _status.last_ok      = true;
    _status.last_message = "Resource watcher disabled";
}

void ResourcePipeline::reload_all()
{
    if (!_impl || !_impl->enabled || !_impl->process_active) {
        _status.last_ok      = false;
        _status.last_message = "Resource server not running";
        return;
    }

    if (!_impl->hello_received || !_impl->sources_received) {
        _impl->initial_compile_all_pending = true;
        _impl->initial_compile_all_force   = true;
        return;
    }

    nc::tools::ServerFrame command;
    command.type              = nc::tools::ServerMessageType::COMPILE_ALL;
    command.compile_all.force = true;
    if (!_impl->write_frame( command )) {
        _status.last_ok      = false;
        _status.last_message = "Failed to request resource compile";
        return;
    }

    _impl->pending_keys.clear();
    for (const nc::String& key : _source_keys) {
        if (!_impl->in_flight.contains( key ))
            _impl->pending_keys.insert( key );
    }

    _status.last_ok      = true;
    _status.last_message = "Recompiling all sources";
}

void ResourcePipeline::compile( const nc::String& p_source_key )
{
    if (!_impl || !_impl->enabled || !_impl->process_active || !_impl->hello_received) {
        _status.last_ok      = false;
        _status.last_message = "Resource server not running";
        return;
    }

    if (p_source_key.empty())
        return;

    nc::tools::ServerFrame command;
    command.type          = nc::tools::ServerMessageType::COMPILE;
    command.compile.key   = p_source_key;
    command.compile.force = true;
    if (!_impl->write_frame( command )) {
        _status.last_ok      = false;
        _status.last_message = "Failed to request resource compile";
        return;
    }

    if (!_impl->in_flight.contains( p_source_key ))
        _impl->pending_keys.insert( p_source_key );

    _status.last_ok      = true;
    _status.last_message = "Compiling ";
    _status.last_message += p_source_key;
}

void ResourcePipeline::stop()
{
    if (!_impl)
        return;

    _impl->enabled = false;
    _impl->stop_process();
    _source_keys.clear();
    _status.compiling = false;
    _status.pending   = 0;
}

nc::StringView ResourcePipeline::get_entry( const nc::String& p_source_key ) const
{
    if (!_impl)
        return {};

    const auto it = _impl->entries.find( p_source_key );
    if (it == _impl->entries.end())
        return {};

    return nc::StringView( it->second );
}

nc::StringView ResourcePipeline::get_source_root() const
{
    return _impl ? nc::StringView( _impl->source_root ) : nc::StringView{};
}

nc::StringView ResourcePipeline::get_output_root() const
{
    return _impl ? nc::StringView( _impl->output_root ) : nc::StringView{};
}

} // namespace sea::editor
