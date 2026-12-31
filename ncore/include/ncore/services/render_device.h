// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: render_device.h

#pragma once

#include <ncore/collection.h>
#include <ncore/graphics/gfx_types.h>
#include <ncore/graphics/material_desc.h>
#include <ncore/graphics/mesh_desc.h>
#include <ncore/graphics/shader_program_desc.h>
#include <ncore/graphics/texture_desc.h>
#include <ncore/services/service.h>
#include <ncore/structs/matrix.h>
#include <ncore/structs/rid.h>

namespace nc {

class GfxInterface;

/**
 * @brief RenderDevice is responsible for managing GPU resources
 * such as material variants, shader resources and meshes.
 *
 * For reference see https://github.com/DiligentGraphics/DiligentFX/blob/master/PBR/interface/PBR_Renderer.hpp
 */
class NCAPI RenderDevice : public IService {
    NCLASS( RenderDevice, IService )

public:
    /**
     * @brief A tightly-packed bitfield for encoding PSO permutations.
     */
    enum PSOFlags : uint64_t {
        NONE                   = 0,
        PSO_CULL_SHIFT         = 0,
        PSO_CULL_MASK          = 3 << PSO_CULL_SHIFT,          // enum, 3-value range
        PSO_DEPTH_TEST         = 1 << 2,                       // bool
        PSO_DEPTH_WRITE        = 1 << 3,                       // bool
        PSO_BLEND_SHIFT        = 4,
        PSO_BLEND_MASK         = 15 << PSO_BLEND_SHIFT,        // enum, 15-value range
        PSO_TOPOLOGY_SHIFT     = 8,
        PSO_TOPOLOGY_MASK      = 15 << PSO_TOPOLOGY_SHIFT,     // enum, 15-value range
        PSO_RT_FMT_SHIFT       = 12,
        PSO_RT_FMT_MASK        = 7 << PSO_RT_FMT_SHIFT,        // enum, 7-value range
        PSO_DST_FMT_SHIFT      = 15,
        PSO_DST_FMT_MASK       = 15 << PSO_DST_FMT_SHIFT,      // enum, 15-value range
        PSO_MSAA_COUNT_SHIFT   = 19,
        PSO_MSAA_COUNT_MASK    = 15 << PSO_MSAA_COUNT_SHIFT,   // enum, 15-value range
        PSO_MSAA_QUALITY_SHIFT = 23,
        PSO_MSAA_QUALITY_MASK  = 15 << PSO_MSAA_QUALITY_SHIFT, // enum, 15-value range
        PSO_SCISSOR            = 1 << 27,                      // bool
        PSO_FILL_SHIFT         = 28,
        PSO_FILL_MASK          = 3 << PSO_FILL_SHIFT,
        PSO_NO_COLOR_WRITE     = 1 << 30, // bool (depth prepass PSO)
    };

    /**
     * @brief POD of literally a key to a PSO.
     * Contains PSO traits and can be used to define one.
     */
    struct PSOKey {
        PSOFlags flags = PSOFlags::NONE;
        RID vs; // RHI-level vert shader obj.
        RID ps; // RHI-level pixel shader obj.
        RID cs; // RHI-level compute shader obj.
        gfx::VertexLayout vertex_layout;
        DynamicArray<RID> res_signatures;
        String debug_name;

        bool operator==( const PSOKey& o ) const;
    };

    struct PSOKeyHasher {
        std::size_t operator()( const PSOKey& p ) const;
    };

    static constexpr gfx::BindingSet BINDING_SET_SHADER_GLOBAL = 0;
    static constexpr gfx::BindingSet BINDING_SET_MATERIAL      = 1;
    static constexpr gfx::BindingSet BINDING_SET_INSTANCE      = 2;

    static constexpr const char* SHADER_SCENE_VARNAME    = "g_Scene";
    static constexpr const char* SHADER_LIGHTING_VARNAME = "g_LightEnv";
    static constexpr const char* SHADER_MATERIAL_VARNAME = "g_Material";
    static constexpr const char* SHADER_INSTANCE_VARNAME = "g_Instance";

    static constexpr uint32_t SPATIAL_PUSH_CONSTANT_UINTS = 32; // 128 bytes
    static constexpr uint32_t CANVAS_PUSH_CONSTANT_UINTS  = 28; // 112 bytes

public:
    RenderDevice();
    ~RenderDevice() override;

    Error init( const Ref<ConfigFile>& p_cfg_file ) override;
    void shutdown() override;

    /**
     * @brief Return the underlying graphics API. Owned by this service.
     */
    GfxInterface* get_graphics_api() NC_LIFETIME_BOUND
    {
        return _gfx_api.get();
    }

    /**
     * @brief Create a GPU-side 2D texture from a description object.
     */
    RID texture_2d_create( const Texture2DDesc& p_desc, bool p_updatable = false );
    /**
     * @brief Create a cube-mapped texture from a description object.
     */
    RID texture_cube_create( const TextureCubeDesc& p_desc );

    /**
     * @brief Create the GPU shader program described by `p_desc`.
     *
     * The returned RID owns one RHI shader object per stage.
     *
     * Destroy it with free() when the program is no longer used.
     */
    RID shader_program_create( const ShaderProgramDesc& p_desc );

    /**
     * @brief Create the binding and mapping of a uniform set.
     *
     * A uniform set is associated with a particular shader program on a specific binding set.
     *
     * NOTE: currently includes all of the shader's reflected bindable parameters at `p_set`.
     */
    RID uniform_set_create( RID p_shader, gfx::BindingSet p_set, Span<const gfx::ResourceMappingEntry> p_uniforms );
    /**
     * @brief Rebind an existing uniform set to new uniforms.
     *
     * The uniform entry count and kinds must match the original set.
     */
    void uniform_set_update( RID p_uniform_set, Span<const gfx::ResourceMappingEntry> p_uniforms );
    /**
     * @brief Commit this uniform set to the device context.
     */
    void uniform_set_bind( RID p_uniform_set );

    void set_inline_constants(
        RID p_uniform_set, const char* name, const void* data, gfx::ShaderStage p_stages, uint32_t p_offset_uints,
        uint32_t p_count_uints
    );

    RID get_render_pipeline_or_create( const PSOKey& key );
    /**
     * @brief Create-or-get a cached compute pipeline.
     */
    RID get_compute_pipeline_or_create( const PSOKey& key );
    /**
     * @brief Create-or-get a compute pipeline for a shader program and its uniform sets.
     */
    RID compute_pipeline_create( RID p_shader, Span<const RID> p_uniform_sets );

    struct ComputePassDesc {
        RID shader = RID::INVALID;
        Span<const gfx::ResourceMappingEntry> resources;
        const void* push_constants  = nullptr;
        uint32_t push_constant_size = 0;
        bool bind_globals           = false;
        uint32_t group_count_x      = 1;
        uint32_t group_count_y      = 1;
        uint32_t group_count_z      = 1;
    };

    /**
     * @brief Dispatch a compute pass, caching its pipeline and resource set per shader.
     */
    bool compute_pass( const ComputePassDesc& p_desc );

    struct alignas( 16 ) SceneData {
        uint32_t render_width;
        uint32_t render_height;
        uint32_t std140_pad0[2];
        // The current camera's transform.
        Mat4f camera_matrix;
        Mat4f view_matrix;
        // The current camera's inverse matrix pre-multiplied with the projection matrix.
        Mat4f view_proj_matrix;
        // Elapsed time in seconds.
        float time;
        // Elapsed time between frames.
        float delta_time;
        // Near/far clipping planes of the current camera.
        float z_near;
        float z_far;
    };

    /**
     * @brief Update, upload and bind the scene data buffer to the GPU.
     */
    void scene_data_update( const SceneData& p_scene_data );

    /**
     * @brief Create a GPU-side material instance from a descriptor object.
     *
     * A material owns its parameter buffer and its BINDING_SET_MATERIAL resource set.
     */
    RID material_create( const MaterialCreateDesc& p_desc );
    /**
     * @brief Write raw bytes into the material parameter block at given offset.
     */
    void material_set_data( RID p_material, uint32_t p_offset, const void* p_data, size_t p_data_size );
    /**
     * @brief Bind a texture to a named parameter of the material's resource set.
     */
    void material_set_texture( RID p_material, StringView p_param_name, RID p_texture );
    void material_set_draw_mode( RID p_material, gfx::FillMode p_mode );
    /**
     * @brief Whether a material's shader declares a non-opaque blend preset.
     *
     * Used by the renderer to classify draw calls into the opaque and transparent
     * passes.
     */
    bool material_is_transparent( RID p_material );
    /**
     * @brief Bind material instance to the current render pipeline.
     *
     * Skips the GPU pipeline/resource rebinding when the same material and PSO
     * permutation are already bound.
     *
     * @return true when the PSO was (re)bound, false on a state-cache hit.
     */
    bool material_bind( RID p_material, bool p_pass_has_depth );
    /**
     * @brief Bind the material's depth-only prepass variant (no pixel shader, no color writes).
     *
     * Used to lay down depth for transparent surfaces before their color pass.
     * Falls back to material_bind() when the material has no prepass variant.
     */
    bool material_bind_depth_prepass( RID p_material, bool p_pass_has_depth );

    /**
     * @brief Creates vertex/index buffer objects from a mesh upload description.
     *
     * Currently the access mode for the buffers is immutable, so we
     * can't update GPU-side _meshes dynamically.
     */
    RID mesh_create( const MeshUploadDesc& p_desc );
    /**
     * @brief Bind GPU mesh to the current render pipeline.
     */
    void mesh_bind( RID handle );
    uint32_t mesh_get_index_count( RID p_gpu_mesh );
    /**
     * @brief Get the number of layers in the GPU mesh.
     */
    uint8_t mesh_get_layer_count( RID p_gpu_mesh );
    /**
     * @brief Copies layer `i` of the GPU mesh out.
     */
    bool mesh_get_layer( RID p_gpu_mesh, uint32_t p_index, MeshLayerDesc& p_out );
    /**
     * @brief Select the mesh layer spatial_item_draw() uses when no explicit layer is given.
     *
     * Clamped to the mesh's layer count. Does not modify GPU buffers.
     */
    void mesh_set_layer( RID p_gpu_mesh, uint16_t p_layer );
    /**
     * @brief Active/default layer of the GPU mesh.
     */
    uint16_t mesh_get_active_layer( RID p_gpu_mesh );

    RID get_spatial_ic_binding();
    RID get_canvas_ic_binding();

    bool owns( RID rid );
    bool free( RID rid );
    /**
     * @brief Commit all deferred free(RID) calls.
     */
    void flush_pending_frees();

    /**
     * @brief Monotonic counter of the graphics device generation.
     */
    uint32_t get_device_revision() const
    {
        return _device_revision;
    }

private:
    // Last material/PSO actually bound on the graphics context. material_bind()
    // skips SetPipelineState + SRB commits while these match the request. Keyed
    // on the material handle, not just the PSO: get_render_pipeline_or_create()
    // shares PSO RIDs between _materials that only differ in their resource set.
    RID _last_bound_material;
    RID _last_bound_pso;
    bool _is_bound_valid = false;

    /**
     * @brief GPU-side data of a shader program.
     */
    struct ShaderProgramData {
        RID vs;
        RID ps;
        RID cs;
        String debug_name;
        gfx::ShaderStage stage_mask = gfx::ShaderStage::NONE;
        gfx::VertexLayout vertex_layout;
        RenderType render_type = RenderType::SPATIAL;
        ShaderParamLayout params;
        HashMap<StringView, size_t> material_param_to_index;
        GfxInterface* gfx_api;

        ShaderProgramData( GfxInterface* p_gfx_api ) : gfx_api( p_gfx_api ) {}
        ~ShaderProgramData();
    };

    /**
     * @brief GPU-side data of a Material.
     */
    struct MaterialData {
        RID shader; // ShaderProgramData handle
        RenderType render_type = RenderType::SPATIAL;
        MaterialStateDesc state;
        bool transparent           = false;
        uint32_t param_buffer_size = 0;

        RID pso;
        PSOKey pso_key;
        // Same permutation but declaring no depth attachment (DSVFormat = UNKNOWN). A material may be
        // drawn into passes with and without a bound depth buffer in the same frame, and Vulkan's
        // dynamic-rendering rules require the pipeline's declared depth format to match the render pass.
        RID pso_flat;
        PSOKey pso_key_flat;
        // Depth-only variant (no PS, color writes disabled, depth test/write forced on).
        RID pso_depth_prepass;
        PSOKey pso_key_depth_prepass;
        RID material_uset;               // resource set for BINDING_SET_MATERIAL
        bool has_push_constants = false; // shader declares a [[vk::push_constant]] block
        // Shader declares g_Scene and/or g_LightEnv: its PSO carries the combined
        // set-0 globals signature and material_bind commits the globals SRB.
        bool has_globals = false;
        RID param_buffer; // Per-material constant buffer

        // parameter block shadow, uploaded on the next material_bind.
        // TODO: remove, replace with a view or something
        DynamicArray<uint8_t> param_staging;
        bool param_dirty = false;

        // Last texture bound to each named parameter, so repeated binds of the same
        // resource can skip the descriptor update.
        // HashMap<String, RID> texture_bindings;

        RenderDevice* owner;

        MaterialData( RenderDevice* p_owner ) : owner( p_owner ) {}
        ~MaterialData();
    };

    /**
     * @brief A shader's resource (uniform) set.
     */
    struct UniformSet {
        RID shader;
        RID signature;
        RID mapping;
        RID binding;
        uint16_t set = 0;
        DynamicArray<gfx::ResourceMappingEntry> mapped_entries;
        GfxInterface* gfx_api;

        UniformSet( GfxInterface* p_gfx_api ) : gfx_api( p_gfx_api ) {}
        ~UniformSet();
    };

    struct ComputePassState {
        RID uniform_set = RID::INVALID;
        RID pso         = RID::INVALID;
        DynamicArray<gfx::ResourceMappingEntry> entries;
        const char* push_constant_name = nullptr;
        uint32_t push_constant_bytes   = 0;
        bool bind_globals              = false;
    };

    struct RSKey {
        RID shader_rid;
        uint16_t set;

        bool operator==( const RSKey& o ) const;
    };
    /**
     * @brief Only hashes the owning shader.
     */
    struct RSKeyHasher {
        std::size_t operator()( const RSKey& p ) const;
    };

    /**
     * @brief GPU-side Mesh resource.
     */
    struct GPUMesh {
        constexpr static size_t MAX_LAYERS = 32;

        RID vertices;
        RID indices;
        uint32_t index_count;
        uint8_t layer_count                     = 0;
        uint16_t active_layer                   = 0;
        Array<MeshLayerDesc, MAX_LAYERS> layers = {};

        GfxInterface* gfx_api;

        GPUMesh( GfxInterface* p_gfx_api ) : gfx_api( p_gfx_api ) {}
        ~GPUMesh();
    };

private:
    /**
     * @brief Bake a shader program + fixed-function state into a PSO key.
     */
    PSOKey get_pso_key( RID p_shader, const MaterialStateDesc& p_state );
    void ensure_global_uniforms();
    void ensure_push_constant_signatures();
    RID get_fallback_texture( gfx::ParameterType p_type );
    RID ensure_default_sampler();
    void ensure_fallback_textures();
    uint32_t align_up( uint32_t p_value, uint32_t p_alignment );

private:
    Ptr<GfxInterface> _gfx_api;
    uint32_t _device_revision = 1;

    HashMap<PSOKey, RID, PSOKeyHasher> _pso_cache;
    HashMap<RSKey, RID, RSKeyHasher> _rs_cache; // resource signature cache

    RIDPool<UniformSet> _uniform_sets;
    RIDPool<ShaderProgramData> _shader_programs;
    RIDPool<MaterialData> _materials;
    RIDPool<GPUMesh> _meshes;

    HashMap<RID, ComputePassState> _compute_passes;
    HashSet<RID> _compute_psos;
    HashSet<RID> _pending_frees;

    // Combined set-0 "globals" resource set: g_LightEnv (PIXEL CB) and g_Scene
    // (VS_PS CB) share a single Diligent signature/SRB, so a material/PSO switch
    // costs one CommitShaderResources instead of one per uniform block.
    RID _scene_data_ubo;
    RID _light_env_ubo;
    RID _globals_uset;
    // shadow of the last upload so scene_data_update can skip no-op rewrites
    SceneData _last_scene_data{};
    bool _is_scene_data_valid = false;
    DynamicArray<uint8_t> _light_env_data;
    // The engine has no light system yet, so a single default "sun" is kept in
    // a staging block — a zero-filled block makes every surface black.
    // 1x1 D32 fallback bound to `g_SceneDepth` until a real scene depth is provided.
    RID _scene_depth_fallback;
    RID _scene_depth_texture;

    RID _spatial_push_constant_sig;
    RID _spatial_push_constant_srb; ///< Spatial PSO's inline (push) constants SRB
    RID _canvas_push_constant_sig;
    RID _canvas_push_constant_srb;  ///< Canvas PSO's Inline (push) constants SRB

    RID _white_texture_2d;
    RID _white_texture_2d_array;
    RID _white_texture_cube;

    // material signatures also contain SamplerState slots, which nothing else in
    // the engine binds — every material gets this one until a real sampler is set
    RID _default_sampler;
};

} // namespace nc
