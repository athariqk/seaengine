// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: image.h

#pragma once

#include <ncore/services/io/resource.h>

namespace nc {

class RenderService;

/**
 * @brief Image contains RGBA pixel data (CPU-only).
 *
 * Image is the shared CPU representation for decoded RGBA8 pixels; it has no
 * GPU representation. Use Texture2d to upload pixels (and optional mip levels)
 * as a sampled 2D texture.
 */
class NCAPI Image : public IResource {
    NCLASS( Image, IResource )
    NRESOURCE( "nimg", 1 )

public:
    Image() = default;
    Image( int w, int h, const void* rgba_pixels );

    size_t get_size_bytes() const override;
    uint32_t get_width() const;
    uint32_t get_height() const;
    Span<const std::byte> get_pixels() const NC_LIFETIME_BOUND;
    void* get_raw() NC_LIFETIME_BOUND;

    void set_dimension( int w, int h );
    void set_data( const void* rgba_pixels );

protected:
    /**
     * @brief Replace the pixel byte storage without size validation.
     */
    void set_pixel_bytes( const void* p_pixels, size_t p_byte_size );

protected:
    NC_PROPERTY() int width  = 0;
    NC_PROPERTY() int height = 0;
    NC_PROPERTY() Blob pixels;
};

/**
 * @brief Texture2d is an RGBA8 sRGB 2D texture with a packed mip chain.
 */
class NCAPI Texture2d : public Image {
    NCLASS( Texture2d, Image )
    NRESOURCE( "ntex", 1 )

public:
    Texture2d() = default;
    ~Texture2d() override;

    uint32_t get_mip_count() const;

    RID install( AppContext& p_app_ctx ) override;

    /**
     * @brief Set base dimensions, mip count and packed mip chain.
     */
    void set_mip_data( int p_width, int p_height, uint32_t p_mip_count, const void* p_pixels, size_t p_byte_size );

private:
    void release() override;

    NC_PROPERTY() uint32_t _mip_count = 1;

    RenderService* _renderer = nullptr;
};

} // namespace nc
