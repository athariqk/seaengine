// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: stb_image_compiler.cpp

#include <utility>

#include <ncore/runtime/resources/image.h>
#include <ncore/services/io/resource_header.h>
#include <ncore/utils/log.h>
#include <ncore_tools/resources/compiler_context.h>
#include <ncore_tools/resources/compilers/stb_image_compiler.h>
#include <ncore_tools/resources/compilers/stb_image_load.h>

namespace nc::tools {

NC_IMPLEMENT_CLASS( StbImageCompiler, IResourceCompiler )

StringView StbImageCompiler::get_resource_name() const
{
    return "Image";
}

ResourceTypeId StbImageCompiler::get_resource_type() const
{
    return Image::get_static_resource_type();
}

bool StbImageCompiler::is_handling_extension( StringView p_ext ) const
{
    return is_raw_texture_extension( p_ext );
}

Error StbImageCompiler::compile_impl( const ResourceCompileContext& p_ctx ) const
{
    ImageImportOptions options;
    if (Error err = parse_image_import_options( p_ctx.get_descriptor()->get_data(), options ); NC_FAILED( err ))
        return err;

    DecodedImage decoded;
    if (NC_FAILED( load_image_rgba8_srgb( p_ctx.get_input_path(), decoded, options ) )) {
        NC_LOG_ERROR_C( log::IO, "Failed decoding image '{}'", p_ctx.get_input_path().string() );
        return Error::FAIL;
    }

    auto image = Ref<Image>::create();
    image->set_dimension( decoded.width, decoded.height );
    image->set_data( decoded.rgba.data() );

    ResourceHeader header( image->get_version(), image->get_resource_type(), p_ctx.get_resource_hash() );
    p_ctx.get_descriptor()->get_install_dependencies( header.install_dependencies );

    return save_resource( image, p_ctx, header );
}

} // namespace nc::tools
