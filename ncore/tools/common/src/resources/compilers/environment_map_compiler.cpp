// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: environment_map_compiler.cpp

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <vector>

#include <ncore/runtime/resources/environment_map.h>
#include <ncore/services/io/resource_header.h>
#include <ncore/utils/log.h>
#include <ncore_tools/resources/compiler_context.h>
#include <ncore_tools/resources/compilers/environment_map_compiler.h>
#include <ncore_tools/resources/compilers/stb_image_load.h>

namespace nc::tools {

namespace {

constexpr uint32_t DEFAULT_FACE_SIZE            = 512;
constexpr uint32_t DEFAULT_PREFILTER_FACE_SIZE  = 128;
constexpr uint32_t DEFAULT_PREFILTER_SAMPLES    = 256;
constexpr uint32_t MAX_PREFILTER_SAMPLES        = 4096;
constexpr float PI                              = 3.14159265358979323846f;

struct FloatImage {
    int width  = 0;
    int height = 0;
    std::vector<float> rgba; // 4 floats per texel
};

struct EquirectPyramid {
    const float* base_pixels = nullptr;
    int base_width           = 0;
    int base_height          = 0;
    std::vector<FloatImage> mips; // mips[0] is half resolution (level 1)

    uint32_t max_lod() const
    {
        return static_cast<uint32_t>( mips.size() );
    }

    void build( const float* p_pixels, int p_width, int p_height )
    {
        base_pixels = p_pixels;
        base_width  = p_width;
        base_height = p_height;
        mips.clear();

        int w = p_width;
        int h = p_height;
        const float* src = p_pixels;
        while (w > 1 || h > 1) {
            const int nw = std::max( 1, w / 2 );
            const int nh = std::max( 1, h / 2 );
            FloatImage dst;
            dst.width  = nw;
            dst.height = nh;
            dst.rgba.resize( static_cast<size_t>( nw ) * nh * 4 );

            auto fetch = [&]( int x, int y ) {
                x = ( ( x % w ) + w ) % w;
                y = std::clamp( y, 0, h - 1 );
                const size_t idx = ( static_cast<size_t>( y ) * w + x ) * 4;
                return Vec4f( src[idx], src[idx + 1], src[idx + 2], src[idx + 3] );
            };

            for (int y = 0; y < nh; ++y) {
                for (int x = 0; x < nw; ++x) {
                    const int sx = x * 2;
                    const int sy = y * 2;
                    const Vec4f sum = fetch( sx, sy ) + fetch( sx + 1, sy ) + fetch( sx, sy + 1 ) +
                                      fetch( sx + 1, sy + 1 );
                    const size_t idx = ( static_cast<size_t>( y ) * nw + x ) * 4;
                    dst.rgba[idx + 0] = sum.x * 0.25f;
                    dst.rgba[idx + 1] = sum.y * 0.25f;
                    dst.rgba[idx + 2] = sum.z * 0.25f;
                    dst.rgba[idx + 3] = sum.w * 0.25f;
                }
            }

            mips.push_back( std::move( dst ) );
            const FloatImage& latest = mips.back();
            src                      = latest.rgba.data();
            w                        = nw;
            h                        = nh;
        }
    }

    Vec4f sample( float p_u, float p_v, float p_lod ) const
    {
        const uint32_t level = std::clamp<uint32_t>(
            static_cast<uint32_t>( std::lround( std::max( 0.0f, p_lod ) ) ), 0, max_lod()
        );

        const float* pixels = base_pixels;
        int w               = base_width;
        int h               = base_height;
        if (level > 0) {
            const FloatImage& img = mips[level - 1];
            pixels                = img.rgba.data();
            w                     = img.width;
            h                     = img.height;
        }

        const float fx = p_u * static_cast<float>( w ) - 0.5f;
        const float fy = p_v * static_cast<float>( h ) - 0.5f;

        const int x0 = static_cast<int>( std::floor( fx ) );
        const int y0 = static_cast<int>( std::floor( fy ) );
        const float tx = fx - std::floor( fx );
        const float ty = fy - std::floor( fy );

        auto wrap_x = [w]( int x ) { return ( ( x % w ) + w ) % w; };
        const int x1 = wrap_x( x0 + 1 );
        const int y1 = std::clamp( y0 + 1, 0, h - 1 );
        const int cx = wrap_x( x0 );
        const int cy = std::clamp( y0, 0, h - 1 );

        const float* p00 = pixels + ( static_cast<size_t>( cy ) * w + cx ) * 4;
        const float* p10 = pixels + ( static_cast<size_t>( cy ) * w + x1 ) * 4;
        const float* p01 = pixels + ( static_cast<size_t>( y1 ) * w + cx ) * 4;
        const float* p11 = pixels + ( static_cast<size_t>( y1 ) * w + x1 ) * 4;

        float channels[4];
        for (int c = 0; c < 4; ++c) {
            const float top    = p00[c] * ( 1.0f - tx ) + p10[c] * tx;
            const float bottom = p01[c] * ( 1.0f - tx ) + p11[c] * tx;
            channels[c]        = top * ( 1.0f - ty ) + bottom * ty;
        }
        return Vec4f( channels[0], channels[1], channels[2], channels[3] );
    }
};

Vec3f get_face_direction( int face, float u, float v )
{
    switch (face) {
        case 0:
            return Vec3f( 1.0f, v, -u ); // +X
        case 1:
            return Vec3f( -1.0f, v, u ); // -X
        case 2:
            return Vec3f( u, 1.0f, -v ); // +Y
        case 3:
            return Vec3f( u, -1.0f, v ); // -Y
        case 4:
            return Vec3f( u, v, 1.0f );  // +Z
        default:
            return Vec3f( -u, v, -1.0f ); // -Z
    }
}

void direction_to_equirect( const Vec3f& p_dir, float& p_u, float& p_v )
{
    p_u = std::atan2( p_dir.z, p_dir.x ) / ( 2.0f * PI ) + 0.5f;
    p_v = std::acos( std::clamp( p_dir.y, -1.0f, 1.0f ) ) / PI;
}

uint16_t float_to_half( float p_value )
{
    uint32_t bits = 0;
    std::memcpy( &bits, &p_value, sizeof( bits ) );

    const uint16_t sign = static_cast<uint16_t>( ( bits >> 16 ) & 0x8000u );
    int32_t exponent    = static_cast<int32_t>( ( bits >> 23 ) & 0xffu ) - 127 + 15;
    uint32_t mantissa   = bits & 0x7fffffu;

    if (exponent >= 31)
        return static_cast<uint16_t>( sign | 0x7bffu ); // clamp to max finite half

    if (exponent <= 0) {
        if (exponent < -10)
            return sign;
        mantissa |= 0x800000u;
        const uint32_t shift = static_cast<uint32_t>( 14 - exponent );
        const uint32_t round = ( mantissa >> ( shift - 1 ) ) & 1u;
        return static_cast<uint16_t>( sign | ( ( mantissa >> shift ) + round ) );
    }

    uint32_t half = static_cast<uint32_t>( sign ) | ( static_cast<uint32_t>( exponent ) << 10 ) |
                    ( mantissa >> 13 );
    const uint32_t rem = mantissa & 0x1fffu;
    if (rem > 0x1000u || ( rem == 0x1000u && ( half & 1u ) ))
        ++half;
    return static_cast<uint16_t>( half );
}

void write_half_rgba( std::byte* p_dst, const Vec3f& p_color )
{
    auto* out = reinterpret_cast<uint16_t*>( p_dst );
    out[0]    = float_to_half( p_color.x );
    out[1]    = float_to_half( p_color.y );
    out[2]    = float_to_half( p_color.z );
    out[3]    = float_to_half( 1.0f );
}

// Real SH basis, orthonormal, in the order used by `environment_common.slang`.
void eval_sh_basis( const Vec3f& p_d, float p_out[9] )
{
    const float x = p_d.x;
    const float y = p_d.y;
    const float z = p_d.z;
    p_out[0]      = 0.28209479177387814f;
    p_out[1]      = 0.4886025119029199f * y;
    p_out[2]      = 0.4886025119029199f * z;
    p_out[3]      = 0.4886025119029199f * x;
    p_out[4]      = 1.0925484305920792f * x * y;
    p_out[5]      = 1.0925484305920792f * y * z;
    p_out[6]      = 0.31539156525252005f * ( 3.0f * z * z - 1.0f );
    p_out[7]      = 1.0925484305920792f * x * z;
    p_out[8]      = 0.5462742152960396f * ( x * x - y * y );
}

// Projects the equirect radiance to SH and applies the Lambert irradiance/pi
// band factors A_l / pi = (1, 2/3, 1/4).
Array<Vec3f, EnvironmentMap::SH_COEFF_COUNT> project_irradiance_sh(
    const float* p_pixels, int p_width, int p_height
)
{
    Array<Vec3f, EnvironmentMap::SH_COEFF_COUNT> coeffs{};
    const float inv_w      = 1.0f / static_cast<float>( p_width );
    const float inv_h      = 1.0f / static_cast<float>( p_height );
    const float d_phi      = 2.0f * PI * inv_w;
    const float d_theta    = PI * inv_h;

    for (int y = 0; y < p_height; ++y) {
        const float v     = ( static_cast<float>( y ) + 0.5f ) * inv_h;
        const float theta = v * PI;
        const float sin_theta = std::sin( theta );
        const float cos_theta = std::cos( theta );
        const float dw    = d_phi * d_theta * sin_theta;

        for (int x = 0; x < p_width; ++x) {
            const float u     = ( static_cast<float>( x ) + 0.5f ) * inv_w;
            const float phi   = ( u - 0.5f ) * 2.0f * PI;
            const Vec3f dir( sin_theta * std::cos( phi ), cos_theta, sin_theta * std::sin( phi ) );

            const size_t idx = ( static_cast<size_t>( y ) * p_width + x ) * 4;
            const Vec3f radiance( p_pixels[idx], p_pixels[idx + 1], p_pixels[idx + 2] );

            float basis[9];
            eval_sh_basis( dir, basis );
            for (size_t i = 0; i < EnvironmentMap::SH_COEFF_COUNT; ++i)
                coeffs[i] += radiance * ( basis[i] * dw );
        }
    }

    static constexpr float BAND_FACTORS[3] = { 1.0f, 2.0f / 3.0f, 0.25f };
    for (size_t i = 0; i < 9; ++i) {
        const float band = i == 0 ? BAND_FACTORS[0] : ( i < 4 ? BAND_FACTORS[1] : BAND_FACTORS[2] );
        coeffs[i] *= band;
    }
    return coeffs;
}

float radical_inverse_vdc( uint32_t p_bits )
{
    p_bits = ( p_bits << 16u ) | ( p_bits >> 16u );
    p_bits = ( ( p_bits & 0x55555555u ) << 1u ) | ( ( p_bits & 0xAAAAAAAAu ) >> 1u );
    p_bits = ( ( p_bits & 0x33333333u ) << 2u ) | ( ( p_bits & 0xCCCCCCCCu ) >> 2u );
    p_bits = ( ( p_bits & 0x0F0F0F0Fu ) << 4u ) | ( ( p_bits & 0xF0F0F0F0u ) >> 4u );
    p_bits = ( ( p_bits & 0x00FF00FFu ) << 8u ) | ( ( p_bits & 0xFF00FF00u ) >> 8u );
    return static_cast<float>( p_bits ) * 2.3283064365386963e-10f;
}

Vec3f importance_sample_ggx( uint32_t p_i, uint32_t p_count, const Vec3f& p_n, float p_roughness )
{
    const Vec2f xi = Vec2f(
        static_cast<float>( p_i ) / static_cast<float>( p_count ), radical_inverse_vdc( p_i )
    );
    const float alpha = p_roughness * p_roughness;
    const float phi   = 2.0f * PI * xi.x;
    const float cos_theta = std::sqrt( ( 1.0f - xi.y ) / ( 1.0f + ( alpha * alpha - 1.0f ) * xi.y ) );
    const float sin_theta = std::sqrt( std::max( 0.0f, 1.0f - cos_theta * cos_theta ) );

    const Vec3f h_local( std::cos( phi ) * sin_theta, std::sin( phi ) * sin_theta, cos_theta );
    const Vec3f up   = std::fabs( p_n.y ) < 0.999f ? Vec3f( 0.0f, 1.0f, 0.0f ) : Vec3f( 1.0f, 0.0f, 0.0f );
    const Vec3f t    = up.cross( p_n ).normalize();
    const Vec3f b    = p_n.cross( t );
    return ( t * h_local.x + b * h_local.y + p_n * h_local.z ).normalize();
}

Vec3f prefilter_direction(
    const Vec3f& p_dir, float p_roughness, const EquirectPyramid& p_pyramid, uint32_t p_samples
)
{
    if (p_roughness <= 0.0f) {
        float u, v;
        direction_to_equirect( p_dir, u, v );
        const Vec4f c = p_pyramid.sample( u, v, 0.0f );
        return Vec3f( c.x, c.y, c.z );
    }

    const Vec3f n = p_dir;
    const Vec3f v = n;
    const float alpha  = p_roughness * p_roughness;
    const float alpha2 = alpha * alpha;
    const float sa_texel = 4.0f * PI / ( static_cast<float>( p_pyramid.base_width ) *
                                         static_cast<float>( p_pyramid.base_height ) );

    Vec3f accum( 0.0f, 0.0f, 0.0f );
    float weight_sum = 0.0f;

    for (uint32_t i = 0; i < p_samples; ++i) {
        const Vec3f h = importance_sample_ggx( i, p_samples, n, p_roughness );
        const float v_dot_h = std::max( v.dot( h ), 0.0f );
        const Vec3f l       = ( h * ( 2.0f * v_dot_h ) - v ).normalize();
        const float n_dot_l = std::max( n.dot( l ), 0.0f );
        if (n_dot_l <= 0.0f)
            continue;

        const float n_dot_h = std::max( n.dot( h ), 0.0f );
        const float denom   = n_dot_h * n_dot_h * ( alpha2 - 1.0f ) + 1.0f;
        const float d       = alpha2 / ( PI * denom * denom );
        const float pdf     = d * n_dot_h / ( 4.0f * std::max( v_dot_h, 1e-4f ) ) + 1e-4f;
        const float sa_sample = 1.0f / ( static_cast<float>( p_samples ) * pdf + 1e-4f );
        const float mip_level = 0.5f * std::log2( sa_sample / sa_texel );

        float u, vv;
        direction_to_equirect( l, u, vv );
        const Vec4f sample = p_pyramid.sample( u, vv, mip_level );
        accum += Vec3f( sample.x, sample.y, sample.z ) * n_dot_l;
        weight_sum += n_dot_l;
    }

    if (weight_sum <= 0.0f)
        return Vec3f( 0.0f, 0.0f, 0.0f );
    return accum * ( 1.0f / weight_sum );
}

uint32_t round_down_pow2( uint32_t p_value )
{
    if (p_value == 0)
        return 1;
    uint32_t result = 1;
    while (( result << 1 ) <= p_value)
        result <<= 1;
    return result;
}

uint32_t read_u32_option( const Var& p_data, StringView p_name, uint32_t p_default )
{
    const Var* value = p_data.member( p_name );
    if (!value || !value->is_number())
        return p_default;
    const double number = value->as_number( static_cast<double>( p_default ) );
    if (number <= 0.0)
        return p_default;
    return static_cast<uint32_t>( number );
}

} // namespace

StringView EnvironmentMapCompiler::get_resource_name() const
{
    return "EnvironmentMap";
}

ResourceTypeId EnvironmentMapCompiler::get_resource_type() const
{
    return EnvironmentMap::get_static_resource_type();
}

bool EnvironmentMapCompiler::is_handling_extension( StringView p_ext ) const
{
    if (is_raw_texture_extension( p_ext ))
        return true;
    String lower( p_ext );
    std::transform( lower.begin(), lower.end(), lower.begin(), []( unsigned char p_c ) {
        return static_cast<char>( std::tolower( p_c ) );
    } );
    return StringView( lower ) == ".hdr";
}

Error EnvironmentMapCompiler::compile_impl( const ResourceCompileContext& p_ctx ) const
{
    ImageImportOptions options;
    const Var& data = p_ctx.get_descriptor()->get_data();
    if (Error err = parse_image_import_options( data, options ); NC_FAILED( err ))
        return err;

    DecodedImageF32 source;
    if (NC_FAILED( load_image_rgba_linear_f32( p_ctx.get_input_path(), source, options ) )) {
        NC_LOG_ERROR_C( log::IO, "Failed decoding environment source '{}'", p_ctx.get_input_path().string() );
        return Error::FAIL;
    }
    if (source.width < 8 || source.height < 4) {
        NC_LOG_ERROR_C( log::IO, "Environment source too small: {}x{}", source.width, source.height );
        return Error::FAIL;
    }

    const uint32_t face_size = round_down_pow2(
        read_u32_option( data, "face_size", DEFAULT_FACE_SIZE )
    );
    const uint32_t prefilter_face_size = std::min(
        face_size, round_down_pow2( read_u32_option( data, "prefilter_face_size", DEFAULT_PREFILTER_FACE_SIZE ) )
    );
    const uint32_t prefilter_samples = std::clamp(
        read_u32_option( data, "prefilter_samples", DEFAULT_PREFILTER_SAMPLES ), 16u, MAX_PREFILTER_SAMPLES
    );

    uint32_t prefilter_mips = 1;
    for (uint32_t s = prefilter_face_size; s > 1; s >>= 1)
        ++prefilter_mips;

    const float* base_pixels = reinterpret_cast<const float*>( source.rgba.data() );
    EquirectPyramid pyramid;
    pyramid.build( base_pixels, source.width, source.height );

    NC_LOG_INFO_C(
        log::IO,
        "Environment '{}': {}x{} linear source -> radiance {}px, prefilter {}px x{} mips ({} samples)",
        p_ctx.get_input_path().string(), source.width, source.height, face_size, prefilter_face_size,
        prefilter_mips, prefilter_samples
    );

    // -- Radiance cube (RGBA16F, one mip) ------------------------------------
    const size_t radiance_face_bytes = static_cast<size_t>( face_size ) * face_size * 8;
    Blob radiance;
    radiance.resize( radiance_face_bytes * 6 );

    for (int face = 0; face < 6; ++face) {
        std::byte* dst = radiance.data() + static_cast<size_t>( face ) * radiance_face_bytes;
        for (uint32_t y = 0; y < face_size; ++y) {
            for (uint32_t x = 0; x < face_size; ++x) {
                const float u = ( 2.0f * ( static_cast<float>( x ) + 0.5f ) ) / static_cast<float>( face_size ) - 1.0f;
                const float v = 1.0f - ( 2.0f * ( static_cast<float>( y ) + 0.5f ) ) / static_cast<float>( face_size );
                const Vec3f dir = get_face_direction( face, u, v ).normalize();

                float eu, ev;
                direction_to_equirect( dir, eu, ev );
                const Vec4f c = pyramid.sample( eu, ev, 0.0f );

                const size_t idx = ( static_cast<size_t>( y ) * face_size + x ) * 8;
                write_half_rgba( dst + idx, Vec3f( c.x, c.y, c.z ) );
            }
        }
    }

    // -- GGX prefiltered specular cube (RGBA16F, face-major, mip-ascending) --
    size_t prefilter_total = 0;
    for (int face = 0; face < 6; ++face) {
        for (uint32_t mip = 0; mip < prefilter_mips; ++mip) {
            const uint32_t size = std::max( 1u, prefilter_face_size >> mip );
            prefilter_total += static_cast<size_t>( size ) * size * 8;
        }
    }
    Blob prefiltered;
    prefiltered.resize( prefilter_total );
    size_t write_offset = 0;

    for (int face = 0; face < 6; ++face) {
        for (uint32_t mip = 0; mip < prefilter_mips; ++mip) {
            const uint32_t size    = std::max( 1u, prefilter_face_size >> mip );
            const float roughness  = prefilter_mips > 1
                                         ? static_cast<float>( mip ) / static_cast<float>( prefilter_mips - 1 )
                                         : 0.0f;

            for (uint32_t y = 0; y < size; ++y) {
                for (uint32_t x = 0; x < size; ++x) {
                    const float u = ( 2.0f * ( static_cast<float>( x ) + 0.5f ) ) / static_cast<float>( size ) - 1.0f;
                    const float v = 1.0f - ( 2.0f * ( static_cast<float>( y ) + 0.5f ) ) / static_cast<float>( size );
                    const Vec3f dir = get_face_direction( face, u, v ).normalize();

                    const Vec3f color = mip == 0
                                            ? prefilter_direction( dir, 0.0f, pyramid, prefilter_samples )
                                            : prefilter_direction( dir, roughness, pyramid, prefilter_samples );
                    const size_t idx  = ( static_cast<size_t>( y ) * size + x ) * 8;
                    write_half_rgba( prefiltered.data() + write_offset + idx, color );
                }
            }
            write_offset += static_cast<size_t>( size ) * size * 8;
        }
    }

    // -- SH9 irradiance / pi --------------------------------------------------
    const Array<Vec3f, EnvironmentMap::SH_COEFF_COUNT> sh =
        project_irradiance_sh( base_pixels, source.width, source.height );

    auto env = Ref<EnvironmentMap>::create();
    env->set_radiance( face_size, radiance.data(), radiance.size() );
    env->set_prefiltered( prefilter_face_size, prefilter_mips, prefiltered.data(), prefiltered.size() );
    env->set_irradiance_sh( sh );

    ResourceHeader header( env->get_version(), env->get_resource_type(), p_ctx.get_resource_hash() );
    p_ctx.get_descriptor()->get_install_dependencies( header.install_dependencies );

    return save_resource( env, p_ctx, header );
}

} // namespace nc::tools
