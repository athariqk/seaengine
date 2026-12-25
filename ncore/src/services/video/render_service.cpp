// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: render_service.cpp

#include <algorithm>

#include <backends/diligent/gfx_diligent.h>

#include <ncore/services/video/render_service.h>
#include <ncore/services/video/renderer/vertex_format.h>
#include <ncore/structs/matrix.h>
#include <ncore/structs/rect.h>
#include <ncore/structs/vector.h>
#include <ncore/utils/config.h>
#include <ncore/utils/log.h>
#include <utils/profiler.h>

#include "renderer/canvas_renderer.h"
#include "renderer/post_renderer.h"
#include "renderer/spatial_renderer.h"

namespace nc {

struct RenderService::Impl {
    RenderStats stats;
    RenderStorage storage; // Access to high-level GPU-bound resources.
    SpatialRenderer spatial_rd;
    CanvasRenderer canvas_rd;
    PostProcessRenderer post_rd;
    float time    = 0.0f;
    float last_dt = 0.0f;

    Impl( GfxInterface* p_api ) :
        storage( p_api ),
        spatial_rd( p_api, &storage, &stats ),
        canvas_rd( p_api, &storage, &stats ),
        post_rd( p_api, &storage, &stats )
    {}
};

RenderService::RenderService()  = default;
RenderService::~RenderService() = default;

Error RenderService::init( const Ref<ConfigFile>& cfg_file )
{
    cfg_file->read( settings );

    gfx_api = std::make_unique<DiligentGfxImpl>();
    gfx_api->load_pso_cache();

    gfx_device_ctx = gfx_api->create_deferred_context( GpuQueue::GRAPHICS );

    pImpl = std::make_unique<Impl>( gfx_api.get() );

    return Error::OK;
}

void RenderService::shutdown()
{
    for (auto& sc : swapchains) {
        gfx_api->swapchain_destroy( sc );
    }
    swapchains.clear();
    primary_swapchain = RID::INVALID;

    if (pImpl) {
        pImpl->spatial_rd.shutdown();
        pImpl->canvas_rd.shutdown();
        pImpl->post_rd.shutdown();
        pImpl->storage.shutdown();
    }

    if (gfx_api)
        gfx_api->save_pso_cache();

    pImpl.reset();
    gfx_api.reset();
}

// ---------------------------------------------------------------------------

RID RenderService::swapchain_create(
    void* whnd, Vec2i size, gfx::TextureFormat color_format, gfx::TextureFormat depth_format
)
{
    gfx::SwapChainDesc desc{
        .native_whnd  = whnd,
        .initial_size = size,
        .is_primary   = true,
        .color_format = color_format,
        .depth_format = depth_format
    };
    RID rid = gfx_api->swapchain_create( desc );
    swapchains.insert( rid );
    if (!primary_swapchain)
        primary_swapchain = rid;
    NC_LOG_DEBUG_C(
        log::GRAPHICS, "Created swapchain RID={} size={}x{} color_format={} depth_format={}", rid.value, size.x, size.y,
        TypeDB::get()->get_enum_name( &color_format ), TypeDB::get()->get_enum_name( &depth_format )
    );
    return rid;
}

void RenderService::swapchain_set_size( RID swapchain, Vec2i size )
{
    gfx_api->swapchain_set_size( swapchain, size );
}

Vec2i RenderService::swapchain_get_size( RID swapchain )
{
    return gfx_api->swapchain_get_size( swapchain );
}

RID RenderService::swapchain_get_primary() const
{
    return primary_swapchain;
}

void RenderService::swapchain_destroy( RID swapchain )
{
    gfx_api->swapchain_destroy( swapchain );
    swapchains.erase( swapchain );
    if (primary_swapchain == swapchain)
        primary_swapchain = 0;
}

// ---------------------------------------------------------------------------

RID RenderService::shader_program_create( const ShaderProgramDesc& p_desc )
{
    return pImpl->storage.shader_program_create( p_desc );
}

// ---------------------------------------------------------------------------

RID RenderService::texture_2d_create( const Texture2DDesc& p_desc, bool p_updatable )
{
    const bool updatable       = p_updatable || p_desc.updatable;
    const uint32_t mip_count   = p_desc.mip_count > 0 ? p_desc.mip_count : 1u;
    const uint32_t bytes_texel = gfx::bytes_per_texel( p_desc.format );

    gfx::TextureDesc desc{};
    desc.debug_name      = String( p_desc.debug_name );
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
    return gfx_api->texture_create( desc );
}

void RenderService::texture_data_update(
    RID texture, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t row_pitch_bytes, const void* p_data
)
{
    gfx_api->texture_data_update( texture, x, y, width, height, row_pitch_bytes, p_data );
}

RID RenderService::texture_cube_create( const TextureCubeDesc& p_desc )
{
    const uint32_t mip_count    = p_desc.mip_count > 0 ? p_desc.mip_count : 1u;
    const uint32_t bytes_texel  = gfx::bytes_per_texel( p_desc.format );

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
            const uint32_t mip_size   = std::max( 1u, p_desc.face_size >> mip );
            const size_t face_bytes   = static_cast<size_t>( mip_size ) * mip_size * bytes_texel;
            const bool has_data       = bytes_texel > 0 && offset + face_bytes <= p_desc.faces.size();
            gfx::TextureDataDesc subres{};
            if (has_data) {
                subres.pixels    = p_desc.faces.data() + offset;
                subres.row_pitch = static_cast<uint32_t>( mip_size ) * bytes_texel;
            }
            desc.subresources.emplace_back( subres );
            offset += face_bytes;
        }
    }
    return gfx_api->texture_create( desc );
}

RID RenderService::texture_render_create( Vec2i size, gfx::TextureFormat format )
{
    gfx::ResourceBindFlags bind_mask = gfx::ResourceBindFlags::NONE;
    if (format == gfx::TextureFormat::D32_FLOAT) {
        bind_mask = gfx::ResourceBindFlags::DEPTH_STENCIL | gfx::ResourceBindFlags::SHADER_RESOURCE;
    } else {
        bind_mask = gfx::ResourceBindFlags::RENDER_TARGET | gfx::ResourceBindFlags::SHADER_RESOURCE;
    }

    gfx::TextureDesc desc{};
    desc.debug_name = "RenderTexture";
    desc.format     = format;
    desc.dimension  = gfx::ResourceDimension::DIM_2D;
    desc.usage      = gfx::ResourceUsage::DEFAULT;
    desc.bind_mask  = bind_mask;
    desc.width      = size.x;
    desc.height     = size.y;
    return gfx_api->texture_create( desc );
}

void* RenderService::texture_view_get( RID texture, gfx::TextureViewType view )
{
    return gfx_api->texture_view_get( texture, view );
}

void RenderService::texture_blit( RID p_src, RID p_dest )
{
    NC_ZONE_COLOR( "RenderService::texture_blit", NC_COLOR_RENDER )
    bool to_swapchain = !p_dest;
    if (to_swapchain) {
        NC_FAIL_MSG_RET(
            primary_swapchain, "Target texture is set to default (primary swapchain) but it does not exist"
        );
        p_dest = primary_swapchain;
    }
    gfx_api->texture_blit( p_src, p_dest, to_swapchain );
}

//------------------------------------------------------------------------------

RID RenderService::buffer_create( const gfx::BufferDesc& desc )
{
    return gfx_api->buffer_create( desc );
}

void RenderService::buffer_data_write( RID p_buffer, const void* p_src, size_t p_src_size )
{
    gfx_api->buffer_data_write( p_buffer, p_src, p_src_size );
}

void RenderService::buffer_data_read( RID p_buffer, void* p_dst, size_t p_dst_size )
{
    gfx_api->buffer_data_read( p_buffer, p_dst, p_dst_size );
}

void RenderService::buffer_blit( RID p_src_buffer, RID p_dst_buffer )
{
    gfx_api->buffer_blit( p_src_buffer, p_dst_buffer );
}

RID RenderService::uniform_set_create(
    RID p_shader, gfx::BindingSet p_set, Span<const gfx::ResourceMappingEntry> p_resources
)
{
    return pImpl->storage.uniform_set_create( p_shader, p_set, p_resources );
}

void RenderService::uniform_set_update( RID p_uniform_set, Span<const gfx::ResourceMappingEntry> p_resources )
{
    pImpl->storage.uniform_set_update( p_uniform_set, p_resources );
}

void RenderService::uniform_set_bind( RID p_uniform_set )
{
    pImpl->storage.uniform_set_bind( p_uniform_set );
}

void RenderService::set_inline_constants(
    RID p_uniform_set, const char* name, const void* data, gfx::ShaderStage p_stages, uint32_t p_offset_uints,
    uint32_t p_count_uints
)
{
    pImpl->storage.set_inline_constants( p_uniform_set, name, data, p_stages, p_offset_uints, p_count_uints );
}

//------------------------------------------------------------------------------

RID RenderService::material_create( const MaterialCreateDesc& p_desc )
{
    return pImpl->storage.material_create( p_desc );
}

void RenderService::material_set_data( RID p_material, uint32_t p_offset, const void* p_data, size_t p_data_size )
{
    pImpl->storage.material_set_data( p_material, p_offset, p_data, p_data_size );
}

void RenderService::material_set_texture( RID p_material, StringView p_param_name, RID p_texture )
{
    pImpl->storage.material_set_texture( p_material, p_param_name, p_texture );
}

void RenderService::material_set_draw_mode( RID material, gfx::FillMode mode )
{
    pImpl->storage.material_set_draw_mode( material, mode );
}

bool RenderService::material_is_transparent( RID p_material )
{
    return pImpl->storage.material_is_transparent( p_material );
}

//------------------------------------------------------------------------------

RID RenderService::mesh_create( const MeshUploadDesc& p_desc )
{
    return pImpl->storage.mesh_create( p_desc );
}

void RenderService::mesh_set_layer( RID p_mesh, uint16_t p_layer )
{
    pImpl->storage.mesh_set_layer( p_mesh, p_layer );
}

//------------------------------------------------------------------------------

RID RenderService::compute_pipeline_create( RID p_shader, Span<const RID> p_uniform_sets )
{
    return pImpl->storage.compute_pipeline_create( p_shader, p_uniform_sets );
}

void RenderService::compute_pipeline_bind( RID pipeline )
{
    gfx_api->set_queue( GpuQueue::COMPUTE );
    gfx_api->compute_pipeline_bind( pipeline );
}

void RenderService::compute_dispatch( uint32_t x, uint32_t y, uint32_t z )
{
    gfx_api->set_queue( GpuQueue::COMPUTE );
    gfx_api->compute_dispatch( x, y, z );
}

//------------------------------------------------------------------------------

RID RenderService::camera_create()
{
    return pImpl->spatial_rd.camera_create();
}

void RenderService::camera_set_transform( RID camera, const Mat4f& p_transform )
{
    pImpl->spatial_rd.camera_set_transform( camera, p_transform );
}

void RenderService::camera_set_projection( RID camera, float p_fov, float p_z_near, float p_z_far )
{
    pImpl->spatial_rd.camera_set_projection( camera, p_fov, p_z_near, p_z_far );
}

void RenderService::camera_set_display_size( RID camera, Vec2i p_size )
{
    pImpl->spatial_rd.camera_set_display_size( camera, p_size );
}

Mat4f RenderService::camera_get_transform( RID camera )
{
    return pImpl->spatial_rd.camera_get_transform( camera );
}

Mat4f RenderService::camera_get_perspective_proj( RID camera )
{
    return pImpl->spatial_rd.camera_get_perspective_proj( camera );
}

// ---------------------------------------------------------------------------

RID RenderService::spatial_item_create()
{
    return pImpl->spatial_rd.spatial_item_create();
}

void RenderService::spatial_item_set_mesh( RID p_spatial_item, RID p_gpu_mesh )
{
    pImpl->spatial_rd.spatial_item_set_mesh( p_spatial_item, p_gpu_mesh );
}

RID RenderService::spatial_item_get_mesh( RID p_spatial_item )
{
    return pImpl->spatial_rd.spatial_item_get_mesh( p_spatial_item );
}

void RenderService::spatial_item_set_transform( RID p_spatial_item, const Mat4f& p_transform )
{
    pImpl->spatial_rd.spatial_item_set_transform( p_spatial_item, p_transform );
}

void RenderService::spatial_item_set_material( RID p_spatial_item, RID p_material )
{
    pImpl->spatial_rd.spatial_item_set_material( p_spatial_item, p_material );
}

void RenderService::spatial_item_set_instancing( RID p_spatial_item, uint32_t p_instance_count )
{
    pImpl->spatial_rd.spatial_item_set_instancing( p_spatial_item, p_instance_count );
}

void RenderService::spatial_item_draw( RID p_spatial_item, uint16_t p_layer_index, uint32_t p_instance_count )
{
    pImpl->spatial_rd.spatial_item_draw( p_spatial_item, p_layer_index, p_instance_count );
}

// ---------------------------------------------------------------------------

RID RenderService::canvas_item_create()
{
    return pImpl->canvas_rd.canvas_item_create();
}

void RenderService::canvas_item_set_transform( RID p_canvas_item, const Mat3f& p_transform )
{
    pImpl->canvas_rd.canvas_item_set_transform( p_canvas_item, p_transform );
}

void RenderService::canvas_item_set_material( RID p_canvas_item, RID p_material )
{
    pImpl->canvas_rd.canvas_item_set_material( p_canvas_item, p_material );
}

void RenderService::canvas_item_set_clipping( RID p_canvas_item, Rect2i clip )
{
    pImpl->canvas_rd.canvas_item_set_clipping( p_canvas_item, clip );
}

void RenderService::canvas_item_add_triangles(
    RID p_canvas_item, Span<const Vertex2D> verts, Span<const uint32_t> indices
)
{
    pImpl->canvas_rd.canvas_item_add_triangles( p_canvas_item, verts, indices );
}

void RenderService::canvas_item_add_quad(
    RID p_canvas_item, Vec2f p_points[4], Rect2i p_uv_rect, Color p_tint, RID p_texture
)
{
    pImpl->canvas_rd.canvas_item_add_quad( p_canvas_item, p_points, p_uv_rect, p_tint, p_texture );
}

void RenderService::canvas_item_draw( RID p_canvas_item, uint32_t z_order )
{
    pImpl->canvas_rd.canvas_item_draw( p_canvas_item, z_order );
}

void RenderService::canvas_item_draw(
    RID p_canvas_item, Span<const Vertex2D> p_verts_override, Span<const uint32_t> p_indices_override,
    RID p_texture_override, Rect2i p_clip_override, uint32_t z_order
)
{
    pImpl->canvas_rd.canvas_item_draw(
        p_canvas_item, p_verts_override, p_indices_override, p_texture_override, p_clip_override, z_order
    );
}

// ---------------------------------------------------------------------------

void RenderService::prepare_frame( float delta_time )
{
    NC_ZONE_COLOR( "RenderService::prepare_frame", NC_COLOR_RENDER )
    pImpl->time += delta_time;
    pImpl->last_dt          = delta_time;
    pImpl->stats.pass_count = 0;

    // order the graphics queue after any compute work recorded this frame.
    gfx_api->queue_submit_ordered( GpuQueue::COMPUTE, GpuQueue::GRAPHICS );

    gfx_api->set_queue( GpuQueue::GRAPHICS );
    gfx_api->set_context_state( false );

    gfx_api->begin_general_queries();
}

void RenderService::render_view( const RenderViewDesc& p_desc )
{
    NC_ZONE_NAMED( "RenderService::render_view" )

    gfx_api->set_queue( GpuQueue::GRAPHICS );
    gfx_api->set_context_state( false );

    void* rtv = nullptr;
    void* dsv = nullptr;

    Vec2i target_pos  = p_desc.rectangle.position();
    Vec2i target_size = p_desc.rectangle.size();

    if (!p_desc.color_texture) {
        auto primary = swapchain_get_primary();
        NC_FAIL_MSG_RET( primary, "render_view: no primary swapchain to render onto" );
        rtv         = gfx_api->swapchain_get_view( primary, gfx::TextureViewType::RENDER_TARGET );
        dsv         = gfx_api->swapchain_get_view( primary, gfx::TextureViewType::DEPTH_STENCIL );
        target_size = gfx_api->swapchain_get_size( primary );
    } else if (gfx_api->owns( p_desc.color_texture )) {
        rtv = gfx_api->texture_view_get( p_desc.color_texture, gfx::TextureViewType::RENDER_TARGET );
        if (p_desc.depth_texture && gfx_api->owns( p_desc.depth_texture ))
            dsv = gfx_api->texture_view_get( p_desc.depth_texture, gfx::TextureViewType::DEPTH_STENCIL );
    }

    if (!rtv || target_size.x <= 0 || target_size.y <= 0) {
        NC_LOG_TRACE_C(
            log::GRAPHICS, "render_view SKIPPED: color={} depth={} camera={}", p_desc.color_texture.value,
            p_desc.depth_texture.value, p_desc.camera.value
        );
        return;
    }

    IRenderer::RenderTarget target{
        .render_texture_view = rtv,
        .depth_stencil_view  = dsv,
        .rect                = Rect2i( target_pos.x, target_pos.y, target_size.x, target_size.y ),
        .clear               = p_desc.clear,
        .clear_color         = p_desc.clear_color,
    };
    IRenderer::FrameInfo frame{
        .time       = pImpl->time,
        .delta_time = pImpl->last_dt,
    };

    if (p_desc.camera)
        pImpl->spatial_rd.render( target, frame, p_desc.camera );
    if (p_desc.draw_canvas)
        pImpl->canvas_rd.render( target, frame );
}


void RenderService::post_set_effects( Span<const PostEffectDesc> p_effects )
{
    pImpl->post_rd.set_effects( p_effects );
}

void RenderService::post_add_effect( const PostEffectDesc& p_effect )
{
    pImpl->post_rd.add_effect( p_effect );
}

void RenderService::post_clear_effects()
{
    pImpl->post_rd.clear_effects();
}

void RenderService::render_post( const PostProcessDesc& p_desc )
{
    NC_ZONE_NAMED( "RenderService::render_post" )

    if (!p_desc.scene_color || !gfx_api->owns( p_desc.scene_color )) {
        NC_LOG_ERROR_C( log::GRAPHICS, "render_post: scene_color is required and must be owned" );
        return;
    }
    if (p_desc.size.x <= 0 || p_desc.size.y <= 0) {
        NC_LOG_ERROR_C( log::GRAPHICS, "render_post: size must be > 0" );
        return;
    }

    void* final_rtv = nullptr;
    if (!p_desc.final_target) {
        auto primary = swapchain_get_primary();
        if (!primary) {
            NC_LOG_ERROR_C( log::GRAPHICS, "render_post: no primary swapchain" );
            return;
        }
        final_rtv = gfx_api->swapchain_get_view( primary, gfx::TextureViewType::RENDER_TARGET );
    } else if (gfx_api->owns( p_desc.final_target )) {
        final_rtv = gfx_api->texture_view_get( p_desc.final_target, gfx::TextureViewType::RENDER_TARGET );
    }
    if (!final_rtv) {
        NC_LOG_ERROR_C( log::GRAPHICS, "render_post: could not resolve final target" );
        return;
    }

    auto effects = pImpl->post_rd.get_effects();
    DynamicArray<void*> output_rtvs;
    output_rtvs.resize( effects.size() );
    for (size_t i = 0; i < effects.size(); ++i) {
        RID out = effects[i].output;
        if (!out)
            output_rtvs[i] = nullptr;
        else if (gfx_api->owns( out ))
            output_rtvs[i] = gfx_api->texture_view_get( out, gfx::TextureViewType::RENDER_TARGET );
        else
            output_rtvs[i] = nullptr;
    }

    IRenderer::FrameInfo frame{ .time = pImpl->time, .delta_time = pImpl->last_dt };
    pImpl->post_rd.render( p_desc, frame, final_rtv, output_rtvs );
}

void RenderService::present()
{
    NC_ZONE_COLOR( "RenderService::present", NC_COLOR_RENDER )
    gfx_api->set_queue( GpuQueue::GRAPHICS );
    gfx_api->end_general_queries();
    gfx_api->swapchain_present( swapchain_get_primary(), settings.vsync );
    pImpl->storage.flush_pending_frees();

    pImpl->spatial_rd.end_frame();
    pImpl->canvas_rd.end_frame();
    pImpl->post_rd.end_frame();
}

//------------------------------------------------------------------------------

bool RenderService::owns( RID p_rid )
{
    return pImpl->spatial_rd.owns( p_rid ) || pImpl->canvas_rd.owns( p_rid ) || pImpl->storage.owns( p_rid );
}

bool RenderService::free( RID p_rid )
{
    if (pImpl->spatial_rd.free( p_rid ))
        return true;
    if (pImpl->canvas_rd.free( p_rid ))
        return true;
    if (pImpl->storage.free( p_rid ))
        return true;
    return gfx_api->free( p_rid );
}

uint32_t RenderService::get_device_revision() const
{
    return pImpl ? pImpl->storage.get_device_revision() : 0u;
}

RenderStats RenderService::get_stats() const
{
    return pImpl->stats;
}

} // namespace nc
