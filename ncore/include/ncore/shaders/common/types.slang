// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: types.slang

implementing common;

public struct SpatialGeometry {
    public float3 WorldPos;
    public float3 Normal;
    public float2 UV;
    public float2 UV2;
    public float4 Color;
    // Generic per-vertex varying interpolated to the fragment stage. A material's
    // vertex() can write here and its fragment()/prepare() can read it back.
    public float4 Custom;
    // Fragment screen-space UV in [0,1], filled in the pixel stage (not the vertex stage).
    public float2 ScreenUV;
    // +1 on front-facing pixels, -1 on back-facing pixels (filled in the pixel stage).
    public float FrontFacing;
}

public struct SurfaceOutput
{
    public float3 Albedo;
    public float3 Emission;
    public float Metallic;
    public float Roughness;
    public float Alpha;
    // When true, the material returns already-premultiplied radiance and the
    // entry point writes it without multiplying by Alpha (use with a
    // premultiplied blend state). Otherwise the entry point premultiplies.
    public bool Premultiplied;
    public SpatialGeometry Vertex;
};

public struct CanvasGeometry {
    public float2 WorldPos;
    public float2 UV;
    public float4 Color;
}
