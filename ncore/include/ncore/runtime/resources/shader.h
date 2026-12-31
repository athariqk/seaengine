// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: shader.h

#pragma once

#include <ncore/io/resource.h>
#include <ncore/graphics/material_desc.h>
#include <ncore/graphics/shader_program_desc.h>

namespace nc {

class RenderDevice;

/**
 * @brief Shader resource represents compiled GPU program(s)
 * or a multi-stage pipeline.
 */
class NCAPI Shader : public IResource {
    NCLASS( Shader, IResource )
    NRESOURCE( "nshd", 1 )

public:
    Shader() = default;
    /**
     * @brief Construct single-stage shader.
     */
    Shader( const ShaderModuleDesc& p_desc );
    /**
     * @brief Construct multi-stage shader.
     */
    Shader( DynamicArray<ShaderModuleDesc> p_stages_desc );
    ~Shader() override;

    size_t get_size_bytes() const override;

    RID install( AppContext& p_app_ctx ) override;

    void on_loaded() override;

    /**
     * @brief Get the shader's entrypoint name.
     */
    StringView get_entry_point( gfx::ShaderStage stage ) const NC_LIFETIME_BOUND;

    /**
     * @brief Get the shader's compiled bytecode.
     */
    Span<const uint32_t> get_bytecode( gfx::ShaderStage stage ) const NC_LIFETIME_BOUND;

    /**
     * @brief Return shader parameter descriptions from all available stages.
     * @return Array view of the reflected parameter descriptions.
     */
    Span<const ShaderParamDesc> get_params() const NC_LIFETIME_BOUND;
    /**
     * @brief Get specific set of shader parameter descriptions from all available stages.
     * @param p_binding_set The shader's binding set.
     * @return Array view of the matching reflected parameter descriptions.
     */
    Span<const ShaderParamDesc> get_param_set( gfx::BindingSet p_binding_set ) const;
    /**
     * @brief Find a shader parameter info by name.
     */
    const ShaderParamDesc* find_param( StringView p_name ) const NC_LIFETIME_BOUND;

    bool has_stage( gfx::ShaderStage stage ) const;
    const ShaderModuleDesc* get_stage_desc( gfx::ShaderStage stage ) const NC_LIFETIME_BOUND;

    /**
     * @brief Get each stage attributes making up this shader.
     */
    Span<const ShaderModuleDesc> get_stages() const NC_LIFETIME_BOUND;

    /**
     * @brief Return the shader stages of this shader as a mask.
     */
    gfx::ShaderStage get_stage_flags() const;

    /**
     * @brief Which render pipeline family this shader is drawn with.
     */
    virtual RenderType get_render_type() const
    {
        return RenderType::SPATIAL;
    }

protected:
    void release() override;

    void build_configs();

    NC_PROPERTY() DynamicArray<ShaderModuleDesc> stages;
    ShaderParamLayout unified_params;
    HashMap<gfx::BindingSet, Span<const ShaderParamDesc>> param_set_lookup;
    HashMap<StringView, size_t> param_name_lookup;

    RenderDevice* _device = nullptr;
};

// --------------------------------------------------------------------------------------

/**
 * @brief MaterialShader is a shader that has been given a specific contract
 * with ncore's material system.
 *
 * Loosely inspired by EsotericaEngine's MaterialShader concept.
 */
class NCAPI MaterialShader : public Shader {
    NCLASS( MaterialShader, Shader )
    NRESOURCE( "nmts", 2 )

public:
    MaterialShader() = default;
    MaterialShader( DynamicArray<ShaderModuleDesc> p_stages_desc ) : Shader( std::move( p_stages_desc ) ) {}
    ~MaterialShader() override = default;

    /**
     * @brief The fixed-function pipeline state this material shader declares.
     */
    MaterialStateDesc get_state() const;

    RenderType get_render_type() const override;

    NC_PROPERTY() RenderType material_type                    = RenderType::SPATIAL;
    NC_PROPERTY() gfx::CullMode cull_mode                     = gfx::CullMode::NONE;
    NC_PROPERTY() bool depth_test                             = false;
    NC_PROPERTY() bool depth_write                            = false;
    NC_PROPERTY() gfx::BlendPreset blend                      = gfx::BlendPreset::ALPHA_BLEND;
    NC_PROPERTY() gfx::MultisampleStateDesc multisample_state = { 1, 0 };
    NC_PROPERTY() gfx::TextureFormat color_format             = gfx::TextureFormat::RGBA8_UNORM_SRGB;
};

} // namespace nc
