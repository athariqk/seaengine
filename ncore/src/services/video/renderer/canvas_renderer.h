// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: canvas_renderer.h

#pragma once

#include <ncore/foundation/memory.h>
#include <ncore/services/video/renderer/vertex_format.h>

#include "../renderer.h"

namespace nc {

/**
 * @brief Owns canvas (2D) items, their GPU buffers and the 2D draw list.
 */
class CanvasRenderer : public IRenderer {
    NCLASS( CanvasRenderer, IRenderer )

public:
    CanvasRenderer( GfxInterface* p_gfx_api, RenderStorage* p_storage, RenderStats* p_stats ) :
        IRenderer( p_gfx_api, p_storage, p_stats )
    {}

    /**
     * @brief Draw every queued canvas item into the given target.
     */
    void render( const RenderTarget& p_target, const FrameInfo& p_frame_info );

    void end_frame() override;
    void shutdown() override;
    bool free( RID p_rid ) override;
    bool owns( RID p_rid ) const override;

    RID canvas_item_create();
    void canvas_item_set_material( RID p_canvas_item, RID p_material );
    void canvas_item_set_clipping( RID p_canvas_item, Rect2i p_clip );
    void canvas_item_set_transform( RID p_canvas_item, const Mat3f& p_transform );
    void canvas_item_add_triangles( RID p_canvas_item, Span<const Vertex2D> p_verts, Span<const uint32_t> p_indices );
    /**
     * @brief Add a simple 2D rectangle to the canvas item.
     */
    void canvas_item_add_quad(
        RID p_canvas_item, Vec2f p_points[4], Rect2i p_uv_rect = Rect2i( 0, 0, 1, 1 ),
        Color p_tint = Color( 255, 255, 255, 255 ), RID p_texture = 0
    );
    /**
     * @brief Draw a canvas (2D) item.
     *
     * Pushes a new Canvas draw call to the draw list to be rendered next frame.
     */
    void canvas_item_draw( RID p_canvas_item, uint32_t z_order = 0 );
    void canvas_item_draw(
        RID p_canvas_item, Span<const Vertex2D> p_verts_override, Span<const uint32_t> p_indices_override,
        RID p_texture_override, Rect2i p_clip_override, uint32_t z_order = 0
    );

private:
    struct CanvasItem {
        RID material;
        RID texture;
        Rect2i clip;
        Mat3f transform = Mat3f::identity();
        DynamicArray<Vertex2D> verts;
        DynamicArray<uint32_t> indices;
    };

    // number of 32-bit constants: 16 floats + 12 floats = 28 uints
    struct CanvasInstanceData {
        alignas( 16 ) Mat4f view_proj_matrix; // 2D ortho projection for the canvas pass
        Vec4f model_matrix_col0;
        Vec4f model_matrix_col1;
        Vec4f model_matrix_col2;
    };

    struct CanvasDrawCmd {
        CanvasItem* item = nullptr;
        uint32_t z_order = 0; // higher draws on top; submission order is preserved within a z
        RID texture_override;
        Rect2i clip_override;
        // When set, the geometry below replaces the item's own. The spans are borrowed
        // from the caller and must outlive the frame.
        uint32_t idx_count  = 0;
        uint32_t start_vert = 0;
        uint32_t start_idx  = 0;
        Span<const Vertex2D> verts_override;
        Span<const uint32_t> indices_override;
    };

private:
    void ensure_vertex_buffer( uint32_t p_needed_verts );
    void ensure_index_buffer( uint32_t p_needed_ids );

private:
    RID vbo;
    RID ibo;
    uint32_t vbo_size = 0;
    uint32_t ibo_size = 0;

    DynamicArray<Vertex2D> verts_staging;
    DynamicArray<uint32_t> indices_staging;
    uint32_t staging_vert_count  = 0;
    uint32_t staging_idx_count   = 0;
    uint32_t override_vert_count = 0;
    uint32_t override_idx_count  = 0;

    RIDPool<CanvasItem> canvas_items;
    BumpAllocator<CanvasDrawCmd> draw_list{ 4096 };
    BumpAllocator<uint32_t> sort_indices{ 4096 };
};

} // namespace nc
