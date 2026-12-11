#include "fuhgl/app.hpp"

#include <chrono>
#include <thread>

namespace fuhgl {

int App::run() {
    if (!renderCb_) return 1;

    // F54: auto-detect platform profile if the user did not set explicit hints.
    if (!hintsSet_) {
        // Try runtime detection first (needs a context — we don't have one yet),
        // so start with the compile-time profile; refine after window creation.
        profile_ = detectPlatformProfile();
        hints_ = profile_.hints;
    }

    if (!window_.create(title_, width_, height_, hints_)) return 1;

    // F54: refine the profile now that we have a live GL context.
    if (!hintsSet_) {
        profile_ = detectPlatformProfile(gl::queryDeviceInfo());
    }

    lastTime_ = window_.time();
    while (!window_.shouldClose()) {
        window_.pollEvents();

        const double now = window_.time();
        float dt = fixedDt_ > 0.f ? fixedDt_ : static_cast<float>(now - lastTime_);
        lastTime_ = now;
        if (dt <= 0.f) dt = 1.f / 60.f;
        if (dt > 0.25f) dt = 0.25f; // clamp huge gaps (debugger pause)

        if (updateCb_) updateCb_(dt);
        renderCb_(window_, dt);
        window_.swapBuffers();

        if (maxFps_ > 0) {
            const double frameTarget = 1.0 / maxFps_;
            const double elapsed = window_.time() - now;
            if (elapsed < frameTarget) {
                const auto sleepUs = static_cast<long long>((frameTarget - elapsed) * 1e6);
                std::this_thread::sleep_for(std::chrono::microseconds(sleepUs));
            }
        }
    }
    return 0;
}

} // namespace fuhgl
