// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: application.h

#pragma once

#include <ncore/types/typedb.h>
#include <ncore/utils/command_line_parser.h>
#include <ncore/utils/config.h>
#include <ncore/utils/log.h>

#include "app_context.h"

namespace nc {

class IGameWorld;
class EventBus;
class OperatingSystemService;
class RenderDevice;
class InputService;

namespace cfg {

struct NCAPI Log {
    NC_PROPERTY() int level = 0;
    NC_PROPERTY() String file_path;
    NC_PROPERTY() String overrides;
};

} // namespace cfg

/**
 * @brief The entry point for applications.
 *
 * This class handles app initialization, OS event polling, and cleanup.
 *
 * You may override this to implement custom app behavior.
 */
class NCAPI Application {
public:
    Application( const AppDesc& p_desc );
    virtual ~Application();

    Application( const Application& )            = delete;
    Application& operator=( const Application& ) = delete;

    /**
     * @brief Sets up the application, initializing important subsystems.
     * @return OK on success, or an error code on failure.
     */
    Error init();

    /**
     * @brief Runs the main loop until the end.
     */
    void run();

    void finish();

    StringView get_version_string() const NC_LIFETIME_BOUND;

    /**
     * @brief Read-only access to the application's current state.
     */
    const AppContext& get_app_ctx() const NC_LIFETIME_BOUND;

    const cfg::Log& get_log_cfg() const NC_LIFETIME_BOUND;

    /**
     * @brief Returns the parsed command-line arguments.
     */
    CommandLineParser& get_args() NC_LIFETIME_BOUND;

    int get_exit_code() const;

protected:
    /**
     * @brief Register IServices to be used by the application.
     *
     * Called once before services initialization.
     *
     * This can be overridden to register custom services.
     *
     * @return OK by default.
     */
    virtual Error on_register();

    // App lifecycle hooks

    /**
     * @brief Called once after services init.
     */
    virtual Error on_init();
    virtual bool on_fixed_update( double p_delta_time );    // Return false to continue the main loop.
    virtual bool on_variable_update( double p_delta_time ); // Return false to continue the main loop.
    virtual void on_finish();

private:
    void process_events();

protected:
    AppContext _context; // Current application state.
    cfg::Log _log_cfg;
    uint32_t _splash;    // ID of a window that is shown for the duration of app init.
    OperatingSystemService* _os = nullptr;

private:
    CommandLineParser _parsed_args;
    char _version_str[64];
};

/**
 * @brief The entry point for game applications.
 *
 * This class drives the game world.
 */
class NCAPI GameApplication : public Application {
public:
    GameApplication( const AppDesc& p_desc );
    ~GameApplication() override;

    GameApplication( const GameApplication& )            = delete;
    GameApplication& operator=( const GameApplication& ) = delete;

    Error on_register() override;

    /**
     * @brief Creates initial game world instance.
     * By default, this creates a new Scene.
     */
    virtual Ptr<IGameWorld> create_world();

protected:
    Error on_init() override;
    bool on_fixed_update( double p_delta_time ) override;
    bool on_variable_update( double p_delta_time ) override;
    void on_finish() override;

protected:
    Ptr<IGameWorld> _game_world; // the current active game world.
    EventBus* _events    = nullptr;
    InputService* _input = nullptr;
};

} // namespace nc

/**
 * @brief Writes the full application lifecycle boilerplate.
 */
#define APP_RUN( app_object )                                                                                          \
    if (auto e = app_object.init(); NC_FAILED( e )) {                                                                  \
        auto reason = std::format(                                                                                     \
            "Startup failed: {} ({})", nc::get_error_string( e ), nc::TypeDB::get()->get_enum_name( &e )               \
        );                                                                                                             \
        nc::log::print_error( reason.c_str() );                                                                        \
        nc::log::flush();                                                                                              \
        app_object.finish();                                                                                           \
        return static_cast<int>( e );                                                                                  \
    }                                                                                                                  \
    app_object.run();                                                                                                  \
    app_object.finish();                                                                                               \
    return app_object.get_exit_code();
