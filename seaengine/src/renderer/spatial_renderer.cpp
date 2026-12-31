// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: spatial_renderer.cpp

#include "spatial_renderer.h"

#include <algorithm>
#include <bit>
#include <cmath>

#include <ncore/graphics/gfx_interface.h>
#include <ncore/utils/log.h>
#include <ncore/utils/profiler.h>

bool SpatialRenderer::render(
    const FrameInfo& p_frame_info, nc::RID p_camera, nc::Vec2i p_size, const nc::Color& p_clear_color, bool p_clear
)
{
    NC_ZONE_NAMED( "SpatialRenderer::render" )

    _device->get_graphics_api()->set_queue( nc::GpuQueue::GRAPHICS );
    _device->get_graphics_api()->set_context_state( false );

    if (p_size.x <= 0 || p_size.y <= 0)
        return false;

    CameraAttribs* cam = cameras.get( p_camera );
    if (!cam) {
        NC_LOG_ERROR_C( nc::log::GRAPHICS, "spatial render SKIPPED: invalid camera RID={}", p_camera.value );
        return false;
    }

    if (!_scene_target.is_valid()) {
        if (!_scene_target.create(
                *_device, p_size, nc::gfx::TextureFormat::RGBA16F, nc::gfx::TextureFormat::D32_FLOAT
            ))
            return false;
    } else if (!_scene_target.resize( p_size )) {
        return false;
    }

    void* rtv = _scene_target.get_color_rtv();
    void* dsv = _scene_target.get_depth_dsv();
    if (!rtv)
        return false;

    const nc::Vec2i target_size = p_size;
    const bool pass_has_depth   = dsv != nullptr;

    const void* rtvs[] = { rtv };
    nc::Rect2i full_rect( 0, 0, target_size.x, target_size.y );
    nc::GfxInterface::Viewport vp{
        .rect = nc::Rect2f( 0.0f, 0.0f, static_cast<float>( target_size.x ), static_cast<float>( target_size.y ) )
    };

    GpuTimerScope gpu_timer( *this, "Spatial" );

    _device->get_graphics_api()->render_target_bind( rtvs, dsv );
    _device->get_graphics_api()->render_target_set_scissor_rect( { &full_rect, 1 } );
    _device->get_graphics_api()->render_target_set_viewport( { &vp, 1 } );

    if (p_clear) {
        _device->get_graphics_api()->render_target_clear_color( rtv, p_clear_color );
        if (dsv)
            _device->get_graphics_api()->render_target_clear_depth( dsv );
    }

    nc::RenderDevice::SceneData& scene_data = _scene_data;
    scene_data              = {};
    scene_data.render_width  = static_cast<uint32_t>( target_size.x );
    scene_data.render_height = static_cast<uint32_t>( target_size.y );
    scene_data.time          = p_frame_info.time;
    scene_data.delta_time    = p_frame_info.delta_time;
    scene_data.z_near        = cam->z_near;
    scene_data.z_far         = cam->z_far;
    scene_data.view_matrix   = cam->transform.affine_inverse();
    scene_data.camera_matrix = cam->transform;
    // precompute the V*P part of M*V*P so we don't have do it on the GPU.
    // here we take the inverse of camera transform to get its view matrix.
    scene_data.view_proj_matrix = camera_perspective_get_impl( *cam ) * scene_data.view_matrix;

    _device->scene_data_update( scene_data );

    // Sort first, then draw. Indices avoid copying whole command structs.
    auto& order = sort_indices;
    order.reset();
    const size_t cmd_count = draw_list.head();
    for (size_t i = 0; i < cmd_count; ++i) {
        auto ptr = order.alloc();
        if (!ptr)
            break;
        *ptr = static_cast<uint32_t>( i );
    }

    // Opaque draws first (grouped by material then mesh), then transparent draws.
    std::stable_sort( order.begin(), order.end(), [&]( uint32_t a, uint32_t b ) {
        const auto* ca = draw_list[a];
        const auto* cb = draw_list[b];
        if (ca->transparent != cb->transparent)
            return !ca->transparent;
        return ca->sort_key < cb->sort_key;
    } );

    const nc::RID spatial_push_binding = _device->get_spatial_ic_binding();
    nc::RID last_bound_mesh;

    auto draw_command = [&]( uint32_t p_idx, bool p_depth_prepass ) {
        auto* cmd = draw_list[p_idx];
        if (!cmd || !cmd->item)
            return;

        auto& material = cmd->item->material;
        auto gpu_mesh  = cmd->item->gpu_mesh;

        const bool rebound = p_depth_prepass ? _device->material_bind_depth_prepass( material, pass_has_depth )
                                             : _device->material_bind( material, pass_has_depth );

        SpatialInstanceData instance{ .model_matrix = cmd->item->transform, .normal_matrix = cmd->item->normal_matrix };
        _device->get_graphics_api()->set_inline_constants(
            spatial_push_binding, nc::RenderDevice::SHADER_INSTANCE_VARNAME, &instance, nc::gfx::ShaderStage::VERTEX, 0,
            nc::RenderDevice::SPATIAL_PUSH_CONSTANT_UINTS
        );

        if (rebound)
            _device->get_graphics_api()->resource_binding_commit( spatial_push_binding );

        if (gpu_mesh != last_bound_mesh) {
            _device->mesh_bind( gpu_mesh );
            last_bound_mesh = gpu_mesh;
        }

        nc::MeshLayerDesc layer_desc;
        if (!_device->mesh_get_layer( gpu_mesh, cmd->layer_index, layer_desc )) {
            NC_LOG_WARN_C(
                nc::log::GRAPHICS, "spatial render: mesh nc::RID={} has no layer {}, draw skipped", gpu_mesh.value,
                cmd->layer_index
            );
            return;
        }
        _device->get_graphics_api()->draw_indexed(
            layer_desc.index_count, layer_desc.first_index, layer_desc.base_vertex, cmd->instancing, 0
        );
    };

    for (uint32_t idx : order) {
        if (!draw_list[idx]->transparent)
            draw_command( idx, false ); // opaque objects
    }

    bool has_transparent = false;
    for (uint32_t idx : order) {
        if (draw_list[idx]->transparent) {
            has_transparent = true;
            draw_command( idx, true ); // depth prepass
        }
    }
    if (has_transparent) {
        for (uint32_t idx : order) {
            if (draw_list[idx]->transparent)
                draw_command( idx, false ); // transparent objects
        }
    }
    return true;
}

nc::RID SpatialRenderer::get_output_color() const
{
    return _scene_target.get_color();
}

nc::RID SpatialRenderer::get_output_depth() const
{
    return _scene_target.get_depth();
}

nc::Vec2i SpatialRenderer::get_output_size() const
{
    return _scene_target.get_size();
}

const nc::RenderDevice::SceneData& SpatialRenderer::get_scene_data() const
{
    return _scene_data;
}

void SpatialRenderer::end_frame()
{
    draw_list.reset();
    sort_indices.reset();
}

void SpatialRenderer::shutdown()
{
    end_frame();
    _scene_target.destroy();
    spatial_items.release_all();
    cameras.release_all();
}

bool SpatialRenderer::free( nc::RID p_rid )
{
    bool result = false;
    result |= spatial_items.release( p_rid );
    result |= cameras.release( p_rid );
    return result;
}

bool SpatialRenderer::owns( nc::RID p_rid ) const
{
    return spatial_items.contains( p_rid ) || cameras.contains( p_rid );
}

nc::RID SpatialRenderer::spatial_item_create()
{
    return spatial_items.acquire();
}

void SpatialRenderer::spatial_item_set_mesh( nc::RID p_spatial_item, nc::RID p_gpu_mesh )
{
    auto item      = spatial_items.get_or_fail( p_spatial_item );
    item->gpu_mesh = p_gpu_mesh;
}

nc::RID SpatialRenderer::spatial_item_get_mesh( nc::RID p_spatial_item )
{
    auto item = spatial_items.get( p_spatial_item );
    return item ? item->gpu_mesh : nc::RID{};
}

void SpatialRenderer::spatial_item_set_transform( nc::RID p_spatial_item, const nc::Mat4f& p_transform )
{
    auto item = spatial_items.get_or_fail( p_spatial_item );
    if (item->transform == p_transform)
        return;
    item->transform     = p_transform;
    item->normal_matrix = p_transform.affine_inverse();
}

void SpatialRenderer::spatial_item_set_material( nc::RID p_spatial_item, nc::RID p_material )
{
    auto item      = spatial_items.get_or_fail( p_spatial_item );
    item->material = p_material;
}

void SpatialRenderer::spatial_item_set_instancing( nc::RID p_spatial_item, uint32_t p_instance_count )
{
    auto item            = spatial_items.get_or_fail( p_spatial_item );
    item->instance_count = p_instance_count;
}

void SpatialRenderer::spatial_item_draw( nc::RID p_spatial_item, uint16_t p_layer_index, uint32_t p_instance_count )
{
    NC_ZONE_COLOR( "SpatialRenderer::spatial_item_draw", NC_COLOR_RENDER )

    auto item = spatial_items.get_or_fail( p_spatial_item );
    auto cmd  = draw_list.emplace();
    if (!cmd) {
        NC_LOG_ERROR_C( nc::log::GRAPHICS, "spatial_item_draw: spatial draw command arena is full, draw skipped" );
        return;
    }

    uint16_t layer_index = p_layer_index;
    if (layer_index == MESH_DEFAULT_LAYER) {
        if (!item->gpu_mesh.is_valid()) {
            NC_LOG_ERROR_C( nc::log::GRAPHICS, "spatial_item_draw: item has no mesh to resolve its layer from" );
            return;
        }
        layer_index = _device->mesh_get_active_layer( item->gpu_mesh );
    }

    cmd->item        = item;
    cmd->instancing  = p_instance_count != 0 ? p_instance_count : item->instance_count;
    cmd->layer_index = layer_index;
    cmd->transparent = item->material.is_valid() && _device->material_is_transparent( item->material );

    // nc::RID is (validator << 32) | index; the index is the stable slot id, so use only
    // the low 32 bits of each handle. Packing the full 64-bit mesh value into the key
    // would overlap the material bits via OR and break the sort order.
    uint64_t mat_key  = ( item->material.value & 0xFFFFFFFFull ) << 32;
    uint64_t mesh_key = ( item->gpu_mesh.value & 0xFFFFFFFFull );
    cmd->sort_key     = mat_key | mesh_key;
}

nc::RID SpatialRenderer::camera_create()
{
    return cameras.acquire();
}

void SpatialRenderer::camera_set_transform( nc::RID p_camera, const nc::Mat4f& p_transform )
{
    cameras.get_or_fail( p_camera )->transform = p_transform;
}

void SpatialRenderer::camera_set_projection( nc::RID p_camera, float p_fov, float p_z_near, float p_z_far )
{
    auto* cam   = cameras.get_or_fail( p_camera );
    cam->fov    = p_fov;
    cam->z_near = p_z_near;
    cam->z_far  = p_z_far;
}

void SpatialRenderer::camera_set_display_size( nc::RID p_camera, nc::Vec2i p_size )
{
    cameras.get_or_fail( p_camera )->display_size = p_size;
}

nc::Mat4f SpatialRenderer::camera_get_transform( nc::RID p_camera )
{
    return cameras.get_or_fail( p_camera )->transform;
}

nc::Mat4f SpatialRenderer::camera_get_perspective_proj( nc::RID p_camera )
{
    return camera_perspective_get_impl( *cameras.get_or_fail( p_camera ) );
}

nc::Mat4f SpatialRenderer::camera_perspective_get_impl( CameraAttribs& p_attribs )
{
    // Reuse the cached matrix unless a projection input changed. Compare floats bitwise
    // so we recompute exactly when a value changes, without tripping -Wfloat-equal.
    const bool same_fov = std::bit_cast<uint32_t>( p_attribs.cached_fov ) == std::bit_cast<uint32_t>( p_attribs.fov );
    const bool same_near =
        std::bit_cast<uint32_t>( p_attribs.cached_znear ) == std::bit_cast<uint32_t>( p_attribs.z_near );
    const bool same_far =
        std::bit_cast<uint32_t>( p_attribs.cached_zfar ) == std::bit_cast<uint32_t>( p_attribs.z_far );
    if (same_fov && same_near && same_far && p_attribs.cached_display == p_attribs.display_size)
        return p_attribs.cached_proj;

    // perspective projection from target size
    // https://www.scratchapixel.com/lessons/3d-basic-rendering/perspective-and-orthographic-projection-matrix//building-basic-perspective-projection-matrix.html
    // https://github.com/DiligentGraphics/DiligentSamples/blob/master/SampleBase/src/SampleBase.cpp
    const auto aspect_ratio =
        static_cast<float>( p_attribs.display_size.x ) / static_cast<float>( p_attribs.display_size.y );
    const float y_scale = 1.0f / std::tan( p_attribs.fov * 0.5f );
    const float x_scale = y_scale / aspect_ratio;
    const auto n        = p_attribs.z_near;
    const auto f        = p_attribs.z_far;
    const auto zz       = -f / ( f - n );     // used to remap z to [0,1]
    const auto wz       = -f * n / ( f - n ); // used to remap z to [0,1]

    p_attribs.cached_proj = nc::Mat4f(
        nc::Vec4f( x_scale, 0, 0, 0 ), // scale the x coordinates of the projected point
        nc::Vec4f( 0, y_scale, 0, 0 ), // scale the y coordinates of the projected point
        nc::Vec4f( 0, 0, zz, -1 ),     // set w = -z
        nc::Vec4f( 0, 0, wz, 0 )
    );
    p_attribs.cached_fov     = p_attribs.fov;
    p_attribs.cached_znear   = p_attribs.z_near;
    p_attribs.cached_zfar    = p_attribs.z_far;
    p_attribs.cached_display = p_attribs.display_size;

    return p_attribs.cached_proj;
}
