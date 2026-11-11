// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: components.h - SeaEngine gameplay ECS components

#pragma once

#include <ncore/runtime/ecs/ecs_component.h>

namespace sea {

NC_COMPONENT( PlayerFlyCamComponent )
{
    REFLECT float speed             = 100.0f; // scales direction - units/s.
    REFLECT float min_speed         = 5.0f;
    REFLECT float max_speed         = 1000.0f;
    REFLECT float roll_rate         = 65.0f; // deg/s.
    REFLECT float mouse_sensitivity = 0.15f; // deg/px.
    REFLECT float speed_shift_rate  = 10.0f;
    REFLECT float delta_speed       = 0.0f;
};

} // namespace sea
