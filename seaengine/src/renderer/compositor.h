// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: compositor.h

#pragma once

#include <memory>

#include <ncore/collection.h>
#include <ncore/graphics/gfx_interface.h>
#include <ncore/graphics/render_stats.h>
#include <ncore/services/render_device.h>
#include <ncore/structs/color.h>
#include <ncore/structs/rid.h>
#include <ncore/structs/vector.h>

#include "canvas_renderer.h"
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
    /**
     * @brief Return the primary swapchain RID. Invalid RID if none exists.
     */
    nc::RID swapchain_get_primary() const;
    nc::Vec2i swapchain_get_size( nc::RID p_swapchain );
    void swapchain_set_size( nc::RID p_swapchain, nc::Vec2i p_size );
    void swapchain_destroy( nc::RID swapchain );

    /**
     * @brief Create a new renderable texture, sampleable by shaders.
     * @return render_texture RID.
     */
    nc::RID
    texture_render_create( nc::Vec2i size, nc::gfx::TextureFormat format = nc::gfx::TextureFormat::RGBA8_UNORM );

    /**
     * @brief Copy data from source texture into destination texture.
     * @param p_src Source texture to copy from.
     * @param p_dest Destination texture, or the primary swapchain if none is set (RID=0).
     */
    void texture_blit( nc::RID p_src, nc::RID p_dest = 0 );

    /**
     * @brief Prepare a new frame. Must be called once before render_view().
     */
    void prepare_frame( float p_delta_time );

    /**
     * @brief Describes one composited view.
     */
    struct RenderViewDesc {
        nc::RID color_texture; // Target color render_texture RID. Uses the primary swapchain if unset.
        nc::RID depth_texture; // Target depth render_texture RID. Ignored for the primary swapchain.
        nc::Rect2i rectangle;  // Target render dimensions. Zero size falls back to the target size.
        nc::Color clear_color = nc::Color( 0, 0, 0, 255 );
        bool clear            = true;
        nc::RID camera;          // A spatial camera. Invalid RID skips the spatial pass.
        bool draw_canvas = true; // Draw the queued canvas items after the spatial pass.
    };

    /**
     * @brief Compose one view into the described target.
     *
     * Resolves the target once, then invokes the spatial renderer (if a camera is
     * given) followed by the canvas renderer (if draw_canvas is set).
     */
    void render_view( const RenderViewDesc& p_desc );

    /**
     * @brief Present and end the frame. Must be called after all render_view() calls.
     */
    void present();

    bool owns( nc::RID p_rid );
    /**
     * @brief Free any previously allocated RIDs from methods
     * in this class that return RID.
     * @return True if is owned and succesfully freed.
     */
    bool free( nc::RID p_rid );

    /**
     * @brief Monotonic counter of the graphics device generation.
     *
     * Resources compare the value they prepared against to decide whether their
     * handles are still valid on the current device.
     */
    uint32_t get_device_revision() const;

    /**
     * @brief Return the render statistics result for one frame.
     */
    nc::RenderStats get_stats() const;

    SpatialRenderer& spatial() NC_LIFETIME_BOUND
    {
        return _spatial_rd;
    }
    CanvasRenderer& canvas() NC_LIFETIME_BOUND
    {
        return _canvas_rd;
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
    SpatialRenderer _spatial_rd;
    CanvasRenderer _canvas_rd;
    float _time    = 0.0f;
    float _last_dt = 0.0f;
    nc::HashSet<nc::RID> _swapchains;
    nc::RID _primary_swapchain;
};
