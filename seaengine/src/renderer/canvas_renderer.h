// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: canvas_renderer.h

#pragma once

#include <ncore/graphics/renderer.h>
#include <ncore/graphics/vertex_format.h>
#include <ncore/memory.h>

/**
 * @brief Owns canvas (2D) items, their GPU buffers and the 2D draw list.
 */
class CanvasRenderer : public nc::IRenderer {
    NCLASS( CanvasRenderer, nc::IRenderer )

public:
    CanvasRenderer( nc::RenderDevice* p_device, nc::RenderStats* p_stats ) : IRenderer( p_device, p_stats ) {}

    /**
     * @brief Draw every queued canvas item into the given target.
     */
    void render( const RenderTarget& p_target, const FrameInfo& p_frame_info );

    /**
     * @brief Draw a fullscreen quad with a canvas material into a target.
     */
    void render_fullscreen_material( const RenderTarget& p_target, nc::RID p_material, const char* p_pass_name = "Post" );

    void end_frame() override;
    void shutdown() override;
    bool free( nc::RID p_rid ) override;
    bool owns( nc::RID p_rid ) const override;

    nc::RID canvas_item_create();
    void canvas_item_set_material( nc::RID p_canvas_item, nc::RID p_material );
    void canvas_item_set_clipping( nc::RID p_canvas_item, nc::Rect2i p_clip );
    void canvas_item_set_transform( nc::RID p_canvas_item, const nc::Mat3f& p_transform );
    void canvas_item_add_triangles(
        nc::RID p_canvas_item, nc::Span<const nc::Vertex2D> p_verts, nc::Span<const uint32_t> p_indices
    );
    /**
     * @brief Add a simple 2D rectangle to the canvas item.
     */
    void canvas_item_add_quad(
        nc::RID p_canvas_item, nc::Vec2f p_points[4], nc::Rect2i p_uv_rect = nc::Rect2i( 0, 0, 1, 1 ),
        nc::Color p_tint = nc::Color( 255, 255, 255, 255 ), nc::RID p_texture = 0
    );
    /**
     * @brief Draw a canvas (2D) item.
     *
     * Pushes a new Canvas draw call to the draw list to be rendered next frame.
     */
    void canvas_item_draw( nc::RID p_canvas_item, uint32_t z_order = 0 );
    void canvas_item_draw(
        nc::RID p_canvas_item, nc::Span<const nc::Vertex2D> p_verts_override,
        nc::Span<const uint32_t> p_indices_override, nc::RID p_texture_override, nc::Rect2i p_clip_override,
        uint32_t z_order = 0
    );

private:
    struct CanvasItem {
        nc::RID material;
        nc::RID texture;
        nc::Rect2i clip;
        nc::Mat3f transform = nc::Mat3f::identity();
        nc::DynamicArray<nc::Vertex2D> verts;
        nc::DynamicArray<uint32_t> indices;
    };

    // number of 32-bit constants: 16 floats + 12 floats = 28 uints
    struct CanvasInstanceData {
        alignas( 16 ) nc::Mat4f view_proj_matrix; // 2D ortho projection for the canvas pass
        nc::Vec4f model_matrix_col0;
        nc::Vec4f model_matrix_col1;
        nc::Vec4f model_matrix_col2;
    };

    struct CanvasDrawCmd {
        CanvasItem* item = nullptr;
        uint32_t z_order = 0; // higher draws on top; submission order is preserved within a z
        nc::RID texture_override;
        nc::Rect2i clip_override;
        // When set, the geometry below replaces the item's own. The spans are borrowed
        // from the caller and must outlive the frame.
        uint32_t idx_count  = 0;
        uint32_t start_vert = 0;
        uint32_t start_idx  = 0;
        nc::Span<const nc::Vertex2D> verts_override;
        nc::Span<const uint32_t> indices_override;
    };

private:
    void ensure_vertex_buffer( uint32_t p_needed_verts );
    void ensure_index_buffer( uint32_t p_needed_ids );
    void ensure_fullscreen_buffers();

private:
    nc::RID _vbo;
    nc::RID _ibo;
    uint32_t _vbo_size = 0;
    uint32_t _ibo_size = 0;
    nc::RID _fullscreen_vbo;
    nc::RID _fullscreen_ibo;

    nc::DynamicArray<nc::Vertex2D> _verts_staging;
    nc::DynamicArray<uint32_t> _indices_staging;
    uint32_t _staging_vert_count  = 0;
    uint32_t _staging_idx_count   = 0;
    uint32_t _override_vert_count = 0;
    uint32_t _override_idx_count  = 0;

    nc::RIDPool<CanvasItem> _canvas_items;
    nc::BumpAllocator<CanvasDrawCmd> _draw_list{ 4096 };
    nc::BumpAllocator<uint32_t> _sort_indices{ 4096 };
};
