// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: bloom_blur.slang

import common;

struct BloomBlurParams {
    float2 direction;
    float radius;
    float pad;
};

Texture2D source;
SamplerState sampler;
RWTexture2D<float4> output;
[[vk::push_constant]] ConstantBuffer<BloomBlurParams> g_Params;

[shader("compute")]
[numthreads(8, 8, 1)]
void CSMain(uint3 id : SV_DispatchThreadID) {
    uint2 dims = max(uint2(get_render_width(), get_render_height()) / 2u, uint2(1, 1));
    if (id.x >= dims.x || id.y >= dims.y)
        return;

    float2 uv = (float2(id.xy) + 0.5) / float2(dims);
    float2 texel = 1.0 / float2(dims);
    // The 1.3846/3.2308 tap offsets combined with the weights below are an
    // optimized 9-tap Gaussian for 1-texel spacing. Scaling those offsets by
    // an arbitrary radius skips texels between taps, producing a lattice of
    // ghost copies (visible as a plaid bloom pattern). Keep the offsets at
    // one texel and widen the glow by running multiple H/V iterations.
    float2 step_uv = g_Params.direction * texel;

    float3 color = source.SampleLevel(sampler, uv, 0.0).rgb * 0.2270270270;
    color += source.SampleLevel(sampler, uv + step_uv * 1.3846153846, 0.0).rgb * 0.3162162162;
    color += source.SampleLevel(sampler, uv - step_uv * 1.3846153846, 0.0).rgb * 0.3162162162;
    color += source.SampleLevel(sampler, uv + step_uv * 3.2307692308, 0.0).rgb * 0.0702702703;
    color += source.SampleLevel(sampler, uv - step_uv * 3.2307692308, 0.0).rgb * 0.0702702703;

    output[id.xy] = float4(color, 1.0);
}
