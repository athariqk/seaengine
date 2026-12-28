#include <algorithm>
#include <cstring>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_messagebox.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_video.h>
#include <backends/sdl/sdl_type_helpers.h>

#include <generated/misc/ncore.gen.h>

#include <ncore/collection.h>
#include <ncore/object/reference.h>
#include <ncore/services/operating_system_service.h>
#include <ncore/structs/vector.h>
#include <ncore/utils/config.h>
#include <ncore/utils/log.h>
#include <ncore/utils/profiler.h>

namespace nc {

struct OperatingSystemService::Impl {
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

    WindowSurfaceFormat to_window_surface_format( SDL_PixelFormat p_format )
    {
        // SDL names packed formats high-bit first, so on little-endian ARGB8888
        // is actually BGRA in memory. Keep SDL's names here so we don't invent a
        // second convention. The *32 aliases are deliberately not used as cases;
        // on LE they alias other values and would give us duplicate cases.
        switch (p_format) {
            case SDL_PIXELFORMAT_ARGB8888:
                return WindowSurfaceFormat::ARGB8888;
            case SDL_PIXELFORMAT_ABGR8888:
                return WindowSurfaceFormat::ABGR8888;
            case SDL_PIXELFORMAT_RGBA8888:
                return WindowSurfaceFormat::RGBA8888;
            case SDL_PIXELFORMAT_BGRA8888:
                return WindowSurfaceFormat::BGRA8888;
            case SDL_PIXELFORMAT_XRGB8888:
                return WindowSurfaceFormat::XRGB8888;
            case SDL_PIXELFORMAT_XBGR8888:
                return WindowSurfaceFormat::XBGR8888;
            case SDL_PIXELFORMAT_RGBX8888:
                return WindowSurfaceFormat::RGBX8888;
            case SDL_PIXELFORMAT_BGRX8888:
                return WindowSurfaceFormat::BGRX8888;
            case SDL_PIXELFORMAT_RGB24:
                return WindowSurfaceFormat::RGB24;
            case SDL_PIXELFORMAT_BGR24:
                return WindowSurfaceFormat::BGR24;
            case SDL_PIXELFORMAT_RGB565:
                return WindowSurfaceFormat::RGB565;
            case SDL_PIXELFORMAT_BGR565:
                return WindowSurfaceFormat::BGR565;
            case SDL_PIXELFORMAT_XRGB1555:
                return WindowSurfaceFormat::XRGB1555;
            case SDL_PIXELFORMAT_XBGR1555:
                return WindowSurfaceFormat::XBGR1555;
            default:
                return WindowSurfaceFormat::UNKNOWN;
        }
    }
};

OperatingSystemService::OperatingSystemService() : pImpl( std::make_unique<Impl>() ) {}

OperatingSystemService::~OperatingSystemService() = default;

Error OperatingSystemService::init( const Ref<ConfigFile>& cfg_file )
{
    cfg_file->read( settings );

    SDL_SetMemoryFunctions(
        []( size_t size ) -> void* { return memalloc( size ); },
        []( size_t nmemb, size_t size ) -> void* { return memcalloc( nmemb, size ); },
        []( void* ptr, size_t size ) -> void* { return memrealloc( ptr, size ); }, []( void* ptr ) { memfree( ptr ); }
    );

    if (!SDL_Init( SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_AUDIO )) {
        NC_LOG_ERROR( "SDL init FAIL: {}", SDL_GetError() );
        return Error::FAIL;
    }

    for (int i = 0; i < static_cast<int>( SDL_SYSTEM_CURSOR_COUNT ); ++i) {
        auto cursor_type    = static_cast<CursorType>( i );
        auto sdl_sys_cursor = SDLTypeHelpers::to_sdl_sys_cursor( cursor_type );
        pImpl->mouse_cursors[cursor_type] =
            cursor_type == CursorType::DEFAULT ? SDL_GetDefaultCursor() : SDL_CreateSystemCursor( sdl_sys_cursor );
    }

    set_default_icon_png(
        Span<const std::byte>( reinterpret_cast<const std::byte*>( g_ncore_png_data ), g_ncore_png_size )
    );

    return Error::OK;
}

void OperatingSystemService::shutdown()
{
    // for (auto id : _pImpl->window_ids) {
    //     SDL_DestroyWindow( SDL_GetWindowFromID( id ) );
    // }
    // _pImpl->window_ids.clear();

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

void OperatingSystemService::set_default_icon( const IconDesc& p_icon )
{
    default_icon_size = Vec2i( p_icon.width, p_icon.height );
    default_icon_rgba.assign( p_icon.rgba.begin(), p_icon.rgba.end() );
}

void OperatingSystemService::set_default_icon_png( Span<const std::byte> p_png )
{
    if (p_png.empty()) {
        return;
    }

    auto io = SDL_IOFromConstMem( p_png.data(), p_png.size() );
    if (!io) {
        NC_LOG_WARN_C( log::GRAPHICS, "Failed loading default window icon PNG: {}", SDL_GetError() );
        return;
    }

    auto png = SDL_LoadPNG_IO( io, true );
    if (!png) {
        NC_LOG_WARN_C( log::GRAPHICS, "Failed loading default window icon PNG: {}", SDL_GetError() );
        return;
    }

    auto rgba = Span<const std::byte>(
        reinterpret_cast<const std::byte*>( png->pixels ),
        static_cast<size_t>( png->pitch ) * static_cast<size_t>( png->h )
    );
    set_default_icon( IconDesc{ .width = png->w, .height = png->h, .rgba = rgba } );
    SDL_DestroySurface( png );
}

WinID OperatingSystemService::window_create( WindowFlag flags )
{
    SDL_WindowFlags sdl_flags = static_cast<SDL_WindowFlags>( 0 );
    if (static_cast<bool>( flags & WINDOW_FLAG_RESIZABLE )) {
        sdl_flags |= SDL_WINDOW_RESIZABLE;
    }
    if (static_cast<bool>( flags & WINDOW_FLAG_FULLSCREEN )) {
        sdl_flags |= SDL_WINDOW_FULLSCREEN;
    }
    if (static_cast<bool>( flags & WINDOW_FLAG_MAXIMIZED )) {
        sdl_flags |= SDL_WINDOW_MAXIMIZED;
    }
    if (static_cast<bool>( flags & WINDOW_FLAG_BORDERLESS )) {
        sdl_flags |= SDL_WINDOW_BORDERLESS;
    }
    if (static_cast<bool>( flags & WINDOW_FLAG_UTILITY )) {
        sdl_flags |= SDL_WINDOW_UTILITY;
    }

    auto window = SDL_CreateWindow( nullptr, 0, 0, sdl_flags | SDL_WINDOW_HIDDEN );
    auto id     = SDL_GetWindowID( window );
    if (window) {
        NC_LOG_DEBUG_C( log::GRAPHICS, "NEW SDL window, ID: {}", id );
    } else {
        NC_LOG_ERROR_C( log::GRAPHICS, "FAIL to create SDL window" );
        return WinID();
    }

    pImpl->window_ids.push_back( id );

    // default icon
    if (!default_icon_rgba.empty())
        window_set_icon(
            id, IconDesc{ .width = default_icon_size.x, .height = default_icon_size.y, .rgba = default_icon_rgba }
        );

    return static_cast<WinID>( id );
}

void OperatingSystemService::window_set_parent( WinID p_window_id, WinID parent ) const
{
    auto window     = pImpl->get_sdl_window( p_window_id );
    auto parent_win = pImpl->get_sdl_window( parent );
    if (!SDL_SetWindowParent( window, parent_win )) {
        NC_LOG_ERROR_C(
            log::GRAPHICS, "FAIL to set parent for window {} to {}: {}", p_window_id, parent, SDL_GetError()
        );
    }
}

void OperatingSystemService::window_set_position( WinID p_window_id, Vec2i position ) const
{
    auto window = pImpl->get_sdl_window( p_window_id );
    if (!SDL_SetWindowPosition( window, position.x, position.y )) {
        NC_LOG_ERROR_C( log::GRAPHICS, "FAIL to set position for window {}: {}", p_window_id, SDL_GetError() );
    }
}

void OperatingSystemService::window_set_centered( WinID p_window_id ) const
{
    auto window = pImpl->get_sdl_window( p_window_id );
    if (!SDL_SetWindowPosition( window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED )) {
        NC_LOG_ERROR_C( log::GRAPHICS, "FAIL to set centered for window {}: {}", p_window_id, SDL_GetError() );
    }
}

void OperatingSystemService::window_set_visible( WinID p_window_id, bool visible ) const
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

Vec2i OperatingSystemService::window_get_resolution( WinID p_window_id ) const
{
    int width = 0, height = 0;
    auto window = pImpl->get_sdl_window( p_window_id );
    if (!SDL_GetWindowSizeInPixels( window, &width, &height )) {
        NC_LOG_ERROR_C( log::GRAPHICS, "FAIL to get resolution for window {}: {}", p_window_id, SDL_GetError() );
    }
    return Vec2i( width, height );
}

void OperatingSystemService::window_set_resolution( WinID p_window_id, Vec2i resolution )
{
    auto window = pImpl->get_sdl_window( p_window_id );
    if (!SDL_SetWindowSize( window, resolution.x, resolution.y )) {
        NC_LOG_ERROR_C( log::GRAPHICS, "FAIL to set resolution for window {}: {}", p_window_id, SDL_GetError() );
    }
}

void OperatingSystemService::window_set_icon( WinID p_window_id, const IconDesc& p_icon ) const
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

void OperatingSystemService::window_set_title( WinID p_window_id, StringView title ) const
{
    auto window = pImpl->get_sdl_window( p_window_id );
    if (!SDL_SetWindowTitle( window, title.data() )) {
        NC_LOG_ERROR_C( log::GRAPHICS, "FAIL to set title for window {}: {}", p_window_id, SDL_GetError() );
    }
}

void OperatingSystemService::window_set_fullscreen( WinID p_window_id, bool fullscreen )
{
    auto window = pImpl->get_sdl_window( p_window_id );
    if (!SDL_SetWindowFullscreen( window, fullscreen )) {
        NC_LOG_ERROR_C( log::GRAPHICS, "FAIL to set fullscreen for window {}: {}", p_window_id, SDL_GetError() );
    }
}

WindowSurface OperatingSystemService::window_surface_get( WinID p_window_id ) const
{
    WindowSurface surface;
    auto window = pImpl->get_sdl_window( p_window_id );
    if (!window) {
        return surface;
    }

    auto sdl_surface = SDL_GetWindowSurface( window );
    if (!sdl_surface || !sdl_surface->pixels) {
        NC_LOG_WARN_C( log::GRAPHICS, "FAIL to get surface for window {}: {}", p_window_id, SDL_GetError() );
        return surface;
    }

    surface.size            = Vec2i( sdl_surface->w, sdl_surface->h );
    surface.pitch           = sdl_surface->pitch;
    surface.bytes_per_pixel = SDL_BYTESPERPIXEL( sdl_surface->format );
    surface.format          = pImpl->to_window_surface_format( sdl_surface->format );
    surface.pixels          = Span<std::byte>(
        static_cast<std::byte*>( sdl_surface->pixels ),
        static_cast<size_t>( sdl_surface->pitch ) * static_cast<size_t>( sdl_surface->h )
    );
    return surface;
}

bool OperatingSystemService::window_surface_has( WinID p_window_id ) const
{
    auto window = pImpl->get_sdl_window( p_window_id );
    return window ? SDL_WindowHasSurface( window ) : false;
}

bool OperatingSystemService::window_surface_blit_bmp(
    WinID p_window_id, Span<const std::byte> p_bmp, Vec2i p_position
) const
{
    if (p_bmp.empty()) {
        NC_LOG_WARN_C( log::GRAPHICS, "FAIL to blit BMP to window {}: empty blob", p_window_id );
        return false;
    }

    auto window = pImpl->get_sdl_window( p_window_id );
    if (!window) {
        return false;
    }

    // A resize or show that hasn't landed yet would make us draw into a
    // surface the backend is about to throw away.
    SDL_SyncWindow( window );

    auto dst = SDL_GetWindowSurface( window );
    if (!dst) {
        NC_LOG_WARN_C( log::GRAPHICS, "FAIL to get surface for window {}: {}", p_window_id, SDL_GetError() );
        return false;
    }

    // Closing the stream does not free the caller's bytes.
    auto io = SDL_IOFromConstMem( p_bmp.data(), p_bmp.size() );
    if (!io) {
        NC_LOG_ERROR_C( log::GRAPHICS, "FAIL to read BMP for window {}: {}", p_window_id, SDL_GetError() );
        return false;
    }

    auto src = SDL_LoadBMP_IO( io, true );
    if (!src) {
        NC_LOG_ERROR_C( log::GRAPHICS, "FAIL to decode BMP for window {}: {}", p_window_id, SDL_GetError() );
        return false;
    }

    SDL_Rect rect{ .x = p_position.x, .y = p_position.y, .w = 0, .h = 0 };
    bool ok = SDL_BlitSurface( src, nullptr, dst, &rect );
    SDL_DestroySurface( src );
    if (!ok) {
        NC_LOG_ERROR_C( log::GRAPHICS, "FAIL to blit BMP to window {}: {}", p_window_id, SDL_GetError() );
        return false;
    }
    return true;
}

bool OperatingSystemService::window_surface_update( WinID p_window_id ) const
{
    auto window = pImpl->get_sdl_window( p_window_id );
    if (!window) {
        return false;
    }
    if (!SDL_UpdateWindowSurface( window )) {
        NC_LOG_ERROR_C( log::GRAPHICS, "FAIL to update surface for window {}: {}", p_window_id, SDL_GetError() );
        return false;
    }
    return true;
}

bool OperatingSystemService::window_surface_update_rects( WinID p_window_id, Span<const Rect2i> p_rects ) const
{
    auto window = pImpl->get_sdl_window( p_window_id );
    if (!window) {
        return false;
    }
    if (p_rects.empty()) {
        return true;
    }

    int width = 0, height = 0;
    SDL_GetWindowSizeInPixels( window, &width, &height );

    // SDL wants surface pixels, and not every backend clips for us, so do it here.
    DynamicArray<SDL_Rect> rects;
    rects.reserve( p_rects.size() );
    for (const auto& r : p_rects) {
        int x0 = std::clamp( r.x, 0, width );
        int y0 = std::clamp( r.y, 0, height );
        int x1 = std::clamp( r.x + r.w, 0, width );
        int y1 = std::clamp( r.y + r.h, 0, height );
        if (x1 <= x0 || y1 <= y0) {
            continue;
        }
        rects.push_back( SDL_Rect{ x0, y0, x1 - x0, y1 - y0 } );
    }

    if (rects.empty()) {
        return true;
    }
    if (!SDL_UpdateWindowSurfaceRects( window, rects.data(), static_cast<int>( rects.size() ) )) {
        NC_LOG_ERROR_C( log::GRAPHICS, "FAIL to update surface rects for window {}: {}", p_window_id, SDL_GetError() );
        return false;
    }
    return true;
}

bool OperatingSystemService::window_surface_destroy( WinID p_window_id )
{
    auto window = pImpl->get_sdl_window( p_window_id );
    if (!window) {
        return false;
    }
    if (!SDL_DestroyWindowSurface( window )) {
        NC_LOG_ERROR_C( log::GRAPHICS, "FAIL to destroy surface for window {}: {}", p_window_id, SDL_GetError() );
        return false;
    }
    return true;
}

bool OperatingSystemService::window_surface_set_vsync( WinID p_window_id, int p_interval ) const
{
    auto window = pImpl->get_sdl_window( p_window_id );
    if (!window) {
        return false;
    }
    if (!SDL_SetWindowSurfaceVSync( window, p_interval )) {
        NC_LOG_WARN_C( log::GRAPHICS, "FAIL to set surface vsync for window {}: {}", p_window_id, SDL_GetError() );
        return false;
    }
    return true;
}

bool OperatingSystemService::window_surface_get_vsync( WinID p_window_id, int& p_out_interval ) const
{
    p_out_interval = 0;
    auto window    = pImpl->get_sdl_window( p_window_id );
    if (!window) {
        return false;
    }

    int interval = 0;
    if (!SDL_GetWindowSurfaceVSync( window, &interval )) {
        NC_LOG_WARN_C( log::GRAPHICS, "FAIL to get surface vsync for window {}: {}", p_window_id, SDL_GetError() );
        return false;
    }
    p_out_interval = interval;
    return true;
}

void OperatingSystemService::window_set_mouse_confinement( WinID p_window_id, const Rect2f& rect ) const
{
    auto window = pImpl->get_sdl_window( p_window_id );
    SDL_Rect sdl_rect{
        static_cast<int>( rect.x ), static_cast<int>( rect.y ), static_cast<int>( rect.w ), static_cast<int>( rect.h )
    };
    if (!SDL_SetWindowMouseRect( window, &sdl_rect )) {
        NC_LOG_ERROR_C( log::GRAPHICS, "FAIL to confine mouse for window {}: {}", p_window_id, SDL_GetError() );
    }
}

void OperatingSystemService::window_clear_mouse_confinement( WinID p_window_id ) const
{
    auto window = pImpl->get_sdl_window( p_window_id );
    if (!SDL_SetWindowMouseRect( window, nullptr )) {
        NC_LOG_ERROR_C(
            log::GRAPHICS, "FAIL to clear mouse confinement for window {}: {}", p_window_id, SDL_GetError()
        );
    }
}

void OperatingSystemService::window_set_mouse_grab( WinID p_window_id, bool grabbed ) const
{
    auto window = pImpl->get_sdl_window( p_window_id );
    if (!SDL_SetWindowMouseGrab( window, grabbed )) {
        NC_LOG_ERROR_C( log::GRAPHICS, "FAIL to set mouse grab for window {}: {}", p_window_id, SDL_GetError() );
    }
}

void OperatingSystemService::window_set_mouse_position( WinID p_window_id, Vec2f position ) const
{
    auto window = pImpl->get_sdl_window( p_window_id );
    SDL_WarpMouseInWindow( window, position.x, position.y );
}

bool OperatingSystemService::window_get_relative_mouse_mode( WinID p_window_id ) const
{
    auto window = pImpl->get_sdl_window( p_window_id );
    return window ? SDL_GetWindowRelativeMouseMode( window ) : false;
}

void OperatingSystemService::window_set_relative_mouse_mode( WinID p_window_id, bool enabled ) const
{
    auto window = pImpl->get_sdl_window( p_window_id );
    SDL_SetWindowRelativeMouseMode( window, enabled );
}

void OperatingSystemService::window_text_input_start( WinID p_window_id ) const
{
    auto window = pImpl->get_sdl_window( p_window_id );
    SDL_StartTextInput( window );
}

void OperatingSystemService::window_text_input_stop( WinID p_window_id ) const
{
    auto window = pImpl->get_sdl_window( p_window_id );
    SDL_StopTextInput( window );
}

bool OperatingSystemService::window_pop( WinID p_window_id )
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

WinID OperatingSystemService::get_main_window_id() const
{
    return pImpl->window_ids.empty() ? INVALID_WIN_ID : pImpl->window_ids.front();
}

void OperatingSystemService::cursor_set_type( CursorType cursor_type )
{
    auto cursor = pImpl->mouse_cursors[cursor_type];
    if (cursor) {
        SDL_SetCursor( cursor );
    }
}

void OperatingSystemService::cursor_set_visible( bool visible )
{
    if (visible) {
        SDL_ShowCursor();
    } else {
        SDL_HideCursor();
    }
}

bool OperatingSystemService::cursor_get_visible() const
{
    return SDL_CursorVisible();
}

bool OperatingSystemService::show_message_box( MessageBoxType type, const String& title, const String& message ) const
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

void* OperatingSystemService::get_native_handle( WinID p_window_id ) const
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

void OperatingSystemService::pump_events()
{
    NC_ZONE_COLOR( "OperatingSystemService::pump_events", NC_COLOR_INPUT )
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

bool WindowSurface::is_valid() const
{
    return size.x > 0 && size.y > 0 && pitch > 0 && bytes_per_pixel > 0 && !pixels.empty();
}

Span<std::byte> WindowSurface::row( int p_y ) const
{
    return Span<std::byte>(
        pixels.data() + static_cast<size_t>( p_y ) * static_cast<size_t>( pitch ),
        static_cast<size_t>( size.x ) * static_cast<size_t>( bytes_per_pixel )
    );
}

} // namespace nc
