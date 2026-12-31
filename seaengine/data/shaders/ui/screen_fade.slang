// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: screen_fade.slang

import canvas;

[CullMode(0), DepthTest(0), DepthWrite(0), Blend(2)]
public struct ScreenFadeMaterial : ICanvasMaterial {
    uniform float fade;
    [Color] uniform float4 color;

    void vertex(inout CanvasGeometry g) {}

    float4 fragment(in CanvasGeometry g) {
        float a = saturate(fade);
        return float4(color.rgb * a, a);
    }
};
