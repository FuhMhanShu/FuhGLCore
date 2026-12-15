#include "../../src/platform/web_input_detail.hpp"
#include <cstdlib>
#include <iostream>
#include <limits>

using namespace fuhgl::web;
using namespace fuhgl::web::detail;
#define CHECK(condition) do { if (!(condition)) { std::cerr << "Failed: " #condition << " at " << __LINE__ << '\n'; return EXIT_FAILURE; } } while (false)

int main() {
    InputState state;
    InputFrame frame;
    state.touch(TouchPhase::Begin, 7, 10, 20, .5);
    state.touch(TouchPhase::Begin, 8, 30, 40, .8);
    state.touch(TouchPhase::Begin, 7, 100, 100, 1); // duplicate
    state.touch(TouchPhase::Move, 7, 12, 21, .7);
    state.touch(TouchPhase::End, 99, 0, 0, 0); // unknown ID
    state.consume(frame);
    CHECK(frame.contacts.size() == 2 && frame.touchEvents.size() == 3);
    CHECK(frame.contacts[0].id == 7 && frame.contacts[0].x == 12);
    state.touch(TouchPhase::End, 7, 12, 21, 0);
    state.cancel();
    state.consume(frame);
    CHECK(frame.contacts.empty() && frame.touchEvents.size() == 2);
    CHECK(frame.touchEvents[0].phase == TouchPhase::End && frame.touchEvents[1].phase == TouchPhase::Cancel);
    state.consume(frame);
    CHECK(frame.touchEvents.empty() && !frame.touchEventsOverflowed);

    state.motion(30, 30);
    state.setLock(PointerLockState::Locked);
    state.motion(2, 4);
    state.motion(-1, 6);
    state.consume(frame);
    CHECK(frame.pointerLock == PointerLockState::Locked && frame.relativeX == 1 && frame.relativeY == 10);
    state.consume(frame);
    CHECK(frame.relativeX == 0 && frame.relativeY == 0);
    state.motion(5, 5);
    state.setLock(PointerLockState::Unlocked);
    state.consume(frame);
    CHECK(frame.relativeX == 0 && frame.relativeY == 0);

    for (int i = 0; i < 11; ++i) state.touch(TouchPhase::Begin, i, 0, 0, 1);
    for (int i = 0; i < 150; ++i) state.touch(TouchPhase::Move, 0, i, 0, 2);
    state.consume(frame);
    CHECK(frame.contacts.size() == 10 && frame.contacts[0].x == 149 && frame.contacts[0].pressure == 1);
    CHECK(frame.touchEvents.size() == InputState::maxEvents && frame.touchEventsOverflowed);
    state.cancel();
    state.consume(frame);
    CHECK(frame.contacts.empty() && frame.touchEvents.size() == 10 && !frame.touchEventsOverflowed);
    double values[21]{};
    values[0] = 2; values[1] = -3; values[2] = std::numeric_limits<double>::quiet_NaN();
    values[4] = .75; values[5] = -2; values[6] = 8;
    auto pad = gamepadFromSample(true, values);
    CHECK(pad.connected && pad.axes[0] == 1 && pad.axes[1] == -1 && pad.axes[2] == 0);
    CHECK(pad.buttons[0] == .75 && pad.buttons[1] == 0 && pad.buttons[2] == 1);
    pad = gamepadFromSample(false, values);
    CHECK(!pad.connected && pad.axes[0] == 0 && pad.buttons[0] == 0);
    std::cout << "Input accumulator and standard gamepad normalization passed\n";
}
