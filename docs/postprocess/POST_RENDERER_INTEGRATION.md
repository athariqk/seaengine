# Integrating PostProcessRenderer

New files (drop into `ncore/src/services/video/renderer/`):

- `post_renderer.h`
- `post_renderer.cpp`

## 1. RenderService::Impl

```cpp
#include "renderer/post_renderer.h"

struct RenderService::Impl {
    RenderStats stats;
    RenderStorage storage;
    SpatialRenderer spatial_rd;
    CanvasRenderer canvas_rd;
    PostProcessRenderer post_rd;   // NEW
    float time    = 0.0f;
    float last_dt = 0.0f;

    Impl( GfxInterface* p_api ) :
        storage( p_api ),
        spatial_rd( p_api, &storage, &stats ),
        canvas_rd( p_api, &storage, &stats ),
        post_rd( p_api, &storage, &stats )
    {}
};
```

In `shutdown()`:

```cpp
pImpl->spatial_rd.shutdown();
pImpl->canvas_rd.shutdown();
pImpl->post_rd.shutdown();
pImpl->storage.shutdown();
```

In `present()`:

```cpp
pImpl->spatial_rd.end_frame();
pImpl->canvas_rd.end_frame();
pImpl->post_rd.end_frame();
```

`owns()` / `free()` do not need changes (the renderer owns no RIDs).

## 2. RenderService::render_post

Add to `render_service.h` (include the header or forward the desc):

```cpp
void render_post( const PostProcessDesc& p_desc );
```

Implementation sketch in `render_service.cpp`:

```cpp
void RenderService::render_post( const PostProcessDesc& p_desc )
{
    NC_ZONE_NAMED( "RenderService::render_post" )

    if (!p_desc.scene_color)
        return;

    // Resolve final RTV
    void* final_rtv = nullptr;
    if (!p_desc.final_target) {
        auto primary = swapchain_get_primary();
        if (!primary)
            return;
        final_rtv = gfx_api->swapchain_get_view( primary, gfx::TextureViewType::RENDER_TARGET );
    } else if (gfx_api->owns( p_desc.final_target )) {
        final_rtv = gfx_api->texture_view_get( p_desc.final_target, gfx::TextureViewType::RENDER_TARGET );
    }
    if (!final_rtv)
        return;

    // Resolve per-effect output RTVs (null = final)
    DynamicArray<void*> output_rtvs;
    output_rtvs.resize( p_desc.effects.size() );
    for (size_t i = 0; i < p_desc.effects.size(); ++i) {
        RID out = p_desc.effects[i].output;
        if (!out)
            output_rtvs[i] = nullptr; // renderer substitutes final_rtv
        else if (gfx_api->owns( out ))
            output_rtvs[i] = gfx_api->texture_view_get( out, gfx::TextureViewType::RENDER_TARGET );
    }

    IRenderer::FrameInfo frame{ .time = pImpl->time, .delta_time = pImpl->last_dt };
    pImpl->post_rd.render( p_desc, frame, final_rtv, output_rtvs );
}
```

## 3. Typical SeaEngine frame

```cpp
rs->prepare_frame( dt );

// Scene into HDR
rs->render_view({
    .color_texture = hdr_color,    // RGBA16F
    .depth_texture = scene_depth,  // D32_FLOAT
    .rectangle     = {0, 0, w, h},
    .camera        = cam,
    .draw_canvas   = false,
    .clear         = true,
});

// Post: underwater (optional) then tonemap → swapchain
PostEffectDesc effects[] = {
    { .material = underwater_mat, .output = intermediate_or_0 },
    { .material = tonemap_mat,    .output = RID() }, // final
};
rs->render_post({
    .scene_color  = hdr_color,
    .scene_depth  = scene_depth,
    .final_target = RID(), // swapchain
    .size         = {w, h},
    .effects      = effects,
});

rs->present();
```

## 4. Notes

- Materials must be `RenderType::POST` with an empty vertex layout and `depth_format = UNKNOWN` so the flat PSO matches a null DSV.
- The renderer re-binds the `"Color"` (and optional `"Depth"`) texture every effect, so the chain is correct even if you reuse materials.
- Empty `effects` + a default tonemap set via `post_rd.set_default_tonemap()` still runs one pass.
- No draw list is retained; `end_frame` is a no-op.
