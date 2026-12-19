#pragma once

/// @file app.hpp
/// @brief F55: fuhgl::App encapsulates window creation, event polling,
/// initialization, per-frame callbacks, presentation and shutdown.
/// Native run() remains blocking. Emscripten run() starts an asynchronous
/// scheduler: retain the App and its callback dependencies until stopped.

#include "window.hpp"
#include "platform.hpp"
#if defined(__EMSCRIPTEN__)
#include "web_frame_loop.hpp"
#include "web_frame_timing.hpp"
#endif
#include <functional>
#include <string>
#include <string_view>
#include <utility>

#define FUHGL_APP_F55 1

namespace fuhgl {

/// Why an initialized App lifecycle ended. A rejected run() without a window
/// (e.g. missing render callback) does not invoke onShutdown.
enum class AppStopReason { Requested, ContextLost, InitializationFailed, SchedulerFailed };

/// @brief Common App entry point. Desktop: stack App + run(); browser: keep
/// the App alive (e.g. static or owner-managed) because run() returns after
/// starting requestAnimationFrame. Never move or destroy it inside a callback.
/// On browser, the GL loader is filled from the WebGL 2 context (W2a); direct GLES3 calls also work.
class App {
public:
    using InitCallback = std::function<bool(Window& window)>;
    using UpdateCallback = std::function<void(float dt)>;
    using RenderCallback = std::function<void(Window& window, float dt)>;
    using ShutdownCallback = std::function<void(Window& window, AppStopReason reason)>;

    App() = default;
#if defined(__EMSCRIPTEN__)
    /// Cancels pending frames and destroys the context without calling user
    /// code. Explicit requestStop() is the orderly shutdown path.
    ~App();
    App(const App&) = delete;
    App& operator=(const App&) = delete;
    App(App&&) = delete;
    App& operator=(App&&) = delete;
#endif

    App& setTitle(std::string_view title) { title_ = title; return *this; }
    App& setSize(int width, int height) { width_ = width; height_ = height; return *this; }

    /// Explicit hints override any platform preset.
    App& setHints(const WindowHints& hints) { hints_ = hints; hintsSet_ = true; return *this; }
    /// Explicit profile supplies default hints; the browser always reports Web.
    App& setPlatformProfile(const PlatformProfile& profile) {
        profileOverride_ = profile; profile_ = profile; profileSet_ = true; return *this;
    }
    /// Fixed seconds per frame (default 1/60); 0 uses elapsed time, capped at .25s.
    App& setFixedDeltaTime(float dt) { fixedDt_ = dt; return *this; }
    /// Frame-rate cap (0 = uncapped). Browser pacing skips frames, never sleeps.
    App& setMaxFps(int fps) { maxFps_ = fps; return *this; }

    /// Called once after successful Window::create(). Return false to abort
    /// startup. onShutdown still runs, so partially initialized resources can
    /// be released. All App callbacks must return normally, not throw.
    App& onInit(InitCallback cb) { initCb_ = std::move(cb); return *this; }
    App& onUpdate(UpdateCallback cb) { updateCb_ = std::move(cb); return *this; }
    /// Required. The App presents after rendering unless a stop was requested.
    App& onRender(RenderCallback cb) { renderCb_ = std::move(cb); return *this; }
    /// Called exactly once for an explicitly ended lifecycle with a created
    /// window, before browser context destruction. On ContextLost, isOpen()
    /// is false: release CPU/host resources, do not issue GL calls.
    App& onShutdown(ShutdownCallback cb) { shutdownCb_ = std::move(cb); return *this; }

    /// Native: returns at exit; browser: returns immediately after scheduling.
    /// 0 = success (browser startup accepted), 1 = startup failure or active App.
    /// Do not change callback registrations during a running lifecycle.
    int run();

    /// Request an orderly stop; inside callbacks it is deferred until the
    /// callback returns. In the idle browser between frames, stop immediately.
    void requestStop();
    /// True during initialization, frames and shutdown (also prevents reentry).
    bool running() const { return phase_ != Phase::Idle; }

    Window& window() { return window_; }
    const Window& window() const { return window_; }
    const PlatformProfile& platformProfile() const { return profile_; }

private:
    enum class Phase { Idle, Starting, Running, Frame, Stopping };
    void finishRun(AppStopReason reason);
    bool shouldStop() const { return stopRequested_ || window_.shouldClose(); }
    AppStopReason stopReason() const {
        return window_.isOpen() ? AppStopReason::Requested : AppStopReason::ContextLost;
    }

    Window window_;
    std::string title_ = "FuhGLCore";
    int width_ = 1280;
    int height_ = 720;
    WindowHints hints_{};
    bool hintsSet_ = false;
    PlatformProfile profile_{};
    PlatformProfile profileOverride_{};
    bool profileSet_ = false;
    float fixedDt_ = 1.f / 60.f;
    int maxFps_ = 0;
    InitCallback initCb_;
    UpdateCallback updateCb_;
    RenderCallback renderCb_;
    ShutdownCallback shutdownCb_;
    Phase phase_ = Phase::Idle;
    bool stopRequested_ = false;
#if defined(__EMSCRIPTEN__)
    bool browserFrame(double elapsedSeconds);
    web::detail::FrameTiming frameTiming_;
    web::FrameLoop loop_; // destroyed before window_ and callbacks
#else
    double lastTime_ = 0.0;
#endif
};

} // namespace fuhgl
