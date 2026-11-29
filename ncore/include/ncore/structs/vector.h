// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: vector.h - math vector data types

#pragma once

#include "../types/typedb.h"
#include "../utils/math.h"

namespace nc {

/**
 * @brief CommonVectorOps define shared math operations for
 * N-dimension vectors of type T.
 */
template<typename Derived, typename T, std::size_t N>
struct CommonVectorOps {
private:
    constexpr Derived& self()
    {
        return static_cast<Derived&>( *this );
    }

    constexpr const Derived& self() const
    {
        return static_cast<const Derived&>( *this );
    }

public:
    Derived add( const Derived& rhs ) const
    {
        Derived out{};
        for (std::size_t i = 0; i < N; ++i)
            out.data()[i] = self().data()[i] + rhs.data()[i];
        return out;
    }

    Derived subtract( const Derived& rhs ) const
    {
        Derived out{};
        for (std::size_t i = 0; i < N; ++i)
            out.data()[i] = self().data()[i] - rhs.data()[i];
        return out;
    }

    Derived multiply( const Derived& rhs ) const
    {
        Derived out{};
        for (std::size_t i = 0; i < N; ++i)
            out.data()[i] = self().data()[i] * rhs.data()[i];
        return out;
    }

    Derived divide( const Derived& rhs ) const
    {
        Derived out{};
        for (std::size_t i = 0; i < N; ++i)
            out.data()[i] = self().data()[i] / rhs.data()[i];
        return out;
    }

    T dot( const Derived& rhs ) const
    {
        T out{};
        for (std::size_t i = 0; i < N; ++i)
            out += self().data()[i] * rhs.data()[i];
        return out;
    }

    Derived add( T value ) const
    {
        Derived out{};
        for (std::size_t i = 0; i < N; ++i)
            out.data()[i] = self().data()[i] + value;
        return out;
    }

    Derived subtract( T value ) const
    {
        Derived out{};
        for (std::size_t i = 0; i < N; ++i)
            out.data()[i] = self().data()[i] - value;
        return out;
    }

    Derived multiply( T value ) const
    {
        Derived out{};
        for (std::size_t i = 0; i < N; ++i)
            out.data()[i] = self().data()[i] * value;
        return out;
    }

    Derived divide( T value ) const
    {
        Derived out{};
        for (std::size_t i = 0; i < N; ++i)
            out.data()[i] = self().data()[i] / value;
        return out;
    }

    friend Derived operator+( const Derived& lhs, const Derived& rhs )
    {
        return lhs.add( rhs );
    }

    friend Derived operator-( const Derived& lhs, const Derived& rhs )
    {
        return lhs.subtract( rhs );
    }

    friend Derived operator*( const Derived& lhs, const Derived& rhs )
    {
        return lhs.multiply( rhs );
    }

    friend Derived operator/( const Derived& lhs, const Derived& rhs )
    {
        return lhs.divide( rhs );
    }

    Derived& operator+=( const Derived& rhs )
    {
        for (std::size_t i = 0; i < N; ++i)
            self().data()[i] += rhs.data()[i];
        return self();
    }

    Derived& operator-=( const Derived& rhs )
    {
        for (std::size_t i = 0; i < N; ++i)
            self().data()[i] -= rhs.data()[i];
        return self();
    }

    Derived& operator*=( const Derived& rhs )
    {
        for (std::size_t i = 0; i < N; ++i)
            self().data()[i] *= rhs.data()[i];
        return self();
    }

    Derived& operator/=( const Derived& rhs )
    {
        for (std::size_t i = 0; i < N; ++i)
            self().data()[i] /= rhs.data()[i];
        return self();
    }

    Derived operator+( T value ) const
    {
        return add( value );
    }

    Derived operator-( T value ) const
    {
        return subtract( value );
    }

    Derived operator*( T value ) const
    {
        return multiply( value );
    }

    Derived operator/( T value ) const
    {
        return divide( value );
    }

    Derived& operator+=( T value )
    {
        for (std::size_t i = 0; i < N; ++i)
            self().data()[i] += value;
        return self();
    }

    Derived& operator-=( T value )
    {
        for (std::size_t i = 0; i < N; ++i)
            self().data()[i] -= value;
        return self();
    }

    Derived& operator*=( T value )
    {
        for (std::size_t i = 0; i < N; ++i)
            self().data()[i] *= value;
        return self();
    }

    Derived& operator/=( T value )
    {
        for (std::size_t i = 0; i < N; ++i)
            self().data()[i] /= value;
        return self();
    }

    Derived operator-() const
    {
        Derived out{};
        for (std::size_t i = 0; i < N; ++i)
            out.data()[i] = -self().data()[i];
        return out;
    }

    bool operator==( const Derived& rhs ) const
    {
        return is_equal_to( rhs );
    }

    bool operator!=( const Derived& rhs ) const
    {
        return !( *this == rhs );
    }

    /**
     * @brief Set value of all components to zero.
     */
    Derived& zero()
    {
        for (std::size_t i = 0; i < N; ++i)
            self().data()[i] = T{};
        return self();
    }

    T length_sqr() const
    {
        T result{};
        for (std::size_t i = 0; i < N; ++i) {
            auto& c = self().data()[i];
            result += c * c;
        }
        return result;
    }

    T length() const
    {
        return static_cast<T>( std::sqrt( length_sqr() ) );
    }

    /**
     * @brief Return whether all components are/approximately zero valued.
     */
    bool is_zero() const
    {
        if constexpr (std::is_floating_point_v<T>) {
            return length_sqr() < std::numeric_limits<T>::epsilon();
        } else {
            return length_sqr() == 0;
        }
    }

    /**
     * @brief Perform approximate equality comparison if components are floating-point,
     * otherwise normal
     * direct value comparison is used.
     */
    bool is_equal_to( const Derived& rhs ) const
    {
        for (std::size_t i = 0; i < N; ++i) {
            bool eq = false;
            if constexpr (std::is_floating_point_v<T>) {
                eq = math::is_equal_approx( self().data()[i], rhs.data()[i] );
            } else {
                eq = self().data()[i] == rhs.data()[i];
            }
            if (!eq)
                return false;
        }
        return true;
    }

    static Derived lerp( const Derived& a, const Derived& b, T amount )
    {
        amount = std::clamp( amount, T( 0 ), T( 1 ) );
        Derived out{};
        for (std::size_t i = 0; i < N; ++i) {
            out.data()[i] = a.data()[i] + ( b.data()[i] - a.data()[i] ) * amount;
        }
        return out;
    }

    static Derived normalize( const Derived& v )
    {
        auto m = v.length();
        Derived out{};
        if (m <= 0)
            return out;
        for (std::size_t i = 0; i < N; ++i) {
            out.data()[i] = v.data()[i] / m;
        }
        return out;
    }

    Derived normalize() const
    {
        return normalize( self() );
    }
};

/**
 * @brief 2 components vector of single-precision floating-point numbers.
 */
struct NCAPI Vec2f : CommonVectorOps<Vec2f, float, 2> {
    NC_PROPERTY() float x = 0;
    NC_PROPERTY() float y = 0;

    Vec2f() = default;
    Vec2f( float px, float py ) : x( px ), y( py ) {}

    float* data();
    const float* data() const;
};

/**
 * @brief 2 components vector of single-precision integer numbers.
 */
struct NCAPI Vec2i : CommonVectorOps<Vec2i, int, 2> {
    NC_PROPERTY() int x = 0;
    NC_PROPERTY() int y = 0;

    Vec2i() = default;
    Vec2i( int px, int py ) : x( px ), y( py ) {}

    int* data();
    const int* data() const;
};

/**
 * @brief 3 components vector of single-precision floating-point numbers.
 */
struct NCAPI Vec3f : CommonVectorOps<Vec3f, float, 3> {
    NC_PROPERTY() float x = 0;
    NC_PROPERTY() float y = 0;
    NC_PROPERTY() float z = 0;

    Vec3f() = default;
    Vec3f( float px, float py, float pz ) : x( px ), y( py ), z( pz ) {}

    float* data();
    const float* data() const;

    Vec3f cross( const Vec3f& rhs ) const;

    static Vec3f up();
    static Vec3f down();
    static Vec3f forward();
    static Vec3f backward();
    static Vec3f right();
    static Vec3f left();
};

/**
 * @brief 4 components vector of single-precision floating-point numbers.
 */
struct NCAPI Vec4f : CommonVectorOps<Vec4f, float, 4> {
    NC_PROPERTY() float x = 0;
    NC_PROPERTY() float y = 0;
    NC_PROPERTY() float z = 0;
    NC_PROPERTY() float w = 0;

    Vec4f() = default;
    Vec4f( float px, float py, float pz, float pw ) : x( px ), y( py ), z( pz ), w( pw ) {}
    explicit Vec4f( const Vec3f& rhs, float pw = 0.0f ) : x( rhs.x ), y( rhs.y ), z( rhs.z ), w( pw ) {}

    float* data();
    const float* data() const;
};

} // namespace nc
