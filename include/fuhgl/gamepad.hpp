#pragma once

/// @file gamepad.hpp
/// @brief F59: game controllers on the desktop. Polled once per frame, no window needed. Browsers: web_input.hpp.

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace fuhgl {

/// Named as on an Xbox controller, meant by place: A is the lower button, which other makers call cross or B.
enum class PadButton : int { A, B, X, Y, LeftBumper, RightBumper, Back, Start, Guide, LeftStick, RightStick, Up, Down, Left, Right, Count };

struct PadState {
    int id = 0;        ///< the same for as long as the controller stays connected
    std::string name;
    std::uint32_t buttons = 0;
    float leftX = 0.f, leftY = 0.f, rightX = 0.f, rightY = 0.f; ///< -1..1 as measured, y up; see padStick()
    float leftTrigger = 0.f, rightTrigger = 0.f;                ///< 0..1
    bool down(PadButton button) const noexcept { return (buttons >> int(button)) & 1u; }
};

struct PadStick { float x = 0.f, y = 0.f; };
/// A stick at rest is never quite zero: nothing inside the dead zone, from there evenly up to length 1.
PadStick padStick(float x, float y, float deadZone = 0.2f);

/// Linux: evdev, needs read access to /dev/input/event* (desktops grant it to whoever is logged in).
/// Windows: XInput, so controllers of other makers only through Steam or their driver. macOS: GameController framework.
/// Elsewhere the list stays empty.
class Gamepads {
public:
    Gamepads();
    ~Gamepads();
    Gamepads(const Gamepads&) = delete;
    Gamepads& operator=(const Gamepads&) = delete;

    /// Reads every connected controller. New ones are found within about two seconds.
    const std::vector<PadState>& poll();
    const std::vector<PadState>& pads() const noexcept { return pads_; }

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    std::vector<PadState> pads_;
};

} // namespace fuhgl
