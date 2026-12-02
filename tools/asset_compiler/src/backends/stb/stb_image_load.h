// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: stb_image_load.h

#pragma once

#include <asset_format_compiler.h>

namespace nc {

/**
 * @brief RGBA8 image data whose colour channels are sRGB-encoded.
 */
struct DecodedImage {
    int width  = 0;
    int height = 0;
    /// `width * height * 4` bytes, straight alpha, sRGB-encoded colour channels.
    Blob rgba;
};

/**
 * @brief Decodes an image file and normalizes it to sRGB-encoded RGBA8.
 *
 * The renderer treats every texture as sRGB-encoded LDR data: uploads use
 * `RGBA8_UNORM_SRGB`, so the hardware decodes the samples to linear when the
 * shader reads them. A source that already stores linear-light samples must
 * therefore be encoded to sRGB here. Poly Haven's 16-bit PNGs are exactly that:
 * they carry a "Linear sRGB" ICC profile whose TRC gamma is 1.0. Uploading those
 * bytes as an sRGB texture makes the GPU decode data that is already linear, and
 * a correct sRGB write-back then reproduces the raw linear bytes on screen - the
 * sky renders 2-3x too dark and hue-shifted.
 *
 * 16-bit sources are decoded at full precision before the transfer function is
 * applied, so gamma-encoding does not amplify quantization banding.
 */
Error load_image_rgba8_srgb( const FileSystemPath& p_path, DecodedImage& p_out );

} // namespace nc
