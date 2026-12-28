// F59 gamepads: how raw readings become a PadState. Pure; no controller needed, none expected on the test machine.
#include "test_framework.hpp"
#include "tests.hpp"

#include "../src/platform/gamepad_detail.hpp"

#include <cmath>
#include <map>
#include <set>

using namespace fuhgl;

namespace {
struct Fake {
    std::set<int> keys;
    std::map<int, detail::EvdevSample::Axis> axes;
    PadState read(int vendor = 0x045e) const {
        detail::EvdevSample sample;
        sample.from = this;
        sample.vendor = vendor;
        sample.key = [](const void* from, int code) { return static_cast<const Fake*>(from)->keys.count(code) != 0; };
        sample.axis = [](const void* from, int code) {
            const auto& all = static_cast<const Fake*>(from)->axes;
            const auto found = all.find(code);
            return found == all.end() ? detail::EvdevSample::Axis{} : found->second;
        };
        PadState pad;
        detail::readEvdev(pad, sample);
        return pad;
    }
};
} // namespace

void runGamepadTests() {
    // --- sticks: dead zone, evenly outside it, never longer than 1 ---
    CHECK(padStick(0.1f, -0.1f).x == 0.f && padStick(0.f, 0.f).y == 0.f);
    CHECK_NEAR(padStick(1.f, 0.f).x, 1.f, 1e-5f);
    CHECK_NEAR(padStick(0.6f, 0.f).x, 0.5f, 1e-5f);
    { const auto corner = padStick(1.f, 1.f); CHECK_NEAR(std::hypot(corner.x, corner.y), 1.f, 1e-5f); }
    CHECK(padStick(0.21f, 0.f).x < 0.02f); // no jump at the edge
    CHECK(padStick(NAN, 0.f).x == 0.f);

    // --- XInput ---
    { PadState pad; detail::xinputButtons(pad, 0x1000 | 0x0001 | 0x0010);
      CHECK(pad.down(PadButton::A) && pad.down(PadButton::Up) && pad.down(PadButton::Start) && !pad.down(PadButton::B)); }

    // --- evdev: a controller with triggers on Z and RZ and a hat ---
    {
        Fake pad;
        pad.keys = {0x130, 0x133, 0x13b};
        pad.axes = {{0x00, {true, 32767, -32768, 32767}}, {0x01, {true, -32768, -32768, 32767}}, {0x02, {true, 255, 0, 255}}, {0x03, {true, 0, -32768, 32767}},
                    {0x04, {true, 32767, -32768, 32767}}, {0x05, {true, 0, 0, 255}}, {0x10, {true, -1, -1, 1}}, {0x11, {true, 0, -1, 1}}};
        const auto state = pad.read();
        CHECK(state.down(PadButton::A) && state.down(PadButton::X) && !state.down(PadButton::Y) && state.down(PadButton::Start));
        CHECK(state.down(PadButton::Left) && !state.down(PadButton::Right) && !state.down(PadButton::Up));
        CHECK_NEAR(state.leftX, 1.f, 1e-4f);
        CHECK_NEAR(state.leftY, 1.f, 1e-4f); // pushed away is up
        CHECK_NEAR(state.rightY, -1.f, 1e-4f);
        CHECK_NEAR(state.leftTrigger, 1.f, 1e-4f);
        CHECK_NEAR(state.rightTrigger, 0.f, 1e-4f);
        CHECK(pad.read(0x054c).down(PadButton::Y)); // Sony reports by place
    }
    // --- pedals instead of trigger axes, 8-bit sticks ---
    {
        Fake pad;
        pad.axes = {{0x02, {true, 255, 0, 255}}, {0x05, {true, 0, 0, 255}}, {0x09, {true, 1023, 0, 1023}}, {0x0a, {true, 0, 0, 1023}}};
        const auto state = pad.read();
        CHECK_NEAR(state.rightX, 1.f, 1e-4f);
        CHECK_NEAR(state.rightY, 1.f, 1e-4f);
        CHECK_NEAR(state.rightTrigger, 1.f, 1e-4f);
        CHECK_NEAR(state.leftTrigger, 0.f, 1e-4f);
    }
    // --- triggers that are only buttons, and an axis without a range ---
    {
        Fake pad;
        pad.keys = {0x139};
        pad.axes = {{0x00, {true, 5, 0, 0}}};
        const auto state = pad.read();
        CHECK(state.rightTrigger == 1.f && state.leftTrigger == 0.f && state.leftX == 0.f);
    }
    // --- the backend of this machine opens, reads and closes ---
    { Gamepads all; all.poll(); all.poll(); CHECK(all.pads().size() < 64); }
}
