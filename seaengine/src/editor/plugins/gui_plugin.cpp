#include "gui_plugin.h"

#include <cstring>

#include <ncore/runtime/components.h>
#include <ncore/runtime/ecs/ecs_events.h>
#include <ncore/runtime/resources/font.h>
#include <ncore/runtime/scene.h>
#include <ncore/services/input_service.h>
#include <ncore/services/render_device.h>
#include <ncore/services/resource_loader.h>
#include <ncore/services/operating_system_service.h>

#include <editor/backends/imgui/imgui_style.h>
#include <editor/backends/imgui/imgui_utils.h>
#include <components.h>
#include <video_plugin.h>

namespace sea::editor {

namespace {

nc::AppContext* app_ctx_of( nc::EcsIterState& it )
{
    auto g = it.world().get_singleton_const_or_null<nc::GlobalState>();
    return g ? g->app_context : nullptr;
}

nc::OperatingSystemService* os_of( nc::EcsIterState& it )
{
    auto app = app_ctx_of( it );
    return app ? app->services.resolve<nc::OperatingSystemService>() : nullptr;
}

nc::InputService* inputs_of( nc::EcsIterState& it )
{
    auto app = app_ctx_of( it );
    return app ? app->services.resolve<nc::InputService>() : nullptr;
}

nc::ResourceLoader* resources_of( nc::EcsIterState& it )
{
    auto app = app_ctx_of( it );
    return app ? app->services.resolve<nc::ResourceLoader>() : nullptr;
}

nc::RenderDevice* render_device_of( nc::EcsIterState& it )
{
    auto app = app_ctx_of( it );
    return app ? app->services.resolve<nc::RenderDevice>() : nullptr;
}

Compositor* compositor_of( nc::EcsIterState& it )
{
    auto rs = it.world().get_singleton_const_or_null<RenderState>();
    return rs ? rs->compositor : nullptr;
}

} // namespace

void register_gui_plugin( nc::Scene& scene )
{
    scene.get_ecs().add_singleton<EditorGuiComponent>();

    scene.get_ecs()
        .system( "GuiPlugin_Init" )
        .with<EditorGuiComponent>()
        .in( nc::EcsSystemPhase::INIT )
        .order( 10 )
        .run( [&scene]( nc::EcsIterState& it ) {
            auto resources  = resources_of( it );
            auto compositor = compositor_of( it );
            auto state      = it.get_component_or_null<EditorGuiComponent>();
            if (!resources || !compositor)
                return;

            IMGUI_CHECKVERSION();
            state->imgui_ctx  = ImGui::CreateContext();
            ImGuiIO& imgui_io = ImGui::GetIO();
            imgui_io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
            imgui_io.BackendFlags |= ImGuiBackendFlags_HasMouseCursors | ImGuiBackendFlags_RendererHasVtxOffset |
                                     ImGuiBackendFlags_RendererHasTextures;
            // Fonts live in assets/fonts/*.ttf.bin, so they can only be handed to
            // ImGui from memory - the raw TTF no longer ships in the runtime tree.
            // The buffer must come from IM_ALLOC: ImGui frees it with IM_FREE (free),
            // while Blob allocates through NcAllocator/mimalloc outside ASAN.
            auto load_font = [&]( const char* p_path ) -> ImFont* {
                auto font = resources->load<nc::Font>( p_path );
                if (!font)
                    return nullptr;
                auto bytes = font->get_data();
                if (bytes.size() == 0)
                    return nullptr;
                void* buf = IM_ALLOC( bytes.size() );
                if (!buf)
                    return nullptr;
                std::memcpy( buf, bytes.data(), bytes.size() );
                return imgui_io.Fonts->AddFontFromMemoryTTF( buf, static_cast<int>( bytes.size() ) );
            };

            load_font( "data/fonts/SpaceGrotesk-SemiBold.ttf.nfnt" );
            load_font( "data/fonts/SpaceGrotesk-Regular.ttf.nfnt" );
            imgui_io.FontDefault = load_font( "data/fonts/SpaceGrotesk-Medium.ttf.nfnt" );
            if (imgui_io.Fonts->Fonts.empty())
                imgui_io.FontDefault = imgui_io.Fonts->AddFontDefault();

            for (int i = 0; i < ImGuiMouseCursor_COUNT; i++) {
                auto imgui_cursor               = static_cast<ImGuiMouseCursor>( i );
                auto cursor_type                = cursor_type_to_imgui_cursor( imgui_cursor );
                state->cursor_map[imgui_cursor] = cursor_type;
            }

            ImGui::SetCurrentContext( state->imgui_ctx );

            StyleColorsEditor();
            StyleSizesEditor();

            ImGuiStyle& style = ImGui::GetStyle();
            // https://github.com/ocornut/imgui/issues/8271#issuecomment-2564954070
            // Go through every colour and convert it to linear
            // This is because ImGui uses linear colours but we are using sRGB
            // This is a simple approximation of the conversion
            for (int i = 0; i < ImGuiCol_COUNT; i++) {
                /*float linear = (srgb <= 0.04045f) ? srgb / 12.92f : pow((srgb + 0.055f)
                 * / 1.055f, 2.4f);*/

                ImVec4& col = style.Colors[i];
                col.x       = col.x <= 0.04045f ? col.x / 12.92f : pow( ( col.x + 0.055f ) / 1.055f, 2.4f );
                col.y       = col.y <= 0.04045f ? col.y / 12.92f : pow( ( col.y + 0.055f ) / 1.055f, 2.4f );
                col.z       = col.z <= 0.04045f ? col.z / 12.92f : pow( ( col.z + 0.055f ) / 1.055f, 2.4f );
            }

            auto shader = resources->load<nc::MaterialShader>( "data/shaders/materials/editor_canvas.slang" );
            state->canvas_item = compositor->canvas().canvas_item_create();
            if (shader) {
                // The material owns its GPU instance; the component keeps it alive.
                state->canvas_material = nc::Ref<nc::Material>::create();
                state->canvas_material->set_shader( shader );
                NC_VERIFY( scene.get_app_ctx() );
                compositor->canvas().canvas_item_set_material(
                    state->canvas_item, state->canvas_material->install( *scene.get_app_ctx() )
                );
            }
        } );

    scene.get_ecs()
        .observer( "GuiPlugin_Cleanup" )
        .on<EditorGuiComponent>( nc::ecs::ON_REMOVE )
        .run( []( nc::EcsIterState& it ) {
            auto compositor = compositor_of( it );
            auto state      = it.get_component_or_null<EditorGuiComponent>();

            // The editor plugin may have already nulled the current context
            // during its own cleanup, so make the GUI context current again
            // before touching any ImGui global state.
            if (!state->imgui_ctx)
                return;

            ImGui::SetCurrentContext( state->imgui_ctx );

            ImGuiPlatformIO& io = ImGui::GetPlatformIO();
            for (ImTextureData* tex : io.Textures) {
                if (tex->BackendUserData && compositor) {
                    nc::RID rid( static_cast<uint64_t>( reinterpret_cast<uintptr_t>( tex->BackendUserData ) ) );
                    compositor->free( rid );
                }
                tex->BackendUserData = nullptr;
                tex->SetTexID( ImTextureID_Invalid );
                tex->SetStatus( ImTextureStatus_Destroyed );
            }

            if (state->canvas_item && compositor)
                compositor->free( state->canvas_item );

            state->canvas_material = nullptr;

            auto fonts = ImGui::GetIO().Fonts;
            NC_LOG_DEBUG_C( nc::log::GUI, "Destroying font atlas TexID={}", fonts->TexID.GetTexID() );
            fonts->Clear();

            NC_LOG_DEBUG_C( nc::log::GUI, "Destroying ImGui context" );
            ImGui::DestroyContext();
        } );

    scene.get_ecs()
        .system( "GuiPlugin_ProcessEvents" )
        .in( nc::EcsSystemPhase::PRE_FRAME )
        .with<EditorGuiComponent>()
        .run( []( nc::EcsIterState& it ) {
            auto inputs = inputs_of( it );
            auto os     = os_of( it );
            if (!inputs || !os)
                return;

            auto working_window = os->get_main_window_id();

            ImGuiIO& gio  = ImGui::GetIO();
            auto vp       = ImGui::GetMainViewport();
            gio.DeltaTime = static_cast<float>( it.delta_time() );

            const bool accepting_events = !os->window_get_relative_mouse_mode( working_window );
            gio.SetAppAcceptingEvents( accepting_events );

            nc::Vec2f latest_mouse( gio.MousePos.x, gio.MousePos.y );

            for (const auto& ev : inputs->get_events()) {
                std::visit(
                    [&]( auto&& e ) {
                        using T = std::decay_t<decltype( e )>;
                        if constexpr (std::is_same_v<T, nc::MouseMotionEvent>) {
                            gio.AddMouseSourceEvent( ImGuiMouseSource_Mouse );
                            gio.AddMousePosEvent( e.position.x, e.position.y );
                            latest_mouse = e.position;
                        } else if constexpr (std::is_same_v<T, nc::MouseWheelEvent>) {
                            gio.AddMouseSourceEvent( ImGuiMouseSource_Mouse );
                            gio.AddMouseWheelEvent( e.scroll_x, e.scroll_y );
                        } else if constexpr (std::is_same_v<T, nc::MouseButtonEvent>) {
                            int button = -1;
                            if (e.button == nc::ButtonIndex::LEFT)
                                button = 0;
                            else if (e.button == nc::ButtonIndex::RIGHT)
                                button = 1;
                            else if (e.button == nc::ButtonIndex::MIDDLE)
                                button = 2;
                            if (button != -1) {
                                gio.AddMouseSourceEvent( ImGuiMouseSource_Mouse );
                                gio.AddMouseButtonEvent( button, e.action == nc::ButtonAction::PRESS );
                            }
                        } else if constexpr (std::is_same_v<T, nc::TextInputEvent>) {
                            gio.AddInputCharactersUTF8( e.text );
                        } else if constexpr (std::is_same_v<T, nc::KeyEvent>) {
                            ImGuiKey key = key_to_imgui_key( e.key );
                            if (key != ImGuiKey_None) {
                                bool down = e.action == nc::ButtonAction::PRESS;
                                gio.AddKeyEvent( key, down );
                                gio.SetKeyEventNativeData(
                                    key, static_cast<int>( e.key ), 0, static_cast<int>( e.key )
                                );
                            }
                        }
                    },
                    ev
                );
            }

            // mouse wrap around logic.
            ImVec2 latest_mouse_but_imvec2_type( latest_mouse.x, latest_mouse.y );
            if (accepting_events && !gio.AppFocusLost && ImGui::IsMousePosValid( &latest_mouse_but_imvec2_type ) &&
                ImGui::IsMouseDragging( ImGuiMouseButton_Left ) && ImGui::IsAnyItemActive()) {
                const float min_x = vp->Pos.x;
                const float min_y = vp->Pos.y;
                const float max_x = vp->Pos.x + vp->Size.x - 1.0f;
                const float max_y = vp->Pos.y + vp->Size.y - 1.0f;

                // land 1px inside the opposite edge so we don't immediately re-trigger.
                nc::Vec2f wp = latest_mouse;
                if (latest_mouse.x >= max_x)
                    wp.x = min_x + 1.0f;
                else if (latest_mouse.x <= min_x)
                    wp.x = max_x - 1.0f;
                if (latest_mouse.y >= max_y)
                    wp.y = min_y + 1.0f;
                else if (latest_mouse.y <= min_y)
                    wp.y = max_y - 1.0f;

                if (wp != latest_mouse) {
                    const nc::Vec2f offset( wp.x - latest_mouse.x, wp.y - latest_mouse.y );

                    os->window_set_mouse_position( working_window, wp );

                    // make the warped position the last queued one, then shift ImGui's history by
                    // the same offset so next frame's MouseDelta is the real motion, not the jump.
                    gio.AddMousePosEvent( wp.x, wp.y );
                    if (ImGui::IsMousePosValid( &gio.MousePosPrev )) {
                        gio.MousePosPrev.x += offset.x;
                        gio.MousePosPrev.y += offset.y;
                    }
                    gio.MouseClickedPos[ImGuiMouseButton_Left].x += offset.x;
                    gio.MouseClickedPos[ImGuiMouseButton_Left].y += offset.y;
                }
            }

            for (const auto& ev : os->window_events()) {
                if (auto focus = std::get_if<nc::WindowFocusEvent>( &ev )) {
                    gio.AddFocusEvent( focus->focused );
                }
            }

            // FIXME: improve this. shouldn't access SDL directly, delegate to InputService/EcsInputFeature
            // SDL_Window* sdl_window =
            //    SDL_GetWindowFromID( static_cast<SDL_WindowID>( vid->Window->get_main_window_id() ) );
            // if (sdl_window) {
            //    if (gio.WantTextInput) {
            //        SDL_StartTextInput( sdl_window );
            //    } else {
            //        SDL_StopTextInput( sdl_window );
            //    }
            //}
            // !!!! HACKKKKK
            if (gio.WantTextInput) {
                os->window_text_input_start( working_window );
            } else {
                os->window_text_input_stop( working_window );
            }
        } );

    scene.get_ecs()
        .system( "GuiPlugin_PrepareFrame" )
        .with<nc::MainWindowTag, nc::WindowComponent>()
        .in( nc::EcsSystemPhase::PRE_UPDATE )
        // Must run before every other PRE_UPDATE system that touches ImGui: it is
        // what publishes DisplaySize and starts the frame. Without this the
        // viewport still reports WorkSize=1x1 and docking layouts bake 1px nodes.
        .order( -1000 )
        .each( []( nc::EcsIterState& it ) {
            auto compositor = compositor_of( it );
            auto win        = it.get_component_or_null<nc::WindowComponent>();
            if (!compositor)
                return;

            nc::Vec2i size = compositor->swapchain_get_size( win->swapchain );

            ImGuiIO& io      = ImGui::GetIO();
            io.DisplaySize.x = static_cast<float>( size.x );
            io.DisplaySize.y = static_cast<float>( size.y );

            ImGui::NewFrame();
        } );

    scene.get_ecs()
        .system( "GuiPlugin_EndFrame" )
        .with<nc::MainWindowTag, nc::WindowComponent>()
        .in( nc::EcsSystemPhase::POST_UPDATE )
        .each( []( nc::EcsIterState& it ) {
            auto os         = os_of( it );
            auto compositor = compositor_of( it );
            auto device     = render_device_of( it );
            auto state      = it.world().get_singleton_const_or_null<EditorGuiComponent>();
            if (!state)
                return;

            ImGui::Render();

            auto wanted_cursor = state->cursor_map.at( ImGui::GetMouseCursor() );
            if (os)
                os->cursor_set_type( wanted_cursor );

            ImDrawData* dd = ImGui::GetDrawData();
            if (!dd || dd->DisplaySize.x <= 0 || dd->DisplaySize.y <= 0 || !state->canvas_item || !compositor ||
                !device) {
                NC_LOG_TRACE_C(
                    nc::log::GRAPHICS, "GuiPlugin_EndFrame: skip (dd={} disp={:.0f}x{:.0f}", static_cast<void*>( dd ),
                    dd ? dd->DisplaySize.x : 0, dd ? dd->DisplaySize.y : 0
                );
                return;
            }
            NC_LOG_TRACE_C(
                nc::log::GRAPHICS, "GuiPlugin_EndFrame: {} cmd lists, {} total vertices", dd->CmdListsCount,
                dd->TotalVtxCount
            );

            auto handle_tex = [compositor, device]( ImTextureData* tex ) {
                switch (tex->Status) {
                    case ImTextureStatus_WantCreate: {
                        NC_ASSERT_MSG( tex->Format == ImTextureFormat_RGBA32, "ImGui Alpha8 textures are unsupported" );

                        const auto width  = static_cast<uint32_t>( tex->Width );
                        const auto height = static_cast<uint32_t>( tex->Height );
                        nc::Texture2DDesc desc{};
                        desc.width  = width;
                        desc.height = height;
                        desc.format = nc::gfx::TextureFormat::RGBA8_UNORM_SRGB;
                        desc.data   = nc::Span<const std::byte>(
                            reinterpret_cast<const std::byte*>( tex->GetPixels() ),
                            static_cast<size_t>( width ) * height * 4
                        );
                        desc.updatable  = true;
                        desc.debug_name = "imgui_texture";

                        nc::RID rid = device->texture_2d_create( desc );
                        tex->SetTexID( reinterpret_cast<ImTextureID>( static_cast<uintptr_t>( rid.value ) ) );
                        tex->BackendUserData = reinterpret_cast<void*>( static_cast<uintptr_t>( rid.value ) );
                        tex->SetStatus( ImTextureStatus_OK );
                        break;
                    }
                    case ImTextureStatus_WantDestroy: {
                        nc::RID rid( reinterpret_cast<uintptr_t>( tex->BackendUserData ) );
                        compositor->free( rid );
                        tex->BackendUserData = nullptr;
                        tex->SetTexID( ImTextureID_Invalid );
                        tex->SetStatus( ImTextureStatus_Destroyed );
                        break;
                    }
                    case ImTextureStatus_WantUpdates: {
                        nc::RID rid( reinterpret_cast<uintptr_t>( tex->BackendUserData ) );
                        const auto pitch = static_cast<uint32_t>( tex->GetPitch() );
                        auto* gfx = device->get_graphics_api();
                        if (tex->Updates.Size > 0) {
                            for (int r = 0; r < tex->Updates.Size; ++r) {
                                const ImTextureRect& rect = tex->Updates[r];
                                gfx->texture_data_update(
                                    rid, rect.x, rect.y, rect.w, rect.h, pitch, tex->GetPixelsAt( rect.x, rect.y )
                                );
                            }
                        } else if (tex->UpdateRect.w > 0 && tex->UpdateRect.h > 0) {
                            const ImTextureRect& rect = tex->UpdateRect;
                            gfx->texture_data_update(
                                rid, rect.x, rect.y, rect.w, rect.h, pitch, tex->GetPixelsAt( rect.x, rect.y )
                            );
                        }
                        tex->SetStatus( ImTextureStatus_OK );
                        break;
                    }
                    case ImTextureStatus_OK:
                    case ImTextureStatus_Destroyed:
                        break;
                }
            };

            if (dd->Textures) {
                for (auto tex : *dd->Textures) {
                    handle_tex( tex );
                }
            }

            uint32_t z_order = 0;
            for (auto cmd_list : dd->CmdLists) {
                NC_LOG_TRACE_C(
                    nc::log::GRAPHICS, "  CmdList: {} cmds, {} vtx, {} idx", cmd_list->CmdBuffer.Size,
                    cmd_list->VtxBuffer.Size, cmd_list->IdxBuffer.Size
                );

                for (int i = 0; i < cmd_list->CmdBuffer.Size; i++) {
                    auto& cmd = cmd_list->CmdBuffer[i];
                    if (cmd.UserCallback) {
                        NC_LOG_TRACE_C( nc::log::GRAPHICS, "    UserCallback cmd" );
                        cmd.UserCallback( cmd_list, &cmd );
                        continue;
                    }
                    if (cmd.ElemCount == 0)
                        continue;

                    nc::Rect2i clip_rect(
                        static_cast<int>( ( cmd.ClipRect.x - dd->DisplayPos.x ) * dd->FramebufferScale.x ),
                        static_cast<int>( ( cmd.ClipRect.y - dd->DisplayPos.y ) * dd->FramebufferScale.y ),
                        static_cast<int>( ( cmd.ClipRect.z - cmd.ClipRect.x ) * dd->FramebufferScale.x ),
                        static_cast<int>( ( cmd.ClipRect.w - cmd.ClipRect.y ) * dd->FramebufferScale.y )
                    );
                    clip_rect.x = std::max( clip_rect.x, 0 );
                    clip_rect.y = std::max( clip_rect.y, 0 );
                    clip_rect.w = std::max( clip_rect.w, 0 );
                    clip_rect.h = std::max( clip_rect.h, 0 );

                    auto vtx        = reinterpret_cast<nc::Vertex2D*>( cmd_list->VtxBuffer.Data + cmd.VtxOffset );
                    auto idx        = reinterpret_cast<const ImDrawIdx*>( cmd_list->IdxBuffer.Data + cmd.IdxOffset );
                    auto vert_count = static_cast<size_t>( cmd_list->VtxBuffer.Size - cmd.VtxOffset );
                    auto idx_count  = static_cast<size_t>( cmd.ElemCount );

                    NC_LOG_TRACE_C(
                        nc::log::GRAPHICS, "  ImGui draw cmd: {} verts, {} idx, clip={},{} {}x{}", vert_count,
                        idx_count, clip_rect.x, clip_rect.y, clip_rect.w, clip_rect.h
                    );

                    // NOTE: we don't directly set the material texture here, because we only have one
                    // shared material for all canvas draw, and doing that will just replace the tex with
                    // whatever is last set. (mistake learned)

                    nc::RID tex_id = reinterpret_cast<uintptr_t>( cmd.GetTexID() );
                    // Push a new draw of canvas primitive with its own texture override. The
                    // incrementing z-order preserves ImGui's back-to-front draw order.
                    compositor->canvas().canvas_item_draw(
                        state->canvas_item, { vtx, vert_count },
                        { reinterpret_cast<const uint32_t*>( idx ), idx_count }, tex_id, clip_rect, z_order++
                    );
                }
            }
        } );
}

//------------------------------------------------------------------------------

void unregister_gui_plugin( nc::Scene& scene )
{
    scene.get_ecs().remove_singleton<EditorGuiComponent>();
}

} // namespace sea::editor
