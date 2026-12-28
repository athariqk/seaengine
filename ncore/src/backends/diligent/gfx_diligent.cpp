// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: gfx_diligent.cpp

#include "gfx_diligent.h"

#include <BasicTypes.h>
#include <DebugOutput.h>
#include <EngineMemory.h>
#include <GraphicsTypes.h>
#include <MapHelper.hpp>
#include <cstring>

#include <ncore/utils/log.h>
#include <ncore/utils/profiler.h>

#include "diligent_allocator.h"
#include "diligent_type_helpers.h"

#include <vulkan/vulkan_core.h>

namespace nc {

static void DILIGENT_CALL_TYPE OutputMessageCallbackDiligent(
    enum Diligent::DEBUG_MESSAGE_SEVERITY Severity, const Diligent::Char* Message, const Diligent::Char* Function,
    const Diligent::Char* File, int Line
)
{
    switch (Severity) {
        case Diligent::DEBUG_MESSAGE_SEVERITY_INFO:
            NC_LOG( log::GRAPHICS, log::Level::Info, File, Function, Line, "{}", Message );
            break;
        case Diligent::DEBUG_MESSAGE_SEVERITY_WARNING:
            NC_LOG( log::GRAPHICS, log::Level::Warn, File, Function, Line, "{}", Message );
            break;
        case Diligent::DEBUG_MESSAGE_SEVERITY_ERROR:
            NC_LOG( log::GRAPHICS, log::Level::Error, File, Function, Line, "{}", Message );
            break;
        case Diligent::DEBUG_MESSAGE_SEVERITY_FATAL_ERROR:
            NC_LOG( log::GRAPHICS, log::Level::Fatal, File, Function, Line, "{}", Message );
            break;
    }
}

// ---------------------------------------------------------------------------

static NcoreDiligentAllocator allocator;

static constexpr Diligent::Uint32 QUERY_PENDING_LIMIT = 12;

static const char* adapter_type_name( Diligent::ADAPTER_TYPE type )
{
    switch (type) {
        case Diligent::ADAPTER_TYPE_INTEGRATED:
            return "integrated";
        case Diligent::ADAPTER_TYPE_DISCRETE:
            return "discrete";
        case Diligent::ADAPTER_TYPE_SOFTWARE:
            return "software";
        default:
            return "unknown";
    }
}

DiligentGfxImpl::DiligentGfxImpl()
{
    Diligent::SetRawAllocator( &allocator );

    engine_factory = Diligent::LoadAndGetEngineFactoryVk();
    engine_factory->SetMessageCallback( OutputMessageCallbackDiligent );

    auto vk_version = engine_factory->GetVulkanVersion();
    NC_LOG_INFO_C( log::GRAPHICS, "Vulkan version: {}.{}", vk_version.Major, vk_version.Minor );

    Diligent::Uint32 num_adapters;
    engine_factory->EnumerateAdapters( vk_version, num_adapters, nullptr );
    NC_ASSERT_MSG( num_adapters > 0, "This machine has no video adapter, this is catastrophic" );
    DynamicArray<Diligent::GraphicsAdapterInfo> adapters;
    adapters.resize( num_adapters );
    engine_factory->EnumerateAdapters( vk_version, num_adapters, adapters.data() );

    for (Diligent::Uint32 i = 0; i < num_adapters; ++i) {
        NC_LOG_DEBUG_C(
            log::GRAPHICS, "Vulkan adapter {}: '{}' ({}, {} queue families)", i, adapters[i].Description,
            adapter_type_name( adapters[i].Type ), adapters[i].NumQueues
        );
    }

    {
        Diligent::EngineVkCreateInfo ci;

        // Required for SPIR-V DrawParameters capability emitted by Slang when
        // shaders use SV_InstanceID / SV_VertexID.
        VkPhysicalDeviceVulkan11Features vk11_features{};
        vk11_features.sType                = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES;
        vk11_features.shaderDrawParameters = VK_TRUE;
        ci.pDeviceExtensionFeatures        = &vk11_features;

#if defined( NC_DEBUG )
        ci.EnableValidation            = true;
        ci.ValidationFlags             = Diligent::VALIDATION_FLAG_CHECK_SHADER_BUFFER_SIZE;
        ci.FeaturesVk.DynamicRendering = Diligent::DEVICE_FEATURE_STATE_OPTIONAL;
#else
        ci.EnableValidation            = false;
        ci.FeaturesVk.DynamicRendering = Diligent::DEVICE_FEATURE_STATE_ENABLED;
#endif
        ci.DynamicHeapSize                    = 64 << 20;
        ci.MainDescriptorPoolSize             = { 8192, 1024, 8192, 8192, 1024, 4096, 4096, 1024, 1024, 256, 256 };
        ci.DynamicDescriptorPoolSize          = { 2048, 256, 2048, 2048, 256, 1024, 1024, 256, 256, 64, 64 };
        ci.Features.MultiViewport             = Diligent::DEVICE_FEATURE_STATE_OPTIONAL;
        ci.Features.PipelineStatisticsQueries = Diligent::DEVICE_FEATURE_STATE_OPTIONAL;
        ci.Features.OcclusionQueries          = Diligent::DEVICE_FEATURE_STATE_OPTIONAL;
        ci.Features.TimestampQueries          = Diligent::DEVICE_FEATURE_STATE_OPTIONAL;
        ci.Features.WireframeFill             = Diligent::DEVICE_FEATURE_STATE_OPTIONAL;

        // defaulting to the zeroth adapter (might be a integrated gfx on mobile platforms)
        Diligent::Uint32 adapter_index = 0;
        for (Diligent::Uint32 i = 0; i < num_adapters; ++i) {
            // search through all adapters till we hit discrete gfx
            if (adapters[i].Type == Diligent::ADAPTER_TYPE_DISCRETE) {
                adapter_index = i;
                break;
            }
        }
        ci.AdapterId = adapter_index;

        const auto& adapter_info = adapters[adapter_index];

        if (adapter_info.Type != Diligent::ADAPTER_TYPE_DISCRETE) {
            NC_LOG_WARN_C(
                log::GRAPHICS, "No discrete graphics adapter enumerated, falling back to adapter {}: {}", adapter_index,
                adapter_info.Description
            );
        }

        // find correct QueueId indices based on actual QueueType bitmasks
        Diligent::Uint8 gfx_queue_id  = Diligent::COMMAND_QUEUE_TYPE_UNKNOWN;
        Diligent::Uint8 comp_queue_id = Diligent::COMMAND_QUEUE_TYPE_UNKNOWN;
        Diligent::Uint8 tx_queue_id   = Diligent::COMMAND_QUEUE_TYPE_UNKNOWN;

        for (Diligent::Uint32 q = 0; q < adapter_info.NumQueues; ++q) {
            const auto& q_info = adapter_info.Queues[q];

            // pick primary queue with Graphics support
            if (gfx_queue_id == Diligent::COMMAND_QUEUE_TYPE_UNKNOWN &&
                ( q_info.QueueType & Diligent::COMMAND_QUEUE_TYPE_GRAPHICS )) {
                gfx_queue_id = static_cast<Diligent::Uint8>( q );
            }
            // pick queue with Compute support (prefer queue 2 if available for Async Compute)
            if (( q_info.QueueType & Diligent::COMMAND_QUEUE_TYPE_COMPUTE ) &&
                ( comp_queue_id == Diligent::COMMAND_QUEUE_TYPE_UNKNOWN || q == 2 )) {
                comp_queue_id = static_cast<Diligent::Uint8>( q );
            }
            // pick queue with Transfer support
            if (tx_queue_id == Diligent::COMMAND_QUEUE_TYPE_UNKNOWN &&
                ( q_info.QueueType & Diligent::COMMAND_QUEUE_TYPE_TRANSFER )) {
                tx_queue_id = static_cast<Diligent::Uint8>( q );
            }
        }

        // fallback to Queue 0 if dedicated capabilities weren't found on isolated queues
        if (gfx_queue_id == Diligent::COMMAND_QUEUE_TYPE_UNKNOWN)
            gfx_queue_id = 0;
        if (comp_queue_id == Diligent::COMMAND_QUEUE_TYPE_UNKNOWN)
            comp_queue_id = gfx_queue_id;
        if (tx_queue_id == Diligent::COMMAND_QUEUE_TYPE_UNKNOWN)
            tx_queue_id = gfx_queue_id;

        Diligent::ImmediateContextCreateInfo ctx_info[3] = {
            { "Graphics", gfx_queue_id, Diligent::QUEUE_PRIORITY_MEDIUM },
            { "Compute", comp_queue_id, Diligent::QUEUE_PRIORITY_MEDIUM },
            // TODO: diligent won't let us have different queue priorities for some reason
            { "Transfer", tx_queue_id, Diligent::QUEUE_PRIORITY_MEDIUM }
        };

        if (comp_queue_id != gfx_queue_id && tx_queue_id != gfx_queue_id) {
            ci.NumImmediateContexts              = 3;
            ci.pImmediateContextInfo             = ctx_info;
            Diligent::IDeviceContext* raw_ctx[3] = {};
            engine_factory->CreateDeviceAndContextsVk( ci, &device, raw_ctx );
            NC_ASSERT_MSG( device, "Failed to create a Vulkan device" );
            ctx_gfx.Attach( raw_ctx[0] );
            ctx_comp.Attach( raw_ctx[1] );
            ctx_tx.Attach( raw_ctx[2] );
        } else {
            ci.NumImmediateContexts  = 0;
            ci.pImmediateContextInfo = nullptr;
            engine_factory->CreateDeviceAndContextsVk( ci, &device, &ctx_gfx );
            NC_ASSERT_MSG( device, "Failed to create a Vulkan device" );
            ctx_comp = ctx_gfx;
            ctx_tx   = ctx_gfx;
        }

        NC_ASSERT_MSG( ctx_gfx, "Failed to create Vulkan device contexts" );
    }

    {
        Diligent::FenceDesc fence_desc;
        fence_desc.Type = Diligent::FENCE_TYPE_GENERAL; // required for DeviceWaitForFence
        fence_desc.Name = "CrossQueueFence";
        device->CreateFence( fence_desc, &queue_fence );
    }

    const Diligent::DeviceFeatures& features = device->GetDeviceInfo().Features;
    if (features.PipelineStatisticsQueries) {
        Diligent::QueryDesc queryDesc;
        queryDesc.Name = "Pipeline statistics query";
        queryDesc.Type = Diligent::QUERY_TYPE_PIPELINE_STATISTICS;
        pipeline_stats_query.reset( new Diligent::ScopedQueryHelper{ device, queryDesc, 2, QUERY_PENDING_LIMIT } );
    }

    if (features.OcclusionQueries) {
        Diligent::QueryDesc queryDesc;
        queryDesc.Name = "Occlusion query";
        queryDesc.Type = Diligent::QUERY_TYPE_OCCLUSION;
        occlusion_query.reset( new Diligent::ScopedQueryHelper{ device, queryDesc, 2, QUERY_PENDING_LIMIT } );
    }

    timestamps_supported = features.TimestampQueries != Diligent::DEVICE_FEATURE_STATE_DISABLED;
    if (timestamps_supported) {
        duration_from_timestamps_query.reset( new Diligent::DurationQueryHelper{ device, 2, QUERY_PENDING_LIMIT } );
        cross_span_free.reserve( 4 );
        for (int i = 0; i < 2; ++i)
            cross_span_free.push_back( create_cross_queue_span_() );
        arm_cross_queue_span_();
    }
}

DiligentGfxImpl::~DiligentGfxImpl()
{
    ctx_gfx->Flush();
    ctx_comp->Flush();
    ctx_tx->Flush();
}

RID DiligentGfxImpl::create_deferred_context( GpuQueue queue )
{
    Diligent::RefCntAutoPtr<Diligent::IDeviceContext> out;
    device->CreateDeferredContext( &out );
    switch (queue) {
        case GpuQueue::GRAPHICS: {
            auto rid   = ctx_gfx_defer.acquire();
            auto entry = ctx_gfx_defer.get( rid );
            NC_VERIFY( entry );
            *entry = out;
            return rid;
        }
        case GpuQueue::COMPUTE: {
            auto rid   = ctx_comp_defer.acquire();
            auto entry = ctx_comp_defer.get( rid );
            NC_VERIFY( entry );
            *entry = out;
            return rid;
        }
        case GpuQueue::TRANSFER: {
            auto rid   = ctx_tx_defer.acquire();
            auto entry = ctx_tx_defer.get( rid );
            NC_VERIFY( entry );
            *entry = out;
            return rid;
        }
    }
    NC_ASSERT_MSG( false, "Unhandled GpuQueue" );
    return 0;
}

void DiligentGfxImpl::set_context_state( bool deferred, RID deferred_id )
{
    is_deferred        = deferred_id.is_valid() ? deferred : false;
    active_deferred_id = deferred_id;
}

void DiligentGfxImpl::set_queue( GpuQueue queue )
{
    // NC_LOG_DEBUG_C( log::GRAPHICS, "Setting GPU queue to {}", TypeDB::get()->get_enum_name( &queue ) );
    active_queue = queue;
}

void DiligentGfxImpl::sync_queue( GpuQueue queue )
{
    auto& ctx = queue == GpuQueue::GRAPHICS ? ctx_gfx : queue == GpuQueue::COMPUTE ? ctx_comp : ctx_tx;
    ctx->WaitForIdle();
}

void DiligentGfxImpl::queue_submit_ordered( GpuQueue src, GpuQueue dst )
{
    if (src == dst)
        return;

    auto ctx_of = []( Diligent::RefCntAutoPtr<Diligent::IDeviceContext>& c ) { return c.RawPtr(); };
    Diligent::IDeviceContext* src_ctx = src == GpuQueue::GRAPHICS  ? ctx_of( ctx_gfx )
                                        : src == GpuQueue::COMPUTE ? ctx_of( ctx_comp )
                                                                   : ctx_of( ctx_tx );
    Diligent::IDeviceContext* dst_ctx = dst == GpuQueue::GRAPHICS  ? ctx_of( ctx_gfx )
                                        : dst == GpuQueue::COMPUTE ? ctx_of( ctx_comp )
                                                                   : ctx_of( ctx_tx );

    if (!src_ctx || !dst_ctx || !queue_fence)
        return;

    if (src == GpuQueue::COMPUTE)
        record_cross_queue_compute_end_( src_ctx );

    if (src_ctx == dst_ctx) {
        // Same physical queue (e.g. single-family iGPU adapters): still submit what has
        // been recorded so far so the compute chain lands in its own queue submission.
        src_ctx->Flush();
        return;
    }

    const uint64_t value = ++queue_fence_value;
    src_ctx->EnqueueSignal( queue_fence, value );
    // EnqueueSignal does not flush; flush so the signal value becomes pending before dst waits.
    src_ctx->Flush();
    dst_ctx->DeviceWaitForFence( queue_fence, value );
}

const char* DiligentGfxImpl::get_adapter_name() const
{
    return device->GetAdapterInfo().Description;
}

RID DiligentGfxImpl::swapchain_create( const gfx::SwapChainDesc& desc )
{
    if (!desc.native_whnd) {
        NC_LOG_ERROR_C( log::GRAPHICS, "No native window handle supplied for new swap chain" );
        return RID();
    }

    Diligent::NativeWindow native;
#if defined( _WIN32 )
    native.hWnd = desc.native_whnd;
#else
    NC_ASSERT_MSG( false, "Native window handle retrieval not implemented for this platform" );
#endif

    Diligent::RefCntAutoPtr<Diligent::ISwapChain> out;
    Diligent::SwapChainDesc ddesc;
    ddesc.ColorBufferFormat = DiligentTypeHelpers::translate_tex_format( desc.color_format );
    ddesc.DepthBufferFormat = DiligentTypeHelpers::translate_tex_format( desc.depth_format );
    ddesc.Usage             = static_cast<Diligent::SWAP_CHAIN_USAGE_FLAGS>( desc.usage );
    ddesc.Width             = static_cast<Diligent::Uint32>( desc.initial_size.x );
    ddesc.Height            = static_cast<Diligent::Uint32>( desc.initial_size.y );
    ddesc.BufferCount       = static_cast<Diligent::Uint32>( desc.buffer_count );
    ddesc.IsPrimary         = static_cast<Diligent::Bool>( desc.is_primary );
    engine_factory->CreateSwapChainVk( device, ctx_gfx, ddesc, native, &out );
    NC_ASSERT_MSG( out, "Failed to create Vulkan swap chain" );

    auto rid    = swapchains.acquire();
    auto handle = swapchains.get_or_fail( rid );
    *handle     = std::move( out );

    return rid;
}

Vec2i DiligentGfxImpl::swapchain_get_size( RID sc )
{
    auto entry  = swapchains.get_or_fail( sc );
    auto width  = ( *entry )->GetDesc().Width;
    auto height = ( *entry )->GetDesc().Height;
    return Vec2i( width, height );
}

void DiligentGfxImpl::swapchain_set_size( RID sc, Vec2i size )
{
    auto entry      = swapchains.get_or_fail( sc );
    auto& desc      = ( *entry )->GetDesc();
    auto new_width  = static_cast<Diligent::Uint32>( size.x );
    auto new_height = static_cast<Diligent::Uint32>( size.y );
    if (desc.Width != new_width || desc.Height != new_height) {
        ( *entry )->Resize( new_width, new_height );
        NC_LOG_DEBUG_C(
            log::GRAPHICS, "Swapchain RID={} size is different, setting to {}x{}", sc.value, new_width, new_height
        );
    }
}

void DiligentGfxImpl::swapchain_present( RID sc, bool sync_interval )
{
    NC_ZONE_COLOR( "gfx::swapchain_present", NC_COLOR_RENDER )
    auto entry = swapchains.get_or_fail( sc );
    ( *entry )->Present( sync_interval ? 1 : 0 );
}

void* DiligentGfxImpl::swapchain_get_view( RID sc, gfx::TextureViewType view )
{
    auto entry = swapchains.get_or_fail( sc );
    switch (view) {
        case gfx::TextureViewType::RENDER_TARGET:
            return ( *entry )->GetCurrentBackBufferRTV();
        case gfx::TextureViewType::DEPTH_STENCIL:
            return ( *entry )->GetDepthBufferDSV();
        default:
            break;
    }
    return nullptr;
}

void DiligentGfxImpl::swapchain_destroy( RID target )
{
    NC_LOG_TRACE_C( log::GRAPHICS, "Destroying swap chain (RID: {})", target.value );
    swapchains.release( target );
}

RID DiligentGfxImpl::shader_create( const gfx::ShaderCreateDesc& desc )
{
    // FNV-1a over the bytecode words; identical precompiled SPIR-V requested from
    // multiple _materials returns one shared RID (see shader_bytecode_cache).
    uint64_t h = 0xcbf29ce484222325ull;
    for (uint32_t word : desc.bytecode) {
        h ^= static_cast<uint64_t>( word );
        h *= 0x100000001b3ull;
    }
    const ShaderBcKey bc_key{ h, desc.bytecode.size_bytes(), desc.stage };
    if (auto it = shader_bytecode_cache.find( bc_key ); it != shader_bytecode_cache.end()) {
        NC_LOG_TRACE_C( log::GRAPHICS, "shader_create: dedup hit for '{}'", desc.name );
        ++shader_use_counts[it->second];
        return it->second;
    }

    Diligent::ShaderCreateInfo ci;
    ci.Desc.Name                       = desc.name.data();
    ci.Desc.ShaderType                 = DiligentTypeHelpers::translate_shader_stage( desc.stage );
    ci.Desc.UseCombinedTextureSamplers = false;
    ci.LoadConstantBufferReflection    = false;
    ci.ByteCode                        = desc.bytecode.data();
    ci.ByteCodeSize                    = desc.bytecode.size_bytes();

    auto handle = shaders.acquire();
    auto shader = shaders.get( handle );
    NC_VERIFY( shader );
    device->CreateShader( ci, &*shader );

    shader_bytecode_cache.emplace( bc_key, handle );
    shader_use_counts[handle] = 1;
    return handle;
}

// ---------------------------------------------------------------------------
// Render pipeline
// ---------------------------------------------------------------------------

RID DiligentGfxImpl::render_pipeline_create( const gfx::RenderPipelineDesc& desc )
{
    Diligent::RefCntAutoPtr<Diligent::IPipelineState> pso;
    {
        Diligent::GraphicsPipelineStateCreateInfo ci;
        ci.PSODesc.Name = desc.debug_name.c_str();
        if (desc.vertex_shader) {
            auto vs = shaders.get( desc.vertex_shader );
            NC_VERIFY( vs );
            ci.pVS = *vs;
        }
        if (desc.pixel_shader) {
            auto ps = shaders.get( desc.pixel_shader );
            NC_VERIFY( ps );
            ci.pPS = *ps;
        }

        auto& gp                                = ci.GraphicsPipeline;
        auto& rsdesc                            = desc.rasterizer_state;
        auto& dsdesc                            = desc.depth_stencil_state;
        auto& bsdesc                            = desc.blend_state.render_targets[0];
        gp.RasterizerDesc.FillMode              = DiligentTypeHelpers::translate_fill_mode( rsdesc.fill );
        gp.RasterizerDesc.CullMode              = DiligentTypeHelpers::translate_cull( rsdesc.cull );
        gp.RasterizerDesc.FrontCounterClockwise = static_cast<Diligent::Bool>( rsdesc.front_ccw );
        gp.RasterizerDesc.DepthBias             = static_cast<Diligent::Int32>( rsdesc.depth_bias_constant );
        gp.RasterizerDesc.SlopeScaledDepthBias  = rsdesc.depth_bias_slope;
        gp.RasterizerDesc.DepthBiasClamp        = rsdesc.depth_bias_clamp;
        gp.RasterizerDesc.DepthClipEnable       = static_cast<Diligent::Bool>( !rsdesc.depth_clamp_enable );
        gp.RasterizerDesc.ScissorEnable         = static_cast<Diligent::Bool>( rsdesc.scissor_enable );
        gp.DepthStencilDesc.DepthEnable         = static_cast<Diligent::Bool>( dsdesc.depth_test );
        gp.DepthStencilDesc.DepthWriteEnable    = static_cast<Diligent::Bool>( dsdesc.depth_write );
        gp.DepthStencilDesc.DepthFunc           = DiligentTypeHelpers::translate_comp_func( dsdesc.depth_func );
        gp.DepthStencilDesc.StencilEnable       = static_cast<Diligent::Bool>( dsdesc.stencil_test );
        gp.DepthStencilDesc.StencilReadMask     = dsdesc.stencil_read_mask;
        gp.DepthStencilDesc.StencilWriteMask    = dsdesc.stencil_write_mask;
        DiligentTypeHelpers::apply_depth_stencil_op( gp.DepthStencilDesc.BackFace, dsdesc.back );
        DiligentTypeHelpers::apply_depth_stencil_op( gp.DepthStencilDesc.FrontFace, dsdesc.front );
        gp.BlendDesc.RenderTargets[0].BlendEnable    = static_cast<Diligent::Bool>( bsdesc.enable );
        gp.BlendDesc.RenderTargets[0].SrcBlend       = DiligentTypeHelpers::translate_blend_factor( bsdesc.src_color );
        gp.BlendDesc.RenderTargets[0].DestBlend      = DiligentTypeHelpers::translate_blend_factor( bsdesc.dst_color );
        gp.BlendDesc.RenderTargets[0].BlendOp        = DiligentTypeHelpers::translate_blend_op( bsdesc.op_color );
        gp.BlendDesc.RenderTargets[0].SrcBlendAlpha  = DiligentTypeHelpers::translate_blend_factor( bsdesc.src_alpha );
        gp.BlendDesc.RenderTargets[0].DestBlendAlpha = DiligentTypeHelpers::translate_blend_factor( bsdesc.dst_alpha );
        gp.BlendDesc.RenderTargets[0].BlendOpAlpha   = DiligentTypeHelpers::translate_blend_op( bsdesc.op_alpha );
        gp.BlendDesc.RenderTargets[0].RenderTargetWriteMask = static_cast<Diligent::COLOR_MASK>( bsdesc.write_mask );
        gp.BlendDesc.AlphaToCoverageEnable  = static_cast<Diligent::Bool>( desc.blend_state.alpha_to_coverage );
        gp.BlendDesc.IndependentBlendEnable = Diligent::False;
        gp.PrimitiveTopology                = DiligentTypeHelpers::translate_prim_topology( desc.primitive_topology );
        gp.NumRenderTargets                 = 1; // TODO: multiple render target
        gp.RTVFormats[0]                    = DiligentTypeHelpers::translate_tex_format( desc.render_target_format );
        gp.DSVFormat                        = DiligentTypeHelpers::translate_tex_format( desc.depth_stencil_format );
        gp.NumViewports                     = 1; // TODO: multiple viewports
        gp.SmplDesc.Count                   = desc.multisample_state.count;
        gp.SmplDesc.Quality                 = desc.multisample_state.quality;

        DynamicArray<Diligent::LayoutElement> inputs;
        for (const auto& elem : desc.vert_layout) {
            Diligent::LayoutElement le{};
            le.HLSLSemantic         = elem.hlsl_semantic.data();
            le.InputIndex           = elem.location;
            le.BufferSlot           = elem.buffer_slot;
            le.NumComponents        = DiligentTypeHelpers::translate_value_num_components( elem.type );
            le.ValueType            = DiligentTypeHelpers::translate_value_type( elem.type );
            le.IsNormalized         = static_cast<Diligent::Bool>( elem.normalized );
            le.RelativeOffset       = elem.relative_offset;
            le.Stride               = static_cast<Diligent::Uint32>( elem.stride );
            le.Frequency            = DiligentTypeHelpers::translate_vertex_frequency( elem.frequency );
            le.InstanceDataStepRate = elem.instance_step_rate;
            inputs.push_back( le );
        }
        ci.GraphicsPipeline.InputLayout.NumElements    = static_cast<Diligent::Uint32>( inputs.size() );
        ci.GraphicsPipeline.InputLayout.LayoutElements = inputs.data();

        DynamicArray<Diligent::IPipelineResourceSignature*> sigs;
        for (auto& rid : desc.resource_signatures) {
            auto entry = res_signatures.get( rid );
            NC_ASSERT_MSG( entry && entry->RawPtr(), "A valid resource signature is required for render PSO creation" );
            sigs.push_back( entry->RawPtr() );
        }
        if (!sigs.empty()) {
            ci.ppResourceSignatures    = sigs.data();
            ci.ResourceSignaturesCount = static_cast<Diligent::Uint32>( sigs.size() );
        }

        device->CreateGraphicsPipelineState( ci, &pso );

        if (pso) {
            std::string layout_summary;
            for (auto& e : inputs) {
                if (!layout_summary.empty())
                    layout_summary += ", ";
                layout_summary += std::format( "slot{}:loc{}", e.BufferSlot, e.InputIndex );
            }
            NC_LOG_INFO_C(
                log::GRAPHICS, "PSO '{}' created OK. Layout=[{}] sigs={} RTV='{}'", desc.debug_name, layout_summary,
                desc.resource_signatures.size(), TypeDB::get()->get_enum_name( &desc.render_target_format )
            );
        } else {
            NC_LOG_ERROR_C( log::GRAPHICS, "FAILED to create render PSO '{}'", desc.debug_name );
        }
    }
    NC_VERIFY( pso );

    RID handle = pipelines.acquire();
    auto entry = pipelines.get( handle );
    NC_ASSERT_MSG( entry, "Failed to acquire new render pipeline state object" );
    *entry = std::move( pso );

    return handle;
}

void DiligentGfxImpl::render_pipeline_bind( RID p_pipeline )
{
    auto entry = pipelines.get( p_pipeline );
    NC_VERIFY( entry );
    NC_LOG_TRACE_C( log::GRAPHICS, "render_pipeline_bind: rid={}", p_pipeline.value );
    get_active_ctx_()->SetPipelineState( *entry );
}

void DiligentGfxImpl::render_pipeline_reload( RID p_pipeline )
{
    auto entry = pipelines.get( p_pipeline );
    NC_VERIFY( entry );
    entry->Release();
    pipelines.release( p_pipeline );
}

// ---------------------------------------------------------------------------

void DiligentGfxImpl::render_target_bind( Span<const void*> rtvs, void* dsv )
{
    auto views    = reinterpret_cast<Diligent::ITextureView**>( const_cast<void**>( rtvs.data() ) );
    auto dsv_view = static_cast<Diligent::ITextureView*>( dsv );
    get_active_ctx_()->SetRenderTargets(
        static_cast<Diligent::Uint32>( rtvs.size() ), views, dsv_view,
        Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
    );
}

void DiligentGfxImpl::render_target_set_viewport( Span<const Viewport> p_viewports )
{
    NC_LOG_TRACE_C(
        log::GRAPHICS, "set_viewport: {} viewports (first: {:.0f},{:.0f} {:.0f}x{:.0f})", p_viewports.size(),
        p_viewports[0].rect.x, p_viewports[0].rect.y, p_viewports[0].rect.w, p_viewports[0].rect.h
    );
    get_active_ctx_()->SetViewports(
        static_cast<Diligent::Uint32>( p_viewports.size() ),
        reinterpret_cast<const Diligent::Viewport*>( p_viewports.data() ), 0, 0
    );
}

void DiligentGfxImpl::render_target_set_scissor_rect( Span<const Rect2i> p_rects )
{
    if (p_rects.empty())
        return;
    NC_LOG_TRACE_C(
        log::GRAPHICS, "set_scissor: {} rects (first: {},{} {},{})", p_rects.size(), p_rects[0].x, p_rects[0].y,
        p_rects[0].w, p_rects[0].h
    );
    constexpr size_t kMaxRects = 16;
    const size_t count         = ( std::min ) ( p_rects.size(), kMaxRects );
    Diligent::Rect converted[kMaxRects];
    for (size_t i = 0; i < count; ++i) {
        const Rect2i& r = p_rects[i];
        converted[i]    = Diligent::Rect( r.x, r.y, r.x + r.w, r.y + r.h );
    }
    get_active_ctx_()->SetScissorRects( static_cast<Diligent::Uint32>( count ), converted, 0, 0 );
}

void DiligentGfxImpl::render_target_clear_color( void* rtv, const Color& color )
{
    auto* view          = static_cast<Diligent::ITextureView*>( rtv );
    const float rgba[4] = { color.r / 255.0f, color.g / 255.0f, color.b / 255.0f, color.a / 255.0f };
    NC_LOG_TRACE_C( log::GRAPHICS, "clear_color: r={} g={} b={} a={}", color.r, color.g, color.b, color.a );
    get_active_ctx_()->ClearRenderTarget( view, rgba, Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION );
}

void DiligentGfxImpl::render_target_clear_depth( void* dsv, float depth, uint8_t stencil )
{
    auto* view = static_cast<Diligent::ITextureView*>( dsv );
    get_active_ctx_()->ClearDepthStencil(
        view, Diligent::CLEAR_DEPTH_FLAG | Diligent::CLEAR_STENCIL_FLAG, depth, stencil,
        Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
    );
}

void DiligentGfxImpl::commands_record_begin()
{
    get_active_ctx_()->Begin( get_imm_ctx_()->GetDesc().ContextId );
}

void* DiligentGfxImpl::commands_record_end()
{
    get_active_ctx_()->FinishCommandList( cmd_list.ReleaseAndGetAddressOf() );
    return cmd_list.RawPtr();
}

void DiligentGfxImpl::commands_record_execute( void* p_cmd_list )
{
    auto casted                     = reinterpret_cast<Diligent::ICommandList*>( p_cmd_list );
    Diligent::ICommandList* temp[1] = { casted };
    get_active_ctx_()->ExecuteCommandLists( 1, temp );
}

void DiligentGfxImpl::commands_release()
{
    get_active_ctx_()->FinishFrame();
}

// ---------------------------------------------------------------------------

RID DiligentGfxImpl::compute_pipeline_create( const gfx::ComputePSODesc& desc )
{
    auto cs = shaders.get( desc.compute_shader );
    NC_VERIFY( cs );

    Diligent::RefCntAutoPtr<Diligent::IPipelineState> pso;
    {
        Diligent::ComputePipelineStateCreateInfo ci;
        ci.PSODesc.Name         = desc.debug_name.c_str();
        ci.PSODesc.PipelineType = Diligent::PIPELINE_TYPE_COMPUTE;
        // ci.PSODesc.ImmediateContextMask = ctx_comp->GetDesc().ContextId + 1; // TODO: deferred queue
        ci.pCS = *cs;

        DynamicArray<Diligent::IPipelineResourceSignature*> sigs;
        for (const auto& sig : desc.resource_signatures) {
            auto entry = res_signatures.get( sig );
            NC_ASSERT_MSG(
                entry && entry->RawPtr(), "A valid resource signature is required for Compute PSO creation"
            );
            sigs.push_back( entry->RawPtr() );
        }
        if (!sigs.empty()) {
            ci.ppResourceSignatures    = sigs.data();
            ci.ResourceSignaturesCount = static_cast<Diligent::Uint32>( sigs.size() );
        }

        device->CreateComputePipelineState( ci, &pso );

        if (pso) {
            NC_LOG_INFO_C( log::GRAPHICS, "Compute PSO '{}' created OK. sigs={}", desc.debug_name, sigs.size() );
        } else {
            NC_LOG_ERROR_C( log::GRAPHICS, "FAILED to create compute PSO '{}'", desc.debug_name );
        }
    }
    NC_VERIFY( pso );

    RID handle = pipelines.acquire();
    auto entry = pipelines.get( handle );
    NC_ASSERT_MSG( entry, "Failed to acquire new compute pipeline state object" );
    *entry = std::move( pso );

    return handle;
}

void DiligentGfxImpl::compute_pipeline_bind( RID pipeline )
{
    auto entry = pipelines.get_or_fail( pipeline );
    NC_LOG_TRACE_C( log::GRAPHICS, "compute_pipeline_bind: rid={}", pipeline.value );
    get_active_ctx_()->SetPipelineState( *entry );
}

void DiligentGfxImpl::compute_dispatch( uint32_t x, uint32_t y, uint32_t z )
{
    NC_LOG_TRACE_C( log::GRAPHICS, "compute dispatch: {}x{}x{}", x, y, z );
    record_cross_queue_begin_();
    Diligent::DispatchComputeAttribs attrs;
    attrs.ThreadGroupCountX = x;
    attrs.ThreadGroupCountY = y;
    attrs.ThreadGroupCountZ = z;
    get_active_ctx_()->DispatchCompute( attrs );
}

// ---------------------------------------------------------------------------
// Textures
// ---------------------------------------------------------------------------

RID DiligentGfxImpl::texture_create( const gfx::TextureDesc& desc )
{
    Diligent::TextureDesc ddesc;
    ddesc.Name           = desc.debug_name.c_str();
    ddesc.Type           = DiligentTypeHelpers::translate_resource_dim( desc.dimension, desc.array_size );
    ddesc.Width          = desc.width;
    ddesc.Height         = desc.height;
    ddesc.Format         = DiligentTypeHelpers::translate_tex_format( desc.format );
    ddesc.ArraySize      = desc.array_size;
    ddesc.MipLevels      = desc.mip_levels;
    ddesc.SampleCount    = desc.sample_count;
    ddesc.Usage          = static_cast<Diligent::USAGE>( desc.usage );
    ddesc.BindFlags      = static_cast<Diligent::BIND_FLAGS>( desc.bind_mask );
    ddesc.CPUAccessFlags = static_cast<Diligent::CPU_ACCESS_FLAGS>( desc.cpu_access_mask );
    ddesc.MiscFlags = desc.generate_mips ? Diligent::MISC_TEXTURE_FLAG_GENERATE_MIPS : Diligent::MISC_TEXTURE_FLAG_NONE;

    Diligent::RefCntAutoPtr<Diligent::ITexture> texture;

    if (desc.dimension == gfx::ResourceDimension::DIM_CUBE) {
        NC_ASSERT_MSG( desc.width > 0, "Cube texture width must be > 0" );
        NC_ASSERT_MSG( desc.array_size % 6 == 0, "Cube texture requires array_size to be multiple of 6" );
    }

    DynamicArray<Diligent::TextureSubResData> subres;
    const uint32_t bytes_per_texel = gfx::bytes_per_texel( desc.format );
    const uint32_t default_pitch   = desc.width * bytes_per_texel;
    for (auto& res : desc.subresources) {
        auto& it  = subres.emplace_back();
        it.pData  = res.pixels;
        it.Stride = res.row_pitch != 0 ? res.row_pitch : default_pitch;
    }

    if (subres.empty()) {
        device->CreateTexture( ddesc, nullptr, &texture );
    } else {
        Diligent::TextureData init{};
        init.pSubResources   = subres.data();
        init.NumSubresources = static_cast<Diligent::Uint32>( subres.size() );
        device->CreateTexture( ddesc, &init, &texture );
    }

    RID handle = textures.acquire();
    auto entry = textures.get_or_fail( handle );
    *entry     = std::move( texture );

    NC_LOG_DEBUG_C(
        log::GRAPHICS,
        "NEW texture object name={} rid={} dim={} size={}x{} array={} mip={} sample={} format={} usage={} bind={} "
        "cpu_access_mask={}",
        desc.debug_name, handle.value, TypeDB::get()->get_enum_name( &desc.dimension ), ddesc.Width, ddesc.Height,
        ddesc.ArraySize, ddesc.MipLevels, ddesc.SampleCount, TypeDB::get()->get_enum_name( &desc.format ),
        TypeDB::get()->get_enum_name( &desc.usage ), TypeDB::get()->get_enum_name( &desc.bind_mask ),
        TypeDB::get()->get_enum_name( &desc.cpu_access_mask )
    );

    return handle;
}

void* DiligentGfxImpl::texture_view_get( RID texture, gfx::TextureViewType view )
{
    auto entry = textures.get( texture );
    NC_FAIL_MSG_RETVAL( entry, nullptr, "Texture not found." );

    auto map_view = []( gfx::TextureViewType t ) {
        switch (t) {
            case gfx::TextureViewType::SHADER_RESOURCE:
                return Diligent::TEXTURE_VIEW_SHADER_RESOURCE;
            case gfx::TextureViewType::RENDER_TARGET:
                return Diligent::TEXTURE_VIEW_RENDER_TARGET;
            case gfx::TextureViewType::DEPTH_STENCIL:
                return Diligent::TEXTURE_VIEW_DEPTH_STENCIL;
            case gfx::TextureViewType::UNORDERED_ACCESS:
                return Diligent::TEXTURE_VIEW_UNORDERED_ACCESS;
        }
        return Diligent::TEXTURE_VIEW_UNDEFINED;
    };
    auto result = ( *entry )->GetDefaultView( map_view( view ) );
    if (!result) {
        NC_LOG_ERROR_C(
            log::GRAPHICS, "Texture '{}' GetDefaultView returned null. RID={} view={}", ( *entry )->GetDesc().Name,
            texture.value, TypeDB::get()->get_enum_name( &view )
        );
    }
    return result;
}

void DiligentGfxImpl::texture_data_update(
    RID texture, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t row_pitch_bytes, const void* p_data
)
{
    NC_LOG_TRACE_C(
        log::GRAPHICS, "texture_data_update: rid={} rect={},{} {}x{} pitch={}", texture.value, x, y, width, height,
        row_pitch_bytes
    );
    auto tex = textures.get_or_fail( texture );
    Diligent::Box box( x, x + width, y, y + height, 0u, 1u );
    Diligent::TextureSubResData subres{};
    subres.pData  = p_data;
    subres.Stride = row_pitch_bytes;
    get_active_ctx_()->UpdateTexture(
        *tex, 0, 0, box, subres, Diligent::RESOURCE_STATE_TRANSITION_MODE_NONE,
        Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
    );
}

void DiligentGfxImpl::texture_binding_update(
    RID p_texture, RID p_binding, gfx::ShaderStage p_shader_type, gfx::TextureViewType p_view_type, StringView p_name
)
{
    auto srb = res_bindings.get( p_binding );
    NC_VERIFY( srb );

    auto var =
        ( *srb )->GetVariableByName( DiligentTypeHelpers::translate_shader_stage( p_shader_type ), p_name.data() );
    if (!var) {
        NC_LOG_ERROR_C(
            log::GRAPHICS, "texture_binding_update: var '{}' NOT FOUND in {} stage", p_name,
            TypeDB::get()->get_enum_name( &p_shader_type )
        );
    }
    NC_VERIFY( var );

    auto view = texture_view_get( p_texture, p_view_type );
    NC_VERIFY( view );
    auto view_ptr = reinterpret_cast<Diligent::ITextureView*>( view );
    var->Set( view_ptr, Diligent::SET_SHADER_RESOURCE_FLAG_ALLOW_OVERWRITE );
}

void DiligentGfxImpl::texture_generate_mips( RID texture )
{
    NC_ASSERT( active_queue == GpuQueue::GRAPHICS );
    auto tex = textures.get_or_fail( texture );
    get_active_ctx_()->GenerateMips( ( *tex )->GetDefaultView( Diligent::TEXTURE_VIEW_SHADER_RESOURCE ) );
}

void DiligentGfxImpl::texture_blit( RID texture_src, RID texture_dest, bool to_swapchain )
{
    auto src = textures.get( texture_src );
    NC_VERIFY( src );
    Diligent::ITexture* dest = nullptr;
    if (to_swapchain) {
        auto sc = swapchains.get( texture_dest );
        NC_VERIFY( sc );
        dest = ( *sc )->GetCurrentBackBufferRTV()->GetTexture();
    } else {
        auto dst_ = textures.get( texture_dest );
        NC_VERIFY( dst_ );
        dest = dst_->RawPtr();
    }

    get_active_ctx_()->SetRenderTargets( 0, nullptr, nullptr, Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION );

    Diligent::CopyTextureAttribs attribs{};
    attribs.pSrcTexture              = src->RawPtr();
    attribs.pDstTexture              = dest;
    attribs.SrcTextureTransitionMode = Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION;
    attribs.DstTextureTransitionMode = Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION;
    get_active_ctx_()->CopyTexture( attribs );
}

RID DiligentGfxImpl::sampler_create( const gfx::SamplerDesc& desc )
{
    Diligent::SamplerDesc sd;
    sd.MinFilter = desc.min_filter == gfx::SamplerFilter::NEAREST
                       ? Diligent::FILTER_TYPE_POINT
                       : ( desc.min_filter == gfx::SamplerFilter::ANISOTROPIC ? Diligent::FILTER_TYPE_ANISOTROPIC
                                                                              : Diligent::FILTER_TYPE_LINEAR );
    sd.MagFilter = desc.mag_filter == gfx::SamplerFilter::NEAREST
                       ? Diligent::FILTER_TYPE_POINT
                       : ( desc.mag_filter == gfx::SamplerFilter::ANISOTROPIC ? Diligent::FILTER_TYPE_ANISOTROPIC
                                                                              : Diligent::FILTER_TYPE_LINEAR );
    sd.MipFilter = desc.mip_filter == gfx::SamplerFilter::NEAREST
                       ? Diligent::FILTER_TYPE_POINT
                       : ( desc.mip_filter == gfx::SamplerFilter::ANISOTROPIC ? Diligent::FILTER_TYPE_ANISOTROPIC
                                                                              : Diligent::FILTER_TYPE_LINEAR );

    auto translate_address = []( gfx::TextureAddressMode m ) {
        switch (m) {
            case gfx::TextureAddressMode::WRAP:
                return Diligent::TEXTURE_ADDRESS_WRAP;
            case gfx::TextureAddressMode::MIRROR:
                return Diligent::TEXTURE_ADDRESS_MIRROR;
            case gfx::TextureAddressMode::BORDER:
                return Diligent::TEXTURE_ADDRESS_BORDER;
            case gfx::TextureAddressMode::CLAMP:
                return Diligent::TEXTURE_ADDRESS_CLAMP;
        }
    };
    sd.AddressU = translate_address( desc.address_u );
    sd.AddressV = translate_address( desc.address_v );
    sd.AddressW = translate_address( desc.address_w );

    Diligent::RefCntAutoPtr<Diligent::ISampler> sampler;
    device->CreateSampler( sd, &sampler );

    RID handle = samplers.acquire();
    auto entry = samplers.get( handle );
    NC_VERIFY( entry );
    *entry = std::move( sampler );

    return handle;
}

void DiligentGfxImpl::sampler_binding_update( RID p_sampler, RID p_binding, StringView p_name )
{
    auto srb     = res_bindings.get( p_binding );
    auto sampler = samplers.get( p_sampler );

    NC_VERIFY( srb );
    NC_VERIFY( sampler );

    auto var = ( *srb )->GetVariableByName( Diligent::SHADER_TYPE_PIXEL, p_name.data() );
    if (!var)
        NC_LOG_ERROR_C( log::GRAPHICS, "sampler_binding_update: var '{}' NOT FOUND in PIXEL stage", p_name );
    NC_VERIFY( var );

    var->Set( *sampler );
    NC_LOG_TRACE_C(
        log::GRAPHICS, "sampler_binding_update: var='{}' bound to sampler rid={}", p_name, p_sampler.value
    );
}

// ---------------------------------------------------------------------------
// Buffers
// ---------------------------------------------------------------------------

RID DiligentGfxImpl::buffer_create( const gfx::BufferDesc& p_desc )
{
    Diligent::BufferDesc desc;
    desc.Name              = p_desc.debug_name.data();
    desc.Size              = static_cast<Diligent::Uint32>( p_desc.size );
    desc.BindFlags         = static_cast<Diligent::BIND_FLAGS>( p_desc.bind_mask );
    desc.Usage             = static_cast<Diligent::USAGE>( p_desc.usage );
    desc.CPUAccessFlags    = static_cast<Diligent::CPU_ACCESS_FLAGS>( p_desc.cpu_access_mask );
    desc.Mode              = static_cast<Diligent::BUFFER_MODE>( p_desc.mode );
    desc.ElementByteStride = static_cast<Diligent::Uint32>( p_desc.element_stride );

    Diligent::BufferData init_data{ p_desc.initial_data, static_cast<Diligent::Uint32>( p_desc.size ) };
    Diligent::RefCntAutoPtr<Diligent::IBuffer> buffer;
    device->CreateBuffer( desc, p_desc.initial_data ? &init_data : nullptr, &buffer );

    RID handle = buffers.acquire();
    auto entry = buffers.get_or_fail( handle );
    *entry     = std::move( buffer );

    NC_LOG_DEBUG_C(
        log::GRAPHICS, "NEW buffer object RID={} name='{}' size={} usage='{}' bind='{}' cpu_access='{}'", handle.value,
        p_desc.debug_name, p_desc.size, TypeDB::get()->get_enum_name( &p_desc.usage ),
        TypeDB::get()->get_enum_name( &p_desc.bind_mask ), TypeDB::get()->get_enum_name( &p_desc.cpu_access_mask )
    );

    return handle;
}

void* DiligentGfxImpl::buffer_view_get( RID buffer, gfx::BufferViewType view )
{
    auto entry = buffers.get( buffer );
    NC_FAIL_MSG_RETVAL( entry, nullptr, "Buffer not found." );

    auto map_view = []( gfx::BufferViewType t ) {
        switch (t) {
            case gfx::BufferViewType::SHADER_RESOURCE:
                return Diligent::BUFFER_VIEW_SHADER_RESOURCE;
            case gfx::BufferViewType::UNORDERED_ACCESS:
                return Diligent::BUFFER_VIEW_UNORDERED_ACCESS;
        }
        return Diligent::BUFFER_VIEW_UNDEFINED;
    };
    auto result = ( *entry )->GetDefaultView( map_view( view ) );
    if (!result) {
        NC_LOG_ERROR_C(
            log::GRAPHICS, "Buffer '{}' GetDefaultView returned null. RID={} view={}", ( *entry )->GetDesc().Name,
            buffer.value, TypeDB::get()->get_enum_name( &view )
        );
    }
    return result;
}

void DiligentGfxImpl::buffer_data_write( RID p_buffer, const void* p_src, size_t p_src_size, size_t p_offset )
{
    NC_ZONE_NAMED( "DiligentGfxImpl::buffer_data_write" )

    auto buffer = buffers.get_or_fail( p_buffer );
    auto& desc  = ( *buffer )->GetDesc();

    if (desc.Usage == Diligent::USAGE_DYNAMIC) {
        // Diligent rejects UpdateBuffer() for dynamic buffers, so the write goes through
        // Map(). Only the first write of a frame discards: a DISCARD on a later partial
        // write would throw away the regions that were already filled in this frame.
        NC_FAIL_MSG_RET(
            p_offset + p_src_size <= desc.Size,
            std::format(
                "buffer_data_write: offset {} + size {} exceeds buffer {} size", p_offset, p_src_size, desc.Size
            )
                .c_str()
        );
        const auto map_flags = p_offset == 0 ? Diligent::MAP_FLAG_DISCARD : Diligent::MAP_FLAGS( 0 );
        Diligent::MapHelper<void*> map( get_active_ctx_(), *buffer, Diligent::MAP_WRITE, map_flags );
        NC_FAIL_MSG_RET(
            map, std::format( "buffer_data_write: rid={} size={} MAP FAILED", p_buffer.value, p_src_size ).c_str()
        );
        void* dst = map;
        memcpy( static_cast<char*>( dst ) + p_offset, p_src, p_src_size );
    } else {
        get_active_ctx_()->UpdateBuffer(
            *buffer, p_offset, p_src_size, p_src, Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
        );
    }

    NC_LOG_TRACE_C( log::GRAPHICS, "buffer_data_write: rid={} size={} OK", p_buffer.value, p_src_size );
}

void DiligentGfxImpl::buffer_data_read( RID p_buffer, void* p_dst, size_t p_dst_size )
{
    NC_ZONE_NAMED( "DiligentGfxImpl::buffer_data_read" )

    auto buffer = buffers.get_or_fail( p_buffer );

    Diligent::MapHelper<const void*> map(
        get_active_ctx_(), *buffer, Diligent::MAP_READ, Diligent::MAP_FLAG_DO_NOT_WAIT
    );
    NC_FAIL_MSG_RET(
        map, std::format( "buffer_data_read: rid={} size={} MAP FAILED", p_buffer.value, p_dst_size ).c_str()
    );

    memcpy( p_dst, map, p_dst_size );
    NC_LOG_TRACE_C( log::GRAPHICS, "buffer_data_read: rid={} size={} OK", p_buffer.value, p_dst_size );
}

void DiligentGfxImpl::buffer_blit( RID p_src_buffer, RID p_dst_buffer )
{
    auto src_buffer = buffers.get_or_fail( p_src_buffer );
    auto dst_buffer = buffers.get_or_fail( p_dst_buffer );
    get_active_ctx_()->CopyBuffer(
        *src_buffer, 0, Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION, *dst_buffer, 0,
        ( *src_buffer )->GetDesc().Size, Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION
    );
}

void DiligentGfxImpl::buffer_binding_update(
    RID p_buffer, RID p_binding, gfx::ShaderStage p_shader_type, gfx::BufferViewType p_view_type, StringView p_name
)
{
    auto srb    = res_bindings.get( p_binding );
    auto buffer = buffers.get( p_buffer );

    NC_VERIFY( srb );
    NC_VERIFY( buffer );

    auto& buf_desc = ( *buffer )->GetDesc();

    auto var =
        ( *srb )->GetVariableByName( DiligentTypeHelpers::translate_shader_stage( p_shader_type ), p_name.data() );
    if (!var) {
        NC_LOG_ERROR_C(
            log::GRAPHICS, "buffer_binding_update: var='{}' NOT FOUND in {} stage", p_name,
            TypeDB::get()->get_enum_name( &p_shader_type )
        );
    }
    NC_VERIFY( var );

    if (buf_desc.BindFlags == Diligent::BIND_UNIFORM_BUFFER) {
        // apparently constant buffers do not use views and we need to just pass in the buffer itself
        var->Set( *buffer );
    } else {
        auto view = buffer_view_get( p_buffer, p_view_type );
        NC_VERIFY( view );
        auto view_ptr = reinterpret_cast<Diligent::IBufferView*>( view );
        var->Set( view_ptr );
    }
    NC_LOG_TRACE_C( log::GRAPHICS, "buffer_binding_update: var='{}' bound to p_buffer rid={}", p_name, p_buffer.value );
}

void DiligentGfxImpl::buffer_vertices_bind( Span<const RID> p_buffers, uint32_t slot, Span<const uint64_t> offsets )
{
    NC_ASSERT_MSG( p_buffers.size() <= 16, "Too many buffers specified, max is 16" );

    Diligent::IBuffer* buffer_ptrs[16] = {};
    for (size_t i = 0; i < p_buffers.size(); ++i) {
        auto ptr       = buffers.get_or_fail( p_buffers[i] );
        buffer_ptrs[i] = ptr->RawPtr();
    }

    NC_LOG_TRACE_C( log::GRAPHICS, "buffer_vertices_bind: {} buffers at slot={}", p_buffers.size(), slot );
    get_active_ctx_()->SetVertexBuffers(
        slot, static_cast<Diligent::Uint32>( p_buffers.size() ), buffer_ptrs, offsets.data(),
        Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION, Diligent::SET_VERTEX_BUFFERS_FLAG_RESET
    );
}

void DiligentGfxImpl::buffer_index_bind( RID buffer, uint32_t offset )
{
    auto buf = buffers.get_or_fail( buffer );
    NC_LOG_TRACE_C( log::GRAPHICS, "buffer_index_bind: rid={} offset={}", buffer.value, offset );
    get_active_ctx_()->SetIndexBuffer( *buf, offset, Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION );
}

// ---------------------------------------------------------------------------

RID DiligentGfxImpl::resource_signature_create( const gfx::ResourceSignatureDesc& p_desc )
{
    Diligent::PipelineResourceSignatureDesc desc{};
    desc.BindingIndex = static_cast<Diligent::Uint8>( p_desc.set_idx );
    desc.Name         = p_desc.name.c_str();

    DynamicArray<Diligent::PipelineResourceDesc> resources;
    for (const auto& rd : p_desc.resources) {
        Diligent::PipelineResourceDesc rdesc{};
        rdesc.Name         = rd.name.c_str();
        rdesc.ResourceType = DiligentTypeHelpers::translate_resource_type( rd.resource_type );
        rdesc.ArraySize    = rd.array_size;
        rdesc.Flags        = DiligentTypeHelpers::translate_pipeline_resource_flags( rd.flags );
        rdesc.ShaderStages = DiligentTypeHelpers::translate_shader_stage( rd.stage );
        rdesc.VarType      = DiligentTypeHelpers::translate_shader_resource_var_type( rd.var_type );
        resources.push_back( std::move( rdesc ) );
    }

    desc.Resources    = resources.data();
    desc.NumResources = static_cast<Diligent::Uint32>( resources.size() );

    Diligent::RefCntAutoPtr<Diligent::IPipelineResourceSignature> sig;
    device->CreatePipelineResourceSignature( desc, &sig );
    NC_ASSERT_MSG(
        sig.RawPtr(),
        std::format( "FAILED to create IPipelineResourceSignature '{}' (set {})", p_desc.name, p_desc.set_idx ).c_str()
    );

    RID handle = res_signatures.acquire();
    auto entry = res_signatures.get( handle );
    NC_ASSERT_MSG( entry, "FAILED acquiring new IPipelineResourceSignature slot" );
    *entry = std::move( sig );

    NC_LOG_DEBUG_C(
        log::GRAPHICS, "NEW IPipelineResourceSignature RID={} Name='{}' TotalResources={}", handle.value, p_desc.name,
        resources.size()
    );
    for (auto& res : p_desc.resources) {
        StringView res_type_name = TypeDB::get()->get_enum_name( &res.resource_type );
        StringView stage_name    = TypeDB::get()->get_enum_name( &res.stage );
        NC_LOG_DEBUG_C( log::GRAPHICS, "  -> resource='{}' type={} stage={}", res.name, res_type_name, stage_name );
    }

    return handle;
}

RID DiligentGfxImpl::resource_mapping_create( Span<const gfx::ResourceMappingEntry> p_entries )
{
    DynamicArray<Diligent::ResourceMappingEntry> entries;
    for (auto& p_entry : p_entries) {
        auto& e      = entries.emplace_back();
        e.Name       = p_entry.variable_name;
        e.pObject    = map_resource_bind_( p_entry.resource, p_entry.kind );
        e.ArrayIndex = p_entry.array_index;
    }

    Diligent::ResourceMappingCreateInfo res_mapping_desc;
    res_mapping_desc.NumEntries = static_cast<Diligent::Uint32>( entries.size() );
    res_mapping_desc.pEntries   = entries.data();
    Diligent::RefCntAutoPtr<Diligent::IResourceMapping> res_mapping;
    device->CreateResourceMapping( res_mapping_desc, &res_mapping );

    RID handle = res_mappings.acquire();
    auto entry = res_mappings.get( handle );
    NC_VERIFY( entry );
    *entry = std::move( res_mapping );

    return handle;
}

void DiligentGfxImpl::resource_mapping_set_entry(
    RID p_mapping, const gfx::ResourceMappingEntry& p_entry, bool p_is_unique
)
{
    auto mapping = res_mappings.get( p_mapping );
    NC_VERIFY( mapping );
    if (p_entry.array_index > 0) {
        auto* obj = map_resource_bind_( p_entry.resource, p_entry.kind );
        ( *mapping )->AddResourceArray( p_entry.variable_name, p_entry.array_index, &obj, 1, p_is_unique );
    } else {
        ( *mapping )
            ->AddResource( p_entry.variable_name, map_resource_bind_( p_entry.resource, p_entry.kind ), p_is_unique );
    }
}

RID DiligentGfxImpl::resource_binding_create( RID p_resource_signature )
{
    auto sig = res_signatures.get( p_resource_signature );
    NC_VERIFY( sig );

    Diligent::RefCntAutoPtr<Diligent::IShaderResourceBinding> srb;
    ( *sig )->CreateShaderResourceBinding( &srb, true );

    RID handle = res_bindings.acquire();
    auto entry = res_bindings.get( handle );
    NC_VERIFY( entry );
    *entry = std::move( srb );

    return handle;
}

void DiligentGfxImpl::resource_binding_update(
    RID p_resource_binding, RID p_resource_mapping, gfx::ShaderStage p_shader_stages
)
{
    auto srb     = res_bindings.get( p_resource_binding );
    auto res_map = res_mappings.get( p_resource_mapping );
    NC_VERIFY( srb );
    NC_VERIFY( res_map );

    ( *srb )->BindResources(
        DiligentTypeHelpers::translate_shader_stage( p_shader_stages ), *res_map,
        Diligent::BIND_SHADER_RESOURCES_ALLOW_OVERWRITE
    );
}

void DiligentGfxImpl::resource_binding_commit( RID resource_binding )
{
    auto srb = res_bindings.get( resource_binding );
    NC_VERIFY( srb );
    NC_LOG_TRACE_C( log::GRAPHICS, "resource_binding_commit: rid={}", resource_binding.value );
    get_active_ctx_()->CommitShaderResources( *srb, Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION );
}

void DiligentGfxImpl::set_inline_constants(
    RID resource_binding, const char* variable_name, const void* data, gfx::ShaderStage p_shader_stage,
    uint32_t first_constant, uint32_t num_constants
)
{
    NC_ZONE_COLOR( "gfx::set_inline_constants", NC_COLOR_RENDER )
    auto srb = res_bindings.get_or_fail( resource_binding );
    NC_LOG_TRACE_C(
        log::GRAPHICS, "set_inline_constants: rid={} var={} first={} count={}", resource_binding.value, variable_name,
        first_constant, num_constants
    );
    Diligent::IShaderResourceVariable* var = nullptr;
    if (auto it = inline_const_vars.find( resource_binding ); it != inline_const_vars.end()) {
        var = it->second.second;
    } else {
        var =
            ( *srb )->GetVariableByName( DiligentTypeHelpers::translate_shader_stage( p_shader_stage ), variable_name );
        NC_VERIFY_MSG( var, "Inline constant variable not found in shader resource binding" );
        inline_const_vars.emplace( resource_binding, std::make_pair( variable_name, var ) );
    }
    var->SetInlineConstants( data, first_constant, num_constants );
}

// ---------------------------------------------------------------------------

bool DiligentGfxImpl::owns( RID rid )
{
    return ctx_gfx_defer.contains( rid ) || ctx_comp_defer.contains( rid ) || ctx_tx_defer.contains( rid ) ||
           swapchains.contains( rid ) || shaders.contains( rid ) || textures.contains( rid ) ||
           pipelines.contains( rid ) || buffers.contains( rid ) || samplers.contains( rid ) ||
           res_signatures.contains( rid ) || res_mappings.contains( rid ) || res_bindings.contains( rid );
}

bool DiligentGfxImpl::free( RID rid )
{
    NC_LOG_DEBUG_C( log::GRAPHICS, "Destroying RID={}", rid.value );
    if (ctx_gfx_defer.release( rid ))
        return true;
    if (ctx_comp_defer.release( rid ))
        return true;
    if (ctx_tx_defer.release( rid ))
        return true;
    if (swapchains.release( rid ))
        return true;
    if (pipelines.release( rid ))
        return true;
    if (shaders.contains( rid )) {
        auto ref_it = shader_use_counts.find( rid );
        if (ref_it != shader_use_counts.end() && ref_it->second > 1) {
            --ref_it->second;
            return true;
        }
        if (ref_it != shader_use_counts.end())
            shader_use_counts.erase( ref_it );
        shaders.release( rid );
        // small map (bounded by unique shader permutations) — linear erase is fine
        for (auto it = shader_bytecode_cache.begin(); it != shader_bytecode_cache.end(); ++it) {
            if (it->second == rid) {
                shader_bytecode_cache.erase( it );
                break;
            }
        }
        return true;
    }
    if (textures.release( rid ))
        return true;
    if (buffers.release( rid ))
        return true;
    if (samplers.release( rid ))
        return true;
    if (res_signatures.release( rid ))
        return true;
    if (res_mappings.release( rid ))
        return true;
    if (res_bindings.release( rid )) {
        inline_const_vars.erase( rid );
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Draw
// ---------------------------------------------------------------------------

void DiligentGfxImpl::draw( uint32_t vertex_count, uint32_t start_vertex, uint32_t instance_count )
{
    NC_LOG_TRACE_C( log::GRAPHICS, "draw: verts={} start={} instances={}", vertex_count, start_vertex, instance_count );
    Diligent::DrawAttribs attrs;
    attrs.NumVertices         = vertex_count;
    attrs.StartVertexLocation = start_vertex;
    attrs.NumInstances        = instance_count;
#if defined( NC_DEBUG )
    attrs.Flags = Diligent::DRAW_FLAG_VERIFY_ALL;
#else
    attrs.Flags = Diligent::DRAW_FLAG_NONE;
#endif
    get_active_ctx_()->Draw( attrs );
}

void DiligentGfxImpl::draw_indexed(
    uint32_t index_count, uint32_t start_index, int32_t base_vertex, uint32_t instance_count, uint32_t first_instance
)
{
    NC_LOG_TRACE_C(
        log::GRAPHICS, "draw_indexed: indices={} start={} baseVtx={} instances={} firstInstance={}", index_count,
        start_index, base_vertex, instance_count, first_instance
    );
    Diligent::DrawIndexedAttribs attrs;
    attrs.NumIndices            = index_count;
    attrs.FirstIndexLocation    = start_index;
    attrs.BaseVertex            = base_vertex;
    attrs.NumInstances          = instance_count;
    attrs.FirstInstanceLocation = first_instance;
    attrs.IndexType             = Diligent::VT_UINT32;
#if defined( NC_DEBUG )
    attrs.Flags = Diligent::DRAW_FLAG_VERIFY_ALL;
#else
    attrs.Flags = Diligent::DRAW_FLAG_NONE;
#endif
    get_active_ctx_()->DrawIndexed( attrs );
}

// ---------------------------------------------------------------------------

void DiligentGfxImpl::load_pso_cache() {}
void DiligentGfxImpl::save_pso_cache() {}

void DiligentGfxImpl::begin_general_queries()
{
    if (pipeline_stats_query)
        pipeline_stats_query->Begin( get_active_ctx_() );
    if (occlusion_query)
        occlusion_query->Begin( get_active_ctx_() );
    if (duration_from_timestamps_query)
        duration_from_timestamps_query->Begin( get_active_ctx_() );
}

void DiligentGfxImpl::end_general_queries()
{
    if (duration_from_timestamps_query)
        duration_from_timestamps_query->End( get_active_ctx_(), duration_from_timestamps );
    if (occlusion_query)
        occlusion_query->End( get_active_ctx_(), &occlusion_data, sizeof( occlusion_data ) );
    if (pipeline_stats_query)
        pipeline_stats_query->End( get_active_ctx_(), &pipeline_stats_data, sizeof( pipeline_stats_data ) );

    record_cross_queue_end_();
}

DiligentGfxImpl::CrossQueueSpan DiligentGfxImpl::create_cross_queue_span_()
{
    auto make_query = [this]( const char* p_name ) {
        Diligent::QueryDesc desc;
        desc.Name = p_name;
        desc.Type = Diligent::QUERY_TYPE_TIMESTAMP;
        Diligent::RefCntAutoPtr<Diligent::IQuery> query;
        device->CreateQuery( desc, &query );
        return query;
    };

    CrossQueueSpan span;
    span.begin        = make_query( "Cross-queue begin" );
    span.compute_end  = make_query( "Cross-queue compute end" );
    span.graphics_end = make_query( "Cross-queue graphics end" );
    return span;
}

void DiligentGfxImpl::arm_cross_queue_span_()
{
    if (!timestamps_supported)
        return;

    if (cross_span_free.empty())
        cross_span_free.push_back( create_cross_queue_span_() );

    cross_span_current = std::move( cross_span_free.back() );
    cross_span_free.pop_back();
    cross_span_current.compute_end_recorded = false;
    cross_span_has_begin                    = false;
    cross_span_has_compute_end              = false;
    cross_span_armed                        = true;
}

void DiligentGfxImpl::record_cross_queue_begin_()
{
    if (!cross_span_armed || cross_span_has_begin || is_deferred)
        return;

    auto* ctx = get_active_ctx_();
    if (!ctx || !cross_span_current.begin)
        return;

    ctx->EndQuery( cross_span_current.begin );
    cross_span_has_begin = true;
}

void DiligentGfxImpl::record_cross_queue_compute_end_( Diligent::IDeviceContext* p_ctx )
{
    if (!cross_span_has_begin || cross_span_has_compute_end || !p_ctx || !cross_span_current.compute_end)
        return;

    p_ctx->EndQuery( cross_span_current.compute_end );
    cross_span_current.compute_end_recorded = true;
    cross_span_has_compute_end              = true;
}

void DiligentGfxImpl::record_cross_queue_end_()
{
    if (!timestamps_supported)
        return;

    if (cross_span_armed && cross_span_has_begin) {
        auto* ctx = get_active_ctx_();
        if (ctx && cross_span_current.graphics_end)
            ctx->EndQuery( cross_span_current.graphics_end );
        cross_span_pending.push_back( std::move( cross_span_current ) );
    } else if (cross_span_armed) {
        // fall back to the graphics-only metric.
        cross_span_free.push_back( std::move( cross_span_current ) );
        compute_gpu_ms = 0.0;
        frame_gpu_ms   = 0.0;
    }

    resolve_cross_queue_spans_();
    arm_cross_queue_span_();
}

void DiligentGfxImpl::resolve_cross_queue_spans_()
{
    // don't let the pending list grow forever.
    while (cross_span_pending.size() > QUERY_PENDING_LIMIT) {
        CrossQueueSpan& stale = cross_span_pending.front();
        if (stale.begin)
            stale.begin->Invalidate();
        if (stale.graphics_end)
            stale.graphics_end->Invalidate();
        if (stale.compute_end_recorded && stale.compute_end)
            stale.compute_end->Invalidate();
        cross_span_free.push_back( std::move( stale ) );
        cross_span_pending.erase( cross_span_pending.begin() );
    }

    while (!cross_span_pending.empty()) {
        CrossQueueSpan& span = cross_span_pending.front();

        Diligent::QueryDataTimestamp begin_data{};
        Diligent::QueryDataTimestamp end_data{};
        Diligent::QueryDataTimestamp compute_data{};

        if (!span.begin || !span.begin->GetData( &begin_data, sizeof( begin_data ), false ))
            break;
        if (!span.graphics_end || !span.graphics_end->GetData( &end_data, sizeof( end_data ), false ))
            break;

        const bool have_compute =
            !span.compute_end_recorded ||
            ( span.compute_end && span.compute_end->GetData( &compute_data, sizeof( compute_data ), false ) );
        if (!have_compute)
            break;

        span.begin->Invalidate();
        span.graphics_end->Invalidate();
        if (span.compute_end_recorded && span.compute_end)
            span.compute_end->Invalidate();

        if (begin_data.Frequency != 0 && end_data.Frequency != 0) {
            const double t0 = static_cast<double>( begin_data.Counter ) / static_cast<double>( begin_data.Frequency );
            const double t2 = static_cast<double>( end_data.Counter ) / static_cast<double>( end_data.Frequency );
            frame_gpu_ms    = ( t2 - t0 ) * 1000.0;

            if (span.compute_end_recorded && compute_data.Frequency != 0) {
                const double t1 =
                    static_cast<double>( compute_data.Counter ) / static_cast<double>( compute_data.Frequency );
                compute_gpu_ms = ( t1 - t0 ) * 1000.0;
            }
        }

        cross_span_free.push_back( std::move( span ) );
        cross_span_pending.erase( cross_span_pending.begin() );
    }
}

void DiligentGfxImpl::designate_timestamp_slot( uint32_t slot, const char* name )
{
    if (slot < MAX_TIMESTAMP_SLOTS)
        timestamp_names[slot] = name;
}

const char* DiligentGfxImpl::get_timestamp_name( uint32_t slot ) const
{
    if (slot < MAX_TIMESTAMP_SLOTS && timestamp_names[slot])
        return timestamp_names[slot];
    return "N/A";
}

void DiligentGfxImpl::timestamp_begin( uint32_t slot )
{
    if (slot >= GfxInterface::MAX_TIMESTAMP_SLOTS)
        return;
    if (!pass_timers[slot])
        pass_timers[slot].reset( new Diligent::DurationQueryHelper{ device, 2, QUERY_PENDING_LIMIT } );
    pass_timers[slot]->Begin( get_active_ctx_() );
}

double DiligentGfxImpl::timestamp_end( uint32_t slot )
{
    if (slot >= GfxInterface::MAX_TIMESTAMP_SLOTS || !pass_timers[slot])
        return -1.0;
    double duration = -1.0;
    pass_timers[slot]->End( get_active_ctx_(), duration );
    if (duration >= 0.0)
        slot_duration_ms[slot] = duration * 1000.0;
    return slot_duration_ms[slot];
}

double DiligentGfxImpl::get_timestamp_ms( uint32_t slot ) const
{
    return slot < MAX_TIMESTAMP_SLOTS ? slot_duration_ms[slot] : -1.0;
}

GfxInterface::Stats DiligentGfxImpl::get_stats()
{
    Stats stats;

    if (pipeline_stats_query) {
        stats.input_vertices       = pipeline_stats_data.InputVertices;
        stats.input_primitives     = pipeline_stats_data.InputPrimitives;
        stats.vs_invocations       = pipeline_stats_data.VSInvocations;
        stats.gs_invocations       = pipeline_stats_data.GSInvocations;
        stats.ps_invocations       = pipeline_stats_data.PSInvocations;
        stats.clipping_invocations = pipeline_stats_data.ClippingInvocations;
        stats.clipping_primitives  = pipeline_stats_data.ClippingPrimitives;
    }

    if (occlusion_query)
        stats.occlusion_samples_passed = occlusion_data.NumSamples;

    if (duration_from_timestamps_query)
        stats.gpu_duration_ms = duration_from_timestamps * 1000.0;

    stats.compute_gpu_ms = compute_gpu_ms;
    stats.frame_gpu_ms   = frame_gpu_ms > 0.0 ? frame_gpu_ms : stats.gpu_duration_ms;

    std::copy( std::begin( slot_duration_ms ), std::end( slot_duration_ms ), stats.timestamps_ms );

    return stats;
}

// ---------------------------------------------------------------------------

Diligent::IDeviceContext* DiligentGfxImpl::get_active_ctx_()
{
    auto resolve = [this]( auto& defer_map, auto& immediate_ctx, StringView err_msg ) -> Diligent::IDeviceContext* {
        if (is_deferred) {
            auto ref = defer_map.get( active_deferred_id );
            NC_VERIFY_MSG( ref, err_msg.data() );
            return ref->RawPtr();
        }
        NC_ASSERT_MSG( immediate_ctx, err_msg.data() );
        return immediate_ctx.RawPtr();
    };

    switch (active_queue) {
        case GpuQueue::GRAPHICS:
            return resolve( ctx_gfx_defer, ctx_gfx, "Invalid gfx context ref" );
        case GpuQueue::COMPUTE:
            return resolve( ctx_comp_defer, ctx_comp, "Invalid compute context ref" );
        case GpuQueue::TRANSFER:
            return resolve( ctx_tx_defer, ctx_tx, "Invalid transfer context ref" );
    }
    return nullptr;
}

Diligent::IDeviceContext* DiligentGfxImpl::get_imm_ctx_()
{
    switch (active_queue) {
        case GpuQueue::GRAPHICS:
            return ctx_gfx.RawPtr();
        case GpuQueue::COMPUTE:
            return ctx_comp.RawPtr();
        case GpuQueue::TRANSFER:
            return ctx_tx.RawPtr();
    }
    return nullptr;
}

Diligent::IDeviceObject* DiligentGfxImpl::map_resource_bind_( RID p_resource, gfx::ResourceType p_kind )
{
    switch (p_kind) {
        case gfx::ResourceType::TEXTURE_SRV:
        case gfx::ResourceType::TEXTURE_UAV: {
            auto view_type = ( p_kind == gfx::ResourceType::TEXTURE_SRV ) ? gfx::TextureViewType::SHADER_RESOURCE
                                                                          : gfx::TextureViewType::UNORDERED_ACCESS;
            return reinterpret_cast<Diligent::ITextureView*>( texture_view_get( p_resource, view_type ) );
        }
        case gfx::ResourceType::BUFFER_SRV:
        case gfx::ResourceType::BUFFER_UAV: {
            auto view_type = ( p_kind == gfx::ResourceType::BUFFER_UAV ) ? gfx::BufferViewType::UNORDERED_ACCESS
                                                                         : gfx::BufferViewType::SHADER_RESOURCE;
            return reinterpret_cast<Diligent::IBufferView*>( buffer_view_get( p_resource, view_type ) );
        }
        case gfx::ResourceType::CONSTANT_BUFFER: {
            auto buf = buffers.get( p_resource );
            NC_VERIFY_MSG( buf, "Buffer resource to bind is not found" );
            return *buf;
        }
        case gfx::ResourceType::SAMPLER: {
            auto samp = samplers.get( p_resource );
            NC_VERIFY_MSG( samp, "Sampler resource to bind is not found" );
            return *samp;
        }
        default:
            NC_ASSERT_MSG( false, "resource_mapping_create: unhandled ResourceType" );
    }
    return nullptr;
}

} // namespace nc
