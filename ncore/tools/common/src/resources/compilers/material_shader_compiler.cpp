// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: material_shader_compiler.cpp

#include <ncore/runtime/resources/shader.h>
#include <ncore_tools/resources/compilers/material_shader_compiler.h>

namespace nc::tools {

NC_IMPLEMENT_CLASS( MaterialShaderCompiler, SlangCompilerBase )

StringView MaterialShaderCompiler::get_resource_name() const
{
    return "MaterialShader";
}

ResourceTypeId MaterialShaderCompiler::get_resource_type() const
{
    return MaterialShader::get_static_resource_type();
}

Error MaterialShaderCompiler::compile_impl( const ResourceCompileContext& p_ctx ) const
{
    return compile_internal( p_ctx, true );
}

} // namespace nc::tools
