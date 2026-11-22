#pragma once

#include <asset_format_compiler.h>

namespace nc {

/**
 * @brief Compiles an equirectangular panorama (.equirect) into a CubeMap resource.
 *
 * The expensive equirect -> 6-face conversion runs offline here, so the runtime only
 * deserializes and uploads the precomputed faces.
 */
class StbCubemapCompiler : public IAssetFormatCompiler {
    NCLASS( StbCubemapCompiler, IAssetFormatCompiler )

public:
    StringView get_format_name() const override;
    bool is_handling_extension( StringView ext ) const override;

    Error compile( const FileSystemPath& p_input, Ref<IResource>& p_out, AssetImportContext ctx ) override;
};

} // namespace nc
