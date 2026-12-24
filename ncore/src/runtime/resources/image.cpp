// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: image.cpp

#include <ncore/runtime/resources/image.h>
#include <ncore/services/servicedb.h>
#include <ncore/services/video/render_service.h>

#include "service_helpers.h"

namespace nc {

Image::Image( int w, int h, const void* p_rgba_pixels ) : width( w ), height( h )
{
    set_data( p_rgba_pixels );
}

size_t Image::get_size_bytes() const
{
    return pixels.size();
}

uint32_t Image::get_width() const
{
    return width;
}

uint32_t Image::get_height() const
{
    return height;
}

Span<const std::byte> Image::get_pixels() const
{
    return pixels;
}

void* Image::get_raw()
{
    return pixels.data();
}

void Image::set_dimension( int w, int h )
{
    width  = w;
    height = h;
}

void Image::set_data( const void* p_rgba_pixels )
{
    NC_ASSERT( width > 0 && height > 0 );
    set_pixel_bytes( p_rgba_pixels, static_cast<size_t>( width ) * static_cast<size_t>( height ) * 4 );
}

void Image::set_pixel_bytes( const void* p_pixels, size_t p_byte_size )
{
    const auto* bytes = static_cast<const std::byte*>( p_pixels );
    if (!bytes || p_byte_size == 0) {
        pixels.clear();
        return;
    }
    pixels.assign( bytes, bytes + p_byte_size );
}

// -----------------------------------------------------------------------

Texture2d::~Texture2d()
{
    release();
}

uint32_t Texture2d::get_mip_count() const
{
    return _mip_count;
}

RID Texture2d::install( AppContext& p_app_ctx )
{
    if (is_installed_alive( _renderer, _installed_rid, _service_revision ))
        return _installed_rid;

    RenderService* renderer_now = p_app_ctx.services.resolve<RenderService>();
    if (!renderer_now || width <= 0 || height <= 0 || pixels.empty())
        return _installed_rid;

    release();

    Texture2DDesc desc{};
    desc.width      = static_cast<uint32_t>( width );
    desc.height     = static_cast<uint32_t>( height );
    desc.mip_count  = _mip_count > 0 ? _mip_count : 1u;
    desc.format     = gfx::TextureFormat::RGBA8_UNORM_SRGB;
    desc.data       = Span<const std::byte>( pixels.data(), pixels.size() );
    desc.updatable  = false;
    desc.debug_name = _path;

    RID rid = renderer_now->texture_2d_create( desc );
    if (!rid.is_valid())
        return _installed_rid;

    _renderer = renderer_now;
    set_installed( rid, renderer_now->get_device_revision() );
    return _installed_rid;
}

void Texture2d::set_mip_data(
    int p_width, int p_height, uint32_t p_mip_count, const void* p_pixels, size_t p_byte_size
)
{
    set_dimension( p_width, p_height );
    _mip_count = p_mip_count > 0 ? p_mip_count : 1u;
    set_pixel_bytes( p_pixels, p_byte_size );
}

void Texture2d::release()
{
    if (is_installed_alive( _renderer, _installed_rid, _service_revision ))
        _renderer->free( _installed_rid );
    _installed_rid = RID::INVALID;
    _renderer      = nullptr;
}

} // namespace nc
