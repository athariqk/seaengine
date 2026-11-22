// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: slang_module_compiler.h

#pragma once

#include <asset_format_compiler.h>

#include <slang.h>

#include <ncore/services/video/renderer/render_type.h>
#include <ncore/services/video/renderer/shader_program_desc.h>

#include <slang-com-ptr.h>

namespace nc {

struct ShaderCompileDesc {
    String module_path;
    bool recreate_session = false;
};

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
    bool is_material                            = false;
    slang::TypeReflection* material_type        = nullptr;
};

class SlangModuleCompiler : public IAssetFormatCompiler {
    NCLASS( SlangModuleCompiler, IAssetFormatCompiler )

public:
    SlangModuleCompiler();
    ~SlangModuleCompiler() override;

    SlangModuleCompiler( const SlangModuleCompiler& )            = delete;
    SlangModuleCompiler& operator=( const SlangModuleCompiler& ) = delete;

    virtual StringView get_format_name() const override;
    bool is_handling_extension( StringView ext ) const override;

    Error compile( const FileSystemPath& p_input, Ref<IResource>& p_out, AssetImportContext p_ctx ) override;

private:
    Error ensure_session( const FileSystemPath& p_source_path, bool recreate_session = false );

    void reflect_fields(
        slang::TypeLayoutReflection* type_layout, uint32_t base_offset, const String& name_prefix,
        uint32_t binding_space, gfx::ShaderStage stage, DynamicArray<ShaderParamField>& out_fields,
        DynamicArray<ShaderParamDesc>& out_params
    );
    void reflect_module_params( slang::ProgramLayout* p_module_layout, ShaderModuleDesc& p_module );

    void reflect_material_attributes( slang::IModule* p_module, MaterialShaderDesc& out_desc );

    /**
     * @brief Reflects all entry - point parameters : varying inputs( vertex attributes ),
     * uniform/push-constant data, and resources/samplers.
     */
    void reflect_entry_point_params(
        slang::EntryPointLayout* ep_layout, gfx::ShaderStage stage, DynamicArray<ShaderParamDesc>& out_params,
        gfx::VertexLayout& out_vert_layout
    );

private:
    Slang::ComPtr<slang::IGlobalSession> global_session;
    Slang::ComPtr<slang::ISession> compile_session;
    HashMap<StringView, slang::IModule*> lib_modules;
    bool session_created = false;

    static constexpr size_t DEFAULT_SEARCH_PATH_COUNT           = 2;
    const char* default_search_paths[DEFAULT_SEARCH_PATH_COUNT] = { "materials", "compute" };
};

} // namespace nc
