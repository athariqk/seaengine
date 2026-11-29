implementing canvas;

public struct CanvasInstance
{
    // 2D ortho projection, updated once per canvas pass.
    float4x4 ViewProjMatrix;
    float3x3 ModelMatrix;
};

public interface ICanvasMaterial {
    void vertex(inout CanvasGeometry g);
    float4 fragment(in CanvasGeometry g);
};

public struct Vertex2dIn
{
    float2 Position;
    float2 UV : TEXCOORD1;
    float4 Color : TEXCOORD2;
};

public struct Vertex2dOut
{
    float4 Position : SV_Position;
    float2 UV : TEXCOORD1;
    float4 Color : TEXCOORD2;
};
