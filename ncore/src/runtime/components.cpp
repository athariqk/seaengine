// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: components.cpp

#include <cmath>

#include <ncore/runtime/components.h>
#include <ncore/utils/math.h>

namespace nc {

Vec2f Transform2DComponent::get_world_center_point() const
{
    return Vec2f( position.x + ( scale.x * 0.5f ), position.y + ( scale.y * 0.5f ) );
}

Mat3f Transform2DComponent::to_matrix() const
{
    float rad = math::deg_to_rad( angle );
    float c   = std::cos( rad );
    float s   = std::sin( rad );

    // clang-format off
	// TransformMatrix = Translation * Rotation * Scale
	return Mat3f(
		Vec3f(  scale.x * c, scale.x * s, 0.0f ),
		Vec3f( -scale.y * s, scale.y * c, 0.0f ),
		Vec3f(  position.x,  position.y,  1.0f )
	);
    // clang-format on
}

Mat3f Transform2DComponent::parent_contrib( const Mat3f& parent_global ) const
{
    return parent_global;
}

// -----------------------------------------------------------

Mat4f Transform3DComponent::to_matrix() const
{
    Mat3f r = rotation.to_rotation_matrix();

    // clang-format off
	// TransformMatrix = Translation * Rotation * scale
	Mat4f matrix = Mat4f(
		Vec4f( scale.x * r.col0.x, scale.x * r.col1.x, scale.x * r.col2.x, 0 ),
		Vec4f( scale.y * r.col0.y, scale.y * r.col1.y, scale.y * r.col2.y, 0 ),
		Vec4f( scale.z * r.col0.z, scale.z * r.col1.z, scale.z * r.col2.z, 0 ),
		Vec4f( translation.x, translation.y, translation.z, 1 )
	);
    // clang-format on

    return matrix;
}

void Transform3DComponent::from_matrix( const Mat4f& xform )
{
    // this is adapted from ImGuizmo::DecomposeMatrixToComponents

    scale.x = Vec3f( xform.col0.x, xform.col0.y, xform.col0.z ).length();
    scale.y = Vec3f( xform.col1.x, xform.col1.y, xform.col1.z ).length();
    scale.z = Vec3f( xform.col2.x, xform.col2.y, xform.col2.z ).length();

    Mat4f r = xform.ortho_normalize();

    Vec3f euler;
    euler.x  = atan2f( r.col1.z, r.col2.z );
    euler.y  = atan2f( -r.col0.z, sqrtf( r.col1.z * r.col1.z + r.col2.z * r.col2.z ) );
    euler.z  = atan2f( r.col0.y, r.col0.x );
    rotation = Quaternion( euler ); // i've no idea how to extract quaternions directly from transform matrix,
                                    // so we just convert euler to quaternion here...

    translation.x = r.col3.x;
    translation.y = r.col3.y;
    translation.z = r.col3.z;
}

static inline float col_length( const Vec4f& c )
{
    return std::sqrt( c.x * c.x + c.y * c.y + c.z * c.z );
}

Mat4f Transform3DComponent::parent_contrib( const Mat4f& parent_global ) const
{
    Mat4f T = Mat4f::identity();
    if (inherit_position)
        T.col3 = Vec4f( parent_global.col3.x, parent_global.col3.y, parent_global.col3.z, 1.0f );

    Mat4f R = Mat4f::identity();
    if (inherit_rotation) {
        R      = Mat4f::ortho_normalize( parent_global );
        R.col3 = Vec4f( 0, 0, 0, 1 );
    }

    Mat4f S = Mat4f::identity();
    if (inherit_scale) {
        S.col0.x = col_length( parent_global.col0 );
        S.col1.y = col_length( parent_global.col1 );
        S.col2.z = col_length( parent_global.col2 );
    }

    return T * R * S;
}

void Constraints3DComponent::apply_position_locks( Transform3DComponent* xform ) const
{
    NC_FAIL_MSG_RET( xform, "Transform component is not given" );

    if (lock_position_x)
        xform->global.col3.x = xform->translation.x;
    if (lock_position_y)
        xform->global.col3.y = xform->translation.y;
    if (lock_position_z)
        xform->global.col3.z = xform->translation.z;
}

} // namespace nc
