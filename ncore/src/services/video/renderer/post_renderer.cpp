// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: post_renderer.cpp
//
// Drop into: ncore/src/services/video/renderer/post_renderer.cpp

#include "post_renderer.h"

#include <ncore/services/video/gfx_interface.h>
#include <ncore/utils/log.h>
#include <utils/profiler.h>

namespace nc {

void PostProcessRenderer::set_default_tonemap( RID p_material )
{
    default_tonemap = p_material;
}

RID PostProcessRenderer::get_default_tonemap() const
{
    return default_tonemap;
}

void PostProcessRenderer::render(
    const PostProcessDesc& p_desc, const FrameInfo& /*p_frame_info*/, void* p_final_rtv, Span<void*> p_output_rtvs
)
{
    NC_ZONE_NAMED( "PostProcessRenderer::render" )

    if (!p_desc.scene_color || !gfx_api->owns( p_desc.scene_color )) {
        NC_LOG_ERROR_C( log::GRAPHICS, "post render: scene_color is required and must be owned" );
        return;
    }
    if (!p_final_rtv) {
        NC_LOG_ERROR_C( log::GRAPHICS, "post render: final RTV is required" );
        return;
    }
    if (p_desc.size.x <= 0 || p_desc.size.y <= 0) {
        NC_LOG_ERROR_C( log::GRAPHICS, "post render: target size is zero" );
        return;
    }

    gfx_api->set_queue( GpuQueue::GRAPHICS );
    gfx_api->set_context_state( false );

    // Build effective effect list. Empty → single default tonemap if present.
    DynamicArray<PostEffectDesc> local;
    Span<const PostEffectDesc> effects = p_desc.effects;
    if (effects.empty() && default_tonemap) {
        local.push_back( PostEffectDesc{ .material = default_tonemap, .output = RID() } );
        effects = local;
    }
    if (effects.empty()) {
        // Nothing to do; caller can fall back to texture_blit.
        NC_LOG_TRACE_C( log::GRAPHICS, "post render: no effects and no default tonemap, skipped" );
        return;
    }
    if (p_output_rtvs.size() != effects.size()) {
        NC_LOG_ERROR_C(
            log::GRAPHICS, "post render: output RTV span size {} != effect count {}", p_output_rtvs.size(),
            effects.size()
        );
        return;
    }

    RID current_color = p_desc.scene_color;
    const Rect2i full_rect( 0, 0, p_desc.size.x, p_desc.size.y );
    GfxInterface::Viewport vp{
        .rect = Rect2f( 0.0f, 0.0f, static_cast<float>( p_desc.size.x ), static_cast<float>( p_desc.size.y ) )
    };

    GpuTimerScope gpu_timer( *this, "Post" );

    for (size_t i = 0; i < effects.size(); ++i) {
        const PostEffectDesc& effect = effects[i];
        if (!effect.material) {
            NC_LOG_ERROR_C( log::GRAPHICS, "post render: effect[{}] has no material", i );
            continue;
        }

        void* rtv = p_output_rtvs[i] ? p_output_rtvs[i] : p_final_rtv;

        // Bind automatic inputs. Callers may override before render() via
        // material_set_texture; we re-bind every frame so the chain is correct.
        if (!p_desc.color_param.empty())
            storage->material_set_texture( effect.material, p_desc.color_param, current_color );
        if (p_desc.scene_depth && !p_desc.depth_param.empty())
            storage->material_set_texture( effect.material, p_desc.depth_param, p_desc.scene_depth );

        const void* rtvs[] = { rtv };
        gfx_api->render_target_bind( rtvs, nullptr ); // no depth for post
        gfx_api->render_target_set_scissor_rect( { &full_rect, 1 } );
        gfx_api->render_target_set_viewport( { &vp, 1 } );

        // pass_has_depth = false → uses the material's flat (no-depth) PSO.
        storage->material_bind( effect.material, /*pass_has_depth=*/false );

        // Fullscreen triangle from SV_VertexID. No VB/IB.
        gfx_api->draw( /*vertex_count=*/3, /*start_vertex=*/0, /*instance_count=*/1 );

        // Advance the color input for the next effect.
        if (i + 1 < effects.size()) {
            if (effect.output)
                current_color = effect.output;
            else {
                NC_LOG_ERROR_C(
                    log::GRAPHICS, "post render: effect[{}] wrote to final target but is not last; stopping", i
                );
                break;
            }
        }
    }
}

void PostProcessRenderer::end_frame()
{
    // No per-frame draw list to clear.
}

void PostProcessRenderer::shutdown()
{
    default_tonemap = RID();
}

bool PostProcessRenderer::free( RID /*p_rid*/ )
{
    // Effects and materials are owned by the caller (or RenderStorage).
    return false;
}

bool PostProcessRenderer::owns( RID /*p_rid*/ ) const
{
    return false;
}

} // namespace nc
