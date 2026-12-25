// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: post_renderer.h
//
// Drop into: ncore/src/services/video/renderer/post_renderer.h

#pragma once

#include <ncore/services/video/renderer/post_process.h>

#include "../renderer.h"

namespace nc {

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
