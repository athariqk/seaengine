// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: types.slang

implementing spatial;

// BRDF implementation that just returns black, used for unlit materials that don't need lighting.
public struct UnlitBRDF : IBRDF {
    float3 evaluate(float3 V, float3 L, float3 N)
    {
        return float3(0.0, 0.0, 0.0);
    }
}

public struct SpatialInstance
{
    float4x4 ModelMatrix; // the object's current transform.
    float4x4 NormalMatrix;
};

public interface ISpatialMaterial {
    void vertex(inout SpatialGeometry g);
    SurfaceOutput fragment(in SpatialGeometry g);

    associatedtype BRDF : IBRDF;
    BRDF prepare(SurfaceOutput s);
};

public struct Vertex3dIn
{
    float3 Position; // in local space.
    float3 Normal;
    float4 Tangent;
    float2 UV1 : TEXCOORD1;
    float2 UV2 : TEXCOORD2;
    float4 Color : TEXCOORD3;
};

public struct Vertex3dOut
{
    float4 Position : SV_Position; // in screen/clip space.
    float3 WorldPos;
    float3 Normal;
    float4 Color : TEXCOORD1;
    float2 UV : TEXCOORD2;
    float4 Custom : TEXCOORD3; // material varyings (see SpatialGeometry::Custom).
};
