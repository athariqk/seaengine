// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: bloom_prefilter.slang

import common;

struct BloomPrefilterParams {
    float threshold;
    float knee;
    float pad0;
    float pad1;
};

Texture2D source;
SamplerState sampler;
RWTexture2D<float4> output;
[[vk::push_constant]] ConstantBuffer<BloomPrefilterParams> g_Params;

[shader("compute")]
[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID) {
    uint2 full_dims = uint2(get_render_width(), get_render_height());
    uint2 dims = max(full_dims / 2u, uint2(1, 1));
    if (id.x >= dims.x || id.y >= dims.y)
        return;

    float2 uv = (float2(id.xy) + 0.5) / float2(dims);
    float2 texel = 1.0 / float2(max(float(full_dims.x), 1.0), max(float(full_dims.y), 1.0));

    float3 color = 0.25 * (
        source.SampleLevel(sampler, uv + texel * float2(-0.5, -0.5), 0.0).rgb +
        source.SampleLevel(sampler, uv + texel * float2( 0.5, -0.5), 0.0).rgb +
        source.SampleLevel(sampler, uv + texel * float2( 0.5,  0.5), 0.0).rgb +
        source.SampleLevel(sampler, uv + texel * float2(-0.5,  0.5), 0.0).rgb
    );
    color = min(max(color, float3(0.0)), float3(32.0));

    float brightness = max(color.r, max(color.g, color.b));
    float knee = max(g_Params.knee, 1e-4);
    float soft = clamp(brightness - g_Params.threshold + knee, 0.0, 2.0 * knee);
    soft = soft * soft / (4.0 * knee + 1e-4);
    float contribution = max(soft, brightness - g_Params.threshold) / max(brightness, 1e-4);
    contribution = max(contribution, 0.0);

    output[id.xy] = float4(color * contribution, 1.0);
}
