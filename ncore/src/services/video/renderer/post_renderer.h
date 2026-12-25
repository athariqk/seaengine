// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: post_renderer.h

#pragma once

#include <ncore/services/video/renderer/post_process.h>

#include "../renderer.h"

namespace nc {

/**
 * @brief Fullscreen post-process renderer.
 *
 * Owns the ordered effect chain. Each render() call executes that chain,
 * drawing a 3-vertex fullscreen triangle per effect. Does not bind a depth
 * attachment.
 *
 * Materials and output textures are owned by RenderStorage / the caller;
 * this renderer owns only the list of PostEffectDesc.
 */
class PostProcessRenderer : public IRenderer {
    NCLASS( PostProcessRenderer, IRenderer )

public:
    PostProcessRenderer( GfxInterface* p_gfx_api, RenderStorage* p_storage, RenderStats* p_stats ) :
        IRenderer( p_gfx_api, p_storage, p_stats )
    {}

    /// Replace the entire effect chain.
    void set_effects( Span<const PostEffectDesc> p_effects );
    /// Append one effect.
    void add_effect( const PostEffectDesc& p_effect );
    /// Remove all effects.
    void clear_effects();
    /// Current chain (owned).
    Span<const PostEffectDesc> get_effects() const;

    /**
     * @brief Run the owned effect chain.
     *
     * `p_output_rtvs` must have one entry per owned effect; a null entry means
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

private:
    DynamicArray<PostEffectDesc> effects;
};

} // namespace nc
