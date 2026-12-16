#include "fuhgl/app.hpp"

#include <chrono>
#include <cmath>
#include <thread>

namespace fuhgl {

int App::run() {
    if (running() || !renderCb_) return 1;
    phase_ = Phase::Starting;
    stopRequested_ = false;

    // F54: select the compile-time profile before native context creation;
    // an explicit platform profile supplies hints unless setHints overrides.
    if (profileSet_) profile_ = profileOverride_;
    else if (!hintsSet_) profile_ = detectPlatformProfile();
    if (!hintsSet_) hints_ = profile_.hints;
    if (!window_.create(title_, width_, height_, hints_)) {
        phase_ = Phase::Idle;
        return 1;
    }

    if (!hintsSet_ && !profileSet_) {
        profile_ = detectPlatformProfile(gl::queryDeviceInfo());
    }
    if (initCb_ && !initCb_(window_)) {
        finishRun(AppStopReason::InitializationFailed);
        return 1;
    }

    lastTime_ = window_.time();
    phase_ = Phase::Running;
    while (!shouldStop()) {
        phase_ = Phase::Frame;
        window_.pollEvents();
        if (shouldStop()) break;

        const double now = window_.time();
        float dt = fixedDt_ > 0.f ? fixedDt_ : static_cast<float>(now - lastTime_);
        lastTime_ = now;
        if (!std::isfinite(dt) || dt <= 0.f) dt = 1.f / 60.f;
        if (dt > 0.25f) dt = 0.25f;

        if (updateCb_) updateCb_(dt);
        if (shouldStop()) break;
        renderCb_(window_, dt);
        if (shouldStop()) break;
        window_.swapBuffers();

        phase_ = Phase::Running;
        if (maxFps_ > 0) {
            const double frameTarget = 1.0 / maxFps_;
            const double elapsed = window_.time() - now;
            if (elapsed < frameTarget) {
                const auto sleepUs = static_cast<long long>((frameTarget - elapsed) * 1e6);
                std::this_thread::sleep_for(std::chrono::microseconds(sleepUs));
            }
        }
    }
    finishRun(AppStopReason::Requested);
    return 0;
}

void App::requestStop() {
    if (phase_ == Phase::Idle || phase_ == Phase::Stopping) return;
    stopRequested_ = true;
    window_.setShouldClose(true);
}

void App::finishRun(AppStopReason reason) {
    if (phase_ == Phase::Idle || phase_ == Phase::Stopping) return;
    phase_ = Phase::Stopping;
    if (shutdownCb_) shutdownCb_(window_, reason);
    // Preserve native App's historical Window ownership after successful run:
    // destruction/recreation remains owned by Window/App, not a new policy.
    // Failed initialization must not keep an unusable native context alive.
    if (reason == AppStopReason::InitializationFailed) window_.destroy();
    stopRequested_ = false;
    phase_ = Phase::Idle;
}

} // namespace fuhgl
