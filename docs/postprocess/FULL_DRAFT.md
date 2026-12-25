# NCORE / SeaEngine — Post-process pipeline draft

Full draft that factors in:

- Minimal HDR scene target (`RGBA16F`)
- `PostProcessRenderer` (`IRenderer` subclass)
- Screen-space underwater with correct half-submerged waterline
- Lessons from Godot’s Environment + CompositorEffect model
- Current SeaEngine master (clipmap water, existing absorption/fog uniforms, spatial shader still tonemapping)

---

## 1. Goals

1. Scene writes **linear radiance** into an HDR color target.
2. A dedicated post renderer runs a short chain of fullscreen effects after the spatial view.
3. Tonemap is the last step (ACES), matching the existing TODO in `spatial/entrypoint.slang`.
4. Underwater is a single screen-space effect that:
   - Works when the camera is fully above, fully below, or half-submerged.
   - Produces a natural waterline without splitting the scene or clipping the clipmap.
5. Stay minimal: no bloom, no multi-camera reflections, no full Environment resource yet.

---

## 2. Frame order

```text
prepare_frame(dt)

// Spatial (and optional canvas) into HDR
render_view({
    .color_texture = hdr_color,    // RGBA16F
    .depth_texture = scene_depth,  // D32_FLOAT
    .rectangle     = {0, 0, w, h},
    .camera        = cam,
    .draw_canvas   = false,        // UI after post is sharper
    .clear         = true,
})

// Post chain
render_post({
    .scene_color  = hdr_color,
    .scene_depth  = scene_depth,
    .final_target = 0,             // swapchain (or editor viewport RT)
    .size         = {w, h},
    .effects      = { underwater, tonemap },
})

present()
```

Caller (SeaEngine / editor viewport) owns and resizes `hdr_color` and `scene_depth`.

---

## 3. Engine changes (minimal set)

### 3.1 Material PSO format

`get_pso_key` currently hardcodes `RGBA8_UNORM_SRGB` + `D32_FLOAT`.

Add to `MaterialStateDesc`:

```cpp
NC_PROPERTY() gfx::TextureFormat color_format = gfx::TextureFormat::RGBA8_UNORM_SRGB;
NC_PROPERTY() gfx::TextureFormat depth_format = gfx::TextureFormat::D32_FLOAT;
```

Encode both into the PSO key. For post materials set `depth_format = UNKNOWN` (no DSV).

### 3.2 RenderType::POST

```cpp
enum class RenderType : uint8_t { SPATIAL, CANVAS, POST };
```

`POST` uses an empty vertex layout (SV_VertexID only).

### 3.3 PostProcessRenderer

Already drafted (`post_renderer.h` / `.cpp`).

- Inherits `IRenderer`.
- Owns no RIDs and no draw list.
- `render()` walks `PostEffectDesc`s, binds previous color (+ optional depth), binds null-depth RT, `material_bind(..., false)`, `draw(3)`.

Wire into `RenderService::Impl` next to `spatial_rd` / `canvas_rd` and expose `RenderService::render_post`.

### 3.4 Spatial shader

Remove the forced ACES in `spatial/entrypoint.slang` so the HDR target receives linear values:

```slang
float3 lit = g_LightEnv.illuminate(o, brdf, V) + o.Emission;
return float4(lit * o.Alpha, o.Alpha);
```

Keep ACES only in the tonemap post shader.

---

## 4. Post effect chain (SeaEngine)

| Order | Effect       | Input          | Output              | Notes                                      |
|-------|--------------|----------------|---------------------|--------------------------------------------|
| 1     | Underwater   | HDR color + depth | intermediate HDR (or final if alone) | Screen-space waterline + absorption |
| 2     | Tonemap      | previous color | swapchain / LDR RT  | ACES + exposure, `RGBA8_UNORM_SRGB`        |

Empty effects list falls back to the default tonemap material if one is set on the renderer.

---

## 5. Underwater effect (minimal, half-submerged correct)

### Why screen-space

- Camera can be above, at, or below the surface in the same frame.
- The waterline appears where view rays cross the plane; no special case needed.
- Works with the existing infinite-ish clipmap (no mesh clipping).
- Uses uniforms the water material already has (`absorption`, fog color).

### Algorithm (per pixel)

1. Reconstruct world position from depth + inverse view-proj (or camera pos + ray).
2. Compute underwater distance along the ray against the water plane (`y = 0` for now):

   - Camera above, hit below → distance from surface to hit.
   - Camera below, hit above → distance from camera to surface.
   - Camera below, hit below → full ray length.
   - Otherwise → 0.

3. Apply Beer-Lambert in linear space:

\[
C' = C \cdot e^{-\sigma \cdot d} + C_{\text{fog}} \cdot (1 - e^{-\sigma \cdot d})
\]

where \(\sigma\) is the per-channel absorption and \(d\) is the underwater distance.

### Shader sketch (`underwater.slang`)

```slang
module post_underwater;

struct UnderwaterParams {
    float3 absorption;      // 1/m, per channel
    float  water_level;     // usually 0
    float3 fog_color;
    float  _pad;
    float4x4 inv_view_proj;
    float3 camera_pos;
    float  _pad2;
};

[[vk::binding(0, 1)]] ConstantBuffer<UnderwaterParams> g_Params;
[[vk::binding(1, 1)]] Texture2D g_Color;
[[vk::binding(2, 1)]] Texture2D g_Depth;
[[vk::binding(3, 1)]] SamplerState g_Sampler;

// SV_VertexID fullscreen triangle (same as tonemap)
// ...

[shader("pixel")]
float4 pixelMain(VsOut v) : SV_Target
{
    float depth = g_Depth.SampleLevel(g_Sampler, v.UV, 0).r;
    float3 world = reconstruct_world(v.UV, depth, g_Params.inv_view_proj);
    float d = underwater_distance(g_Params.camera_pos, world, g_Params.water_level);

    float3 col = g_Color.SampleLevel(g_Sampler, v.UV, 0).rgb;
    if (d > 0.0) {
        float3 atten = exp(-g_Params.absorption * d);
        col = col * atten + g_Params.fog_color * (1.0 - atten);
    }
    return float4(col, 1.0);
}
```

### Half-submerged

No extra logic. Rays that stay above the plane get \(d = 0\); rays that cross it get the correct partial distance. The waterline falls out of the per-pixel test.

### Optional cheap surface improvement

In the existing `water.slang` fragment, when `get_camera_position().y < 0`, darken or fog the underside a bit using the same absorption/fog uniforms. This only improves the look when looking up from below; the post pass still does the bulk of the effect.

---

## 6. Tonemap effect

Reuse the existing `tonemap.slang` scaffold:

- SV_VertexID triangle
- Samples previous color
- ACES (Narkowicz) + exposure
- Writes to the final target (`RGBA8_UNORM_SRGB`)

Material state:

- `color_format = RGBA8_UNORM_SRGB`
- `depth_format = UNKNOWN`
- opaque, no depth test

---

## 7. Godot comparison (what we take, what we skip)

| Godot | NCORE draft |
|-------|-------------|
| `Environment` holds built-in effects (tonemap, glow, fog, DOF…) | No Environment resource yet. Chain is an explicit `Span<PostEffectDesc>` per frame. |
| `CompositorEffect` inserts callbacks at fixed stages (`POST_TRANSPARENT`, etc.) | Single post stage after the full spatial view. Effects are materials, not callbacks. |
| Callback runs on render thread with access to color/depth | `PostProcessRenderer::render` is called from `render_post` on the graphics queue; materials sample color + depth. |
| Built-in tonemap/glow after custom effects | Tonemap is the last effect in the chain (user-controlled order). |

This is intentionally simpler and more data-oriented. A later “Environment-like” object can just store the effect list and materials if the chain becomes stable.

---

## 8. SeaEngine integration sketch

```cpp
// On resize
if (size != hdr_size) {
    if (hdr_color)   rs->free(hdr_color);
    if (scene_depth) rs->free(scene_depth);
    if (uw_intermediate) rs->free(uw_intermediate);
    hdr_size = size;
    hdr_color = rs->texture_render_create(size, gfx::TextureFormat::RGBA16F);
    scene_depth = rs->texture_render_create(size, gfx::TextureFormat::D32_FLOAT);
    uw_intermediate = rs->texture_render_create(size, gfx::TextureFormat::RGBA16F);
}

// Frame
rs->prepare_frame(dt);

rs->render_view({
    .color_texture = hdr_color,
    .depth_texture = scene_depth,
    .rectangle = {0, 0, size.x, size.y},
    .camera = camera_rid,
    .draw_canvas = false,
    .clear = true,
});

// Update underwater params (camera pos, inv view-proj, absorption)
rs->material_set_data(underwater_mat, 0, &uw_params, sizeof(uw_params));

PostEffectDesc effects[] = {
    { .material = underwater_mat, .output = uw_intermediate },
    { .material = tonemap_mat,    .output = RID() }, // final / swapchain
};
rs->render_post({
    .scene_color = hdr_color,
    .scene_depth = scene_depth,
    .final_target = RID(),
    .size = size,
    .effects = effects,
});

rs->present();
```

Spatial materials used in the HDR view must be created with `color_format = RGBA16F`.

---

## 9. First PR scope

1. `MaterialStateDesc` color/depth formats + `get_pso_key` uses them.
2. `RenderType::POST` + empty vertex layout.
3. `PostProcessRenderer` + `RenderService::render_post`.
4. HDR scene RT + remove ACES from spatial shader.
5. `tonemap.slang` + one tonemap material.
6. `underwater.slang` + one underwater material (plane y = 0).
7. SeaEngine frame loop wires the chain and resizes the RTs.

**Out of scope for the first PR**

- Bloom, FXAA, color grade LUT
- Per-pixel wave height for the waterline
- Caustics, god rays, Snell’s window
- Full Environment resource
- Editor multi-view sharing of HDR targets

---

## 10. Files

| File | Location |
|------|----------|
| `post_renderer.h` / `.cpp` | `ncore/src/services/video/renderer/` |
| `tonemap.slang` | `ncore/include/shaders/post/` or SeaEngine data |
| `underwater.slang` | SeaEngine `data/shaders/materials/` (or post/) |
| Integration notes | already in `artifacts/postprocess/` |

This draft is the complete minimal path from the current master branch to HDR + post + realistic half-submerged underwater.
