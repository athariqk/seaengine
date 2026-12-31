// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: fog.slang
//
// Full-resolution exponential height fog applied to the spatial scene color.
// Runs after the spatial pass and before bloom/tonemap. Sky pixels are excluded
// by depth (the skybox does not write depth, so background stays at the cleared
// value) and keep the skybox's own horizon haze.

import common;

struct FogParams {
    // xyz = world-space camera position, w unused
    float4 camera_pos;
    // x = density (1/m), y = height falloff (1/m), z = sky exposure, w unused
    float4 params;
    // rgb = linear ambient haze colour, a unused
    float4 ambient;
    // Projection terms: x = x_scale, y = y_scale, z = zz, w = wz
    // (ndc.z = (-eye_z * zz + wz) / -eye_z, see SpatialRenderer projection)
    float4 proj;
    // SH9 irradiance/pi coefficients of the sky, xyz used per coefficient
    float4 sky_sh[9];
};

Texture2D<float4> scene_color;
Texture2D<float> scene_depth;
RWTexture2D<float4> output;
ConstantBuffer<FogParams> g_FogParams;

float3 eval_sky_sh(float3 n) {
    float3 sh[9];
    for (int i = 0; i < 9; ++i)
        sh[i] = g_FogParams.sky_sh[i].xyz;
    return sh_irradiance(n, sh);
}

float3 fog_radiance(float3 view_dir, float haze) {
    float2 h = view_dir.xz / max(length(view_dir.xz), 1e-4);
    float3 horizon = eval_sky_sh(float3(h.x, 0.0, h.y));
    float3 fog_col = lerp(g_FogParams.ambient.rgb, horizon, haze * haze);
    return fog_col * max(g_FogParams.params.z, 0.0);
}

[shader("compute")]
[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID) {
    uint2 dims = uint2(get_render_width(), get_render_height());
    if (id.x >= dims.x || id.y >= dims.y)
        return;

    float4 scene = scene_color.Load(int3(id.xy, 0));
    float depth = scene_depth.Load(int3(id.xy, 0));

    // Cleared background has no scene geometry to fog; the skybox is drawn with
    // depth writes disabled so it leaves this cleared depth intact.
    if (depth >= 1.0) {
        output[id.xy] = scene;
        return;
    }

    // Reconstruct the linear view-space depth from the clip-space depth using
    // the projection terms directly. Near z_far, inverting the full view-proj
    // matrix loses most of the float precision to the tiny homogeneous w.
    float4 proj = g_FogParams.proj;
    float denom = depth + proj.z;
    if (abs(denom) < 1e-12) {
        output[id.xy] = scene;
        return;
    }
    float eye_depth = proj.w / denom;
    if (eye_depth <= 0.0 || eye_depth >= get_z_far()) {
        output[id.xy] = scene;
        return;
    }

    float2 uv = (float2(id.xy) + 0.5) / float2(dims);
    float2 ndc = float2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);

    // View-space ray (z = -1) then rotate into world space with the camera
    // orientation; scaling by the eye depth puts the point on the depth plane.
    float3 ray_view = float3(
        ndc.x / max(abs(proj.x), 1e-6),
        ndc.y / max(abs(proj.y), 1e-6),
        -1.0
    );
    float3 ray_world = mul((float3x3)get_camera_matrix(), ray_view);
    float3 cam_pos = g_FogParams.camera_pos.xyz;
    float3 to_frag = ray_world * eye_depth;
    float3 world_pos = cam_pos + to_frag;
    float dist = length(to_frag);

    float density = max(g_FogParams.params.x, 0.0);
    float falloff = max(g_FogParams.params.y, 0.0);
    float cam_y = max(cam_pos.y, 0.0);
    float frag_y = max(world_pos.y, 0.0);

    // Analytic integral of density * exp(-falloff * y) along the camera ray.
    float ka = falloff * cam_y;
    float kb = falloff * frag_y;
    float dy = kb - ka;
    float height_factor = abs(dy) < 1e-4 ? exp(-ka) : (exp(-ka) - exp(-kb)) / dy;
    float optical_depth = density * dist * max(height_factor, 0.0);
    float haze = 1.0 - exp(-optical_depth);
    if (haze <= 0.0) {
        output[id.xy] = scene;
        return;
    }

    float3 dir = to_frag / max(dist, 1e-6);
    float3 fog_col = fog_radiance(dir, haze);
    float3 result = lerp(scene.rgb, fog_col, haze);
    output[id.xy] = float4(result, 1.0);
}
