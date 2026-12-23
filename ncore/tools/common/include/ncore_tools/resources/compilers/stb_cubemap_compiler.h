// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: ncore_tools/resources/compilers/stb_cubemap_compiler.h

#pragma once

#include <ncore_tools/resources/compiler.h>

namespace nc::tools {

/**
 * @brief Compiles an equirectangular panorama into a CubeMap resource.
 *
 * The expensive equirect -> 6-face conversion runs offline here, so the runtime only
 * deserializes and uploads the precomputed faces.
 */
class StbCubemapCompiler : public IResourceCompiler {
    NCLASS( StbCubemapCompiler, IResourceCompiler )

public:
    StringView get_resource_name() const override;
    ResourceTypeId get_resource_type() const override;
    bool is_handling_extension( StringView p_ext ) const override;

protected:
    Error compile_impl( const ResourceCompileContext& p_ctx ) const override;
};

} // namespace nc::tools
