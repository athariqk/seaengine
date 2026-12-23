// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: stb_cubemap_compiler.cpp

#include <utility>

#include <ncore/runtime/resources/cubemap.h>
#include <ncore/runtime/resources/image.h>
#include <ncore/services/io/resource_header.h>
#include <ncore/utils/log.h>
#include <ncore_tools/resources/compiler_context.h>
#include <ncore_tools/resources/compilers/stb_cubemap_compiler.h>
#include <ncore_tools/resources/compilers/stb_image_load.h>

namespace nc::tools {

NC_IMPLEMENT_CLASS( StbCubemapCompiler, IResourceCompiler )

StringView StbCubemapCompiler::get_resource_name() const
{
    return "CubeMap";
}

ResourceTypeId StbCubemapCompiler::get_resource_type() const
{
    return CubeMap::get_static_resource_type();
}

bool StbCubemapCompiler::is_handling_extension( StringView p_ext ) const
{
    return is_raw_texture_extension( p_ext );
}

Error StbCubemapCompiler::compile_impl( const ResourceCompileContext& p_ctx ) const
{
    ImageImportOptions options;
    if (Error err = parse_image_import_options( p_ctx.get_descriptor()->get_data(), options ); NC_FAILED( err ))
        return err;

    DecodedImage decoded;
    if (NC_FAILED( load_image_rgba8_srgb( p_ctx.get_input_path(), decoded, options ) )) {
        NC_LOG_ERROR_C( log::IO, "Failed decoding cubemap source '{}'", p_ctx.get_input_path().string() );
        return Error::FAIL;
    }

    if (decoded.width < 4 || decoded.height < 2) {
        NC_LOG_ERROR_C( log::IO, "Equirect image too small: {}x{}", decoded.width, decoded.height );
        return Error::FAIL;
    }

    auto equirect = Ref<Image>::create();
    equirect->set_dimension( decoded.width, decoded.height );
    equirect->set_data( decoded.rgba.data() );

    auto cubm = Ref<CubeMap>::create( equirect, static_cast<uint32_t>( decoded.width ) / 4u );

    ResourceHeader header( cubm->get_version(), cubm->get_resource_type(), p_ctx.get_resource_hash() );
    p_ctx.get_descriptor()->get_install_dependencies( header.install_dependencies );

    return save_resource( cubm, p_ctx, header );
}

} // namespace nc::tools
