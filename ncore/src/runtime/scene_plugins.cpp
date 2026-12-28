// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: scene_plugins.cpp

#include "scene_plugins.h"

#include <ncore/application.h>
#include <ncore/io/input_event.h>
#include <ncore/services/operating_system_service.h>
#include <ncore/runtime/components.h>
#include <ncore/runtime/ecs/ecs_system.h>
#include <ncore/runtime/ecs/ecs_world.h>
#include <ncore/runtime/scene.h>
#include <ncore/services/input_service.h>
#include <ncore/services/resource_loader.h>
#include <ncore/utils/profiler.h>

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
}

void register_inputs_plugin( Scene& scene )
{
    auto inputs_svc = scene.get_app_ctx()->services.resolve<InputService>();
    auto window_svc = scene.get_app_ctx()->services.resolve<OperatingSystemService>();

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
        .with<GlobalState>()
        .in( EcsSystemPhase::PRE_UPDATE )
        .run( []( EcsIterState& it ) {
            const auto g = it.get_component_or_null<GlobalState>();
            const auto s = g->app_context->services.resolve<InputService>();
            s->update();
        } );

    scene.get_ecs()
        .system( "SceneInputPlugin_InputComponent_KeyController" )
        .with<InputComponent>()
        .in( EcsSystemPhase::PRE_UPDATE )
        .each( []( EcsIterState& it ) {
            const auto g = it.world().get_singleton_const_or_null<GlobalState>();
            const auto s = g->app_context->services.resolve<InputService>();
            auto input   = it.get_component_or_null<InputComponent>();

            input->direction.zero();

            Vec2f xz = s->action_get_vector(
                InputService::LEFT_ACTION_NAME, InputService::RIGHT_ACTION_NAME, InputService::BACKWARD_ACTION_NAME,
                InputService::FORWARD_ACTION_NAME
            );
            float y          = s->action_get_axis( InputService::DOWN_ACTION_NAME, InputService::UP_ACTION_NAME );
            input->direction = Vec3f( -xz.x, -y, xz.y ); // (-LeftRight, -UpDown, ForwardBackward)

            float r                = s->action_get_axis( "G_LeftRoll", "G_RightRoll" );
            input->angular_delta.z = -r;
        } );

    scene.get_ecs()
        .system( "SceneInputPlugin_InputComponent_MouseController" )
        .with<InputComponent>()
        .in( EcsSystemPhase::PRE_UPDATE )
        .each( [window_svc]( EcsIterState& it ) {
            const auto g = it.world().get_singleton_const_or_null<GlobalState>();
            const auto s = g->app_context->services.resolve<InputService>();
            auto input   = it.get_component_or_null<InputComponent>();

            input->is_mouse_captured = s->is_ui_mouse_captured() ||
                                       !window_svc->window_get_relative_mouse_mode( window_svc->get_main_window_id() );

            // per-frame deltas
            auto md                = s->get_mouse_delta();
            auto wheel             = s->get_mouse_wheel();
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
        .each( [window_svc]( EcsIterState& it ) {
            const auto g = it.world().get_singleton_const_or_null<GlobalState>();
            const auto s = g->app_context->services.resolve<InputService>();
            auto cam     = it.get_component_or_null<CameraComponent>();

            if (!cam->allow_mouse_capture) {
                cam->mouse_captured = false;
                return;
            }

            auto win_id = window_svc->get_main_window_id();

            bool prev_captured = cam->mouse_captured;
            auto rmb_clicked   = s->is_mouse_button_pressed( ButtonIndex::RIGHT );
            if (s->is_key_pressed( Key::ESC )) {
                cam->mouse_captured = false;
            } else if (rmb_clicked && !s->is_ui_mouse_captured()) {
                cam->mouse_captured = !cam->mouse_captured;
            }
            window_svc->window_set_relative_mouse_mode( win_id, cam->mouse_captured );

            if (prev_captured && !cam->mouse_captured) {
                // confine to center when relative mode ends.
                auto win_res = window_svc->window_get_resolution( win_id );
                window_svc->window_set_mouse_position(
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
