// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: components.h - SeaEngine gameplay ECS components

#pragma once

#include <ncore/runtime/ecs/ecs_component.h>
#include <ncore/runtime/resources/material.h>
#include <ncore/structs/color.h>
#include <ncore/structs/rid.h>

namespace sea {

/**
 * @brief Fullscreen canvas veil, drawn above every other canvas item.
 *
 * `fade` is coverage in 0..1, evaluated from `elapsed / duration` with smoothstep.
 * 1 is fully veiled. 0 skips the draw. The system overwrites it each tick.
 * `color.rgb` is the veil. `color.a` is ignored.
 * `duration` is how long the startup curve takes to reach 0. 0 disables it.
 * Inspector edits are the tweak surface. Nothing here is read from settings.cfg.
 */
NC_COMPONENT( ScreenFadeComponent )
{
    NC_PROPERTY()
    float fade = 1.0f;

    NC_PROPERTY()
    float duration = 1.2f;

    /**
     * @brief Curve clock, in seconds. Coverage is smoothstep of elapsed/duration.
     */
    NC_PROPERTY()
    float elapsed = 0.0f;

    NC_PROPERTY()
    nc::Color color = nc::Color( 0, 0, 0, 255 );
};

NC_COMPONENT( PlayerFlyCamComponent )
{
    NC_PROPERTY()
    float speed = 100.0f; // scales direction - units/s.

    NC_PROPERTY()
    float min_speed = 5.0f;

    NC_PROPERTY()
    float max_speed = 1000.0f;

    NC_PROPERTY()
    float roll_rate = 65.0f; // deg/s.

    NC_PROPERTY()
    float mouse_sensitivity = 0.15f; // deg/px.

    NC_PROPERTY()
    float speed_shift_rate = 10.0f;

    NC_PROPERTY()
    float delta_speed = 0.0f;
};

} // namespace sea
