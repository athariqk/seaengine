// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: quaternion.cpp

#include <ncore/structs/quaternion.h>

namespace nc {

Quaternion::Quaternion( float p_angle_radians, Vec3f p_axis )
{
    float rad = math::deg_to_rad( p_angle_radians );

    w = std::cos( rad * 0.5f );
    v = p_axis * std::sin( rad * 0.5f );
}

Quaternion::Quaternion( Vec3f euler_angles )
{
    w = ( std::cos( euler_angles.x * 0.5f ) * std::cos( euler_angles.y * 0.5f ) * std::cos( euler_angles.z * 0.5f ) ) +
        ( std::sin( euler_angles.x * 0.5f ) * std::sin( euler_angles.y * 0.5f ) * std::sin( euler_angles.z * 0.5f ) );
    v.x =
        ( std::sin( euler_angles.x * 0.5f ) * std::cos( euler_angles.y * 0.5f ) * std::cos( euler_angles.z * 0.5f ) ) -
        ( std::cos( euler_angles.x * 0.5f ) * std::sin( euler_angles.y * 0.5f ) * std::sin( euler_angles.z * 0.5f ) );
    v.y =
        ( std::cos( euler_angles.x * 0.5f ) * std::sin( euler_angles.y * 0.5f ) * std::cos( euler_angles.z * 0.5f ) ) +
        ( std::sin( euler_angles.x * 0.5f ) * std::cos( euler_angles.y * 0.5f ) * std::sin( euler_angles.z * 0.5f ) );
    v.z =
        ( std::cos( euler_angles.x * 0.5f ) * std::cos( euler_angles.y * 0.5f ) * std::sin( euler_angles.z * 0.5f ) ) -
        ( std::sin( euler_angles.x * 0.5f ) * std::sin( euler_angles.y * 0.5f ) * std::cos( euler_angles.z * 0.5f ) );
}

Quaternion Quaternion::multiply( const Quaternion& q ) const
{
    Quaternion r;
    r.w = w * q.w - v.dot( q.v );
    r.v = v * q.w + q.v * w + v.cross( q.v );
    return r;
}

Vec3f Quaternion::multiply( const Vec3f& vec ) const
{
    Quaternion p;
    p.w     = 0;
    p.v     = vec;
    auto& q = *this;
    auto r  = q * p * q.inverse();
    return r.v;
}

Quaternion Quaternion::multiply( float scalar ) const
{
    Quaternion p;
    p.w = w;
    p.v = v;
    p.w *= scalar;
    p.v *= scalar;
    return p;
}

Quaternion Quaternion::divide( float scalar ) const
{
    Quaternion p;
    p.w = w;
    p.v = v;
    p.w /= scalar;
    p.v /= scalar;
    return p;
}

Quaternion Quaternion::exp() const
{
    float v_len  = v.length();
    float v_sin  = std::sin( v_len );
    float w_exp  = std::expf( w );
    Vec3f unit_v = v_len > 0 ? Vec3f::normalize( v ) : v; // unit vector
    Quaternion r;
    r.w   = std::cos( v_len ) * w_exp;
    r.v.x = unit_v.x * v_sin * w_exp;
    r.v.y = unit_v.y * v_sin * w_exp;
    r.v.z = unit_v.z * v_sin * w_exp;
    return r;
}

Quaternion Quaternion::log() const
{
    float m      = length();
    float a      = std::acosf( w / m );
    float v_len  = v.length();
    Vec3f unit_v = v_len > 0 ? Vec3f::normalize( v ) : v; // unit vector
    Quaternion r;
    r.w   = std::log( m );
    r.v.x = unit_v.x * a;
    r.v.y = unit_v.y * a;
    r.v.z = unit_v.z * a;
    return r;
}

Quaternion Quaternion::pow( float n ) const
{
    Quaternion r = log() * n;
    return r.exp();
}

Quaternion Quaternion::operator*( const Quaternion& rhs ) const
{
    return multiply( rhs );
}

Vec3f Quaternion::operator*( const Vec3f& rhs ) const
{
    return multiply( rhs );
}

Vec3f operator*( const Vec3f vec, const Quaternion& quat )
{
    return quat.multiply( vec );
}

Quaternion Quaternion::operator*( float rhs ) const
{
    return multiply( rhs );
}

Quaternion Quaternion::operator/( float scalar ) const
{
    return divide( scalar );
}

Quaternion Quaternion::operator^( float n ) const
{
    return pow( n );
}

Quaternion Quaternion::operator-() const
{
    return inverse();
}

Quaternion& Quaternion::operator*=( const Quaternion& rhs )
{
    *this = multiply( rhs );
    return *this;
}

Quaternion& Quaternion::operator*=( float scalar )
{
    w *= scalar;
    v *= scalar;
    return *this;
}

Quaternion& Quaternion::operator/=( float scalar )
{
    w /= scalar;
    v /= scalar;
    return *this;
}

Quaternion Quaternion::inverse() const
{
    Quaternion result;
    result.w   = w;
    result.v.x = -v.x;
    result.v.y = -v.y;
    result.v.z = -v.z;
    return result;
}

float Quaternion::dot( const Quaternion& q ) const
{
    return w * q.w + v.dot( q.v );
}

float Quaternion::length_sqr() const
{
    return w * w + v.length_sqr();
}

float Quaternion::length() const
{
    return std::sqrt( length_sqr() );
}

Quaternion Quaternion::identity()
{
    Quaternion q;
    q.w = 1;
    return q;
}

Quaternion Quaternion::slerp( const Quaternion& q1, const Quaternion& q2, float t )
{
    t = std::clamp( t, 0.0f, 1.0f );

    auto target = q2;
    if (q1.dot( target ) < 0)
        target *= -1;
    auto factor = ( q1.inverse() * target ) ^ t;

    return q1 * factor;
}

Mat3f Quaternion::to_rotation_matrix( const Quaternion& q )
{
    // apparently people do this to avoid floating-point errors?
    // auto uq = Quaternion::normalize( rotation );

    // quaternion-to-matrix conversion
    // https://en.wikipedia.org/wiki/Quaternions_and_spatial_rotation#From_a_quaternion_to_an_orthogonal_matrix
    // the slow version
    // auto r00 = ( uq.w * uq.w ) + ( uq.v.x * uq.v.x ) - ( uq.v.y * uq.v.y ) - ( uq.v.z * uq.v.z );
    // auto r01 = ( 2.0f * ( uq.v.x * uq.v.y ) ) - ( 2.0f * ( uq.w * uq.v.z ) );
    // auto r02 = ( 2.0f * ( uq.v.x * uq.v.z ) ) + ( 2.0f * ( uq.w * uq.v.y ) );
    // auto r10 = ( 2.0f * ( uq.v.x * uq.v.y ) ) + ( 2.0f * ( uq.w * uq.v.z ) );
    // auto r11 = ( uq.w * uq.w ) - ( uq.v.x * uq.v.x ) + ( uq.v.y * uq.v.y ) - ( uq.v.z * uq.v.z );
    // auto r12 = ( 2.0f * ( uq.v.y * uq.v.z ) ) - ( 2.0f * ( uq.w * uq.v.x ) );
    // auto r20 = ( 2.0f * ( uq.v.x * uq.v.z ) ) - ( 2.0f * ( uq.w * uq.v.y ) );
    // auto r21 = ( 2.0f * ( uq.v.y * uq.v.z ) ) + ( 2.0f * ( uq.w * uq.v.x ) );
    // auto r22 = ( uq.w * uq.w ) - ( uq.v.x * uq.v.x ) - ( uq.v.y * uq.v.y ) + ( uq.v.z * uq.v.z );
    // the fast version (no unit normalization)
    auto s   = 2 / ( q.w * q.w + q.v.length_sqr() );
    auto xs  = q.v.x * s;  // bs
    auto ys  = q.v.y * s;  // cs
    auto zs  = q.v.z * s;  // ds
    auto wx  = q.w * xs;   // ab
    auto xx  = q.v.x * xs; // bb
    auto yy  = q.v.y * ys; // cc
    auto wy  = q.w * ys;   // ac
    auto xy  = q.v.x * ys; // bc
    auto yz  = q.v.y * zs; // cd
    auto wz  = q.w * zs;   // ad
    auto xz  = q.v.x * zs; // bd
    auto zz  = q.v.z * zs; // dd
    auto r00 = 1 - yy - zz;
    auto r01 = xy - wz;
    auto r02 = xz + wy;
    auto r10 = xy + wz;
    auto r11 = 1 - xx - zz;
    auto r12 = yz - wx;
    auto r20 = xz - wy;
    auto r21 = yz + wx;
    auto r22 = 1 - xx - yy;

    // clang-format off
        return Mat3f(
			Vec3f( r00, r01, r02 ),
			Vec3f( r10, r11, r12 ),
			Vec3f( r20, r21, r22 )
		);
    // clang-format on
}

Vec3f Quaternion::to_euler_angles( const Quaternion& q )
{
    auto u = Quaternion::normalize( q );
    auto x = std::atan2f( 2 * ( u.w * u.v.x + u.v.y * u.v.z ), 1 - ( 2 * ( u.v.x * u.v.x + u.v.y * u.v.y ) ) );
    auto y = -math::HALF_PI + 2 * std::atan2f(
                                      std::sqrtf( 1 + ( 2 * ( u.w * u.v.y - u.v.x * u.v.z ) ) ),
                                      std::sqrtf( 1 - ( 2 * ( u.w * u.v.y - u.v.x * u.v.z ) ) )
                                  );
    auto z = std::atan2f( 2 * ( u.w * u.v.z + u.v.x * u.v.y ), 1 - ( 2 * ( u.v.y * u.v.y + u.v.z * u.v.z ) ) );
    return Vec3f( x, y, z );
}

Quaternion Quaternion::normalize( const Quaternion& q )
{
    // unit quaternion = q / sqrt(length_of_q_squared)
    // https://math.stackexchange.com/questions/1703466/normalizing-a-quaternion
    return q / q.length();
}

Quaternion Quaternion::normalize() const
{
    return normalize( *this );
}

Mat3f Quaternion::to_rotation_matrix() const
{
    return to_rotation_matrix( *this );
}

Vec3f Quaternion::to_euler_angles() const
{
    return to_euler_angles( *this );
}

} // namespace nc
