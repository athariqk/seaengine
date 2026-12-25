// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: tonemap.slang
//
// Default HDR → LDR tonemap post pass.
// Suggested location: ncore/include/shaders/post/tonemap.slang
// (or seaengine/data/shaders/post/tonemap.slang if you keep engine builtins there)
//
// Vertex stage is SV_VertexID-driven — no vertex buffer. Pixel samples the
// previous HDR color and applies ACES (Narkowicz) + exposure.

module post_tonemap;

// ---------------------------------------------------------------------------
// Material parameters (binding set 1). Keep names stable so material_set_data
// offsets stay predictable after reflection.
// ---------------------------------------------------------------------------

struct TonemapParams {
    float Exposure; // linear exposure multiplier (default 1.0)
    float _pad0;
    float _pad1;
    float _pad2;
};

[[vk::binding(0, 1)]] ConstantBuffer<TonemapParams> g_Params;
[[vk::binding(1, 1)]] Texture2D    g_Color;
[[vk::binding(2, 1)]] SamplerState g_ColorSampler;

// ACES filmic curve (Narkowicz 2015 fit). Input is linear-exposed radiance.
float3 aces_tonemap(float3 x)
{
    x = max(x, float3(0.0, 0.0, 0.0));
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

struct VsOut {
    float4 Position : SV_Position;
    float2 UV       : TEXCOORD0;
};

// Fullscreen triangle from vertex id (no VB/IB).
[shader("vertex")]
VsOut vertexMain(uint vid : SV_VertexID)
{
    // ids 0,1,2 → clip positions covering the screen; UV in [0,1]
    float2 uv = float2((vid << 1) & 2, vid & 2);
    VsOut o;
    o.Position = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
    o.UV       = uv;
    return o;
}

[shader("pixel")]
float4 pixelMain(VsOut v) : SV_Target
{
    float3 hdr = g_Color.SampleLevel(g_ColorSampler, v.UV, 0).rgb;
    float exposure = max(g_Params.Exposure, 0.0);
    float3 ldr = aces_tonemap(hdr * exposure);
    return float4(ldr, 1.0);
}
