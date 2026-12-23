// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: scene_plugins.cpp

#include "scene_plugins.h"

#include <ncore/application.h>
#include <ncore/foundation/collection.h>
#include <ncore/runtime/components.h>
#include <ncore/runtime/ecs/ecs_events.h>
#include <ncore/runtime/ecs/ecs_system.h>
#include <ncore/runtime/ecs/ecs_world.h>
#include <ncore/runtime/resources/material.h>
#include <ncore/runtime/resources/mesh.h>
#include <ncore/runtime/scene.h>
#include <ncore/services/io/input_event.h>
#include <ncore/services/io/input_service.h>
#include <ncore/services/io/resource_loader.h>
#include <ncore/services/video/render_service.h>
#include <ncore/services/video/renderer/vertex_format.h>
#include <ncore/services/video/window/window_event.h>
#include <ncore/services/video/window_service.h>
#include <ncore/utils/log.h>
#include <utils/profiler.h>

namespace nc {

void NCAPI register_core_plugin( Scene& scene )
{
    scene.get_ecs().add_singleton<GlobalState>();
    scene.get_ecs().get_singleton_or_null<GlobalState>()->app_context = scene.get_app_ctx();

    scene.get_ecs().add_singleton<TimeComponent>();

    scene.get_ecs()
        .system( "SceneCorePlugin_FPSTracker" )
        .with<TimeComponent>()
        .in( EcsSystemPhase::PRE_FRAME )
        .run( []( EcsIterState& it ) {
            auto time = it.get_component_or_null<TimeComponent>();
            time->ticks++;
            time->frame_count++;
            time->accumulator += it.delta_time();
            if (time->accumulator >= 1.0) {
                time->fps         = static_cast<double>( time->frame_count ) / time->accumulator;
                time->frame_count = 0;
                time->accumulator = 0.0;
            }
            NC_PLOT( "FPS", time->fps );
        } );

    scene.get_ecs().add_singleton<IoServices>();
    auto io       = scene.get_ecs().get_singleton_or_null<IoServices>();
    io->resources = scene.get_app_ctx()->services.resolve<ResourceLoader>();
    io->inputs    = scene.get_app_ctx()->services.resolve<InputService>();

    scene.get_ecs().add_singleton<VideoServices>();
    auto vid      = scene.get_ecs().get_singleton_or_null<VideoServices>();
    vid->window   = scene.get_app_ctx()->services.resolve<WindowService>();
    vid->renderer = scene.get_app_ctx()->services.resolve<RenderService>();
}

void register_video_plugin( Scene& scene )
{
    auto window_svc = scene.get_app_ctx()->services.resolve<WindowService>();

    scene.get_ecs()
        .observer( "SceneVideoPlugin_Window_Init" )
        .on<WindowComponent>( ecs::ON_SET )
        .each( []( EcsIterState& it ) {
            auto gstate = it.world().get_singleton_const_or_null<GlobalState>();
            auto vid    = it.world().get_singleton_const_or_null<VideoServices>();
            auto win    = it.get_component_or_null<WindowComponent>();

            if (win->source == INVALID_WIN_ID) {
                auto flags = WindowService::DEFAULT_WINDOW_FLAGS;
                if (win->mode == WindowMode::MAXIMIZED) {
                    flags |= WindowService::WINDOW_FLAG_MAXIMIZED;
                } else if (win->mode == WindowMode::FULLSCREEN) {
                    flags |= WindowService::WINDOW_FLAG_FULLSCREEN;
                }
                win->source = vid->window->window_create( flags );
                vid->window->window_set_resolution( win->source, win->resolution );
                auto native    = vid->window->get_native_handle( win->source );
                win->swapchain = vid->renderer->swapchain_create(
                    // NOTE: Screen/swapchain is exclusively a flat 2D render (no depth).
                    // NOTE: This means for depth-requiring renders, it should always go
                    // to an offscreen buffer with depth/stencil tex format enabled
                    native, win->resolution, gfx::TextureFormat::RGBA8_UNORM_SRGB, gfx::TextureFormat::UNKNOWN
                );
                vid->window->window_set_centered( win->source );
            }

            char ver[64];
            gstate->app_context->app_desc.version.get_formatted( ver, sizeof( ver ) );
            char title_ver[255];
            std::snprintf( title_ver, sizeof( title_ver ), "%s | %s", win->title.data(), ver );
            vid->window->window_set_title( win->source, title_ver );
            vid->window->window_set_visible( win->source, win->visible );
        } );

    scene.get_ecs()
        .observer( "SceneVideoPlugin_Window_Destroy" )
        .on<WindowComponent>( ecs::ON_REMOVE )
        .each( []( EcsIterState& it ) {
            auto winv = it.world().get_singleton_const_or_null<VideoServices>()->window;
            auto winc = it.get_component_or_null<WindowComponent>();
            NC_ASSERT_MSG( winv->window_pop( winc->source ), "Error happened on window destroy." );
        } );

    scene.get_ecs()
        .system( "SceneVideoPlugin_PumpEvents" )
        .with<VideoServices>()
        .in( EcsSystemPhase::PRE_FRAME )
        .run( []( EcsIterState& it ) { it.get_component_or_null<VideoServices>()->window->pump_events(); } );

    scene.get_ecs()
        .system( "SceneVideoPlugin_Window_HandleEvents" )
        .with<WindowComponent>()
        .in( EcsSystemPhase::POST_FRAME )
        .order( 100 )
        .each( []( EcsIterState& it ) {
            auto vid    = it.world().get_singleton_const_or_null<VideoServices>();
            auto win    = it.get_component_or_null<WindowComponent>();
            auto events = vid->window->window_events();

            for (const auto& ev : events) {
                if (auto resize = std::get_if<WindowResizeEvent>( &ev )) {
                    if (resize->window_id == win->source) {
                        Vec2i new_size( resize->width, resize->height );
                        vid->renderer->swapchain_set_size( win->swapchain, new_size );
                        it.world().emit_event<WindowResizedComponent>(
                            WindowResizedComponent{ .new_size = new_size }, it.entity()
                        );
                    }
                } else if (auto close = std::get_if<WindowCloseEvent>( &ev )) {
                    if (close->window_id == win->source) {
                        it.world().destroy_entity( it.entity() );
                    }
                }
            }
        } );

    scene.get_ecs()
        .observer( "SceneVideoPlugin_Mesh_Init" )
        .on<MeshInstanceComponent>( ecs::ON_SET )
        .each( [&scene]( EcsIterState& it ) {
            auto renderer = it.world().get_singleton_const_or_null<VideoServices>()->renderer;
            auto instance = it.get_component_or_null<MeshInstanceComponent>();

            if (!instance->internal_handle)
                instance->internal_handle = renderer->spatial_item_create();

            if (auto& mesh = instance->mesh) {
                NC_VERIFY( scene.get_app_ctx() );
                if (RID rid = mesh->install( *scene.get_app_ctx() )) {
                    renderer->spatial_item_set_mesh( instance->internal_handle, rid );
                }
            }
        } );

    scene.get_ecs()
        .system( "SceneVideoPlugin_Mesh_Draw" )
        .with<MeshInstanceComponent>()
        .with<Transform3DComponent>()
        .in( EcsSystemPhase::UPDATE )
        .each( [&scene]( EcsIterState& it ) {
            auto renderer = it.world().get_singleton_const_or_null<VideoServices>()->renderer;
            auto instance = it.get_component_or_null<MeshInstanceComponent>();
            auto xform    = it.get_component_or_null<Transform3DComponent>();

            if (!instance->internal_handle)
                return;

            if (!instance->mesh || !instance->mesh->install( *scene.get_app_ctx() ))
                return;

            // an entity may opt into overriding a mesh's material.
            Ref<Material> material = instance->mesh->get_material();
            if (auto* override_mat = it.get_entity_component<MaterialOverrideComponent>();
                override_mat && override_mat->override_mesh_material) {
                material = override_mat->material;
            }

            NC_VERIFY( scene.get_app_ctx() );
            RID material_rid = material ? material->install( *scene.get_app_ctx() ) : RID();

            renderer->spatial_item_set_transform( instance->internal_handle, xform->global );
            renderer->spatial_item_set_material( instance->internal_handle, material_rid );
            renderer->spatial_item_draw( instance->internal_handle, instance->layer_index, instance->instance_count );
        } );

    scene.get_ecs()
        .observer( "SceneVideoPlugin_Mesh_Cleanup" )
        .on<MeshInstanceComponent>( ecs::ON_REMOVE )
        .each( []( EcsIterState& it ) {
            auto renderer = it.world().get_singleton_const_or_null<VideoServices>()->renderer;
            auto instance = it.get_component_or_null<MeshInstanceComponent>();

            if (instance->internal_handle)
                renderer->free( instance->internal_handle );
        } );

    scene.get_ecs()
        .observer( "SceneVideoPlugin_Mesh2D_Init" )
        .on<MeshInstance2DComponent>( ecs::ON_SET )
        .each( []( EcsIterState& it ) {
            auto renderer = it.world().get_singleton_const_or_null<VideoServices>()->renderer;
            auto instance = it.get_component_or_null<MeshInstance2DComponent>();

            if (!instance->internal_handle)
                instance->internal_handle = renderer->canvas_item_create();

            if (instance->mesh) {
                // no need to install the mesh

                if (instance->mesh->get_vertex_stride() != sizeof( Vertex2D ))
                    return;

                const auto layers = instance->mesh->get_layers();
                if (instance->layer_index >= layers.size())
                    return;

                const auto verts        = instance->mesh->get_vertices( instance->layer_index );
                const auto indices      = instance->mesh->get_indices( instance->layer_index );
                const size_t vert_count = verts.size() / sizeof( Vertex2D );
                if (vert_count == 0 || indices.empty())
                    return;

                renderer->canvas_item_add_triangles(
                    instance->internal_handle,
                    Span<const Vertex2D>( reinterpret_cast<const Vertex2D*>( verts.data() ), vert_count ), indices
                );
            }
        } );

    scene.get_ecs()
        .system( "SceneVideoPlugin_Mesh2D_Draw" )
        .with<MeshInstance2DComponent>()
        .with<Transform2DComponent>()
        .in( EcsSystemPhase::POST_UPDATE )
        .each( [&scene]( EcsIterState& it ) {
            auto renderer = it.world().get_singleton_const_or_null<VideoServices>()->renderer;
            auto instance = it.get_component_or_null<MeshInstance2DComponent>();
            auto xform    = it.get_component_or_null<Transform2DComponent>();

            if (!instance->internal_handle || !instance->mesh)
                return;

            // no need to install the mesh

            Ref<Material> material = instance->mesh->get_material();
            if (auto* override_mat = it.get_entity_component<MaterialOverrideComponent>();
                override_mat && override_mat->override_mesh_material) {
                material = override_mat->material;
            }

            NC_VERIFY( scene.get_app_ctx() );
            const RID material_rid = material ? material->install( *scene.get_app_ctx() ) : RID();
            if (!material_rid)
                return;

            renderer->canvas_item_set_transform( instance->internal_handle, xform->global );
            renderer->canvas_item_set_material( instance->internal_handle, material_rid );
            renderer->canvas_item_draw( instance->internal_handle, instance->z_order );
        } );

    scene.get_ecs()
        .observer( "SceneVideoPlugin_Mesh2D_Cleanup" )
        .on<MeshInstance2DComponent>( ecs::ON_REMOVE )
        .each( []( EcsIterState& it ) {
            auto renderer = it.world().get_singleton_const_or_null<VideoServices>()->renderer;
            auto instance = it.get_component_or_null<MeshInstance2DComponent>();

            if (instance->internal_handle)
                renderer->free( instance->internal_handle );
        } );

    scene.get_ecs()
        .system( "SceneVideoPlugin_BeginFrame" )
        .with<VideoServices>()
        .in( EcsSystemPhase::POST_FRAME )
        .order( 0 )
        .run( []( EcsIterState& it ) {
            it.get_component_or_null<VideoServices>()->renderer->prepare_frame( static_cast<float>( it.delta_time() ) );
        } );

    scene.get_ecs()
        .observer( "SceneVideoPlugin_Camera_Init" )
        .on<CameraComponent>( ecs::ON_SET )
        .each( []( EcsIterState& it ) {
            auto renderer = it.world().get_singleton_const_or_null<VideoServices>()->renderer;
            auto cam      = it.get_component_or_null<CameraComponent>();

            auto primary_swapchain = renderer->swapchain_get_primary();
            if (cam->render_to_screen && primary_swapchain) {
                auto screen_size  = renderer->swapchain_get_size( primary_swapchain );
                cam->display_rect = Rect2i( 0, 0, screen_size.x, screen_size.y );
            }

            if (cam->display_rect.has_area()) {
                if (!cam->render_texture) {
                    cam->render_texture = renderer->texture_render_create(
                        cam->display_rect.size(), gfx::TextureFormat::RGBA8_UNORM_SRGB
                    );
                }
                if (!cam->depth_texture) {
                    cam->depth_texture =
                        renderer->texture_render_create( cam->display_rect.size(), gfx::TextureFormat::D32_FLOAT );
                }
            }

            if (!cam->source) {
                cam->source = renderer->camera_create();
                NC_LOG_DEBUG_C(
                    log::ECS, "NEW camera RID={} render_to_screen={}, display_rect={}", cam->source.value,
                    cam->render_to_screen, cam->display_rect
                );
            }
        } );

    scene.get_ecs()
        .system( "SceneVideoPlugin_Camera_Update" )
        .with<CameraComponent, Transform3DComponent>()
        .in( EcsSystemPhase::UPDATE )
        .each( []( EcsIterState& it ) {
            auto renderer = it.world().get_singleton_const_or_null<VideoServices>()->renderer;
            auto cam      = it.get_component_or_null<CameraComponent>();
            auto xform    = it.get_component_or_null<Transform3DComponent>();

            auto primary_swapchain = renderer->swapchain_get_primary();
            if (cam->render_to_screen && primary_swapchain) {
                auto screen_size = renderer->swapchain_get_size( primary_swapchain );
                const Rect2i screen_rect( 0, 0, screen_size.x, screen_size.y );
                if (screen_rect.size() != cam->display_rect.size()) {
                    if (cam->render_texture) {
                        renderer->free( cam->render_texture );
                        cam->render_texture = 0;
                    }
                    if (cam->depth_texture) {
                        renderer->free( cam->depth_texture );
                        cam->depth_texture = 0;
                    }
                    cam->display_rect = screen_rect;
                    NC_LOG_DEBUG_C(
                        log::ECS, "camera targets recreated for rect={}x{} textures={} Source={}", cam->display_rect.w,
                        cam->display_rect.h, cam->render_texture.value, cam->source.value
                    );
                    if (cam->display_rect.has_area()) {
                        cam->render_texture = renderer->texture_render_create(
                            cam->display_rect.size(), gfx::TextureFormat::RGBA8_UNORM_SRGB
                        );
                        cam->depth_texture =
                            renderer->texture_render_create( cam->display_rect.size(), gfx::TextureFormat::D32_FLOAT );
                    }
                }
            }

            if (cam->source) {
                renderer->camera_set_transform( cam->source, xform->global );
                renderer->camera_set_projection( cam->source, cam->field_of_view, cam->z_near, cam->z_far );
                renderer->camera_set_display_size( cam->source, cam->display_rect.size() );
            }
        } );

    scene.get_ecs()
        .observer( "SceneVideoPlugin_Camera_Cleanup" )
        .on<CameraComponent>( ecs::ON_REMOVE )
        .each( []( EcsIterState& it ) {
            auto renderer = it.world().get_singleton_const_or_null<VideoServices>()->renderer;
            auto cam      = it.get_component_or_null<CameraComponent>();
            if (cam->render_texture)
                renderer->free( cam->render_texture );
            if (cam->depth_texture)
                renderer->free( cam->depth_texture );
        } );

    scene.get_ecs()
        .system( "SceneVideoPlugin_Camera_Render" )
        .with<CameraComponent>()
        .in( EcsSystemPhase::POST_FRAME )
        .order( 10 )
        .each( []( EcsIterState& it ) {
            auto renderer = it.world().get_singleton_const_or_null<VideoServices>()->renderer;
            auto cam      = it.get_component_or_null<CameraComponent>();

            renderer->render_view( {
                .color_texture = cam->render_texture,
                .depth_texture = cam->depth_texture,
                .rectangle     = cam->display_rect,
                .camera        = cam->source,
                .draw_canvas   = cam->draw_canvas,
            } );

            // blit offscreen color to swapchain for final display.
            if (cam->render_to_screen)
                renderer->texture_blit( cam->render_texture );
        } );

    scene.get_ecs()
        .system( "SceneVideoPlugin_EndFrame" )
        .with<VideoServices>()
        .in( EcsSystemPhase::POST_FRAME )
        .order( 20 )
        .run( []( EcsIterState& it ) {
            // off to the graphics driver.
            it.get_component_or_null<VideoServices>()->renderer->present();
        } );

    scene.add_startup( [window_svc, &scene] {
        auto display_settings = window_svc->get_settings();
        scene.get_ecs()
            .entity( "MainWindow" )
            .add<MainWindowTag>()
            .add<WindowComponent>( WindowComponent{
                .swapchain        = 0, // will be created by the window init system above.
                .title            = scene.get_app_ctx()->app_desc.name,
                .resolution       = Vec2i( display_settings.size_width, display_settings.size_height ),
                .mode             = display_settings.mode,
                .visible          = true,
                .pixels_per_meter = display_settings.pixels_per_meter
            } )
            .build();
    } );
}

void register_inputs_plugin( Scene& scene )
{
    auto inputs_svc = scene.get_app_ctx()->services.resolve<InputService>();

    inputs_svc->action_bind_event( InputService::FORWARD_ACTION_NAME, KeyEvent{ .key = Key::W } );
    inputs_svc->action_bind_event( InputService::BACKWARD_ACTION_NAME, KeyEvent{ .key = Key::S } );
    inputs_svc->action_bind_event( InputService::LEFT_ACTION_NAME, KeyEvent{ .key = Key::A } );
    inputs_svc->action_bind_event( InputService::RIGHT_ACTION_NAME, KeyEvent{ .key = Key::D } );
    inputs_svc->action_bind_event( InputService::UP_ACTION_NAME, KeyEvent{ .key = Key::SPACE } );
    inputs_svc->action_bind_event( InputService::DOWN_ACTION_NAME, KeyEvent{ .key = Key::SHIFT } );

    inputs_svc->action_register( "G_LeftRoll" );
    inputs_svc->action_register( "G_RightRoll" );
    inputs_svc->action_bind_event( "G_LeftRoll", KeyEvent{ .key = Key::Q } );
    inputs_svc->action_bind_event( "G_RightRoll", KeyEvent{ .key = Key::E } );

    scene.get_ecs()
        .system( "SceneInputPlugin_Update" )
        .with<IoServices>()
        .in( EcsSystemPhase::PRE_UPDATE )
        .run( []( EcsIterState& it ) {
            auto io = it.get_component_or_null<IoServices>();
            io->inputs->update();
        } );

    scene.get_ecs()
        .system( "SceneInputPlugin_InputComponent_KeyController" )
        .with<InputComponent>()
        .in( EcsSystemPhase::PRE_UPDATE )
        .each( []( EcsIterState& it ) {
            auto io    = it.world().get_singleton_const_or_null<IoServices>();
            auto input = it.get_component_or_null<InputComponent>();

            input->direction.zero();

            Vec2f xz = io->inputs->action_get_vector(
                InputService::LEFT_ACTION_NAME, InputService::RIGHT_ACTION_NAME, InputService::BACKWARD_ACTION_NAME,
                InputService::FORWARD_ACTION_NAME
            );
            float y = io->inputs->action_get_axis( InputService::DOWN_ACTION_NAME, InputService::UP_ACTION_NAME );
            input->direction = Vec3f( -xz.x, -y, xz.y ); // (-LeftRight, -UpDown, ForwardBackward)

            float r                = io->inputs->action_get_axis( "G_LeftRoll", "G_RightRoll" );
            input->angular_delta.z = -r;
        } );

    scene.get_ecs()
        .system( "SceneInputPlugin_InputComponent_MouseController" )
        .with<InputComponent>()
        .in( EcsSystemPhase::PRE_UPDATE )
        .each( []( EcsIterState& it ) {
            auto io    = it.world().get_singleton_const_or_null<IoServices>();
            auto vid   = it.world().get_singleton_const_or_null<VideoServices>();
            auto input = it.get_component_or_null<InputComponent>();

            input->is_mouse_captured =
                io->inputs->is_ui_mouse_captured() ||
                !vid->window->window_get_relative_mouse_mode( vid->window->get_main_window_id() );

            // per-frame deltas
            auto md                = io->inputs->get_mouse_delta();
            auto wheel             = io->inputs->get_mouse_wheel();
            auto dt                = static_cast<float>( it.delta_time() );
            float inv_dt           = ( dt > 0.0f ) ? ( 1.0f / dt ) : 0.0f;
            input->angular_delta.x = -md.x * inv_dt;
            input->angular_delta.y = -md.y * inv_dt;
            input->mouse_wheel     = wheel * inv_dt;
        } );

    scene.get_ecs()
        .system( "SceneInputPlugin_MouseVisibilityHandler" )
        .with<CameraComponent, ActiveCameraTag>()
        .in( EcsSystemPhase::UPDATE )
        .each( []( EcsIterState& it ) {
            auto vid = it.world().get_singleton_const_or_null<VideoServices>();
            auto io  = it.world().get_singleton_const_or_null<IoServices>();
            auto cam = it.get_component_or_null<CameraComponent>();

            if (!cam->allow_mouse_capture) {
                cam->mouse_captured = false;
                return;
            }

            auto win_id = vid->window->get_main_window_id();

            bool prev_captured = cam->mouse_captured;
            auto rmb_clicked   = io->inputs->is_mouse_button_pressed( ButtonIndex::RIGHT );
            if (io->inputs->is_key_pressed( Key::ESC )) {
                cam->mouse_captured = false;
            } else if (rmb_clicked && !io->inputs->is_ui_mouse_captured()) {
                cam->mouse_captured = !cam->mouse_captured;
            }
            vid->window->window_set_relative_mouse_mode( win_id, cam->mouse_captured );

            if (prev_captured && !cam->mouse_captured) {
                // confine to center when relative mode ends.
                auto win_res = vid->window->window_get_resolution( win_id );
                vid->window->window_set_mouse_position(
                    win_id, Vec2f( static_cast<float>( win_res.x ), static_cast<float>( win_res.y ) ) / 2
                );
            }
        } );
}

void NCAPI register_debug_plugin( Scene& scene )
{
    // TODO: figure out what this should do
}

} // namespace nc
