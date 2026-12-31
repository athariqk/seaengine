// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: spatial_renderer.h

#pragma once

#include <ncore/graphics/renderer.h>
#include <ncore/memory.h>

#include "render_target.h"

/**
 * @brief Owns cameras, spatial items and the 3D draw list.
 */
class SpatialRenderer : public nc::IRenderer {
    NCLASS( SpatialRenderer, nc::IRenderer )

public:
    /// Sentinel layer index: resolve the layer from the GPU mesh's active layer.
    static constexpr uint16_t MESH_DEFAULT_LAYER = 0xFFFF;

public:
    SpatialRenderer( nc::RenderDevice* p_device, nc::RenderStats* p_stats ) : nc::IRenderer( p_device, p_stats ) {}

    /**
     * @brief Draw every queued spatial item from the given camera into the internal HDR target.
     */
    bool render(
        const FrameInfo& p_frame_info, nc::RID p_camera, nc::Vec2i p_size, const nc::Color& p_clear_color,
        bool p_clear
    );

    nc::RID get_output_color() const;
    nc::RID get_output_depth() const;
    nc::Vec2i get_output_size() const;
    const nc::RenderDevice::SceneData& get_scene_data() const NC_LIFETIME_BOUND;

    void end_frame() override;
    void shutdown() override;
    bool free( nc::RID p_rid ) override;
    bool owns( nc::RID p_rid ) const override;

    nc::RID spatial_item_create();
    void spatial_item_set_mesh( nc::RID p_spatial_item, nc::RID p_gpu_mesh );
    /**
     * @brief Get GPU mesh bound to a spatial item (0 when none/unowned).
     */
    nc::RID spatial_item_get_mesh( nc::RID p_spatial_item );
    void spatial_item_set_transform( nc::RID p_spatial_item, const nc::Mat4f& p_transform );
    void spatial_item_set_material( nc::RID p_spatial_item, nc::RID p_material );
    /**
     * @brief Set the default instance count used by spatial_item_draw().
     *
     * A draw call passing 0 as its own instance count uses this value.
     */
    void spatial_item_set_instancing( nc::RID p_spatial_item, uint32_t p_instance_count );
    /**
     * @brief Queue a spatial item to be rendered next frame.
     * @param p_layer_index Mesh layer to draw, or MESH_DEFAULT_LAYER to use the mesh's active layer.
     * @param p_instance_count Instance count override, or 0 to use the item's default.
     */
    void spatial_item_draw(
        nc::RID p_spatial_item, uint16_t p_layer_index = MESH_DEFAULT_LAYER, uint32_t p_instance_count = 0
    );

    nc::RID camera_create();
    void camera_set_transform( nc::RID p_camera, const nc::Mat4f& p_transform );
    void camera_set_projection( nc::RID p_camera, float p_fov, float p_z_near, float p_z_far );
    void camera_set_display_size( nc::RID p_camera, nc::Vec2i p_size );
    nc::Mat4f camera_get_transform( nc::RID p_camera );
    nc::Mat4f camera_get_perspective_proj( nc::RID p_camera );

private:
    /**
     * @brief CPU-side attributes of a spatial camera.
     */
    struct CameraAttribs {
        nc::Mat4f transform = nc::Mat4f::identity();
        float fov           = 1.5708f; // a.k.a angle-of-view (in radians).
        float z_near        = 0.1f;    // Near clipping plane.
        float z_far         = 100.0f;  // Far clipping plane.
        nc::Vec2i display_size;

        nc::Mat4f cached_proj    = nc::Mat4f::identity();
        float cached_fov         = -1.0f;
        float cached_znear       = 0.0f;
        float cached_zfar        = 0.0f;
        nc::Vec2i cached_display = {};
    };

    struct SpatialItem {
        nc::RID material;
        nc::RID gpu_mesh;
        nc::Mat4f transform     = nc::Mat4f::identity();
        nc::Mat4f normal_matrix = nc::Mat4f::identity();
        uint32_t instance_count = 1;
    };

    // number of 32-bit constants: 16 floats + 16 floats = 32 consts
    struct SpatialInstanceData {
        nc::Mat4f model_matrix;
        nc::Mat4f normal_matrix;
    };

    struct SpatialDrawCmd {
        SpatialItem* item    = nullptr;
        uint64_t sort_key    = 0;
        uint32_t instancing  = 1;
        uint16_t layer_index = 0;
        bool transparent     = false;
    };

    nc::Mat4f camera_perspective_get_impl( CameraAttribs& p_attribs );

private:
    GpuRenderTarget _scene_target;
    nc::RenderDevice::SceneData _scene_data{};
    nc::RIDPool<SpatialItem> spatial_items;
    nc::RIDPool<CameraAttribs> cameras{ 16 };
    nc::BumpAllocator<SpatialDrawCmd> draw_list{ 4096 };
    nc::BumpAllocator<uint32_t> sort_indices{ 4096 };
};
