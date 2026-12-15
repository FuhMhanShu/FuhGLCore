#pragma once

#include <fuhgl/web_input.hpp>
#include <algorithm>
#include <cmath>

namespace fuhgl::web::detail {

inline double normalized(double value, double minimum, double maximum) {
    return std::isfinite(value) ? std::clamp(value, minimum, maximum) : 0.0;
}

/// Standard mapping only. A complete replacement snapshot prevents stale
/// buttons or axes when a controller disconnects or focus is lost.
inline GamepadState gamepadFromSample(bool connected, const double* values) {
    GamepadState result;
    result.connected = connected;
    if (connected) {
        for (std::size_t i = 0; i < result.axes.size(); ++i)
            result.axes[i] = normalized(values[i], -1, 1);
        for (std::size_t i = 0; i < result.buttons.size(); ++i)
            result.buttons[i] = normalized(values[result.axes.size() + i], 0, 1);
    }
    return result;
}

/// Pure event accumulator. Browser events may arrive several times between
/// frames. Preserve transitions and relative movement, and bound storage when
/// a backgrounded or overloaded application cannot consume events.
class InputState {
public:
    static constexpr std::size_t maxContacts = 10, maxEvents = 128;

    void touch(TouchPhase phase, int id, double x, double y, double pressure) {
        const auto position = std::find_if(contacts_.begin(), contacts_.end(),
            [id](const TouchContact& contact) { return contact.id == id; });
        if (phase == TouchPhase::Begin) {
            if (position != contacts_.end() || contacts_.size() == maxContacts) return;
        } else if (position == contacts_.end()) return;
        // A terminal event with malformed coordinates still releases the ID.
        x = std::isfinite(x) ? x : (position == contacts_.end() ? 0 : position->x);
        y = std::isfinite(y) ? y : (position == contacts_.end() ? 0 : position->y);
        TouchContact contact{id, x, y, normalized(pressure, 0, 1)};
        if (phase == TouchPhase::Begin) contacts_.push_back(contact);
        else if (phase == TouchPhase::Move) *position = contact;
        else contacts_.erase(position);
        append({phase, contact});
    }

    void setLock(PointerLockState state) {
        lock_ = state;
        if (state != PointerLockState::Locked) relativeX_ = relativeY_ = 0;
    }
    void motion(double x, double y) {
        if (lock_ != PointerLockState::Locked) return;
        if (std::isfinite(x)) relativeX_ = normalized(relativeX_ + x, -1e9, 1e9);
        if (std::isfinite(y)) relativeY_ = normalized(relativeY_ + y, -1e9, 1e9);
    }
    /// Focus loss cancels held contacts and discards unconsumed mouse motion.
    void cancel() {
        for (auto contact : contacts_) {
            contact.pressure = 0;
            append({TouchPhase::Cancel, contact});
        }
        contacts_.clear();
        relativeX_ = relativeY_ = 0;
    }
    void consume(InputFrame& frame) {
        frame.pointerLock = lock_;
        frame.relativeX = relativeX_;
        frame.relativeY = relativeY_;
        frame.contacts = contacts_;
        frame.touchEvents.swap(events_);
        events_.clear();
        frame.touchEventsOverflowed = overflowed_;
        overflowed_ = false;
        relativeX_ = relativeY_ = 0;
    }
private:
    void append(TouchEvent event) {
        if (events_.size() == maxEvents) { overflowed_ = true; return; }
        events_.push_back(event);
    }
    PointerLockState lock_ = PointerLockState::Unavailable;
    double relativeX_ = 0, relativeY_ = 0;
    std::vector<TouchContact> contacts_;
    std::vector<TouchEvent> events_;
    bool overflowed_ = false;
};

} // namespace fuhgl::web::detail
