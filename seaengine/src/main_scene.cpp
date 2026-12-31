// Copyright (C) 2026 Ahmad Ghalib Athariq <alib.athariq@gmail.com>
// This file is subject to the license terms in the LICENSE file
// found in the top-level directory of this distribution.
// File: main_scene.cpp

#include "main_scene.h"

#include <algorithm>

#include <ncore/app_context.h>
#include <ncore/random.h>
#include <ncore/runtime/components.h>
#include <ncore/runtime/ecs/ecs_events.h>
#include <ncore/runtime/ecs/ecs_system.h>
#include <ncore/runtime/resources/environment_map.h>
#include <ncore/runtime/resources/material.h>
#include <ncore/runtime/resources/mesh.h>
#include <ncore/runtime/resources/shader.h>
#include <ncore/services/resource_loader.h>
#include <ncore/utils/command_line_parser.h>
#include <ncore/utils/config.h>

#include "components.h"
#include "renderer/compositor.h"
#include "video_plugin.h"

#include <editor/editor_bootstrap.h>
#include <water/water_mesh.h>
#include <water/wave_cascade_params.h>

void MainScene::on_ready()
{
    Scene::on_ready();

    _loader = get_app_ctx()->services.resolve<nc::ResourceLoader>();
    _rd     = get_app_ctx()->services.resolve<nc::RenderDevice>();
    NC_VERIFY( _loader );
    NC_VERIFY( _rd );

    _compositor = std::make_unique<Compositor>( *_rd );

    register_video_plugin( *this, _compositor.get() );
    create_post_process();
    get_ecs().finalize_ordering();

    root_3d = root()->create_child( "Root3D" );
    root_3d->add_component<Transform3DComponent>();

    root_2d = root()->create_child( "Root2D" );
    root_2d->add_component<Transform2DComponent>();

    Ref<Material> fade_material;
    auto fade_shader = _loader->load<MaterialShader>( "data/shaders/ui/screen_fade.slang" );
    if (fade_shader) {
        fade_material = Ref<Material>::create();
        fade_material->set_shader( fade_shader );
    }
    auto screenfade_quad = Ref<QuadMesh2d>::create();
    screenfade_quad->set_material( fade_material );

    auto screen_fade = root_2d->create_child( "ScreenFader" );
    screen_fade->add_component<Transform2DComponent>();
    screen_fade->add_component<MeshInstance2DComponent>(
        MeshInstance2DComponent{ .mesh = screenfade_quad, .z_order = 0xFFFFFFFFu }
    );
    screen_fade->add_component<ScreenFadeComponent>( ScreenFadeComponent{
        .fade = fade_material ? 1.0f : 0.0f,
    } );

    get_ecs()
        .system( "MainScene_ScreenFade" )
        .with<Transform2DComponent, MeshInstance2DComponent, ScreenFadeComponent>()
        .in( EcsSystemPhase::PRE_UPDATE )
        .each( []( EcsIterState& it ) {
            auto rs    = it.world().get_singleton_const_or_null<RenderState>();
            auto xform = it.get_component_or_null<Transform2DComponent>();
            auto mesh  = it.get_component_or_null<MeshInstance2DComponent>();
            auto fade  = it.get_component_or_null<ScreenFadeComponent>();

            if (!fade || fade->fade <= 0.0f)
                return;
            if (!rs || !rs->compositor)
                return;

            const RID swapchain = rs->compositor->swapchain_get_primary();
            if (!swapchain)
                return;
            const Vec2i size = rs->compositor->swapchain_get_size( swapchain );
            if (size.x <= 1 || size.y <= 1)
                return;

            const float w   = static_cast<float>( size.x );
            const float h   = static_cast<float>( size.y );
            xform->scale    = Vec2f( w, h );
            xform->position = Vec2f( w * 0.5f, h * 0.5f );

            if (fade->duration <= 0.0f) {
                fade->fade = 0.0f;
                return;
            }

            // smoothstep on elapsed time.
            fade->elapsed += static_cast<float>( it.delta_time() );
            const float u = std::clamp( fade->elapsed / fade->duration, 0.0f, 1.0f );
            const float s = u * u * ( 3.0f - 2.0f * u );
            fade->fade    = 1.0f - s;

            auto material = mesh->mesh ? mesh->mesh->get_material() : Ref<Material>();
            if (!material)
                return;
            material->set_param( "color", fade->color );
            material->set_param( "fade", fade->fade );
        } );

    auto main_camera = root_3d->create_child( "MainCamera" );
    main_camera->add_component<ActiveCameraTag>();
    main_camera->add_component<Transform3DComponent>( Transform3DComponent{
        .translation = Vec3f( 0, 60, 0 ),
        .rotation    = Quaternion( -60.0f, Vec3f::up() ) * Quaternion( -25.0f, Vec3f::right() )
    } );
    main_camera->add_component<CameraComponent>( CameraComponent{ .z_near = 0.1f, .z_far = 2500000.0f } );
    main_camera->add_component<InputComponent>();
    main_camera->add_component<PlayerFlyCamComponent>();

    get_ecs()
        .system( "Flycam_Mover" )
        .with<ActiveCameraTag, Transform3DComponent, CameraComponent, InputComponent, PlayerFlyCamComponent>()
        .in( EcsSystemPhase::UPDATE )
        .each( []( EcsIterState& it ) {
            auto xform  = it.get_component_or_null<Transform3DComponent>();
            auto input  = it.get_component_or_null<InputComponent>();
            auto flycam = it.get_component_or_null<PlayerFlyCamComponent>();

            auto dt = static_cast<float>( it.delta_time() );

            float yaw_amount    = input->angular_delta.x * flycam->mouse_sensitivity * dt;
            float pitch_amount  = input->angular_delta.y * flycam->mouse_sensitivity * dt;
            float roll_amount   = input->angular_delta.z * flycam->roll_rate * dt;
            float scroll_amount = input->mouse_wheel.y;

            if (input->is_mouse_captured) {
                scroll_amount = 0.0f;
                yaw_amount    = 0.0f;
                pitch_amount  = 0.0f;
            }

            const float speed_shift = scroll_amount * flycam->speed_shift_rate * dt;
            const float new_speed   = std::clamp( flycam->speed + speed_shift, flycam->min_speed, flycam->max_speed );
            flycam->delta_speed     = new_speed - flycam->speed;
            flycam->speed           = new_speed;

            xform->translation += xform->rotation * input->direction * flycam->speed * dt;

            // 6DOF camera rotation.
            // NOTE: suffers from the so called "holonomy" where if you
            // try to yaw-pitch in a circular manner, then the camera
            // gets tilted ever so slightly
            // Quaternion yaw( input->angular_delta.x * dt, Vec3f::up() );
            // Quaternion pitch( input->angular_delta.y * dt, Vec3f::right() );
            // Quaternion roll( input->angular_delta.z * dt, Vec3f::forward() );
            // xform->rotation          = xform->rotation * roll * yaw * pitch;

            // i can't get the above working correctly without unwanted roll
            // so have the one below for now...

            // FPS-style cam

            // yaw around *world* up
            Quaternion yaw( yaw_amount, Vec3f::up() );
            xform->rotation = yaw * xform->rotation;

            // pitch around *local* right
            Quaternion pitch( pitch_amount, Vec3f::right() );
            xform->rotation = xform->rotation * pitch;

            // this roll is useless as it is ignored by the world-up yaw,
            // need to find another solution
            if (!math::is_equal_approx( roll_amount, 0 )) {
                Quaternion roll( roll_amount, Vec3f::forward() );
                xform->rotation = xform->rotation * roll;
            }

            // good practice
            xform->rotation = Quaternion::normalize( xform->rotation );
        } );

    create_environment();
    create_water( main_camera );
    create_reference_object();

    editor_mode = get_app_ctx()->args->get_bool( "editor" );
    if (editor_mode) {
        sea::editor::bootstrap_editor( *this );
    }
}

MainScene::~MainScene()
{
    unregister_video_plugin( *this );
}

void MainScene::on_exit()
{
    if (editor_mode) {
        sea::editor::shutdown_editor( *this );
    }
    if (wave_gen.get_initialized()) {
        if (_rd)
            wave_gen.shutdown( *_rd );
    }
    Scene::on_exit();
}

nc::Node* MainScene::get_root_3d() const
{
    return root_3d;
}

nc::Node* MainScene::get_root_2d() const
{
    return root_2d;
}

//------------------------------------------------------------------------------

void MainScene::create_environment()
{
    auto& app_cfg = get_app_ctx()->config;

    environment_map = _loader->load<EnvironmentMap>( "data/images/kloppenheim_01_puresky_4k.hdr" );
    NC_FAIL_MSG_RET( environment_map, "Failed to load environment map" );

    auto shader   = _loader->load<MaterialShader>( "data/shaders/materials/skybox.slang" );
    auto material = Ref<Material>::create();
    material->set_shader( shader );
    material->set_param( "sky_radiance", environment_map->get_radiance_rid() );
    auto sh = environment_map->get_irradiance_sh();
    material->set_param( "sky_sh", TypedVar::from_array( TypeDB::get()->find<Vec3f>(), sh.data(), sh.size() ) );
    material->set_param( "sky_exposure", app_cfg->get_float( "Water.sky_exposure", 1.0f ) );
    material->set_param( "fog_sky_height", app_cfg->get_float( "Water.fog_sky_height", 0.12f ) );
    material->set_param( "deep_color", app_cfg->get_color( "Water.deep_color", Color( 4, 22, 32, 255 ) ) );

    constexpr Array<Vertex3D, 8> box_verts    = { Vertex3D{ -1.0f, -1.0f, -1.0f }, Vertex3D{ -1.0f, 1.0f, -1.0f },
                                                  Vertex3D{ 1.0f, 1.0f, -1.0f },   Vertex3D{ 1.0f, -1.0f, -1.0f },
                                                  Vertex3D{ -1.0f, -1.0f, 1.0f },  Vertex3D{ -1.0f, 1.0f, 1.0f },
                                                  Vertex3D{ 1.0f, 1.0f, 1.0f },    Vertex3D{ 1.0f, -1.0f, 1.0f } };
    constexpr Array<uint32_t, 36> box_indices = {
        // Front (z = -1)
        0, 1, 2, 0, 2, 3,
        // Back (z = +1)
        4, 7, 6, 4, 6, 5,
        // Left (x = -1)
        0, 4, 1, 1, 4, 5,
        // Right (x = +1)
        2, 6, 3, 3, 6, 7,
        // Top (y = +1)
        1, 5, 2, 2, 5, 6,
        // Bottom (y = -1)
        0, 3, 4, 3, 7, 4
    };

    auto mesh = Ref<Mesh>::create(
        MeshDesc{
            .vertices = Blob(
                reinterpret_cast<std::byte const*>( box_verts.data() ),
                reinterpret_cast<std::byte const*>( box_verts.data() + box_verts.size() )
            ),
            .indices       = DynamicArray<uint32_t>( box_indices.data(), box_indices.data() + box_indices.size() ),
            .vertex_stride = sizeof( Vertex3D ),
            .material      = material
        }
    );

    auto skybox = root_3d->create_child( "Skybox" );
    skybox->add_component<Transform3DComponent>(
        Transform3DComponent{ .translation = Vec3f(), .rotation = Quaternion::identity(), .scale = Vec3f( 80, 80, 80 ) }
    );
    skybox->add_component<MeshInstanceComponent>( MeshInstanceComponent{ .mesh = mesh } );
}

struct CascadeDefaults {
    float tile_x;
    float tile_y;
    float wind;
    float wind_dir;
    float fetch;
    float swell;
    float spread;
    float detail;
    float whitecap;
    float foam;
    float disp;
    float norm;
};

static constexpr int CASCADE_PRESET_COUNT = 4;

static constexpr CascadeDefaults CASCADE_DEFAULTS[CASCADE_PRESET_COUNT] = {
    { 4000.0f, 4600.0f, 35.0f, 25.0f, 675.0f, 0.8f, 0.286f, 1.0f, 0.5f, 4.312f, 1.0f, 1.0f },
    { 1100.0f, 1300.0f, 5.0f, 15.0f, 175.0f, 0.8f, 0.4f, 1.0f, 0.5f, 0.0f, 0.3f, 1.0f },
    { 293.0f, 347.0f, 4.0f, 20.0f, 50.0f, 0.8f, 0.4f, 1.0f, 0.25f, 3.0f, 0.15f, 0.25f },
    { 115.0f, 100.0f, 8.0f, 32.0f, 25.0f, 0.8f, 0.4f, 1.0f, 0.25f, 3.0f, 0.5f, 0.25f },
};

static const nc::Vec2i CASCADE_SEEDS[CASCADE_PRESET_COUNT] = {
    { 1234, 5678 }, { 9991, 4242 }, { 31337, 4242 }, { 27182, 31415 }
};

/**
 * @brief Mirror the cascade parameters onto the water material's uniforms.
 */
static void apply_cascade_params( const WaterSimComponent& p_sim, nc::Ref<nc::Material> p_material )
{
    // GPU-side layout is float4 per cascade: tile_length.xy, displacement, normal.
    nc::Vec4f scales[WaterSimComponent::MAX_CASCADES] = {};
    for (int i = 0; i < p_sim.cascade_count; ++i) {
        const auto& c      = p_sim.cascades[i];
        const float tile_x = std::max( c.scale.tile_length.x, 1e-3f );
        const float tile_y = std::max( c.scale.tile_length.y, 1e-3f );
        scales[i] = nc::Vec4f( 1.0f / tile_x, 1.0f / tile_y, c.scale.displacement_scale, c.scale.normal_scale );
    }
    p_material->set_param( "num_cascades", static_cast<unsigned int>( p_sim.cascade_count ) );
    p_material->set_param( "map_scales", nc::TypedVar::from_array( scales ) );
    p_material->set_param( "cascade_fade_start", p_sim.cascade_fade_start );
    p_material->set_param( "cascade_fade_end", p_sim.cascade_fade_end );
}

void MainScene::create_water( nc::Node* p_camera )
{
    NC_VERIFY( p_camera );
    NC_FAIL_MSG_RET( environment_map, "Environment map must be created before water" );

    get_ecs()
        .observer( "WaterSim_OnSet" )
        .on<WaterSimComponent>( nc::ecs::ON_SET )
        .each( [this]( nc::EcsIterState& it ) {
            auto sim = it.get_component_or_null<WaterSimComponent>();
            if (!sim)
                return;

            sim->cascade_count = std::clamp( sim->cascade_count, 1, CASCADE_PRESET_COUNT );
            for (int i = 0; i < sim->cascade_count; i++) {
                sim->cascades[i].should_generate_spectrum = true;
            }

            // GPU resources are sized for the cascade count at init time. If the
            // inspector changes the count, rebuild them and rebind the material.
            const bool cascade_count_changed =
                wave_gen.get_initialized() &&
                static_cast<uint32_t>( sim->cascade_count ) != wave_gen.get_num_cascades();
            if (cascade_count_changed) {
                wave_gen.init_gpu(
                    *_rd, *this, WaveGenerator::DEFAULT_MAP_SIZE, static_cast<uint32_t>( sim->cascade_count )
                );
            }

            if (sim->material) {
                if (cascade_count_changed) {
                    sim->material->set_param( "displacement_map", wave_gen.get_displacement_map() );
                    sim->material->set_param( "normal_map", wave_gen.get_normal_map() );
                    sim->material->set_param( "map_size", static_cast<float>( wave_gen.get_map_size() ) );
                }
                apply_cascade_params( *sim, sim->material );
            }
        } );

    auto& app_cfg                = get_app_ctx()->config;
    const int requested_cascades = app_cfg->get_int( "Water.cascade_count", CASCADE_PRESET_COUNT );
    const int cascade_count      = std::clamp( requested_cascades, 1, CASCADE_PRESET_COUNT );
    auto node                    = get_root_3d()->create_child( "WaterSim" );
    node->add_component<WaterSimComponent>( WaterSimComponent{ .cascade_count = cascade_count } );
    auto water_sim = node->get_component_or_null<WaterSimComponent>();

    water_sim->cascade_fade_start = app_cfg->get_float( "Water.cascade_fade_start", 2.0f );
    water_sim->cascade_fade_end   = app_cfg->get_float( "Water.cascade_fade_end", 10.0f );

    for (int i = 0; i < water_sim->cascade_count; ++i) {
        const auto& d         = CASCADE_DEFAULTS[i];
        const nc::String base = nc::String( std::format( "Water.Cascade{}", i ) );

        auto& c            = water_sim->cascades[i];
        c                  = {};
        const float tile_x = std::max(
            app_cfg->get_float( base + ".tile_length_x", app_cfg->get_float( base + ".tile_length", d.tile_x ) ), 1.0f
        );
        const float tile_y = std::max(
            app_cfg->get_float( base + ".tile_length_y", app_cfg->get_float( base + ".tile_length", d.tile_y ) ), 1.0f
        );
        c.scale.tile_length        = { tile_x, tile_y };
        c.scale.displacement_scale = app_cfg->get_float( base + ".displacement_scale", d.disp );
        c.scale.normal_scale       = app_cfg->get_float( base + ".normal_scale", d.norm );
        c.wind_speed               = std::max( app_cfg->get_float( base + ".wind_speed", d.wind ), 0.1f );
        c.wind_direction_deg       = app_cfg->get_float( base + ".wind_direction", d.wind_dir );
        c.fetch_length_km          = std::max( app_cfg->get_float( base + ".fetch_length", d.fetch ), 0.1f );
        c.swell                    = std::max( app_cfg->get_float( base + ".swell", d.swell ), 0.0f );
        c.spread                   = std::clamp( app_cfg->get_float( base + ".spread", d.spread ), 0.0f, 1.0f );
        c.detail                   = std::clamp( app_cfg->get_float( base + ".detail", d.detail ), 0.0f, 1.0f );
        c.whitecap                 = std::clamp( app_cfg->get_float( base + ".whitecap", d.whitecap ), 0.0f, 1.0f );
        c.foam_amount              = std::max( app_cfg->get_float( base + ".foam_amount", d.foam ), 0.0f );
        c.spectrum_seed = Vec2i( nc::Random::rand_int( -10000, 10000 ), nc::Random::rand_int( -10000, 10000 ) );
        c.time          = 120.0f + 3.14159265f * static_cast<float>( i );
    }

    // map_size must match MAX_MAP_SIZE in fft_compute/transpose/fft_unpack.slang.
    wave_gen.init_gpu( *_rd, *this, WaveGenerator::DEFAULT_MAP_SIZE, water_sim->cascade_count );

    NC_LOG_INFO(
        "Water sim registered ({}x{}, {} cascades)", wave_gen.get_map_size(), wave_gen.get_map_size(),
        wave_gen.get_num_cascades()
    );

#ifdef DEBUG
    // SAVE PERFORMANCE DURING DEBUGGING
    water_sim->cascade_count = 2;
#endif

    node->notify_changed<WaterSimComponent>();

    get_ecs()
        .system( "WaterSim_Updater" )
        .with<WaterSimComponent>()
        .in( nc::EcsSystemPhase::UPDATE )
        .each( [&]( nc::EcsIterState& it ) {
            auto sim = it.get_component_or_null<WaterSimComponent>();

            if (wave_gen.get_initialized() && _rd) {
                wave_gen.update(
                    *_rd, static_cast<float>( it.delta_time() ) * sim->time_scale,
                    { sim->cascades, static_cast<size_t>( sim->cascade_count ) }
                );
            }
        } );

    NC_ASSERT( wave_gen.get_initialized() );

    auto shader   = _loader->load<MaterialShader>( "data/shaders/water/water.slang" );
    auto material = Ref<Material>::create();
    material->set_shader( shader );
    material->set_param( "displacement_map", wave_gen.get_displacement_map() );
    material->set_param( "normal_map", wave_gen.get_normal_map() );
    material->set_param( "sky_prefiltered", environment_map->get_prefiltered_rid() );
    material->set_param(
        "sky_prefilter_max_mip",
        static_cast<float>(
            environment_map->get_prefiltered_mip_count() > 0 ? environment_map->get_prefiltered_mip_count() - 1 : 0
        )
    );
    auto water_sh = environment_map->get_irradiance_sh();
    material->set_param(
        "sky_sh", TypedVar::from_array( TypeDB::get()->find<Vec3f>(), water_sh.data(), water_sh.size() )
    );
    material->set_param( "sky_exposure", app_cfg->get_float( "Water.sky_exposure", 1.0f ) );
    material->set_param( "water_color", app_cfg->get_color( "Water.water_color" ) );
    material->set_param( "foam_color", app_cfg->get_color( "Water.foam_color" ) );
    material->set_param( "scatter_color", app_cfg->get_color( "Water.scatter_color", Color( 8, 48, 58, 255 ) ) );
    material->set_param( "sss_intensity", app_cfg->get_float( "Water.sss_intensity", 1.0f ) );
    material->set_param( "roughness", app_cfg->get_float( "Water.roughness", 0.4f ) );
    material->set_param( "normal_strength", app_cfg->get_float( "Water.normal_strength", 1.0f ) );
    material->set_param( "env_strength", app_cfg->get_float( "Water.env_strength", 1.0f ) );
    foam_texture = _loader->load<Texture2d>( "data/images/sea_foam.png" );
    material->set_param( "foam_texture", foam_texture );
    material->set_param( "foam_tile_size", std::max( app_cfg->get_float( "Water.foam_tile_size", 24.0f ), 1.0e-3f ) );
    material->set_param(
        "foam_detail_strength", std::clamp( app_cfg->get_float( "Water.foam_detail_strength", 0.85f ), 0.0f, 1.0f )
    );
    material->set_param( "map_size", static_cast<float>( wave_gen.get_map_size() ) );
    material->set_param( "water_clarity", app_cfg->get_float( "Water.clarity", 0.55f ) );
    material->set_param( "absorption", app_cfg->get_vec3( "Water.absorption" ) );
    material->set_param( "fog_sky_height", app_cfg->get_float( "Water.fog_sky_height", 0.12f ) );
    const float morph_width = app_cfg->get_float( "Water.morph_transition_width", 0.1f );
    material->set_param( "morph_transition_width", morph_width );
    water_sim->material = material;

    const float base_spacing = app_cfg->get_float( "Water.base_spacing", 8 );
    const float far_extent   = app_cfg->get_float( "Water.far_extent", 1.0e6f );
    _water_mesh              = create_water_clipmap(
        WaterMeshDesc{
            .cells             = static_cast<uint32_t>( app_cfg->get_int( "Water.cells", 64 ) ),
            .levels            = static_cast<uint32_t>( app_cfg->get_int( "Water.levels", 0 ) ),
            .base_spacing      = base_spacing,
            .horizon           = app_cfg->get_float( "Water.horizon", 450000.0f ),
            .far_extent        = far_extent,
            .chunk_cells       = static_cast<uint32_t>( app_cfg->get_int( "Water.chunk_cells", 16 ) ),
            .center_refinement = static_cast<uint32_t>( app_cfg->get_int( "Water.center_refinement", 1 ) )
        }
    );
    _water_mesh->set_material( material );
    apply_cascade_params( *water_sim, material );

    // The water surface is a regular transparent spatial item; SpatialRenderer
    // draws it in the transparent pass over the opaque scene.
    auto plane = node->create_child( "WaterPlane" );
    plane->add_component<Transform3DComponent>( Transform3DComponent{
        .translation      = Vec3f(),
        .rotation         = Quaternion::identity(),
        .scale            = Vec3f( 1, 1, 1 ),
        .inherit_position = false, // global must be exactly the local transform
        .inherit_rotation = false,
        .inherit_scale    = false,
    } );
    plane->add_component<Constraints3DComponent>( Constraints3DComponent{
        .lock_position_x = false,
        .lock_position_y = true,
        .lock_position_z = false,
    } );
    plane->add_component<MeshInstanceComponent>( MeshInstanceComponent{ .mesh = _water_mesh } );
}

void MainScene::create_post_process()
{
    auto* app_ctx = get_app_ctx();
    if (!app_ctx || !app_ctx->config || !_loader || !_compositor)
        return;

    auto& cfg = app_ctx->config;

    auto load_shader = [this]( const char* p_path ) -> Ref<Shader> {
        auto shader = _loader->load<Shader>( p_path );
        if (!shader)
            NC_LOG_ERROR( "Post-process shader '{}' failed to load", p_path );
        return shader;
    };

    _post_fog_shader             = load_shader( "data/shaders/post/fog.slang" );
    _post_bloom_prefilter_shader = load_shader( "data/shaders/post/bloom_prefilter.slang" );
    _post_bloom_blur_shader      = load_shader( "data/shaders/post/bloom_blur.slang" );

    auto tonemap_shader = _loader->load<MaterialShader>( "data/shaders/post/tonemap.slang" );
    if (tonemap_shader) {
        _post_tonemap = Ref<Material>::create();
        _post_tonemap->set_shader( tonemap_shader );
    }

    _post_node = root()->create_child( "PostProcess" );
    _post_node->add_component<PostProcessComponent>();
    if (auto* settings = _post_node->get_component_or_null<PostProcessComponent>()) {
        settings->bloom_threshold = cfg->get_float( "Post.bloom_threshold", 1.0f );
        settings->bloom_knee      = cfg->get_float( "Post.bloom_knee", 0.5f );
        settings->bloom_radius    = cfg->get_float( "Post.bloom_radius", 1.5f );
        settings->bloom_intensity = cfg->get_float( "Post.bloom_intensity", 0.05f );
        settings->exposure        = cfg->get_float( "Post.exposure", 1.0f );
        settings->fog_enabled     = cfg->get_bool( "Post.fog_enabled", true );
        settings->fog_density     = cfg->get_float(
            "Post.fog_density", cfg->get_float( "Water.fog_density", 6.0e-5f )
        );
        settings->fog_falloff = cfg->get_float(
            "Post.fog_falloff", cfg->get_float( "Water.fog_falloff", 5.0e-4f )
        );
        settings->fog_ambient = cfg->get_color(
            "Post.fog_ambient", cfg->get_color( "Water.fog_ambient", Color( 165, 185, 195, 255 ) )
        );
    }

    auto refresh_post = [this]( nc::EcsIterState* ) {
        auto* ctx = get_app_ctx();
        if (!ctx || !_compositor)
            return;

        PostProcessDesc desc   = _post_desc;
        auto* settings         = _post_node ? _post_node->get_component_or_null<PostProcessComponent>() : nullptr;
        const bool node_active = _post_node && _post_node->get_active() && *_post_node->get_active();
        const bool component_enabled =
            settings && node_active && _post_node->is_component_enabled<PostProcessComponent>();
        desc.enabled       = component_enabled;
        desc.fog.enabled   = component_enabled && settings && settings->fog_enabled;
        if (component_enabled) {
            desc.bloom.threshold = settings->bloom_threshold;
            desc.bloom.knee      = settings->bloom_knee;
            desc.bloom.radius    = settings->bloom_radius;
            desc.fog.density     = settings->fog_density;
            desc.fog.falloff     = settings->fog_falloff;
            const nc::Vec4f ambient = settings->fog_ambient.to_linear();
            desc.fog.ambient        = nc::Vec3f( ambient.x, ambient.y, ambient.z );
            desc.fog.sky_exposure   = ctx->config ? ctx->config->get_float( "Water.sky_exposure", 1.0f ) : 1.0f;
            if (environment_map)
                desc.fog.sky_sh = environment_map->get_irradiance_sh();
            if (_post_tonemap) {
                _post_tonemap->set_param( "exposure", settings->exposure );
                _post_tonemap->set_param( "bloom_intensity", settings->bloom_intensity );
            }
        } else if (_post_tonemap) {
            _post_tonemap->set_param( "exposure", 1.0f );
            _post_tonemap->set_param( "bloom_intensity", 0.0f );
        }
        if (_post_fog_shader)
            desc.fog_shader = _post_fog_shader->install( *ctx );
        if (_post_bloom_prefilter_shader)
            desc.bloom_prefilter_shader = _post_bloom_prefilter_shader->install( *ctx );
        if (_post_bloom_blur_shader)
            desc.bloom_blur_shader = _post_bloom_blur_shader->install( *ctx );
        if (_post_tonemap)
            desc.tonemap_material = _post_tonemap->install( *ctx );

        _compositor->set_post_process( desc );
    };

    refresh_post( nullptr );

    get_ecs()
        .system( "MainScene_PostProcess" )
        .with<RenderState>()
        .in( EcsSystemPhase::POST_FRAME )
        .order( 5 )
        .run( [refresh_post]( nc::EcsIterState& it ) { refresh_post( &it ); } );
}

void MainScene::create_reference_object()
{
    auto& app_cfg = get_app_ctx()->config;

    auto shader = _loader->load<MaterialShader>( "data/shaders/materials/blinn_phong.slang" );
    if (!shader) {
        return;
    }

    auto make_material = [&shader]( const Color& p_color ) {
        auto material = Ref<Material>::create();
        material->set_shader( shader );
        material->set_param( "albedoColor", p_color );
        material->set_param( "roughness", 0.85f );
        material->set_param( "metallic", 0.0f );
        material->set_param( "specularColor", Vec3f( 0.08f, 0.08f, 0.08f ) );
        material->set_param( "specularity", 16.0f );
        return material;
    };

    const Ref<Material> white  = make_material( Color( 235, 235, 235, 255 ) );
    const Ref<Material> orange = make_material( Color( 230, 110, 30, 255 ) );
    const Ref<Material> red    = make_material( Color( 210, 40, 40, 255 ) );

    auto cube = Ref<CubeMesh>::create();
    cube->set_material( white );

    const Vec3f position    = app_cfg->get_vec3( "Reference.position", Vec3f( 230.0f, 0.0f, -150.0f ) );
    const float height      = std::max( app_cfg->get_float( "Reference.height", 100.0f ), 1.0f );
    const float band_height = std::clamp( app_cfg->get_float( "Reference.band_height", 5.0f ), 0.25f, height );
    const float width       = std::max( app_cfg->get_float( "Reference.width", 3.0f ), 0.1f );
    const int band_count    = std::max( static_cast<int>( height / band_height + 0.5f ), 1 );

    auto gauge = root_3d->create_child( "WaveReference" );
    gauge->add_component<Transform3DComponent>( Transform3DComponent{ .translation = position } );

    for (int i = 0; i < band_count; ++i) {
        const float y = -height * 0.5f + band_height * ( static_cast<float>( i ) + 0.5f );
        auto band     = gauge->create_child( std::format( "Band{}", i ).c_str() );
        band->add_component<Transform3DComponent>( Transform3DComponent{
            .translation = Vec3f( 0.0f, y, 0.0f ),
            .scale       = Vec3f( width * 0.5f, band_height * 0.5f, width * 0.5f ),
        } );
        band->add_component<MeshInstanceComponent>( MeshInstanceComponent{ .mesh = cube } );
        if (i % 2 != 0) {
            band->add_component<MaterialOverrideComponent>( MaterialOverrideComponent{
                .material               = orange,
                .override_mesh_material = true,
            } );
        }
    }

    auto sea_level = gauge->create_child( "MeanSeaLevel" );
    sea_level->add_component<Transform3DComponent>( Transform3DComponent{
        .translation = Vec3f( 0.0f, 0.0f, 0.0f ),
        .scale       = Vec3f( width, 0.2f, width ),
    } );
    sea_level->add_component<MeshInstanceComponent>( MeshInstanceComponent{ .mesh = cube } );
    sea_level->add_component<MaterialOverrideComponent>( MaterialOverrideComponent{
        .material               = red,
        .override_mesh_material = true,
    } );

    NC_LOG_INFO(
        "Wave reference gauge: {} bands, {:.1f} m tall, {:.1f} m bands at ({:.1f}, {:.1f}, {:.1f})", band_count, height,
        band_height, position.x, position.y, position.z
    );
}
