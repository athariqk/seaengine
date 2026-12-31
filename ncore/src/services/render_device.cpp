// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: render_device.cpp

#include <algorithm>
#include <cstring>
#include <format>

#include <backends/diligent/gfx_diligent.h>

#include <ncore/graphics/gfx_interface.h>
#include <ncore/graphics/vertex_format.h>
#include <ncore/services/render_device.h>
#include <ncore/utils/assert.h>
#include <ncore/utils/log.h>
#include <ncore/utils/profiler.h>

#pragma push_macro( "OPAQUE" )
#pragma push_macro( "NONE" )
#undef OPAQUE
#undef NONE

namespace nc {

// ---------------------------------------------------------------------------

bool RenderDevice::PSOKey::operator==( const PSOKey& o ) const
{
    if (flags != o.flags)
        return false;
    if (vs != o.vs)
        return false;
    if (ps != o.ps)
        return false;
    if (cs != o.cs)
        return false;
    if (vertex_layout.size() != o.vertex_layout.size())
        return false;
    for (size_t i = 0; i < vertex_layout.size(); ++i) {
        auto& a = vertex_layout[i];
        auto& b = o.vertex_layout[i];
        if (a.location != b.location)
            return false;
        if (a.buffer_slot != b.buffer_slot)
            return false;
        if (a.type != b.type)
            return false;
        if (a.normalized != b.normalized)
            return false;
        if (a.relative_offset != b.relative_offset)
            return false;
        if (a.stride != b.stride)
            return false;
        if (a.frequency != b.frequency)
            return false;
        if (a.instance_step_rate != b.instance_step_rate)
            return false;
    }
    if (res_signatures.size() != o.res_signatures.size())
        return false;
    for (size_t i = 0; i < res_signatures.size(); ++i) {
        if (res_signatures[i] != o.res_signatures[i])
            return false;
    }
    return true;
}

RenderDevice::RenderDevice() = default;

RenderDevice::~RenderDevice()
{
    shutdown();
}

Error RenderDevice::init( const Ref<ConfigFile>& p_cfg_file )
{
    if (_gfx_api)
        return Error::OK;

    _gfx_api = std::make_unique<DiligentGfxImpl>();
    _gfx_api->load_pso_cache();
    return Error::OK;
}

RID RenderDevice::texture_2d_create( const Texture2DDesc& p_desc, bool p_updatable )
{
    NC_VERIFY( _gfx_api );

    const bool updatable       = p_updatable || p_desc.updatable;
    const uint32_t mip_count   = p_desc.mip_count > 0 ? p_desc.mip_count : 1u;
    const uint32_t bytes_texel = gfx::bytes_per_texel( p_desc.format );

    gfx::TextureDesc desc{};
    desc.debug_name      = p_desc.debug_name;
    desc.format          = p_desc.format;
    desc.dimension       = gfx::ResourceDimension::DIM_2D;
    desc.usage           = updatable ? gfx::ResourceUsage::DEFAULT : gfx::ResourceUsage::IMMUTABLE;
    desc.cpu_access_mask = updatable ? gfx::ResourceCpuAccessFlags::WRITE : gfx::ResourceCpuAccessFlags::NONE;
    desc.width           = p_desc.width;
    desc.height          = p_desc.height;
    desc.mip_levels      = mip_count;
    desc.array_size      = 1;

    if (!p_desc.data.empty()) {
        uint32_t mip_width  = p_desc.width;
        uint32_t mip_height = p_desc.height;
        size_t offset       = 0;
        for (uint32_t mip = 0; mip < mip_count; ++mip) {
            const size_t mip_bytes = static_cast<size_t>( mip_width ) * mip_height * bytes_texel;
            gfx::TextureDataDesc subres{};
            if (bytes_texel > 0 && offset + mip_bytes <= p_desc.data.size()) {
                subres.pixels    = p_desc.data.data() + offset;
                subres.row_pitch = mip_width * bytes_texel;
            }
            desc.subresources.emplace_back( subres );
            offset += mip_bytes;
            mip_width  = std::max( 1u, mip_width >> 1 );
            mip_height = std::max( 1u, mip_height >> 1 );
        }
    }
    return _gfx_api->texture_create( desc );
}

RID RenderDevice::texture_cube_create( const TextureCubeDesc& p_desc )
{
    NC_VERIFY( _gfx_api );

    const uint32_t mip_count   = p_desc.mip_count > 0 ? p_desc.mip_count : 1u;
    const uint32_t bytes_texel = gfx::bytes_per_texel( p_desc.format );

    gfx::TextureDesc desc{};
    desc.debug_name = String( p_desc.debug_name );
    desc.format     = p_desc.format;
    desc.dimension  = gfx::ResourceDimension::DIM_CUBE;
    desc.usage      = gfx::ResourceUsage::IMMUTABLE;
    desc.width      = p_desc.face_size;
    desc.height     = p_desc.face_size;
    desc.array_size = 6;
    desc.mip_levels = mip_count;

    size_t offset = 0;
    for (uint32_t face = 0; face < 6; ++face) {
        for (uint32_t mip = 0; mip < mip_count; ++mip) {
            const uint32_t mip_size = std::max( 1u, p_desc.face_size >> mip );
            const size_t face_bytes = static_cast<size_t>( mip_size ) * mip_size * bytes_texel;
            const bool has_data     = bytes_texel > 0 && offset + face_bytes <= p_desc.faces.size();
            gfx::TextureDataDesc subres{};
            if (has_data) {
                subres.pixels    = p_desc.faces.data() + offset;
                subres.row_pitch = static_cast<uint32_t>( mip_size ) * bytes_texel;
            }
            desc.subresources.emplace_back( subres );
            offset += face_bytes;
        }
    }
    return _gfx_api->texture_create( desc );
}

RID RenderDevice::get_render_pipeline_or_create( const PSOKey& key )
{
    auto hash = PSOKeyHasher()( key ); // TODO: find a way to cache this somehow

    auto it = _pso_cache.find( key );
    if (it != _pso_cache.end()) {
        NC_LOG_TRACE_C(
            log::GRAPHICS, "CACHE HIT render PSO '{}_{}' (rid={})", key.debug_name, hash, it->second.value
        );
        return it->second;
    }

    NC_VERIFY( _gfx_api );

    gfx::RenderPipelineDesc desc;
    desc.debug_name            = key.debug_name;
    desc.render_target_format  = static_cast<gfx::TextureFormat>( ( key.flags >> PSO_RT_FMT_SHIFT ) & 7 );
    desc.depth_stencil_format  = static_cast<gfx::TextureFormat>( ( key.flags >> PSO_DST_FMT_SHIFT ) & 15 );
    desc.primitive_topology    = static_cast<gfx::PrimitiveTopology>( ( key.flags >> PSO_TOPOLOGY_SHIFT ) & 15 );
    desc.vertex_shader         = key.vs;
    desc.pixel_shader          = key.ps;
    desc.vert_layout           = key.vertex_layout;
    desc.resource_signatures   = key.res_signatures;
    desc.rasterizer_state.cull = static_cast<gfx::CullMode>( ( key.flags >> PSO_CULL_SHIFT ) & 3 );
    desc.rasterizer_state.fill = static_cast<gfx::FillMode>( ( key.flags >> PSO_FILL_SHIFT ) & 3 );
    desc.rasterizer_state.scissor_enable = ( key.flags & PSO_SCISSOR ) != 0;
    desc.depth_stencil_state.depth_test  = ( key.flags & PSO_DEPTH_TEST ) != 0;
    desc.depth_stencil_state.depth_write = ( key.flags & PSO_DEPTH_WRITE ) != 0;
    auto blend_state                     = static_cast<gfx::BlendPreset>( ( key.flags >> PSO_BLEND_SHIFT ) & 15 );
    auto& rt0                            = desc.blend_state.render_targets[0]; // TODO: multiple render targets
    switch (blend_state) {
        case gfx::BlendPreset::OPAQUE:
            rt0.enable = false;
            break;
        case gfx::BlendPreset::ALPHA_BLEND:
            rt0.enable    = true;
            rt0.src_color = gfx::BlendFactor::SRC_ALPHA;
            rt0.dst_color = gfx::BlendFactor::INV_SRC_ALPHA;
            rt0.op_color  = gfx::BlendOp::ADD;
            rt0.src_alpha = gfx::BlendFactor::ONE;
            rt0.dst_alpha = gfx::BlendFactor::INV_SRC_ALPHA;
            rt0.op_alpha  = gfx::BlendOp::ADD;
            break;
        case gfx::BlendPreset::ALPHA_PREMULTIPLIED:
            rt0.enable    = true;
            rt0.src_color = gfx::BlendFactor::ONE;
            rt0.dst_color = gfx::BlendFactor::INV_SRC_ALPHA;
            rt0.op_color  = gfx::BlendOp::ADD;
            rt0.src_alpha = gfx::BlendFactor::ONE;
            rt0.dst_alpha = gfx::BlendFactor::INV_SRC_ALPHA;
            rt0.op_alpha  = gfx::BlendOp::ADD;
            break;
        case gfx::BlendPreset::ADDITIVE:
            rt0.enable    = true;
            rt0.src_color = gfx::BlendFactor::SRC_ALPHA;
            rt0.dst_color = gfx::BlendFactor::ONE;
            rt0.op_color  = gfx::BlendOp::ADD;
            rt0.src_alpha = gfx::BlendFactor::ONE;
            rt0.dst_alpha = gfx::BlendFactor::ONE;
            rt0.op_alpha  = gfx::BlendOp::ADD;
            break;
    }
    if (( key.flags & PSO_NO_COLOR_WRITE ) != 0) {
        rt0.enable     = false;
        rt0.write_mask = gfx::ColorMask::NONE;
    }
    desc.multisample_state.count   = static_cast<uint8_t>( ( key.flags >> PSO_MSAA_COUNT_SHIFT ) & 15 );
    desc.multisample_state.quality = static_cast<uint8_t>( ( key.flags >> PSO_MSAA_QUALITY_SHIFT ) & 15 );

    auto rid = _gfx_api->render_pipeline_create( desc );
    _pso_cache.emplace( key, rid );

    NC_LOG_DEBUG_C( log::GRAPHICS, "NEW render PSO RID={} -> cache MISS ('{}_{}')", rid.value, key.debug_name, hash );

    return rid;
}

RID RenderDevice::get_compute_pipeline_or_create( const PSOKey& key )
{
    auto hash = PSOKeyHasher()( key ); // TODO: find a way to cache this somehow

    auto it = _pso_cache.find( key );
    if (it != _pso_cache.end()) {
        NC_LOG_TRACE_C(
            log::GRAPHICS, "CACHE HIT compute PSO '{}_{}' (rid={})", key.debug_name, hash, it->second.value
        );
        return it->second;
    }

    NC_VERIFY( _gfx_api );

    gfx::ComputePSODesc desc{};
    desc.debug_name          = key.debug_name;
    desc.compute_shader      = key.cs;
    desc.resource_signatures = key.res_signatures;

    auto rid = _gfx_api->compute_pipeline_create( desc );
    _pso_cache.emplace( key, rid );
    _compute_psos.insert( rid );

    NC_LOG_DEBUG_C( log::GRAPHICS, "NEW compute PSO RID={} -> cache MISS ('{}_{}')", rid.value, key.debug_name, hash );

    return rid;
}

RID RenderDevice::compute_pipeline_create( RID p_shader, Span<const RID> p_uniform_sets )
{
    auto program = _shader_programs.get( p_shader );
    NC_FAIL_MSG_RETVAL(
        program && program->cs, RID(), std::format( "RID {} is not a compute shader program.", p_shader.value ).c_str()
    );

    PSOKey key;
    key.debug_name = "ComputePSO_" + program->debug_name;
    key.cs         = program->cs;
    for (auto& s : p_uniform_sets) {
        key.res_signatures.push_back( _uniform_sets.get_or_fail( s )->signature );
    }

    return get_compute_pipeline_or_create( key );
}

static uint32_t shader_var_type_size( gfx::ParameterType type )
{
    using T = gfx::ParameterType;
    if (any( type & T::MAT4 ))
        return 64;
    if (any( type & T::MAT3 ))
        return 48;
    uint32_t components = 1;
    if (any( type & T::VEC4 ))
        components = 4;
    else if (any( type & T::VEC3 ))
        components = 3;
    else if (any( type & T::VEC2 ))
        components = 2;
    return components * 4;
}

static bool is_bindable_resource( gfx::ResourceType type )
{
    switch (type) {
        case gfx::ResourceType::CONSTANT_BUFFER:
        case gfx::ResourceType::TEXTURE_SRV:
        case gfx::ResourceType::TEXTURE_UAV:
        case gfx::ResourceType::BUFFER_SRV:
        case gfx::ResourceType::BUFFER_UAV:
        case gfx::ResourceType::SAMPLER:
            return true;
        case gfx::ResourceType::VARYING_INPUT:
        case gfx::ResourceType::UNKNOWN:
            return false;
    }
    return false;
}

// ---------------------------------------------------------------------------

RID RenderDevice::shader_program_create( const ShaderProgramDesc& p_desc )
{
    NC_ZONE_COLOR( "RenderDevice::shader_program_create", NC_COLOR_RENDER )

    NC_VERIFY( _gfx_api );

    if (p_desc.modules.empty()) {
        NC_LOG_ERROR_C( log::GRAPHICS, "shader_program_create: no stages for '{}'", p_desc.debug_name );
        return RID();
    }

    RID handle    = _shader_programs.acquire( _gfx_api.get() );
    auto* program = _shader_programs.get_or_fail( handle );

    program->debug_name  = String( p_desc.debug_name );
    program->render_type = p_desc.render_type;
    program->params.assign( p_desc.params.begin(), p_desc.params.end() );

    for (size_t idx = 0; idx < p_desc.params.size(); ++idx) {
        if (p_desc.params[idx].binding_space != RenderDevice::BINDING_SET_MATERIAL)
            continue;
        program->material_param_to_index[p_desc.params[idx].base_name] = idx;
    }

    for (const auto& module : p_desc.modules) {
        program->stage_mask = program->stage_mask | module.stage;

        if (program->vertex_layout.size() == 0 && module.vert_layout.size() > 0)
            program->vertex_layout = module.vert_layout;

        RID shader_rid = _gfx_api->shader_create(
            gfx::ShaderCreateDesc{
                .name     = std::format( "{}_{}", p_desc.debug_name, TypeDB::get()->get_enum_name( &module.stage ) ),
                .stage    = module.stage,
                .bytecode = module.bytecode,
            }
        );

        if (!shader_rid.is_valid()) {
            NC_LOG_ERROR_C(
                log::GRAPHICS, "shader_program_create: stage {} of '{}' failed",
                TypeDB::get()->get_enum_name( &module.stage ), p_desc.debug_name
            );
            continue;
        }

        if (any( module.stage & gfx::ShaderStage::VERTEX ))
            program->vs = shader_rid;
        else if (any( module.stage & gfx::ShaderStage::PIXEL ))
            program->ps = shader_rid;
        else if (any( module.stage & gfx::ShaderStage::COMPUTE ))
            program->cs = shader_rid;
    }

    NC_LOG_DEBUG_C(
        log::GRAPHICS, "NEW shader program RID={} name='{}' stages={} params={} vs={} ps={} cs={}", handle.value,
        program->debug_name, program->params.size(), program->params.size(), program->vs.value, program->ps.value,
        program->cs.value
    );

    return handle;
}

RID RenderDevice::uniform_set_create(
    RID p_shader, gfx::BindingSet p_set, Span<const gfx::ResourceMappingEntry> p_resources
)
{
    NC_VERIFY( _gfx_api );

    auto program = _shader_programs.get( p_shader );
    NC_FAIL_MSG_RETVAL( program, RID(), std::format( "RID {} is not a shader program", p_shader.value ).c_str() );

    auto sig_key = RSKey{ p_shader, p_set };
    auto hash    = RSKeyHasher()( sig_key ); // TODO: find a way to cache this somehow

    RID sig_rid;
    if (auto it = _rs_cache.find( sig_key ); it != _rs_cache.end()) {
        sig_rid = it->second;
        NC_LOG_TRACE_C(
            log::GRAPHICS, "CACHE HIT ResourceSignature_{} (rid={}) -> Shader='{}' BindingSet={}", hash, sig_rid.value,
            program->debug_name, p_set
        );
    } else {
        gfx::ResourceSignatureDesc signature;
        signature.name    = "ResourceSignature_" + std::to_string( hash );
        signature.set_idx = p_set;

        for (const auto& param : program->params) {
            if (param.binding_space != p_set)
                continue;
            if (!is_bindable_resource( param.resource_type ))
                continue;

            bool is_inline_constants = any( param.flags & gfx::ResourceFlags::INLINE_CONSTANTS );

            gfx::PipelineResourceDesc res;
            res.name          = param.qualified_name;
            res.resource_type = param.resource_type;
            res.stage         = param.stage_mask;
            res.flags         = param.flags;
            res.array_size =
                is_inline_constants ? static_cast<uint32_t>( param.total_size_bytes ) / 4 : 1; // should we round up?
            signature.resources.push_back( std::move( res ) );
        }

        sig_rid = _gfx_api->resource_signature_create( signature );

        NC_LOG_DEBUG_C(
            log::GRAPHICS, "NEW resource signature RID={} name={} shader='{}' BindingSet={} -> cache MISS",
            sig_rid.value, signature.name, program->debug_name, p_set
        );

        _rs_cache.emplace( sig_key, sig_rid );
    }

    RID binding_rid     = _gfx_api->resource_binding_create( sig_rid );
    RID res_mapping_rid = _gfx_api->resource_mapping_create( p_resources );
    _gfx_api->resource_binding_update( binding_rid, res_mapping_rid, program->stage_mask );

    auto rid       = _uniform_sets.acquire( _gfx_api.get() );
    auto set       = _uniform_sets.get_or_fail( rid );
    set->shader    = p_shader;
    set->signature = sig_rid;
    set->mapping   = res_mapping_rid;
    set->binding   = binding_rid;
    set->set       = p_set;
    set->mapped_entries.assign( p_resources.begin(), p_resources.end() );

    NC_LOG_DEBUG_C(
        log::GRAPHICS, "NEW uniform_set -> RID={} SigRID={} BindingRID={} MappingRID={} MappedEntries={}", rid.value,
        sig_rid.value, binding_rid.value, res_mapping_rid.value, p_resources.size()
    );

    return rid;
}

void RenderDevice::uniform_set_update( RID p_uniform_set, Span<const gfx::ResourceMappingEntry> p_resources )
{
    NC_VERIFY( _gfx_api );

    auto set = _uniform_sets.get( p_uniform_set );
    NC_FAIL_MSG_RET( set, std::format( "RID {} is not a uniform set", p_uniform_set.value ).c_str() );

    auto program = _shader_programs.get( set->shader );
    NC_FAIL_MSG_RET( program, "Shader of uniform set no longer exists" );

    NC_FAIL_MSG_RET(
        p_resources.size() == set->mapped_entries.size(),
        std::format( "Update count mismatch: got {}, set has {}", p_resources.size(), set->mapped_entries.size() )
            .c_str()
    );
    for (size_t i = 0; i < p_resources.size(); ++i) {
        NC_FAIL_MSG_RET(
            p_resources[i].kind == set->mapped_entries[i].kind,
            std::format( "Slot {} kind changed, create a new uniform set instead", i ).c_str()
        );
    }

    NC_FAIL_MSG_RET( set->binding && set->mapping, "Binding and/or mapping of uniform set no longer exists" );
    for (size_t i = 0; i < p_resources.size(); ++i) {
        _gfx_api->resource_mapping_set_entry( set->mapping, p_resources[i], false );
        set->mapped_entries[i].resource = p_resources[i].resource;
    }
    _gfx_api->resource_binding_update( set->binding, set->mapping, program->stage_mask );
}

void RenderDevice::uniform_set_bind( RID p_uniform_set )
{
    NC_ZONE_COLOR( "RenderDevice::uniform_set_bind", NC_COLOR_RENDER )
    NC_VERIFY( _gfx_api );
    auto set = _uniform_sets.get_or_fail( p_uniform_set );
    _gfx_api->resource_binding_commit( set->binding );
}

void RenderDevice::set_inline_constants(
    RID p_uniform_set, const char* name, const void* data, gfx::ShaderStage p_stages, uint32_t p_offset_uints,
    uint32_t p_count_uints
)
{
    auto set = _uniform_sets.get_or_fail( p_uniform_set );
    _gfx_api->set_inline_constants( set->binding, name, data, p_stages, p_offset_uints, p_count_uints );
}

bool RenderDevice::compute_pass( const ComputePassDesc& p_desc )
{
    if (!_gfx_api || !p_desc.shader)
        return false;

    auto* program = _shader_programs.get( p_desc.shader );
    if (!program || !program->cs) {
        NC_LOG_ERROR_C( log::GRAPHICS, "compute_pass: RID {} is not a compute shader program", p_desc.shader.value );
        return false;
    }

    auto find_binding = [&]( StringView p_name ) -> const gfx::ResourceMappingEntry* {
        for (const auto& entry : p_desc.resources) {
            if (entry.variable_name && StringView( entry.variable_name ) == p_name)
                return &entry;
        }
        return nullptr;
    };

    bool has_globals = false;
    for (const auto& param : program->params) {
        if (param.binding_space == BINDING_SET_SHADER_GLOBAL &&
            ( param.qualified_name == SHADER_SCENE_VARNAME || param.qualified_name == SHADER_LIGHTING_VARNAME ))
            has_globals = true;
    }
    if (has_globals && p_desc.bind_globals)
        ensure_global_uniforms();

    DynamicArray<gfx::ResourceMappingEntry> entries;
    const char* push_constant_name = nullptr;
    uint32_t push_constant_bytes   = 0;
    String missing_binding;
    String kind_mismatch;

    for (const auto& param : program->params) {
        if (param.binding_space != BINDING_SET_SHADER_GLOBAL || !is_bindable_resource( param.resource_type ))
            continue;
        if (any( param.flags & gfx::ResourceFlags::INLINE_CONSTANTS )) {
            push_constant_name  = param.qualified_name.c_str();
            push_constant_bytes = static_cast<uint32_t>( param.total_size_bytes );
            continue;
        }

        RID resource;
        if (param.qualified_name == SHADER_SCENE_VARNAME) {
            if (p_desc.bind_globals)
                resource = _scene_data_ubo;
            else if (auto* binding = find_binding( param.qualified_name ))
                resource = binding->resource;
        } else if (param.qualified_name == SHADER_LIGHTING_VARNAME) {
            if (p_desc.bind_globals)
                resource = _light_env_ubo;
            else if (auto* binding = find_binding( param.qualified_name ))
                resource = binding->resource;
        } else if (param.resource_type == gfx::ResourceType::SAMPLER) {
            if (auto* binding = find_binding( param.qualified_name ))
                resource = binding->resource;
            else
                resource = ensure_default_sampler();
        } else if (auto* binding = find_binding( param.qualified_name )) {
            if (binding->kind != param.resource_type)
                kind_mismatch = param.qualified_name;
            resource = binding->resource;
        }

        if (!resource) {
            missing_binding = param.qualified_name;
            break;
        }
        entries.push_back(
            gfx::ResourceMappingEntry{
                .variable_name = param.qualified_name.c_str(),
                .kind          = param.resource_type,
                .resource      = resource,
                .array_index   = 0,
            }
        );
    }

    if (!missing_binding.empty()) {
        NC_LOG_ERROR_C(
            log::GRAPHICS, "compute_pass: shader '{}' missing binding '{}'", program->debug_name, missing_binding
        );
        return false;
    }
    if (!kind_mismatch.empty()) {
        NC_LOG_ERROR_C(
            log::GRAPHICS, "compute_pass: shader '{}' binding '{}' has mismatched kind", program->debug_name,
            kind_mismatch
        );
        return false;
    }
    if (p_desc.push_constants && p_desc.push_constant_size > 0) {
        if (!push_constant_name || p_desc.push_constant_size > push_constant_bytes) {
            NC_LOG_ERROR_C(
                log::GRAPHICS, "compute_pass: shader '{}' has no push constant block large enough ({} > {})",
                program->debug_name, p_desc.push_constant_size, push_constant_bytes
            );
            return false;
        }
    }

    auto [it, inserted] = _compute_passes.try_emplace( p_desc.shader );
    auto& state         = it->second;
    const bool layout_changed =
        !state.uniform_set || state.bind_globals != p_desc.bind_globals || state.entries.size() != entries.size();
    bool same_layout = !layout_changed;
    if (same_layout) {
        for (size_t i = 0; i < entries.size(); ++i) {
            if (StringView( state.entries[i].variable_name ) != entries[i].variable_name ||
                state.entries[i].kind != entries[i].kind) {
                same_layout = false;
                break;
            }
        }
    }
    if (!same_layout) {
        if (state.uniform_set)
            _uniform_sets.release( state.uniform_set );
        state.entries     = entries;
        state.uniform_set = uniform_set_create( p_desc.shader, BINDING_SET_SHADER_GLOBAL, entries );
        if (!state.uniform_set)
            return false;
        state.pso = compute_pipeline_create( p_desc.shader, Span<const RID>( &state.uniform_set, 1 ) );
        if (!state.pso)
            return false;
    } else {
        bool resources_changed = false;
        for (size_t i = 0; i < entries.size(); ++i) {
            if (state.entries[i].resource != entries[i].resource) {
                resources_changed = true;
                break;
            }
        }
        if (resources_changed) {
            uniform_set_update( state.uniform_set, entries );
            state.entries = entries;
        }
    }

    state.bind_globals        = p_desc.bind_globals;
    state.push_constant_name  = push_constant_name;
    state.push_constant_bytes = push_constant_bytes;

    _gfx_api->compute_pipeline_bind( state.pso );
    if (p_desc.push_constants && p_desc.push_constant_size > 0) {
        const uint32_t uints = ( p_desc.push_constant_size + 3 ) / 4;
        set_inline_constants(
            state.uniform_set, push_constant_name, p_desc.push_constants, gfx::ShaderStage::COMPUTE, 0, uints
        );
    }
    uniform_set_bind( state.uniform_set );
    _gfx_api->compute_dispatch( p_desc.group_count_x, p_desc.group_count_y, p_desc.group_count_z );
    return true;
}

size_t RenderDevice::PSOKeyHasher::operator()( const PSOKey& p ) const
{
    auto combine = []( size_t a, size_t b ) -> size_t { return a ^ ( b + 0x9e3779b9 + ( a << 6 ) + ( a >> 2 ) ); };

    size_t h = std::hash<uint64_t>{}( static_cast<uint64_t>( p.flags ) );
    h        = combine( h, std::hash<uint64_t>{}( p.vs.value ) );
    h        = combine( h, std::hash<uint64_t>{}( p.ps.value ) );
    h        = combine( h, std::hash<uint64_t>{}( p.cs.value ) );
    for (auto& e : p.vertex_layout) {
        h = combine( h, e.location );
        h = combine( h, e.buffer_slot );
        h = combine( h, static_cast<size_t>( e.type ) );
        h = combine( h, static_cast<size_t>( e.normalized ) );
        h = combine( h, e.relative_offset );
        h = combine( h, e.stride );
        h = combine( h, static_cast<size_t>( e.frequency ) );
        h = combine( h, e.instance_step_rate );
    }
    for (auto& sig : p.res_signatures) {
        h = combine( h, std::hash<uint64_t>{}( sig.value ) );
    }
    return h;
}

// ---------------------------------------------------------------------------

void RenderDevice::scene_data_update( const SceneData& p_scene_data )
{
    NC_ZONE_COLOR( "RenderDevice::scene_data_update", NC_COLOR_RENDER )
    NC_VERIFY( _gfx_api );
    ensure_global_uniforms();

    // DEFAULT buffer persists across frames: skip the upload when nothing changed
    // (identical multi-pass frames and repeated calls).
    if (_is_scene_data_valid && std::memcmp( &_last_scene_data, &p_scene_data, sizeof( SceneData ) ) == 0)
        return;
    _last_scene_data     = p_scene_data;
    _is_scene_data_valid = true;

    _gfx_api->buffer_data_write( _scene_data_ubo, &p_scene_data, sizeof( p_scene_data ) );

    // the globals SRB is committed in material_bind().
}

// ---------------------------------------------------------------------------

RID RenderDevice::material_create( const MaterialCreateDesc& p_desc )
{
    NC_ZONE_COLOR( "RenderDevice::material_create", NC_COLOR_RENDER )

    NC_VERIFY( _gfx_api );

    auto* program = _shader_programs.get( p_desc.shader );
    if (!program) {
        NC_LOG_ERROR_C(
            log::GRAPHICS, "FAIL creating material: shader program RID {} is not owned by the renderer",
            p_desc.shader.value
        );
        return RID();
    }

    RID handle = _materials.acquire( this );
    auto* mat  = _materials.get_or_fail( handle );

    mat->shader      = p_desc.shader;
    mat->render_type = p_desc.render_type;
    mat->state       = p_desc.state;
    mat->transparent = p_desc.state.blend != gfx::BlendPreset::OPAQUE;

    ensure_global_uniforms();
    ensure_push_constant_signatures();

    uint32_t param_buffer_size = p_desc.param_buffer_size > 0 ? align_up( p_desc.param_buffer_size, 256 ) : 0;
    mat->param_buffer_size     = param_buffer_size;

    if (param_buffer_size > 0) {
        gfx::BufferDesc buf_desc;
        buf_desc.debug_name = "MaterialParam_" + std::to_string( handle.value );
        buf_desc.size       = param_buffer_size;
        buf_desc.usage      = gfx::ResourceUsage::DEFAULT;
        buf_desc.bind_mask  = gfx::ResourceBindFlags::UNIFORM_BUFFER;
        mat->param_buffer   = _gfx_api->buffer_create( buf_desc );
        mat->param_staging.assign( param_buffer_size, 0 );
        mat->param_dirty = true;
    }

    DynamicArray<gfx::ResourceMappingEntry> mappings;

    if (mat->param_buffer) {
        mappings.push_back(
            gfx::ResourceMappingEntry{
                .variable_name = SHADER_MATERIAL_VARNAME,
                .kind          = gfx::ResourceType::CONSTANT_BUFFER,
                .resource      = mat->param_buffer,
            }
        );
    }

    bool has_material_set = false;
    for (const auto& param : program->params) {
        if (param.binding_space != BINDING_SET_MATERIAL)
            continue;
        has_material_set  = true;
        RID slot_resource = 0;
        if (param.resource_type == gfx::ResourceType::TEXTURE_SRV ||
            param.resource_type == gfx::ResourceType::TEXTURE_UAV) {
            // the descriptor set has to be complete at PSO/pipeline bind time;
            // start with the white fallback and let material_set_texture() replace it.
            slot_resource = get_fallback_texture( param.param_type );
        } else if (param.resource_type == gfx::ResourceType::SAMPLER) {
            slot_resource = ensure_default_sampler();
        } else if (param.resource_type == gfx::ResourceType::CONSTANT_BUFFER) {
            continue; // already mapped as g_Material
        } else {
            continue;
        }

        mappings.push_back(
            gfx::ResourceMappingEntry{
                .variable_name = param.qualified_name.c_str(),
                .kind          = param.resource_type,
                .resource      = slot_resource,
            }
        );
    }

    if (has_material_set)
        mat->material_uset = uniform_set_create( p_desc.shader, BINDING_SET_MATERIAL, mappings );

    bool has_push_constants = false;
    for (const auto& param : program->params) {
        if (static_cast<uint32_t>( param.flags ) & static_cast<uint32_t>( gfx::ResourceFlags::INLINE_CONSTANTS )) {
            has_push_constants = true;
            break;
        }
    }
    mat->has_push_constants = has_push_constants;

    bool has_light_env = false;
    bool has_scene     = false;
    for (const auto& param : program->params) {
        if (param.binding_space != BINDING_SET_SHADER_GLOBAL)
            continue;
        if (param.qualified_name == SHADER_LIGHTING_VARNAME)
            has_light_env = true;
        if (param.qualified_name == SHADER_SCENE_VARNAME)
            has_scene = true;
    }
    mat->has_globals = has_light_env || has_scene;

    auto key = get_pso_key( p_desc.shader, p_desc.state );

    if (mat->has_globals) {
        auto s = _uniform_sets.get_or_fail( _globals_uset );
        key.res_signatures.push_back( s->signature );
    }
    if (has_material_set) {
        auto s = _uniform_sets.get_or_fail( mat->material_uset );
        key.res_signatures.push_back( s->signature );
    }
    if (has_push_constants) {
        key.res_signatures.push_back(
            p_desc.render_type == RenderType::SPATIAL ? _spatial_push_constant_sig : _canvas_push_constant_sig
        );
    }

    mat->pso     = get_render_pipeline_or_create( key );
    mat->pso_key = key;

    // Same permutation, no depth attachment (DSVFormat = UNKNOWN).
    PSOKey key_flat   = key;
    key_flat.flags    = static_cast<PSOFlags>( key.flags & ~static_cast<uint64_t>( PSO_DST_FMT_MASK ) );
    mat->pso_flat     = get_render_pipeline_or_create( key_flat );
    mat->pso_key_flat = key_flat;

    if (mat->transparent) {
        PSOKey pre     = key;
        pre.ps         = RID();
        pre.debug_name = key.debug_name + "_depth_prepass";
        pre.flags      = static_cast<PSOFlags>(
            ( static_cast<uint64_t>( key.flags ) & ~static_cast<uint64_t>( PSO_BLEND_MASK ) ) |
            static_cast<uint64_t>( PSO_DEPTH_TEST | PSO_DEPTH_WRITE | PSO_NO_COLOR_WRITE )
        );
        mat->pso_depth_prepass     = get_render_pipeline_or_create( pre );
        mat->pso_key_depth_prepass = pre;
    }

    NC_LOG_DEBUG_C(
        log::GRAPHICS, "NEW material RID={} PSO={} shader='{}' param_buf={} signatures={} set0={} set1={} push={}",
        handle.value, mat->pso.value, program->debug_name, param_buffer_size, key.res_signatures.size(),
        program->params.size(), mappings.size(), has_push_constants
    );

    return handle;
}

void RenderDevice::material_set_data( RID p_material, uint32_t p_offset, const void* p_data, size_t p_data_size )
{
    NC_ZONE_COLOR( "RenderDevice::material_set_data", NC_COLOR_RENDER )

    NC_VERIFY( _gfx_api );

    auto* mat = _materials.get_or_fail( p_material );
    if (!mat->param_buffer)
        return;

    if (!p_data || p_data_size == 0)
        return;

    if (static_cast<size_t>( p_offset ) + p_data_size > mat->param_staging.size()) {
        NC_LOG_WARN_C(
            log::GRAPHICS, "material_set_data: offset={} size={} overflows material={} block size={}", p_offset,
            p_data_size, p_material.value, mat->param_staging.size()
        );
        return;
    }

    std::memcpy( mat->param_staging.data() + p_offset, p_data, p_data_size );
    mat->param_dirty = true;
}

void RenderDevice::material_set_texture( RID p_material, StringView p_param_name, RID p_texture )
{
    NC_ZONE_COLOR( "RenderDevice::material_set_texture", NC_COLOR_RENDER )

    NC_VERIFY( _gfx_api );

    auto* mat = _materials.get_or_fail( p_material );
    if (!mat->material_uset)
        return;

    auto* program = _shader_programs.get( mat->shader );
    if (!program)
        return;

    const auto param_it = program->material_param_to_index.find( p_param_name );
    const ShaderParamDesc* param =
        ( param_it != program->material_param_to_index.end() ) ? &program->params[param_it->second] : nullptr;
    if (!param || ( param->resource_type != gfx::ResourceType::TEXTURE_SRV &&
                    param->resource_type != gfx::ResourceType::TEXTURE_UAV )) {
        NC_LOG_WARN_C(
            log::GRAPHICS, "material_set_texture: material={} has no texture parameter named '{}'", p_material.value,
            p_param_name
        );
        return;
    }

    // if (auto it = mat->texture_bindings.find( String( p_param_name ) );
    //     it != mat->texture_bindings.end() && it->second == p_texture)
    //     return;

    if (!p_texture || !_gfx_api->owns( p_texture )) {
        p_texture = get_fallback_texture( param->param_type );
        NC_LOG_WARN_C(
            log::GRAPHICS, "material_set_texture: material={} param='{}' texture RID {} is invalid, using fallback {}",
            p_material.value, p_param_name, p_texture.value, p_texture.value
        );
    }

    // mat->texture_bindings[String( p_param_name )] = p_texture;

    // update the resource mapping for this texture in the material's uniform set
    auto uset = _uniform_sets.get_or_fail( mat->material_uset );
    _gfx_api->resource_mapping_set_entry(
        uset->mapping,
        gfx::ResourceMappingEntry{
            .variable_name = param->qualified_name.c_str(),
            .kind          = param->resource_type,
            .resource      = p_texture,
        },
        false
    );

    _gfx_api->resource_binding_update(
        uset->binding, uset->mapping, program ? program->stage_mask : gfx::ShaderStage::VS_PS
    );

    // invalidate the bound material cache
    if (p_material == _last_bound_material)
        _is_bound_valid = false;

    NC_LOG_TRACE_C(
        log::GRAPHICS, "material_set_texture: material={} param='{}' texture={}", p_material.value, p_param_name,
        p_texture.value
    );
}

void RenderDevice::material_set_draw_mode( RID p_material, gfx::FillMode p_mode )
{
    NC_VERIFY( _gfx_api );
    auto* mat = _materials.get_or_fail( p_material );

    mat->state.fill_mode = p_mode;

    auto& key = mat->pso_key;
    key.flags =
        static_cast<PSOFlags>( ( key.flags & ~PSO_FILL_MASK ) | ( static_cast<uint64_t>( p_mode ) << PSO_FILL_SHIFT ) );
    mat->pso = get_render_pipeline_or_create( key );

    auto& flat = mat->pso_key_flat;
    flat.flags = static_cast<PSOFlags>(
        ( flat.flags & ~PSO_FILL_MASK ) | ( static_cast<uint64_t>( p_mode ) << PSO_FILL_SHIFT )
    );
    mat->pso_flat = get_render_pipeline_or_create( flat );
}

bool RenderDevice::material_is_transparent( RID p_material )
{
    auto* mat = _materials.get( p_material );
    if (!mat)
        return false;
    return mat->transparent;
}

bool RenderDevice::material_bind( RID p_handle, bool p_pass_has_depth )
{
    NC_ZONE_COLOR( "RenderDevice::material_bind", NC_COLOR_RENDER )

    NC_VERIFY( _gfx_api );
    auto* mat = _materials.get( p_handle );
    NC_ASSERT_MSG(
        mat, "TODO: handle missing materials elegantly, e.g. bind a fallback material instead of asserting."
    );

    if (mat->param_buffer && mat->param_dirty) {
        _gfx_api->buffer_data_write( mat->param_buffer, mat->param_staging.data(), mat->param_staging.size() );
        mat->param_dirty = false;
    }

    const RID pso = p_pass_has_depth ? mat->pso : mat->pso_flat;

    // skip binding pso if the same material and same permutation are already bound.
    if (_is_bound_valid && p_handle == _last_bound_material && pso == _last_bound_pso) {
        NC_LOG_TRACE_C(
            log::GRAPHICS, "material_bind: cache HIT, PSO rid={} depth_pass={}", pso.value, p_pass_has_depth
        );
        return false;
    }

    _gfx_api->render_pipeline_bind( pso );

    // every signature of the PSO needs its SRB committed after the PSO is bound
    if (mat->has_globals)
        uniform_set_bind( _globals_uset );
    if (mat->material_uset)
        uniform_set_bind( mat->material_uset );

    _last_bound_material = p_handle;
    _last_bound_pso      = pso;
    _is_bound_valid      = true;

    NC_LOG_TRACE_C( log::GRAPHICS, "material_bind: PSO rid={} depth_pass={}", pso.value, p_pass_has_depth );
    return true;
}

bool RenderDevice::material_bind_depth_prepass( RID p_handle, bool p_pass_has_depth )
{
    NC_ZONE_COLOR( "RenderDevice::material_bind_depth_prepass", NC_COLOR_RENDER )

    NC_VERIFY( _gfx_api );
    auto* mat = _materials.get( p_handle );
    NC_ASSERT_MSG(
        mat, "TODO: handle missing materials elegantly, e.g. bind a fallback material instead of asserting."
    );

    if (!mat || !p_pass_has_depth || !mat->pso_depth_prepass)
        return material_bind( p_handle, p_pass_has_depth );

    if (mat->param_buffer && mat->param_dirty) {
        _gfx_api->buffer_data_write( mat->param_buffer, mat->param_staging.data(), mat->param_staging.size() );
        mat->param_dirty = false;
    }

    const RID pso = mat->pso_depth_prepass;
    if (_is_bound_valid && p_handle == _last_bound_material && pso == _last_bound_pso)
        return false;

    _gfx_api->render_pipeline_bind( pso );
    if (mat->has_globals)
        uniform_set_bind( _globals_uset );
    if (mat->material_uset)
        uniform_set_bind( mat->material_uset );

    _last_bound_material = p_handle;
    _last_bound_pso      = pso;
    _is_bound_valid      = true;
    return true;
}

// ---------------------------------------------------------------------------

RID RenderDevice::mesh_create( const MeshUploadDesc& p_desc )
{
    NC_ZONE_COLOR( "RenderDevice::mesh_create", NC_COLOR_RENDER )

    NC_VERIFY( _gfx_api );

    NC_FAIL_MSG_RETVAL( !p_desc.vertices.empty(), RID(), "Empty vertex data given." );
    NC_FAIL_MSG_RETVAL( !p_desc.indices.empty(), RID(), "Empty index data given." );
    NC_FAIL_MSG_RETVAL( p_desc.vertex_stride, RID(), "Vertex stride has 0 value." );

    auto rid     = _meshes.acquire( _gfx_api.get() );
    auto* result = _meshes.get_or_fail( rid );

    NC_LOG_DEBUG_C(
        log::GRAPHICS, "NEW mesh RID={} vert_count={} idx_count={} layers={}", rid.value,
        p_desc.vertices.size() / p_desc.vertex_stride, p_desc.indices.size(), p_desc.layers.size()
    );

    gfx::BufferDesc vdesc;
    auto basename      = std::format( "Mesh_{}", rid.value );
    vdesc.debug_name   = basename + "_VBO";
    vdesc.size         = p_desc.vertices.size();
    vdesc.initial_data = p_desc.vertices.data();
    vdesc.usage        = gfx::ResourceUsage::IMMUTABLE;
    vdesc.bind_mask    = gfx::ResourceBindFlags::VERTEX_BUFFER;
    result->vertices   = _gfx_api->buffer_create( vdesc );

    gfx::BufferDesc idesc;
    idesc.debug_name    = basename + "_IBO";
    idesc.size          = p_desc.indices.size() * sizeof( uint32_t );
    idesc.initial_data  = p_desc.indices.data();
    idesc.usage         = gfx::ResourceUsage::IMMUTABLE;
    idesc.bind_mask     = gfx::ResourceBindFlags::INDEX_BUFFER;
    result->indices     = _gfx_api->buffer_create( idesc );
    result->index_count = static_cast<uint32_t>( p_desc.indices.size() );

    // CPU-side copy of the layer table.
    if (p_desc.layers.empty()) {
        result->layer_count           = 1;
        result->layers[0]             = {};
        result->layers[0].first_index = 0;
        result->layers[0].index_count = result->index_count;
        result->layers[0].base_vertex = 0;
    } else {
        NC_ASSERT_MSG(
            p_desc.layers.size() <= GPUMesh::MAX_LAYERS, "Mesh has more layers than MAX_LAYERS (split the mesh)"
        );
        result->layer_count = static_cast<uint8_t>( p_desc.layers.size() );
        std::copy( p_desc.layers.begin(), p_desc.layers.end(), result->layers.begin() );
    }

    return rid;
}

void RenderDevice::mesh_bind( RID handle )
{
    NC_ZONE_COLOR( "RenderDevice::mesh_bind", NC_COLOR_RENDER )
    NC_VERIFY( _gfx_api );
    auto* mesh = _meshes.get_or_fail( handle );
    _gfx_api->buffer_vertices_bind( { &mesh->vertices, 1 }, 0 );
    _gfx_api->buffer_index_bind( mesh->indices, 0 );
}

uint32_t RenderDevice::mesh_get_index_count( RID p_gpu_mesh )
{
    return _meshes.get_or_fail( p_gpu_mesh )->index_count;
}

uint8_t RenderDevice::mesh_get_layer_count( RID p_gpu_mesh )
{
    return _meshes.get_or_fail( p_gpu_mesh )->layer_count;
}

bool RenderDevice::mesh_get_layer( RID p_gpu_mesh, uint32_t p_index, MeshLayerDesc& p_out )
{
    auto* mesh = _meshes.get_or_fail( p_gpu_mesh );
    if (p_index >= mesh->layer_count)
        return false;
    p_out = mesh->layers[p_index];
    return true;
}

void RenderDevice::mesh_set_layer( RID p_gpu_mesh, uint16_t p_layer )
{
    auto* mesh = _meshes.get_or_fail( p_gpu_mesh );
    if (mesh->layer_count == 0) {
        mesh->active_layer = 0;
        return;
    }
    mesh->active_layer = std::min<uint16_t>( p_layer, static_cast<uint16_t>( mesh->layer_count - 1 ) );
}

uint16_t RenderDevice::mesh_get_active_layer( RID p_gpu_mesh )
{
    return _meshes.get_or_fail( p_gpu_mesh )->active_layer;
}

// ---------------------------------------------------------------------------

RID RenderDevice::get_spatial_ic_binding()
{
    return _spatial_push_constant_srb;
}

RID RenderDevice::get_canvas_ic_binding()
{
    return _canvas_push_constant_srb;
}

// ---------------------------------------------------------------------------

bool RenderDevice::owns( RID rid )
{
    return _uniform_sets.contains( rid ) || _materials.contains( rid ) || _meshes.contains( rid ) ||
           _shader_programs.contains( rid ) || _compute_psos.contains( rid );
}

bool RenderDevice::free( RID rid )
{
    if (owns( rid )) {
        _pending_frees.insert( rid );
        return true;
    }
    return false;
}

void RenderDevice::flush_pending_frees()
{
    NC_ZONE_COLOR( "RenderDevice::flush_pending_frees", NC_COLOR_RENDER )

    for (auto& rid : _pending_frees) {
        NC_LOG_DEBUG_C( log::GRAPHICS, "Flushing pending frees: RID={}", rid.value );
        if (auto pass_it = _compute_passes.find( rid ); pass_it != _compute_passes.end()) {
            if (pass_it->second.uniform_set)
                _uniform_sets.release( pass_it->second.uniform_set );
            _compute_passes.erase( pass_it );
        }
        _materials.release( rid );
        _shader_programs.release( rid );
        _uniform_sets.release( rid );
        _meshes.release( rid );

        if (_last_bound_material == rid)
            _is_bound_valid = false;

        if (_compute_psos.contains( rid )) {
            // remove from compute PSO cache
            if (std::erase_if( _pso_cache, [rid]( const auto& pair ) { return pair.second == rid; } ))
                _compute_psos.erase( rid );
        }
    }
    _pending_frees.clear();
}

void RenderDevice::shutdown()
{
    if (!_gfx_api)
        return;

    flush_pending_frees();

    const bool clean = _uniform_sets.get_size() == 0 && _shader_programs.get_size() == 0 &&
                       _materials.get_size() == 0 && _meshes.get_size() == 0;
    if (!clean) {
        NC_LOG_WARN_C(
            log::GRAPHICS,
            "RenderDevice::shutdown: pools not empty (uniform_sets={} shader_programs={} materials={} meshes={}) — "
            "resources outlived the device",
            _uniform_sets.get_size(), _shader_programs.get_size(), _materials.get_size(), _meshes.get_size()
        );
    }

    // Every remaining handle died with the device; drop the bookkeeping.
    _compute_passes.clear();
    _uniform_sets.release_all();
    _shader_programs.release_all();
    _materials.release_all();
    _meshes.release_all();
    _pso_cache.clear();
    _rs_cache.clear();
    _compute_psos.clear();
    _pending_frees.clear();

    _is_bound_valid            = false;
    _last_bound_material       = RID::INVALID;
    _last_bound_pso            = RID::INVALID;
    _is_scene_data_valid       = false;
    _globals_uset              = RID::INVALID;
    _scene_data_ubo            = RID::INVALID;
    _light_env_ubo             = RID::INVALID;
    _spatial_push_constant_sig = RID::INVALID;
    _spatial_push_constant_srb = RID::INVALID;
    _canvas_push_constant_sig  = RID::INVALID;
    _canvas_push_constant_srb  = RID::INVALID;
    _white_texture_2d          = RID::INVALID;
    _white_texture_2d_array    = RID::INVALID;
    _white_texture_cube        = RID::INVALID;
    _default_sampler           = RID::INVALID;
    _scene_depth_fallback      = RID::INVALID;
    _scene_depth_texture       = RID::INVALID;

    _gfx_api->save_pso_cache();
    _gfx_api.reset();

    // The device this storage talked to is gone.
    ++_device_revision;
}

// ---------------------------------------------------------------------------

RenderDevice::PSOKey RenderDevice::get_pso_key( RID p_shader, const MaterialStateDesc& p_state )
{
    PSOKey key;

    auto* program = _shader_programs.get( p_shader );
    if (!program) {
        NC_LOG_ERROR_C( log::GRAPHICS, "get_pso_key: RID {} is not a shader program", p_shader.value );
        return key;
    }

    key.debug_name = program->debug_name;
    key.vs         = program->vs;
    key.ps         = program->ps;

    key.flags = static_cast<PSOFlags>(
        ( static_cast<uint64_t>( p_state.color_format ) << PSO_RT_FMT_SHIFT ) |
        ( static_cast<uint64_t>( p_state.cull_mode ) << PSO_CULL_SHIFT ) |
        ( static_cast<uint64_t>( p_state.fill_mode ) << PSO_FILL_SHIFT ) | ( p_state.depth_test ? PSO_DEPTH_TEST : 0 ) |
        ( p_state.depth_write ? PSO_DEPTH_WRITE : 0 ) | ( static_cast<uint64_t>( p_state.blend ) << PSO_BLEND_SHIFT ) |
        ( static_cast<uint64_t>( p_state.multisample.count & 0xF ) << PSO_MSAA_COUNT_SHIFT ) |
        ( static_cast<uint64_t>( p_state.multisample.quality & 0xF ) << PSO_MSAA_QUALITY_SHIFT ) | PSO_SCISSOR
    );
    // The main pass always binds a D32 DSV and Vulkan's dynamic-rendering rules require
    // the pipeline's declared depthAttachmentFormat to match it — including for pipelines
    // that never test or write depth (canvas), which would otherwise declare UNDEFINED.
    key.flags = static_cast<PSOFlags>(
        key.flags | static_cast<uint64_t>( gfx::TextureFormat::D32_FLOAT ) << PSO_DST_FMT_SHIFT
    );

    key.vertex_layout = program->render_type == RenderType::SPATIAL ? get_vertex3d_layout() : get_vertex2d_layout();

    return key;
}

// ---------------------------------------------------------------------------

bool RenderDevice::RSKey::operator==( const RSKey& o ) const
{
    if (shader_rid != o.shader_rid)
        return false;
    if (set != o.set)
        return false;
    return true;
}

std::size_t RenderDevice::RSKeyHasher::operator()( const RSKey& p ) const
{
    auto combine = []( size_t a, size_t b ) -> size_t { return a ^ ( b + 0x9e3779b9 + ( a << 6 ) + ( a >> 2 ) ); };
    size_t h     = std::hash<uint16_t>{}( p.set );
    h            = combine( h, std::hash<uint64_t>{}( p.shader_rid.value ) );
    return h;
}

// ---------------------------------------------------------------------------

void RenderDevice::ensure_global_uniforms()
{
    NC_VERIFY( _gfx_api );

    if (_globals_uset)
        return;

    // --- SceneData UBO (g_Scene) ---

    gfx::BufferDesc sdb_desc;
    sdb_desc.debug_name = "SceneData_UBO";
    sdb_desc.size       = sizeof( SceneData );
    sdb_desc.usage      = gfx::ResourceUsage::DEFAULT;
    sdb_desc.bind_mask  = gfx::ResourceBindFlags::UNIFORM_BUFFER;
    _scene_data_ubo     = _gfx_api->buffer_create( sdb_desc );

    // --- LightEnv UBO (g_LightEnv) ---

    // Sized generously: the shader block is `LightArray<DirectionalLight, 4>`.
    gfx::BufferDesc buf_desc;
    buf_desc.debug_name = "LightEnv_UBO";
    buf_desc.size       = 512;
    buf_desc.usage      = gfx::ResourceUsage::DEFAULT;
    buf_desc.bind_mask  = gfx::ResourceBindFlags::UNIFORM_BUFFER;
    _light_env_ubo      = _gfx_api->buffer_create( buf_desc );

    // The block must contain at least one light: `illuminate()` walks
    // `lights[0..count)` and a zero-filled block means `count == 0`, i.e. every
    // spatial surface renders pure black. Until a real light system exists, a
    // single default sun keeps the scene lit.
    //
    // Layout mirrors the shader (std140 and HLSL constant-buffer packing agree):
    //   LightArray           offset  0: int  count
    //   DirectionalLight[4]  offset 16: stride 32 per element
    //     float3 direction     element + 0   (points from the surface toward the light)
    //     float3 intensity     element + 16
    _light_env_data.assign( buf_desc.size, 0 );
    auto put_u32 = [&]( size_t off, uint32_t v ) { std::memcpy( _light_env_data.data() + off, &v, sizeof( v ) ); };
    auto put_f32 = [&]( size_t off, float v ) { std::memcpy( _light_env_data.data() + off, &v, sizeof( v ) ); };

    constexpr size_t kCountOffset     = 0;
    constexpr size_t kLightBase       = 16;
    constexpr size_t kDirOffset       = 0;
    constexpr size_t kIntensityOffset = 16;

    put_u32( kCountOffset, 1 );
    put_f32( kLightBase + kDirOffset + 0, 0.0f ); // 30 degrees above the horizon
    put_f32( kLightBase + kDirOffset + 4, 0.5f );
    put_f32( kLightBase + kDirOffset + 8, 0.8660254f );
    put_f32( kLightBase + kIntensityOffset + 0, 3.0f );
    put_f32( kLightBase + kIntensityOffset + 4, 3.0f );
    put_f32( kLightBase + kIntensityOffset + 8, 3.0f );

    _gfx_api->buffer_data_write( _light_env_ubo, _light_env_data.data(), _light_env_data.size() );

    // --- one combined set-0 signature/SRB for both blocks ---
    // Set 0 (BINDING_SET_SHADER_GLOBAL) holds g_LightEnv at binding 1 and
    // g_Scene at binding 0 (see scene.slang). Sharing a single signature means
    // one SRB and therefore one CommitShaderResources per PSO switch instead of
    // one per uniform block.
    gfx::ResourceSignatureDesc sig_desc;
    sig_desc.name      = "GlobalUniforms_Signature";
    sig_desc.set_idx   = RenderDevice::BINDING_SET_SHADER_GLOBAL;
    sig_desc.resources = {
        gfx::PipelineResourceDesc{
            .name          = SHADER_SCENE_VARNAME,
            .stage         = gfx::ShaderStage::VS_PS,
            .resource_type = gfx::ResourceType::CONSTANT_BUFFER,
            .array_size    = 1
        },
        gfx::PipelineResourceDesc{
            .name          = SHADER_LIGHTING_VARNAME,
            .stage         = gfx::ShaderStage::PIXEL,
            .resource_type = gfx::ResourceType::CONSTANT_BUFFER,
            .array_size    = 1
        }
    };

    RID sig = _gfx_api->resource_signature_create( sig_desc );

    gfx::ResourceMappingEntry mappings[2] = {
        gfx::ResourceMappingEntry{
            .variable_name = SHADER_SCENE_VARNAME,
            .kind          = gfx::ResourceType::CONSTANT_BUFFER,
            .resource      = _scene_data_ubo,
        },
        gfx::ResourceMappingEntry{
            .variable_name = SHADER_LIGHTING_VARNAME,
            .kind          = gfx::ResourceType::CONSTANT_BUFFER,
            .resource      = _light_env_ubo,
        }
    };
    RID res_mapping = _gfx_api->resource_mapping_create( mappings );

    RID binding = _gfx_api->resource_binding_create( sig );
    _gfx_api->resource_binding_update( binding, res_mapping, gfx::ShaderStage::VS_PS );

    auto set_rid   = _uniform_sets.acquire( _gfx_api.get() );
    auto* set      = _uniform_sets.get_or_fail( set_rid );
    set->signature = sig;
    set->mapping   = res_mapping;
    set->binding   = binding;
    set->set       = BINDING_SET_SHADER_GLOBAL;
    set->mapped_entries.assign( mappings, mappings + 2 );

    _globals_uset = set_rid;

    NC_LOG_DEBUG_C(
        log::GRAPHICS, "ensure_global_uniforms: created SceneData size={} RID={} LightEnv size=512 RID={} ResSet={}",
        sizeof( SceneData ), _scene_data_ubo.value, _light_env_ubo.value, set_rid.value
    );
}

// ---------------------------------------------------------------------------

void RenderDevice::ensure_push_constant_signatures()
{
    NC_VERIFY( _gfx_api );

    if (!_spatial_push_constant_sig) {
        gfx::ResourceSignatureDesc sig_desc;
        sig_desc.name              = "SpatialPushConstants";
        sig_desc.set_idx           = BINDING_SET_INSTANCE;
        sig_desc.resources         = { gfx::PipelineResourceDesc{
            .name          = SHADER_INSTANCE_VARNAME,
            .stage         = gfx::ShaderStage::VERTEX,
            .resource_type = gfx::ResourceType::CONSTANT_BUFFER,
            .flags         = gfx::ResourceFlags::INLINE_CONSTANTS,
            .array_size    = SPATIAL_PUSH_CONSTANT_UINTS
        } };
        _spatial_push_constant_sig = _gfx_api->resource_signature_create( sig_desc );
        _spatial_push_constant_srb = _gfx_api->resource_binding_create( _spatial_push_constant_sig );
    }

    if (!_canvas_push_constant_sig) {
        gfx::ResourceSignatureDesc sig_desc;
        sig_desc.name             = "CanvasPushConstants";
        sig_desc.set_idx          = BINDING_SET_INSTANCE;
        sig_desc.resources        = { gfx::PipelineResourceDesc{
            .name          = SHADER_INSTANCE_VARNAME,
            .stage         = gfx::ShaderStage::VERTEX,
            .resource_type = gfx::ResourceType::CONSTANT_BUFFER,
            .flags         = gfx::ResourceFlags::INLINE_CONSTANTS,
            .array_size    = CANVAS_PUSH_CONSTANT_UINTS
        } };
        _canvas_push_constant_sig = _gfx_api->resource_signature_create( sig_desc );
        _canvas_push_constant_srb = _gfx_api->resource_binding_create( _canvas_push_constant_sig );
    }
}

// ---------------------------------------------------------------------------

void RenderDevice::ensure_fallback_textures()
{
    NC_VERIFY( _gfx_api );

    auto make = [&]( const char* name, gfx::ResourceDimension dim, uint32_t layers ) {
        uint8_t pixels[4] = { 255, 255, 255, 255 };
        gfx::TextureDesc desc{};
        desc.debug_name      = name;
        desc.format          = gfx::TextureFormat::RGBA8_UNORM_SRGB;
        desc.dimension       = dim;
        desc.usage           = gfx::ResourceUsage::IMMUTABLE;
        desc.cpu_access_mask = gfx::ResourceCpuAccessFlags::WRITE;
        desc.width           = 1;
        desc.height          = 1;
        desc.array_size      = layers;
        for (uint32_t i = 0; i < layers; ++i) {
            desc.subresources.emplace_back( pixels );
        }
        return _gfx_api->texture_create( desc );
    };

    if (!_gfx_api->owns( _white_texture_2d ))
        _white_texture_2d = make( "WhiteTexture2D", gfx::ResourceDimension::DIM_2D, 1 );
    if (!_gfx_api->owns( _white_texture_2d_array ))
        _white_texture_2d_array = make( "WhiteTexture2DArray", gfx::ResourceDimension::DIM_2D_ARRAY, 1 );
    if (!_gfx_api->owns( _white_texture_cube ))
        _white_texture_cube = make( "WhiteTextureCube", gfx::ResourceDimension::DIM_CUBE, 6 );
}

RID RenderDevice::ensure_default_sampler()
{
    NC_VERIFY( _gfx_api );

    if (_default_sampler)
        return _default_sampler;

    gfx::SamplerDesc desc;
    desc.debug_name  = "DefaultSampler";
    _default_sampler = _gfx_api->sampler_create( desc );
    return _default_sampler;
}

RID RenderDevice::get_fallback_texture( gfx::ParameterType type )
{
    ensure_fallback_textures();
    if (type == gfx::ParameterType::UNKNOWN)
        return _white_texture_2d;
    if (any( type & gfx::ParameterType::TEXTURE_2D_ARRAY ))
        return _white_texture_2d_array;
    if (any( type & gfx::ParameterType::TEXTURE_CUBED ))
        return _white_texture_cube;
    return _white_texture_2d;
}

// ---------------------------------------------------------------------------

uint32_t RenderDevice::align_up( uint32_t p_value, uint32_t p_alignment )
{
    // bitwise trick for rounding upwards to the multiple of `p_alignment`
    return ( p_value + p_alignment - 1 ) & ~( p_alignment - 1 );
}

RenderDevice::ShaderProgramData::~ShaderProgramData()
{
    if (vs)
        gfx_api->free( vs );
    if (ps)
        gfx_api->free( ps );
    if (cs)
        gfx_api->free( cs );
}

RenderDevice::UniformSet::~UniformSet()
{
    if (mapping)
        gfx_api->free( mapping );
    if (binding)
        gfx_api->free( binding );
}

RenderDevice::MaterialData::~MaterialData()
{
    if (param_buffer)
        owner->_gfx_api->free( param_buffer );
    if (material_uset)
        owner->_uniform_sets.release( material_uset );
    // CRITICAL: implement proper PSO freeing
    // texture_bindings.clear();
}

RenderDevice::GPUMesh::~GPUMesh()
{
    if (vertices)
        gfx_api->free( vertices );
    if (indices)
        gfx_api->free( indices );
}

} // namespace nc

#pragma pop_macro( "NONE" )
#pragma pop_macro( "OPAQUE" )
