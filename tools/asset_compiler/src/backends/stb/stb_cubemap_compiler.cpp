#include "stb_cubemap_compiler.h"

#include "stb_image_load.h"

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

    DecodedImage decoded;
    if (NC_FAILED( load_image_rgba8_srgb( p_input, decoded ) ))
        return Error::FAIL;

    if (decoded.width < 4 || decoded.height < 2) {
        NC_LOG_ERROR_C( log::IO, "Equirect image too small: {}x{}", decoded.width, decoded.height );
        return Error::FAIL;
    }

    auto equirect = Ref<Image>::create();
    equirect->set_dimension( decoded.width, decoded.height );
    equirect->set_data( decoded.rgba.data() );

    p_out = Ref<CubeMap>::create( equirect, static_cast<uint32_t>( decoded.width ) / 4u );
    return Error::OK;
}

} // namespace nc
