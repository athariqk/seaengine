// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: texture2d_compiler.cpp

#include <utility>

#include <ncore/runtime/resources/image.h>
#include <ncore/services/io/resource_header.h>
#include <ncore/utils/log.h>
#include <ncore_tools/resources/compiler_context.h>
#include <ncore_tools/resources/compilers/stb_image_load.h>
#include <ncore_tools/resources/compilers/texture2d_compiler.h>

namespace nc::tools {

NC_IMPLEMENT_CLASS( Texture2dCompiler, IResourceCompiler )

StringView Texture2dCompiler::get_resource_name() const
{
    return "Texture2d";
}

ResourceTypeId Texture2dCompiler::get_resource_type() const
{
    return Texture2d::get_static_resource_type();
}

bool Texture2dCompiler::is_handling_extension( StringView p_ext ) const
{
    return is_raw_texture_extension( p_ext );
}

Error Texture2dCompiler::compile_impl( const ResourceCompileContext& p_ctx ) const
{
    const Var& data = p_ctx.get_descriptor()->get_data();

    ImageImportOptions options;
    if (Error err = parse_image_import_options( data, options ); NC_FAILED( err ))
        return err;

    bool generate_mipmaps = true;
    if (data.is_object()) {
        if (const Var* value = data.member( "mipmaps" )) {
            if (!value->is_bool()) {
                NC_LOG_ERROR_C( log::IO, "Texture2d option 'mipmaps' must be a boolean" );
                return Error::ERR_INVALID_PARAMETER;
            }
            generate_mipmaps = value->as_bool();
        }
    }

    DecodedImage decoded;
    if (NC_FAILED( load_image_rgba8_srgb( p_ctx.get_input_path(), decoded, options ) )) {
        NC_LOG_ERROR_C( log::IO, "Failed decoding texture '{}'", p_ctx.get_input_path().string() );
        return Error::FAIL;
    }

    auto texture = Ref<Texture2d>::create();
    if (generate_mipmaps) {
        Blob chain;
        const uint32_t mip_count =
            generate_mip_chain_rgba8_srgb( decoded.width, decoded.height, decoded.rgba.data(), chain );
        if (mip_count == 0 || chain.empty()) {
            NC_LOG_ERROR_C(
                log::IO, "Failed generating mip chain for texture '{}'", p_ctx.get_input_path().string()
            );
            return Error::FAIL;
        }
        texture->set_mip_data(
            decoded.width, decoded.height, mip_count, chain.data(), chain.size()
        );
        NC_LOG_INFO_C(
            log::IO, "Texture2d '{}': {}x{} RGBA8 sRGB, {} mip levels ({} bytes)", p_ctx.get_input_path().string(),
            decoded.width, decoded.height, mip_count, chain.size()
        );
    } else {
        texture->set_mip_data(
            decoded.width, decoded.height, 1, decoded.rgba.data(), decoded.rgba.size()
        );
        NC_LOG_INFO_C(
            log::IO, "Texture2d '{}': {}x{} RGBA8 sRGB, single level (mipmaps = false, {} bytes)",
            p_ctx.get_input_path().string(), decoded.width, decoded.height, decoded.rgba.size()
        );
    }

    ResourceHeader header( texture->get_version(), texture->get_resource_type(), p_ctx.get_resource_hash() );
    p_ctx.get_descriptor()->get_install_dependencies( header.install_dependencies );

    return save_resource( texture, p_ctx, header );
}

} // namespace nc::tools
