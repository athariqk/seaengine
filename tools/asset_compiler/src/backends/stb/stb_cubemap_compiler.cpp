#include "stb_cubemap_compiler.h"

#include <stb_image.h>

#include <ncore/runtime/resources/cubemap.h>
#include <ncore/utils/log.h>

namespace nc {

NC_IMPLEMENT_CLASS( StbCubemapCompiler, IAssetFormatCompiler )

StringView StbCubemapCompiler::get_format_name() const
{
    return "CubeMap";
}

bool StbCubemapCompiler::is_handling_extension( StringView ext ) const
{
    return ext == ".equirect";
}

Error StbCubemapCompiler::compile( const FileSystemPath& p_input, Ref<IResource>& p_out, AssetImportContext ctx )
{
    ( void ) ctx;

    int width       = 0;
    int height      = 0;
    int channels    = 0;
    stbi_uc* pixels = stbi_load( p_input.string().c_str(), &width, &height, &channels, 4 );
    if (!pixels) {
        NC_LOG_ERROR_C( log::IO, "Failed importing equirect image, reason: {}", stbi_failure_reason() );
        return Error::FAIL;
    }

    if (width < 4 || height < 2) {
        NC_LOG_ERROR_C( log::IO, "Equirect image too small: {}x{}", width, height );
        stbi_image_free( pixels );
        return Error::FAIL;
    }

    auto equirect = Ref<Image>::create();
    equirect->set_dimension( width, height );
    equirect->set_data( pixels );
    stbi_image_free( pixels );

    p_out = Ref<CubeMap>::create( equirect, static_cast<uint32_t>( width ) / 4u );
    return Error::OK;
}

} // namespace nc
