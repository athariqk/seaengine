// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: compositor.h

#pragma once

#include <ncore/collection.h>
#include <ncore/graphics/gfx_interface.h>
#include <ncore/graphics/render_stats.h>
#include <ncore/services/render_device.h>
#include <ncore/structs/color.h>
#include <ncore/structs/rect.h>
#include <ncore/structs/rid.h>

#include "canvas_renderer.h"
#include "post_process_renderer.h"
#include "spatial_renderer.h"

class Compositor {
public:
    Compositor( nc::RenderDevice& p_device );
    ~Compositor();

    nc::RID swapchain_create(
        void* p_whnd, nc::Vec2i p_size,
        nc::gfx::TextureFormat p_color_format = nc::gfx::TextureFormat::RGBA8_UNORM_SRGB,
        nc::gfx::TextureFormat p_depth_format = nc::gfx::TextureFormat::D32_FLOAT
    );
    nc::RID swapchain_get_primary() const;
    nc::Vec2i swapchain_get_size( nc::RID p_swapchain );
    void swapchain_set_size( nc::RID p_swapchain, nc::Vec2i p_size );
    void swapchain_destroy( nc::RID p_swapchain );

    /**
     * @brief Prepare a new frame. Must be called once before render_view().
     */
    void prepare_frame( float p_delta_time );

    void set_post_process( const PostProcessDesc& p_desc );
    const PostProcessDesc& get_post_process() const NC_LIFETIME_BOUND
    {
        return _post_process;
    }

    struct RenderViewDesc {
        nc::Rect2i rectangle;
        nc::Color clear_color = nc::Color( 0, 0, 0, 255 );
        bool clear            = true;
        nc::RID camera;
        bool draw_canvas = true;
    };

    /**
     * @brief Compose one view onto the primary swapchain.
     */
    void render_view( const RenderViewDesc& p_desc );

    /**
     * @brief Present and end the frame. Must be called after all render_view() calls.
     */
    void present();

    bool owns( nc::RID p_rid );
    bool free( nc::RID p_rid );

    uint32_t get_device_revision() const;
    nc::RenderStats get_stats() const;

    SpatialRenderer& spatial() NC_LIFETIME_BOUND
    {
        return _spatial;
    }
    CanvasRenderer& canvas() NC_LIFETIME_BOUND
    {
        return _canvas;
    }

public:
    struct RenderSettings {
        NC_PROPERTY() bool vsync = true;
    };

    const RenderSettings& get_settings() const NC_LIFETIME_BOUND
    {
        return _settings;
    }

private:
    RenderSettings _settings;
    nc::RenderDevice& _device;
    nc::GfxInterface* _gfx_api = nullptr;
    nc::RenderStats _stats;
    SpatialRenderer _spatial;
    PostProcessRenderer _post;
    CanvasRenderer _canvas;

    float _time    = 0.0f;
    float _last_dt = 0.0f;
    nc::HashSet<nc::RID> _swapchains;
    nc::RID _primary_swapchain;
    PostProcessDesc _post_process;
    bool _warned_post_fallback = false;
};
