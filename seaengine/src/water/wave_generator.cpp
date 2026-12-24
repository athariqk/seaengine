// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: wave_generator.cpp

#include "wave_generator.h"

#include <algorithm>
#include <cmath>

#include <ncore/app_context.h>
#include <ncore/runtime/resources/shader.h>
#include <ncore/services/io/resource_loader.h>
#include <ncore/services/video/gfx_interface.h>
#include <ncore/utils/assert.h>
#include <ncore/utils/log.h>

namespace sea {

using namespace nc;

WaveGenerator::~WaveGenerator() {}

float WaveGenerator::jonswap_alpha( float wind_speed, float fetch_meters )
{
    return 0.076f * std::pow( ( wind_speed * wind_speed ) / ( fetch_meters * GRAVITY ), 0.22f );
}

float WaveGenerator::jonswap_peak_angular_frequency( float wind_speed, float fetch_meters )
{
    return 22.0f * std::pow( ( GRAVITY * GRAVITY ) / ( wind_speed * fetch_meters ), 1.0f / 3.0f );
}

void WaveGenerator::init_gpu( RenderService& p_renderer, Scene& p_scene, uint32_t p_map_size, uint32_t p_num_cascades )
{
    NC_ASSERT( math::is_power_of_two( p_map_size ) && p_map_size >= 128 && p_map_size <= 1024 );
    NC_ASSERT( p_num_cascades >= 1 && p_num_cascades <= WaterSimComponent::MAX_CASCADES );
    NC_ASSERT( p_map_size == DEFAULT_MAP_SIZE );

    if (initialized) {
        NC_LOG_DEBUG( "destroying previous WaveGenerator state" );
        shutdown( p_renderer );
    }

    map_size       = p_map_size;
    num_cascades   = p_num_cascades;
    num_fft_stages = math::log2_floor( map_size );

    create_resources( p_renderer );
    create_pipelines( p_renderer, p_scene );

    auto* gfx = p_renderer.get_graphics_api();
    gfx->set_queue( GpuQueue::COMPUTE );
    gfx->set_context_state( false );

    gfx->designate_timestamp_slot( WAVE_GEN_TS_SLOT, "Total Compute" );
    gfx->designate_timestamp_slot( WAVE_MODULATE_TS_SLOT, "Wave Modulate" );
    gfx->designate_timestamp_slot( WAVE_FF1_TS_SLOT, "Wave FFT1" );
    gfx->designate_timestamp_slot( WAVE_TRANSPOSE_TS_SLOT, "Wave Transpose" );
    gfx->designate_timestamp_slot( WAVE_FFT2_TS_SLOT, "Wave FFT2" );
    gfx->designate_timestamp_slot( WAVE_UNPACK_TS_SLOT, "Wave Unpack" );

    initialized = true;
    NC_LOG_INFO(
        "WaveGenerator ready: {}x{}, {} cascades, {} FFT stages", map_size, map_size, num_cascades, num_fft_stages
    );
}

void WaveGenerator::shutdown( RenderService& p_renderer )
{
    if (!initialized)
        return;
    initialized = false;
    destroy_resources( p_renderer );
    map_size           = 0;
    num_cascades       = 0;
    pass_remaining     = 0;
    pass_cascades      = nullptr;
    pass_cascade_count = 0;
}

void WaveGenerator::update( RenderService& p_renderer, float p_delta, Span<WaveCascadeParams> p_cascades )
{
    NC_ASSERT( initialized );
    NC_ASSERT( !p_cascades.empty() );
    NC_ASSERT( p_cascades.size() <= num_cascades );

    if (pass_remaining != 0)
        flush( p_renderer );

    for (auto& p : p_cascades) {
        p.time += p_delta;
        p.foam_grow_rate  = p_delta * p.foam_amount * 0.5f;
        p.foam_decay_rate = p_delta * std::max( 0.5f, 10.0f - p.foam_amount ) * 0.3f;
    }

    pass_cascades      = p_cascades.data();
    pass_cascade_count = static_cast<uint32_t>( p_cascades.size() );
    pass_remaining     = pass_cascade_count;

    auto* gfx = p_renderer.get_graphics_api();
    gfx->set_queue( GpuQueue::COMPUTE );
    gfx->set_context_state( false );

    gfx->timestamp_begin( WAVE_GEN_TS_SLOT );
    flush( p_renderer );
    gfx->timestamp_end( WAVE_GEN_TS_SLOT );
}

void WaveGenerator::flush( RenderService& p_renderer )
{
    while (pass_remaining > 0) {
        --pass_remaining;
        Span<WaveCascadeParams> cascades( pass_cascades, pass_cascade_count );
        dispatch_cascade( p_renderer, pass_remaining, cascades );
    }
}

void WaveGenerator::create_resources( RenderService& p_renderer )
{
    auto* gfx = p_renderer.get_graphics_api();

    auto make_array = [&]( const char* name, uint32_t mip_levels = 1 ) -> RID {
        gfx::TextureDesc desc;
        desc.debug_name    = name;
        desc.format        = gfx::TextureFormat::RGBA32_FLOAT;
        desc.dimension     = gfx::ResourceDimension::DIM_2D_ARRAY;
        desc.usage         = gfx::ResourceUsage::DEFAULT;
        desc.bind_mask     = gfx::ResourceBindFlags::SHADER_RESOURCE | gfx::ResourceBindFlags::UNORDERED_ACCESS;
        desc.width         = map_size;
        desc.height        = map_size;
        desc.array_size    = num_cascades;
        desc.mip_levels    = mip_levels;
        desc.generate_mips = mip_levels != 1;
        if (desc.generate_mips)
            desc.bind_mask |= gfx::ResourceBindFlags::RENDER_TARGET;
        return gfx->texture_create( desc );
    };

    spectrum         = make_array( "wave_spectrum" );
    displacement_map = make_array( "wave_displacement" );
    normal_map       = make_array( "wave_normal", num_fft_stages + 1 ); // 9 mipmap levels at 256

    const size_t fft_bytes = size_t( num_cascades ) * map_size * map_size * NUM_SPECTRA * 2ull * sizeof( float ) * 2ull;
    fft_buffer             = p_renderer.buffer_create(
        gfx::BufferDesc{
            .debug_name      = "wave_fft_buffer",
            .bind_mask       = gfx::ResourceBindFlags::UNORDERED_ACCESS | gfx::ResourceBindFlags::SHADER_RESOURCE,
            .size            = fft_bytes,
            .usage           = gfx::ResourceUsage::DEFAULT,
            .cpu_access_mask = gfx::ResourceCpuAccessFlags::NONE,
            .mode            = gfx::BufferMode::STRUCTURED,
            .element_stride  = sizeof( float ) * 2
        }
    );
}

void WaveGenerator::create_pipelines( RenderService& p_renderer, Scene& p_scene )
{
    auto load_shader = [&]( const char* p_path ) -> RID {
        auto* loader = p_scene.get_app_ctx()->services.resolve<ResourceLoader>();
        auto res     = loader ? loader->load<Shader>( p_path ) : Ref<Shader>();
        return res ? res->get_rid() : RID();
    };

    const RID sh_spectrum  = load_shader( "data/shaders/compute/spectrum_compute.slang" );
    const RID sh_modulate  = load_shader( "data/shaders/compute/spectrum_modulate.slang" );
    const RID sh_fft       = load_shader( "data/shaders/compute/fft_compute.slang" );
    const RID sh_transpose = load_shader( "data/shaders/compute/transpose.slang" );
    const RID sh_unpack    = load_shader( "data/shaders/compute/fft_unpack.slang" );

    gfx::ResourceMappingEntry spectrum_entries[] = {
        { "spectrum", gfx::ResourceType::TEXTURE_UAV, spectrum },
    };
    uniform_set_spectrum = p_renderer.uniform_set_create( sh_spectrum, 0, spectrum_entries );

    gfx::ResourceMappingEntry modulate_entries[] = {
        { "spectrum", gfx::ResourceType::TEXTURE_UAV, spectrum },
        { "fft_buffer", gfx::ResourceType::BUFFER_UAV, fft_buffer },
    };
    uniform_set_modulate = p_renderer.uniform_set_create( sh_modulate, 0, modulate_entries );

    gfx::ResourceMappingEntry fft_entries[] = {
        { "fft_buffer", gfx::ResourceType::BUFFER_UAV, fft_buffer },
    };
    uniform_set_fft       = p_renderer.uniform_set_create( sh_fft, 0, fft_entries );
    uniform_set_transpose = p_renderer.uniform_set_create( sh_transpose, 0, fft_entries );

    gfx::ResourceMappingEntry unpack_entries[] = {
        { "fft_buffer", gfx::ResourceType::BUFFER_UAV, fft_buffer },
        { "displacement_map", gfx::ResourceType::TEXTURE_UAV, displacement_map },
        { "normal_map", gfx::ResourceType::TEXTURE_UAV, normal_map },
    };
    uniform_set_fft_unpack = p_renderer.uniform_set_create( sh_unpack, 0, unpack_entries );

    pso_spectrum_compute =
        p_renderer.compute_pipeline_create( sh_spectrum, Span<const RID>{ &uniform_set_spectrum, 1 } );
    pso_spectrum_modulate =
        p_renderer.compute_pipeline_create( sh_modulate, Span<const RID>{ &uniform_set_modulate, 1 } );
    pso_fft_compute = p_renderer.compute_pipeline_create( sh_fft, Span<const RID>{ &uniform_set_fft, 1 } );
    pso_transpose   = p_renderer.compute_pipeline_create( sh_transpose, Span<const RID>{ &uniform_set_transpose, 1 } );
    pso_fft_unpack  = p_renderer.compute_pipeline_create( sh_unpack, Span<const RID>{ &uniform_set_fft_unpack, 1 } );
}

void WaveGenerator::destroy_resources( RenderService& p_renderer )
{
    auto rd_free = [&]( RID& rid ) {
        if (p_renderer.free( rid )) {
            rid = 0;
        }
    };

    rd_free( pso_spectrum_compute );
    rd_free( pso_spectrum_modulate );
    rd_free( pso_fft_compute );
    rd_free( pso_transpose );
    rd_free( pso_fft_unpack );

    rd_free( uniform_set_spectrum );
    rd_free( uniform_set_modulate );
    rd_free( uniform_set_fft );
    rd_free( uniform_set_transpose );
    rd_free( uniform_set_fft_unpack );

    rd_free( fft_buffer );
    rd_free( spectrum );
    rd_free( displacement_map );
    rd_free( normal_map );
}

void WaveGenerator::write_cb( RenderService& p_renderer, RID buffer, const void* data, size_t size )
{
    p_renderer.buffer_data_write( buffer, data, size );
}

void WaveGenerator::dispatch_cascade(
    RenderService& p_renderer, uint32_t p_cascade_index, Span<WaveCascadeParams> p_cascades
)
{
    auto& params = p_cascades[p_cascade_index];
    auto* gfx    = p_renderer.get_graphics_api();

    gfx->set_queue( GpuQueue::COMPUTE );
    gfx->set_context_state( false );

    const bool regenerate_spectrum = params.should_generate_spectrum;

    if (regenerate_spectrum) {
        NC_LOG_DEBUG( "Generating JONSWAP/TMA spectra" );

        const float wind_speed = std::max( params.wind_speed, 0.1f );
        const float fetch_m    = std::max( params.fetch_length_km, 0.1f ) * 1000.0f;
        SpectrumComputeData cb{};
        cb.seed_x         = params.spectrum_seed.x;
        cb.seed_y         = params.spectrum_seed.y;
        cb.tile_length_x  = params.scale.tile_length.x;
        cb.tile_length_y  = params.scale.tile_length.y;
        cb.alpha          = jonswap_alpha( wind_speed, fetch_m );
        cb.peak_frequency = jonswap_peak_angular_frequency( wind_speed, fetch_m );
        cb.wind_speed     = wind_speed;
        cb.angle_rad      = params.wind_direction_deg * 0.01745329251f;
        cb.depth          = DEPTH;
        cb.swell          = params.swell;
        cb.detail         = params.detail;
        cb.spread         = params.spread;
        cb.cascade_index  = p_cascade_index;

        p_renderer.compute_pipeline_bind( pso_spectrum_compute );
        p_renderer.set_inline_constants(
            uniform_set_spectrum, PUSH_CONSTANT_VARNAME, &cb, gfx::ShaderStage::COMPUTE, 0, sizeof( cb ) / 4
        );
        p_renderer.uniform_set_bind( uniform_set_spectrum );
        p_renderer.compute_dispatch( map_size / 16, map_size / 16, 1 );

        params.should_generate_spectrum = false;
    }

    {
        SpectrumModulateData cb{};
        cb.tile_length_x = params.scale.tile_length.x;
        cb.tile_length_y = params.scale.tile_length.y;
        cb.depth         = DEPTH;
        cb.time          = params.time;
        cb.cascade_index = p_cascade_index;

        gfx->timestamp_begin( WAVE_MODULATE_TS_SLOT );
        p_renderer.compute_pipeline_bind( pso_spectrum_modulate );
        p_renderer.set_inline_constants(
            uniform_set_modulate, PUSH_CONSTANT_VARNAME, &cb, gfx::ShaderStage::COMPUTE, 0, sizeof( cb ) / 4
        );
        p_renderer.uniform_set_bind( uniform_set_modulate );
        p_renderer.compute_dispatch( map_size / 16, map_size / 16, 1 );
        gfx->timestamp_end( WAVE_MODULATE_TS_SLOT );
    }

    {
        CascadeIndexData cb{ p_cascade_index, 0, 0, 0 };

        gfx->timestamp_begin( WAVE_FF1_TS_SLOT );
        p_renderer.compute_pipeline_bind( pso_fft_compute );
        p_renderer.set_inline_constants(
            uniform_set_fft, PUSH_CONSTANT_VARNAME, &cb, gfx::ShaderStage::COMPUTE, 0, sizeof( cb ) / 4
        );
        p_renderer.uniform_set_bind( uniform_set_fft );
        p_renderer.compute_dispatch( 1, map_size, NUM_SPECTRA );
        gfx->timestamp_end( WAVE_FF1_TS_SLOT );

        gfx->timestamp_begin( WAVE_TRANSPOSE_TS_SLOT );
        p_renderer.compute_pipeline_bind( pso_transpose );
        p_renderer.set_inline_constants(
            uniform_set_transpose, PUSH_CONSTANT_VARNAME, &cb, gfx::ShaderStage::COMPUTE, 0, sizeof( cb ) / 4
        );
        p_renderer.uniform_set_bind( uniform_set_transpose );
        p_renderer.compute_dispatch( map_size / 32, map_size / 32, NUM_SPECTRA );
        gfx->timestamp_end( WAVE_TRANSPOSE_TS_SLOT );

        gfx->timestamp_begin( WAVE_FFT2_TS_SLOT );
        p_renderer.compute_pipeline_bind( pso_fft_compute );
        p_renderer.set_inline_constants(
            uniform_set_fft, PUSH_CONSTANT_VARNAME, &cb, gfx::ShaderStage::COMPUTE, 0, sizeof( cb ) / 4
        );
        p_renderer.uniform_set_bind( uniform_set_fft );
        p_renderer.compute_dispatch( 1, map_size, NUM_SPECTRA );
        gfx->timestamp_end( WAVE_FFT2_TS_SLOT );
    }

    {
        FftUnpackData cb{};
        cb.cascade_index   = p_cascade_index;
        cb.whitecap        = params.whitecap;
        cb.foam_grow_rate  = params.foam_grow_rate;
        cb.foam_decay_rate = params.foam_decay_rate;

        gfx->timestamp_begin( WAVE_UNPACK_TS_SLOT );
        p_renderer.compute_pipeline_bind( pso_fft_unpack );
        p_renderer.set_inline_constants(
            uniform_set_fft_unpack, PUSH_CONSTANT_VARNAME, &cb, gfx::ShaderStage::COMPUTE, 0, sizeof( cb ) / 4
        );
        p_renderer.uniform_set_bind( uniform_set_fft_unpack );
        p_renderer.compute_dispatch( map_size / 16, map_size / 16, 1 );
        gfx->timestamp_end( WAVE_UNPACK_TS_SLOT );
    }

    gfx->set_queue( GpuQueue::GRAPHICS );
    gfx->texture_generate_mips( normal_map );
}

} // namespace sea
