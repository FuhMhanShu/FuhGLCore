#pragma once

#include <functional>
#include <memory>

namespace fuhgl::web {

/// Experimental W1a browser scheduler. Own this object for as long as frames
/// should run; destruction/stop cancels the pending browser callback. Returning
/// false from the callback stops scheduling. No blocking while-loop or sleep.
/// Main browser thread only. Delta is in seconds, clamped after tab suspension.
/// The regular App and desktop graphics loader remain unchanged until W1b/W2.
class FrameLoop {
public:
    using Callback = std::function<bool(double deltaSeconds)>;

    FrameLoop();
    ~FrameLoop();
    FrameLoop(const FrameLoop&) = delete;
    FrameLoop& operator=(const FrameLoop&) = delete;

    bool start(Callback callback);
    void stop();
    bool running() const;

private:
    struct State;
    std::shared_ptr<State> state_;
};

} // namespace fuhgl::web
