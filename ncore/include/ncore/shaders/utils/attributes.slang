implementing utils;

// Material render-state attributes.
// Applied to structs implementing ISpatialMaterial or ICanvasMaterial.
// Read at compile time by ShaderCompiler reflection → MaterialShaderDesc.

[__AttributeUsage(_AttributeTargets.Struct)]
struct CullModeAttribute
{
    int mode; // 0=NONE, 1=FRONT, 2=BACK
};

[__AttributeUsage(_AttributeTargets.Struct)]
struct DepthTestAttribute
{
    int enabled;
};

[__AttributeUsage(_AttributeTargets.Struct)]
struct DepthWriteAttribute
{
    int enabled;
};

[__AttributeUsage(_AttributeTargets.Struct)]
struct BlendAttribute
{
    int preset; // 0=OPAQUE, 1=ALPHA_BLEND, 2=ALPHA_PREMULTIPLIED, 3=ADDITIVE
};

[__AttributeUsage(_AttributeTargets.Struct)]
struct ColorFormatAttribute
{
    int format; // gfx::TextureFormat value.
};

// Material uniform presentation attributes, applied to fields of a material struct.
// Read at compile time by the shader reflection (ShaderParamField) and used by the
// editor's inspector to pick the right widget.

[__AttributeUsage(_AttributeTargets.Var)]
struct ColorAttribute
{
};

[__AttributeUsage(_AttributeTargets.Var)]
struct RangeAttribute
{
    float min;
    float max;
};

[__AttributeUsage(_AttributeTargets.Var)]
struct HeaderAttribute
{
    constexpr String text;
};

