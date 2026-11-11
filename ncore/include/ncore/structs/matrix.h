// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: matrix.h

#pragma once

#include "../core/typedefs.h"
#include "vector.h"

namespace nc {

/**
 * @brief Mat3f is a 3x3 matrix with column-major order.
 */
struct REFLECT NCAPI Mat3f {
    REFLECT Vec3f col0;
    REFLECT Vec3f col1;
    REFLECT Vec3f col2;

    Mat3f() = default;
    Mat3f( Vec3f pcol0, Vec3f pcol1, Vec3f pcol2 ) : col0( pcol0 ), col1( pcol1 ), col2( pcol2 ) {}

    static Mat3f identity();
};

/**
 * @brief Mat4f is a 4x4 matrix with column-major order.
 */
struct REFLECT NCAPI Mat4f {
    REFLECT Vec4f col0;
    REFLECT Vec4f col1;
    REFLECT Vec4f col2;
    REFLECT Vec4f col3;

    Mat4f() = default;
    Mat4f( const Vec4f& pcol0, const Vec4f& pcol1, const Vec4f& pcol2, const Vec4f& pcol3 ) :
        col0( pcol0 ), col1( pcol1 ), col2( pcol2 ), col3( pcol3 )
    {}

    float* data() NC_LIFETIME_BOUND;
    const float* data() const NC_LIFETIME_BOUND;

    float read( int column, int row );
    float* write( int column, int row ) NC_LIFETIME_BOUND;

    static Mat4f identity();
    static Mat4f orthographic( float left, float right, float bottom, float top, float near_, float far_ );

    /**
     * @brief Perform `M * M` operation.
     */
    Mat4f multiply( const Mat4f& rhs ) const;
    /**
     * @brief Perform `M * v` operation.
     */
    Vec4f multiply( const Vec4f& v ) const;
    /**
     * @brief Perform `M * v` operation.
     */
    Vec3f multiply( const Vec3f& v ) const;
    Mat4f multiply( float scalar ) const;

    /**
     * @brief Affine inverse exploits the structure of transform
     * matrices to perform faster inverse matrix computation.
     *
     * https://stackoverflow.com/a/2625420
     */
    Mat4f affine_inverse() const;

    Mat4f operator*( float scalar ) const;
    Mat4f& operator*=( float scalar );
    friend Mat4f operator*( float scalar, const Mat4f& m );
    Mat4f operator*( const Mat4f& rhs ) const;
    Mat4f& operator*=( const Mat4f& rhs );
    Vec3f operator*( const Vec3f& rhs ) const;
    bool operator==( const Mat4f& rhs ) const;
    bool operator!=( const Mat4f& rhs ) const;

    static Mat4f ortho_normalize( const Mat4f& m );
    Mat4f ortho_normalize() const;
};

} // namespace nc
