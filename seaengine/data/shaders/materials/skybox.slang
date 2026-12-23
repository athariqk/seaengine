// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: skybox.slang

import spatial;
#include "environment_common.slang"

[CullMode(1), DepthTest(1), DepthWrite(1), Blend(0)]
public struct SkyboxMaterial : ISpatialMaterial {
    TextureCube sky_radiance;
    SamplerState sampler;

    // Linear HDR radiance cube produced by an EnvironmentMap resource.
    uniform float sky_exposure;
    // SH9 irradiance/pi coefficients of the sky (9 * float3).
    uniform float3 sky_sh[9];
    uniform float fog_sky_height;

    void vertex(inout SpatialGeometry g) {
        // Infinite skybox: treat the unit box vertex as a direction, rotate it by the
        // camera orientation only (ignore translation), then place it at the far plane.
        // This keeps the sky centered on the camera without any per-frame camera-follow.
        float3 dir = mul((float3x3)get_camera_matrix(), normalize(g.WorldPos));
        g.Normal = dir;
        // Place the box just inside the far plane so it can never tie the water's
        // outer ring (also near zFar) or the far plane itself in the depth buffer.
        g.WorldPos = get_camera_position() + dir * (get_z_far() * 0.98);
    }

    // Horizon ambient radiance from the SH irradiance coefficients.
    float3 fog_color(float3 dir) {
        float2 h = dir.xz / max(length(dir.xz), 1e-4);
        return sh_irradiance(float3(h.x, 0.0, h.y), sky_sh);
    }

    SurfaceOutput fragment(SpatialGeometry g) {
        SurfaceOutput o;
        float3 dir = normalize(g.Normal);
        float3 sky = sky_radiance.SampleLevel(sampler, dir, 0.0).rgb;
        float k = 1.0 - smoothstep(0.0, max(fog_sky_height, 1e-4), dir.y);
        float3 radiance = lerp(sky, fog_color(dir), k);
        o.Emission = aces_tonemap(radiance * sky_exposure);
        o.Albedo = float3(0.0, 0.0, 0.0);
        o.Alpha = 1.0f;
        o.Vertex = g;
        return o;
	}

    typedef UnlitBRDF BRDF;

    UnlitBRDF prepare(SurfaceOutput s) {
        UnlitBRDF brdf;
        return brdf;
	}
};
