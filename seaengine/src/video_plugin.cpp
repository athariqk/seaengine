// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: video_plugin.cpp

#include "video_plugin.h"

#include <ncore/application.h>
#include <ncore/collection.h>
#include <ncore/graphics/vertex_format.h>
#include <ncore/os/window_event.h>
#include <ncore/runtime/components.h>
#include <ncore/runtime/ecs/ecs_events.h>
#include <ncore/runtime/ecs/ecs_system.h>
#include <ncore/runtime/ecs/ecs_world.h>
#include <ncore/runtime/resources/material.h>
#include <ncore/runtime/resources/mesh.h>
#include <ncore/runtime/scene.h>
#include <ncore/services/operating_system_service.h>
#include <ncore/services/servicedb.h>
#include <ncore/utils/log.h>

namespace {

Compositor* compositor_of( nc::EcsIterState& it )
{
    auto rs = it.world().get_singleton_const_or_null<RenderState>();
    return rs ? rs->compositor : nullptr;
}

nc::OperatingSystemService* os_of( nc::EcsIterState& it )
{
    auto g = it.world().get_singleton_const_or_null<nc::GlobalState>();
    return g && g->app_context ? g->app_context->services.resolve<nc::OperatingSystemService>() : nullptr;
}

} // namespace

void register_video_plugin( nc::Scene& scene, Compositor* p_compositor )
{
    scene.get_ecs().add_singleton<RenderState>();
    auto rs        = scene.get_ecs().get_singleton_or_null<RenderState>();
    rs->compositor = p_compositor;

    scene.get_ecs()
        .observer( "SceneVideoPlugin_Window_Init" )
        .on<nc::WindowComponent>( nc::ecs::ON_SET )
        .each( []( nc::EcsIterState& it ) {
            auto g          = it.world().get_singleton_const_or_null<nc::GlobalState>();
            auto os         = os_of( it );
            auto compositor = compositor_of( it );
            auto win        = it.get_component_or_null<nc::WindowComponent>();
            if (!g || !os || !compositor)
                return;

            if (win->source == nc::INVALID_WIN_ID) {
                auto flags = nc::OperatingSystemService::DEFAULT_WINDOW_FLAGS;
                if (win->mode == nc::WindowMode::MAXIMIZED) {
                    flags |= nc::OperatingSystemService::WINDOW_FLAG_MAXIMIZED;
                } else if (win->mode == nc::WindowMode::FULLSCREEN) {
                    flags |= nc::OperatingSystemService::WINDOW_FLAG_FULLSCREEN;
                }
                win->source = os->window_create( flags );
                os->window_set_resolution( win->source, win->resolution );
                auto native    = os->get_native_handle( win->source );
                win->swapchain = compositor->swapchain_create(
                    // NOTE: Screen/swapchain is exclusively a flat 2D render (no depth).
                    // NOTE: This means for depth-requiring renders, it should always go
                    // to an offscreen buffer with depth/stencil tex format enabled
                    native, win->resolution, nc::gfx::TextureFormat::RGBA8_UNORM_SRGB, nc::gfx::TextureFormat::UNKNOWN
                );
                os->window_set_centered( win->source );
            }

            char ver[64];
            g->app_context->app_desc.version.get_formatted( ver, sizeof( ver ) );
            char title_ver[255];
            std::snprintf( title_ver, sizeof( title_ver ), "%s | %s", win->title.data(), ver );
            os->window_set_title( win->source, title_ver );
            os->window_set_visible( win->source, win->visible );
        } );

    scene.get_ecs()
        .observer( "SceneVideoPlugin_Window_Destroy" )
        .on<nc::WindowComponent>( nc::ecs::ON_REMOVE )
        .each( []( nc::EcsIterState& it ) {
            auto win = it.get_component_or_null<nc::WindowComponent>();
            if (auto* compositor = compositor_of( it ))
                compositor->swapchain_destroy( win->swapchain );
            if (auto* os = os_of( it )) {
                const bool popped = os->window_pop( win->source );
                NC_ASSERT_MSG( popped, "Error happened on window destroy." ); // keeps the call in release
            }
        } );

    scene.get_ecs()
        .system( "SceneVideoPlugin_PumpEvents" )
        .with<RenderState>()
        .in( nc::EcsSystemPhase::PRE_FRAME )
        .run( []( nc::EcsIterState& it ) { os_of( it )->pump_events(); } );

    scene.get_ecs()
        .system( "SceneVideoPlugin_Window_HandleEvents" )
        .with<nc::WindowComponent>()
        .in( nc::EcsSystemPhase::POST_FRAME )
        .order( 100 )
        .each( []( nc::EcsIterState& it ) {
            auto os         = os_of( it );
            auto compositor = compositor_of( it );
            auto win        = it.get_component_or_null<nc::WindowComponent>();
            if (!os || !compositor)
                return;
            auto events = os->window_events();

            for (const auto& ev : events) {
                if (auto resize = std::get_if<nc::WindowResizeEvent>( &ev )) {
                    if (resize->window_id == win->source) {
                        nc::Vec2i new_size( resize->width, resize->height );
                        compositor->swapchain_set_size( win->swapchain, new_size );
                        it.world().emit_event<nc::WindowResizedComponent>(
                            nc::WindowResizedComponent{ .new_size = new_size }, it.entity()
                        );
                    }
                } else if (auto close = std::get_if<nc::WindowCloseEvent>( &ev )) {
                    if (close->window_id == win->source) {
                        it.world().destroy_entity( it.entity() );
                    }
                }
            }
        } );

    scene.get_ecs()
        .observer( "SceneVideoPlugin_Mesh_Init" )
        .on<nc::MeshInstanceComponent>( nc::ecs::ON_SET )
        .each( [&scene]( nc::EcsIterState& it ) {
            auto compositor = compositor_of( it );
            auto instance   = it.get_component_or_null<nc::MeshInstanceComponent>();
            if (!compositor)
                return;

            if (!instance->internal_handle)
                instance->internal_handle = compositor->spatial().spatial_item_create();

            if (auto& mesh = instance->mesh) {
                NC_VERIFY( scene.get_app_ctx() );
                if (nc::RID rid = mesh->install( *scene.get_app_ctx() )) {
                    compositor->spatial().spatial_item_set_mesh( instance->internal_handle, rid );
                }
            }
        } );

    scene.get_ecs()
        .system( "SceneVideoPlugin_Mesh_Draw" )
        .with<nc::MeshInstanceComponent>()
        .with<nc::Transform3DComponent>()
        .in( nc::EcsSystemPhase::UPDATE )
        .each( [&scene]( nc::EcsIterState& it ) {
            auto compositor = compositor_of( it );
            auto instance   = it.get_component_or_null<nc::MeshInstanceComponent>();
            auto xform      = it.get_component_or_null<nc::Transform3DComponent>();
            if (!compositor)
                return;

            if (!instance->internal_handle)
                return;

            if (!instance->mesh || !instance->mesh->install( *scene.get_app_ctx() ))
                return;

            // an entity may opt into overriding a mesh's material.
            nc::Ref<nc::Material> material = instance->mesh->get_material();
            if (auto* override_mat = it.get_entity_component<nc::MaterialOverrideComponent>();
                override_mat && override_mat->override_mesh_material) {
                material = override_mat->material;
            }

            NC_VERIFY( scene.get_app_ctx() );
            nc::RID material_rid = material ? material->install( *scene.get_app_ctx() ) : nc::RID();

            compositor->spatial().spatial_item_set_transform( instance->internal_handle, xform->global );
            compositor->spatial().spatial_item_set_material( instance->internal_handle, material_rid );
            compositor->spatial().spatial_item_draw(
                instance->internal_handle, instance->layer_index, instance->instance_count
            );
        } );

    scene.get_ecs()
        .observer( "SceneVideoPlugin_Mesh_Cleanup" )
        .on<nc::MeshInstanceComponent>( nc::ecs::ON_REMOVE )
        .each( []( nc::EcsIterState& it ) {
            auto compositor = compositor_of( it );
            auto instance   = it.get_component_or_null<nc::MeshInstanceComponent>();
            if (!compositor)
                return;

            if (instance->internal_handle)
                compositor->free( instance->internal_handle );
        } );

    scene.get_ecs()
        .observer( "SceneVideoPlugin_Mesh2D_Init" )
        .on<nc::MeshInstance2DComponent>( nc::ecs::ON_SET )
        .each( []( nc::EcsIterState& it ) {
            auto compositor = compositor_of( it );
            auto instance   = it.get_component_or_null<nc::MeshInstance2DComponent>();
            if (!compositor)
                return;

            if (!instance->internal_handle)
                instance->internal_handle = compositor->canvas().canvas_item_create();

            if (instance->mesh) {
                // no need to install the mesh

                if (instance->mesh->get_vertex_stride() != sizeof( nc::Vertex2D ))
                    return;

                const auto layers = instance->mesh->get_layers();
                if (instance->layer_index >= layers.size())
                    return;

                const auto verts        = instance->mesh->get_vertices( instance->layer_index );
                const auto indices      = instance->mesh->get_indices( instance->layer_index );
                const size_t vert_count = verts.size() / sizeof( nc::Vertex2D );
                if (vert_count == 0 || indices.empty())
                    return;

                compositor->canvas().canvas_item_add_triangles(
                    instance->internal_handle,
                    nc::Span<const nc::Vertex2D>( reinterpret_cast<const nc::Vertex2D*>( verts.data() ), vert_count ),
                    indices
                );
            }
        } );

    scene.get_ecs()
        .system( "SceneVideoPlugin_Mesh2D_Draw" )
        .with<nc::MeshInstance2DComponent>()
        .with<nc::Transform2DComponent>()
        .in( nc::EcsSystemPhase::POST_UPDATE )
        .each( [&scene]( nc::EcsIterState& it ) {
            auto compositor = compositor_of( it );
            auto instance   = it.get_component_or_null<nc::MeshInstance2DComponent>();
            auto xform      = it.get_component_or_null<nc::Transform2DComponent>();
            if (!compositor)
                return;

            if (!instance->internal_handle || !instance->mesh)
                return;

            // no need to install the mesh

            nc::Ref<nc::Material> material = instance->mesh->get_material();
            if (auto* override_mat = it.get_entity_component<nc::MaterialOverrideComponent>();
                override_mat && override_mat->override_mesh_material) {
                material = override_mat->material;
            }

            NC_VERIFY( scene.get_app_ctx() );
            const nc::RID material_rid = material ? material->install( *scene.get_app_ctx() ) : nc::RID();
            if (!material_rid)
                return;

            compositor->canvas().canvas_item_set_transform( instance->internal_handle, xform->global );
            compositor->canvas().canvas_item_set_material( instance->internal_handle, material_rid );
            compositor->canvas().canvas_item_draw( instance->internal_handle, instance->z_order );
        } );

    scene.get_ecs()
        .observer( "SceneVideoPlugin_Mesh2D_Cleanup" )
        .on<nc::MeshInstance2DComponent>( nc::ecs::ON_REMOVE )
        .each( []( nc::EcsIterState& it ) {
            auto compositor = compositor_of( it );
            auto instance   = it.get_component_or_null<nc::MeshInstance2DComponent>();
            if (!compositor)
                return;

            if (instance->internal_handle)
                compositor->free( instance->internal_handle );
        } );

    scene.get_ecs()
        .system( "SceneVideoPlugin_BeginFrame" )
        .with<RenderState>()
        .in( nc::EcsSystemPhase::POST_FRAME )
        .order( 0 )
        .run( []( nc::EcsIterState& it ) {
            if (auto* compositor = compositor_of( it ))
                compositor->prepare_frame( static_cast<float>( it.delta_time() ) );
        } );

    scene.get_ecs()
        .observer( "SceneVideoPlugin_Camera_Init" )
        .on<nc::CameraComponent>( nc::ecs::ON_SET )
        .each( []( nc::EcsIterState& it ) {
            auto compositor = compositor_of( it );
            if (!compositor)
                return;
            auto cam = it.get_component_or_null<nc::CameraComponent>();

            auto primary_swapchain = compositor->swapchain_get_primary();
            if (cam->render_to_screen && primary_swapchain) {
                auto screen_size  = compositor->swapchain_get_size( primary_swapchain );
                cam->display_rect = nc::Rect2i( 0, 0, screen_size.x, screen_size.y );
            }

            if (cam->display_rect.has_area()) {
                if (!cam->render_texture) {
                    cam->render_texture = compositor->texture_render_create(
                        cam->display_rect.size(), nc::gfx::TextureFormat::RGBA8_UNORM_SRGB
                    );
                }
                if (!cam->depth_texture) {
                    cam->depth_texture = compositor->texture_render_create(
                        cam->display_rect.size(), nc::gfx::TextureFormat::D32_FLOAT
                    );
                }
            }

            if (!cam->source)
                cam->source = compositor->spatial().camera_create();
        } );

    scene.get_ecs()
        .system( "SceneVideoPlugin_Camera_Update" )
        .with<nc::CameraComponent, nc::Transform3DComponent>()
        .in( nc::EcsSystemPhase::UPDATE )
        .each( []( nc::EcsIterState& it ) {
            auto compositor = compositor_of( it );
            if (!compositor)
                return;
            auto cam   = it.get_component_or_null<nc::CameraComponent>();
            auto xform = it.get_component_or_null<nc::Transform3DComponent>();

            auto primary_swapchain = compositor->swapchain_get_primary();
            if (cam->render_to_screen && primary_swapchain) {
                auto screen_size = compositor->swapchain_get_size( primary_swapchain );
                const nc::Rect2i screen_rect( 0, 0, screen_size.x, screen_size.y );
                if (screen_rect.size() != cam->display_rect.size()) {
                    if (cam->render_texture) {
                        compositor->free( cam->render_texture );
                        cam->render_texture = 0;
                    }
                    if (cam->depth_texture) {
                        compositor->free( cam->depth_texture );
                        cam->depth_texture = 0;
                    }
                    cam->display_rect = screen_rect;
                    if (cam->display_rect.has_area()) {
                        cam->render_texture = compositor->texture_render_create(
                            cam->display_rect.size(), nc::gfx::TextureFormat::RGBA8_UNORM_SRGB
                        );
                        cam->depth_texture = compositor->texture_render_create(
                            cam->display_rect.size(), nc::gfx::TextureFormat::D32_FLOAT
                        );
                    }
                }
            }

            if (cam->source) {
                compositor->spatial().camera_set_transform( cam->source, xform->global );
                compositor->spatial().camera_set_projection( cam->source, cam->field_of_view, cam->z_near, cam->z_far );
                compositor->spatial().camera_set_display_size( cam->source, cam->display_rect.size() );
            }
        } );

    scene.get_ecs()
        .system( "SceneVideoPlugin_Camera_Render" )
        .with<nc::CameraComponent>()
        .in( nc::EcsSystemPhase::POST_FRAME )
        .order( 10 )
        .each( []( nc::EcsIterState& it ) {
            auto compositor = compositor_of( it );
            if (!compositor)
                return;
            auto cam = it.get_component_or_null<nc::CameraComponent>();

            compositor->render_view( {
                .color_texture = cam->render_texture,
                .depth_texture = cam->depth_texture,
                .rectangle     = cam->display_rect,
                .camera        = cam->source,
                .draw_canvas   = cam->draw_canvas,
            } );

            // blit offscreen color to swapchain for final display.
            if (cam->render_to_screen)
                compositor->texture_blit( cam->render_texture );
        } );

    scene.get_ecs()
        .observer( "SceneVideoPlugin_Camera_Cleanup" )
        .on<nc::CameraComponent>( nc::ecs::ON_REMOVE )
        .each( []( nc::EcsIterState& it ) {
            auto cam = it.get_component_or_null<nc::CameraComponent>();
            if (auto* compositor = compositor_of( it )) {
                if (cam->render_texture)
                    compositor->free( cam->render_texture );
                if (cam->depth_texture)
                    compositor->free( cam->depth_texture );
                if (cam->source)
                    compositor->free( cam->source );
            }
        } );

    scene.get_ecs()
        .system( "SceneVideoPlugin_EndFrame" )
        .with<RenderState>()
        .in( nc::EcsSystemPhase::POST_FRAME )
        .order( 20 )
        .run( []( nc::EcsIterState& it ) {
            // off to the graphics driver.
            if (auto* compositor = compositor_of( it ))
                compositor->present();
        } );

    scene.add_startup( [&scene] {
        auto* os              = scene.get_app_ctx()->services.resolve<nc::OperatingSystemService>();
        auto display_settings = os->get_settings();
        scene.get_ecs()
            .entity( "MainWindow" )
            .add<nc::MainWindowTag>()
            .add<nc::WindowComponent>( nc::WindowComponent{
                .swapchain        = 0, // will be created by the window init system above.
                .title            = scene.get_app_ctx()->app_desc.name,
                .resolution       = nc::Vec2i( display_settings.size_width, display_settings.size_height ),
                .mode             = display_settings.mode,
                .visible          = true,
                .pixels_per_meter = display_settings.pixels_per_meter
            } )
            .build();
    } );
}

void unregister_video_plugin( nc::Scene& scene )
{
    auto& ecs = scene.get_ecs();
    if (!ecs.has_singleton<RenderState>())
        return;
    if (auto* rs = ecs.get_singleton_or_null<RenderState>())
        rs->compositor = nullptr;
    ecs.remove_singleton<RenderState>();
}
