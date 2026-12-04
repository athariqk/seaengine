// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: wave_cascade_params.h

#pragma once

#include <ncore/runtime/ecs/ecs_component.h>
#include <ncore/runtime/resources/material.h>
#include <ncore/structs/vector.h>

namespace sea {

using namespace nc;

// Per-cascade scales for the water material: uv_scale.xy, displacement, normal.
struct MapScale {
    NC_PROPERTY() Vec2f tile_length        = { 50.0f, 50.0f }; // meters
    NC_PROPERTY() float displacement_scale = 1.0f;
    NC_PROPERTY() float normal_scale       = 1.0f;
};

struct WaveCascadeParams {
    NC_PROPERTY() MapScale scale           = {};
    NC_PROPERTY() float wind_speed         = 20.0f; // m/s
    NC_PROPERTY() float wind_direction_deg = 0.0f;
    NC_PROPERTY() float fetch_length_km    = 550.0f;
    NC_PROPERTY() float swell              = 0.8f;
    NC_PROPERTY() float spread             = 0.2f; // 0 = Hasselmann, 1 = isotropic
    NC_PROPERTY() float detail             = 1.0f; // high-frequency attenuation
    NC_PROPERTY() float whitecap           = 0.5f;
    NC_PROPERTY() float foam_amount        = 5.0f;

    // Runtime (owned/updated by WaveGenerator::update)
    Vec2i spectrum_seed           = { 0, 0 };
    float time                    = 0.0f;
    float foam_grow_rate          = 0.0f;
    float foam_decay_rate         = 0.0f;
    bool should_generate_spectrum = true;
};

NC_COMPONENT( WaterSimComponent )
{
    static constexpr uint32_t MAX_CASCADES = 8;

    NC_PROPERTY() int cascade_count = 0;
    NC_PROPERTY() WaveCascadeParams cascades[MAX_CASCADES];

    // Distance (in tile lengths) over which each cascade fades out. Fine
    // cascades fade before their tile becomes visibly repetitive.
    NC_PROPERTY() float cascade_fade_start = 2.0f;
    NC_PROPERTY() float cascade_fade_end   = 10.0f;

	NC_PROPERTY() float time_scale = 1.0f;

    // for the ON_SET observer to re-apply the cascade parameters whenever they change.
    Ref<Material> material;
};

struct alignas( 16 ) SpectrumComputeData {
    int32_t seed_x;
    int32_t seed_y;
    float tile_length_x;
    float tile_length_y;
    float alpha;
    float peak_frequency;
    float wind_speed;
    float angle_rad;
    float depth;
    float swell;
    float detail;
    float spread;
    uint32_t cascade_index;
    uint32_t _pad0;
    uint32_t _pad1;
    uint32_t _pad2;
};

struct alignas( 16 ) SpectrumModulateData {
    float tile_length_x;
    float tile_length_y;
    float depth;
    float time;
    uint32_t cascade_index;
    uint32_t _pad0;
    uint32_t _pad1;
    uint32_t _pad2;
};

struct alignas( 16 ) CascadeIndexData {
    uint32_t cascade_index;
    uint32_t _pad0;
    uint32_t _pad1;
    uint32_t _pad2;
};

struct alignas( 16 ) MapSizeData {
    uint32_t map_size;
    uint32_t _pad0;
    uint32_t _pad1;
    uint32_t _pad2;
};

struct alignas( 16 ) FftUnpackData {
    uint32_t cascade_index;
    float whitecap;
    float foam_grow_rate;
    float foam_decay_rate;
    uint32_t reset_foam;
    uint32_t _pad0;
    uint32_t _pad1;
    uint32_t _pad2;
};

} // namespace sea
