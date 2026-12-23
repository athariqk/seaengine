// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: game_world.h

#pragma once

#include <ncore/object/object_info.h>
#include <ncore/utils/log.h>

#include "app_context.h"

namespace nc {

class Application;

/**
 * @brief The game world for an application.
 *
 * Derived classes should implement the specific behavior of the game world.
 */
class NCAPI IGameWorld : public Object {
    NCLASS( IGameWorld, Object )

public:
    IGameWorld() = default;

    // Lifecycle hooks

    /**
     * @brief Called once before the first tick.
     */
    virtual void on_ready() = 0;

    /**
     * @brief Called at a fixed timestep, ideal for physics and deterministic updates.
     *
     * Return false to continue the main loop.
     */
    virtual bool on_fixed_update( double p_delta ) = 0;

    /**
     * @brief Called at a variable timestep, ideal for non-deterministic updates.
     *
     * Return false to continue the main loop.
     */
    virtual bool on_variable_update( double p_delta ) = 0;

    /**
     * @brief Called once when the world is being destroyed, ideal for cleanup.
     */
    virtual void on_exit() = 0;

    /**
     * @brief Requests the world to quit at the next update tick.
     */
    void request_quit( int p_exit_code = 0 )
    {
        _wants_to_quit = true;
        if (_app_ctx)
            _app_ctx->exit_code = p_exit_code;
        NC_LOG_DEBUG( "Quit requested" );
    }

    /**
     * @brief Returns true if quit has been requested.
     */
    bool is_quit_requested() const
    {
        return _wants_to_quit;
    }

    /**
     * @brief Get current state of the running application.
     */
    AppContext* get_app_ctx() const
    {
        return _app_ctx;
    }

protected:
    friend class GameApplication;
    AppContext* _app_ctx = nullptr; // the running application state.
    bool _wants_to_quit  = false;
};

} // namespace nc
