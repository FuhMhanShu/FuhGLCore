#pragma once

#include <functional>
#include <memory>

namespace fuhgl::web {

/// Experimental W1a browser scheduler. Own this object for as long as frames
/// should run; destruction/stop cancels the pending browser callback. Returning
/// false from the callback stops scheduling. No blocking while-loop or sleep.
/// Main browser thread only. Delta is in seconds, clamped after tab suspension.
/// Used by the browser App. The desktop GL loader is not linked until W2.
class FrameLoop {
public:
    using Callback = std::function<bool(double deltaSeconds)>;
    using FailureCallback = std::function<void()>;

    FrameLoop();
    ~FrameLoop();
    FrameLoop(const FrameLoop&) = delete;
    FrameLoop& operator=(const FrameLoop&) = delete;

    /// If either the initial or a later scheduling request fails, stop and
    /// invoke onFailure once (after clearing pending state).
    bool start(Callback callback, FailureCallback onFailure = {});
    void stop();
    bool running() const;

private:
    struct State;
    std::shared_ptr<State> state_;
};

} // namespace fuhgl::web

