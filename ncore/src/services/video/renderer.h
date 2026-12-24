// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: _renderer.h

#pragma once

#include <ncore/object/object_info.h>
#include <ncore/services/video/renderer/render_stats.h>
#include <ncore/structs/color.h>
#include <ncore/structs/rect.h>
#include <ncore/structs/rid.h>

#include "renderer/render_storage.h"

namespace nc {

class IRenderer : public Object {
    NCLASS( IRenderer, Object )

public:
    /**
     * @brief Describes the surface a _renderer draws into.
     */
    struct RenderTarget {
        /// Color render texture view.
        void* render_texture_view = nullptr;
        /// Optional depth.
        void* depth_stencil_view = nullptr;
        /// Region of the target to draw into.
        Rect2i rect;
        /// Clear color/depth before drawing.
        bool clear        = false;
        Color clear_color = Color( 0, 0, 0, 255 );
    };

    /**
     * @brief Timing of the frame in flight.
     */
    struct FrameInfo {
        float time       = 0.0f; // elapsed time in seconds, accumulated across frames
        float delta_time = 0.0f; // time between the last two frames
    };

public:
    IRenderer(
        GfxInterface* p_gfx_api NC_LIFETIME_BOUND, RenderStorage* p_storage NC_LIFETIME_BOUND,
        RenderStats* p_stats NC_LIFETIME_BOUND
    );

    /// Can be used for per-frame clean-up.
    virtual void end_frame() = 0;

    /// Release _renderer-owned GPU/pool resources.
    virtual void shutdown() = 0;

    /// Release a RID owned by this _renderer.
    virtual bool free( RID p_rid );

    /// Whether this _renderer owns a RID.
    virtual bool owns( RID p_rid ) const = 0;

protected:
    class GpuTimerScope {
    public:
        GpuTimerScope( IRenderer& p_rs NC_LIFETIME_BOUND, const char* p_name );
        ~GpuTimerScope();
        GpuTimerScope( const GpuTimerScope& )            = delete;
        GpuTimerScope& operator=( const GpuTimerScope& ) = delete;

    private:
        IRenderer& rs;
        uint32_t slot = 0;
        bool active   = false;
    };

protected:
    RenderStorage* storage = nullptr;
    GfxInterface* gfx_api  = nullptr;
    RenderStats* stats     = nullptr;
};

} // namespace nc
