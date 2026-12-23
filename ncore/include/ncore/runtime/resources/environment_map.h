// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: environment_map.h

#pragma once

#include <ncore/foundation/collection.h>
#include <ncore/services/io/resource.h>
#include <ncore/structs/vector.h>

namespace nc {

class RenderService;

/**
 * @brief EnvironmentMap holds a pre-processed HDR environment.
 *
 * The resource is produced offline by `ncore-resourcec` from a linear-light
 * equirectangular source (Radiance `.hdr` or an LDR panorama converted to linear):
 *
 * - a linear HDR radiance cube (RGBA16F) for the visible sky;
 * - a prefiltered GGX radiance cube (RGBA16F, one mip per roughness level)
 *   for glossy reflections;
 * - 9 real spherical-harmonic irradiance/pi coefficients (diffuse ambient and
 *   fog in-scattering).
 *
 * Cube faces are stored +X, -X, +Y, -Y, +Z, -Z. Pixel blobs are packed
 * face-major and mip-ascending: for each face, mip 0 (largest) through the
 * smallest mip, tightly packed rows of RGBA16F texels (`8` bytes per texel).
 */
class NCAPI EnvironmentMap : public IResource {
    NCLASS( EnvironmentMap, IResource )
    NRESOURCE( "ncem", 1 )

public:
    EnvironmentMap() = default;
    ~EnvironmentMap() override;

    size_t get_size_bytes() const override;

    RID install( AppContext& p_app_ctx ) override;

    /// Number of SH irradiance coefficients stored (`9`).
    static constexpr size_t SH_COEFF_COUNT = 9;

    // -- Offline data setters (used by the resource compiler) -----------------

    /// `p_faces` holds 6 faces of `p_face_size^2` RGBA16F texels each.
    void set_radiance( uint32_t p_face_size, const void* p_faces, size_t p_byte_size );

    /**
     * @param p_face_size Base (mip 0) face size.
     * @param p_mip_count Number of mip levels; mip `m` has size `max(1, face_size >> m)`.
     * @param p_faces Packed face-major, mip-ascending RGBA16F faces.
     */
    void set_prefiltered( uint32_t p_face_size, uint32_t p_mip_count, const void* p_faces, size_t p_byte_size );

    /// Irradiance/pi coefficients in SH order (see shader `environment_common.slang`).
    void set_irradiance_sh( const Array<Vec3f, SH_COEFF_COUNT>& p_coefficients );

    // -- CPU metadata ---------------------------------------------------------

    uint32_t get_radiance_face_size() const;
    uint32_t get_prefiltered_face_size() const;
    uint32_t get_prefiltered_mip_count() const;

    Array<Vec3f, SH_COEFF_COUNT> get_irradiance_sh() const;

    // -- Installed GPU handles (valid after install) --------------------------

    RID get_radiance_rid() const;
    RID get_prefiltered_rid() const;

private:
    void release() override;

    NC_PROPERTY() int radiance_face_size = 0;
    NC_PROPERTY() Blob radiance_pixels;

    NC_PROPERTY() int prefilter_face_size = 0;
    NC_PROPERTY() int prefilter_mip_count = 0;
    NC_PROPERTY() Blob prefilter_pixels;

    // 9 * 3 float32 little-endian bytes.
    NC_PROPERTY() Blob irradiance_sh;

    RID prefiltered_rid     = RID::INVALID;
    RenderService* renderer = nullptr;
};

} // namespace nc
