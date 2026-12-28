// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: entrypoint.slang
// Design inspiration taken from https://github.com/shader-slang/slang/blob/master/examples/model-viewer

implementing spatial;

// TODO: make this work with any kind of lighting environment
[[vk::binding(1, 0)]] ConstantBuffer<LightArray<DirectionalLight, 4>> g_LightEnv;
[[vk::binding(0, 1)]] ParameterBlock<Material> g_Material;
[[vk::push_constant]] ConstantBuffer<SpatialInstance> g_Instance;

// ACES filmic tone map (Narkowicz fit). input is linear-exposed radiance.
// HACK: until we got proper tonemap post-processing
float3 aces_tonemap(float3 x) {
    x = max(x, float3(0.0));
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

[shader("vertex")]
Vertex3dOut vertexMain(Vertex3dIn v)
{
    float4 worldPos = mul(g_Instance.ModelMatrix, float4(v.Position, 1.0));
    float3 n = mul(float3x3(g_Instance.NormalMatrix), v.Normal);
    // normalize(0) is NaN, keep a zero vector so the pixel stage can substitute a
    // geometric normal instead of propagating NaN (which renders as black).
    float3 worldNormal = (dot(n, n) > 1e-12) ? normalize(n) : float3(0.0, 0.0, 0.0);

    SpatialGeometry g;
    g.WorldPos = worldPos.xyz;
    g.Normal = worldNormal;
    g.UV = v.UV1;
    g.UV2 = v.UV2;
    g.Color = v.Color;
    g.Custom = float4(0.0, 0.0, 0.0, 0.0);
    g.ScreenUV = float2(0.0, 0.0);

    g_Material.vertex(g);

    float4 projectedPos = mul(get_view_proj_matrix(), float4(g.WorldPos, 1.0));

    Vertex3dOut output;
    output.Position = projectedPos;
    output.WorldPos = g.WorldPos;
    output.Normal = g.Normal;
    output.UV = g.UV;
    output.Color = v.Color;
    output.Custom = g.Custom;
    return output;
}

[shader("pixel")]
float4 pixelMain(Vertex3dOut v) : SV_Target
{
    float3 n = v.Normal;
    if (dot(n, n) < 1e-12)
        n = cross(ddy(v.WorldPos), ddx(v.WorldPos)); // flip if it faces away

    SpatialGeometry g;
    g.WorldPos = v.WorldPos;
    g.Normal = normalize(n);
    g.UV = v.UV;
    g.UV2 = float2(0.0, 0.0); // fragment doesn't receive UV2, zero to avoid uninitialized reads.
    g.Color = v.Color;
    g.Custom = v.Custom;
    g.ScreenUV = v.Position.xy / float2(get_render_width(), get_render_height());

    SurfaceOutput o = g_Material.fragment(g);

    let brdf = g_Material.prepare(o);

    float3 V = normalize(get_camera_position() - o.Vertex.WorldPos);

    float3 lit = g_LightEnv.illuminate(o, brdf, V) + o.Emission;
    // lit = aces_tonemap(lit);               // TODO: render to an HDR target and tonemap once in a post pass
    return float4(lit * o.Alpha, o.Alpha); // emit premultiplied alpha.
}
