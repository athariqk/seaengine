#include <SDL3/SDL_events.h>
#include <SDL3/SDL_messagebox.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_video.h>
#include <backends/sdl/sdl_type_helpers.h>

#include <generated/misc/ncore.gen.h>

#include <ncore/core/collection.h>
#include <ncore/object/reference.h>
#include <ncore/services/video/window_service.h>
#include <ncore/structs/vector.h>
#include <ncore/utils/config.h>
#include <ncore/utils/log.h>
#include <utils/profiler.h>

namespace nc {

struct WindowService::Impl {
    HashMap<CursorType, SDL_Cursor*> mouse_cursors;
    DynamicArray<uint32_t> window_ids;

    SDL_Window* get_sdl_window( uint32_t id )
    {
        auto window = SDL_GetWindowFromID( static_cast<SDL_WindowID>( id ) );
        NC_FAIL_MSG_RETVAL(
            window, nullptr, std::format( "FAIL to get SDL window with ID {}: {}", id, SDL_GetError() ).c_str()
        );
        return window;
    }

    void force_update_window_ids()
    {
        window_ids.clear();
        int num_windows = 0;
        auto windows    = SDL_GetWindows( &num_windows );
        for (int i = 0; i < num_windows; i++) {
            window_ids.push_back( SDL_GetWindowID( windows[i] ) );
        }
        SDL_free( windows );
    }
};

WindowService::WindowService() : pImpl( std::make_unique<Impl>() ) {}

WindowService::~WindowService() = default;

Error WindowService::init( const Ref<CfgFile>& cfg_file )
{
    if (auto r = cfg_file->read( settings ); r != Error::OK)
        return r;

    for (int i = 0; i < static_cast<int>( SDL_SYSTEM_CURSOR_COUNT ); ++i) {
        auto cursor_type    = static_cast<CursorType>( i );
        auto sdl_sys_cursor = SDLTypeHelpers::to_sdl_sys_cursor( cursor_type );
        pImpl->mouse_cursors[cursor_type] =
            cursor_type == CursorType::DEFAULT ? SDL_GetDefaultCursor() : SDL_CreateSystemCursor( sdl_sys_cursor );
    }

    auto ncore_png = SDL_LoadPNG_IO( SDL_IOFromConstMem( g_ncore_png_data, g_ncore_png_size ), false );
    if (ncore_png) {
        auto ncore_png_data =
            Span<std::byte>( reinterpret_cast<std::byte*>( ncore_png->pixels ), ncore_png->pitch * ncore_png->h );
        set_default_icon( IconDesc{ .width = ncore_png->w, .height = ncore_png->h, .rgba = ncore_png_data } );
        SDL_DestroySurface( ncore_png );
    } else {
        NC_LOG_WARN_C( log::GRAPHICS, "Failed loading default NCORE Engine logo: ", SDL_GetError() );
    }

    return Error::OK;
}

void WindowService::shutdown()
{
    // for (auto id : pImpl->window_ids) {
    //     SDL_DestroyWindow( SDL_GetWindowFromID( id ) );
    // }
    // pImpl->window_ids.clear();

    for (auto& [cursor_type, cursor] : pImpl->mouse_cursors) {
        if (cursor == SDL_GetDefaultCursor()) {
            continue;
        }
        if (cursor) {
            SDL_DestroyCursor( cursor );
        }
    }
    pImpl->mouse_cursors.clear();
}

void WindowService::set_default_icon( const IconDesc& p_icon )
{
    default_icon_size = Vec2i( p_icon.width, p_icon.height );
    default_icon_rgba.assign( p_icon.rgba.begin(), p_icon.rgba.end() );
}

uint32_t WindowService::window_create( WindowFlag flags )
{
    SDL_WindowFlags sdl_flags = static_cast<SDL_WindowFlags>( 0 );
    if (static_cast<bool>( flags & WindowFlag::RESIZABLE )) {
        sdl_flags |= SDL_WINDOW_RESIZABLE;
    }
    if (static_cast<bool>( flags & WindowFlag::FULLSCREEN )) {
        sdl_flags |= SDL_WINDOW_FULLSCREEN;
    }
    if (static_cast<bool>( flags & WindowFlag::MAXIMIZED )) {
        sdl_flags |= SDL_WINDOW_MAXIMIZED;
    }

    auto window = SDL_CreateWindow( nullptr, 0, 0, sdl_flags | SDL_WINDOW_HIDDEN );
    auto id     = SDL_GetWindowID( window );
    if (window) {
        NC_LOG_DEBUG_C( log::GRAPHICS, "NEW SDL window, ID: {}", id );
    } else {
        NC_LOG_ERROR_C( log::GRAPHICS, "FAIL to create SDL window" );
        return uint32_t();
    }

    pImpl->window_ids.push_back( id );

    // default icon
    if (!default_icon_rgba.empty())
        window_set_icon(
            id, IconDesc{ .width = default_icon_size.x, .height = default_icon_size.y, .rgba = default_icon_rgba }
        );

    return static_cast<uint32_t>( id );
}

void WindowService::window_set_parent( WinID p_window_id, uint32_t parent ) const
{
    auto window     = pImpl->get_sdl_window( p_window_id );
    auto parent_win = pImpl->get_sdl_window( parent );
    if (!SDL_SetWindowParent( window, parent_win )) {
        NC_LOG_ERROR_C(
            log::GRAPHICS, "FAIL to set parent for window {} to {}: {}", p_window_id, parent, SDL_GetError()
        );
    }
}

void WindowService::window_set_position( WinID p_window_id, Vec2i position ) const
{
    auto window = pImpl->get_sdl_window( p_window_id );
    if (!SDL_SetWindowPosition( window, position.x, position.y )) {
        NC_LOG_ERROR_C( log::GRAPHICS, "FAIL to set position for window {}: {}", p_window_id, SDL_GetError() );
    }
}

void WindowService::window_set_centered( WinID p_window_id ) const
{
    auto window = pImpl->get_sdl_window( p_window_id );
    if (!SDL_SetWindowPosition( window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED )) {
        NC_LOG_ERROR_C( log::GRAPHICS, "FAIL to set centered for window {}: {}", p_window_id, SDL_GetError() );
    }
}

void WindowService::window_set_visible( WinID p_window_id, bool visible ) const
{
    auto window  = pImpl->get_sdl_window( p_window_id );
    bool success = false;
    if (visible) {
        success = SDL_ShowWindow( window );
    } else {
        success = SDL_HideWindow( window );
    }
    if (!success)
        NC_LOG_ERROR_C( log::GRAPHICS, "FAIL to set visibility for window {}: {}", p_window_id, SDL_GetError() );
}

Vec2i WindowService::window_get_resolution( WinID p_window_id ) const
{
    int width = 0, height = 0;
    auto window = pImpl->get_sdl_window( p_window_id );
    if (!SDL_GetWindowSizeInPixels( window, &width, &height )) {
        NC_LOG_ERROR_C( log::GRAPHICS, "FAIL to get resolution for window {}: {}", p_window_id, SDL_GetError() );
    }
    return Vec2i( width, height );
}

void WindowService::window_set_resolution( WinID p_window_id, Vec2i resolution )
{
    auto window = pImpl->get_sdl_window( p_window_id );
    if (!SDL_SetWindowSize( window, resolution.x, resolution.y )) {
        NC_LOG_ERROR_C( log::GRAPHICS, "FAIL to set resolution for window {}: {}", p_window_id, SDL_GetError() );
    }
}

void WindowService::window_set_icon( WinID p_window_id, const IconDesc& p_icon ) const
{
    auto window     = pImpl->get_sdl_window( p_window_id );
    const auto size = p_icon.rgba.size();
    auto dst        = memalloc( size );
    std::memcpy( dst, p_icon.rgba.data(), size );
    auto surf = SDL_CreateSurfaceFrom( p_icon.width, p_icon.height, SDL_PIXELFORMAT_RGBA32, dst, p_icon.width * 4 );
    if (!SDL_SetWindowIcon( window, surf )) {
        NC_LOG_ERROR_C( log::GRAPHICS, "FAIL to set icon for window {}: {}", p_window_id, SDL_GetError() );
    }
    SDL_DestroySurface( surf );
    memfree( dst );
}

void WindowService::window_set_title( WinID p_window_id, StringView title ) const
{
    auto window = pImpl->get_sdl_window( p_window_id );
    if (!SDL_SetWindowTitle( window, title.data() )) {
        NC_LOG_ERROR_C( log::GRAPHICS, "FAIL to set title for window {}: {}", p_window_id, SDL_GetError() );
    }
}

void WindowService::window_set_fullscreen( WinID p_window_id, bool fullscreen )
{
    auto window = pImpl->get_sdl_window( p_window_id );
    if (!SDL_SetWindowFullscreen( window, fullscreen )) {
        NC_LOG_ERROR_C( log::GRAPHICS, "FAIL to set fullscreen for window {}: {}", p_window_id, SDL_GetError() );
    }
}

void WindowService::window_set_mouse_confinement( WinID p_window_id, const Rect2f& rect ) const
{
    auto window = pImpl->get_sdl_window( p_window_id );
    SDL_Rect sdl_rect{
        static_cast<int>( rect.x ), static_cast<int>( rect.y ), static_cast<int>( rect.w ), static_cast<int>( rect.h )
    };
    if (!SDL_SetWindowMouseRect( window, &sdl_rect )) {
        NC_LOG_ERROR_C( log::GRAPHICS, "FAIL to confine mouse for window {}: {}", p_window_id, SDL_GetError() );
    }
}

void WindowService::window_clear_mouse_confinement( WinID p_window_id ) const
{
    auto window = pImpl->get_sdl_window( p_window_id );
    if (!SDL_SetWindowMouseRect( window, nullptr )) {
        NC_LOG_ERROR_C(
            log::GRAPHICS, "FAIL to clear mouse confinement for window {}: {}", p_window_id, SDL_GetError()
        );
    }
}

void WindowService::window_set_mouse_grab( WinID p_window_id, bool grabbed ) const
{
    auto window = pImpl->get_sdl_window( p_window_id );
    if (!SDL_SetWindowMouseGrab( window, grabbed )) {
        NC_LOG_ERROR_C( log::GRAPHICS, "FAIL to set mouse grab for window {}: {}", p_window_id, SDL_GetError() );
    }
}

void WindowService::window_set_mouse_position( WinID p_window_id, Vec2f position ) const
{
    auto window = pImpl->get_sdl_window( p_window_id );
    SDL_WarpMouseInWindow( window, position.x, position.y );
}

bool WindowService::window_get_relative_mouse_mode( WinID p_window_id ) const
{
    auto window = pImpl->get_sdl_window( p_window_id );
    return window ? SDL_GetWindowRelativeMouseMode( window ) : false;
}

void WindowService::window_set_relative_mouse_mode( WinID p_window_id, bool enabled ) const
{
    auto window = pImpl->get_sdl_window( p_window_id );
    SDL_SetWindowRelativeMouseMode( window, enabled );
}

void WindowService::window_text_input_start( WinID p_window_id ) const
{
    auto window = pImpl->get_sdl_window( p_window_id );
    SDL_StartTextInput( window );
}

void WindowService::window_text_input_stop( WinID p_window_id ) const
{
    auto window = pImpl->get_sdl_window( p_window_id );
    SDL_StopTextInput( window );
}

bool WindowService::window_pop( WinID p_window_id )
{
    NC_LOG_DEBUG_C( log::GRAPHICS, "Destroying SDL window, ID: {}", p_window_id );
    auto window = pImpl->get_sdl_window( p_window_id );
    if (!window) {
        return false;
    }
    SDL_DestroyWindow( window );
    auto erased = std::erase( pImpl->window_ids, p_window_id );
    NC_ASSERT_MSG( erased > 0, "FAIL removing window id from cache" );
    return true;
}

WinID WindowService::get_main_window_id() const
{
    return pImpl->window_ids.empty() ? INVALID_WIN_ID : pImpl->window_ids.front();
}

void WindowService::cursor_set_type( CursorType cursor_type )
{
    auto cursor = pImpl->mouse_cursors[cursor_type];
    if (cursor) {
        SDL_SetCursor( cursor );
    }
}

void WindowService::cursor_set_visible( bool visible )
{
    if (visible) {
        SDL_ShowCursor();
    } else {
        SDL_HideCursor();
    }
}

bool WindowService::cursor_get_visible() const
{
    return SDL_CursorVisible();
}

bool WindowService::show_message_box( MessageBoxType type, const String& title, const String& message ) const
{
    auto window               = SDL_GetWindowFromID( static_cast<SDL_WindowID>( get_main_window_id() ) );
    SDL_MessageBoxFlags flags = 0;
    switch (type) {
        case MessageBoxType::INFO:
            flags = SDL_MESSAGEBOX_INFORMATION;
            break;
        case MessageBoxType::WARNING:
            flags = SDL_MESSAGEBOX_WARNING;
            break;
        case MessageBoxType::ERROR:
            flags = SDL_MESSAGEBOX_ERROR;
            break;
        case MessageBoxType::COUNT:
            break;
    }
    return SDL_ShowSimpleMessageBox( flags, title.c_str(), message.c_str(), window );
}

void* WindowService::get_native_handle( WinID p_window_id ) const
{
    auto window = pImpl->get_sdl_window( p_window_id );

    void* native_handle = nullptr;
    if (auto props = SDL_GetWindowProperties( window )) {
#if defined( _WIN32 )
        native_handle = SDL_GetPointerProperty( props, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr );
#else
        NC_ASSERT_MSG( false, "Native handle retrieval not implemented for this platform" );
#endif
    }

    return native_handle;
}

void WindowService::pump_events()
{
    NC_ZONE_COLOR( "WindowService::pump_events", NC_COLOR_INPUT )
    event_queue.clear();

    SDL_Event sdl_events[64];
    int count = SDL_PeepEvents( sdl_events, 64, SDL_GETEVENT, SDL_EVENT_WINDOW_FIRST, SDL_EVENT_WINDOW_LAST );

    for (int i = 0; i < count; ++i) {
        auto& e = sdl_events[i];
        switch (e.type) {
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                event_queue.push_back( WindowCloseEvent{ e.window.windowID } );
                // Let higher level systems handle it
                break;
            case SDL_EVENT_WINDOW_RESIZED:
                event_queue.push_back( WindowResizeEvent{ e.window.windowID, e.window.data1, e.window.data2 } );
                break;
            case SDL_EVENT_WINDOW_FOCUS_GAINED:
                event_queue.push_back( WindowFocusEvent{ e.window.windowID, true } );
                break;
            case SDL_EVENT_WINDOW_FOCUS_LOST:
                event_queue.push_back( WindowFocusEvent{ e.window.windowID, false } );
                break;
            case SDL_EVENT_WINDOW_MOUSE_ENTER:
                event_queue.push_back( WindowMouseEnterEvent{ e.window.windowID } );
                break;
            case SDL_EVENT_WINDOW_MOUSE_LEAVE:
                event_queue.push_back( WindowMouseLeaveEvent{ e.window.windowID } );
                break;
            default:
                break;
        }
    }
}

} // namespace nc
