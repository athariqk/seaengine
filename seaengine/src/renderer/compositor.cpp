// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: compositor.cpp

#include "compositor.h"

#include <ncore/structs/rect.h>
#include <ncore/structs/vector.h>
#include <ncore/utils/log.h>
#include <ncore/utils/profiler.h>

using namespace nc;

Compositor::Compositor( nc::RenderDevice& p_device ) :
    _device( p_device ),
    _gfx_api( p_device.get_graphics_api() ),
    _spatial_rd( &p_device, &_stats ),
    _canvas_rd( &p_device, &_stats )
{}

Compositor::~Compositor()
{
    _spatial_rd.shutdown();
    _canvas_rd.shutdown();
    _device.flush_pending_frees();
    for (auto& sc : _swapchains)
        _gfx_api->swapchain_destroy( sc );
}

// ---------------------------------------------------------------------------

nc::RID Compositor::swapchain_create(
    void* whnd, nc::Vec2i size, nc::gfx::TextureFormat color_format, nc::gfx::TextureFormat depth_format
)
{
    nc::gfx::SwapChainDesc desc{
        .native_whnd  = whnd,
        .initial_size = size,
        .is_primary   = true,
        .color_format = color_format,
        .depth_format = depth_format
    };
    nc::RID rid = _gfx_api->swapchain_create( desc );
    _swapchains.insert( rid );
    if (!_primary_swapchain)
        _primary_swapchain = rid;
    NC_LOG_DEBUG_C(
        nc::log::GRAPHICS, "Created swapchain RID={} size={}x{} color_format={} depth_format={}", rid.value, size.x,
        size.y, nc::TypeDB::get()->get_enum_name( &color_format ), nc::TypeDB::get()->get_enum_name( &depth_format )
    );
    return rid;
}

nc::RID Compositor::swapchain_get_primary() const
{
    return _primary_swapchain;
}

nc::Vec2i Compositor::swapchain_get_size( nc::RID p_swapchain )
{
    return _gfx_api->swapchain_get_size( p_swapchain );
}

void Compositor::swapchain_set_size( nc::RID p_swapchain, nc::Vec2i p_size )
{
    _gfx_api->swapchain_set_size( p_swapchain, p_size );
}

void Compositor::swapchain_destroy( nc::RID swapchain )
{
    _gfx_api->swapchain_destroy( swapchain );
    _swapchains.erase( swapchain );
    if (_primary_swapchain == swapchain)
        _primary_swapchain = 0;
}

// ---------------------------------------------------------------------------

nc::RID Compositor::texture_render_create( nc::Vec2i size, nc::gfx::TextureFormat format )
{
    nc::gfx::ResourceBindFlags bind_mask = nc::gfx::ResourceBindFlags::NONE;
    if (format == nc::gfx::TextureFormat::D32_FLOAT) {
        bind_mask = nc::gfx::ResourceBindFlags::DEPTH_STENCIL | nc::gfx::ResourceBindFlags::SHADER_RESOURCE;
    } else {
        bind_mask = nc::gfx::ResourceBindFlags::RENDER_TARGET | nc::gfx::ResourceBindFlags::SHADER_RESOURCE;
    }

    nc::gfx::TextureDesc desc{};
    desc.debug_name = "RenderTexture";
    desc.format     = format;
    desc.dimension  = nc::gfx::ResourceDimension::DIM_2D;
    desc.usage      = nc::gfx::ResourceUsage::DEFAULT;
    desc.bind_mask  = bind_mask;
    desc.width      = size.x;
    desc.height     = size.y;
    return _gfx_api->texture_create( desc );
}

void Compositor::texture_blit( nc::RID p_src, nc::RID p_dest )
{
    NC_ZONE_COLOR( "Compositor::texture_blit", NC_COLOR_RENDER )
    bool to_swapchain = !p_dest;
    if (to_swapchain) {
        NC_FAIL_MSG_RET(
            _primary_swapchain,
            "Target texture is set to nc::RID::INVALID (primary swapchain) but the swapchain does not exist"
        );
        p_dest = _primary_swapchain;
    }
    _gfx_api->texture_blit( p_src, p_dest, to_swapchain );
}

// ---------------------------------------------------------------------------

void Compositor::prepare_frame( float p_delta_time )
{
    NC_ZONE_COLOR( "Compositor::prepare_frame", NC_COLOR_RENDER )
    _time += p_delta_time;
    _last_dt          = p_delta_time;
    _stats.pass_count = 0;

    // order the graphics queue after any compute work recorded this frame.
    _gfx_api->queue_submit_ordered( nc::GpuQueue::COMPUTE, nc::GpuQueue::GRAPHICS );

    _gfx_api->set_queue( nc::GpuQueue::GRAPHICS );
    _gfx_api->set_context_state( false );

    _gfx_api->begin_general_queries();
}

void Compositor::render_view( const RenderViewDesc& p_desc )
{
    NC_ZONE_NAMED( "Compositor::render_view" )

    _gfx_api->set_queue( nc::GpuQueue::GRAPHICS );
    _gfx_api->set_context_state( false );

    void* rtv = nullptr;
    void* dsv = nullptr;

    Vec2i target_pos  = p_desc.rectangle.position();
    Vec2i target_size = p_desc.rectangle.size();

    if (!p_desc.color_texture) {
        auto primary = swapchain_get_primary();
        NC_FAIL_MSG_RET( primary, "render_view: no primary swapchain to render onto" );
        rtv         = _gfx_api->swapchain_get_view( primary, nc::gfx::TextureViewType::RENDER_TARGET );
        dsv         = _gfx_api->swapchain_get_view( primary, nc::gfx::TextureViewType::DEPTH_STENCIL );
        target_size = _gfx_api->swapchain_get_size( primary );
    } else if (_gfx_api->owns( p_desc.color_texture )) {
        rtv = _gfx_api->texture_view_get( p_desc.color_texture, nc::gfx::TextureViewType::RENDER_TARGET );
        if (p_desc.depth_texture && _gfx_api->owns( p_desc.depth_texture ))
            dsv = _gfx_api->texture_view_get( p_desc.depth_texture, nc::gfx::TextureViewType::DEPTH_STENCIL );
    }

    if (!rtv || target_size.x <= 0 || target_size.y <= 0) {
        NC_LOG_TRACE_C(
            nc::log::GRAPHICS, "render_view SKIPPED: color={} depth={} camera={}", p_desc.color_texture.value,
            p_desc.depth_texture.value, p_desc.camera.value
        );
        return;
    }

    IRenderer::RenderTarget target{
        .render_texture_view = rtv,
        .depth_stencil_view  = dsv,
        .rect                = Rect2i( target_pos.x, target_pos.y, target_size.x, target_size.y ),
        .clear               = p_desc.clear,
        .clear_color         = p_desc.clear_color,
    };
    IRenderer::FrameInfo frame{
        .time       = _time,
        .delta_time = _last_dt,
    };

    if (p_desc.camera)
        _spatial_rd.render( target, frame, p_desc.camera);

    if (p_desc.draw_canvas)
        _canvas_rd.render( target, frame );
}

void Compositor::present()
{
    NC_ZONE_COLOR( "Compositor::present", NC_COLOR_RENDER )
    _gfx_api->set_queue( nc::GpuQueue::GRAPHICS );
    _gfx_api->end_general_queries();
    _gfx_api->swapchain_present( swapchain_get_primary(), _settings.vsync );
    _device.flush_pending_frees();

    _spatial_rd.end_frame();
    _canvas_rd.end_frame();
}

//------------------------------------------------------------------------------

bool Compositor::owns( nc::RID p_rid )
{
    return _spatial_rd.owns( p_rid ) || _canvas_rd.owns( p_rid ) || _device.owns( p_rid );
}

bool Compositor::free( nc::RID p_rid )
{
    if (_spatial_rd.free( p_rid ))
        return true;
    if (_canvas_rd.free( p_rid ))
        return true;
    if (_device.free( p_rid ))
        return true;
    return _gfx_api->free( p_rid );
}

uint32_t Compositor::get_device_revision() const
{
    return _device.get_device_revision();
}

nc::RenderStats Compositor::get_stats() const
{
    return _stats;
}
