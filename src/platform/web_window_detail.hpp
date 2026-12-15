#pragma once

#include <fuhgl/window.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <string_view>

namespace fuhgl::web::detail {

/// CSS pixels are used by the input callbacks. The *separate* backing store is
/// sized in device pixels. Never request an invalid or oversized drawing buffer.
struct CanvasExtent {
    int width = 0, height = 0, framebufferWidth = 0, framebufferHeight = 0;
};
inline CanvasExtent canvasExtent(double cssWidth, double cssHeight, double dpr,
                                 int maxWidth, int maxHeight) {
    if (!std::isfinite(cssWidth) || !std::isfinite(cssHeight) ||
        cssWidth <= 0 || cssHeight <= 0 || maxWidth <= 0 || maxHeight <= 0) return {};
    if (!std::isfinite(dpr) || dpr <= 0) dpr = 1;
    const auto pixel = [](double value, int limit) {
        return static_cast<int>(std::round(std::clamp(value, 1.0, static_cast<double>(limit))));
    };
    return {pixel(cssWidth, std::numeric_limits<int>::max()), pixel(cssHeight, 2147483647),
            pixel(cssWidth * dpr, maxWidth), pixel(cssHeight * dpr, maxHeight)};
}

/// Event.code is a physical key, independent of OS locale. Text input/IME is a
/// separate concern (W1b), never infer Unicode text from physical scancodes.
inline Key keyFromCode(std::string_view code) {
    if (code.size() == 4 && code.substr(0, 3) == "Key" && code[3] >= 'A' && code[3] <= 'Z')
        return static_cast<Key>(static_cast<int>(Key::A) + code[3] - 'A');
    if (code.size() == 6 && code.substr(0, 5) == "Digit" && code[5] >= '0' && code[5] <= '9')
        return static_cast<Key>(static_cast<int>(Key::Digit0) + code[5] - '0');
    if (code.size() == 2 && code[0] == 'F' && code[1] >= '1' && code[1] <= '9')
        return static_cast<Key>(static_cast<int>(Key::F1) + code[1] - '1');
    const struct { std::string_view name; Key value; } entries[] = {
        {"F10", Key::F10}, {"F11", Key::F11}, {"F12", Key::F12},
        {"Escape", Key::Escape}, {"Space", Key::Space},
        {"ArrowLeft", Key::Left}, {"ArrowRight", Key::Right},
        {"ArrowUp", Key::Up}, {"ArrowDown", Key::Down},
        {"ShiftLeft", Key::LeftShift}, {"ShiftRight", Key::RightShift},
        {"ControlLeft", Key::LeftControl}, {"ControlRight", Key::RightControl},
        {"AltLeft", Key::LeftAlt}, {"AltRight", Key::RightAlt},
        {"Enter", Key::Enter}, {"Backspace", Key::Backspace}, {"Delete", Key::Delete},
        {"Insert", Key::Insert}, {"Tab", Key::Tab}, {"Home", Key::Home}, {"End", Key::End},
        {"PageUp", Key::PageUp}, {"PageDown", Key::PageDown}
    };
    for (const auto& entry : entries) if (entry.name == code) return entry.value;
    return Key::Unknown;
}

/// Same bounded delta semantics as native App: do not simulate a giant frame
/// after a background tab resumes.
inline double frameDelta(double nowMilliseconds, double previousMilliseconds, bool first) {
    const double seconds = (nowMilliseconds - previousMilliseconds) / 1000.0;
    return first || !std::isfinite(seconds) || seconds <= 0 ? 1.0 / 60.0 : std::min(seconds, 0.25);
}

} // namespace fuhgl::web::detail
