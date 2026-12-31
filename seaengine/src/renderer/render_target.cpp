// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: render_target.cpp

#include "render_target.h"

#include <ncore/graphics/gfx_interface.h>
#include <ncore/services/render_device.h>

GpuRenderTarget::~GpuRenderTarget()
{
    destroy();
}

bool GpuRenderTarget::create(
    nc::RenderDevice& p_device, nc::Vec2i p_size, nc::gfx::TextureFormat p_color_format,
    nc::gfx::TextureFormat p_depth_format, nc::gfx::ResourceBindFlags p_color_bind_flags
)
{
    destroy();

    if (p_size.x <= 0 || p_size.y <= 0)
        return false;
    if (p_color_format == nc::gfx::TextureFormat::UNKNOWN && p_depth_format == nc::gfx::TextureFormat::UNKNOWN)
        return false;

    _device          = &p_device;
    _size            = p_size;
    _color_format    = p_color_format;
    _depth_format    = p_depth_format;
    _color_bind_flags = p_color_bind_flags;

    if (_color_format != nc::gfx::TextureFormat::UNKNOWN)
        _color_texture = create_texture( _size, _color_format, false );
    if (_depth_format != nc::gfx::TextureFormat::UNKNOWN)
        _depth_texture = create_texture( _size, _depth_format, true );
    return is_valid();
}

bool GpuRenderTarget::resize( nc::Vec2i p_size )
{
    if (!_device || p_size.x <= 0 || p_size.y <= 0)
        return false;
    if (_size == p_size)
        return true;

    auto* gfx = _device->get_graphics_api();
    if (_color_texture) {
        gfx->free( _color_texture );
        _color_texture = nc::RID::INVALID;
    }
    if (_depth_texture) {
        gfx->free( _depth_texture );
        _depth_texture = nc::RID::INVALID;
    }

    _size = p_size;
    if (_color_format != nc::gfx::TextureFormat::UNKNOWN)
        _color_texture = create_texture( _size, _color_format, false );
    if (_depth_format != nc::gfx::TextureFormat::UNKNOWN)
        _depth_texture = create_texture( _size, _depth_format, true );
    return is_valid();
}

void GpuRenderTarget::destroy()
{
    if (_device) {
        auto* gfx = _device->get_graphics_api();
        if (_color_texture)
            gfx->free( _color_texture );
        if (_depth_texture)
            gfx->free( _depth_texture );
    }
    _color_texture = nc::RID::INVALID;
    _depth_texture = nc::RID::INVALID;
    _device        = nullptr;
    _size          = {};
}

bool GpuRenderTarget::is_valid() const
{
    return _color_texture.is_valid() || _depth_texture.is_valid();
}

nc::Vec2i GpuRenderTarget::get_size() const
{
    return _size;
}

nc::RID GpuRenderTarget::get_color() const
{
    return _color_texture;
}

nc::RID GpuRenderTarget::get_depth() const
{
    return _depth_texture;
}

nc::gfx::TextureFormat GpuRenderTarget::get_color_format() const
{
    return _color_format;
}

void* GpuRenderTarget::get_color_rtv() const
{
    if (!_device || !_color_texture)
        return nullptr;
    return _device->get_graphics_api()->texture_view_get( _color_texture, nc::gfx::TextureViewType::RENDER_TARGET );
}

void* GpuRenderTarget::get_depth_dsv() const
{
    if (!_device || !_depth_texture)
        return nullptr;
    return _device->get_graphics_api()->texture_view_get( _depth_texture, nc::gfx::TextureViewType::DEPTH_STENCIL );
}

nc::RID GpuRenderTarget::create_texture( nc::Vec2i p_size, nc::gfx::TextureFormat p_format, bool p_depth ) const
{
    nc::gfx::TextureDesc desc{};
    desc.debug_name = p_depth ? "RenderTargetDepth" : "RenderTargetColor";
    desc.format     = p_format;
    desc.dimension  = nc::gfx::ResourceDimension::DIM_2D;
    desc.usage      = nc::gfx::ResourceUsage::DEFAULT;
    desc.bind_mask  = p_depth ? ( nc::gfx::ResourceBindFlags::DEPTH_STENCIL | nc::gfx::ResourceBindFlags::SHADER_RESOURCE )
                              : _color_bind_flags;
    desc.width      = p_size.x;
    desc.height     = p_size.y;
    return _device->get_graphics_api()->texture_create( desc );
}
