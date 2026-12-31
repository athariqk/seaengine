// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: slang_compiler_base.h

#pragma once

#include <slang.h>

#include <ncore/graphics/render_type.h>
#include <ncore/graphics/shader_program_desc.h>
#include <ncore_tools/resources/compiler.h>

#include <slang-com-ptr.h>

namespace nc::tools {

struct MaterialShaderDesc {
    /**
     * @brief Material kind inferred from which interface the material struct implements
     * (ISpatialMaterial -> Spatial, ICanvasMaterial -> Canvas).
     */
    RenderType material_kind                    = RenderType::SPATIAL;
    gfx::CullMode cull_mode                     = gfx::CullMode::NONE;
    bool depth_test                             = false;
    bool depth_write                            = false;
    gfx::BlendPreset blend                      = gfx::BlendPreset::ALPHA_BLEND;
    gfx::MultisampleStateDesc multisample_state = { 1, 0 };
    gfx::TextureFormat color_format             = gfx::TextureFormat::RGBA8_UNORM_SRGB;
    bool is_material                            = false;
    slang::TypeReflection* material_type        = nullptr;
};

/**
 * @brief Shared Slang compilation, reflection and dependency scan for the
 * Shader and MaterialShader compilers.
 */
class SlangCompilerBase : public IResourceCompiler {
    NCLASS( SlangCompilerBase, IResourceCompiler )

public:
    static constexpr size_t DEFAULT_SEARCH_PATH_COUNT                            = 1;
    static constexpr const char* DEFAULT_SEARCH_PATHS[DEFAULT_SEARCH_PATH_COUNT] = {
        "shaders"
    };

public:
    SlangCompilerBase();
    ~SlangCompilerBase() override;

    SlangCompilerBase( const SlangCompilerBase& )            = delete;
    SlangCompilerBase& operator=( const SlangCompilerBase& ) = delete;

    bool is_handling_extension( StringView p_ext ) const override;

    void get_additional_dependencies(
        const PlatformPath& p_source_root, const PlatformPath& p_source_file, DynamicArray<PlatformPath>& p_out
    ) const override;

protected:
    /**
     * @brief Compile the source as a plain Shader or as a MaterialShader.
     *
     * Material compilation reflects the material struct (and falls back to the
     * embedded library entry points when the source defines only a struct).
     */
    Error compile_internal( const ResourceCompileContext& p_ctx, bool p_material ) const;

private:
    struct Session {
        Error status = Error::ERR_NOT_CONFIGURED;
        HashMap<StringView, slang::IModule*> lib_modules;
        Slang::ComPtr<slang::ISession> slang_session;

        Session( const PlatformPath& p_source_path );
        bool is_valid() const;
    };

    void reflect_fields(
        slang::TypeLayoutReflection* p_type_layout, uint32_t p_base_offset, const String& p_name_prefix,
        uint32_t p_binding_space, gfx::ShaderStage p_stage, DynamicArray<ShaderParamField>& p_out_fields,
        DynamicArray<ShaderParamDesc>& p_out_params
    ) const;
    void reflect_module_params( slang::ProgramLayout* p_module_layout, ShaderModuleDesc& p_module ) const;

    void reflect_material_attributes( slang::IModule* p_module, MaterialShaderDesc& p_out_desc ) const;

    /**
     * @brief Reflects all entry - point parameters : varying inputs( vertex attributes ),
     * uniform/push-constant data, and resources/samplers.
     */
    void reflect_entry_point_params(
        slang::EntryPointLayout* p_ep_layout, gfx::ShaderStage p_stage, DynamicArray<ShaderParamDesc>& p_out_params,
        gfx::VertexLayout& p_out_vert_layout
    ) const;
};

} // namespace nc::tools
