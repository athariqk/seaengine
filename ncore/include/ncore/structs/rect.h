// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: rect.h

#pragma once

#include "../utils/math.h"
#include "vector.h"

namespace nc {

struct NCAPI Rect2f {
    NC_PROPERTY() float x = 0;
    NC_PROPERTY() float y = 0;
    NC_PROPERTY() float w = 0;
    NC_PROPERTY() float h = 0;

    Rect2f() = default;
    Rect2f( float px, float py, float pw, float ph ) : x( px ), y( py ), w( pw ), h( ph ) {}

    float left() const
    {
        return x;
    }
    float right() const
    {
        return x + w;
    }
    float top() const
    {
        return y;
    }
    float bottom() const
    {
        return y + h;
    }

    Vec2f position() const
    {
        return Vec2f( x, y );
    }
    Vec2f size() const
    {
        return Vec2f( w, h );
    }
    Vec2f center() const
    {
        return Vec2f( x + w * 0.5f, y + h * 0.5f );
    }

    bool contains( const Vec2f& point ) const
    {
        return point.x >= x && point.x <= x + w && point.y >= y && point.y <= y + h;
    }

    bool intersects( const Rect2f& other ) const
    {
        return x < other.x + other.w && x + w > other.x && y < other.y + other.h && y + h > other.y;
    }

    bool has_area() const
    {
        return w > 0 && h > 0;
    }

    Rect2f& expand( const Vec2f& amount ) NC_LIFETIME_BOUND
    {
        x -= amount.x;
        y -= amount.y;
        w += amount.x * 2.0f;
        h += amount.y * 2.0f;
        return *this;
    }

    Rect2f& merge( const Rect2f& other ) NC_LIFETIME_BOUND
    {
        float nx = x < other.x ? x : other.x;
        float ny = y < other.y ? y : other.y;
        w        = ( x + w > other.x + other.w ? x + w : other.x + other.w ) - nx;
        h        = ( y + h > other.y + other.h ? y + h : other.y + other.h ) - ny;
        x        = nx;
        y        = ny;
        return *this;
    }

    static Rect2f from_position_size( const Vec2f& pos, const Vec2f& size )
    {
        return Rect2f( pos.x, pos.y, size.x, size.y );
    }

    static Rect2f from_min_max( const Vec2f& min, const Vec2f& max )
    {
        return Rect2f( min.x, min.y, max.x - min.x, max.y - min.y );
    }

    bool operator==( const Rect2f& other ) const
    {
        return math::is_equal_approx( x, other.x ) && math::is_equal_approx( y, other.y ) &&
               math::is_equal_approx( w, other.w ) && math::is_equal_approx( h, other.h );
    }

    bool operator!=( const Rect2f& other ) const
    {
        return !( *this == other );
    }
};

struct NCAPI Rect2i {
    NC_PROPERTY() int x = 0;
    NC_PROPERTY() int y = 0;
    NC_PROPERTY() int w = 0;
    NC_PROPERTY() int h = 0;

    Rect2i() = default;
    Rect2i( int px, int py, int pw, int ph ) : x( px ), y( py ), w( pw ), h( ph ) {}

    int left() const
    {
        return x;
    }
    int right() const
    {
        return x + w;
    }
    int top() const
    {
        return y;
    }
    int bottom() const
    {
        return y + h;
    }

    Vec2i position() const
    {
        return Vec2i( x, y );
    }
    Vec2i size() const
    {
        return Vec2i( w, h );
    }
    Vec2i center() const
    {
        return Vec2i( x + w / 2, y + h / 2 );
    }

    bool contains( const Vec2i& point ) const
    {
        return point.x >= x && point.x <= x + w && point.y >= y && point.y <= y + h;
    }

    bool intersects( const Rect2i& other ) const
    {
        return x < other.x + other.w && x + w > other.x && y < other.y + other.h && y + h > other.y;
    }

    bool has_area() const
    {
        return w > 0 && h > 0;
    }

    Rect2i& expand( const Vec2i& amount ) NC_LIFETIME_BOUND
    {
        x -= amount.x;
        y -= amount.y;
        w += amount.x * 2;
        h += amount.y * 2;
        return *this;
    }

    Rect2i& merge( const Rect2i& other ) NC_LIFETIME_BOUND
    {
        int nx = x < other.x ? x : other.x;
        int ny = y < other.y ? y : other.y;
        w      = ( x + w > other.x + other.w ? x + w : other.x + other.w ) - nx;
        h      = ( y + h > other.y + other.h ? y + h : other.y + other.h ) - ny;
        x      = nx;
        y      = ny;
        return *this;
    }

    static Rect2i from_position_size( const Vec2i& pos, const Vec2i& size )
    {
        return Rect2i( pos.x, pos.y, size.x, size.y );
    }

    static Rect2i from_min_max( const Vec2i& min, const Vec2i& max )
    {
        return Rect2i( min.x, min.y, max.x - min.x, max.y - min.y );
    }

    bool operator==( const Rect2i& other ) const
    {
        return x == other.x && y == other.y && w == other.w && h == other.h;
    }

    bool operator!=( const Rect2i& other ) const
    {
        return !( *this == other );
    }
};

} // namespace nc

template<>
struct std::formatter<nc::Rect2i> {
    constexpr auto parse( std::format_parse_context& ctx )
    {
        auto it = ctx.begin();
        if (it != ctx.end() && *it != '}') {
            throw std::format_error( "Invalid format arguments for Rect2i." );
        }
        return it;
    }

    auto format( const nc::Rect2i& r, std::format_context& ctx ) const
    {
        return std::format_to( ctx.out(), "Rect2i({}, {}, {}, {})", r.x, r.y, r.w, r.h );
    }
};
