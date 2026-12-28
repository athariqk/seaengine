// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: main.cpp - entry point for the resource compiler CLI/worker tool

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <memory>
#include <mutex>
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
#include <fcntl.h>
#include <io.h>
#endif

#include <ncore/application.h>
#include <ncore/types/typedb.h>
#include <ncore/utils/command_line_parser.h>
#include <ncore/utils/log.h>
#include <ncore_tools/filesystem/path.h>
#include <ncore_tools/resources/compile_database.h>
#include <ncore_tools/resources/compile_descriptor.h>
#include <ncore_tools/resources/compiler.h>
#include <ncore_tools/resources/compiler_context.h>
#include <ncore_tools/resources/compiler_registry.h>
#include <ncore_tools/resources/worker_protocol.h>

#define TOOL_NAME       "NCORE framework - Resource Compiler Tool"
#define TOOL_SHORT_NAME "resourcec"

namespace {

nc::tools::PlatformPath get_executable_path()
{
#if defined( _WIN32 )
    wchar_t buffer[MAX_PATH];
    const DWORD length = GetModuleFileNameW( nullptr, buffer, MAX_PATH );
    if (length == 0 || length == MAX_PATH)
        return {};
    return nc::tools::PlatformPath( buffer, buffer + length );
#else
    return {};
#endif
}

nc::String compute_file_fingerprint( const nc::tools::PlatformPath& p_file )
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

    return nc::String( std::format( "{}:{}", size, static_cast<int64_t>( mtime.time_since_epoch().count() ) ).c_str() );
}

std::string to_std_string( nc::StringView p_view )
{
    return std::string( p_view.data(), p_view.size() );
}

nc::String to_nc_string( nc::StringView p_view )
{
    return nc::String( p_view.data(), p_view.size() );
}

nc::tools::PlatformPath path_from_view( nc::StringView p_view )
{
    if (p_view.empty())
        return {};
    return nc::tools::PlatformPath( to_std_string( p_view ) );
}

nc::tools::PlatformPath path_from_string( const nc::String& p_path )
{
    if (p_path.empty())
        return {};
    return nc::tools::PlatformPath( p_path.c_str() );
}

nc::String path_text( const nc::tools::PlatformPath& p_path )
{
    return nc::String( p_path.generic_string().c_str() );
}

nc::tools::PlatformPath
resolve_source( const nc::tools::PlatformPath& p_input, const nc::tools::PlatformPath& p_source_root )
{
    if (p_input.empty())
        return {};

    if (p_input.is_absolute())
        return p_input.lexically_normal();

    std::error_code ec;
    if (std::filesystem::is_regular_file( p_input, ec )) {
        ec.clear();
        const auto absolute = std::filesystem::absolute( p_input, ec );
        if (!ec)
            return absolute.lexically_normal();
    }

    return ( p_source_root / p_input ).lexically_normal();
}

struct ResourceCompileResult {
    nc::Error result  = nc::Error::OK;
    bool skipped      = false;
    double elapsed_ms = 0.0;
    nc::String entry;
    nc::String diagnostics;
};

} // namespace

class ResourceCompilerApp : public nc::Application {
public:
    ResourceCompilerApp( int p_argc, char* p_argv[] ) :
        nc::Application(
            nc::AppDesc{
                .name     = TOOL_SHORT_NAME,
                .user_dir = "./.temp/", // <cwd>/.temp
                .version  = nc::AppVersion{ .major = 0, .minor = 1, .patch = 0 },
                .argc     = p_argc,
                .argv     = p_argv
            }
        )
    {
        get_args().add_optional_string( "root", "source data root (top-level authored assets)" );
        get_args().add_optional_string( "outdir", "loose compiled output root" );
        get_args().add_optional_string( "compile", "compile one source file" );
        get_args().add_optional_string( "db", "compilation database used for incremental builds" );
        get_args().add_optional_bool( "worker", "run as a persistent IPC worker for ncore-resourced" );
        get_args().add_optional_string( "source-root", "source data root used for cache keys (default: --root)" );
        get_args().add_optional_string( "output-root", "loose output root used for cache keys (default: --outdir)" );
        get_args().add_optional_string(
            "compiler-fingerprint", "compiler fingerprint stored in the compilation database"
        );
        get_args().add_optional_bool( "force", "recompile even when the database says up to date" );
        get_args().add_optional_bool( "quiet", "sets minimum log level to Error" );

        nc::log::set_pattern( "[" TOOL_SHORT_NAME "] %v" );
        nc::log::set_min_level( _is_quiet ? nc::log::Level::Error : nc::log::Level::Info );

        nc::log::print( "=======================================================" );
        nc::log::print( TOOL_NAME );
        nc::log::print( "Copyright (c) SeaWorks Interactive. All rights reserved" );
        nc::log::printf( "Version: \t {}", get_version_string() );
        nc::log::print( "=======================================================" );
    }

    nc::Error on_register() override
    {
        if (!get_args().get_error_message().empty()) {
            nc::log::print_error( "Failed parsing arguments: " + get_args().get_error_message() );
            get_args().print_help( TOOL_SHORT_NAME );
            return nc::Error::ERR_INVALID_PARAMETER;
        }

        _single_input = get_args().get_string( "compile" );
        _db_path      = get_args().get_string( "db" );
        _fingerprint  = get_args().get_string( "compiler-fingerprint" );
        _force        = get_args().get_bool( "force" );
        _is_quiet     = get_args().get_bool( "quiet" );
        _is_worker    = get_args().get_bool( "worker" );

        const nc::tools::PlatformPath root_arg    = path_from_view( get_args().get_string( "root" ) );
        const nc::tools::PlatformPath out_dir_arg = path_from_view( get_args().get_string( "outdir" ) );
        const nc::tools::PlatformPath source_arg  = path_from_view( get_args().get_string( "source-root" ) );
        const nc::tools::PlatformPath output_arg  = path_from_view( get_args().get_string( "output-root" ) );
        _source_root                              = !source_arg.empty() ? source_arg : root_arg;
        _output_root                              = !output_arg.empty() ? output_arg : out_dir_arg;

        if (_is_worker && _db_path.empty()) {
            nc::log::print_error( "--worker requires --db <path>" );
            get_args().print_help( TOOL_SHORT_NAME );
            return nc::Error::ERR_INVALID_PARAMETER;
        }

        if (!_is_worker) {
            if (_single_input.empty()) {
                nc::log::print_error( "--compile <source> is required (bulk pack output is not available)" );
                get_args().print_help( TOOL_SHORT_NAME );
                return nc::Error::ERR_INVALID_PARAMETER;
            }
            if (_source_root.empty() || _output_root.empty()) {
                nc::log::print_error( "--root/--outdir (or --source-root/--output-root) are required" );
                get_args().print_help( TOOL_SHORT_NAME );
                return nc::Error::ERR_INVALID_PARAMETER;
            }
        }

        if (_is_worker)
            set_binary_standard_streams();

        _registry = std::make_unique<nc::tools::ResourceCompilerRegistry>();
        if (!_registry)
            return nc::Error::ERR_OUT_OF_MEMORY;

        return nc::Error::OK;
    }

    nc::Error on_init() override
    {
        if (_is_worker) {
            NC_LOG_INFO_C( nc::log::IO, "mode: worker, database: {}", _db_path.c_str() );
        } else {
            NC_LOG_INFO_C( nc::log::IO, "mode: single compile, input: {}, force: {}", _single_input.c_str(), _force );
        }
        if (!_source_root.empty())
            NC_LOG_INFO_C( nc::log::IO, "source root: {}", path_text( _source_root ).c_str() );
        if (!_output_root.empty())
            NC_LOG_INFO_C( nc::log::IO, "output root: {}", path_text( _output_root ).c_str() );

        if (!_db_path.empty()) {
            if (auto err = open_database(); NC_FAILED( err ))
                return err;
        }

        if (_is_worker) {
            nc::log::print( "Worker mode: waiting for requests on stdin" );

            nc::tools::WorkerFrame hello;
            hello.type          = nc::tools::WorkerMessageType::HELLO;
            hello.hello.version = nc::tools::WORKER_PROTOCOL_VERSION;
            hello.hello.status  = static_cast<int32_t>( nc::Error::OK );
            hello.hello.message = "resource compiler worker";
            write_worker_frame( hello );

            _reader_thread = std::thread( [this] { worker_reader_loop(); } );
        }

        return nc::Error::OK;
    }

    void on_finish() override
    {
        if (_reader_thread.joinable())
            _reader_thread.join();
    }

    bool on_variable_update( double p_delta_time ) override
    {
        ( void ) p_delta_time;

        if (_is_worker)
            return update_worker();

        compile_single();
        return true;
    }

private:
    nc::Error open_database()
    {
        _database = std::make_unique<nc::tools::ResourceCompileDatabase>();

        if (auto err = _database->open( path_from_string( _db_path ) ); NC_FAILED( err )) {
            _database.reset();
            return err;
        }

        nc::String stored_schema;
        const bool schema_changed = !_database->get_meta( "schema_version", stored_schema ) ||
                                    stored_schema != nc::String( nc::tools::ResourceCompileDatabase::SCHEMA_VERSION );

        nc::String fingerprint_value = _fingerprint;
        if (!fingerprint_value.empty()) {
            NC_LOG_INFO_C( nc::log::IO, "compiler fingerprint: provided via --compiler-fingerprint" );
        } else {
            fingerprint_value = compute_file_fingerprint( get_executable_path() );
            if (fingerprint_value.empty())
                NC_LOG_INFO_C(
                    nc::log::IO,
                    "compiler fingerprint unavailable; cache will not be invalidated when the compiler changes"
                );
            else
                NC_LOG_INFO_C( nc::log::IO, "compiler fingerprint: derived from executable" );
        }

        nc::String stored_fingerprint;
        const bool fingerprint_changed =
            !fingerprint_value.empty() && ( !_database->get_meta( "compiler_fingerprint", stored_fingerprint ) ||
                                            stored_fingerprint != fingerprint_value );

        if (schema_changed || fingerprint_changed) {
            const int cleared = _database->record_count();
            if (auto err = _database->clear_records(); NC_FAILED( err ))
                return err;

            NC_LOG_INFO_C(
                nc::log::IO, "compilation cache invalidated ({} record(s), {}); rebuilding on demand", cleared,
                schema_changed ? "schema changed" : "compiler changed"
            );
        } else {
            NC_LOG_INFO_C( nc::log::IO, "compilation cache valid ({} record(s))", _database->record_count() );
        }

        if (!fingerprint_value.empty()) {
            if (auto err = _database->set_meta( "compiler_fingerprint", fingerprint_value ); NC_FAILED( err ))
                return err;
        }
        if (auto err = _database->set_meta( "schema_version", nc::tools::ResourceCompileDatabase::SCHEMA_VERSION );
            NC_FAILED( err ))
            return err;

        NC_LOG_INFO_C(
            nc::log::IO, "compilation database opened: {} ({} record(s))", _db_path.c_str(), _database->record_count()
        );

        return nc::Error::OK;
    }

    static void set_binary_standard_streams()
    {
#if defined( _WIN32 )
        _setmode( _fileno( stdin ), _O_BINARY );
        _setmode( _fileno( stdout ), _O_BINARY );
#endif
    }

    nc::tools::ResourceCompileDatabase& get_database()
    {
        return _database ? *_database : _fallback_database;
    }

    ResourceCompileResult run_compile(
        const nc::tools::PlatformPath& p_source, const nc::tools::PlatformPath& p_source_root,
        const nc::tools::PlatformPath& p_output_root, bool p_force
    )
    {
        const auto start = std::chrono::steady_clock::now();

        ResourceCompileResult result;
        if (!_registry) {
            result.result      = nc::Error::ERR_NOT_CONFIGURED;
            result.diagnostics = "resource compiler registry is not initialized";
            return result;
        }

        if (p_source.empty()) {
            result.result      = nc::Error::ERR_INVALID_PARAMETER;
            result.diagnostics = "source file path is empty";
            return result;
        }

        auto descriptor = nc::Ref<nc::tools::ResourceCompileDescriptor>::create();
        if (nc::Error err = descriptor->load( p_source ); NC_FAILED( err )) {
            result.result      = err;
            result.diagnostics = descriptor->get_error_message();
            if (result.diagnostics.empty())
                result.diagnostics = nc::get_error_string( err );
            return result;
        }

        if (descriptor->get_resource_name().empty()) {
            result.result      = nc::Error::ERR_INVALID_PARAMETER;
            result.diagnostics = "missing resource type in descriptor sidecar for '";
            result.diagnostics += path_text( p_source );
            result.diagnostics += "'";
            return result;
        }

        auto compiler = _registry->find_compiler( descriptor->get_resource_name() );
        if (!compiler) {
            result.result      = nc::Error::ERR_NOT_SUPPORTED;
            result.diagnostics = "no compiler registered for resource type '";
            result.diagnostics += descriptor->get_resource_name();
            result.diagnostics += "'";
            return result;
        }

        nc::tools::ResourceCompileContext::Input input{
            .source_file = p_source, .source_root = p_source_root, .output_root = p_output_root
        };
        nc::tools::ResourceCompileContext context( input, get_database(), *_registry );
        context.force_compilation = p_force;

        compiler->perform_up_to_date_check( context );
        if (NC_FAILED( context.result )) {
            result.result      = context.result;
            result.diagnostics = context.diagnostics;
            return result;
        }

        if (!context.requires_compilation()) {
            result.result  = nc::Error::OK;
            result.skipped = true;
            if (context.is_valid())
                result.entry = to_nc_string( context.get_output_path().get_relative_path() );
            return result;
        }

        NC_LOG_INFO_C( nc::log::IO, "compiling: {}", path_text( p_source ).c_str() );
        compiler->compile( context );

        result.result = context.result;
        result.elapsed_ms =
            std::chrono::duration<double, std::milli>( std::chrono::steady_clock::now() - start ).count();
        result.diagnostics = context.diagnostics;
        if (context.is_valid())
            result.entry = to_nc_string( context.get_output_path().get_relative_path() );
        return result;
    }

    void compile_single()
    {
        const nc::tools::PlatformPath source_root = nc::tools::normalize_absolute( _source_root );
        const nc::tools::PlatformPath output_root = nc::tools::normalize_absolute( _output_root );
        const nc::tools::PlatformPath source      = resolve_source( path_from_string( _single_input ), source_root );

        const ResourceCompileResult outcome = run_compile( source, source_root, output_root, _force );

        if (NC_FAILED( outcome.result )) {
            nc::String detail = outcome.diagnostics;
            if (detail.empty())
                detail = nc::String( nc::get_error_string( outcome.result ) );
            nc::log::print_error(
                nc::String( std::format( "FAILED: {} ({})", _single_input.c_str(), detail.c_str() ).c_str() )
            );
            _context.exit_code = EXIT_FAILURE;
            return;
        }

        if (outcome.skipped) {
            nc::log::printf( "SKIP: {} (up to date, {:.1f} ms)", _single_input.c_str(), outcome.elapsed_ms );
        } else {
            nc::log::printf(
                "OK: {} -> {} ({:.1f} ms)", _single_input.c_str(),
                outcome.entry.empty() ? "<unknown>" : outcome.entry.c_str(), outcome.elapsed_ms
            );
        }

        _context.exit_code = EXIT_SUCCESS;
    }

    static void write_worker_frame( const nc::tools::WorkerFrame& p_frame )
    {
        nc::Blob bytes;
        nc::tools::encode_worker_frame( p_frame, bytes );

        std::fwrite( bytes.data(), 1, bytes.size(), stdout );
        std::fflush( stdout );
    }

    void run_worker_request( const nc::tools::WorkerCompileRequest& p_request )
    {
        nc::tools::WorkerCompileResult worker_result;
        worker_result.task_id = p_request.task_id;

        const nc::tools::PlatformPath source_root =
            nc::tools::normalize_absolute( nc::tools::PlatformPath( to_std_string( p_request.source_root ) ) );
        const nc::tools::PlatformPath output_root =
            nc::tools::normalize_absolute( nc::tools::PlatformPath( to_std_string( p_request.output_root ) ) );
        const nc::tools::PlatformPath source =
            resolve_source( nc::tools::PlatformPath( to_std_string( p_request.source ) ), source_root );

        const ResourceCompileResult outcome = run_compile( source, source_root, output_root, p_request.force );

        worker_result.result      = outcome.result;
        worker_result.skipped     = outcome.skipped;
        worker_result.diagnostics = outcome.diagnostics;

        nc::tools::WorkerFrame frame;
        frame.type   = nc::tools::WorkerMessageType::RESULT;
        frame.result = std::move( worker_result );
        write_worker_frame( frame );
    }

    static bool read_exact( void* p_data, size_t p_size )
    {
        auto* bytes = static_cast<uint8_t*>( p_data );
        while (p_size > 0) {
            const size_t read = std::fread( bytes, 1, p_size, stdin );
            if (read == 0)
                return false;

            bytes += read;
            p_size -= read;
        }
        return true;
    }

    void worker_reader_loop()
    {
        // A persistent worker must block only until a complete frame arrives.
        // Reading a fixed chunk would stall on Windows pipes until the buffer
        // fills, so the frame header and payload are read exactly.
        for (;;) {
            uint8_t header[nc::tools::FRAME_HEADER_SIZE];
            if (!read_exact( header, sizeof( header ) ))
                break;

            if (std::memcmp( header, "NCA1", 4 ) != 0) {
                nc::log::print_error( "worker: malformed frame header on stdin" );
                break;
            }

            const uint32_t payload_size =
                static_cast<uint32_t>( header[4] ) | ( static_cast<uint32_t>( header[5] ) << 8 ) |
                ( static_cast<uint32_t>( header[6] ) << 16 ) | ( static_cast<uint32_t>( header[7] ) << 24 );

            if (payload_size > nc::tools::FRAME_MAX_PAYLOAD) {
                nc::log::print_error(
                    nc::String( std::format( "worker: frame too large ({})", payload_size ).c_str() )
                );
                break;
            }

            nc::Blob payload( payload_size );
            if (payload_size > 0 && !read_exact( payload.data(), payload_size ))
                break;

            nc::tools::WorkerFrame frame;
            if (!nc::tools::decode_worker_frame(
                    reinterpret_cast<const uint8_t*>( payload.data() ), payload_size, frame
                )) {
                nc::log::print_error( "worker: malformed frame payload" );
                continue;
            }

            const bool is_quit = frame.type == nc::tools::WorkerMessageType::QUIT;

            {
                std::lock_guard<std::mutex> lock( _queue_mutex );
                _worker_queue.push_back( std::move( frame ) );
            }

            if (is_quit)
                break;
        }

        _worker_input_closed.store( true, std::memory_order_relaxed );
    }

    bool update_worker()
    {
        nc::tools::WorkerFrame frame;
        bool has_frame = false;

        {
            std::lock_guard<std::mutex> lock( _queue_mutex );
            if (!_worker_queue.empty()) {
                frame = std::move( _worker_queue.front() );
                _worker_queue.erase( _worker_queue.begin() );
                has_frame = true;
            }
        }

        if (!has_frame) {
            if (_worker_input_closed.load( std::memory_order_relaxed )) {
                _context.exit_code = EXIT_SUCCESS;
                return true;
            }
            return false;
        }

        if (frame.type == nc::tools::WorkerMessageType::QUIT) {
            _context.exit_code = EXIT_SUCCESS;
            return true;
        }

        if (frame.type == nc::tools::WorkerMessageType::COMPILE)
            run_worker_request( frame.compile );

        return false;
    }

private:
    nc::Ptr<nc::tools::ResourceCompilerRegistry> _registry;
    nc::Ptr<nc::tools::ResourceCompileDatabase> _database;
    nc::tools::ResourceCompileDatabase _fallback_database;

    nc::String _single_input;
    nc::String _db_path;
    nc::String _fingerprint;
    nc::tools::PlatformPath _source_root;
    nc::tools::PlatformPath _output_root;

    bool _force     = false;
    bool _is_quiet  = false;
    bool _is_worker = false;

    std::thread _reader_thread;
    std::mutex _queue_mutex;
    nc::DynamicArray<nc::tools::WorkerFrame> _worker_queue;
    std::atomic_bool _worker_input_closed{ false };
};

int main( int argc, char* argv[] )
{
    ResourceCompilerApp app( argc, argv );
    APP_RUN( app )
}
