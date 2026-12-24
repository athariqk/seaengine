// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: stb_image_load.cpp

#include <filesystem>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <fstream>
#include <stb_image.h>
#include <vector>

#include <ncore/utils/log.h>
#include <ncore_tools/resources/compilers/stb_image_load.h>

namespace nc::tools {

namespace {

enum class Transfer {
    SRGB,
    LINEAR,
};

// ---------------------------------------------------------------------------
// PNG metadata
// ---------------------------------------------------------------------------

uint16_t read_be16( const unsigned char* p_data )
{
    return static_cast<uint16_t>( ( static_cast<uint16_t>( p_data[0] ) << 8 ) | static_cast<uint16_t>( p_data[1] ) );
}

uint32_t read_be32( const unsigned char* p_data )
{
    return ( static_cast<uint32_t>( p_data[0] ) << 24 ) | ( static_cast<uint32_t>( p_data[1] ) << 16 ) |
           ( static_cast<uint32_t>( p_data[2] ) << 8 ) | static_cast<uint32_t>( p_data[3] );
}

float read_s15_fixed16( const unsigned char* p_data )
{
    return static_cast<float>( static_cast<int32_t>( read_be32( p_data ) ) ) / 65536.0f;
}

// A ICC profile TRC tag (`curv` or `para`) describes the encoding of the stored
// samples. Gamma 1.0 means the samples are linear light; sRGB's curve is ~2.4.
bool icc_curve_is_linear( const unsigned char* p_trc, size_t p_size )
{
    if (p_size < 12)
        return false;

    if (std::memcmp( p_trc, "curv", 4 ) == 0) {
        const uint32_t count = read_be32( p_trc + 8 );
        if (count == 0)
            return true; // identity curve
        if (count == 1 && p_size >= 14)
            return read_be16( p_trc + 12 ) <= static_cast<uint16_t>( 1.05 * 256.0 );
        return false; // sampled curve: assume sRGB
    }

    if (std::memcmp( p_trc, "para", 4 ) == 0) {
        // Parametric curve types 0..4 all start with the gamma `g` at +12.
        if (p_size < 16)
            return false;
        return read_s15_fixed16( p_trc + 12 ) <= 1.05f;
    }

    return false;
}

bool icc_profile_is_linear( const unsigned char* p_icc, size_t p_size )
{
    if (p_size < 132)
        return false;

    const uint32_t tag_count = read_be32( p_icc + 128 );
    if (tag_count > 128)
        return false;

    for (uint32_t i = 0; i < tag_count; ++i) {
        const size_t entry = 132 + static_cast<size_t>( i ) * 12;
        if (entry + 12 > p_size)
            return false;
        if (std::memcmp( p_icc + entry, "rTRC", 4 ) != 0)
            continue;

        const uint32_t offset = read_be32( p_icc + entry + 4 );
        const uint32_t length = read_be32( p_icc + entry + 8 );
        if (offset > p_size || length > p_size - offset)
            return false;
        return icc_curve_is_linear( p_icc + offset, length );
    }

    return false;
}

// Only the first `IDAT` matters: every colour-space chunk must precede the
// image data. Non-PNG files (JPEG, TGA, ...) are treated as sRGB, matching the
// previous behaviour and the usual convention for those formats.
Transfer detect_transfer( const std::filesystem::path& p_path )
{
    static constexpr unsigned char PNG_SIGNATURE[8] = { 0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a };
    constexpr uint32_t MAX_CHUNK_BYTES              = 16u * 1024u * 1024u;

    std::ifstream file( p_path.string(), std::ios::binary );
    if (!file)
        return Transfer::SRGB;

    unsigned char signature[8];
    file.read( reinterpret_cast<char*>( signature ), sizeof( signature ) );
    if (file.gcount() != sizeof( signature ) || std::memcmp( signature, PNG_SIGNATURE, sizeof( signature ) ) != 0)
        return Transfer::SRGB;

    bool has_gama       = false;
    bool gama_is_linear = false;
    bool has_srgb_chunk = false;

    while (file) {
        unsigned char header[8];
        file.read( reinterpret_cast<char*>( header ), sizeof( header ) );
        if (file.gcount() != sizeof( header ))
            break;

        const uint32_t length = read_be32( header );
        if (std::memcmp( header + 4, "IDAT", 4 ) == 0 || std::memcmp( header + 4, "IEND", 4 ) == 0)
            break;

        if (length > MAX_CHUNK_BYTES) {
            file.seekg( length + 4, std::ios::cur ); // skip payload + CRC
            continue;
        }

        std::vector<unsigned char> payload( length );
        if (length > 0) {
            file.read( reinterpret_cast<char*>( payload.data() ), length );
            if (static_cast<uint32_t>( file.gcount() ) != length)
                break;
        }
        file.seekg( 4, std::ios::cur ); // CRC

        if (std::memcmp( header + 4, "sRGB", 4 ) == 0) {
            has_srgb_chunk = true;
        } else if (std::memcmp( header + 4, "gAMA", 4 ) == 0 && length >= 4) {
            const double gamma = static_cast<double>( read_be32( payload.data() ) ) / 100000.0;
            has_gama           = true;
            gama_is_linear     = gamma > 0.8; // ~1.0 = linear, ~0.45455 = sRGB
        } else if (std::memcmp( header + 4, "iCCP", 4 ) == 0 && length > 3) {
            // iCCP payload: profile name (1-79 bytes, NUL terminated), compression
            // method, then the zlib-compressed ICC profile.
            size_t name_end = 0;
            while (name_end < length && payload[name_end] != 0)
                ++name_end;
            if (name_end + 2 > length || payload[name_end + 1] != 0)
                continue; // 0 is the only defined compression method

            const auto* compressed   = reinterpret_cast<const char*>( payload.data() + name_end + 2 );
            const int compressed_len = static_cast<int>( length - name_end - 2 );
            int profile_len          = 0;
            char* profile = stbi_zlib_decode_malloc_guesssize( compressed, compressed_len, 4096, &profile_len );
            if (!profile)
                continue;

            const bool linear = icc_profile_is_linear(
                reinterpret_cast<const unsigned char*>( profile ), static_cast<size_t>( profile_len )
            );
            stbi_image_free( profile );

            // A present ICC profile is authoritative.
            return linear ? Transfer::LINEAR : Transfer::SRGB;
        }
    }

    if (has_srgb_chunk)
        return Transfer::SRGB;
    if (has_gama)
        return gama_is_linear ? Transfer::LINEAR : Transfer::SRGB;
    return Transfer::SRGB;
}

// ---------------------------------------------------------------------------
// Conversion
// ---------------------------------------------------------------------------

uint8_t encode_linear_to_srgb( float p_value )
{
    const float clamped = std::clamp( p_value, 0.0f, 1.0f );
    const float encoded = clamped <= 0.0031308f ? 12.92f * clamped : 1.055f * std::pow( clamped, 1.0f / 2.4f ) - 0.055f;
    return static_cast<uint8_t>( std::lround( std::clamp( encoded, 0.0f, 1.0f ) * 255.0f ) );
}

uint8_t unorm16_to_unorm8( uint16_t p_value )
{
    return static_cast<uint8_t>( ( static_cast<uint32_t>( p_value ) + 128u ) / 257u );
}

float srgb_to_linear( uint8_t p_value )
{
    const float c = static_cast<float>( p_value ) / 255.0f;
    return c <= 0.04045f ? c / 12.92f : std::pow( ( c + 0.055f ) / 1.055f, 2.4f );
}

void flip_rows_f32( float* p_pixels, int p_width, int p_height )
{
    const size_t row_floats = static_cast<size_t>( p_width ) * 4;
    std::vector<float> scratch( row_floats );

    for (int y = 0; y < p_height / 2; ++y) {
        float* top    = p_pixels + static_cast<size_t>( y ) * row_floats;
        float* bottom = p_pixels + static_cast<size_t>( p_height - 1 - y ) * row_floats;

        std::memcpy( scratch.data(), top, row_floats * sizeof( float ) );
        std::memcpy( top, bottom, row_floats * sizeof( float ) );
        std::memcpy( bottom, scratch.data(), row_floats * sizeof( float ) );
    }
}

void flip_rows( uint8_t* p_pixels, int p_width, int p_height )
{
    const size_t row_bytes = static_cast<size_t>( p_width ) * 4;
    std::vector<uint8_t> scratch( row_bytes );

    for (int y = 0; y < p_height / 2; ++y) {
        uint8_t* top    = p_pixels + static_cast<size_t>( y ) * row_bytes;
        uint8_t* bottom = p_pixels + static_cast<size_t>( p_height - 1 - y ) * row_bytes;

        std::memcpy( scratch.data(), top, row_bytes );
        std::memcpy( top, bottom, row_bytes );
        std::memcpy( bottom, scratch.data(), row_bytes );
    }
}

} // namespace

// ---------------------------------------------------------------------------

bool is_raw_texture_extension( StringView p_extension )
{
    if (p_extension.size() < 2)
        return false;

    String lower( p_extension );
    std::transform( lower.begin(), lower.end(), lower.begin(), []( unsigned char p_c ) {
        return static_cast<char>( std::tolower( p_c ) );
    } );
    const StringView ext( lower );

    return ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp" || ext == ".tga" ||
           ext == ".gif" || ext == ".psd" || ext == ".pic";
}

Error parse_image_import_options( const Var& p_options, ImageImportOptions& p_out )
{
    p_out = {};

    if (p_options.is_nil())
        return Error::OK;
    if (!p_options.is_object()) {
        NC_LOG_ERROR_C( log::IO, "Image import options must be an object" );
        return Error::ERR_INVALID_PARAMETER;
    }

    if (const Var* value = p_options.member( "flip_y" )) {
        if (!value->is_bool()) {
            NC_LOG_ERROR_C( log::IO, "Image option 'flip_y' must be a boolean" );
            return Error::ERR_INVALID_PARAMETER;
        }
        p_out.flip_y = value->as_bool();
    }

    if (const Var* value = p_options.member( "color_space" )) {
        if (!value->is_string()) {
            NC_LOG_ERROR_C( log::IO, "Image option 'color_space' must be a string" );
            return Error::ERR_INVALID_PARAMETER;
        }

        String lower( value->as_string() );
        std::transform( lower.begin(), lower.end(), lower.begin(), []( unsigned char p_c ) {
            return static_cast<char>( std::tolower( p_c ) );
        } );
        const StringView name( lower );

        if (name == "auto" || name.empty()) {
            p_out.color_space = ImageColorSpace::AUTO;
        } else if (name == "srgb") {
            p_out.color_space = ImageColorSpace::SRGB;
        } else if (name == "linear") {
            p_out.color_space = ImageColorSpace::LINEAR;
        } else {
            NC_LOG_ERROR_C(
                log::IO, "Image option 'color_space' must be AUTO, SRGB or LINEAR (got '{}')",
                value->as_string()
            );
            return Error::ERR_INVALID_PARAMETER;
        }
    }

    return Error::OK;
}

Error load_image_rgba8_srgb( const std::filesystem::path& p_path, DecodedImage& p_out, const ImageImportOptions& p_options )
{
    p_out = {};

    if (stbi_is_hdr( p_path.string().c_str() ) != 0) {
        NC_LOG_ERROR_C(
            log::IO,
            "Failed importing image '{}': Radiance HDR stores 32-bit float samples and cannot go through the SDR "
            "sRGB image path",
            p_path.string()
        );
        return Error::FAIL;
    }

    Transfer transfer = detect_transfer( p_path );
    switch (p_options.color_space) {
        case ImageColorSpace::SRGB:
            transfer = Transfer::SRGB;
            break;
        case ImageColorSpace::LINEAR:
            transfer = Transfer::LINEAR;
            break;
        case ImageColorSpace::AUTO:
            break;
    }

    const bool is_16_bit = stbi_is_16_bit( p_path.string().c_str() ) != 0;

    int width    = 0;
    int height   = 0;
    int channels = 0;

    stbi_us* src16 = nullptr;
    stbi_uc* src8  = nullptr;
    if (is_16_bit) {
        src16 = stbi_load_16( p_path.string().c_str(), &width, &height, &channels, 4 );
    } else {
        src8 = stbi_load( p_path.string().c_str(), &width, &height, &channels, 4 );
    }

    if (( !src16 && !src8 ) || width <= 0 || height <= 0) {
        NC_LOG_ERROR_C( log::IO, "Failed importing image '{}', reason: {}", p_path.string(), stbi_failure_reason() );
        if (src16)
            stbi_image_free( src16 );
        if (src8)
            stbi_image_free( src8 );
        return Error::FAIL;
    }

    const size_t texel_count = static_cast<size_t>( width ) * static_cast<size_t>( height );
    p_out.width              = width;
    p_out.height             = height;
    p_out.rgba.resize( texel_count * 4 );

    auto* dst = reinterpret_cast<uint8_t*>( p_out.rgba.data() );

    if (transfer == Transfer::LINEAR) {
        if (src16) {
            for (size_t i = 0; i < texel_count; ++i) {
                const size_t s = i * 4;
                dst[s + 0]     = encode_linear_to_srgb( static_cast<float>( src16[s + 0] ) / 65535.0f );
                dst[s + 1]     = encode_linear_to_srgb( static_cast<float>( src16[s + 1] ) / 65535.0f );
                dst[s + 2]     = encode_linear_to_srgb( static_cast<float>( src16[s + 2] ) / 65535.0f );
                dst[s + 3]     = unorm16_to_unorm8( src16[s + 3] ); // alpha is never colour-managed
            }
        } else {
            for (size_t i = 0; i < texel_count; ++i) {
                const size_t s = i * 4;
                dst[s + 0]     = encode_linear_to_srgb( static_cast<float>( src8[s + 0] ) / 255.0f );
                dst[s + 1]     = encode_linear_to_srgb( static_cast<float>( src8[s + 1] ) / 255.0f );
                dst[s + 2]     = encode_linear_to_srgb( static_cast<float>( src8[s + 2] ) / 255.0f );
                dst[s + 3]     = src8[s + 3];
            }
        }
    } else if (src16) {
        for (size_t i = 0; i < texel_count * 4; ++i)
            dst[i] = unorm16_to_unorm8( src16[i] );
    } else {
        std::memcpy( dst, src8, texel_count * 4 );
    }

    if (p_options.flip_y)
        flip_rows( dst, width, height );

    if (src16)
        stbi_image_free( src16 );
    if (src8)
        stbi_image_free( src8 );

    NC_LOG_INFO_C(
        log::IO, "Image '{}': {} {} source -> sRGB RGBA8 ({}x{})", p_path.string(), is_16_bit ? "16-bit" : "8-bit",
        transfer == Transfer::LINEAR ? "linear" : "sRGB", width, height
    );

    return Error::OK;
}

uint32_t generate_mip_chain_rgba8_srgb(
    int p_width, int p_height, const void* p_rgba_pixels, Blob& p_out_rgba
)
{
    p_out_rgba.clear();
    if (p_width <= 0 || p_height <= 0 || !p_rgba_pixels)
        return 0;

    const uint32_t base_width  = static_cast<uint32_t>( p_width );
    const uint32_t base_height = static_cast<uint32_t>( p_height );

    uint32_t mip_count = 1;
    for (uint32_t w = base_width, h = base_height; w > 1 || h > 1; ++mip_count) {
        w = std::max( 1u, w >> 1 );
        h = std::max( 1u, h >> 1 );
    }

    size_t total_bytes = 0;
    for (uint32_t mip = 0, w = base_width, h = base_height; mip < mip_count; ++mip) {
        total_bytes += static_cast<size_t>( w ) * h * 4;
        w = std::max( 1u, w >> 1 );
        h = std::max( 1u, h >> 1 );
    }

    p_out_rgba.resize( total_bytes );
    auto* base = reinterpret_cast<uint8_t*>( p_out_rgba.data() );
    const size_t base_bytes = static_cast<size_t>( base_width ) * base_height * 4;
    std::memcpy( base, p_rgba_pixels, base_bytes );

    uint32_t src_width  = base_width;
    uint32_t src_height = base_height;
    size_t src_offset   = 0;
    size_t dst_offset   = base_bytes;

    while (src_width > 1 || src_height > 1) {
        const uint32_t dst_width  = std::max( 1u, src_width >> 1 );
        const uint32_t dst_height = std::max( 1u, src_height >> 1 );
        const uint8_t* src        = base + src_offset;
        uint8_t* dst              = base + dst_offset;

        for (uint32_t y = 0; y < dst_height; ++y) {
            const uint32_t sy0 = std::min( y * 2, src_height - 1 );
            const uint32_t sy1 = std::min( y * 2 + 1, src_height - 1 );
            for (uint32_t x = 0; x < dst_width; ++x) {
                const uint32_t sx0 = std::min( x * 2, src_width - 1 );
                const uint32_t sx1 = std::min( x * 2 + 1, src_width - 1 );

                const uint8_t* p00 = src + ( static_cast<size_t>( sy0 ) * src_width + sx0 ) * 4;
                const uint8_t* p10 = src + ( static_cast<size_t>( sy0 ) * src_width + sx1 ) * 4;
                const uint8_t* p01 = src + ( static_cast<size_t>( sy1 ) * src_width + sx0 ) * 4;
                const uint8_t* p11 = src + ( static_cast<size_t>( sy1 ) * src_width + sx1 ) * 4;

                uint8_t* out = dst + ( static_cast<size_t>( y ) * dst_width + x ) * 4;
                for (int c = 0; c < 3; ++c) {
                    const float linear = 0.25f * ( srgb_to_linear( p00[c] ) + srgb_to_linear( p10[c] ) +
                                                  srgb_to_linear( p01[c] ) + srgb_to_linear( p11[c] ) );
                    out[c]             = encode_linear_to_srgb( linear );
                }
                out[3] = static_cast<uint8_t>(
                    std::lround( ( static_cast<int>( p00[3] ) + p10[3] + p01[3] + p11[3] ) * 0.25f )
                );
            }
        }

        src_offset = dst_offset;
        src_width  = dst_width;
        src_height = dst_height;
        dst_offset += static_cast<size_t>( dst_width ) * dst_height * 4;
    }

    return mip_count;
}

Error load_image_rgba_linear_f32(
    const std::filesystem::path& p_path, DecodedImageF32& p_out, const ImageImportOptions& p_options
)
{
    p_out = {};

    if (stbi_is_hdr( p_path.string().c_str() ) != 0) {
        int width    = 0;
        int height   = 0;
        int channels = 0;
        float* src   = stbi_loadf( p_path.string().c_str(), &width, &height, &channels, 4 );
        if (!src || width <= 0 || height <= 0) {
            NC_LOG_ERROR_C(
                log::IO, "Failed decoding HDR '{}', reason: {}", p_path.string(), stbi_failure_reason()
            );
            if (src)
                stbi_image_free( src );
            return Error::FAIL;
        }

        p_out.width  = width;
        p_out.height = height;
        p_out.rgba.resize( static_cast<size_t>( width ) * static_cast<size_t>( height ) * 16 );
        std::memcpy( p_out.rgba.data(), src, p_out.rgba.size() );
        stbi_image_free( src );

        if (p_options.flip_y)
            flip_rows_f32( reinterpret_cast<float*>( p_out.rgba.data() ), width, height );

        NC_LOG_INFO_C( log::IO, "HDR '{}': linear float32 RGBA ({}x{})", p_path.string(), width, height );
        return Error::OK;
    }

    DecodedImage srgb;
    if (Error err = load_image_rgba8_srgb( p_path, srgb, p_options ); NC_FAILED( err ))
        return err;

    const size_t count = static_cast<size_t>( srgb.width ) * static_cast<size_t>( srgb.height ) * 4;
    p_out.width        = srgb.width;
    p_out.height       = srgb.height;
    p_out.rgba.resize( count * sizeof( float ) );

    const auto* src = reinterpret_cast<const uint8_t*>( srgb.rgba.data() );
    auto* dst       = reinterpret_cast<float*>( p_out.rgba.data() );
    for (size_t i = 0; i < count; ++i)
        dst[i] = srgb_to_linear( src[i] );

    return Error::OK;
}

} // namespace nc::tools
