#pragma once

#include <BasicMath.hpp>
#include <DurationQueryHelper.hpp>
#include <EngineFactoryVk.h>
#include <Fence.h>
#include <PipelineState.h>
#include <RefCntAutoPtr.hpp>
#include <RenderDevice.h>
#include <Sampler.h>
#include <ScopedQueryHelper.hpp>
#include <Texture.h>

#include <ncore/services/video/gfx_interface.h>

namespace nc {

/**
 * @brief A DiligentCore RHI implementation.
 */
class DiligentGfxImpl : public GfxInterface {
    NCLASS( DiligentGfxImpl, GfxInterface )

public:
    DiligentGfxImpl();
    ~DiligentGfxImpl() override;

    DiligentGfxImpl( const DiligentGfxImpl& )           = delete;
    DiligentGfxImpl& operator=( const DiligentGfxImpl ) = delete;

    RID create_deferred_context( GpuQueue queue ) override;
    void set_context_state( bool deferred, RID deferred_id = 0 ) override;

    void set_queue( GpuQueue queue ) override;
    void sync_queue( GpuQueue queue ) override;
    void queue_submit_ordered( GpuQueue src, GpuQueue dst ) override;

    const char* get_adapter_name() const override;

    RID swapchain_create( const gfx::SwapChainDesc& desc ) override;
    Vec2i swapchain_get_size( RID sc ) override;
    void swapchain_set_size( RID sc, Vec2i size ) override;
    void swapchain_present( RID sc, bool sync_interval ) override;
    void* swapchain_get_view( RID sc, gfx::TextureViewType view ) override;
    void swapchain_destroy( RID sc ) override;

    RID shader_create( const gfx::ShaderCreateDesc& desc ) override;

    RID render_pipeline_create( const gfx::RenderPipelineDesc& desc ) override;
    void render_pipeline_bind( RID pipeline ) override;
    void render_pipeline_reload( RID pipeline ) override;

    void render_target_bind( Span<const void*> rtvs, void* dsv = nullptr ) override;
    void render_target_set_viewport( Span<const Viewport> viewports ) override;
    void render_target_set_scissor_rect( Span<const Rect2i> rect ) override;
    void render_target_clear_color( void* rtv, const Color& color ) override;
    void render_target_clear_depth( void* dsv, float depth = 1.0f, uint8_t stencil = 0 ) override;

    void commands_record_begin() override;
    void* commands_record_end() override;
    void commands_record_execute( void* p_cmd_list ) override;
    void commands_release() override;

    RID compute_pipeline_create( const gfx::ComputePSODesc& desc ) override;
    void compute_pipeline_bind( RID pipeline ) override;
    void compute_dispatch( uint32_t x, uint32_t y, uint32_t z ) override;

    RID texture_create( const gfx::TextureDesc& desc ) override;
    void* texture_view_get( RID texture, gfx::TextureViewType view ) override;
    void texture_data_update(
        RID texture, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t row_pitch_bytes,
        const void* p_data
    ) override;
    void texture_binding_update(
        RID p_texture, RID p_binding, gfx::ShaderStage p_shader_type, gfx::TextureViewType p_view_type,
        StringView p_name
    ) override;
    void texture_generate_mips( RID texture ) override;
    void texture_blit( RID texture_src, RID texture_dest, bool to_swapchain ) override;

    RID sampler_create( const gfx::SamplerDesc& desc ) override;
    void sampler_binding_update( RID p_sampler, RID p_binding, StringView p_name ) override;

    RID buffer_create( const gfx::BufferDesc& desc ) override;
    void* buffer_view_get( RID buffer, gfx::BufferViewType view ) override;
    void buffer_data_write( RID p_buffer, const void* p_src, size_t p_src_size, size_t p_offset ) override;
    void buffer_data_read( RID p_buffer, void* p_dst, size_t p_dst_size ) override;
    void buffer_blit( RID p_src_buffer, RID p_dst_buffer ) override;
    void buffer_binding_update(
        RID p_buffer, RID p_binding, gfx::ShaderStage p_shader_type, gfx::BufferViewType p_view_type, StringView p_name
    ) override;
    void buffer_vertices_bind( Span<const RID> buffers, uint32_t slot, Span<const uint64_t> offsets = {} ) override;
    void buffer_index_bind( RID buffer, uint32_t offset ) override;

    RID resource_signature_create( const gfx::ResourceSignatureDesc& desc ) override;

    /**
     * @brief Create a shader resource mapping.
     */
    RID resource_mapping_create( Span<const gfx::ResourceMappingEntry> p_entries ) override;
    void
    resource_mapping_set_entry( RID p_mapping, const gfx::ResourceMappingEntry& p_entry, bool p_is_unique ) override;

    RID resource_binding_create( RID p_resource_signature ) override;
    void resource_binding_update(
        RID p_resource_binding, RID p_resource_mapping, gfx::ShaderStage p_shader_stages
    ) override;
    void resource_binding_commit( RID resource_binding ) override;

    void set_inline_constants(
        RID resource_binding, const char* variable_name, const void* data, gfx::ShaderStage p_shader_stage,
        uint32_t first_constant, uint32_t num_constants
    ) override;

    bool owns( RID rid ) override;
    bool free( RID rid ) override;

    void draw( uint32_t vertex_count, uint32_t start_vertex = 0, uint32_t instance_count = 1 ) override;
    void draw_indexed(
        uint32_t index_count, uint32_t start_index = 0, int32_t base_vertex = 0, uint32_t instance_count = 1,
        uint32_t first_instance = 0
    ) override;

    void load_pso_cache() override;
    void save_pso_cache() override;

    void begin_general_queries() override;
    void end_general_queries() override;
    void designate_timestamp_slot( uint32_t slot, const char* name ) override;
    const char* get_timestamp_name( uint32_t slot ) const override;
    void timestamp_begin( uint32_t slot ) override;
    double timestamp_end( uint32_t slot ) override;
    double get_timestamp_ms( uint32_t slot ) const override;
    Stats get_stats() override;

private:
    // shader_create is called once per material from get_pso_key with the same
    // precompiled bytecode — dedup so materials (and their texture variants) share
    // IShader objects, which in turn lets pso_cache share whole PSOs.
    // shader_use_counts tracks the ownership count so releasing one program does
    // not destroy a shader stage still referenced by another (e.g. hot reload).
    struct ShaderBcKey {
        uint64_t hash;
        uint64_t size_bytes;
        gfx::ShaderStage stage;
        bool operator==( const ShaderBcKey& o ) const
        {
            return hash == o.hash && size_bytes == o.size_bytes && stage == o.stage;
        }
    };
    struct ShaderBcKeyHasher {
        std::size_t operator()( const ShaderBcKey& p ) const
        {
            auto combine = []( size_t a, size_t b ) -> size_t {
                return a ^ ( b + 0x9e3779b9 + ( a << 6 ) + ( a >> 4 ) );
            };
            return combine(
                std::hash<uint64_t>{}( p.hash ),
                combine(
                    std::hash<uint64_t>{}( p.size_bytes ), std::hash<uint8_t>{}( static_cast<uint8_t>( p.stage ) )
                )
            );
        }
    };

    // Cross-queue frame span. Timestamps are recorded as standalone EndQuery
    // calls (Vulkan timestamps have no BeginQuery) on the compute and graphics
    // queues, then resolved asynchronously once both queues have completed.
    struct CrossQueueSpan {
        Diligent::RefCntAutoPtr<Diligent::IQuery> begin;
        Diligent::RefCntAutoPtr<Diligent::IQuery> compute_end;
        Diligent::RefCntAutoPtr<Diligent::IQuery> graphics_end;
        bool compute_end_recorded = false;
    };

    Diligent::IDeviceContext* get_active_ctx_();
    Diligent::IDeviceContext* get_imm_ctx_();
    Diligent::IDeviceObject* map_resource_bind_( RID p_resource, gfx::ResourceType p_kind );

    CrossQueueSpan create_cross_queue_span_();
    void arm_cross_queue_span_();
    void record_cross_queue_begin_();
    void record_cross_queue_compute_end_( Diligent::IDeviceContext* p_ctx );
    void record_cross_queue_end_();
    void resolve_cross_queue_spans_();

private:
    Diligent::RefCntAutoPtr<Diligent::IEngineFactoryVk> engine_factory;
    Diligent::RefCntAutoPtr<Diligent::IRenderDevice> device;

    Diligent::RefCntAutoPtr<Diligent::IDeviceContext> ctx_gfx;  // immediate graphics context
    Diligent::RefCntAutoPtr<Diligent::IDeviceContext> ctx_comp; // immediate compute context
    Diligent::RefCntAutoPtr<Diligent::IDeviceContext> ctx_tx;   // immediate transfer context

    Diligent::RefCntAutoPtr<Diligent::ICommandList> cmd_list;

    Diligent::RefCntAutoPtr<Diligent::IFence> queue_fence; // cross-queue sync fence
    uint64_t queue_fence_value = 0;

    RIDPool<Diligent::RefCntAutoPtr<Diligent::IDeviceContext>> ctx_gfx_defer;
    RIDPool<Diligent::RefCntAutoPtr<Diligent::IDeviceContext>> ctx_comp_defer;
    RIDPool<Diligent::RefCntAutoPtr<Diligent::IDeviceContext>> ctx_tx_defer;
    RIDPool<Diligent::RefCntAutoPtr<Diligent::ISwapChain>> swapchains;
    RIDPool<Diligent::RefCntAutoPtr<Diligent::IShader>> shaders;

    HashMap<ShaderBcKey, RID, ShaderBcKeyHasher> shader_bytecode_cache;
    HashMap<RID, uint32_t> shader_use_counts;
    RIDPool<Diligent::RefCntAutoPtr<Diligent::IPipelineState>> pipelines;
    RIDPool<Diligent::RefCntAutoPtr<Diligent::ITexture>> textures;
    RIDPool<Diligent::RefCntAutoPtr<Diligent::IBuffer>> buffers;
    RIDPool<Diligent::RefCntAutoPtr<Diligent::ISampler>> samplers;
    RIDPool<Diligent::RefCntAutoPtr<Diligent::IPipelineResourceSignature>> res_signatures;
    RIDPool<Diligent::RefCntAutoPtr<Diligent::IResourceMapping>> res_mappings;
    RIDPool<Diligent::RefCntAutoPtr<Diligent::IShaderResourceBinding>> res_bindings;

    // set_inline_constants runs per draw; GetVariableByName is a linear scan, so cache
    // the resolved pointer (valid for the SRB's lifetime) keyed by binding RID.
    // Entry stores the variable name it was resolved for to stay correct if a binding
    // ever gains a second inline-constant variable.
    HashMap<RID, std::pair<const char*, Diligent::IShaderResourceVariable*>> inline_const_vars;

    Diligent::RefCntAutoPtr<Diligent::IVertexPool> vertex_pool;

    Ptr<Diligent::ScopedQueryHelper> pipeline_stats_query;
    Ptr<Diligent::ScopedQueryHelper> occlusion_query;
    Ptr<Diligent::DurationQueryHelper> duration_from_timestamps_query;
    Ptr<Diligent::DurationQueryHelper> pass_timers[GfxInterface::MAX_TIMESTAMP_SLOTS] = {};
    double slot_duration_ms[GfxInterface::MAX_TIMESTAMP_SLOTS]                        = {};
    Diligent::QueryDataPipelineStatistics pipeline_stats_data;
    Diligent::QueryDataOcclusion occlusion_data;
    Diligent::QueryDataDuration duration_data;
    double duration_from_timestamps = 0;

    DynamicArray<CrossQueueSpan> cross_span_free;
    DynamicArray<CrossQueueSpan> cross_span_pending;
    CrossQueueSpan cross_span_current;
    bool cross_span_armed           = false;
    bool cross_span_has_begin       = false;
    bool cross_span_has_compute_end = false;
    bool timestamps_supported       = false;
    double compute_gpu_ms           = 0.0;
    double frame_gpu_ms             = 0.0;

    const char* timestamp_names[MAX_TIMESTAMP_SLOTS] = {};

    GpuQueue active_queue  = GpuQueue::GRAPHICS;
    bool is_deferred       = false;
    RID active_deferred_id = 0;
};

} // namespace nc
