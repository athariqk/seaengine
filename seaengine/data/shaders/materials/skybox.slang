// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: skybox.slang

import spatial;

[CullMode(1), DepthTest(1), DepthWrite(1), Blend(0)]
public struct SkyboxMaterial : ISpatialMaterial {
    TextureCube cubemap;
    SamplerState sampler;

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

    // Horizon color at this azimuth, lightly averaged over ±8° so the cubemap's
    // vertical streaks don't carry into the fog.
    float3 fog_color(float3 dir) {
        float2 h = dir.xz / max(length(dir.xz), 1e-4);
        float3 sum = 0;
        [unroll] for (int i = -2; i <= 2; ++i) {
            float a = float(i) * 0.07;
            float c = cos(a), s = sin(a);
            float2 r = float2(h.x * c - h.y * s, h.x * s + h.y * c);
            sum += cubemap.Sample(sampler, float3(r.x, 0.0, r.y)).rgb;
        }
        return sum / 5.0;
    }

    SurfaceOutput fragment(SpatialGeometry g) {
        SurfaceOutput o;
        float3 dir = normalize(g.Normal);
        float3 sky = cubemap.Sample(sampler, dir).rgb;
        float k = 1.0 - smoothstep(0.0, max(fog_sky_height, 1e-4), dir.y);
        o.Emission = lerp(sky, fog_color(dir), k);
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
