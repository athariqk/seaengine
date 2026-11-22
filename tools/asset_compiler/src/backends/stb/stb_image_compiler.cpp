#include "stb_image_compiler.h"

#include <stb_image.h>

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
    return ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp" || ext == ".tga" || ext == ".gif" ||
           ext == ".hdr" || ext == ".psd" || ext == ".pic" || ext == ".pgm" || ext == ".ppm";
}

Error StbImageCompiler::compile( const FileSystemPath& p_input, Ref<IResource>& p_out, AssetImportContext ctx )
{
    ( void ) ctx;

    int width       = 0;
    int height      = 0;
    int channels    = 0;
    stbi_uc* pixels = stbi_load( p_input.string().c_str(), &width, &height, &channels, 4 );

    if (!pixels) {
        NC_LOG_ERROR_C( log::IO, "Failed importing image, reason: {}", stbi_failure_reason() );
        return Error::FAIL;
    }

    auto result = Ref<Image>::create();
    result->set_dimension( width, height );
    result->set_data( pixels );
    stbi_image_free( pixels );

    p_out = result;
    return Error::OK;
}

} // namespace nc
