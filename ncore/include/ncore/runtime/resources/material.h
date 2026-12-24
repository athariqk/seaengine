// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: material.h

#pragma once

#include <ncore/types/variant.h>

#include "shader.h"

namespace nc {

/**
 * @brief One reflected parameter of a material's binding set.
 *
 * A material parameter is either a uniform (a value inside the material's
 * constant buffer) or a texture. Which one it is comes from the shader
 * reflection.
 */
struct MaterialParam {
    enum class Kind : uint8_t {
        UNIFORM, // a value inside the g_Material constant buffer
        TEXTURE, // a texture (or texture array/cube) binding
    };

    Kind kind = Kind::UNIFORM;
    /**
     * @brief Reflected parameter name (base name only for nested structs).
     */
    String name;

    // Editor presentation, copied from the shader reflection.
    String header;
    gfx::ParamWidget widget = gfx::ParamWidget::DEFAULT;
    float range_min         = 0.0f;
    float range_max         = 0.0f;

    // UNIFORM
    uint32_t offset                     = 0; // byte offset inside the material's parameter block
    uint32_t size                       = 0; // byte size of the whole field (all array elements)
    uint32_t stride                     = 0; // GPU element stride (std140 may pad it out)
    uint32_t array_size                 = 1;
    gfx::ParameterType type             = gfx::ParameterType::UNKNOWN;
    const types::TypeInfo* element_type = nullptr;

    // TEXTURE
    gfx::ResourceType resource_type = gfx::ResourceType::CONSTANT_BUFFER;

    // Staged value. For UNIFORM parameters this is the value or a tightly-packed
    // array of values; for TEXTURE parameters it is the staged RID.
    TypedVar value;
    RID texture_rid       = RID::INVALID; // TEXTURE: RID staged by set_param()
    RID bound_texture_rid = RID::INVALID; // last RID handed to the _renderer

    bool is_texture() const noexcept
    {
        return kind == Kind::TEXTURE;
    }

    /**
     * @brief Number of array elements currently staged (1 for a scalar).
     */
    uint32_t value_count() const noexcept
    {
        return kind == Kind::UNIFORM && value.has_value() ? static_cast<uint32_t>( value.count() ) : 0;
    }
};

/**
 * @brief Material is a MaterialShader instance with bound textures and uniform values.
 */
class NCAPI Material : public IResource {
    NCLASS( Material, IResource )
    NRESOURCE( "nmat", 1 )

public:
    Material() = default;
    ~Material() override;

    RID install( AppContext& p_app_ctx ) override;
    void on_loaded() override;

    /**
     * @brief Keep the bound shader across a hot reload.
     *
     * The shader is a live dependency, not serialized state; the generic
     * refresh would reset it.
     */
    bool refresh_from( IResource* p_source ) override;

    void set_shader( const Ref<MaterialShader>& p_shader );
    Ref<MaterialShader> get_shader() const;

    /**
     * @brief Set a reflected material parameter (upsert).
     *
     * @param p_name  Reflected parameter name.
     * @param p_value Value or texture RID, boxed by the caller.
     */
    void set_param( StringView p_name, const TypedVar& p_value );

    /**
     * @brief Resolve a reflected parameter by name.
     *
     * @return The staged value of the parameter, or an invalid TypedVar when the shader
     * does not declare the parameter. Invalidated by set_shader().
     */
    TypedVar get_param( StringView p_name ) const;

    Span<const MaterialParam> get_params() const NC_LIFETIME_BOUND
    {
        return param_layout;
    }

    void set_draw_mode( gfx::FillMode p_mode );
    gfx::FillMode get_draw_mode() const;

private:
    static constexpr size_t NOT_FOUND = static_cast<size_t>( -1 );
    /**
     * @brief Constant-buffer blocks must start on a 256-byte boundary.
     */
    static constexpr uint32_t PARAM_BUFFER_ALIGNMENT = 256;

    size_t index_of( StringView p_name ) const;

    void rebuild_layout();
    void release() override;

    /**
     * @brief Resolve a texture parameter's staged handle.
     *
     * Accepts either a boxed RID or a Ref<T> handle (TypedVar boxes the Ref<T>
     * itself, keeping the pointee alive). A Ref<T> contributes the resource's
     * prepared RID, so the caller must have prepared it first.
     */
    RID resolve_texture_rid( const TypedVar& p_value );
    /**
     * @brief Map a reflected shader uniform type onto a registered ncore type.
     *
     * Returns null for types we have no reflection counterpart for (packed formats,
     * half floats, integer vectors beyond Vec2i, ...). Such a parameter is skipped.
     */
    const types::TypeInfo* type_of( gfx::ParameterType p_type );
    /**
     * @brief Whether a reflected binding-space-1 parameter is a texture slot.
     */
    bool is_texture_param( gfx::ResourceType p_type );

private:
    NC_PROPERTY( GET( get_shader ) | SET( set_shader ) )
    Ref<MaterialShader> shader;

    NC_PROPERTY( GET( get_draw_mode ) | SET( set_draw_mode ) )
    gfx::FillMode draw_mode = gfx::FillMode::SOLID;

    DynamicArray<MaterialParam> param_layout;
    uint32_t param_buffer_size = 0;
    bool param_dirty           = false;
    bool texture_dirty         = false;

    RenderService* renderer  = nullptr;
    uint32_t shader_revision = 0;
    uint32_t layout_revision = 0;
};

} // namespace nc
