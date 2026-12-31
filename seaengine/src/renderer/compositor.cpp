// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: compositor.cpp

#include "compositor.h"

#include <algorithm>

#include <ncore/structs/rect.h>
#include <ncore/utils/log.h>
#include <ncore/utils/profiler.h>

using namespace nc;

Compositor::Compositor( nc::RenderDevice& p_device ) :
    _device( p_device ),
    _gfx_api( p_device.get_graphics_api() ),
    _spatial( &p_device, &_stats ),
    _post( &p_device, &_stats ),
    _canvas( &p_device, &_stats )
{}

Compositor::~Compositor()
{
    _spatial.shutdown();
    _post.shutdown();
    _canvas.shutdown();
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

void Compositor::prepare_frame( float p_delta_time )
{
    NC_ZONE_COLOR( "Compositor::prepare_frame", NC_COLOR_RENDER )
    _time += p_delta_time;
    _last_dt          = p_delta_time;
    _stats.pass_count = 0;

    _gfx_api->queue_submit_ordered( nc::GpuQueue::COMPUTE, nc::GpuQueue::GRAPHICS );
    _gfx_api->set_queue( nc::GpuQueue::GRAPHICS );
    _gfx_api->set_context_state( false );
    _gfx_api->begin_general_queries();
}

void Compositor::set_post_process( const PostProcessDesc& p_desc )
{
    const bool changed = _post_process.enabled != p_desc.enabled || _post_process.fog_shader != p_desc.fog_shader ||
                         _post_process.fog.enabled != p_desc.fog.enabled ||
                         _post_process.bloom_prefilter_shader != p_desc.bloom_prefilter_shader ||
                         _post_process.bloom_blur_shader != p_desc.bloom_blur_shader ||
                         _post_process.tonemap_material != p_desc.tonemap_material;
    _post_process      = p_desc;
    if (changed)
        _warned_post_fallback = false;
}

void Compositor::render_view( const RenderViewDesc& p_desc )
{
    NC_ZONE_NAMED( "Compositor::render_view" )

    const auto primary = swapchain_get_primary();
    NC_FAIL_MSG_RET( primary, "render_view: no primary swapchain to render onto" );

    _gfx_api->set_queue( nc::GpuQueue::GRAPHICS );
    _gfx_api->set_context_state( false );

    void* rtv = _gfx_api->swapchain_get_view( primary, nc::gfx::TextureViewType::RENDER_TARGET );
    if (!rtv)
        return;

    Vec2i target_size = p_desc.rectangle.size();
    if (target_size.x <= 0 || target_size.y <= 0)
        target_size = _gfx_api->swapchain_get_size( primary );
    if (target_size.x <= 0 || target_size.y <= 0)
        return;

    const Rect2i full_rect( 0, 0, target_size.x, target_size.y );
    IRenderer::FrameInfo frame{
        .time       = _time,
        .delta_time = _last_dt,
    };
    IRenderer::RenderTarget output_target{
        .render_texture_view = rtv,
        .depth_stencil_view  = nullptr,
        .rect                = full_rect,
        .clear               = false,
        .clear_color         = p_desc.clear_color,
    };

    if (p_desc.camera) {
        const bool spatial_ok = _spatial.render( frame, p_desc.camera, target_size, p_desc.clear_color, p_desc.clear );
        if (spatial_ok) {
            const PostProcessDesc& post = _post_process;
            const bool post_ready = post.bloom_prefilter_shader && post.bloom_blur_shader && post.tonemap_material &&
                                    _device.owns( post.bloom_prefilter_shader ) &&
                                    _device.owns( post.bloom_blur_shader ) && _device.owns( post.tonemap_material );

            bool tonemapped = false;
            if (post_ready) {
                const nc::RID scene_color = _spatial.get_output_color();
                if (post.enabled) {
                    const bool post_ok = _post.render(
                        frame, scene_color, _spatial.get_output_depth(), _spatial.get_scene_data(), target_size, post
                    );
                    if (post_ok) {
                        _device.material_set_texture(
                            post.tonemap_material, "scene_color", _post.get_output_color( scene_color )
                        );
                        _device.material_set_texture( post.tonemap_material, "bloom_texture", _post.get_bloom_color() );
                        _canvas.render_fullscreen_material( output_target, post.tonemap_material, "Post Tonemap" );
                        tonemapped = true;
                    }
                } else {
                    _device.material_set_texture( post.tonemap_material, "scene_color", scene_color );
                    _device.material_set_texture( post.tonemap_material, "bloom_texture", scene_color );
                    _canvas.render_fullscreen_material( output_target, post.tonemap_material, "Post Tonemap" );
                    tonemapped = true;
                }
            }

            if (!tonemapped) {
                if (!_warned_post_fallback) {
                    _warned_post_fallback = true;
                    NC_LOG_ERROR_C( nc::log::GRAPHICS, "render_view: post pipeline unavailable" );
                }
                if (p_desc.clear)
                    _gfx_api->render_target_clear_color( rtv, p_desc.clear_color );
            }
        }
    }

    if (p_desc.draw_canvas)
        _canvas.render( output_target, frame );
}

void Compositor::present()
{
    NC_ZONE_COLOR( "Compositor::present", NC_COLOR_RENDER )
    _gfx_api->set_queue( nc::GpuQueue::GRAPHICS );
    _gfx_api->end_general_queries();
    _gfx_api->swapchain_present( swapchain_get_primary(), _settings.vsync );
    _device.flush_pending_frees();

    _spatial.end_frame();
    _post.end_frame();
    _canvas.end_frame();
}

//------------------------------------------------------------------------------

bool Compositor::owns( nc::RID p_rid )
{
    return _spatial.owns( p_rid ) || _canvas.owns( p_rid ) || _device.owns( p_rid );
}

bool Compositor::free( nc::RID p_rid )
{
    if (_spatial.free( p_rid ))
        return true;
    if (_canvas.free( p_rid ))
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
