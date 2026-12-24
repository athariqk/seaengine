// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: application.cpp

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <ranges>
#include <sstream>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_init.h>

#include <ncore/application.h>
#include <ncore/filesystem/filesystem.h>
#include <ncore/foundation/memory.h>
#include <ncore/game_world.h>
#include <ncore/object/reference.h>
#include <ncore/runtime/register_base_types.h>
#include <ncore/runtime/scene.h>
#include <ncore/services/audio/audio_service.h>
#include <ncore/services/events/event_bus.h>
#include <ncore/services/io/input_service.h>
#include <ncore/services/io/resource_loader.h>
#include <ncore/services/io/resource_saver.h>
#include <ncore/services/servicedb.h>
#include <ncore/services/video/render_service.h>
#include <ncore/services/video/window_service.h>
#include <ncore/utils/assert.h>
#include <ncore/utils/config.h>
#include <ncore/utils/error_mapper.h>
#include <ncore/utils/log.h>
#include <utils/logger/logger.h>
#include <utils/logger/sink.h>
#include <utils/profiler.h>

namespace nc {

Application::Application( const AppDesc& p_desc )
{
    _context.app_desc = p_desc;

    char ver_temp[64];
    p_desc.version.get_formatted( ver_temp, sizeof( ver_temp ) );
    std::copy( std::begin( ver_temp ), std::end( ver_temp ), std::begin( _version_str ) );
}

Application::~Application()
{
    NC_ASSERT_MSG( !_context.is_running, "Application was destroyed while it is still running!" );
}

Error Application::init()
{
    NC_ZONE_COLOR( "Application::init", NC_COLOR_APP )

    register_base_types();
    TypeDB::get()->initialize();
    register_resource_types();

    auto& app_desc = _context.app_desc;

    // let the app run normally even if args are invalid.
    _parsed_args.parse( app_desc.argc, app_desc.argv );
    _context.args = &_parsed_args;

    const auto argv0 = app_desc.argc > 0 ? app_desc.argv[0] : nullptr;
    std::error_code data_dir_ec;
    const std::string data_dir = std::filesystem::canonical( "./data", data_dir_ec ).string();
    if (data_dir_ec) {
        return normalize_error( data_dir_ec );
    }
    std::string user_dir;
    if (app_desc.user_dir) {
        user_dir = std::filesystem::weakly_canonical( app_desc.user_dir ).string();
        std::error_code ec;
        std::filesystem::create_directories( user_dir, ec ); // make sure user-specified dir exist
        if (ec) {
            return normalize_error( ec );
        }
    } else {
        user_dir = SDL_GetPrefPath( app_desc.org_name, app_desc.name ); // SDL already create the dirs automatically
    }
    if (auto err = FileSystem::get()->init( argv0, data_dir.c_str(), user_dir.c_str() ); NC_FAILED( err )) {
        // TODO: what's the best way to report that filesystem has failed???
        // "Failed to initialize the filesystem: {} ({})", get_error_string( err ), TypeDB::get()->get_enum_name( &err )
        return err;
    }

    _context.config = Ref<ConfigFile>::create();
    Error cfg_error = Error::FAIL;
    if (app_desc.config_file) {
        cfg_error = _context.config->load( app_desc.config_file );
        _context.config->read( _log_cfg );
    }

    const auto file_sink = Ref<log::FileSink>::create( _log_cfg.file_path );
    if (file_sink->is_open()) {
        // when the config is what failed, the file log is the only place the reason will survive.
        Logger::get()->add_sink( file_sink );
    }

    log::Level min_lvl = log::Level( _log_cfg.level );
    if (!_log_cfg.overrides.empty()) {
        std::istringstream stream( _log_cfg.overrides );
        std::string pair;
        while (std::getline( stream, pair, ',' )) {
            auto sep = pair.find( ':' );
            if (sep != std::string::npos) {
                auto cat = pair.substr( 0, sep );
                auto lvl = std::stoi( pair.substr( sep + 1 ) );
                Logger::get()->set_level( cat, log::Level( lvl ) );
                if (lvl < static_cast<int>( min_lvl ))
                    min_lvl = log::Level( lvl );
            }
        }
    }
    log::set_min_level( min_lvl );

    if (NC_FAILED( cfg_error )) {
        if (_context.config->has_error()) {
            NC_LOG_WARN(
                "Config file '{}' failed to load: {}", str::or_null( app_desc.config_file ),
                _context.config->get_error_message()
            );
        }
        NC_LOG_WARN( "Config falling back to using defaults" );
    } else {
        NC_LOG_INFO( "Config file '{}' loaded.", app_desc.config_file );
    }

    if (!file_sink || !file_sink->is_open()) {
        NC_LOG_WARN(
            "Failed to open log file on path: '{}', logs will not be written to disk",
            str::or_null( _log_cfg.file_path )
        );
    } else {
        NC_LOG_INFO( "Log file path='{}'", _log_cfg.file_path );
    }

    if (auto err = on_register(); NC_FAILED( err ))
        return err;

    for (auto s : _context.services.view()) {
        NC_LOG_DEBUG( "Initializing service: {}", s->get_class_name() );
        if (auto e = _context.services.init( s, _context.config ); NC_FAILED( e )) {
            NC_LOG_ERROR(
                "{} - service init FAIL: {} ({})", s->get_class_name(), get_error_string( e ),
                TypeDB::get()->get_enum_name( &e )
            );
            continue;
        }

        if (s->is_a<WindowService>()) {
            auto wins = static_cast<WindowService*>( s );
            if (!app_desc.icon_png.empty()) {
                wins->set_default_icon_png( app_desc.icon_png );
            }
            if (!app_desc.splash_bmp.empty()) {
                // show splash screen for the rest of the init
                _splash =
                    wins->window_create( WindowService::WINDOW_FLAG_BORDERLESS | WindowService::WINDOW_FLAG_UTILITY );
                wins->window_set_resolution( _splash, Vec2i( 868, 579 ) ); // TODO: standardize splash size
                wins->window_set_centered( _splash );
                wins->window_set_visible( _splash, true );
                wins->window_surface_blit_bmp( _splash, _context.app_desc.splash_bmp );
                wins->window_surface_update( _splash );
            }
        }
    }

    if (auto err = on_init(); NC_FAILED( err ))
        return err;

    NC_LOG_TRACE( "Application::init OK" );

    return Error::OK;
}

static void throttle_framerate( std::chrono::steady_clock::time_point& p_cur_time, double p_target_frame_time )
{
    NC_ZONE_NAMED( "Application::throttle_framerate" )

    auto frame_end_time      = std::chrono::steady_clock::now();
    double actual_frame_time = std::chrono::duration<double>( frame_end_time - p_cur_time ).count();
    if (actual_frame_time < p_target_frame_time) {
        double sleep_duration = p_target_frame_time - actual_frame_time;
        std::this_thread::sleep_for( std::chrono::duration<double>( sleep_duration ) );
    }
}

void Application::run()
{
    constexpr double FIXED_DT        = 1.0 / 60.0;
    constexpr double MAX_ACCUMULATOR = FIXED_DT * 5.0;

    constexpr double TARGET_FPS        = 120.0;
    constexpr double TARGET_FRAME_TIME = 1.0 / TARGET_FPS;

    auto last_time     = std::chrono::high_resolution_clock::now();
    double accumulator = 0.0;

    _context.is_running = true;
    while (_context.is_running) {
        auto cur_time       = std::chrono::high_resolution_clock::now();
        _context.delta_time = std::chrono::duration<double>( cur_time - last_time ).count();
        last_time           = cur_time;

        if (_context.delta_time > MAX_ACCUMULATOR)
            _context.delta_time = MAX_ACCUMULATOR;

        accumulator += _context.delta_time;

        process_events();

        while (accumulator >= FIXED_DT) {
            NC_ZONE_NAMED( "Application::run::fixed_update" )
            if (on_fixed_update( FIXED_DT )) {
                break;
            }
            accumulator -= FIXED_DT;
            _context.ticks++;
        }

        {
            NC_ZONE_NAMED( "Application::run::variable_update" )
            if (on_variable_update( _context.delta_time )) {
                break;
            }
        }

        if (_window && _splash) {
            _window->window_pop( _splash );
            _splash = 0;
        }

        throttle_framerate( cur_time, TARGET_FRAME_TIME );

        NC_FRAME_MARK;
    }

    _context.is_running = false;
}

void Application::finish()
{
    NC_FAIL_MSG_RET( !_context.is_running, "Application::finish() called while still running" );

    NC_ZONE_COLOR( "Application::finish", NC_COLOR_APP )

    on_finish();

    if (_window && _splash) {
        // a fatal error probably happened during splash screen.
        _window->window_pop( _splash );
        _splash = 0;
    }

    _context.services.clear();

    Logger::get()->shutdown();
    FileSystem::get()->shutdown();
    TypeDB::get()->shutdown();

    SDL_Quit();
}

StringView Application::get_version_string() const
{
    return _version_str;
}

void Application::process_events()
{
    NC_ZONE_NAMED( "Application::process_events" )

    SDL_PumpEvents();

    SDL_Event quit_event;
    while (SDL_PeepEvents( &quit_event, 1, SDL_GETEVENT, SDL_EVENT_QUIT, SDL_EVENT_QUIT ) > 0) {
        _context.is_running = false;
        _context.exit_code  = EXIT_SUCCESS; // should this be EXIT_FAILURE?
    }
}

Error Application::on_register()
{
    NC_ZONE_NAMED( "Application::on_register" )

    _window = _context.services.provide<WindowService>();

    return Error::OK;
}

const AppContext& Application::get_app_ctx() const
{
    return _context;
}

const cfg::Log& Application::get_log_cfg() const
{
    return _log_cfg;
}

CommandLineParser& Application::get_args()
{
    return _parsed_args;
}

int Application::get_exit_code() const
{
    return _context.exit_code;
}

Error Application::on_init()
{
    return Error::OK;
}

bool Application::on_fixed_update( double p_delta_time )
{
    return true;
}

bool Application::on_variable_update( double p_delta_time )
{
    return true;
}

void Application::on_finish() {}

//------------------------------------------------------------------------------

GameApplication::GameApplication( const AppDesc& p_desc ) : Application( p_desc ) {}

GameApplication::~GameApplication() = default;

Error GameApplication::on_init()
{
    _game_world = create_world();

    _game_world->_app_ctx = &_context;
    _game_world->on_ready();

    return Error::OK;
}

bool GameApplication::on_fixed_update( double p_delta_time )
{
    if (_game_world)
        return _game_world->on_fixed_update( p_delta_time );
    return true; // TODO: handle missing world
}

bool GameApplication::on_variable_update( double p_delta_time )
{
    if (_game_world)
        return _game_world->on_variable_update( p_delta_time );
    return true; // TODO: handle missing world
}

void GameApplication::on_finish()
{
    if (_game_world) {
        NC_LOG_TRACE( "IGameWorld::on_exit" );
        _game_world->on_exit();
        _game_world.reset(); // destroy world's heap allocations right here.
    }
}

Error GameApplication::on_register()
{
    Application::on_register();

    _events = _context.services.provide<EventBus>();
    _context.services.provide<ResourceLoader>( &_context );
    _context.services.provide<ResourceSaver>();
    _input    = _context.services.provide<InputService>();
    _renderer = _context.services.provide<RenderService>();
    _context.services.provide<AudioService>();

    return Error::OK;
}

Ptr<IGameWorld> GameApplication::create_world()
{
    return std::make_unique<Scene>();
}

} // namespace nc
