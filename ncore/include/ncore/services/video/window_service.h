#pragma once

#include <ncore/foundation/collection.h>
#include <ncore/services/service.h>
#include <ncore/structs/rect.h>
#include <ncore/structs/vector.h>

#include "window/window_event.h"
#include "window/window_types.h"

namespace nc {

class IWindow;

/**
 * @brief Pixel data for a window icon.
 *
 * `rgba` is borrowed for the duration of the call.
 */
struct NCAPI IconDesc {
    int width  = 0;
    int height = 0;
    Span<const std::byte> rgba;
};

/**
 * @brief CPU-side pixel layout of a window surface.
 *
 * Names follow the usual packed pixel format convention (component order high
 * bit -> low bit), so on little-endian ARGB8888 is really bytes B, G, R, A in
 * memory. UNKNOWN means the surface is usable but we don't recognize the
 * layout.
 */
enum class WindowSurfaceFormat : uint8_t {
    UNKNOWN = 0,
    ARGB8888,
    ABGR8888,
    RGBA8888,
    BGRA8888,
    XRGB8888,
    XBGR8888,
    RGBX8888,
    BGRX8888,
    RGB24,
    BGR24,
    RGB565,
    BGR565,
    XRGB1555,
    XBGR1555,
};

/**
 * @brief View of a window's CPU framebuffer.
 */
struct NCAPI WindowSurface {
    Vec2i size;                     // In pixels.
    int pitch                  = 0; // Bytes per row.
    int bytes_per_pixel        = 0;
    WindowSurfaceFormat format = WindowSurfaceFormat::UNKNOWN;
    Span<std::byte> pixels; // pitch * size.y bytes.

    bool is_valid() const;

    /**
     * @brief First byte of row p_y. The span covers size.x * bytes_per_pixel.
     */
    Span<std::byte> row( int p_y ) const;
};

using WinID                           = uint32_t;
static constexpr WinID INVALID_WIN_ID = UINT32_MAX;
using WindowFlag                      = uint8_t;

/**
 * @brief WindowService defines an interface for OS window/display management.
 */
class NCAPI WindowService : public IService {
    NCLASS( WindowService, IService )

public:
    static constexpr WindowFlag WINDOW_FLAG_RESIZABLE  = 1;
    static constexpr WindowFlag WINDOW_FLAG_FULLSCREEN = 2;
    static constexpr WindowFlag WINDOW_FLAG_MAXIMIZED  = 4;
    static constexpr WindowFlag WINDOW_FLAG_BORDERLESS = 8;
    static constexpr WindowFlag WINDOW_FLAG_UTILITY    = 16;

    static const WindowFlag DEFAULT_WINDOW_FLAGS = WINDOW_FLAG_RESIZABLE;

    struct NCAPI WindowSettings {
        NC_PROPERTY() int size_width         = 800;
        NC_PROPERTY() int size_height        = 800;
        NC_PROPERTY() WindowMode mode        = WindowMode::WINDOWED;
        NC_PROPERTY() float pixels_per_meter = 32.0f;
    };

public:
    WindowService();
    ~WindowService() override;

    Error init( const Ref<ConfigFile>& p_cfg_file ) override;
    void shutdown() override;

    const WindowSettings& get_settings() const NC_LIFETIME_BOUND
    {
        return settings;
    }

    void set_default_icon( const IconDesc& p_icon );
    void set_default_icon_png( Span<const std::byte> p_png );

    /**
	* @brief Creates a new OS window.
	* 
	* The window is initially hidden.
	*/
    WinID window_create( WindowFlag flags = DEFAULT_WINDOW_FLAGS );
    void window_set_parent( WinID p_window_id, WinID parent ) const;
    /**
     * @brief Request that the window's position be set.
     *
     * If the window is in an exclusive fullscreen or maximized state, this
     * request has no effect.
     */
    void window_set_position( WinID p_window_id, Vec2i position ) const;
    /**
     * @brief Center the window's position.
     *
     * If the window is in an exclusive fullscreen or maximized state, this
     * request has no effect.
     */
    void window_set_centered( WinID p_window_id ) const;
    void window_set_visible( WinID p_window_id, bool visible ) const;
    Vec2i window_get_resolution( WinID p_window_id ) const;
    /**
     * @brief Request that the size of a window's client area be set.
     *
     * If the window is in a fullscreen or maximized state, this request has no
     * effect.
     */
    void window_set_resolution( WinID p_window_id, Vec2i resolution );
    void window_set_icon( WinID p_window_id, const IconDesc& p_icon ) const;
    void window_set_title( WinID p_window_id, StringView title ) const;
    void window_set_fullscreen( WinID p_window_id, bool fullscreen );

    /**
     * @brief Grab the window's CPU framebuffer.
     *
     * This gives you the CPU framebuffer behind the window. Calling it every
     * frame is cheap and is also the safe way to survive a resize. Returns an
     * invalid WindowSurface if the window can't do software rendering.
     *
     * Main thread only, and don't mix this with the 3D _renderer on the same
     * window, the windowing backend explicitly forbids that.
     */
    WindowSurface window_surface_get( WinID p_window_id ) const;

    /**
     * @brief Whether a surface already exists. Does not create one.
     */
    bool window_surface_has( WinID p_window_id ) const;

    /**
     * @brief Decode a BMP from memory and copy it onto the window surface.
     *
     * NOTE: does not show up until window_surface_update().
	 *
	 * @param p_bmp data to an entire .bmp file in memory.
	 * @param p_position position is the top-left in surface pixels.
     */
    bool window_surface_blit_bmp( WinID p_window_id, Span<const std::byte> p_bmp, Vec2i p_position = {} ) const;

    /**
     * @brief Copy the whole surface to the screen.
     */
    bool window_surface_update( WinID p_window_id ) const;

    /**
     * @brief Copy just the dirty rects to the screen.
     *
     * Rects are in surface pixels, not window coordinates, and get clipped
     * to the surface bounds. An empty span is a no-op.
     */
    bool window_surface_update_rects( WinID p_window_id, Span<const Rect2i> p_rects ) const;

    /**
     * @brief Drop the surface and its memory. It gets recreated on the next get.
     */
    bool window_surface_destroy( WinID p_window_id );

    /**
     * @brief VSync for the surface path. 0 = off, n = every nth refresh,
     * -1 = adaptive.
     *
     * Not every backend supports this; the Windows software path usually
     * doesn't.
     */
    bool window_surface_set_vsync( WinID p_window_id, int p_interval ) const;
    bool window_surface_get_vsync( WinID p_window_id, int& p_out_interval ) const;

    /**
     * @brief Confines the mouse cursor to a rectangle within the window.
     * The cursor cannot leave the rect while it is set, but continues to
     * behave like a regular (non-grabbed) cursor inside it.
     * @param rect Bounds in window coordinates; the rect does not scale with
     * the window, so it must be updated after window resizes.
     */
    void window_set_mouse_confinement( WinID p_window_id, const Rect2f& rect ) const;

    /**
     * @brief Removes the mouse confinement rect set for the window.
     */
    void window_clear_mouse_confinement( WinID p_window_id ) const;

    /**
     * @brief Grabs the mouse cursor to the window, unlike confinement which
     * restricts it to a rect: the cursor is locked inside the whole window,
     * keeps receiving input even when the pointer leaves the window, and
     * becomes visible again only once ungrab (and focus) returns.
     * @see window_set_mouse_confinement
     */
    void window_set_mouse_grab( WinID p_window_id, bool grabbed ) const;

    /**
     * @brief Warps the mouse cursor to a position inside the window.
     * Generates a mouse motion event. No-op on some platforms (e.g. Remote
     * Desktop).
     */
    void window_set_mouse_position( WinID p_window_id, Vec2f position ) const;

    bool window_get_relative_mouse_mode( WinID p_window_id ) const;
    void window_set_relative_mouse_mode( WinID p_window_id, bool enabled ) const;

    void window_text_input_start( WinID p_window_id ) const;
    void window_text_input_stop( WinID p_window_id ) const;

    /**
     * @brief Destroy the window with given ID.
     * @return True if success, false if an error occured.
     */
    bool window_pop( WinID p_window_id );

    /**
     * @return The first window ID, or INVALID_WIN_ID if none exist.
     */
    WinID get_main_window_id() const;

    /**
     * @brief Sets the mouse cursor visual type globally.
     */
    void cursor_set_type( CursorType cursor_type );

    /**
     * @brief Sets the mouse cursor visibility globally.
     */
    void cursor_set_visible( bool visible );

    /**
     * @return True if the mouse cursor is currently visible.
     */
    bool cursor_get_visible() const;

    /**
     * @brief Shows a message box on the main window.
     */
    virtual bool show_message_box( MessageBoxType type, const String& title, const String& message ) const;

    /**
     * @return The window's native OS handle.
     */
    void* get_native_handle( WinID p_window_id ) const;

    /**
     * @brief Updates the internal event queue.
     */
    void pump_events();

    /**
     * @brief Returns window events collected by the last pump_events().
     * Valid until the next pump_events() call.
     */
    Span<const WindowEvent> window_events() const
    {
        return Span<const WindowEvent>( event_queue.data(), event_queue.size() );
    }

private:
    WindowSettings settings;
    struct Impl;
    Ptr<Impl> pImpl;
    DynamicArray<WindowEvent> event_queue;
    // Owned copy of the default window icon; IconDesc borrows from here.
    DynamicArray<std::byte> default_icon_rgba;
    Vec2i default_icon_size;
};

} // namespace nc
