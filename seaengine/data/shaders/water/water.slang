// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: water.slang
// adapted from: https://github.com/2Retr0/GodotOceanWaves/blob/main/assets/shaders/spatial/water.gdshader

import spatial;

#include "water_common.slang"

#define MAX_CASCADES 8

static const float WATER_F0 = 0.0201; // ((1.333 - 1) / (1.333 + 1))^2
static const float PI = 3.14159265359;

float fresnel_schlick(float cos_theta, float f0) {
    float m = saturate(1.0 - cos_theta);
    float m2 = m * m;
    return f0 + (1.0 - f0) * m2 * m2 * m;
}

float fresnel_schlick_roughness(float cos_theta, float f0, float roughness) {
    float m = saturate(1.0 - cos_theta);
    float m2 = m * m;
    return f0 + (max(1.0 - roughness, f0) - f0) * m2 * m2 * m;
}

// Exact dielectric Fresnel for water -> air (n_water = 1.333, n_air = 1.0).
// Returns 1 at and beyond the critical angle (total internal reflection).
float fresnel_water_to_air(float cos_i, out float cos_t) {
    const float eta = 1.333;
    float sin2_i = max(1.0 - cos_i * cos_i, 0.0);
    float sin2_t = eta * eta * sin2_i;
    if (sin2_t >= 1.0) {
        cos_t = 0.0;
        return 1.0;
    }
    cos_t = sqrt(1.0 - sin2_t);
    float rs = (eta * cos_i - cos_t) / max(eta * cos_i + cos_t, 1e-5);
    float rp = (eta * cos_t - cos_i) / max(eta * cos_t + cos_i, 1e-5);
    return saturate(0.5 * (rs * rs + rp * rp));
}

// Karis split-sum environment BRDF approximation.
float2 env_brdf_approx(float roughness, float no_v) {
    float4 c0 = float4(-1.0, -0.0275, -0.572, 0.022);
    float4 c1 = float4(1.0, 0.0425, 1.04, -0.04);
    float4 r = roughness * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * no_v)) * r.x + r.y;
    return float2(-1.04, 1.04) * a004 + r.zw;
}

float smith_g1_ggx(float cos_theta, float alpha) {
    float a2 = alpha * alpha;
    float denom = cos_theta + sqrt(a2 + (1.0 - a2) * cos_theta * cos_theta);
    return 2.0 * cos_theta / max(denom, 1e-5);
}

float ggx_distribution(float cos_theta, float alpha) {
    float a2 = alpha * alpha;
    float d = 1.0 + (a2 - 1.0) * cos_theta * cos_theta;
    return a2 / max(PI * d * d, 1e-7);
}

struct WaterBRDF : IBRDF {
    float3 deep_color;
    float3 foam_color;
    float3 scatter_color;
    float3 absorption;
    float roughness;
    float foam;
    float wave_height;
    float sss_intensity;

    float3 evaluate(float3 wo, float3 wi, float3 N) {
        float no_v = max(dot(N, wo), 1e-4);
        float no_l = saturate(dot(N, wi));
        float3 H = normalize(wo + wi);
        float no_h = saturate(dot(N, H));
        float vo_h = saturate(dot(wo, H));
        float alpha = clamp(roughness * roughness, 0.0004, 1.0);

        float F = fresnel_schlick(vo_h, WATER_F0);
        float D = ggx_distribution(no_h, alpha);
        float G = smith_g1_ggx(no_v, alpha) * smith_g1_ggx(max(no_l, 1e-4), alpha);
        float spec = no_l > 0.0 ? F * D * G / (4.0 * no_v) : 0.0;
        spec = min(spec, 64.0);

        float a = no_v / (alpha * sqrt(max(1.0 - no_v * no_v, 1e-6)));
        float lambda = a < 1.6 ? (1.0 - 1.259 * a + 0.396 * a * a) / (3.535 * a + 2.181 * a * a) : 0.0;

        float sss_height = max(wave_height + 2.5, 0.0) * pow(saturate(dot(wi, -wo)), 4.0) * pow(0.5 - 0.5 * dot(wi, N), 3.0);
        float sss_near = 0.5 * no_v * no_v;

        float3 water = deep_color * (1.0 - F) * (0.5 * no_l + (sss_height * sss_intensity + sss_near) * float3(0.9, 1.15, 0.85) / (1.0 + lambda));
        float3 froth = foam_color * no_l * 0.6;
        float3 lit = lerp(water, froth, foam);
        lit += spec * (1.0 - foam);
        return lit;
    }
};

[ColorFormat(3), CullMode(0), DepthTest(1), DepthWrite(1), Blend(0)]
public struct WaterMaterial : ISpatialMaterial {
    Texture2DArray<float4> displacement_map;
    Texture2DArray<float4> normal_map;
    Texture2D foam_texture;
    TextureCube sky_prefiltered;
    SamplerState sampler;

    uniform float sky_prefilter_max_mip;
    uniform float3 sky_sh[9];
    uniform float sky_exposure;

    [Color]
    uniform float4 water_color;

    [Color]
    uniform float4 foam_color;

    [Color]
    uniform float4 scatter_color;

    [Range(0.0, 4.0)]
    uniform float sss_intensity;

    [Range(0.0, 1.0)]
    uniform float roughness;

    [Range(0.0, 2.0)]
    uniform float normal_strength;

    [Range(0.0, 2.0)]
    uniform float env_strength;

    [Range(0.0, 1.0)]
    uniform float foam_detail_strength;

    uniform float foam_tile_size;

    [Range(0.0, 1.0)]
    uniform float water_clarity;

    [Range(0.0, 0.5)]
    uniform float3 absorption;

    uniform float map_size;

    uniform float fog_sky_height;

    [Header("Waves")]
    uniform uint num_cascades;

    [Header("Waves")]
    uniform float4 map_scales[MAX_CASCADES];

    [Header("Waves")]
    uniform float cascade_fade_start;

    [Header("Waves")]
    uniform float cascade_fade_end;

    [Header("Clipmap")]
    uniform float morph_transition_width;

    void vertex(inout SpatialGeometry g) {
        WaterSurfaceResult s = evaluate_water_surface(
            g.UV, g.UV2, get_camera_position(), displacement_map, sampler, num_cascades, map_scales,
            cascade_fade_start, cascade_fade_end, morph_transition_width);
        g.WorldPos.xz = s.base_xz;
        g.WorldPos += s.displacement;
        g.Custom.x = s.displacement.y;
        g.UV = s.uv;
    }

    float4 cubic_weights(float a) {
        float a2 = a * a;
        float a3 = a2 * a;
        float w0 = -a3 + a2 * 3.0 - a * 3.0 + 1.0;
        float w1 = a3 * 3.0 - a2 * 6.0 + 4.0;
        float w2 = -a3 * 3.0 + a2 * 3.0 + a * 3.0 + 1.0;
        float w3 = a3;
        return float4(w0, w1, w2, w3) / 6.0;
    }

    // Bicubic B-spline filtering (GPU Gems 2, ch. 20)
    float4 texture_bicubic(Texture2DArray<float4> tex, SamplerState s, float3 uvw, float2 dx, float2 dy) {
        float2 dims = float2(map_size, map_size);
        float2 dims_inv = 1.0 / dims;

        uvw.xy = uvw.xy * dims + 0.5;
        float2 fuv = frac(uvw.xy);

        float4 wx = cubic_weights(fuv.x);
        float4 wy = cubic_weights(fuv.y);
        float4 g = float4(wx.xz + wx.yw, wy.xz + wy.yw);
        float4 h = (float4(wx.yw, wy.yw) / g + float2(-1.5, 0.5).xyxy + floor(uvw.xy).xxyy) * dims_inv.xxyy;
        float2 w = g.xz / (g.xz + g.yw);

        return lerp(
            lerp(tex.SampleGrad(s, float3(h.yw, uvw.z), dx, dy), tex.SampleGrad(s, float3(h.xw, uvw.z), dx, dy), w.x),
            lerp(tex.SampleGrad(s, float3(h.yz, uvw.z), dx, dy), tex.SampleGrad(s, float3(h.xz, uvw.z), dx, dy), w.x), w.y);
    }

    float3 sky_ambient(float3 dir) {
        return sh_irradiance(dir, sky_sh);
    }

    float3 fog_color(float3 dir) {
        float2 h = dir.xz / max(length(dir.xz), 1e-4);
        return sky_ambient(float3(h.x, 0.0, h.y));
    }

    SurfaceOutput fragment(SpatialGeometry g) {
        float3 cam_pos = get_camera_position();
        float3 to_cam = g.WorldPos - cam_pos;
        float dist = length(to_cam.xz);
        float dist_3d = length(to_cam);
        float3 V = normalize(cam_pos - g.WorldPos);
        float wave_height = g.Custom.x;

        float3 gradient = 0;
        uint cascade_count = min(num_cascades, (uint)MAX_CASCADES);
        float fade_end = max(cascade_fade_end, cascade_fade_start + 1e-3);
        for (uint i = 0; i < cascade_count; ++i) {
            float4 scales = map_scales[i];
            float3 coords = float3(g.UV * scales.xy, float(i));
            float tile = 1.0 / max(min(scales.x, scales.y), 1e-6);
            float fade = 1.0 - smoothstep(cascade_fade_start, fade_end, dist_3d / tile);

            float2 dx = ddx(coords.xy), dy = ddy(coords.xy);
            float footprint = max(length(dx), length(dy)) * map_size;
            float linear_mix = smoothstep(0.5, 1.0, footprint);

            float4 s = 0;
            if (linear_mix > 0.0)
                s = normal_map.SampleGrad(sampler, coords, dx, dy) * linear_mix;
            if (linear_mix < 1.0)
                s += texture_bicubic(normal_map, sampler, coords, dx, dy) * (1.0 - linear_mix);

            float3 grad = s.xyw;
            gradient += grad * float3(scales.ww * fade, 1.0);
        }

        gradient.xy *= normal_strength;
        float3 N_geom = normalize(float3(-gradient.x, 1.0, -gradient.y));

        float foam_mask = smoothstep(0.0, 1.0, gradient.z * 0.75) * exp(-dist * 0.002);
        float2 foam_uv = g.UV / max(foam_tile_size, 1e-3);
        float foam_pattern = saturate(foam_texture.Sample(sampler, foam_uv).r * 2.0);
        float foam_detail = lerp(1.0, foam_pattern, saturate(foam_detail_strength));
        float foam_factor = saturate(foam_mask * foam_detail);

        bool underside = g.FrontFacing < 0.5;
        float3 N = underside ? -N_geom : N_geom;

        // normal maps can tilt N away from the viewer at grazing angles
        float ndv = dot(N, V);
        if (ndv < 0.001)
            N = normalize(N + V * (0.001 - ndv));
        float no_v = max(dot(N, V), 1e-4);

        float3 sky_irr = sky_ambient(N_geom);

        float rough = saturate(roughness);
        float refl_mip = rough * max(sky_prefilter_max_mip, 0.0);
        float2 env_ab = env_brdf_approx(rough, no_v);
        float fresnel_eff;
        float3 reflection;
        if (underside) {
            // Seen from below: within Snell's window (F < 1) the background
            // passes through the transparent surface; outside it Fresnel -> 1
            // gives total internal reflection of the underwater volume/scatter
            // radiance.
            float cos_i = no_v;
            float cos_t = 0.0;
            float F = fresnel_water_to_air(cos_i, cos_t);
            fresnel_eff = F;
            float3 underwater_refl =
                (scatter_color.rgb * 0.8 + water_color.rgb * 0.5) * sky_irr * env_strength;
            reflection = underwater_refl * F * (1.0 - foam_factor * 0.75);
        } else {
            float3 refl_dir = reflect(-V, N);
            float horizon_k = 1.0 - smoothstep(0.0, max(fog_sky_height, 1e-4), refl_dir.y);
            float3 env_refl = sky_prefiltered.SampleLevel(sampler, refl_dir, refl_mip).rgb;
            env_refl = lerp(env_refl, fog_color(refl_dir), horizon_k);
            float3 env_spec = env_refl * (WATER_F0 * env_ab.x + env_ab.y) * env_strength;
            fresnel_eff = fresnel_schlick_roughness(no_v, WATER_F0, rough);
            reflection = env_spec * (1.0 - foam_factor * 0.75);
        }

        float clarity = 1.0 - foam_factor;
        float transmittance = (1.0 - fresnel_eff) * clarity * saturate(water_clarity);
        float alpha = clamp(1.0 - transmittance, 0.08, 1.0);

        float optical = max(0.35, 1.15 - wave_height * 0.35);
        float3 crest_transmit = exp(-max(absorption, float3(0.0)) * optical * 4.0);
        float3 scatter_tint = scatter_color.rgb * crest_transmit;
        float crest = smoothstep(0.1, 2.5, wave_height);

        float3 emission = reflection * sky_exposure;
        emission += water_color.rgb * sky_irr * (1.0 - fresnel_eff) * (1.0 - foam_factor) * sky_exposure;
        emission += sky_irr * foam_color.rgb * foam_factor * sky_exposure * 0.55;

        //if (underside) {
        //    float3 T = refract(-V, N, 1.333); // zero on total internal reflection
        //    float cos_t;
        //    float F = fresnel_water_to_air(no_v, cos_t);
		//
        //    float3 water = water_color.rgb * sky_irr * env_strength;
        //    float3 window = F < 1.0 ? sky_prefiltered.SampleLevel(sampler, T, 0).rgb : 0;
        //    float3 surface = lerp(window, water, F);
		//
        //    // fog from the water between camera and surface
        //    float3 Tw = exp(-absorption * dist_3d);
        //    emission = lerp(water, surface, Tw) * sky_exposure;
		//
        //    alpha = 1.0;
        //    haze = 1.0; // zeroes Albedo and sun specular in your BRDF
        //}

        SurfaceOutput o;
        o.Albedo = lerp(water_color.rgb, foam_color.rgb, foam_factor);
        o.Alpha = alpha;
        o.Metallic = 0.0;
        o.Roughness = lerp(roughness, 1.0, foam_factor);
        o.Emission = emission;
        o.Premultiplied = true;
        o.Vertex = g;
        o.Vertex.Normal = N;
        o.Vertex.Custom.z = foam_factor;
        return o;
    }

    typedef WaterBRDF BRDF;

    WaterBRDF prepare(SurfaceOutput s) {
        WaterBRDF brdf;
        brdf.deep_color = s.Albedo;
        brdf.foam_color = foam_color.rgb;
        brdf.scatter_color = scatter_color.rgb;
        brdf.absorption = absorption;
        brdf.roughness = s.Roughness;
        brdf.foam = s.Vertex.Custom.z;
        brdf.wave_height = s.Vertex.Custom.x;
        brdf.sss_intensity = sss_intensity;
        return brdf;
    }
};
