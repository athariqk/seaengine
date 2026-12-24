// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: stb_image_load.h

#pragma once

#include <filesystem>

#include <ncore/foundation/collection.h>
#include <ncore/foundation/errors.h>
#include <ncore/types/variant.h>
#include <ncore_tools/export.h>

namespace nc::tools {

/**
 * @brief True for source extensions the raw-texture importers accept.
 *
 * This is `.png`, `.jpg`, `.jpeg`, `.bmp`, `.tga`, `.gif`, `.psd` and `.pic`,
 * compared case-insensitively. `.nimg` is a compiled output only, never input.
 */
NCTOOLS_API bool is_raw_texture_extension( StringView p_extension );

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
 * @brief How the stored colour channels should be interpreted.
 */
enum class ImageColorSpace {
    /// Inspect the source metadata (PNG gAMA/sRGB/iCCP). The historical behaviour.
    AUTO = 0,
    /// Treat the stored samples as already sRGB-encoded.
    SRGB,
    /// Treat the stored samples as linear light and encode them to sRGB.
    LINEAR,
};

/**
 * @brief Optional import settings applied while decoding.
 */
struct ImageImportOptions {
    bool flip_y                 = false;
    ImageColorSpace color_space = ImageColorSpace::AUTO;
};

/**
 * @brief Read image import settings from a sidecar options object.
 *
 * Recognizes `flip_y` (bool) and `color_space` (`AUTO`, `SRGB`, `LINEAR`);
 * absent members keep their defaults. Unrelated members are ignored.
 */
NCTOOLS_API Error parse_image_import_options( const Var& p_options, ImageImportOptions& p_out );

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
Error load_image_rgba8_srgb(
    const std::filesystem::path& p_path, DecodedImage& p_out, const ImageImportOptions& p_options = {}
);

/**
 * @brief Generate a full mip chain from sRGB-encoded base RGBA8 pixels.
 *
 * `p_out_rgba` receives mip 0 (`p_width` x `p_height`) followed by each smaller
 * level down to 1x1, tightly packed. Colour channels are box-filtered in linear
 * light (decoded from sRGB and re-encoded) while alpha is averaged linearly.
 * Returns the number of levels generated, or 0 on invalid input.
 */
NCTOOLS_API uint32_t generate_mip_chain_rgba8_srgb(
    int p_width, int p_height, const void* p_rgba_pixels, Blob& p_out_rgba
);

/**
 * @brief RGBA32F image data in linear light.
 */
struct DecodedImageF32 {
    int width  = 0;
    int height = 0;
    /// `width * height * 4` floats (`width * height * 16` bytes), straight alpha.
    Blob rgba;
};

/**
 * @brief Decodes an image to linear-light RGBA32F for HDR environment processing.
 *
 * Radiance `.hdr` sources are decoded with `stbi_loadf` and kept as-is. Every
 * other supported image goes through the sRGB RGBA8 path and is decoded to
 * linear float, so LDR panoramas can seed an environment map as well.
 */
NCTOOLS_API Error load_image_rgba_linear_f32(
    const std::filesystem::path& p_path, DecodedImageF32& p_out, const ImageImportOptions& p_options = {}
);

} // namespace nc::tools
