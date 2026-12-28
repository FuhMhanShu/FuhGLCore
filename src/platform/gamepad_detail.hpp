#pragma once
/// Pure parts of the gamepad backends, tested in tests/test_gamepad.cpp.
#include <fuhgl/gamepad.hpp>

#include <algorithm>

namespace fuhgl::detail {

inline void set(PadState& pad, PadButton button, bool down) {
    if (down) pad.buttons |= 1u << int(button);
}
/// Any range to 0..1; a device without a range gives 0.
inline float share(int value, int minimum, int maximum) {
    if (maximum <= minimum) return 0.f;
    return std::clamp(float(double(value) - minimum) / float(double(maximum) - minimum), 0.f, 1.f);
}
inline float centred(int value, int minimum, int maximum) { return maximum <= minimum ? 0.f : share(value, minimum, maximum) * 2.f - 1.f; }

/// XInput's sixteen bits, as documented for XINPUT_GAMEPAD.wButtons.
inline void xinputButtons(PadState& pad, unsigned bits) {
    constexpr struct { unsigned bit; PadButton button; } all[] = {
        {0x0001, PadButton::Up}, {0x0002, PadButton::Down}, {0x0004, PadButton::Left}, {0x0008, PadButton::Right},
        {0x0010, PadButton::Start}, {0x0020, PadButton::Back}, {0x0040, PadButton::LeftStick}, {0x0080, PadButton::RightStick},
        {0x0100, PadButton::LeftBumper}, {0x0200, PadButton::RightBumper}, {0x0400, PadButton::Guide},
        {0x1000, PadButton::A}, {0x2000, PadButton::B}, {0x4000, PadButton::X}, {0x8000, PadButton::Y}};
    for (const auto& one : all) set(pad, one.button, (bits & one.bit) != 0);
}

/// What evdev reports for one controller; codes as in <linux/input-event-codes.h>.
struct EvdevSample {
    struct Axis { bool there = false; int value = 0, minimum = 0, maximum = 0; };
    bool (*key)(const void* from, int code) = nullptr;
    Axis (*axis)(const void* from, int code) = nullptr;
    const void* from = nullptr;
    int vendor = 0;
};
inline void readEvdev(PadState& pad, const EvdevSample& in) {
    const auto key = [&](int code) { return in.key(in.from, code); };
    // The kernel names X and Y by place; the Xbox driver reports them by what is printed on them.
    const bool byPlace = in.vendor == 0x054c || in.vendor == 0x057e; // Sony, Nintendo
    set(pad, PadButton::A, key(0x130));
    set(pad, PadButton::B, key(0x131));
    set(pad, PadButton::X, key(byPlace ? 0x134 : 0x133));
    set(pad, PadButton::Y, key(byPlace ? 0x133 : 0x134));
    set(pad, PadButton::LeftBumper, key(0x136));
    set(pad, PadButton::RightBumper, key(0x137));
    set(pad, PadButton::Back, key(0x13a));
    set(pad, PadButton::Start, key(0x13b));
    set(pad, PadButton::Guide, key(0x13c));
    set(pad, PadButton::LeftStick, key(0x13d));
    set(pad, PadButton::RightStick, key(0x13e));
    set(pad, PadButton::Up, key(0x220));
    set(pad, PadButton::Down, key(0x221));
    set(pad, PadButton::Left, key(0x222));
    set(pad, PadButton::Right, key(0x223));
    const auto stick = [&](int code) { const auto a = in.axis(in.from, code); return a.there ? centred(a.value, a.minimum, a.maximum) : 0.f; };
    const auto trigger = [&](int code, int button) { const auto a = in.axis(in.from, code); return a.there ? share(a.value, a.minimum, a.maximum) : key(button) ? 1.f : 0.f; };
    pad.leftX = stick(0x00);
    pad.leftY = -stick(0x01);
    // Pads with gas and brake (some over Bluetooth) have the right stick on Z and RZ, all others the triggers.
    const bool pedals = in.axis(in.from, 0x09).there;
    pad.rightX = stick(pedals ? 0x02 : 0x03);
    pad.rightY = -stick(pedals ? 0x05 : 0x04);
    pad.leftTrigger = trigger(pedals ? 0x0a : 0x02, 0x138);
    pad.rightTrigger = trigger(pedals ? 0x09 : 0x05, 0x139);
    const float x = stick(0x10), y = stick(0x11); // the cross as a "hat"
    set(pad, PadButton::Left, x < -.5f);
    set(pad, PadButton::Right, x > .5f);
    set(pad, PadButton::Up, y < -.5f);
    set(pad, PadButton::Down, y > .5f);
}

} // namespace fuhgl::detail
