#pragma once

/// @file app.hpp
/// @brief F55: fuhgl::App — a minimal framework entry point that encapsulates the
/// window creation, event loop, delta-time and swapchain into one run() call.
/// Backward compatible: existing code that drives Window directly is unaffected.

#include "window.hpp"
#include "platform.hpp"

#include <functional>
#include <string>
#include <string_view>

#define FUHGL_APP_F55 1 // feature macro: fuhgl::App framework entry point

namespace fuhgl {

/// @brief F55: minimal application framework around fuhgl::Window.
///
/// Usage:
/// @code
///   fuhgl::App app;
///   app.setTitle("Demo").setSize(1280, 720);
///   app.onRender([](fuhgl::Window& w, float dt) {
///       // ... draw ...
///       w.swapBuffers();
///   });
///   return app.run();
/// @endcode
///
/// The app auto-detects the platform (F54) and picks matching WindowHints unless
/// overridden via setHints(). The render callback receives the window and the
/// frame delta time; swapBuffers() is called automatically after onRender unless
/// the callback calls it itself (detected via a flag).
class App {
public:
    /// @brief Called once per frame before rendering. Receives delta time in seconds.
    using UpdateCallback = std::function<void(float dt)>;
    /// @brief Called once per frame to render. Receives the window and delta time.
    /// swapBuffers() is called automatically after this callback returns.
    using RenderCallback = std::function<void(Window& window, float dt)>;

    App() = default;

    /// @brief Window title (default "FuhGLCore").
    App& setTitle(std::string_view title) { title_ = title; return *this; }
    /// @brief Initial window size in screen coordinates (default 1280x720).
    App& setSize(int width, int height) { width_ = width; height_ = height; return *this; }
    /// @brief Override the window creation hints. By default the platform profile (F54) is used.
    App& setHints(const WindowHints& hints) { hints_ = hints; hintsSet_ = true; return *this; }
    /// @brief Use a specific platform profile instead of auto-detection (F54).
    App& setPlatformProfile(const PlatformProfile& profile) { profile_ = profile; return *this; }
    /// @brief Fixed delta time per frame in seconds (default 1/60). Set 0 to use real elapsed time.
    App& setFixedDeltaTime(float dt) { fixedDt_ = dt; return *this; }
    /// @brief Optional frame-rate cap in frames per second (0 = uncapped, default).
    App& setMaxFps(int fps) { maxFps_ = fps; return *this; }

    /// @brief Register the per-frame update callback (optional).
    App& onUpdate(UpdateCallback cb) { updateCb_ = std::move(cb); return *this; }
    /// @brief Register the render callback (required — run() returns 1 without one).
    App& onRender(RenderCallback cb) { renderCb_ = std::move(cb); return *this; }

    /// @brief Create the window and run the main loop until the window is closed.
    /// @return 0 on normal exit, 1 if window creation failed or no render callback was set.
    int run();

    /// @brief Access the underlying window (valid only inside/after run()).
    Window& window() { return window_; }
    const Window& window() const { return window_; }

    /// @brief The platform profile that was used (after run() or auto-detected lazily).
    const PlatformProfile& platformProfile() const { return profile_; }

private:
    Window window_;
    std::string title_ = "FuhGLCore";
    int width_ = 1280;
    int height_ = 720;
    WindowHints hints_{};
    bool hintsSet_ = false;
    PlatformProfile profile_{};
    float fixedDt_ = 1.f / 60.f;
    int maxFps_ = 0;
    UpdateCallback updateCb_;
    RenderCallback renderCb_;
    double lastTime_ = 0.0;
};

} // namespace fuhgl
