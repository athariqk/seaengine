// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: material_shader_compiler.h

#pragma once

#include <ncore_tools/resources/compilers/slang_compiler_base.h>

namespace nc::tools {

/**
 * @brief Compiles a Slang material source (material struct + optional entry
 * points) into a MaterialShader resource.
 */
class MaterialShaderCompiler : public SlangCompilerBase {
    NCLASS( MaterialShaderCompiler, SlangCompilerBase )

public:
    StringView get_resource_name() const override;
    ResourceTypeId get_resource_type() const override;

protected:
    Error compile_impl( const ResourceCompileContext& p_ctx ) const override;
};

} // namespace nc::tools
