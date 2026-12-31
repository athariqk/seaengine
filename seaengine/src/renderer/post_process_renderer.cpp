// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: post_process_renderer.cpp

#include "post_process_renderer.h"

#include <algorithm>
#include <cmath>

#include <ncore/graphics/gfx_interface.h>
#include <ncore/services/render_device.h>
#include <ncore/structs/rect.h>
#include <ncore/utils/log.h>
#include <ncore/utils/profiler.h>

bool PostProcessRenderer::ensure_targets( nc::Vec2i p_size )
{
    const auto color_bind = nc::gfx::ResourceBindFlags::UNORDERED_ACCESS | nc::gfx::ResourceBindFlags::SHADER_RESOURCE;

    auto ensure = [&]( GpuRenderTarget& p_target, nc::Vec2i p_target_size ) {
        if (!p_target.is_valid())
            return p_target.create(
                *_device, p_target_size, nc::gfx::TextureFormat::RGBA16F, nc::gfx::TextureFormat::UNKNOWN, color_bind
            );
        return p_target.resize( p_target_size );
    };

    const nc::Vec2i bloom_size( std::max( 1, p_size.x / 2 ), std::max( 1, p_size.y / 2 ) );
    return ensure( _fog_target, p_size ) && ensure( _bloom_target_a, bloom_size ) &&
           ensure( _bloom_target_b, bloom_size );
}

bool PostProcessRenderer::ensure_fog_buffer()
{
    if (_fog_params_buffer)
        return true;

    nc::gfx::BufferDesc desc{};
    desc.debug_name    = "PostFog_UBO";
    desc.size          = sizeof( FogParamsGpu );
    desc.usage         = nc::gfx::ResourceUsage::DEFAULT;
    desc.bind_mask     = nc::gfx::ResourceBindFlags::UNIFORM_BUFFER;
    _fog_params_buffer = _device->get_graphics_api()->buffer_create( desc );
    return _fog_params_buffer.is_valid();
}

bool PostProcessRenderer::dispatch(
    nc::RID p_shader, nc::Span<const nc::gfx::ResourceMappingEntry> p_resources, const void* p_push_constants,
    uint32_t p_push_constant_size, nc::Vec2i p_size, const char* p_pass_name
)
{
    NC_ZONE_NAMED( p_pass_name );
    nc::RenderDevice::ComputePassDesc desc{
        .shader             = p_shader,
        .resources          = p_resources,
        .push_constants     = p_push_constants,
        .push_constant_size = p_push_constant_size,
        .bind_globals       = true,
        .group_count_x      = static_cast<uint32_t>( ( p_size.x + 7 ) / 8 ),
        .group_count_y      = static_cast<uint32_t>( ( p_size.y + 7 ) / 8 ),
        .group_count_z      = 1,
    };
    return _device->compute_pass( desc );
}

bool PostProcessRenderer::render(
    const FrameInfo& p_frame_info, nc::RID p_scene_color, nc::RID p_scene_depth,
    const nc::RenderDevice::SceneData& p_scene_data, nc::Vec2i p_size, const PostProcessDesc& p_desc
)
{
    ( void ) p_frame_info;

    _fog_applied = false;
    if (!p_scene_color || p_size.x <= 0 || p_size.y <= 0)
        return false;
    if (!p_desc.bloom_prefilter_shader || !p_desc.bloom_blur_shader)
        return false;
    auto* gfx = _device->get_graphics_api();
    if (!_post_sampler) {
        nc::gfx::SamplerDesc sampler_desc;
        sampler_desc.debug_name = "PostClampSampler";
        sampler_desc.mag_filter = nc::gfx::SamplerFilter::LINEAR;
        sampler_desc.min_filter = nc::gfx::SamplerFilter::LINEAR;
        sampler_desc.mip_filter = nc::gfx::SamplerFilter::LINEAR;
        sampler_desc.address_u  = nc::gfx::TextureAddressMode::CLAMP;
        sampler_desc.address_v  = nc::gfx::TextureAddressMode::CLAMP;
        sampler_desc.address_w  = nc::gfx::TextureAddressMode::CLAMP;
        _post_sampler           = gfx->sampler_create( sampler_desc );
        if (!_post_sampler)
            return false;
    }
    if (!ensure_targets( p_size ))
        return false;

    nc::RID source_color = p_scene_color;
    if (p_desc.fog.enabled && p_desc.fog_shader && p_scene_depth && _device->owns( p_desc.fog_shader )) {
        if (!ensure_fog_buffer())
            return false;

        static_assert( sizeof( FogParamsGpu ) == 208, "FogParamsGpu must match FogParams std140 layout" );
        FogParamsGpu fog{};
        fog.camera_pos = nc::Vec4f(
            p_scene_data.camera_matrix.col3.x, p_scene_data.camera_matrix.col3.y, p_scene_data.camera_matrix.col3.z,
            0.0f
        );
        fog.params  = nc::Vec4f( p_desc.fog.density, p_desc.fog.falloff, p_desc.fog.sky_exposure, 0.0f );
        fog.ambient = nc::Vec4f( p_desc.fog.ambient.x, p_desc.fog.ambient.y, p_desc.fog.ambient.z, 0.0f );
        // view_proj = proj * view and camera_matrix = inverse(view) for the rigid camera,
        // so (view_proj * camera_matrix) recovers the projection matrix terms.
        const nc::Mat4f proj = p_scene_data.view_proj_matrix.multiply( p_scene_data.camera_matrix );
        fog.proj             = nc::Vec4f( proj.col0.x, proj.col1.y, proj.col2.z, proj.col3.z );
        for (size_t i = 0; i < 9; ++i)
            fog.sky_sh[i] = nc::Vec4f( p_desc.fog.sky_sh[i].x, p_desc.fog.sky_sh[i].y, p_desc.fog.sky_sh[i].z, 0.0f );
        gfx->buffer_data_write( _fog_params_buffer, &fog, sizeof( fog ) );

        const nc::gfx::ResourceMappingEntry fog_resources[] = {
            { "scene_color", nc::gfx::ResourceType::TEXTURE_SRV, p_scene_color },
            { "scene_depth", nc::gfx::ResourceType::TEXTURE_SRV, p_scene_depth },
            { "g_FogParams", nc::gfx::ResourceType::CONSTANT_BUFFER, _fog_params_buffer },
            { "output", nc::gfx::ResourceType::TEXTURE_UAV, _fog_target.get_color() },
        };
        if (!dispatch( p_desc.fog_shader, fog_resources, nullptr, 0, p_size, "Post Fog" ))
            return false;
        _fog_applied = true;
        source_color = _fog_target.get_color();
    }

    const nc::Vec2i bloom_size( std::max( 1, p_size.x / 2 ), std::max( 1, p_size.y / 2 ) );
    BloomPrefilterPushConstants prefilter_push{
        .threshold = p_desc.bloom.threshold,
        .knee      = p_desc.bloom.knee,
    };
    const nc::gfx::ResourceMappingEntry prefilter_resources[] = {
        { "source", nc::gfx::ResourceType::TEXTURE_SRV, source_color },
        { "sampler", nc::gfx::ResourceType::SAMPLER, _post_sampler },
        { "output", nc::gfx::ResourceType::TEXTURE_UAV, _bloom_target_a.get_color() },
    };
    if (!dispatch(
            p_desc.bloom_prefilter_shader, prefilter_resources, &prefilter_push, sizeof( prefilter_push ), bloom_size,
            "Post Bloom Prefilter"
        ))
        return false;

    // Repeated small Gaussian H/V iterations widen the glow smoothly.
    const int blur_iterations = std::clamp( static_cast<int>( std::ceil( p_desc.bloom.radius * 1.5f ) ), 1, 6 );
    for (int i = 0; i < blur_iterations; ++i) {
        BloomBlurPushConstants blur_h_push{ .direction_x = 1.0f, .direction_y = 0.0f, .radius = p_desc.bloom.radius };
        const nc::gfx::ResourceMappingEntry blur_h_resources[] = {
            { "source", nc::gfx::ResourceType::TEXTURE_SRV, _bloom_target_a.get_color() },
            { "sampler", nc::gfx::ResourceType::SAMPLER, _post_sampler },
            { "output", nc::gfx::ResourceType::TEXTURE_UAV, _bloom_target_b.get_color() },
        };
        if (!dispatch(
                p_desc.bloom_blur_shader, blur_h_resources, &blur_h_push, sizeof( blur_h_push ), bloom_size,
                "Post Bloom Blur H"
            ))
            return false;

        BloomBlurPushConstants blur_v_push{ .direction_x = 0.0f, .direction_y = 1.0f, .radius = p_desc.bloom.radius };
        const nc::gfx::ResourceMappingEntry blur_v_resources[] = {
            { "source", nc::gfx::ResourceType::TEXTURE_SRV, _bloom_target_b.get_color() },
            { "sampler", nc::gfx::ResourceType::SAMPLER, _post_sampler },
            { "output", nc::gfx::ResourceType::TEXTURE_UAV, _bloom_target_a.get_color() },
        };
        if (!dispatch(
                p_desc.bloom_blur_shader, blur_v_resources, &blur_v_push, sizeof( blur_v_push ), bloom_size,
                "Post Bloom Blur V"
            ))
            return false;
    }
    return true;
}

nc::RID PostProcessRenderer::get_output_color( nc::RID p_scene_color ) const
{
    return _fog_applied ? _fog_target.get_color() : p_scene_color;
}

nc::RID PostProcessRenderer::get_bloom_color() const
{
    return _bloom_target_a.get_color();
}

void PostProcessRenderer::end_frame() {}

void PostProcessRenderer::shutdown()
{
    _fog_target.destroy();
    _bloom_target_a.destroy();
    _bloom_target_b.destroy();
    if (_fog_params_buffer) {
        _device->get_graphics_api()->free( _fog_params_buffer );
        _fog_params_buffer = 0;
    }
    if (_post_sampler) {
        _device->get_graphics_api()->free( _post_sampler );
        _post_sampler = 0;
    }
    _fog_applied = false;
}

bool PostProcessRenderer::free( nc::RID p_rid )
{
    ( void ) p_rid;
    return false;
}

bool PostProcessRenderer::owns( nc::RID p_rid ) const
{
    ( void ) p_rid;
    return false;
}
