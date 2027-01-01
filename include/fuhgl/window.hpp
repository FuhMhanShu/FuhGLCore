#pragma once

/// @file window.hpp
/// @brief Platform window with a graphics context — no GLFW/SDL required.
/// The experimental WebAssembly platform target uses a host canvas (#canvas)
/// and WebGL 2. W1a does not initialize the desktop GL loader (W2).
///
/// Window::create() opens a platform-native window (Win32/WGL, X11/GLX,
/// macOS Cocoa), creates an OpenGL context (3.3 core profile by default),
/// makes it current and calls fuhgl::gl::init() automatically.
/// Events are delivered through std::function callbacks set before/after
/// create(); pollEvents() dispatches them, swapBuffers() presents.

#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <string_view>

#define FUHGL_WINDOW_POINTER_LOCK 1 // optional desktop relative pointer capture
#define FUHGL_WINDOW_DROP_F53 1 // feature macro: setDropCallback (files dropped onto the window)
#define FUHGL_WINDOW_TEXT_F52 1 // feature macro: setCharCallback, clipboard, setCursorShape, extended Key set
#define FUHGL_WINDOW_GLES_F56 1 // feature macro: GlApi::Gles (EGL backend requests an OpenGL ES context)

namespace fuhgl {

/// @brief Platform-independent key codes (mapped from the OS keysyms).
enum class Key : int {
    Unknown = 0,
    Escape, Space,
    A, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    Digit0, Digit1, Digit2, Digit3, Digit4, Digit5, Digit6, Digit7, Digit8, Digit9,
    Left, Right, Up, Down,
    LeftShift, RightShift, LeftControl, RightControl,
    // F52: editing / navigation keys (appended: the values above are unchanged)
    Enter, Backspace, Delete, Insert, Tab, Home, End, PageUp, PageDown, LeftAlt, RightAlt,
    F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
};

/// @brief Key/button action.
enum class Action : int { Press = 0, Release = 1, Repeat = 2 };

/// @brief Mouse buttons.
enum class MouseButton : int { Left = 0, Right = 1, Middle = 2 };

/// @brief F52: cursor appearance over the client area (setCursorShape()).
enum class CursorShape : int { Arrow = 0, IBeam, Hand, Crosshair, ResizeHorizontal, ResizeVertical, ResizeAll };

/// @brief F56: which GL API to request (EGL backend only; ignored on WGL/GLX/Cocoa).
enum class GlApi {
    DesktopGL, ///< EGL_OPENGL_API — default, backward compatible
    Gles,      ///< EGL_OPENGL_ES_API — OpenGL ES (Raspberry Pi V3D native path)
};

/// @brief Creation hints for Window::create().
struct WindowHints {
    int glMajor = 3;        ///< requested GL major version
    int glMinor = 3;        ///< requested GL minor version
    bool coreProfile = true;///< request a core profile context
    bool resizable = true;
    int samples = 0;        ///< MSAA samples (0 = off)
    bool vsync = true;
    GlApi api = GlApi::DesktopGL; ///< F56: GL API to request (EGL backend; default DesktopGL)
    /// @brief PI-2: when the requested context cannot be created, retry with (minGlMajor, minGlMinor)
    /// (default 3.1, e.g. Mesa/V3D on the Raspberry Pi 4 offers desktop GL 3.1 but no 3.3 core).
    /// Set false to fail instead. The version actually obtained is queried via gl::queryDeviceInfo().
    bool allowVersionFallback = true;
    int minGlMajor = 3;     ///< lowest GL major version accepted by the fallback
    int minGlMinor = 1;     ///< lowest GL minor version accepted by the fallback
};

/// @brief PI-2: one context-creation attempt (version + profile).
struct ContextRequest {
    /// @brief Profile of the request. GL < 3.2 has no profiles: None passes no profile attribute.
    enum class Profile { None, Core, Compatibility };
    int major = 0;
    int minor = 0;
    Profile profile = Profile::None;
    constexpr bool operator==(const ContextRequest& o) const {
        return major == o.major && minor == o.minor && profile == o.profile;
    }
};

/// @brief PI-2: ordered list of context requests Window::create() tries (pure, testable without GL).
/// First the requested version/profile, then (allowVersionFallback) the minimum version. A request
/// below 3.2 never carries a profile. Entries equal to an earlier one are dropped; a minimum above
/// the request is ignored.
inline std::vector<ContextRequest> contextRequestChain(const WindowHints& h) {
    const auto profileFor = [&](int maj, int min) {
        const bool hasProfiles = maj > 3 || (maj == 3 && min >= 2);
        if (!hasProfiles) return ContextRequest::Profile::None;
        return h.coreProfile ? ContextRequest::Profile::Core : ContextRequest::Profile::Compatibility;
    };
    std::vector<ContextRequest> chain;
    chain.push_back({h.glMajor, h.glMinor, profileFor(h.glMajor, h.glMinor)});
    const bool lower = h.minGlMajor < h.glMajor || (h.minGlMajor == h.glMajor && h.minGlMinor < h.glMinor);
    if (h.allowVersionFallback && lower) {
        const ContextRequest r{h.minGlMajor, h.minGlMinor, profileFor(h.minGlMajor, h.minGlMinor)};
        if (!(r == chain.back())) chain.push_back(r);
    }
    return chain;
}

/// @brief Native window + OpenGL context (PIMPL, movable, non-copyable).
class Window {
public:
    /// @brief PIMPL — defined per platform in src/platform/*.cpp (public so the
    /// platform backends and their window-procedure callbacks can name it).
    struct Impl;

    using ResizeCallback = std::function<void(int width, int height)>;
    using KeyCallback = std::function<void(Key key, Action action)>;
    using MouseButtonCallback = std::function<void(MouseButton button, Action action)>;
    using CursorPosCallback = std::function<void(double xpos, double ypos)>;
    using RelativeCursorCallback = std::function<void(double dx, double dy)>;
    using ScrollCallback = std::function<void(double xoffset, double yoffset)>;
    using CloseCallback = std::function<void()>;
    /// @brief F52: one Unicode code point of typed text (layout/shift/AltGr applied, never a
    /// control character, not sent while Ctrl/Alt are held). Key events are independent of it.
    using CharCallback = std::function<void(char32_t codepoint)>;
    /// @brief F53: files dropped onto the window, as absolute UTF-8 paths (never empty). Called from
    /// pollEvents(). Win32 / X11 (XDND) / Cocoa deliver it; the Wayland and surfaceless backends
    /// store the callback and never fire it.
    using DropCallback = std::function<void(const std::vector<std::string>& paths)>;

    Window();
    ~Window();

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
    Window(Window&&) noexcept;
    Window& operator=(Window&&) noexcept;

    /// @brief Creates the platform window and its GL context. Native backends call gl::init().
    /// W1a browser backend creates WebGL 2; supported GLES3 calls are direct until W2.
    /// @return false on failure (e.g. no display available in headless environments).
    bool create(std::string_view title, int width, int height, const WindowHints& hints = {});
    void destroy();

    bool isOpen() const;
    /// @brief PI-2: the context request that succeeded (e.g. 3.1 after the fallback); all zero before create() or when only a legacy (version-unknown) context was available.
    ContextRequest contextRequest() const { return obtained_; }
    /// @brief PI-2: true if create() had to fall back from the first (requested) context request.
    bool usedVersionFallback() const { return fellBack_; }
    bool shouldClose() const;
    void setShouldClose(bool value);

    /// @brief Dispatches all pending OS events to the callbacks.
    void pollEvents();
    /// @brief Swaps the front/back buffers.
    void swapBuffers();
    /// @brief Makes the GL context of this window current on the calling thread.
    void makeCurrent();

    int width() const;  ///< window size in screen/CSS coordinates
    int height() const;
    int framebufferWidth() const;  ///< size in pixels (differs from width() on HiDPI)
    int framebufferHeight() const;
    /// @brief Seconds since create().
    double time() const;
    void setTitle(std::string_view title); ///< UTF-8
    /// @brief Borderless fullscreen on the monitor the window is on, and back to the size and place before.
    /// The screen resolution never changes; the new size arrives through the resize callback.
    /// @return false when that is not possible: EGL backend (surfaceless, Wayland), browser, or X11 without a window manager.
    bool setFullscreen(bool on);
    /// @brief What setFullscreen() asked for last; on macOS what the window is (the green button counts too).
    bool fullscreen() const;

    void setResizeCallback(ResizeCallback cb);
    void setKeyCallback(KeyCallback cb);
    void setMouseButtonCallback(MouseButtonCallback cb);
    void setCursorPosCallback(CursorPosCallback cb);
    /// @brief Capture the pointer for relative motion (positive right/down). Opt-in,
    /// only for a focused desktop window; false if unavailable. Disabling is idempotent.
    /// Capture hides the cursor, suppresses absolute motion, and ends on focus loss/close.
    /// The caller must explicitly reacquire after release. Call on the window thread.
    bool setPointerLocked(bool locked);
    bool pointerLocked() const;
    /// @brief Relative logical motion during pollEvents(), not raw hardware counts.
    void setRelativeCursorCallback(RelativeCursorCallback cb);
    void setScrollCallback(ScrollCallback cb);
    void setCloseCallback(CloseCallback cb);
    void setCharCallback(CharCallback cb); ///< F52
    void setDropCallback(DropCallback cb); ///< F53

    // --- F52: text clipboard + cursor shape --------------------------------------------
    /// @brief Puts UTF-8 text on the system clipboard. Win32 / Cocoa / X11 use the OS clipboard;
    /// the Wayland and surfaceless backends keep an in-process clipboard (copy/paste inside the
    /// application works, other applications do not see it). Returns false when the text could
    /// not be stored at all.
    bool setClipboardText(std::string_view utf8);
    /// @brief The clipboard text as UTF-8 ("" when empty or not text). X11 asks the selection
    /// owner and waits up to ~0.5 s; text above the X11 property limit (INCR) is not supported.
    std::string clipboardText() const;
    /// @brief Cursor over the client area (Win32/Cocoa/X11; a no-op on Wayland/surfaceless).
    void setCursorShape(CursorShape shape);

private:
    std::unique_ptr<Impl> impl_;
    ContextRequest obtained_{};
    bool fellBack_ = false;
};

} // namespace fuhgl
