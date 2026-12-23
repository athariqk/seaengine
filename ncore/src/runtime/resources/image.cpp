// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: image.cpp

#include <ncore/runtime/resources/image.h>
#include <ncore/runtime/scene.h>
#include <ncore/services/servicedb.h>
#include <ncore/services/video/render_service.h>

#include "service_helpers.h"

namespace nc {

Image::Image( int w, int h, const void* rgba_pixels ) : width( w ), height( h )
{
    set_dimension( w, h );
    set_data( rgba_pixels );
}

Image::~Image()
{
    release();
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

RID Image::install( AppContext& p_app_ctx )
{
    if (is_installed_alive( renderer, _installed_rid, _service_revision ))
        return _installed_rid;

    RenderService* renderer_now = p_app_ctx.services.resolve<RenderService>();
    if (!renderer_now || width <= 0 || height <= 0 || pixels.empty())
        return _installed_rid;

    release();

    Texture2DDesc desc{};
    desc.width      = static_cast<uint32_t>( width );
    desc.height     = static_cast<uint32_t>( height );
    desc.format     = gfx::TextureFormat::RGBA8_UNORM_SRGB;
    desc.data       = Span<const std::byte>( pixels.data(), pixels.size() );
    desc.updatable  = false;
    desc.debug_name = _path;

    RID rid = renderer_now->texture_2d_create( desc );
    if (!rid.is_valid())
        return _installed_rid;

    renderer = renderer_now;
    set_installed( rid, renderer_now->get_device_revision() );
    return _installed_rid;
}

void Image::release()
{
    if (is_installed_alive( renderer, _installed_rid, _service_revision ))
        renderer->free( _installed_rid );
    _installed_rid = RID::INVALID;
    renderer       = nullptr;
}

void Image::set_dimension( int w, int h )
{
    width  = w;
    height = h;
}

void Image::set_data( const void* rgba_pixels )
{
    NC_ASSERT( width > 0 && height > 0 );
    auto* p = static_cast<const std::byte*>( rgba_pixels );
    pixels.assign( p, p + static_cast<size_t>( width * height * 4 ) );
}

} // namespace nc
