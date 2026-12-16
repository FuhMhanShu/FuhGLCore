#include <fuhgl/app.hpp>

namespace fuhgl {

App::~App() {
    // Destruction is not an implicit user callback: its captures may have
    // expired. Call requestStop() explicitly when cleanup callbacks are needed.
    loop_.stop();
    window_.destroy();
}

int App::run() {
    if (running() || !renderCb_) return 1;
    phase_ = Phase::Starting;
    stopRequested_ = false;
    frameTiming_.reset();

    profile_ = profileFor(PlatformKind::Web);
    const auto effectiveHints = hintsSet_ ? hints_ :
        (profileSet_ ? profileOverride_.hints : profile_.hints);
    // Browser Window always creates WebGL 2; only the MSAA request matters.
    profile_.hints.samples = effectiveHints.samples;
    if (!window_.create(title_, width_, height_, profile_.hints)) {
        phase_ = Phase::Idle;
        return 1;
    }

    if (initCb_ && !initCb_(window_)) {
        finishRun(AppStopReason::InitializationFailed);
        return 1;
    }
    if (shouldStop()) {
        finishRun(stopReason());
        return 0;
    }

    phase_ = Phase::Running;
    // Keep ownership in App. FrameLoop retains its own state across callbacks;
    // it does not retain App, so the documented App lifetime is mandatory.
    if (!loop_.start([this](double delta) { return browserFrame(delta); },
                     [this] { finishRun(AppStopReason::SchedulerFailed); })) {
        if (running()) finishRun(AppStopReason::SchedulerFailed);
        return 1;
    }
    return 0;
}

bool App::browserFrame(double elapsedSeconds) {
    phase_ = Phase::Frame;
    window_.pollEvents(); // also on capped/skipped frames; delivers context loss
    if (shouldStop()) {
        finishRun(stopReason());
        return false;
    }

    if (const auto delta = frameTiming_.advance(elapsedSeconds, maxFps_, fixedDt_)) {
        if (updateCb_) updateCb_(*delta);
        if (!shouldStop()) renderCb_(window_, *delta);
        if (shouldStop()) {
            finishRun(stopReason());
            return false;
        }
        window_.swapBuffers();
    }
    phase_ = Phase::Running;
    return true;
}

void App::requestStop() {
    if (phase_ == Phase::Idle || phase_ == Phase::Stopping) return;
    stopRequested_ = true;
    window_.setShouldClose(true);
    // Outside callbacks there is no need to wait for the next browser frame,
    // which might be delayed indefinitely if the tab is backgrounded.
    if (phase_ == Phase::Running) finishRun(stopReason());
}

void App::finishRun(AppStopReason reason) {
    if (phase_ == Phase::Idle || phase_ == Phase::Stopping) return;
    phase_ = Phase::Stopping;
    loop_.stop(); // cancel before user cleanup, never run another frame
    if (shutdownCb_) shutdownCb_(window_, reason);
    window_.destroy();
    stopRequested_ = false;
    phase_ = Phase::Idle;
}

} // namespace fuhgl
