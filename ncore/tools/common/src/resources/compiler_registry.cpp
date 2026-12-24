// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: tools/common/src/resources/compiler_registry.cpp

#include <ncore/utils/assert.h>
#include <ncore/utils/log.h>
#include <ncore_tools/resources/compiler_registry.h>
#include <ncore_tools/resources/compilers/environment_map_compiler.h>
#include <ncore_tools/resources/compilers/material_shader_compiler.h>
#include <ncore_tools/resources/compilers/shader_compiler.h>
#include <ncore_tools/resources/compilers/stb_image_compiler.h>
#include <ncore_tools/resources/compilers/texture2d_compiler.h>
#include <ncore_tools/resources/compilers/truetype_font_compiler.h>

namespace nc::tools {

NC_IMPLEMENT_CLASS( ResourceCompilerRegistry, Object )

ResourceCompilerRegistry::ResourceCompilerRegistry()
{
    _num_compilers = 0;
    for (auto& compiler : _compilers)
        compiler = nullptr;

    register_compiler<StbImageCompiler>();
    register_compiler<EnvironmentMapCompiler>();
    register_compiler<ShaderCompiler>();
    register_compiler<MaterialShaderCompiler>();
    register_compiler<TrueTypeFontCompiler>();
    register_compiler<Texture2dCompiler>();
}

void ResourceCompilerRegistry::register_compiler( const Ref<IResourceCompiler>& p_compiler )
{
    NC_FAIL_MSG_RET( _num_compilers < MAX_COMPILERS, "Reached number of max compilers, won't register" );
    if (!p_compiler)
        return;

    _compilers[_num_compilers++] = p_compiler;
}

Ref<IResourceCompiler> ResourceCompilerRegistry::find_compiler( StringView p_name ) const
{
    for (int i = 0; i < _num_compilers; ++i) {
        const Ref<IResourceCompiler>& compiler = _compilers[i];
        if (!compiler || compiler->get_resource_name() != p_name)
            continue;
        return compiler;
    }
    return nullptr;
}

Span<const Ref<IResourceCompiler>> ResourceCompilerRegistry::get_registered_compilers() const
{
    return { _compilers.data(), static_cast<size_t>( _num_compilers ) };
}

bool ResourceCompilerRegistry::recognizes_extension( StringView p_extension ) const
{
    for (int i = 0; i < _num_compilers; ++i) {
        const Ref<IResourceCompiler>& compiler = _compilers[i];
        if (!compiler || !compiler->is_handling_extension( p_extension ))
            continue;
        return true;
    }
    return false;
}

} // namespace nc::tools
