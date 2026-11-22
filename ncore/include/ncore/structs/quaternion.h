// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: quaternion.h

#pragma once

#include "matrix.h"
#include "vector.h"

namespace nc {

/**
 * @brief From online sources: 3D quaternion is a 4-number
 * system with one real number and three complex numbers.
 * Used for gimbal-lock free and efficient rotations.
 *
 * Useful references:
 * https://imadrahmoune.com/rotations-with-quaternions/
 * http://number-none.com/product/Understanding%20Slerp,%20Then%20Not%20Using%20It/
 */
struct NCAPI Quaternion {
    NC_PROPERTY() float w = 0;
    NC_PROPERTY() Vec3f v = Vec3f();

    Quaternion() = default;

    /**
     * @brief Initialize a new quaternion from angle-axis.
     */
    Quaternion( float p_angle_radians, Vec3f p_axis );

    /**
     * @brief Initialize a new quaternion from euler angles in ZYX sequence.
     *
     * Source:
     * https://en.wikipedia.org/wiki/Conversion_between_quaternions_and_Euler_angles#Angles_(in_ZYX_sequence)_to_quaternion_conversion
     */
    Quaternion( Vec3f euler_angles );

    Quaternion multiply( const Quaternion& q ) const;
    Vec3f multiply( const Vec3f& vec ) const;
    Quaternion multiply( float scalar ) const;
    Quaternion divide( float scalar ) const;
    Quaternion exp() const;
    Quaternion log() const;
    Quaternion pow( float n ) const;

    Quaternion operator*( const Quaternion& rhs ) const;
    Vec3f operator*( const Vec3f& rhs ) const;
    friend Vec3f operator*( const Vec3f vec, const Quaternion& quat );
    Quaternion operator*( float rhs ) const;
    Quaternion operator/( float scalar ) const;
    Quaternion operator^( float n ) const;
    Quaternion operator-() const;
    Quaternion& operator*=( const Quaternion& rhs );
    Quaternion& operator*=( float scalar );
    Quaternion& operator/=( float scalar );

    Quaternion inverse() const;
    float dot( const Quaternion& q ) const;
    float length_sqr() const;
    float length() const;

    static Quaternion identity();

    static Quaternion slerp( const Quaternion& q1, const Quaternion& q2, float t );

    /**
     * @brief Compose a 3x3 rotation matrix from quaternion.
     */
    static Mat3f to_rotation_matrix( const Quaternion& q );

    /**
     * @brief Convert quaternion to angles in ZYX sequence.
     *
     * Source:
     * https://en.wikipedia.org/wiki/Conversion_between_quaternions_and_Euler_angles#Quaternion_to_angles_(in_ZYX_sequence)_conversion
     *
     * @param q Quaternion to be converted. Will be normalized before conversion.
     * @return The euler angles representation in ZYX sequence.
     */
    static Vec3f to_euler_angles( const Quaternion& q );

    /**
     * @brief Returns a new Quaternion where all the values are between [0, 1].
     */
    static Quaternion normalize( const Quaternion& q );
    Quaternion normalize() const;

    Mat3f to_rotation_matrix() const;
    Vec3f to_euler_angles() const;
};

} // namespace nc
