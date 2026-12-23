// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: environment_map.cpp

#include <cstring>

#include <ncore/runtime/resources/environment_map.h>
#include <ncore/runtime/scene.h>
#include <ncore/services/servicedb.h>
#include <ncore/services/video/render_service.h>

#include "service_helpers.h"

namespace nc {

EnvironmentMap::~EnvironmentMap()
{
    release();
}

size_t EnvironmentMap::get_size_bytes() const
{
    return radiance_pixels.size() + prefilter_pixels.size() + irradiance_sh.size();
}

RID EnvironmentMap::install( AppContext& p_app_ctx )
{
    if (is_installed_alive( renderer, _installed_rid, _service_revision ) &&
        is_installed_alive( renderer, prefiltered_rid, _service_revision )) {
        return _installed_rid;
    }

    RenderService* renderer_now = p_app_ctx.services.resolve<RenderService>();
    if (!renderer_now || radiance_face_size <= 0 || radiance_pixels.empty())
        return _installed_rid;

    release();

    TextureCubeDesc radiance_desc{};
    radiance_desc.face_size  = static_cast<uint32_t>( radiance_face_size );
    radiance_desc.mip_count  = 1;
    radiance_desc.format     = gfx::TextureFormat::RGBA16F;
    radiance_desc.faces      = Span<const std::byte>( radiance_pixels.data(), radiance_pixels.size() );
    radiance_desc.debug_name = _path;

    RID radiance_rid = renderer_now->texture_cube_create( radiance_desc );
    if (!radiance_rid.is_valid())
        return _installed_rid;

    RID prefilter_rid = RID::INVALID;
    if (prefilter_face_size > 0 && prefilter_mip_count > 0 && !prefilter_pixels.empty()) {
        TextureCubeDesc prefilter_desc{};
        prefilter_desc.face_size  = static_cast<uint32_t>( prefilter_face_size );
        prefilter_desc.mip_count  = static_cast<uint32_t>( prefilter_mip_count );
        prefilter_desc.format     = gfx::TextureFormat::RGBA16F;
        prefilter_desc.faces      = Span<const std::byte>( prefilter_pixels.data(), prefilter_pixels.size() );
        prefilter_desc.debug_name = _path;
        prefilter_rid             = renderer_now->texture_cube_create( prefilter_desc );
    }

    renderer        = renderer_now;
    prefiltered_rid = prefilter_rid;
    set_installed( radiance_rid, renderer_now->get_device_revision() );
    return _installed_rid;
}

void EnvironmentMap::release()
{
    if (is_installed_alive( renderer, _installed_rid, _service_revision ))
        renderer->free( _installed_rid );
    if (is_installed_alive( renderer, prefiltered_rid, _service_revision ))
        renderer->free( prefiltered_rid );

    _installed_rid  = RID::INVALID;
    prefiltered_rid = RID::INVALID;
    renderer        = nullptr;
}

void EnvironmentMap::set_radiance( uint32_t p_face_size, const void* p_faces, size_t p_byte_size )
{
    radiance_face_size = static_cast<int>( p_face_size );
    const auto* bytes  = static_cast<const std::byte*>( p_faces );
    if (!bytes || p_byte_size == 0)
        radiance_pixels.clear();
    else
        radiance_pixels.assign( bytes, bytes + p_byte_size );
}

void EnvironmentMap::set_prefiltered(
    uint32_t p_face_size, uint32_t p_mip_count, const void* p_faces, size_t p_byte_size
)
{
    prefilter_face_size = static_cast<int>( p_face_size );
    prefilter_mip_count = static_cast<int>( p_mip_count );
    const auto* bytes   = static_cast<const std::byte*>( p_faces );
    if (!bytes || p_byte_size == 0)
        prefilter_pixels.clear();
    else
        prefilter_pixels.assign( bytes, bytes + p_byte_size );
}

void EnvironmentMap::set_irradiance_sh( const Array<Vec3f, SH_COEFF_COUNT>& p_coefficients )
{
    const size_t bytes = sizeof( Vec3f ) * SH_COEFF_COUNT;
    irradiance_sh.resize( bytes );
    std::memcpy( irradiance_sh.data(), p_coefficients.data(), bytes );
}

uint32_t EnvironmentMap::get_radiance_face_size() const
{
    return static_cast<uint32_t>( radiance_face_size );
}

uint32_t EnvironmentMap::get_prefiltered_face_size() const
{
    return static_cast<uint32_t>( prefilter_face_size );
}

uint32_t EnvironmentMap::get_prefiltered_mip_count() const
{
    return static_cast<uint32_t>( prefilter_mip_count );
}

Array<Vec3f, EnvironmentMap::SH_COEFF_COUNT> EnvironmentMap::get_irradiance_sh() const
{
    Array<Vec3f, SH_COEFF_COUNT> out{};
    const size_t bytes = sizeof( Vec3f ) * SH_COEFF_COUNT;
    if (irradiance_sh.size() == bytes)
        std::memcpy( out.data(), irradiance_sh.data(), bytes );
    return out;
}

RID EnvironmentMap::get_radiance_rid() const
{
    return _installed_rid;
}

RID EnvironmentMap::get_prefiltered_rid() const
{
    return prefiltered_rid;
}

} // namespace nc
