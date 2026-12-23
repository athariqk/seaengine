// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: components.h - built-in engine-side ECS components

#pragma once

#include <ncore/app_context.h>
#include <ncore/foundation/collection.h>
#include <ncore/runtime/ecs/ecs_component.h>
#include <ncore/services/io/resource_loader.h>
#include <ncore/runtime/resources/material.h>
#include <ncore/runtime/resources/mesh.h>
#include <ncore/services/io/input_service.h>
#include <ncore/services/video/render_service.h>
#include <ncore/services/video/window/window_types.h>
#include <ncore/services/video/window_service.h>
#include <ncore/structs/color.h>
#include <ncore/structs/matrix.h>
#include <ncore/structs/quaternion.h>
#include <ncore/structs/rect.h>
#include <ncore/structs/rid.h>
#include <ncore/structs/vector.h>
#include <ncore/types/types.h>

namespace nc {

NC_COMPONENT_API( GlobalState )
{
    NC_PROPERTY()
    AppContext* app_context;
};

NC_COMPONENT_API( TimeComponent )
{
    NC_PROPERTY()
    uint32_t ticks = 0;

    NC_PROPERTY()
    int frame_count = 0;

    NC_PROPERTY()
    double fps = 0;

    NC_PROPERTY()
    double accumulator = 0.0;
};

// ----------------------------------------------------------------------------------

/**
 * @brief A 3D/2D scene camera.
 */
NC_COMPONENT_API( CameraComponent )
{
    /**
     * @brief In radians. Default is 90 degrees.
     */
    NC_PROPERTY()
    float field_of_view = 1.5708f;

    NC_PROPERTY()
    float z_near = 0.1f;

    NC_PROPERTY()
    float z_far = 1000.0f;

    /**
     * @brief Whether the camera's mouse is captured.
     */
    NC_PROPERTY()
    bool mouse_captured = false;

    /**
     * @brief If false, this camera will never request or cause mouse capture/lock
     * via the generic input handler. Used by the editor's free-fly camera so that
     * RMB orbit/pan etc. (driven by ImGui) are not interfered with by cursor locking.
     */
    NC_PROPERTY()
    bool allow_mouse_capture = true;

    /**
     * @brief Whether the camera uses perspective projection.
     */
    NC_PROPERTY()
    bool perspective = true;

    /**
     * @brief Color texture for the camera's render target.
     */
    NC_PROPERTY( types::PropertyFlags::HIDDEN )
    RID render_texture = 0;

    /**
     * @brief Depth texture for the camera's render target.
     */
    NC_PROPERTY( types::PropertyFlags::HIDDEN )
    RID depth_texture = 0;

    /**
     * @brief The rectangle on the screen where this camera will render to.
     */
    NC_PROPERTY()
    Rect2i display_rect = Rect2i();

    /**
     * @brief If true, the camera will render to the primary swapchain.
     * If false, it will render to its own renderable textures.
     */
    NC_PROPERTY()
    bool render_to_screen = true;

    /**
     * @brief Whether to draw the camera's canvas.
     */
    NC_PROPERTY()
    bool draw_canvas = true;

    NC_PROPERTY( types::PropertyFlags::HIDDEN )
    RID source = 0;
};

NC_COMPONENT_API( ActiveCameraTag ){};

// ----------------------------------------------------------------------------------

NC_COMPONENT_API( InputComponent )
{
    NC_PROPERTY()
    Vec3f direction = Vec3f(); // normalized deltas of horizontal and vertical axis.

    NC_PROPERTY()
    Vec3f angular_delta = Vec3f(); // yaw, pitch, and roll deltas in degrees.

    NC_PROPERTY()
    Vec2f mouse_wheel = Vec2f();

    NC_PROPERTY()
    bool is_mouse_captured = false;
};

// ----------------------------------------------------------------------------------

/**
 * @brief MeshInstanceComponent contains reference to a mesh plus the entity-specific
 * draw parameters.
 */
NC_COMPONENT_API( MeshInstanceComponent )
{
    NC_PROPERTY()
    Ref<Mesh> mesh;

    NC_PROPERTY()
    uint8_t layer_index = 0;

    NC_PROPERTY()
    uint32_t instance_count = 1;

    /**
     * @brief The internal spatial item RID, populated by the engine. DO NOT TOUCH.
     */
    NC_PROPERTY( types::PropertyFlags::HIDDEN )
    RID internal_handle = 0;
};

/**
 * @brief Material override for an entity's mesh.
 *
 * Without `override_mesh_material`, the mesh's own material is drawn.
 */
NC_COMPONENT_API( MaterialOverrideComponent )
{
    NC_PROPERTY()
    Ref<Material> material;

    /**
     * @brief If true, draw with this material instead of the mesh's own.
     */
    NC_PROPERTY()
    bool override_mesh_material = false;
};

// ----------------------------------------------------------------------------------

NC_COMPONENT_API( RigidbodyComponent )
{
    NC_PROPERTY()
    Vec2f velocity;

    NC_PROPERTY()
    Vec2f pending_force{ 0.0f, 0.0f };

    NC_PROPERTY()
    Vec2f pending_impulse{ 0.0f, 0.0f };

    NC_PROPERTY()
    float linear_damping = 2.5f;
};

// ----------------------------------------------------------------------------------

/**
 * @brief Convenience component containing video-related
 * services resolved from ServiceDB.
 *
 * May be used from ECS systems to interact with the engine.
 */
NC_COMPONENT_API( VideoServices )
{
    NC_PROPERTY()
    WindowService* window = nullptr;

    NC_PROPERTY()
    RenderService* renderer = nullptr;
};

/**
 * @brief Convenience component containing input/output-related
 * services resolved from ServiceDB.
 *
 * May be used from ECS systems to interact with the engine.
 */
NC_COMPONENT_API( IoServices )
{
    NC_PROPERTY()
    ResourceLoader* resources = nullptr;

    NC_PROPERTY()
    InputService* inputs = nullptr;
};

// ----------------------------------------------------------------------------------

/**
 * @brief Canvas instance of a 2D mesh.
 */
NC_COMPONENT_API( MeshInstance2DComponent )
{
    NC_PROPERTY()
    Ref<Mesh> mesh;

    NC_PROPERTY()
    uint8_t layer_index = 0;

    /**
     * @brief Canvas sort key. Higher values draw later.
     */
    NC_PROPERTY()
    uint32_t z_order = 0;

    /**
     * @brief The internal canvas item RID, populated by the engine. DO NOT TOUCH.
     */
    NC_PROPERTY( types::PropertyFlags::HIDDEN )
    RID internal_handle = 0;
};

// vestigial
NC_COMPONENT( EcsCircleDraw )
{
    float radius = 1.0f;
    Color color{ 0, 0, 0, 255 };
    bool filled = false;
    bool edge   = false;
};

// ----------------------------------------------------------------------------------

// TODO: turn into a 2x3 matrix
NC_COMPONENT_API( Transform2DComponent )
{
    /**
     * @brief Local translation.
     */
    NC_PROPERTY()
    Vec2f position;

    /**
     * @brief Local non-uniform scale.
     */
    NC_PROPERTY()
    Vec2f scale = Vec2f( 1, 1 );

    /**
     * @brief Local rotation around Z, in degrees.
     */
    NC_PROPERTY()
    float angle = 0.0f;

    /**
     * @brief Global transform, auto-computed.
     */
    NC_PROPERTY( types::PropertyFlags::READ_ONLY )
    Mat3f global = Mat3f::identity();

    Vec2f get_world_center_point() const;

    /**
     * @brief Compose 3x3 transform/model matrix from
     * the local position, angle and size.
     */
    Mat3f to_matrix() const;

    /**
     * @brief Parent contribution to the global transform.
     *
     * Always the full parent global. Transform2D has no inherit flags.
     */
    Mat3f parent_contrib( const Mat3f& parent_global ) const;
};

NC_COMPONENT_API( Transform3DComponent )
{
    /**
     * @brief Local translation.
     */
    NC_PROPERTY()
    Vec3f translation = Vec3f();

    /**
     * @brief Local rotation.
     */
    NC_PROPERTY()
    Quaternion rotation = Quaternion::identity();

    /**
     * @brief Local scale.
     */
    NC_PROPERTY()
    Vec3f scale = Vec3f( 1, 1, 1 );

    /**
     * @brief Global transform, auto-computed.
     */
    NC_PROPERTY( types::PropertyFlags::READ_ONLY )
    Mat4f global = Mat4f::identity();

    NC_PROPERTY()
    bool inherit_position = true;

    NC_PROPERTY()
    bool inherit_rotation = true;

    NC_PROPERTY()
    bool inherit_scale = true;

    /**
     * @brief Compose 4x4 transform/model matrix from
     * the local translation, rotation and scale.
     */
    Mat4f to_matrix() const;
    /**
     * @brief Decompose 4x4 transform/model matrix to
     * local translation, rotation and scale.
     */
    void from_matrix( const Mat4f& xform );

    Mat4f parent_contrib( const Mat4f& parent_global ) const;
};

/**
 * @brief Spatial constraints to be applied to a Transform3D component.
 */
NC_COMPONENT_API( Constraints3DComponent )
{
    NC_PROPERTY()
    bool lock_position_x = false;

    NC_PROPERTY()
    bool lock_position_y = false;

    NC_PROPERTY()
    bool lock_position_z = false;

    void apply_position_locks( Transform3DComponent * xform ) const;
};

// ----------------------------------------------------------------------------------

NC_COMPONENT_API( WindowComponent )
{
    NC_PROPERTY( types::PropertyFlags::HIDDEN )
    WinID source = INVALID_WIN_ID; // The window ID, from WindowService.

    NC_PROPERTY( types::PropertyFlags::HIDDEN )
    RID swapchain;

    NC_PROPERTY()
    StringView title = "NCORE Engine";

    NC_PROPERTY()
    Vec2i resolution = Vec2i();

    NC_PROPERTY()
    WindowMode mode = WindowMode::WINDOWED;

    NC_PROPERTY()
    bool visible = false;

    NC_PROPERTY()
    float pixels_per_meter = 0;
};

NC_COMPONENT_API( WindowResizedComponent )
{
    NC_PROPERTY()
    Vec2i new_size;
};

NC_COMPONENT_API( MainWindowTag ){};

} // namespace nc
