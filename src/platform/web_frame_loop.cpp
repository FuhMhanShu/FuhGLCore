#include <fuhgl/web_frame_loop.hpp>
#include "web_window_detail.hpp"

#include <emscripten/html5.h>
#include <utility>
#include <cstdint>

namespace fuhgl::web {

struct FrameLoop::State : std::enable_shared_from_this<State> {
    Callback callback;
    FailureCallback onFailure;
    long pending = 0;
    bool active = false;
    bool first = true;
    double previous = 0;
    std::uint64_t generation = 0;

    static EM_BOOL tick(double timestamp, void* user) {
        // Retain state even if the user's callback stops or destroys its owner.
        auto state = static_cast<State*>(user)->shared_from_this();
        state->pending = 0;
        if (!state->active) return EM_FALSE;
        const auto generation = state->generation;
        const auto delta = detail::frameDelta(timestamp, state->previous, state->first);
        state->previous = timestamp;
        state->first = false;
        auto callback = state->callback;
        const bool keepRunning = callback(delta);
        if (state->active && generation == state->generation) {
            if (keepRunning) state->schedule();
            else state->cancel();
        }
        return EM_FALSE; // request_animation_frame is a one-shot callback
    }

    bool schedule() {
        pending = emscripten_request_animation_frame(&tick, this);
        if (pending <= 0) {
            auto failure = std::move(onFailure);
            cancel();
            if (failure) failure();
            return false;
        }
        return true;
    }

    void cancel() {
        ++generation; // a callback may stop and restart the same scheduler
        active = false;
        if (pending > 0) emscripten_cancel_animation_frame(pending);
        pending = 0;
        callback = {};
        onFailure = {};
    }
};

FrameLoop::FrameLoop() : state_(std::make_shared<State>()) {}
FrameLoop::~FrameLoop() { stop(); }

bool FrameLoop::start(Callback callback, FailureCallback onFailure) {
    auto state = state_; // retain even if a failure callback destroys its owner
    if (!callback || state->active) return false;
    state->callback = std::move(callback);
    state->onFailure = std::move(onFailure);
    state->first = true;
    state->active = true;
    ++state->generation;
    return state->schedule();
}

void FrameLoop::stop() { state_->cancel(); }
bool FrameLoop::running() const { return state_->active; }

} // namespace fuhgl::web

