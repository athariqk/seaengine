// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: aabb.h

#pragma once

#include "vector.h"

namespace nc {

struct NCAPI AABB {
    NC_PROPERTY() Vec3f min = { 0.0f, 0.0f, 0.0f };
    NC_PROPERTY() Vec3f max = { 0.0f, 0.0f, 0.0f };

    AABB() = default;
    AABB( const Vec3f& p_min, const Vec3f& p_max ) : min( p_min ), max( p_max ) {}
};

} // namespace nc
