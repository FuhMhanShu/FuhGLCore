#pragma once

/// @file web_input.hpp
/// @brief Optional main-thread browser input adapter for FuhGLCore::web_platform.
/// The desktop Window API remains unchanged. Create a Window first, attach Input
/// to the same host #canvas, and stop Input before destroying the Window.

#include <array>
#include <cstddef>
#include <memory>
#include <vector>

namespace fuhgl::web {

enum class PointerLockState { Unavailable, Unlocked, Pending, Locked, Rejected };
enum class TouchPhase { Begin, Move, End, Cancel };

/// Coordinates are CSS pixels relative to the canvas, not framebuffer pixels.
/// IDs remain stable for the lifetime of a contact; browser IDs may be reused.
struct TouchContact {
    int id = 0;
    double x = 0, y = 0, pressure = 0;
};
struct TouchEvent {
    TouchPhase phase = TouchPhase::Begin;
    TouchContact contact;
};

/// The browser's Standard Gamepad mapping, with raw normalized values.
/// Axes: left x/y, right x/y. Buttons follow the Web Gamepad standard.
/// Unknown/non-standard mappings are deliberately not silently remapped.
struct GamepadState {
    bool connected = false;
    std::array<double, 4> axes{};
    std::array<double, 17> buttons{};
};

/// One frame's state. Store a copy if it must survive the next poll().
struct InputFrame {
    PointerLockState pointerLock = PointerLockState::Unavailable;
    double relativeX = 0, relativeY = 0; ///< accumulated locked-mouse movement
    std::vector<TouchContact> contacts;  ///< currently held contacts (up to 10)
    std::vector<TouchEvent> touchEvents; ///< transitions since the preceding poll
    bool touchEventsOverflowed = false;  ///< reconcile using contacts if true
    static constexpr std::size_t gamepadSlots = 16;
    std::array<GamepadState, gamepadSlots> gamepads{}; ///< indexed by browser index
};

/// RAII adapter, one active instance per page. DOM listeners only update
/// internal state; no application callback runs inside a browser event handler.
class Input {
public:
    Input();
    ~Input();
    Input(const Input&) = delete;
    Input& operator=(const Input&) = delete;
    Input(Input&&) = delete;
    Input& operator=(Input&&) = delete;

    /// @return false if already attached, another adapter owns the canvas, or
    /// the host canvas is missing. Focusability is supplied by the host.
    bool start();
    /// Remove listeners, release pointer lock/capture and clear all state.
    void stop();
    bool isActive() const;
    /// Read and consume accumulated events; resample gamepads. Call once
    /// per animation frame, alongside Window::pollEvents().
    const InputFrame& poll();
    /// Call synchronously from a trusted host gesture (e.g. button click).
    /// true means issued, not granted. Inspect the next frame's lock state.
    bool requestPointerLock();
    void exitPointerLock();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace fuhgl::web
