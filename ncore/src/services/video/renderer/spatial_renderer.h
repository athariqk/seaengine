// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: spatial_renderer.h

#pragma once

#include <ncore/core/memory.h>

#include "../renderer.h"

namespace nc {

/**
 * @brief Owns cameras, spatial items and the 3D draw list.
 */
class SpatialRenderer : public IRenderer {
    NCLASS( SpatialRenderer, IRenderer )

public:
    SpatialRenderer( GfxInterface* p_gfx_api, RenderStorage* p_storage, RenderStats* p_stats ) :
        IRenderer( p_gfx_api, p_storage, p_stats )
    {}

    /**
     * @brief Draw every queued spatial item from the given camera.
     */
    void render( const RenderTarget& p_target, const FrameInfo& p_frame_info, RID p_camera );

    void end_frame() override;
    void shutdown() override;
    bool free( RID p_rid ) override;
    bool owns( RID p_rid ) const override;

    RID spatial_item_create();
    void spatial_item_set_mesh( RID p_spatial_item, RID p_gpu_mesh );
    /**
     * @brief Get GPU mesh bound to a spatial item (0 when none/unowned).
     */
    RID spatial_item_get_mesh( RID p_spatial_item );
    void spatial_item_set_transform( RID p_spatial_item, const Mat4f& p_transform );
    void spatial_item_set_material( RID p_spatial_item, RID p_material );
    /**
     * @brief Set the default instance count used by spatial_item_draw().
     *
     * A draw call passing 0 as its own instance count uses this value.
     */
    void spatial_item_set_instancing( RID p_spatial_item, uint32_t p_instance_count );
    /**
     * @brief Queue a spatial item to be rendered next frame.
     * @param p_layer_index Mesh layer to draw, or MESH_DEFAULT_LAYER to use the mesh's active layer.
     * @param p_instance_count Instance count override, or 0 to use the item's default.
     */
    void
    spatial_item_draw( RID p_spatial_item, uint16_t p_layer_index = MESH_DEFAULT_LAYER, uint32_t p_instance_count = 0 );

    RID camera_create();
    void camera_set_transform( RID p_camera, const Mat4f& p_transform );
    void camera_set_projection( RID p_camera, float p_fov, float p_z_near, float p_z_far );
    void camera_set_display_size( RID p_camera, Vec2i p_size );
    Mat4f camera_get_transform( RID p_camera );
    Mat4f camera_get_perspective_proj( RID p_camera );

    /// Sentinel layer index: resolve the layer from the GPU mesh's active layer.
    static constexpr uint16_t MESH_DEFAULT_LAYER = 0xFFFF;

private:
    /**
     * @brief CPU-side attributes of a spatial camera.
     *
     * Private to the renderer: callers mutate it only through the camera_* setters.
     * The projection cache is recomputed when one of the projection inputs changes.
     */
    struct CameraAttribs {
        Mat4f transform = Mat4f::identity();
        float fov       = 1.5708f; // a.k.a angle-of-view (in radians).
        float z_near    = 0.1f;    // Near clipping plane.
        float z_far     = 100.0f;  // Far clipping plane.
        Vec2i display_size;

        Mat4f cached_proj    = Mat4f::identity();
        float cached_fov     = -1.0f;
        float cached_znear   = 0.0f;
        float cached_zfar    = 0.0f;
        Vec2i cached_display = {};
    };

    struct SpatialItem {
        RID material;
        RID gpu_mesh;
        Mat4f transform         = Mat4f::identity();
        Mat4f normal_matrix     = Mat4f::identity();
        uint32_t instance_count = 1;
    };

    struct SpatialInstanceData {
        Mat4f model_matrix;
        Mat4f normal_matrix;
    };

    // Keeps the C++ block, the size Diligent publishes to VkPushConstantRange, and
    // ConstantBuffer<SpatialInstance> in spatial.slang in lockstep.
    static_assert(
        sizeof( SpatialInstanceData ) == RenderStorage::SPATIAL_PUSH_CONSTANT_UINTS * 4,
        "SpatialInstanceData must match spatial.slang SpatialInstance and SPATIAL_PUSH_CONSTANT_UINTS"
    );

    struct SpatialDrawCmd {
        SpatialItem* item    = nullptr;
        uint64_t sort_key    = 0;
        uint32_t instancing  = 1;
        uint16_t layer_index = 0;
    };

    Mat4f camera_perspective_get_impl( CameraAttribs& p_attribs );

private:
    RIDPool<SpatialItem> spatial_items;
    RIDPool<CameraAttribs> cameras{ 16 };
    BumpAllocator<SpatialDrawCmd> draw_list{ 4096 };
    BumpAllocator<uint32_t> sort_indices{ 4096 };
};

} // namespace nc
