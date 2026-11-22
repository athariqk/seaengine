#pragma once

#include <ncore/core/collection.h>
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

using WinID                           = uint32_t;
static constexpr WinID INVALID_WIN_ID = UINT32_MAX;

/**
 * @brief WindowService defines an interface for OS window/display management.
 */
class NCAPI WindowService : public IService {
    NCLASS( WindowService, IService )

public:
    enum WindowFlag : uint8_t {
        RESIZABLE  = 1 << 0,
        FULLSCREEN = 1 << 1,
        MAXIMIZED  = 1 << 2,
    };

    static const WindowFlag DEFAULT_WINDOW_FLAGS = WindowFlag::RESIZABLE;

    struct NCAPI WindowSettings {
        NC_PROPERTY() int size_width         = 800;
        NC_PROPERTY() int size_height        = 800;
        NC_PROPERTY() WindowMode mode        = WindowMode::WINDOWED;
        NC_PROPERTY() float pixels_per_meter = 32.0f;
    };

public:
    WindowService();
    ~WindowService() override;

    Error init( const Ref<CfgFile>& p_cfg_file ) override;
    void shutdown() override;

    const WindowSettings& get_settings() const NC_LIFETIME_BOUND
    {
        return settings;
    }

    void set_default_icon( const IconDesc& p_icon );

    uint32_t window_create( WindowFlag flags = DEFAULT_WINDOW_FLAGS );
    void window_set_parent( WinID p_window_id, uint32_t parent ) const;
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
