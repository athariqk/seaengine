// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: post_renderer.h
//
// Drop into: ncore/src/services/video/renderer/post_renderer.h

#pragma once

#include <ncore/foundation/collection.h>
#include <ncore/structs/rid.h>
#include <ncore/structs/vector.h>

#include "../renderer.h"

namespace nc {

/**
 * @brief One fullscreen post-process effect.
 *
 * `material` must be a RenderType::POST material (SV_VertexID triangle, no VB).
 * `output` is the color RT this pass writes. RID 0 means "write to the final
 * target passed to render()".
 */
struct PostEffectDesc {
    RID material;
    RID output; // 0 → final target
};

/**
 * @brief Describes a post-process chain.
 *
 * Runs after a spatial (and optional canvas) view has produced scene_color
 * (and optional scene_depth). Each effect samples the previous color (bound
 * as the reflected parameter named by color_param) and writes its output.
 */
struct PostProcessDesc {
    RID scene_color;              // Required. HDR or LDR color from the scene view.
    RID scene_depth;              // Optional. Bound when depth_param is non-empty.
    RID final_target;             // 0 = primary swapchain (resolved by the caller).
    Vec2i size;                   // Target dimensions. Must be > 0.
    Span<const PostEffectDesc> effects;
    StringView color_param = "Color"; // Reflected texture name for the previous color.
    StringView depth_param = "Depth"; // Reflected texture name for scene depth (optional).
};

/**
 * @brief Fullscreen post-process renderer.
 *
 * Owns no persistent draw list. Each render() call executes the effects in
 * PostProcessDesc in order, drawing a 3-vertex fullscreen triangle per effect.
 * Does not bind a depth attachment.
 */
class PostProcessRenderer : public IRenderer {
    NCLASS( PostProcessRenderer, IRenderer )

public:
    PostProcessRenderer( GfxInterface* p_gfx_api, RenderStorage* p_storage, RenderStats* p_stats ) :
        IRenderer( p_gfx_api, p_storage, p_stats )
    {}

    /**
     * @brief Run the post-process chain into the described targets.
     *
     * The caller resolves final_target (and any intermediate effect.output)
     * into RTVs and passes them via `p_final_rtv` / `p_output_rtvs`.
     * `p_output_rtvs` must have one entry per effect; a null entry means
     * "use p_final_rtv".
     */
    void render(
        const PostProcessDesc& p_desc, const FrameInfo& p_frame_info, void* p_final_rtv,
        Span<void*> p_output_rtvs
    );

    void end_frame() override;
    void shutdown() override;
    bool free( RID p_rid ) override;
    bool owns( RID p_rid ) const override;

    /// Optional default tonemap material used when effects is empty.
    void set_default_tonemap( RID p_material );
    RID get_default_tonemap() const;

private:
    RID default_tonemap;
};

} // namespace nc
