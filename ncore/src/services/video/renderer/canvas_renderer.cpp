// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: canvas_renderer.cpp

#include "canvas_renderer.h"

#include <algorithm>
#include <cstring>

#include <ncore/services/video/gfx_interface.h>
#include <ncore/utils/log.h>
#include <utils/profiler.h>

namespace nc {

void CanvasRenderer::render( const RenderTarget& p_target, const FrameInfo& p_frame_info )
{
    NC_ZONE_NAMED( "CanvasRenderer::render" )

    uint32_t total_verts = override_vert_count + staging_vert_count;
    uint32_t total_ids   = override_idx_count + staging_idx_count;

    if (total_verts == 0 || total_ids == 0)
        return;

    gfx_api->set_queue( GpuQueue::GRAPHICS );
    gfx_api->set_context_state( false );

    Vec2i target_size = p_target.rect.size();

    if (!p_target.render_texture_view || target_size.x <= 0 || target_size.y <= 0) {
        NC_LOG_TRACE_C( log::GRAPHICS, "canvas render SKIPPED: invalid target" );
        return;
    }

    // canvas never binds a depth-stencil view

    const void* rtvs[] = { p_target.render_texture_view };
    Rect2i full_rect( 0, 0, target_size.x, target_size.y );
    GfxInterface::Viewport vp{
        .rect = Rect2f( 0.0f, 0.0f, static_cast<float>( target_size.x ), static_cast<float>( target_size.y ) )
    };

    GpuTimerScope gpu_timer( *this, "Canvas" );

    gfx_api->render_target_bind( rtvs, nullptr );
    gfx_api->render_target_set_viewport( { &vp, 1 } );
    gfx_api->render_target_set_scissor_rect( { &full_rect, 1 } );

    ensure_vertex_buffer( total_verts );
    ensure_index_buffer( total_ids );

    // one contiguous staging pass followed by a single DISCARD upload. Partial
    // writes would need Map() per region, and the first DISCARD would throw away
    // everything already written in this frame.
    verts_staging.resize( total_verts );
    indices_staging.resize( total_ids );

    uint32_t vert_off = 0;
    uint32_t idx_off  = 0;

    for (size_t i = 0; i < draw_list.head(); ++i) {
        auto* cmd = draw_list[i];
        if (!cmd || !cmd->item)
            continue;

        auto verts_view = Span<const Vertex2D>( cmd->item->verts );
        auto idx_view   = Span<const uint32_t>( cmd->item->indices );
        const auto v    = cmd->verts_override.size() > 0 ? cmd->verts_override : verts_view;
        const auto ix   = cmd->indices_override.size() > 0 ? cmd->indices_override : idx_view;
        cmd->start_vert = vert_off;
        cmd->start_idx  = idx_off;

        if (!v.empty()) {
            std::memcpy( verts_staging.data() + vert_off, v.data(), v.size() * sizeof( Vertex2D ) );
            vert_off += static_cast<uint32_t>( v.size() );
        }
        if (!ix.empty()) {
            std::memcpy( indices_staging.data() + idx_off, ix.data(), ix.size() * sizeof( uint32_t ) );
            idx_off += static_cast<uint32_t>( ix.size() );
        }
    }

    if (vert_off > 0) {
        gfx_api->buffer_data_write( vbo, verts_staging.data(), static_cast<size_t>( vert_off ) * sizeof( Vertex2D ) );
    }
    if (idx_off > 0) {
        gfx_api->buffer_data_write( ibo, indices_staging.data(), static_cast<size_t>( idx_off ) * sizeof( uint32_t ) );
    }

    gfx_api->buffer_vertices_bind( { &vbo, 1 }, 0 );
    gfx_api->buffer_index_bind( ibo, 0 );

    // Sort canvas draws by z-order. A stable sort preserves submission order
    // within the same z, which is the correct blend order for non-depth-tested
    // alpha-blended geometry.
    auto& order = sort_indices;
    order.reset();
    for (size_t i = 0; i < draw_list.head(); ++i) {
        auto ptr = order.alloc();
        if (!ptr)
            break;
        *ptr = static_cast<uint32_t>( i );
    }
    std::stable_sort( order.begin(), order.end(), [&]( uint32_t a, uint32_t b ) {
        return draw_list[a]->z_order < draw_list[b]->z_order;
    } );

    // The 2D ortho projection lives in a push constant now. The data persists on
    // the SRB, so set it once and only re-commit after each PSO bind.
    const float sx = static_cast<float>( target_size.x );
    const float sy = static_cast<float>( target_size.y );
    // clang-format off
	// calculate view-proj-matrix
    auto vpm = Mat4f(
        Vec4f(  2.0f / sx,  0.0f,      0.0f,   0.0f ),
		Vec4f(  0.0f,      -2.0f / sy, 0.0f,   0.0f ),
		Vec4f(  0.0f,       0.0f,      1.0f,   0.0f ),
        Vec4f( -1.0f,       1.0f,      0.0f,   1.0f )
    );
    // clang-format on

    // draw instances
    for (uint32_t idx : order) {
        auto* cmd = draw_list[idx];
        if (!cmd || !cmd->item || cmd->idx_count == 0)
            continue;

        RID material = cmd->item->material;
        if (cmd->texture_override)
            storage->material_set_texture( material, "texture", cmd->texture_override );

        const bool pso_rebound = storage->material_bind( material, false );

        CanvasInstanceData instance{
            .view_proj_matrix  = vpm,
            .model_matrix_col0 = Vec4f( cmd->item->transform.col0 ),
            .model_matrix_col1 = Vec4f( cmd->item->transform.col1 ),
            .model_matrix_col2 = Vec4f( cmd->item->transform.col2 )
        };
        const RID canvas_push_binding = storage->get_canvas_PC_binding();
        gfx_api->set_inline_constants(
            canvas_push_binding, RenderStorage::SHADER_INSTANCE_VARNAME, &instance, 0,
            RenderStorage::CANVAS_PUSH_CONSTANT_UINTS
        );

        if (pso_rebound)
            gfx_api->resource_binding_commit( canvas_push_binding );

        auto clip = cmd->clip_override;
        if (!clip.has_area())
            clip = cmd->item->clip;
        if (!clip.has_area())
            clip = p_target.rect;

        gfx_api->render_target_set_scissor_rect( { &clip, 1 } );

        gfx_api->draw_indexed( cmd->idx_count, cmd->start_idx, cmd->start_vert );
    }
}

void CanvasRenderer::end_frame()
{
    draw_list.reset();
    sort_indices.reset();
    staging_vert_count  = 0;
    staging_idx_count   = 0;
    override_vert_count = 0;
    override_idx_count  = 0;
}

void CanvasRenderer::shutdown()
{
    end_frame();

    if (vbo.is_valid())
        gfx_api->destroy_rid( vbo );
    if (ibo.is_valid())
        gfx_api->destroy_rid( ibo );
    vbo      = RID::INVALID;
    ibo      = RID::INVALID;
    vbo_size = 0;
    ibo_size = 0;

    canvas_items.release_all();
}

bool CanvasRenderer::free( RID p_rid )
{
    return canvas_items.release( p_rid );
}

bool CanvasRenderer::owns( RID p_rid ) const
{
    return canvas_items.contains( p_rid );
}

RID CanvasRenderer::canvas_item_create()
{
    return canvas_items.acquire();
}

void CanvasRenderer::canvas_item_set_material( RID p_canvas_item, RID p_material )
{
    auto item      = canvas_items.get_or_fail( p_canvas_item );
    item->material = p_material;
}

void CanvasRenderer::canvas_item_set_clipping( RID p_canvas_item, Rect2i clip )
{
    auto item  = canvas_items.get_or_fail( p_canvas_item );
    item->clip = clip;
}

void CanvasRenderer::canvas_item_set_transform( RID p_canvas_item, const Mat3f& p_transform )
{
    auto item       = canvas_items.get_or_fail( p_canvas_item );
    item->transform = p_transform;
}

void CanvasRenderer::canvas_item_add_triangles(
    RID p_canvas_item, Span<const Vertex2D> verts, Span<const uint32_t> indices
)
{
    auto item = canvas_items.get_or_fail( p_canvas_item );
    item->verts.assign( verts.begin(), verts.end() );
    item->indices.assign( indices.begin(), indices.end() );
}

void CanvasRenderer::canvas_item_add_quad(
    RID p_canvas_item, Vec2f p_points[4], Rect2i p_uv_rect, Color p_tint, RID p_texture
)
{
    float u0 = static_cast<float>( p_uv_rect.x );
    float v0 = static_cast<float>( p_uv_rect.y );
    float u1 = static_cast<float>( p_uv_rect.w );
    float v1 = static_cast<float>( p_uv_rect.h );

    uint32_t c = static_cast<uint32_t>( p_tint.r ) | ( static_cast<uint32_t>( p_tint.g ) << 8 ) |
                 ( static_cast<uint32_t>( p_tint.b ) << 16 ) | ( static_cast<uint32_t>( p_tint.a ) << 24 );

    Vertex2D vertices[4] = {
        { p_points[0].x, p_points[0].y, u0, v0, c },
        { p_points[1].x, p_points[1].y, u1, v0, c },
        { p_points[2].x, p_points[2].y, u1, v1, c },
        { p_points[3].x, p_points[3].y, u0, v1, c }
    };

    uint32_t indices[6] = { 0, 1, 2, 2, 3, 0 };

    auto item     = canvas_items.get_or_fail( p_canvas_item );
    item->texture = p_texture;
    canvas_item_add_triangles( p_canvas_item, vertices, indices );
}

void CanvasRenderer::canvas_item_draw( RID p_canvas_item, uint32_t z_order )
{
    auto item = canvas_items.get_or_fail( p_canvas_item );
    auto cmd  = draw_list.emplace();
    if (!cmd) {
        NC_LOG_ERROR_C( log::GRAPHICS, "canvas_item_draw: canvas draw command arena is full, draw skipped" );
        return;
    }

    cmd->item             = item;
    cmd->idx_count        = static_cast<uint32_t>( item->indices.size() );
    cmd->texture_override = item->texture;
    cmd->z_order          = z_order;

    staging_vert_count += static_cast<uint32_t>( item->verts.size() );
    staging_idx_count += static_cast<uint32_t>( item->indices.size() );
}

void CanvasRenderer::canvas_item_draw(
    RID p_canvas_item, Span<const Vertex2D> p_verts_override, Span<const uint32_t> p_indices_override,
    RID p_texture_override, Rect2i p_clip_override, uint32_t z_order
)
{
    auto item = canvas_items.get_or_fail( p_canvas_item );
    auto cmd  = draw_list.emplace();
    if (!cmd) {
        NC_LOG_ERROR_C( log::GRAPHICS, "canvas_item_draw: canvas draw command arena is full, draw skipped" );
        return;
    }

    cmd->item             = item;
    cmd->idx_count        = static_cast<uint32_t>( p_indices_override.size() );
    cmd->verts_override   = p_verts_override;
    cmd->indices_override = p_indices_override;
    cmd->texture_override = p_texture_override;
    cmd->clip_override    = p_clip_override;
    cmd->z_order          = z_order;

    override_vert_count += static_cast<uint32_t>( p_verts_override.size() );
    override_idx_count += static_cast<uint32_t>( p_indices_override.size() );
}

void CanvasRenderer::ensure_vertex_buffer( uint32_t p_needed_verts )
{
    size_t required = p_needed_verts * sizeof( Vertex2D );
    if (required <= vbo_size * sizeof( Vertex2D ))
        return;

    // Grow to the next power of two to reduce how often the buffer is recreated.
    uint32_t new_capacity = vbo_size ? vbo_size : 1;
    while (new_capacity < p_needed_verts)
        new_capacity <<= 1;
    gfx::BufferDesc desc;
    desc.debug_name      = "Canvas Vertex Buffer";
    desc.size            = new_capacity * sizeof( Vertex2D );
    desc.usage           = gfx::ResourceUsage::DYNAMIC;
    desc.cpu_access_mask = gfx::ResourceCpuAccessFlags::WRITE;
    desc.bind_mask       = gfx::ResourceBindFlags::VERTEX_BUFFER;

    gfx_api->destroy_rid( vbo );

    vbo      = gfx_api->buffer_create( desc );
    vbo_size = new_capacity;
}

void CanvasRenderer::ensure_index_buffer( uint32_t p_needed_ids )
{
    size_t required = p_needed_ids * sizeof( uint32_t );
    if (required <= ibo_size * sizeof( uint32_t ))
        return;

    // Grow to the next power of two to reduce how often the buffer is recreated.
    uint32_t new_capacity = ibo_size ? ibo_size : 1;
    while (new_capacity < p_needed_ids)
        new_capacity <<= 1;
    gfx::BufferDesc desc;
    desc.debug_name      = "Canvas Index Buffer";
    desc.size            = new_capacity * sizeof( uint32_t );
    desc.usage           = gfx::ResourceUsage::DYNAMIC;
    desc.cpu_access_mask = gfx::ResourceCpuAccessFlags::WRITE;
    desc.bind_mask       = gfx::ResourceBindFlags::INDEX_BUFFER;

    gfx_api->destroy_rid( ibo );

    ibo      = gfx_api->buffer_create( desc );
    ibo_size = new_capacity;
}

} // namespace nc
