// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: water.slang
// adapted from: https://github.com/2Retr0/GodotOceanWaves/blob/main/assets/shaders/spatial/water.gdshader

import spatial;

#define MAX_CASCADES 8
static const float REFLECTANCE = 0.02;
static const float PI = 3.14159265359;

struct WaterBRDF : IBRDF {
    float3 albedo;
    float3 foam_color;
    float roughness; // alpha used in GGX / Smith
    float fresnel;
    float foam;
    float wave_height;
    float haze;

    float smith_masking_shadowing(float cos_theta, float alpha) {
        float a = cos_theta / (alpha * sqrt(1.0 - cos_theta * cos_theta));
        float a_sq = a * a;
        return a < 1.6 ? (1.0 - 1.259 * a + 0.396 * a_sq) / (3.535 * a + 2.181 * a_sq) : 0.0;
    }

    float ggx_distribution(float cos_theta, float alpha) {
        float a_sq = alpha * alpha;
        float d = 1.0 + (a_sq - 1.0) * cos_theta * cos_theta;
        return a_sq / (PI * d * d);
    }

    float3 evaluate(float3 wo, float3 wi, float3 N) {
        float3 H = normalize(wo + wi);
        float NdotL = saturate(dot(N, wi));
        float NdotV = max(dot(N, wo), 1e-4);
        float NdotH = saturate(dot(N, H));
        float alpha = clamp(roughness, 0.02, 1.0);

        // Sun glint: GGX + Smith + Schlick
        float F = 0.02 + 0.98 * pow(1.0 - saturate(dot(wo, H)), 5.0);
        float D = ggx_distribution(NdotH, alpha);
        float G = 1.0 / (1.0 + smith_masking_shadowing(NdotV, alpha)
                         + smith_masking_shadowing(max(NdotL, 1e-4), alpha));
        float spec = NdotL > 0.0 ? F * D * G / (4.0 * NdotV) : 0.0; // includes NdotL

        // Subsurface: backlit crests, plus a soft view-dependent term
        float crest = max(wave_height + 2.5, 0.0)
                * pow(saturate(dot(wi, -wo)), 4.0)
                * pow(saturate(0.5 - 0.5 * dot(wi, N)), 3.0);
        float view_scatter = 0.5 * NdotV * NdotV;
        float3 sss = albedo * float3(0.9, 1.15, 0.85) * (crest + view_scatter);

        float3 water = (sss + albedo * 0.5 * NdotL) * (1.0 - F) + spec * (1.0 - foam) * (1.0 - haze);
        float3 froth = albedo * NdotL;
        return lerp(water, froth, foam);
    }
};

[CullMode(0), DepthTest(1), DepthWrite(1), Blend(0)]
public struct WaterMaterial : ISpatialMaterial {
    Texture2DArray<float4> displacement_map;
    Texture2DArray<float4> normal_map;
    Texture2D foam_texture;
    TextureCube sky_prefiltered;
    SamplerState sampler;

    // GGX-prefiltered HDR sky radiance cube: one mip per roughness step.
    uniform float sky_prefilter_max_mip;
    // SH9 irradiance/pi coefficients of the sky (9 * float3).
    uniform float3 sky_sh[9];
    uniform float sky_exposure;

    [Color]
	uniform float4 water_color;

    [Color]
	uniform float4 foam_color;

    [Range(0.0, 1.0)]
	uniform float roughness;

    [Range(0.0, 2.0)]
	uniform float normal_strength;

    [Range(0.0, 2.0)]
	uniform float env_strength;

    [Range(0.0, 1.0)]
    uniform float foam_detail_strength;

    uniform float foam_tile_size; // foam texture tile size in world metres

    [Range(0.0, 0.5)]
	uniform float3 absorption; // per-channel Beer-Lambert extinction (1/m)

    uniform float map_size;     // map resolution (uniform, avoids GetDimensions per pixel)

    uniform float fog_density;
    uniform float fog_falloff;

    [Color]
    uniform float4 fog_ambient;

    [Header("Waves")]
	uniform uint num_cascades;

    [Header("Waves")]
	uniform float4 map_scales[MAX_CASCADES];

    [Header("Waves")]
	uniform float cascade_fade_start; // tile lengths before a cascade starts fading

    [Header("Waves")]
	uniform float cascade_fade_end;   // tile lengths where it is fully faded out

    [Header("Clipmap")]
	uniform float morph_transition_width; // seam morph band as a fraction of the level half-extent

	void vertex(inout SpatialGeometry g) {
        // Clipmap placement + seam morph (GPU Gems 2 ch. 2, CDLOD-style variant).
        float2 local_xz = g.UV;
        float2 level_info = g.UV2;
        float sp = level_info.x;
        float2 origin_l = round(get_camera_position().xz / sp) * sp;
        float2 morphed = local_xz;
        float morph_alpha = 0.0;

        if (level_info.y > 0.0) {
            float2 ci = round(local_xz / sp);           // fine-lattice index
            float2 odd = ci - 2.0 * floor(ci * 0.5);   // 1 on odd cells (Euclidean mod, safe for negatives)
            float2 psp = 2.0 * sp;
            float2 delta = origin_l - round(get_camera_position().xz / psp) * psp;
            float cheb = max(abs(local_xz.x), abs(local_xz.y));
            float band = level_info.y * clamp(morph_transition_width, 0.05, 0.5);
            morph_alpha = saturate((cheb - (level_info.y - band)) / band * 1.001);
            morphed = local_xz - morph_alpha * (odd * sp + delta);
        }

        g.WorldPos.xz = origin_l + morphed;
        float2 uv = g.WorldPos.xz;
        float3 displacement = 0;
        float cam_dist = length(float3(uv.x - get_camera_position().x, get_camera_position().y, uv.y - get_camera_position().z));
        float fade_end = max(cascade_fade_end, cascade_fade_start + 1e-3);

        uint cascade_count = min(num_cascades, (uint)MAX_CASCADES);
        for (uint i = 0; i < cascade_count; ++i) {
            float4 scales = map_scales[i];
            // Fade each cascade out before its tile repeats too many times.
            float tile = 1.0 / max(min(scales.x, scales.y), 1e-6);
            float fade = 1.0 - smoothstep(cascade_fade_start, fade_end, cam_dist / tile);
            float eff_sp = sp * (1.0 + morph_alpha); // continuous across levels
            float sp_fade = 1.0 - smoothstep(tile / 128.0, tile / 32.0, eff_sp);
            float3 sample = displacement_map.SampleLevel(sampler, float3(uv * scales.xy, float(i)), 0.0).xyz;
            displacement += sample * scales.z * fade * sp_fade;
        }

        g.WorldPos += displacement;
        g.Custom.x = displacement.y;
        g.UV = uv;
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
    float4 texture_bicubic(Texture2DArray<float4> tex, SamplerState s, float3 uvw) {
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
			lerp(tex.Sample(s, float3(h.yw, uvw.z)), tex.Sample(s, float3(h.xw, uvw.z)), w.x),
			lerp(tex.Sample(s, float3(h.yz, uvw.z)), tex.Sample(s, float3(h.xz, uvw.z)), w.x), w.y);
    }

    // Ambient sky radiance in a direction from the SH irradiance coefficients.
    float3 sky_ambient(float3 dir) {
        return sh_irradiance(dir, sky_sh);
    }

    float3 fog_color(float3 dir) {
        float2 h = dir.xz / max(length(dir.xz), 1e-4);
        return sky_ambient(float3(h.x, 0.0, h.y));
    }

    SurfaceOutput fragment(SpatialGeometry g) {
        float3 to_cam = g.WorldPos - get_camera_position();
        float cam_h = max(get_camera_position().y, 0.0);
        float dist = length(to_cam.xz);
        float dist_3d = length(to_cam);
        float3 V = normalize(get_camera_position() - g.WorldPos);

        // Gradient (xy) and foam (z) accumulated over cascades
        float3 gradient = 0;
        uint cascade_count = min(num_cascades, (uint)MAX_CASCADES);
        float fade_end = max(cascade_fade_end, cascade_fade_start + 1e-3);
        for (uint i = 0; i < cascade_count; ++i) {
            float4 scales = map_scales[i];
            float3 coords = float3(g.UV * scales.xy, float(i));
            float tile = 1.0 / max(min(scales.x, scales.y), 1e-6);
            float fade = 1.0 - smoothstep(cascade_fade_start, fade_end, dist_3d / tile);

            float2 dx = ddx(coords.xy), dy = ddy(coords.xy);
            float footprint = max(length(dx), length(dy)) * map_size; // texels per pixel
            float linear_mix = smoothstep(0.5, 1.0, footprint);

            float4 s = 0;
            if (linear_mix > 0.0) // mip-filtered, 1 sample call
                s = normal_map.SampleGrad(sampler, coords, dx, dy) * linear_mix;
            if (linear_mix < 1.0) // magnified, 4 taps at mip 0
                s += texture_bicubic(normal_map, sampler, coords) * (1.0 - linear_mix);

            float3 grad = s.xyw;

            gradient += grad * float3(scales.ww, 1.0) * fade;
        }

        // The upstream shader fades normals/foam with exp(-dist*0.0175). At this
        // world scale that would flatten detail beyond a few hundred metres; the
        // per-cascade fade above already removes detail before it aliases.
        gradient *= normal_strength;
        float3 N = normalize(float3(-gradient.x, 1.0, -gradient.y));

        float foam_mask = smoothstep(0.0, 1.0, gradient.z * 0.75);

        // Break up the FFT foam mask with a world-space tiling foam texture.
        // Texture2d carries mipmaps, so minification is filtered without an
        // explicit footprint fade.
        float2 foam_uv = g.UV / max(foam_tile_size, 1.0e-3);
        float foam_pattern = saturate(foam_texture.Sample(sampler, foam_uv).r * 2.0);
        float foam_detail = lerp(1.0, foam_pattern, saturate(foam_detail_strength));
        float foam_factor = saturate(foam_mask * foam_detail);
        float fresnel = lerp(pow(saturate(1.0 - dot(V, N)), 5.0 * exp(-2.69 * roughness)) / (1.0 + 22.7 * pow(roughness, 1.5)), 1.0, REFLECTANCE);

		float fc     = fog_falloff * cam_h;
		float alt    = fc < 1e-3 ? 1.0 : (1.0 - exp(-fc)) / fc;
		float haze   = 1.0 - exp(-fog_density * dist_3d * alt);

        // Prefiltered sky reflection: pick the GGX mip for this material roughness.
        float refl_mip = saturate(roughness) * max(sky_prefilter_max_mip, 0.0);
        float3 reflection = sky_prefiltered.SampleLevel(sampler, reflect(-V, N), refl_mip).rgb * fresnel * env_strength;
        float3 fog_col = lerp(fog_ambient.rgb, fog_color(float3(-V.x, 0.0, -V.z)), haze * haze);

        SurfaceOutput o;
        o.Albedo = lerp(water_color, foam_color, foam_factor).rgb * (1.0 - haze);
        o.Alpha = 1.0;
        o.Metallic = 0.0;
        o.Roughness = lerp(roughness, 1.0, foam_factor);
        o.Emission = lerp(reflection, fog_col, haze) * sky_exposure;
        o.Emission += sky_ambient(N) * foam_color.rgb * foam_factor * (1.0 - haze) * sky_exposure;
        o.Vertex = g;
        o.Vertex.Normal = N;
        o.Vertex.Custom.y = fresnel;
        o.Vertex.Custom.z = foam_factor;
        o.Vertex.Custom.w = haze;

        return o;
    }

    typedef WaterBRDF BRDF;

    WaterBRDF prepare(SurfaceOutput s) {
        WaterBRDF brdf;
        brdf.albedo = s.Albedo;
        brdf.foam_color = foam_color.rgb;
        brdf.roughness = s.Roughness;
        brdf.fresnel = s.Vertex.Custom.y;
        brdf.foam = s.Vertex.Custom.z;
        brdf.wave_height = s.Vertex.Custom.x; // interpolated displacement.y from the vertex stage
        brdf.haze = s.Vertex.Custom.w;
        return brdf;
	}
};
