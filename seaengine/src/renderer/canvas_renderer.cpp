// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: canvas_renderer.cpp

#include "canvas_renderer.h"

#include <algorithm>
#include <cstring>

#include <ncore/graphics/gfx_interface.h>
#include <ncore/utils/log.h>
#include <ncore/utils/profiler.h>

void CanvasRenderer::render( const RenderTarget& p_target, const FrameInfo& p_frame_info )
{
    NC_ZONE_NAMED( "CanvasRenderer::render" )

    uint32_t total_verts = _override_vert_count + _staging_vert_count;
    uint32_t total_ids   = _override_idx_count + _staging_idx_count;

    if (total_verts == 0 || total_ids == 0)
        return;

    _device->get_graphics_api()->set_queue( nc::GpuQueue::GRAPHICS );
    _device->get_graphics_api()->set_context_state( false );

    nc::Vec2i target_size = p_target.rect.size();

    if (!p_target.render_texture_view || target_size.x <= 0 || target_size.y <= 0) {
        NC_LOG_TRACE_C( nc::log::GRAPHICS, "canvas render SKIPPED: invalid target" );
        return;
    }

    // canvas never binds a depth-stencil view

    const void* rtvs[] = { p_target.render_texture_view };
    nc::Rect2i full_rect( 0, 0, target_size.x, target_size.y );
    nc::GfxInterface::Viewport vp{
        .rect = nc::Rect2f( 0.0f, 0.0f, static_cast<float>( target_size.x ), static_cast<float>( target_size.y ) )
    };

    GpuTimerScope gpu_timer( *this, "Canvas" );

    _device->get_graphics_api()->render_target_bind( rtvs, nullptr );
    _device->get_graphics_api()->render_target_set_viewport( { &vp, 1 } );
    _device->get_graphics_api()->render_target_set_scissor_rect( { &full_rect, 1 } );

    ensure_vertex_buffer( total_verts );
    ensure_index_buffer( total_ids );

    // one contiguous staging pass followed by a single DISCARD upload. Partial
    // writes would need Map() per region, and the first DISCARD would throw away
    // everything already written in this frame.
    _verts_staging.resize( total_verts );
    _indices_staging.resize( total_ids );

    uint32_t vert_off = 0;
    uint32_t idx_off  = 0;

    for (size_t i = 0; i < _draw_list.head(); ++i) {
        auto* cmd = _draw_list[i];
        if (!cmd || !cmd->item)
            continue;

        auto verts_view = nc::Span<const nc::Vertex2D>( cmd->item->verts );
        auto idx_view   = nc::Span<const uint32_t>( cmd->item->indices );
        const auto v    = cmd->verts_override.size() > 0 ? cmd->verts_override : verts_view;
        const auto ix   = cmd->indices_override.size() > 0 ? cmd->indices_override : idx_view;
        cmd->start_vert = vert_off;
        cmd->start_idx  = idx_off;

        if (!v.empty()) {
            std::memcpy( _verts_staging.data() + vert_off, v.data(), v.size() * sizeof( nc::Vertex2D ) );
            vert_off += static_cast<uint32_t>( v.size() );
        }
        if (!ix.empty()) {
            std::memcpy( _indices_staging.data() + idx_off, ix.data(), ix.size() * sizeof( uint32_t ) );
            idx_off += static_cast<uint32_t>( ix.size() );
        }
    }

    if (vert_off > 0) {
        _device->get_graphics_api()->buffer_data_write(
            _vbo, _verts_staging.data(), static_cast<size_t>( vert_off ) * sizeof( nc::Vertex2D )
        );
    }
    if (idx_off > 0) {
        _device->get_graphics_api()->buffer_data_write(
            _ibo, _indices_staging.data(), static_cast<size_t>( idx_off ) * sizeof( uint32_t )
        );
    }

    _device->get_graphics_api()->buffer_vertices_bind( { &_vbo, 1 }, 0 );
    _device->get_graphics_api()->buffer_index_bind( _ibo, 0 );

    // Sort canvas draws by z-order. A stable sort preserves submission order
    // within the same z, which is the correct blend order for non-depth-tested
    // alpha-blended geometry.
    auto& order = _sort_indices;
    order.reset();
    for (size_t i = 0; i < _draw_list.head(); ++i) {
        auto ptr = order.alloc();
        if (!ptr)
            break;
        *ptr = static_cast<uint32_t>( i );
    }
    std::stable_sort( order.begin(), order.end(), [&]( uint32_t a, uint32_t b ) {
        return _draw_list[a]->z_order < _draw_list[b]->z_order;
    } );

    // The 2D ortho projection lives in a push constant now. The data persists on
    // the SRB, so set it once and only re-commit after each PSO bind.
    const float sx = static_cast<float>( target_size.x );
    const float sy = static_cast<float>( target_size.y );
    // clang-format off
	// calculate view-proj-matrix
    auto vpm = nc::Mat4f(
        nc::Vec4f(  2.0f / sx,  0.0f,      0.0f,   0.0f ),
		nc::Vec4f(  0.0f,      -2.0f / sy, 0.0f,   0.0f ),
		nc::Vec4f(  0.0f,       0.0f,      1.0f,   0.0f ),
        nc::Vec4f( -1.0f,       1.0f,      0.0f,   1.0f )
    );
    // clang-format on

    // draw instances
    for (uint32_t idx : order) {
        auto* cmd = _draw_list[idx];
        if (!cmd || !cmd->item || cmd->idx_count == 0)
            continue;

        nc::RID material = cmd->item->material;
        if (cmd->texture_override)
            _device->material_set_texture( material, "texture", cmd->texture_override );

        const bool pso_rebound = _device->material_bind( material, false );

        CanvasInstanceData instance{
            .view_proj_matrix  = vpm,
            .model_matrix_col0 = nc::Vec4f( cmd->item->transform.col0 ),
            .model_matrix_col1 = nc::Vec4f( cmd->item->transform.col1 ),
            .model_matrix_col2 = nc::Vec4f( cmd->item->transform.col2 )
        };
        const nc::RID canvas_push_binding = _device->get_canvas_ic_binding();
        _device->get_graphics_api()->set_inline_constants(
            canvas_push_binding, nc::RenderDevice::SHADER_INSTANCE_VARNAME, &instance, nc::gfx::ShaderStage::VERTEX, 0,
            nc::RenderDevice::CANVAS_PUSH_CONSTANT_UINTS
        );

        if (pso_rebound)
            _device->get_graphics_api()->resource_binding_commit( canvas_push_binding );

        auto clip = cmd->clip_override;
        if (!clip.has_area())
            clip = cmd->item->clip;
        if (!clip.has_area())
            clip = p_target.rect;

        _device->get_graphics_api()->render_target_set_scissor_rect( { &clip, 1 } );

        _device->get_graphics_api()->draw_indexed( cmd->idx_count, cmd->start_idx, cmd->start_vert );
    }
}

void CanvasRenderer::render_fullscreen_material(
    const RenderTarget& p_target, nc::RID p_material, const char* p_pass_name
)
{
    NC_ZONE_NAMED( "CanvasRenderer::render_fullscreen_material" )

    if (!p_material)
        return;

    auto* gfx = _device->get_graphics_api();
    gfx->set_queue( nc::GpuQueue::GRAPHICS );
    gfx->set_context_state( false );

    const nc::Vec2i target_size = p_target.rect.size();
    if (!p_target.render_texture_view || target_size.x <= 0 || target_size.y <= 0) {
        NC_LOG_TRACE_C( nc::log::GRAPHICS, "fullscreen post SKIPPED: invalid target" );
        return;
    }

    GpuTimerScope gpu_timer( *this, p_pass_name );

    const void* rtvs[] = { p_target.render_texture_view };
    const nc::Rect2i full_rect( 0, 0, target_size.x, target_size.y );
    nc::GfxInterface::Viewport vp{
        .rect = nc::Rect2f( 0.0f, 0.0f, static_cast<float>( target_size.x ), static_cast<float>( target_size.y ) )
    };

    gfx->render_target_bind( rtvs, nullptr );
    gfx->render_target_set_viewport( { &vp, 1 } );
    gfx->render_target_set_scissor_rect( { &full_rect, 1 } );

    ensure_fullscreen_buffers();
    gfx->buffer_vertices_bind( { &_fullscreen_vbo, 1 }, 0 );
    gfx->buffer_index_bind( _fullscreen_ibo, 0 );

    const bool pso_rebound = _device->material_bind( p_material, false );
    CanvasInstanceData instance{
        .view_proj_matrix  = nc::Mat4f::identity(),
        .model_matrix_col0 = nc::Vec4f( 2.0f, 0.0f, 0.0f, 0.0f ),
        .model_matrix_col1 = nc::Vec4f( 0.0f, -2.0f, 0.0f, 0.0f ),
        .model_matrix_col2 = nc::Vec4f( -1.0f, 1.0f, 1.0f, 0.0f )
    };
    const nc::RID binding = _device->get_canvas_ic_binding();
    gfx->set_inline_constants(
        binding, nc::RenderDevice::SHADER_INSTANCE_VARNAME, &instance, nc::gfx::ShaderStage::VERTEX, 0,
        nc::RenderDevice::CANVAS_PUSH_CONSTANT_UINTS
    );
    if (pso_rebound)
        gfx->resource_binding_commit( binding );

    gfx->draw_indexed( 6, 0, 0 );
}

void CanvasRenderer::end_frame()
{
    _draw_list.reset();
    _sort_indices.reset();
    _staging_vert_count  = 0;
    _staging_idx_count   = 0;
    _override_vert_count = 0;
    _override_idx_count  = 0;
}

void CanvasRenderer::shutdown()
{
    end_frame();

    if (_vbo.is_valid())
        _device->get_graphics_api()->free( _vbo );
    if (_ibo.is_valid())
        _device->get_graphics_api()->free( _ibo );
    if (_fullscreen_vbo.is_valid())
        _device->get_graphics_api()->free( _fullscreen_vbo );
    if (_fullscreen_ibo.is_valid())
        _device->get_graphics_api()->free( _fullscreen_ibo );
    _vbo            = nc::RID::INVALID;
    _ibo            = nc::RID::INVALID;
    _fullscreen_vbo = nc::RID::INVALID;
    _fullscreen_ibo = nc::RID::INVALID;
    _vbo_size       = 0;
    _ibo_size       = 0;

    _canvas_items.release_all();
}

bool CanvasRenderer::free( nc::RID p_rid )
{
    return _canvas_items.release( p_rid );
}

bool CanvasRenderer::owns( nc::RID p_rid ) const
{
    return _canvas_items.contains( p_rid );
}

nc::RID CanvasRenderer::canvas_item_create()
{
    return _canvas_items.acquire();
}

void CanvasRenderer::canvas_item_set_material( nc::RID p_canvas_item, nc::RID p_material )
{
    auto item      = _canvas_items.get_or_fail( p_canvas_item );
    item->material = p_material;
}

void CanvasRenderer::canvas_item_set_clipping( nc::RID p_canvas_item, nc::Rect2i clip )
{
    auto item  = _canvas_items.get_or_fail( p_canvas_item );
    item->clip = clip;
}

void CanvasRenderer::canvas_item_set_transform( nc::RID p_canvas_item, const nc::Mat3f& p_transform )
{
    auto item       = _canvas_items.get_or_fail( p_canvas_item );
    item->transform = p_transform;
}

void CanvasRenderer::canvas_item_add_triangles(
    nc::RID p_canvas_item, nc::Span<const nc::Vertex2D> verts, nc::Span<const uint32_t> indices
)
{
    auto item = _canvas_items.get_or_fail( p_canvas_item );
    item->verts.assign( verts.begin(), verts.end() );
    item->indices.assign( indices.begin(), indices.end() );
}

void CanvasRenderer::canvas_item_add_quad(
    nc::RID p_canvas_item, nc::Vec2f p_points[4], nc::Rect2i p_uv_rect, nc::Color p_tint, nc::RID p_texture
)
{
    float u0 = static_cast<float>( p_uv_rect.x );
    float v0 = static_cast<float>( p_uv_rect.y );
    float u1 = static_cast<float>( p_uv_rect.w );
    float v1 = static_cast<float>( p_uv_rect.h );

    uint32_t c = static_cast<uint32_t>( p_tint.r ) | ( static_cast<uint32_t>( p_tint.g ) << 8 ) |
                 ( static_cast<uint32_t>( p_tint.b ) << 16 ) | ( static_cast<uint32_t>( p_tint.a ) << 24 );

    nc::Vertex2D vertices[4] = {
        { p_points[0].x, p_points[0].y, u0, v0, c },
        { p_points[1].x, p_points[1].y, u1, v0, c },
        { p_points[2].x, p_points[2].y, u1, v1, c },
        { p_points[3].x, p_points[3].y, u0, v1, c }
    };

    uint32_t indices[6] = { 0, 1, 2, 2, 3, 0 };

    auto item     = _canvas_items.get_or_fail( p_canvas_item );
    item->texture = p_texture;
    canvas_item_add_triangles( p_canvas_item, vertices, indices );
}

void CanvasRenderer::canvas_item_draw( nc::RID p_canvas_item, uint32_t z_order )
{
    auto item = _canvas_items.get_or_fail( p_canvas_item );
    auto cmd  = _draw_list.emplace();
    if (!cmd) {
        NC_LOG_ERROR_C( nc::log::GRAPHICS, "canvas_item_draw: canvas draw command arena is full, draw skipped" );
        return;
    }

    cmd->item             = item;
    cmd->idx_count        = static_cast<uint32_t>( item->indices.size() );
    cmd->texture_override = item->texture;
    cmd->z_order          = z_order;

    _staging_vert_count += static_cast<uint32_t>( item->verts.size() );
    _staging_idx_count += static_cast<uint32_t>( item->indices.size() );
}

void CanvasRenderer::canvas_item_draw(
    nc::RID p_canvas_item, nc::Span<const nc::Vertex2D> p_verts_override, nc::Span<const uint32_t> p_indices_override,
    nc::RID p_texture_override, nc::Rect2i p_clip_override, uint32_t z_order
)
{
    auto item = _canvas_items.get_or_fail( p_canvas_item );
    auto cmd  = _draw_list.emplace();
    if (!cmd) {
        NC_LOG_ERROR_C( nc::log::GRAPHICS, "canvas_item_draw: canvas draw command arena is full, draw skipped" );
        return;
    }

    cmd->item             = item;
    cmd->idx_count        = static_cast<uint32_t>( p_indices_override.size() );
    cmd->verts_override   = p_verts_override;
    cmd->indices_override = p_indices_override;
    cmd->texture_override = p_texture_override;
    cmd->clip_override    = p_clip_override;
    cmd->z_order          = z_order;

    _override_vert_count += static_cast<uint32_t>( p_verts_override.size() );
    _override_idx_count += static_cast<uint32_t>( p_indices_override.size() );
}

void CanvasRenderer::ensure_vertex_buffer( uint32_t p_needed_verts )
{
    size_t required = p_needed_verts * sizeof( nc::Vertex2D );
    if (required <= _vbo_size * sizeof( nc::Vertex2D ))
        return;

    // Grow to the next power of two to reduce how often the buffer is recreated.
    uint32_t new_capacity = _vbo_size ? _vbo_size : 1;
    while (new_capacity < p_needed_verts)
        new_capacity <<= 1;
    nc::gfx::BufferDesc desc;
    desc.debug_name      = "Canvas Vertex Buffer";
    desc.size            = new_capacity * sizeof( nc::Vertex2D );
    desc.usage           = nc::gfx::ResourceUsage::DYNAMIC;
    desc.cpu_access_mask = nc::gfx::ResourceCpuAccessFlags::WRITE;
    desc.bind_mask       = nc::gfx::ResourceBindFlags::VERTEX_BUFFER;

    _device->get_graphics_api()->free( _vbo );

    _vbo      = _device->get_graphics_api()->buffer_create( desc );
    _vbo_size = new_capacity;
}

void CanvasRenderer::ensure_index_buffer( uint32_t p_needed_ids )
{
    size_t required = p_needed_ids * sizeof( uint32_t );
    if (required <= _ibo_size * sizeof( uint32_t ))
        return;

    // Grow to the next power of two to reduce how often the buffer is recreated.
    uint32_t new_capacity = _ibo_size ? _ibo_size : 1;
    while (new_capacity < p_needed_ids)
        new_capacity <<= 1;
    nc::gfx::BufferDesc desc;
    desc.debug_name      = "Canvas Index Buffer";
    desc.size            = new_capacity * sizeof( uint32_t );
    desc.usage           = nc::gfx::ResourceUsage::DYNAMIC;
    desc.cpu_access_mask = nc::gfx::ResourceCpuAccessFlags::WRITE;
    desc.bind_mask       = nc::gfx::ResourceBindFlags::INDEX_BUFFER;

    _device->get_graphics_api()->free( _ibo );

    _ibo      = _device->get_graphics_api()->buffer_create( desc );
    _ibo_size = new_capacity;
}

void CanvasRenderer::ensure_fullscreen_buffers()
{
    auto* gfx = _device->get_graphics_api();

    if (!_fullscreen_vbo.is_valid()) {
        const nc::Vertex2D verts[4] = {
            { 0.0f, 0.0f, 0.0f, 0.0f, 0xFFFFFFFFu },
            { 1.0f, 0.0f, 1.0f, 0.0f, 0xFFFFFFFFu },
            { 1.0f, 1.0f, 1.0f, 1.0f, 0xFFFFFFFFu },
            { 0.0f, 1.0f, 0.0f, 1.0f, 0xFFFFFFFFu }
        };
        nc::gfx::BufferDesc desc;
        desc.debug_name   = "Fullscreen Post Vertex Buffer";
        desc.size         = sizeof( verts );
        desc.initial_data = verts;
        desc.usage        = nc::gfx::ResourceUsage::IMMUTABLE;
        desc.bind_mask    = nc::gfx::ResourceBindFlags::VERTEX_BUFFER;
        _fullscreen_vbo   = gfx->buffer_create( desc );
    }
    if (!_fullscreen_ibo.is_valid()) {
        const uint32_t indices[6] = { 0, 1, 2, 2, 3, 0 };
        nc::gfx::BufferDesc desc;
        desc.debug_name   = "Fullscreen Post Index Buffer";
        desc.size         = sizeof( indices );
        desc.initial_data = indices;
        desc.usage        = nc::gfx::ResourceUsage::IMMUTABLE;
        desc.bind_mask    = nc::gfx::ResourceBindFlags::INDEX_BUFFER;
        _fullscreen_ibo   = gfx->buffer_create( desc );
    }
}
