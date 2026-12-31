// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: color.h - color structure definition

#pragma once

#include <ncore/typedefs.h>

#include "../types/types.h"
#include "vector.h"

namespace nc {

/**
 * @brief RGBA color.
 */
struct NCAPI Color {
    NC_PROPERTY() uint8_t r = 0;
    NC_PROPERTY() uint8_t g = 0;
    NC_PROPERTY() uint8_t b = 0;
    NC_PROPERTY() uint8_t a = 0;

    Color() = default;
    Color( uint8_t R, uint8_t G, uint8_t B, uint8_t A ) : r( R ), g( G ), b( B ), a( A ) {}
    Color( uint32_t hex, uint8_t alpha = 200 );

    static Color unpack( uint32_t hex, uint8_t alpha = 200 );

    uint32_t pack() const;
    Vec4f normalize() const;
    // sRGB-encoded bytes decoded to linear-light RGB, alpha kept linear.
    Vec4f to_linear() const;

    bool operator==( const Color& other ) const;
    bool operator!=( const Color& other ) const;
};

} // namespace nc
