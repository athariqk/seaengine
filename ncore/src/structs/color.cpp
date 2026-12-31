// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: color.cpp

#include <ncore/structs/color.h>

#include <cmath>

namespace nc {

Color::Color( uint32_t hex, uint8_t alpha )
{
    unpack( hex, alpha );
}

Color Color::unpack( uint32_t hex, uint8_t alpha )
{
    return {
        static_cast<uint8_t>( ( hex >> 16 ) & 0xFF ),
        static_cast<uint8_t>( ( hex >> 8 ) & 0xFF ),
        static_cast<uint8_t>( hex & 0xFF ),
        alpha,
    };
}

uint32_t Color::pack() const
{
    return ( static_cast<uint32_t>( a * 255.0f ) << 24 ) | ( static_cast<uint32_t>( b * 255.0f ) << 16 ) |
           ( static_cast<uint32_t>( g * 255.0f ) << 8 ) | ( static_cast<uint32_t>( r * 255.0f ) );
}

Vec4f Color::normalize() const
{
    return Vec4f( r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f );
}

Vec4f Color::to_linear() const
{
    const Vec4f encoded = normalize();
    const auto decode  = []( float p_c ) {
        return p_c <= 0.04045f ? p_c / 12.92f : std::pow( ( p_c + 0.055f ) / 1.055f, 2.4f );
    };
    return Vec4f( decode( encoded.x ), decode( encoded.y ), decode( encoded.z ), encoded.w );
}

bool Color::operator==( const Color& other ) const
{
    return r == other.r && g == other.g && b == other.b && a == other.a;
}
bool Color::operator!=( const Color& other ) const
{
    return !( *this == other );
}

} // namespace nc
