#pragma once

#include <algorithm>
#include <cmath>
#include <optional>

namespace fuhgl::web::detail {

/// Pure frame pacing policy. Called for every browser animation tick; skips
/// updates/renders when a cap has not elapsed. The browser remains responsive
/// and no catch-up simulation is run after suspension. Poll window events
/// even for skipped frames. A fixed delta is intentionally independent of
/// the display refresh rate, just as on desktop.
class FrameTiming {
public:
    void reset() { elapsed_ = 0; first_ = true; }

    std::optional<float> advance(double elapsedSeconds, int maxFps, float fixedDelta) {
        const double safeElapsed = std::isfinite(elapsedSeconds) && elapsedSeconds > 0
            ? std::min(elapsedSeconds, 0.25) : 1.0 / 60.0;
        elapsed_ += safeElapsed;
        if (!first_ && maxFps > 0 && elapsed_ + 1e-6 < 1.0 / maxFps)
            return std::nullopt;
        const double delta = std::isfinite(fixedDelta) && fixedDelta > 0
            ? static_cast<double>(fixedDelta) : elapsed_;
        first_ = false;
        elapsed_ = 0;
        return static_cast<float>(std::min(delta, 0.25));
    }
private:
    double elapsed_ = 0;
    bool first_ = true;
};

} // namespace fuhgl::web::detail
