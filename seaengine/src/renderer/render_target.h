// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: render_target.h

#pragma once

#include <ncore/graphics/gfx_types.h>
#include <ncore/structs/rid.h>
#include <ncore/structs/vector.h>

namespace nc {
class RenderDevice;
}

class GpuRenderTarget {
public:
    GpuRenderTarget() = default;
    ~GpuRenderTarget();

    GpuRenderTarget( const GpuRenderTarget& )            = delete;
    GpuRenderTarget& operator=( const GpuRenderTarget& ) = delete;

    bool create(
        nc::RenderDevice& p_device, nc::Vec2i p_size, nc::gfx::TextureFormat p_color_format,
        nc::gfx::TextureFormat p_depth_format = nc::gfx::TextureFormat::UNKNOWN,
        nc::gfx::ResourceBindFlags p_color_bind_flags =
            nc::gfx::ResourceBindFlags::RENDER_TARGET | nc::gfx::ResourceBindFlags::SHADER_RESOURCE
    );
    bool resize( nc::Vec2i p_size );
    void destroy();

    bool is_valid() const;
    nc::Vec2i get_size() const;
    nc::RID get_color() const;
    nc::RID get_depth() const;
    nc::gfx::TextureFormat get_color_format() const;
    void* get_color_rtv() const;
    void* get_depth_dsv() const;

private:
    nc::RID create_texture( nc::Vec2i p_size, nc::gfx::TextureFormat p_format, bool p_depth ) const;

private:
    nc::RenderDevice* _device = nullptr;
    nc::RID _color_texture;
    nc::RID _depth_texture;
    nc::Vec2i _size;
    nc::gfx::TextureFormat _color_format = nc::gfx::TextureFormat::UNKNOWN;
    nc::gfx::TextureFormat _depth_format = nc::gfx::TextureFormat::UNKNOWN;
    nc::gfx::ResourceBindFlags _color_bind_flags =
        nc::gfx::ResourceBindFlags::RENDER_TARGET | nc::gfx::ResourceBindFlags::SHADER_RESOURCE;
};
