static const uint MAX_MAP_SIZE = 256; // must match WaveGenerator map_size
static const uint NUM_SPECTRA = 4;

struct CascadeIndex {
    uint cascade_index;
    uint _pad0;
    uint _pad1;
    uint _pad2;
};

struct SpectrumCompute {
    int seed_x;
    int seed_y;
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
    uint cascade_index;
    uint _pad0;
    uint _pad1;
    uint _pad2;
};

struct SpectrumModulate {
    float tile_length_x;
    float tile_length_y;
    float depth;
    float time;
    uint cascade_index;
    uint _pad0;
    uint _pad1;
    uint _pad2;
};

struct FftUnpack {
    uint cascade_index;
    float whitecap;
    float foam_grow_rate;
    float foam_decay_rate;
    uint reset_foam;
    uint _pad0;
    uint _pad1;
    uint _pad2;
};

struct WaterSurfaceResult {
    float2 base_xz;
    float2 uv;
    float3 displacement;
};

WaterSurfaceResult evaluate_water_surface(
    float2 local_xz,
    float2 level_info,
    float3 camera_pos,
    Texture2DArray<float4> displacement_map,
    SamplerState sampler,
    uint num_cascades,
    float4 map_scales[8],
    float cascade_fade_start,
    float cascade_fade_end,
    float morph_transition_width)
{
    float sp = level_info.x;
    float2 origin_l = round(camera_pos.xz / sp) * sp;
    float2 morphed = local_xz;
    float morph_alpha = 0.0;

    if (level_info.y > 0.0) {
        float2 ci = round(local_xz / sp);
        float2 odd = ci - 2.0 * floor(ci * 0.5);
        float2 psp = 2.0 * sp;
        float2 delta = origin_l - round(camera_pos.xz / psp) * psp;
        float cheb = max(abs(local_xz.x), abs(local_xz.y));
        float band = level_info.y * clamp(morph_transition_width, 0.05, 0.5);
        morph_alpha = saturate((cheb - (level_info.y - band)) / band * 1.001);
        morphed = local_xz - morph_alpha * (odd * sp + delta);
    }

    float2 base_xz = origin_l + morphed;
    float2 uv = base_xz;
    float3 displacement = 0.0;
    float cam_dist = length(float3(uv.x - camera_pos.x, camera_pos.y, uv.y - camera_pos.z));
    float fade_end = max(cascade_fade_end, cascade_fade_start + 1e-3);

    uint cascade_count = min(num_cascades, (uint)8);
    for (uint i = 0; i < cascade_count; ++i) {
        float4 scales = map_scales[i];
        float tile = 1.0 / max(min(scales.x, scales.y), 1e-6);
        float fade = 1.0 - smoothstep(cascade_fade_start, fade_end, cam_dist / tile);
        float eff_sp = sp * (1.0 + morph_alpha);
        float sp_fade = 1.0 - smoothstep(tile / 128.0, tile / 32.0, eff_sp);
        float3 sample = displacement_map.SampleLevel(sampler, float3(uv * scales.xy, float(i)), 0.0).xyz;
        displacement += sample * scales.z * fade * sp_fade;
    }

    WaterSurfaceResult result;
    result.base_xz = base_xz;
    result.uv = uv;
    result.displacement = displacement;
    return result;
}
