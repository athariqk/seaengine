#pragma once

#include <ncore/object/object_info.h>
#include <ncore/structs/color.h>
#include <ncore/structs/rect.h>
#include <ncore/structs/rid.h>

#include "gfx_types.h"

namespace nc {

enum class GpuQueue : uint8_t {
    GRAPHICS = 0,
    COMPUTE  = 1,
    TRANSFER = 2,
};
NENUM(
    GpuQueue, NENUM_ELEMENT( GpuQueue, GRAPHICS ), NENUM_ELEMENT( GpuQueue, COMPUTE ),
    NENUM_ELEMENT( GpuQueue, TRANSFER )
)

/**
 * @brief GfxInterface implements the facade-pattern for Render Hardware Interface (RHI).
 */
class GfxInterface : public Object {
    NCLASS( GfxInterface, Object )

public:
    virtual RID create_deferred_context( GpuQueue queue )                = 0;
    virtual void set_context_state( bool deferred, RID deferred_id = 0 ) = 0;

    /**
     * @brief Set the device context's working queue.
     */
    virtual void set_queue( GpuQueue queue ) = 0;
    /**
     * @brief Waits for the specified queue (GPU) to finish what they're doing before moving on.
     *
     * Blocks the execution of the calling thread.
     */
    virtual void sync_queue( GpuQueue queue ) = 0;

    /**
     * @brief Submits pending work recorded on `src`, then orders the `dst` queue after it.
     *
     * Non-blocking: `src`'s commands are flushed as their own queue submission and the
     * `dst` queue waits for them on the GPU (fence signal on `src`, wait attached to
     * `dst`'s next submission). The CPU keeps running, so pipelining is preserved.
     * When both queues resolve to the same hardware context this is a plain Flush(),
     * which also keeps the compute chain in a separate submission (submission split).
     */
    virtual void queue_submit_ordered( GpuQueue src, GpuQueue dst ) = 0;

    /**
     * @brief Returns the name of the graphics adapter in use.
     */
    virtual const char* get_adapter_name() const = 0;

    // Graphics pipeline

    /**
     * @brief Creates a per-window presentation target (swap chain).
     */
    virtual RID swapchain_create( const gfx::SwapChainDesc& desc )               = 0;
    virtual Vec2i swapchain_get_size( RID swapchain )                            = 0;
    virtual void swapchain_set_size( RID swapchain, Vec2i size )                 = 0;
    virtual void swapchain_present( RID swapchain, bool sync_interval )          = 0;
    virtual void* swapchain_get_view( RID swapchain, gfx::TextureViewType view ) = 0;
    virtual void swapchain_destroy( RID swapchain )                              = 0;

    virtual RID shader_create( const gfx::ShaderCreateDesc& desc ) = 0;

    /**
     * @brief Create a graphics pipeline state object.
     * @return Its RID handle.
     */
    virtual RID render_pipeline_create( const gfx::RenderPipelineDesc& desc ) = 0;
    /**
     * @brief Bind a graphics PSO to current context.
     */
    virtual void render_pipeline_bind( RID pipeline )   = 0;
    virtual void render_pipeline_reload( RID pipeline ) = 0;

    struct Viewport {
        Rect2f rect;
        float min_depth = 0;
        float max_depth = 1;
    };

    /**
     * @brief Binds one or more render targets and the depth-stencil buffer to the context.
     */
    virtual void render_target_bind( Span<const void*> render_target_views, void* depth_stencil_view = nullptr ) = 0;
    /**
     * @brief Set viewport(s) of currently bound render target.
     */
    virtual void render_target_set_viewport( Span<const Viewport> viewports ) = 0;
    /**
     * @brief Sets active scissor rects for currently bound render target.
     */
    virtual void render_target_set_scissor_rect( Span<const Rect2i> rect )                                      = 0;
    virtual void render_target_clear_color( void* render_target_view, const Color& color )                      = 0;
    virtual void render_target_clear_depth( void* depth_stencil_view, float depth = 1.0f, uint8_t stencil = 0 ) = 0;

    virtual void commands_record_begin()                     = 0;
    virtual void* commands_record_end()                      = 0;
    virtual void commands_record_execute( void* p_cmd_list ) = 0;
    virtual void commands_release()                          = 0;

    // General compute pipeline

    virtual RID compute_pipeline_create( const gfx::ComputePSODesc& desc ) = 0;
    virtual void compute_pipeline_bind( RID pipeline )                     = 0;
    /**
     * @brief Executes a dispatch compute command.
     * @param x The number of thread groups dispatch in X direction.
     * @param y The number of thread groups dispatch in Y direction.
     * @param z The number of thread groups dispatch in Z direction.
     */
    virtual void compute_dispatch( uint32_t x, uint32_t y, uint32_t z ) = 0;

    // Resources

    /**
     * @brief Create a GPU-side texture resource.
     */
    virtual RID texture_create( const gfx::TextureDesc& desc )               = 0;
    virtual void* texture_view_get( RID texture, gfx::TextureViewType view ) = 0;
    /**
     * @brief Copy a pixel rectangle into an existing USAGE_DEFAULT texture (mip 0,
     * array slice 0). The RID stays valid, unlike destroy+recreate.
     * @param row_pitch_bytes Distance in bytes between two rows in p_data.
     */
    virtual void texture_data_update(
        RID texture, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t row_pitch_bytes,
        const void* p_data
    ) = 0;
    virtual void texture_binding_update(
        RID p_texture, RID p_binding, gfx::ShaderStage p_shader_type, gfx::TextureViewType p_view_type,
        StringView p_name
    )                                                 = 0;
    virtual void texture_generate_mips( RID texture ) = 0;
    /**
     * @brief Copy data from one texture to another.
     * @param texture_src RID handle of source tex.
     * @param texture_dest RID handle of destination tex.
     * @param to_swapchain If true, texture_dest will be interpreted as a swapchain backbuffer RTV texture.
     */
    virtual void texture_blit( RID texture_src, RID texture_dest, bool to_swapchain = false ) = 0;

    virtual RID sampler_create( const gfx::SamplerDesc& desc )                       = 0;
    virtual void sampler_binding_update( RID sampler, RID binding, StringView name ) = 0;

    virtual RID buffer_create( const gfx::BufferDesc& desc )              = 0;
    virtual void* buffer_view_get( RID buffer, gfx::BufferViewType view ) = 0;
    /**
     * @brief Change what is inside an existing buffer.
     * @param p_buffer The existing GPU buffer.
     * @param p_src Source data to copy into the buffer.
     * @param p_src_size Size in bytes of the source data.
     */
    virtual void buffer_data_write( RID p_buffer, const void* p_src, size_t p_src_size, size_t p_offset = 0 ) = 0;
    /**
     * @brief Read data from an existing buffer.
     */
    virtual void buffer_data_read( RID p_buffer, void* p_dst, size_t p_dst_size ) = 0;
    /**
     * @brief Copy data from one buffer to another.
     * @param p_src_buffer RID handle of source buffer.
     * @param p_dst_buffer RID handle of destination buffer.
     */
    virtual void buffer_blit( RID p_src_buffer, RID p_dst_buffer ) = 0;
    /**
     * @brief Change which buffer a shader resource variable is currently pointing at.
     */
    virtual void buffer_binding_update(
        RID p_buffer, RID p_binding, gfx::ShaderStage p_shader_type, gfx::BufferViewType p_view_type, StringView p_name
    )                                                                                                              = 0;
    virtual void buffer_vertices_bind( Span<const RID> buffers, uint32_t slot, Span<const uint64_t> offsets = {} ) = 0;
    virtual void buffer_index_bind( RID buffer, uint32_t offset )                                                  = 0;

    /**
     * @brief Create a descriptor set.
     */
    virtual RID resource_signature_create( const gfx::ResourceSignatureDesc& desc ) = 0;

    /**
     * @brief Create a shader resource mapping.
     */
    virtual RID resource_mapping_create( Span<const gfx::ResourceMappingEntry> p_entries ) = 0;
    /**
     * @brief Add/replace a resource mapping entry.
     * @param p_is_unique Perform entry uniqueness validation check.
     */
    virtual void
    resource_mapping_set_entry( RID p_mapping, const gfx::ResourceMappingEntry& p_entry, bool p_is_unique ) = 0;

    /**
     * @brief Create shader resource binding (SRB) from a resource signature.
     * @param p_resource_signature Shader resource signature to create binding for.
     */
    virtual RID resource_binding_create( RID p_resource_signature ) = 0;
    /**
     * @brief Bulk update an SRB.
     */
    virtual void
    resource_binding_update( RID p_resource_binding, RID p_resource_mapping, gfx::ShaderStage p_shader_stages ) = 0;
    /**
     * @brief Commits shader resources to the device context.
     *
     * Before a draw or a dispatch compute command can be invoked, all required resources bound to the Shader
     * Resource Binding object and kept in its internal shader resource cache must be committed to the pipeline.
     */
    virtual void resource_binding_commit( RID resource_binding ) = 0;

    virtual void set_inline_constants(
        RID resource_binding, const char* variable_name, const void* data, gfx::ShaderStage p_shader_stage,
        uint32_t first_constant, uint32_t num_constants
    ) = 0;

    virtual bool owns( RID rid ) = 0;
    virtual bool free( RID rid ) = 0;

    // Drawing

    /**
     * @brief Submit draw call to the GPU.
     */
    virtual void draw( uint32_t vertex_count, uint32_t start_vertex = 0, uint32_t instance_count = 1 ) = 0;
    /**
     * @brief Submit draw call with index info to the GPU.
     */
    virtual void draw_indexed(
        uint32_t index_count, uint32_t start_index = 0, int32_t base_vertex = 0, uint32_t instance_count = 1,
        uint32_t first_instance = 0
    ) = 0;

    // Utilities

    virtual void load_pso_cache() = 0;
    virtual void save_pso_cache() = 0;

    static constexpr uint32_t MAX_TIMESTAMP_SLOTS = 12;

    struct Stats {
        uint64_t input_vertices       = 0;
        uint64_t input_primitives     = 0;
        uint64_t vs_invocations       = 0;
        uint64_t gs_invocations       = 0;
        uint64_t ps_invocations       = 0;
        uint64_t clipping_invocations = 0;
        uint64_t clipping_primitives  = 0;

        uint64_t occlusion_samples_passed = 0;

        double timestamps_ms[MAX_TIMESTAMP_SLOTS] = {};
        double gpu_duration_ms                    = 0.0; // graphics queue only
        double compute_gpu_ms                     = 0.0; // compute queue only
        double frame_gpu_ms                       = 0.0; // compute start -> graphics end
    };

    virtual void designate_timestamp_slot( uint32_t slot, const char* name ) = 0;
    virtual const char* get_timestamp_name( uint32_t slot ) const            = 0;

    /**
     * @brief Record a GPU timestamp at the current point on the active queue.
     *
     * `slot` is a small per-frame index identifying the measured region; it must be
     * paired with a matching timestamp_end() and used at most once per frame per slot.
     */
    virtual void timestamp_begin( uint32_t slot ) = 0;
    /**
     * @brief End the region begun by timestamp_begin(slot).
     * @return Duration in miliseconds, or a negative value when the data is not available yet.
     */
    virtual double timestamp_end( uint32_t slot ) = 0;

    virtual double get_timestamp_ms( uint32_t slot ) const = 0;

    virtual void begin_general_queries() = 0;
    virtual void end_general_queries()   = 0;
    virtual Stats get_stats()            = 0;
};

} // namespace nc
