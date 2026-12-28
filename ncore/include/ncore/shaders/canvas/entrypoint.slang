// Design inspiration taken from https://github.com/shader-slang/slang/blob/master/examples/model-viewer

implementing canvas;

[[vk::binding(0, 1)]] ParameterBlock<Material> g_Material;
[[vk::push_constant]] ConstantBuffer<CanvasInstance> g_Instance;

[shader("vertex")]
Vertex2dOut vertexMain(Vertex2dIn v)
{
    float3 screenPos = mul(g_Instance.ModelMatrix, float3(v.Position, 1.0));

    CanvasGeometry g;
    g.WorldPos = screenPos.xy;
    g.UV = v.UV;
    g.Color = v.Color;

    g_Material.vertex(g);

    float4 projectedPos = mul(g_Instance.ViewProjMatrix, float4(g.WorldPos, 0.0, 1.0));

    Vertex2dOut o;
    o.Position = projectedPos;
    o.UV = g.UV;
    o.Color = g.Color;

    return o;
}

[shader("pixel")]
float4 pixelMain(Vertex2dOut v) : SV_Target
{
    CanvasGeometry g;
    g.WorldPos = v.Position.xy;
    g.UV = v.UV;
    g.Color = v.Color;

    return g_Material.fragment(g);
}
