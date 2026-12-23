// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.

#pragma once

#include <ncore/foundation/collection.h>
#include <ncore/services/video/gfx_types.h>
#include <ncore/types/typedb.h>

#include "render_type.h"

namespace nc {

/**
 * @brief One reflected field of a shader uniform block.
 */
struct NCAPI ShaderParamField {
    NC_PROPERTY() String qualified_name; // e.g. "g_Material.diffuse_color"
    NC_PROPERTY() String base_name;      // e.g. "diffuse_color"
    NC_PROPERTY() uint32_t offset;
    NC_PROPERTY() uint32_t size;
    NC_PROPERTY() size_t stride;
    NC_PROPERTY() gfx::ParameterType type;
    NC_PROPERTY() uint32_t array_size;
    // Editor presentation, from Slang custom attributes on the uniform.
    NC_PROPERTY() gfx::ParamWidget widget = gfx::ParamWidget::DEFAULT;
    NC_PROPERTY() float range_min         = 0.0f;
    NC_PROPERTY() float range_max         = 0.0f;
    NC_PROPERTY() String header;
};

/**
 * @brief A reflected shader parameter (uniform block, texture, sampler, varying...).
 */
struct NCAPI ShaderParamDesc {
    NC_PROPERTY() String qualified_name;
    NC_PROPERTY() String base_name;
    NC_PROPERTY() String semantic_name;
    NC_PROPERTY() gfx::ResourceType resource_type        = gfx::ResourceType::CONSTANT_BUFFER;
    NC_PROPERTY() gfx::ParameterType param_type          = gfx::ParameterType::UNKNOWN;
    NC_PROPERTY() gfx::ResourceFlags flags               = gfx::ResourceFlags::NONE;
    NC_PROPERTY() gfx::ResourceCpuAccessFlags cpu_access = gfx::ResourceCpuAccessFlags::READ;
    NC_PROPERTY() gfx::BindingSet binding_space          = 0; // or "set" in Vulkan terms.
    NC_PROPERTY() uint32_t binding_idx                   = 0; // the "binding/register" on the binding_space.
    NC_PROPERTY() uint32_t location                      = 0; // relevant only for the varying_input resource type.
    NC_PROPERTY() size_t offset                          = 0;
    NC_PROPERTY() size_t element_stride                  = 0;
    NC_PROPERTY() size_t total_size_bytes                = 0;
    NC_PROPERTY() DynamicArray<ShaderParamField> fields;
    NC_PROPERTY() gfx::ShaderStage stage_mask = gfx::ShaderStage::NONE; // bitmask of all stages using this param.
};

using ShaderParamLayout = DynamicArray<ShaderParamDesc>;

/**
 * @brief One compiled shader stage of a program.
 */
struct NCAPI ShaderModuleDesc {
    NC_PROPERTY() String name;
    NC_PROPERTY() gfx::ShaderStage stage;
    NC_PROPERTY() String entrypoint;
    NC_PROPERTY() DynamicArray<uint32_t> bytecode;
    NC_PROPERTY() ShaderParamLayout params;
    NC_PROPERTY() gfx::VertexLayout vert_layout;
    NC_PROPERTY() uint32_t num_threads_x = 1;
    NC_PROPERTY() uint32_t num_threads_y = 1;
    NC_PROPERTY() uint32_t num_threads_z = 1;
};

/**
 * @brief Description of a GPU shader program which has one or more stages.
 */
struct NCAPI ShaderProgramDesc {
    StringView debug_name;
    Span<const ShaderModuleDesc> modules;
    /// Already unified across stages (one entry per parameter name/set).
    Span<const ShaderParamDesc> params;
    RenderType render_type = RenderType::SPATIAL;
};

} // namespace nc
