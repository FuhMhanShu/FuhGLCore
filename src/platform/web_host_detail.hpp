#pragma once

#include <fuhgl/web_host.hpp>

namespace fuhgl::web::detail {

/// Strict UTF-8 validation: rejects invalid continuation bytes, overlong
/// encodings, surrogate code points, truncation and values above U+10FFFF.
inline bool validUtf8(std::string_view text) {
    std::size_t index = 0;
    while (index < text.size()) {
        const auto first = static_cast<unsigned char>(text[index++]);
        if (first < 0x80) continue;
        unsigned length = 0, codepoint = 0, minimum = 0;
        if (first >= 0xc2 && first <= 0xdf) {
            length = 1; codepoint = first & 0x1f; minimum = 0x80;
        } else if (first >= 0xe0 && first <= 0xef) {
            length = 2; codepoint = first & 0x0f; minimum = 0x800;
        } else if (first >= 0xf0 && first <= 0xf4) {
            length = 3; codepoint = first & 0x07; minimum = 0x10000;
        } else return false;
        if (text.size() - index < length) return false;
        for (unsigned i = 0; i < length; ++i) {
            const auto next = static_cast<unsigned char>(text[index++]);
            if ((next & 0xc0) != 0x80) return false;
            codepoint = (codepoint << 6) | (next & 0x3f);
        }
        if (codepoint < minimum || codepoint > 0x10ffff ||
            (codepoint >= 0xd800 && codepoint <= 0xdfff)) return false;
    }
    return true;
}

/// Never pass paths or control characters to the browser download name.
inline bool validDownloadName(std::string_view name) {
    if (name.empty() || name.size() > 255 || name == "." || name == ".." ||
        name.back() == ' ' || name.back() == '.' || !validUtf8(name)) return false;
    for (unsigned char value : name)
        if (value < 32 || value == 127 || value == '/' || value == '\\' || value == ':' ||
            value == '*' || value == '?' || value == '"' || value == '<' || value == '>' || value == '|')
            return false;
    return true;
}

/// Updating revision only for real changes allows applications to consume
/// committed text once while still showing composition and limit feedback.
inline void updateTextSnapshot(TextSnapshot& current, std::string_view text, bool composing, bool tooLarge) {
    if (tooLarge) text = {};
    if (current.utf8 != text || current.composing != composing || current.tooLarge != tooLarge) {
        if (text.empty()) current.utf8.clear();
        else current.utf8.assign(text.data(), text.size());
        current.composing = composing;
        current.tooLarge = tooLarge;
        ++current.revision;
    }
}
} // namespace fuhgl::web::detail
