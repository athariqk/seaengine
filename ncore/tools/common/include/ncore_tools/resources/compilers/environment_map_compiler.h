// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: environment_map_compiler.h

#pragma once

#include <ncore_tools/resources/compiler.h>

namespace nc::tools {

/**
 * @brief Compiles an equirectangular HDR panorama into an EnvironmentMap resource.
 *
 * Does all heavy lifting offline on the CPU: linear-float decode, radiance cube
 * resampling, SH9 irradiance projection, and a GGX-prefiltered specular mip chain.
 * Optional sidecar options: `face_size`, `prefilter_face_size`, `prefilter_samples`.
 */
class EnvironmentMapCompiler : public IResourceCompiler {
    NCLASS( EnvironmentMapCompiler, IResourceCompiler )

public:
    StringView get_resource_name() const override;
    ResourceTypeId get_resource_type() const override;
    bool is_handling_extension( StringView p_ext ) const override;

protected:
    Error compile_impl( const ResourceCompileContext& p_ctx ) const override;
};

} // namespace nc::tools
