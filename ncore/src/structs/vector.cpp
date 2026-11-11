// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: vector.cpp

#include <ncore/structs/vector.h>

namespace nc {

float* Vec2f::data()
{
    return &x;
}

const float* Vec2f::data() const
{
    return &x;
}

// ----------------------------------------------------------------

int* Vec2i::data()
{
    return &x;
}

const int* Vec2i::data() const
{
    return &x;
}

// ----------------------------------------------------------------

float* Vec3f::data()
{
    return &x;
}

const float* Vec3f::data() const
{
    return &x;
}

Vec3f Vec3f::cross( const Vec3f& rhs ) const
{
    return { y * rhs.z - z * rhs.y, z * rhs.x - x * rhs.z, x * rhs.y - y * rhs.x };
}

Vec3f Vec3f::up()
{
    return Vec3f( 0, 1, 0 );
}

Vec3f Vec3f::down()
{
    return Vec3f( 0, -1, 0 );
}

Vec3f Vec3f::forward()
{
    return Vec3f( 0, 0, -1 );
}

Vec3f Vec3f::backward()
{
    return Vec3f( 0, 0, 1 );
}

Vec3f Vec3f::right()
{
    return Vec3f( 1, 0, 0 );
}

Vec3f Vec3f::left()
{
    return Vec3f( -1, 0, 0 );
}

// ----------------------------------------------------------------

float* Vec4f::data()
{
    return &x;
}

const float* Vec4f::data() const
{
    return &x;
}

} // namespace nc
