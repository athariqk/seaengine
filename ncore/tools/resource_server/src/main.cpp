// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: main.cpp - entry point for the asset server tool

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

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
#include <ncore/utils/command_line_parser.h>
#include <ncore/utils/log.h>
#include <ncore_tools/resources/server_protocol.h>

#include "resource_server.h"

#define TOOL_NAME       "NCORE framework - Resource Server Tool"
#define TOOL_SHORT_NAME "resourced"

#if defined( _WIN32 )
static std::atomic_bool g_stop_requested = false;

static BOOL WINAPI console_ctrl_handler( DWORD p_type )
{
    switch (p_type) {
        case CTRL_C_EVENT:
        case CTRL_BREAK_EVENT:
        case CTRL_CLOSE_EVENT:
        case CTRL_LOGOFF_EVENT:
        case CTRL_SHUTDOWN_EVENT:
            g_stop_requested.store( true, std::memory_order_relaxed );
            return TRUE;
        default:
            return FALSE;
    }
}
#endif

namespace {

/**
 * @brief Directory that contains the running executable, or empty on failure.
 */
std::filesystem::path get_executable_directory()
{
#if defined( _WIN32 )
    wchar_t buffer[MAX_PATH];
    const DWORD length = GetModuleFileNameW( nullptr, buffer, MAX_PATH );
    if (length == 0 || length == MAX_PATH)
        return {};

    std::error_code ec;
    const auto directory = std::filesystem::path( buffer, buffer + length ).parent_path();
    return std::filesystem::weakly_canonical( directory, ec );
#else
    return {};
#endif
}

/**
 * @brief Resolve a compiler path against CWD first, then the executable directory.
 */
std::filesystem::path resolve_compiler_path( const std::filesystem::path& p_compiler )
{
    std::error_code ec;

    if (p_compiler.is_absolute())
        return p_compiler;

    if (std::filesystem::is_regular_file( p_compiler, ec ))
        return std::filesystem::absolute( p_compiler );

    const auto exe_dir = get_executable_directory();
    if (!exe_dir.empty()) {
        const auto candidate = exe_dir / p_compiler;
        if (std::filesystem::is_regular_file( candidate, ec ))
            return candidate;
    }

    // Let ResourceServer::init() produce the missing-file error.
    return p_compiler;
}

} // namespace

class ResourceServerApp : public nc::Application {
public:
    ResourceServerApp( int p_argc, char* p_argv[] ) :
        nc::Application(
            nc::AppDesc{
                .name     = TOOL_SHORT_NAME,
                .user_dir = "./.temp/", // <cwd>/.temp/
                .version  = nc::AppVersion{ .major = 0, .minor = 1, .patch = 0 },
                .argc     = p_argc,
                .argv     = p_argv
            }
        )
    {
        get_args().add_optional_string(
            "root", "source data root to watch (default: ../../../../seaengine/data)", "../../../../seaengine/data"
        );
        get_args().add_optional_string(
            "outdir", "loose compiled output root, next to the .pak files (default: data)", "data"
        );
        get_args().add_optional_string(
            "compiler", "path to the ncore-resourcec executable (default: ncore-resourcec.exe)", "ncore-resourcec.exe"
        );
        get_args().add_optional_string( "db", "compilation database path (default: <outdir>/asset_cache.db)" );
        get_args().add_optional_int( "workers", "number of concurrent compile workers (1-16)", 2 );
        get_args().add_optional_float( "debounce", "seconds used to coalesce a save burst", 0.15f );
        get_args().add_optional_bool( "compile-all", "compile every supported source once at startup" );
        get_args().add_optional_bool( "force", "rebuild every source, ignoring the compilation cache" );
        get_args().add_optional_bool( "ipc", "serve the framed stdio protocol for an editor host" );
        get_args().add_optional_bool( "quiet", "set minimum log level to Error" );

        nc::log::set_pattern( "[" TOOL_SHORT_NAME "] %v" );
        nc::log::set_min_level( get_args().get_bool( "quiet" ) ? nc::log::Level::Error : nc::log::Level::Info );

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

        _ipc = get_args().get_bool( "ipc" );
        if (_ipc)
            set_binary_standard_streams();

        // headless
        _server = _context.services.provide<nc::ResourceServer>();

        nc::ResourceServer::Settings s;
        s.source_root      = get_args().get_string( "root" );
        s.output_root      = get_args().get_string( "outdir" );
        s.compiler_path    = resolve_compiler_path( get_args().get_string( "compiler" ) ).string();
        s.db_path          = get_args().get_string( "db" );
        s.workers          = static_cast<int>( get_args().get_int( "workers" ) );
        s.debounce_seconds = get_args().get_float( "debounce" );
        s.force            = get_args().get_bool( "force" );
        _context.config->write( s );

        return nc::Error::OK;
    }

    nc::Error on_init() override
    {
        if (auto err = _context.services.get_error( _server ); NC_FAILED( err )) {
            if (_ipc) {
                nc::tools::ServerFrame fatal;
                fatal.type                = nc::tools::ServerMessageType::FATAL;
                const nc::StringView text = nc::get_error_string( err );
                fatal.fatal.message       = nc::String( text.data(), text.size() );
                write_frame( fatal );
            }
            return err;
        }

        if (_ipc) {
            nc::tools::ServerFrame hello;
            hello.type          = nc::tools::ServerMessageType::HELLO;
            hello.hello.version = nc::tools::SERVER_PROTOCOL_VERSION;
            write_frame( hello );

            write_sources();

            _reader_thread = std::thread( [this] { ipc_reader_loop(); } );
        }

        if (get_args().get_bool( "compile-all" ))
            _server->request_compile_all();

        return nc::Error::OK;
    }

    bool on_variable_update( double p_delta_time ) override
    {
#if defined( _WIN32 )
        if (g_stop_requested.load( std::memory_order_relaxed )) {
            _context.exit_code = EXIT_SUCCESS;
            return true;
        }
#endif

        if (!_server)
            return true;

        if (_ipc) {
            if (process_ipc_commands()) {
                _context.exit_code = EXIT_SUCCESS;
                return true;
            }
        }

        // The watcher can stop itself on an unrecoverable OS error,
        // nothing left for the daemon to do in that case.
        if (_server->is_running() && !_server->is_watching()) {
            nc::log::print_error( "Resource server stopped watching, exiting" );
            if (_ipc) {
                nc::tools::ServerFrame fatal;
                fatal.type          = nc::tools::ServerMessageType::FATAL;
                fatal.fatal.message = "resource server stopped watching";
                write_frame( fatal );
            }
            _context.exit_code = EXIT_FAILURE;
            return true;
        }

        _server->update( _ipc ? 0.0 : p_delta_time );

        if (_ipc)
            flush_events();

        return false;
    }

    void on_finish() override
    {
        if (_reader_thread.joinable())
            _reader_thread.join();
    }

private:
    static void set_binary_standard_streams()
    {
#if defined( _WIN32 )
        _setmode( _fileno( stdin ), _O_BINARY );
        _setmode( _fileno( stdout ), _O_BINARY );
#endif
    }

    static void write_frame( const nc::tools::ServerFrame& p_frame )
    {
        nc::Blob bytes;
        nc::tools::encode_server_frame( p_frame, bytes );

        std::fwrite( bytes.data(), 1, bytes.size(), stdout );
        std::fflush( stdout );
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

    void ipc_reader_loop()
    {
        for (;;) {
            uint8_t header[nc::tools::SERVER_FRAME_HEADER_SIZE];
            if (!read_exact( header, sizeof( header ) ))
                break;

            if (std::memcmp( header, "NCD1", 4 ) != 0) {
                nc::log::print_error( "ipc: malformed frame header on stdin" );
                break;
            }

            const uint32_t payload_size =
                static_cast<uint32_t>( header[4] ) | ( static_cast<uint32_t>( header[5] ) << 8 ) |
                ( static_cast<uint32_t>( header[6] ) << 16 ) | ( static_cast<uint32_t>( header[7] ) << 24 );
            if (payload_size > nc::tools::SERVER_FRAME_MAX_PAYLOAD) {
                nc::log::print_error( "ipc: frame too large on stdin" );
                break;
            }

            nc::Blob payload( payload_size );
            if (payload_size > 0 && !read_exact( payload.data(), payload_size ))
                break;

            nc::tools::ServerFrame frame;
            if (!nc::tools::decode_server_frame(
                    reinterpret_cast<const uint8_t*>( payload.data() ), payload_size, frame
                )) {
                nc::log::print_error( "ipc: malformed frame payload on stdin" );
                continue;
            }

            const bool quit = frame.type == nc::tools::ServerMessageType::QUIT;
            {
                const std::lock_guard<std::mutex> lock( _command_mutex );
                _commands.emplace_back( std::move( frame ) );
            }
            if (quit)
                break;
        }
    }

    bool process_ipc_commands()
    {
        std::vector<nc::tools::ServerFrame> commands;
        {
            const std::lock_guard<std::mutex> lock( _command_mutex );
            commands.swap( _commands );
        }

        for (const nc::tools::ServerFrame& command : commands) {
            switch (command.type) {
                case nc::tools::ServerMessageType::COMPILE:
                    if (_server)
                        _server->request_compile(
                            command.compile.key, nc::RequestOrigin::MANUAL, command.compile.force
                        );
                    break;

                case nc::tools::ServerMessageType::COMPILE_ALL:
                    if (_server)
                        _server->request_compile_all( command.compile_all.force );
                    break;

                case nc::tools::ServerMessageType::QUIT:
                    return true;

                default:
                    break;
            }
        }

        return false;
    }

    void write_sources()
    {
        nc::tools::ServerFrame sources;
        sources.type = nc::tools::ServerMessageType::SOURCES;
        if (_server)
            sources.sources.keys = _server->get_sources();
        write_frame( sources );
    }

    void flush_events()
    {
        if (!_server)
            return;

        nc::ResourceServer::Event event;
        while (_server->pop_event( event )) {
            switch (event.type) {
                case nc::ResourceServer::Event::Type::COMPILE_STARTED: {
                    nc::tools::ServerFrame frame;
                    frame.type        = nc::tools::ServerMessageType::COMPILE_STARTED;
                    frame.started.key = std::move( event.key );
                    write_frame( frame );
                    break;
                }

                case nc::ResourceServer::Event::Type::COMPILE_FINISHED: {
                    nc::tools::ServerFrame frame;
                    frame.type                 = nc::tools::ServerMessageType::COMPILE_FINISHED;
                    frame.finished.key         = std::move( event.key );
                    frame.finished.output      = std::move( event.output );
                    frame.finished.success     = event.success;
                    frame.finished.skipped     = event.skipped;
                    frame.finished.diagnostics = std::move( event.diagnostics );
                    write_frame( frame );
                    break;
                }

                case nc::ResourceServer::Event::Type::SOURCES_CHANGED: {
                    nc::tools::ServerFrame frame;
                    frame.type         = nc::tools::ServerMessageType::SOURCES;
                    frame.sources.keys = std::move( event.sources );
                    write_frame( frame );
                    break;
                }
            }
        }
    }

private:
    nc::ResourceServer* _server = nullptr;
    bool _ipc                   = false;

    std::thread _reader_thread;
    std::mutex _command_mutex;
    std::vector<nc::tools::ServerFrame> _commands;
};

int main( int argc, char* argv[] )
{
#if defined( _WIN32 )
    SetConsoleCtrlHandler( console_ctrl_handler, TRUE );
#endif

    ResourceServerApp app( argc, argv );
    APP_RUN( app )
}
