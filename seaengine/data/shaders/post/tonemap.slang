// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: tonemap.slang

import canvas;

float3 aces_tonemap(float3 x) {
    x = max(x, float3(0.0));
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

[ColorFormat(2), CullMode(0), DepthTest(0), DepthWrite(0), Blend(0)]
public struct TonemapMaterial : ICanvasMaterial {
    Texture2D scene_color;
    Texture2D bloom_texture;
    SamplerState sampler;

    uniform float exposure;
    uniform float bloom_intensity;

    void vertex(inout CanvasGeometry g) {}

    float4 fragment(in CanvasGeometry g) {
        float3 scene = max(scene_color.SampleLevel(sampler, g.UV, 0.0).rgb, float3(0.0));
        float3 bloom = max(bloom_texture.SampleLevel(sampler, g.UV, 0.0).rgb, float3(0.0));
        float3 hdr = (scene + bloom * max(bloom_intensity, 0.0)) * max(exposure, 0.0);
        return float4(aces_tonemap(hdr), 1.0);
    }
};
