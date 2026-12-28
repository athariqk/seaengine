// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: renderer.h

#pragma once

#include <ncore/graphics/gfx_interface.h>
#include <ncore/graphics/render_stats.h>
#include <ncore/object/object_info.h>
#include <ncore/services/render_device.h>
#include <ncore/structs/color.h>
#include <ncore/structs/rect.h>
#include <ncore/structs/rid.h>

namespace nc {

class NCAPI IRenderer : public Object {
    NCLASS( IRenderer, Object )

public:
    /**
     * @brief Describes the surface a renderer draws into.
     */
    struct RenderTarget {
        void* render_texture_view = nullptr; ///< Color render texture view.
        void* depth_stencil_view  = nullptr; ///< Optional depth.
        Rect2i rect;                         ///< Region of the target to draw into.
        bool clear        = false;           ///< Clear color/depth before drawing.
        Color clear_color = Color( 0, 0, 0, 255 );
    };

    /**
     * @brief Timing of the frame in flight.
     */
    struct FrameInfo {
        float time       = 0.0f; ///< elapsed time in seconds, accumulated across frames
        float delta_time = 0.0f; ///< time between the last two frames
    };

public:
    IRenderer( RenderDevice* p_device NC_LIFETIME_BOUND, RenderStats* p_stats NC_LIFETIME_BOUND );

    /**
     * @brief Can be used for per-frame clean-up.
     */
    virtual void end_frame() = 0;

    /**
     * @brief Release renderer - owned GPU / pool resources.
     */
    virtual void shutdown() = 0;

    /**
     * @brief Release a RID owned by this renderer.
     */
    virtual bool free( RID p_rid );

    /**
     * @brief Whether this renderer owns a RID.
     */
    virtual bool owns( RID p_rid ) const = 0;

protected:
    class NCAPI GpuTimerScope {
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
    RenderDevice* _device = nullptr;
    RenderStats* stats    = nullptr;
};

} // namespace nc
