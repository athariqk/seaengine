// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: matrix.cpp

#include <ncore/structs/matrix.h>

namespace nc {

Mat3f Mat3f::identity()
{
    // clang-format off
        return Mat3f(
            Vec3f( 1.0f, 0.0f, 0.0f ),
			Vec3f( 0.0f, 1.0f, 0.0f ),
			Vec3f( 0.0f, 0.0f, 1.0f )
        );
    // clang-format on
}

Mat3f Mat3f::multiply( const Mat3f& rhs ) const
{
    return Mat3f( multiply( rhs.col0 ), multiply( rhs.col1 ), multiply( rhs.col2 ) );
}

Vec3f Mat3f::multiply( const Vec3f& v ) const
{
    return Vec3f(
        col0.x * v.x + col1.x * v.y + col2.x * v.z, col0.y * v.x + col1.y * v.y + col2.y * v.z,
        col0.z * v.x + col1.z * v.y + col2.z * v.z
    );
}

Vec2f Mat3f::multiply( const Vec2f& v ) const
{
    Vec3f r = multiply( Vec3f( v.x, v.y, 1.0f ) );
    return Vec2f( r.x, r.y );
}

Mat3f Mat3f::operator*( const Mat3f& rhs ) const
{
    return multiply( rhs );
}

Mat3f& Mat3f::operator*=( const Mat3f& rhs )
{
    *this = multiply( rhs );
    return *this;
}

Vec3f Mat3f::operator*( const Vec3f& rhs ) const
{
    return multiply( rhs );
}

Vec2f Mat3f::operator*( const Vec2f& rhs ) const
{
    return multiply( rhs );
}

bool Mat3f::operator==( const Mat3f& rhs ) const
{
    return col0 == rhs.col0 && col1 == rhs.col1 && col2 == rhs.col2;
}

bool Mat3f::operator!=( const Mat3f& rhs ) const
{
    return !( *this == rhs );
}

// -----------------------------------------------------------

Mat4f::Mat4f( float p_ident ) noexcept
{
    *this = identity( p_ident );
}

float* Mat4f::data()
{
    return &col0.x;
}
const float* Mat4f::data() const
{
    return &col0.x;
}

float Mat4f::read( int column, int row )
{
    return data()[column * 4 + row];
}

float* Mat4f::write( int column, int row )
{
    return data() + column * 4 + row;
}

Mat4f Mat4f::identity( float p_value ) noexcept
{
    // clang-format off
        return Mat4f(
            Vec4f( p_value, 0.0f, 0.0f, 0.0f ),
			Vec4f( 0.0f, p_value, 0.0f, 0.0f ),
			Vec4f( 0.0f, 0.0f, p_value, 0.0f ),
            Vec4f( 0.0f, 0.0f, 0.0f, p_value )
        );
    // clang-format on
}

Mat4f Mat4f::orthographic(
    float p_left, float p_right, float p_bottom, float p_top, float p_near, float p_far
) noexcept
{
    float rml = p_right - p_left;
    float tmb = p_top - p_bottom;
    float fmn = p_far - p_near;

    // clang-format off
        return Mat4f(
            Vec4f( 2.0f / rml, 0.0f, 0.0f, 0.0f ),
			Vec4f( 0.0f, 2.0f / tmb, 0.0f, 0.0f ),
            Vec4f( 0.0f, 0.0f, -2.0f / fmn, 0.0f ),
            Vec4f( -( p_right + p_left ) / rml, -( p_top + p_bottom ) / tmb, -( p_far + p_near ) / fmn, 1.0f )
        );
    // clang-format on
}

Mat4f Mat4f::multiply( const Mat4f& rhs ) const
{
    return Mat4f( multiply( rhs.col0 ), multiply( rhs.col1 ), multiply( rhs.col2 ), multiply( rhs.col3 ) );
}

Vec4f Mat4f::multiply( const Vec4f& v ) const
{
    return Vec4f(
        col0.x * v.x + col1.x * v.y + col2.x * v.z + col3.x * v.w,
        col0.y * v.x + col1.y * v.y + col2.y * v.z + col3.y * v.w,
        col0.z * v.x + col1.z * v.y + col2.z * v.z + col3.z * v.w,
        col0.w * v.x + col1.w * v.y + col2.w * v.z + col3.w * v.w
    );
}

Vec3f Mat4f::multiply( const Vec3f& v ) const
{
    Vec4f r = multiply( Vec4f( v.x, v.y, v.z, 1.0f ) );
    return Vec3f( r.x, r.y, r.z );
}

Mat4f Mat4f::multiply( float scalar ) const
{
    return Mat4f( col0 * scalar, col1 * scalar, col2 * scalar, col3 * scalar );
}

Mat4f Mat4f::affine_inverse() const
{
    // clang-format off
		// take the top-left block.
        Vec3f block[3] = {
            Vec3f( col0.x, col0.y, col0.z ),
			Vec3f( col1.x, col1.y, col1.z ),
			Vec3f( col2.x, col2.y, col2.z )
        };
    // clang-format on

    // we calculate its determinant by using vector cross product.
    auto det = block[0].dot( block[1].cross( block[2] ) );
    NC_ASSERT_MSG( det > 0, "Matrix is singular (non-invertible)" );

    // find its adjoint matrix.
    auto adj0 = block[1].cross( block[2] );
    auto adj1 = block[2].cross( block[0] );
    auto adj2 = block[0].cross( block[1] );

    // inverse formula: 1 / det * (M)
    auto recp = 1 / det;
    auto inv0 = adj0 * recp;
    auto inv1 = adj1 * recp;
    auto inv2 = adj2 * recp;

    // final inverse translation vector calc.
    auto xlation = Vec3f( col3.x, col3.y, col3.z );
    auto b0      = -inv0.dot( xlation );
    auto b1      = -inv1.dot( xlation );
    auto b2      = -inv2.dot( xlation );

    // clang-format off
		// reconstruct 4x4 matrix.
		return Mat4f{
            Vec4f( inv0.x, inv1.x, inv2.x, 0),
			Vec4f( inv0.y, inv1.y, inv2.y, 0),
			Vec4f( inv0.z, inv1.z, inv2.z, 0),
			Vec4f( b0,     b1,     b2,     1)
		};
    // clang-format on
}

Mat4f Mat4f::operator*( float scalar ) const
{
    return multiply( scalar );
}

Mat4f& Mat4f::operator*=( float scalar )
{
    *this = multiply( scalar );
    return *this;
}

Mat4f operator*( float scalar, const Mat4f& m )
{
    return m.multiply( scalar );
}

Mat4f Mat4f::operator*( const Mat4f& rhs ) const
{
    return multiply( rhs );
}

Mat4f& Mat4f::operator*=( const Mat4f& rhs )
{
    *this = multiply( rhs );
    return *this;
}

Vec3f Mat4f::operator*( const Vec3f& rhs ) const
{
    return multiply( rhs );
}

bool Mat4f::operator==( const Mat4f& rhs ) const
{
    return col0 == rhs.col0 && col1 == rhs.col1 && col2 == rhs.col2 && col3 == rhs.col3;
}

bool Mat4f::operator!=( const Mat4f& rhs ) const
{
    return !( *this == rhs );
}

Mat4f Mat4f::ortho_normalize( const Mat4f& m )
{
    return Mat4f( m.col0.normalize(), m.col1.normalize(), m.col2.normalize(), m.col3 );
}

Mat4f Mat4f::ortho_normalize() const
{
    return Mat4f::ortho_normalize( *this );
}

} // namespace nc
