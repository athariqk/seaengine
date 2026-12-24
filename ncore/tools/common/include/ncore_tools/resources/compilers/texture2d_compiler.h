// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: texture2d_compiler.h

#pragma once

#include <ncore_tools/resources/compiler.h>

namespace nc::tools {

/**
 * @brief Compiles raw images into `Texture2d` artifacts with a CPU-generated
 * mip chain.
 *
 * Import options match `StbImageCompiler` (`flip_y`, `color_space`) plus an
 * optional `mipmaps` boolean (default true). With mipmaps enabled, a full chain
 * down to 1x1 is box-filtered in linear light and stored alongside the base
 * level; `mipmaps = false` emits a single-level texture.
 */
class Texture2dCompiler : public IResourceCompiler {
    NCLASS( Texture2dCompiler, IResourceCompiler )

public:
    StringView get_resource_name() const override;
    ResourceTypeId get_resource_type() const override;
    bool is_handling_extension( StringView p_ext ) const override;

protected:
    Error compile_impl( const ResourceCompileContext& p_ctx ) const override;
};

} // namespace nc::tools
