// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: post_process_renderer.h

#pragma once

#include <ncore/collection.h>
#include <ncore/graphics/renderer.h>
#include <ncore/memory.h>
#include <ncore/structs/color.h>
#include <ncore/structs/matrix.h>
#include <ncore/structs/vector.h>

#include "render_target.h"

struct PostProcessDesc {
    bool enabled                   = true;
    nc::RID fog_shader             = 0;
    nc::RID bloom_prefilter_shader = 0;
    nc::RID bloom_blur_shader      = 0;
    nc::RID tonemap_material       = 0;

    struct Fog {
        bool enabled       = true;
        float density      = 6.0e-5f;
        float falloff      = 5.0e-4f;
        float sky_exposure = 1.0f;
        nc::Vec3f ambient  = nc::Vec3f( 0.376262f, 0.485150f, 0.545724f ); // linear
        nc::Array<nc::Vec3f, 9> sky_sh{};
    } fog;

    struct Bloom {
        float threshold = 1.0f;
        float knee      = 0.5f;
        float radius    = 1.5f;
    } bloom;
};

class PostProcessRenderer : public nc::IRenderer {
    NCLASS( PostProcessRenderer, nc::IRenderer )

public:
    PostProcessRenderer( nc::RenderDevice* p_device, nc::RenderStats* p_stats ) : nc::IRenderer( p_device, p_stats ) {}

    /**
     * @brief Run post-processing (fog + bloom) on the spatial scene color.
     */
    bool render(
        const FrameInfo& p_frame_info, nc::RID p_scene_color, nc::RID p_scene_depth,
        const nc::RenderDevice::SceneData& p_scene_data, nc::Vec2i p_size, const PostProcessDesc& p_desc
    );

    /**
     * @brief Scene color after the fog pass (or p_scene_color when fog did not run).
     */
    nc::RID get_output_color( nc::RID p_scene_color ) const;

    nc::RID get_bloom_color() const;

    void end_frame() override;
    void shutdown() override;
    bool free( nc::RID p_rid ) override;
    bool owns( nc::RID p_rid ) const override;

private:
    struct alignas( 16 ) BloomPrefilterPushConstants {
        float threshold = 0.0f;
        float knee      = 0.0f;
        float pad0      = 0.0f;
        float pad1      = 0.0f;
    };

    struct alignas( 16 ) BloomBlurPushConstants {
        float direction_x = 0.0f;
        float direction_y = 0.0f;
        float radius      = 0.0f;
        float pad         = 0.0f;
    };

    struct alignas( 16 ) FogParamsGpu {
        nc::Vec4f camera_pos;
        nc::Vec4f params;
        nc::Vec4f ambient;
        nc::Vec4f proj;
        nc::Vec4f sky_sh[9];
    };

    bool ensure_targets( nc::Vec2i p_size );
    bool ensure_fog_buffer();
    bool dispatch(
        nc::RID p_shader, nc::Span<const nc::gfx::ResourceMappingEntry> p_resources, const void* p_push_constants,
        uint32_t p_push_constant_size, nc::Vec2i p_size, const char* p_pass_name
    );

private:
    GpuRenderTarget _fog_target;
    GpuRenderTarget _bloom_target_a;
    GpuRenderTarget _bloom_target_b;
    nc::RID _post_sampler      = 0;
    nc::RID _fog_params_buffer = 0;
    bool _fog_applied          = false;
};
