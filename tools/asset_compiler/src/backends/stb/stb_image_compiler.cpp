// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: stb_image_compiler.cpp

#include "stb_image_compiler.h"

#include "stb_image_load.h"

#include <ncore/runtime/resources/image.h>
#include <ncore/utils/log.h>

namespace nc {

NC_IMPLEMENT_CLASS( StbImageCompiler, IAssetFormatCompiler )

StringView StbImageCompiler::get_format_name() const
{
    return "Image";
}

bool StbImageCompiler::is_handling_extension( StringView ext ) const
{
    // `.hdr` is deliberately absent: Radiance HDR is 32-bit float and needs a real
    // HDR import path, not the SDR sRGB image resource.
    return ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp" || ext == ".tga" || ext == ".gif" ||
           ext == ".psd" || ext == ".pic" || ext == ".pgm" || ext == ".ppm";
}

Error StbImageCompiler::compile( const FileSystemPath& p_input, Ref<IResource>& p_out, AssetImportContext ctx )
{
    ( void ) ctx;

    DecodedImage decoded;
    if (NC_FAILED( load_image_rgba8_srgb( p_input, decoded ) ))
        return Error::FAIL;

    auto result = Ref<Image>::create();
    result->set_dimension( decoded.width, decoded.height );
    result->set_data( decoded.rgba.data() );
    p_out = result;
    return Error::OK;
}

} // namespace nc
