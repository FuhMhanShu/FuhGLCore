#pragma once

// F52: small helpers shared by the window backends (header-only, no platform includes).

#include <string>
#include <string_view>
#include <vector>

namespace fuhgl::textutil {

/// @brief Appends one code point as UTF-8 (invalid code points -> U+FFFD).
inline void appendUtf8(std::string& out, char32_t cp) {
    if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

/// @brief UTF-8 -> UTF-16 code units (invalid sequences become U+FFFD).
inline std::u16string utf8ToUtf16(std::string_view s) {
    std::u16string out;
    for (std::size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        char32_t cp = 0xFFFD;
        int len = 1;
        if (c < 0x80) { cp = c; }
        else if ((c >> 5) == 0x6 && i + 1 < s.size()) { cp = ((c & 0x1Fu) << 6) | (s[i + 1] & 0x3F); len = 2; }
        else if ((c >> 4) == 0xE && i + 2 < s.size()) { cp = ((c & 0x0Fu) << 12) | ((s[i + 1] & 0x3Fu) << 6) | (s[i + 2] & 0x3F); len = 3; }
        else if ((c >> 3) == 0x1E && i + 3 < s.size()) { cp = ((c & 0x07u) << 18) | ((s[i + 1] & 0x3Fu) << 12) | ((s[i + 2] & 0x3Fu) << 6) | (s[i + 3] & 0x3F); len = 4; }
        i += static_cast<std::size_t>(len);
        if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
        if (cp >= 0x10000) {
            cp -= 0x10000;
            out += static_cast<char16_t>(0xD800 + (cp >> 10));
            out += static_cast<char16_t>(0xDC00 + (cp & 0x3FF));
        } else {
            out += static_cast<char16_t>(cp);
        }
    }
    return out;
}

/// @brief UTF-16 -> UTF-8 (lone surrogates become U+FFFD).
inline std::string utf16ToUtf8(std::u16string_view s) {
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        char32_t cp = s[i];
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < s.size() && s[i + 1] >= 0xDC00 && s[i + 1] <= 0xDFFF) {
            cp = 0x10000 + ((cp - 0xD800) << 10) + (s[i + 1] - 0xDC00);
            ++i;
        }
        appendUtf8(out, cp);
    }
    return out;
}

/// @brief X11 keysym -> code point (0 = not a text keysym). Covers Latin-1, the direct
/// Unicode range (0x01000000 + cp) and the keypad digits/operators.
inline char32_t keysymToCodepoint(unsigned long ks) {
    if (ks >= 0x20 && ks <= 0x7E) return static_cast<char32_t>(ks);
    if (ks >= 0xA0 && ks <= 0xFF) return static_cast<char32_t>(ks);
    if (ks >= 0x01000100 && ks <= 0x0110FFFF) return static_cast<char32_t>(ks - 0x01000000);
    if (ks >= 0xFFB0 && ks <= 0xFFB9) return static_cast<char32_t>('0' + (ks - 0xFFB0)); // KP_0..KP_9
    switch (ks) {
        case 0xFFAA: return U'*'; case 0xFFAB: return U'+'; case 0xFFAC: return U',';
        case 0xFFAD: return U'-'; case 0xFFAE: return U'.'; case 0xFFAF: return U'/';
        case 0xFF80: return U' '; // KP_Space
        case 0x20AC: return U'\u20AC'; // EuroSign (legacy keysym)
        default: return 0;
    }
}

/// @brief Linux evdev key code -> ASCII under a US layout (Wayland fallback without xkb).
/// 0 = no printable character.
inline char32_t evdevToAscii(unsigned code, bool shift) {
    static const char kBase[] = "\0\0" "1234567890-=" "\0\0" "qwertyuiop[]" "\0\0" "asdfghjkl;'`" "\0" "\\zxcvbnm,./";
    static const char kShift[] = "\0\0" "!@#$%^&*()_+" "\0\0" "QWERTYUIOP{}" "\0\0" "ASDFGHJKL:\"~" "\0" "|ZXCVBNM<>?";
    if (code == 57) return U' ';
    if (code >= 2 && code < sizeof(kBase) - 1) {
        const char c = shift ? kShift[code] : kBase[code];
        if (c) return static_cast<char32_t>(c);
    }
    return 0;
}

/// F53: the local file paths of a `text/uri-list` (XDND drop): one URI per line, `#` comments and
/// non-file URIs skipped, `file://[host]/path` with percent escapes decoded to UTF-8.
inline std::vector<std::string> parseUriList(std::string_view text) {
    std::vector<std::string> out;
    std::size_t pos = 0;
    while (pos < text.size()) {
        std::size_t end = text.find('\n', pos);
        if (end == std::string_view::npos) end = text.size();
        std::string_view line = text.substr(pos, end - pos);
        pos = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.remove_suffix(1);
        if (line.empty() || line.front() == '#' || line.substr(0, 7) != "file://") continue;
        line.remove_prefix(7);
        const std::size_t slash = line.find('/');
        if (slash == std::string_view::npos) continue;
        line.remove_prefix(slash); // drop the (usually empty or "localhost") host part
        std::string path;
        for (std::size_t i = 0; i < line.size(); ++i) {
            const auto hex = [](char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
            if (line[i] == '%' && i + 2 < line.size() && hex(line[i + 1]) >= 0 && hex(line[i + 2]) >= 0) {
                path += static_cast<char>(hex(line[i + 1]) * 16 + hex(line[i + 2]));
                i += 2;
            } else {
                path += line[i];
            }
        }
        if (!path.empty()) out.push_back(std::move(path));
    }
    return out;
}

} // namespace fuhgl::textutil
