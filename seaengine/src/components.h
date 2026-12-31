// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: components.h - SeaEngine gameplay ECS components

#pragma once

#include <ncore/runtime/ecs/ecs_component.h>
#include <ncore/structs/color.h>

/**
 * @brief Controls a screen fade behavior.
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

NC_COMPONENT( PostProcessComponent )
{
    NC_PROPERTY()
    float bloom_threshold = 1.0f;

    NC_PROPERTY()
    float bloom_knee = 0.5f;

    NC_PROPERTY()
    float bloom_radius = 1.5f;

    NC_PROPERTY()
    float bloom_intensity = 0.35f;

    NC_PROPERTY()
    float exposure = 1.0f;

    NC_PROPERTY()
    bool fog_enabled = true;

    NC_PROPERTY()
    float fog_density = 6.0e-5f;

    NC_PROPERTY()
    float fog_falloff = 5.0e-4f;

    NC_PROPERTY()
    nc::Color fog_ambient = nc::Color( 165, 185, 195, 255 );
};

NC_COMPONENT( PlayerFlyCamComponent )
{
    NC_PROPERTY()
    float speed = 100.0f; // scales direction - units/s.

    NC_PROPERTY()
    float min_speed = 5.0f;

    NC_PROPERTY()
    float max_speed = 10000.0f;

    NC_PROPERTY()
    float roll_rate = 65.0f; // deg/s.

    NC_PROPERTY()
    float mouse_sensitivity = 0.15f; // deg/px.

    NC_PROPERTY()
    float speed_shift_rate = 15.0f;

    NC_PROPERTY()
    float delta_speed = 0.0f;
};
