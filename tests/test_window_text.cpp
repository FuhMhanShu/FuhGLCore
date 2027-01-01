// Unit tests for F52 window text support: UTF-8/UTF-16 helpers, X11 keysym -> code point,
// the Wayland evdev -> ASCII fallback, and the stable Key values. Pure CPU, no window.

#include "test_framework.hpp"
#include "tests.hpp"

#include "../src/platform/text_util.hpp"

#include <fuhgl/window.hpp>

#include <string>

using namespace fuhgl;

void runWindowTextTests() {
#ifndef FUHGL_WINDOW_TEXT_F52
    CHECK(false);
#endif
    // Pointer capture must be opt-in, harmless without an active window,
    // and independent of the legacy absolute callback.
    {
        Window window;
        int relativeEvents = 0;
        window.setRelativeCursorCallback([&](double, double) { ++relativeEvents; });
        CHECK(!window.pointerLocked());
        CHECK(!window.setPointerLocked(true));
        CHECK(window.setPointerLocked(false));
        CHECK(window.setPointerLocked(false));
        window.pollEvents();
        CHECK(relativeEvents == 0);
        CHECK(!window.pointerLocked());
    }
    // existing key values are unchanged (the new keys are appended)
    CHECK(static_cast<int>(Key::Unknown) == 0 && static_cast<int>(Key::Escape) == 1 && static_cast<int>(Key::Space) == 2);
    CHECK(static_cast<int>(Key::A) == 3 && static_cast<int>(Key::Z) == 28);
    CHECK(static_cast<int>(Key::RightControl) + 1 == static_cast<int>(Key::Enter));
    CHECK(static_cast<int>(Key::F12) - static_cast<int>(Key::F1) == 11);

    // F53: text/uri-list -> local paths
#ifndef FUHGL_WINDOW_DROP_F53
    CHECK(false);
#endif
    {
        const auto p = textutil::parseUriList("# c\r\nfile:///a/b%20c.png\r\nfile://localhost/x/%C3%A4\nhttp://h/y\n\nfile:///%zz\n");
        CHECK(p.size() == 3);
        if (p.size() == 3) CHECK(p[0] == "/a/b c.png" && p[1] == "/x/\xC3\xA4" && p[2] == "/%zz");
        CHECK(textutil::parseUriList("").empty() && textutil::parseUriList("file://nopath\n").empty());
    }

    // UTF-8 encoding of every length class
    std::string s;
    textutil::appendUtf8(s, U'A');
    textutil::appendUtf8(s, U'\u00E4');   // a-umlaut
    textutil::appendUtf8(s, U'\u20AC');   // euro
    textutil::appendUtf8(s, U'\U0001F600'); // emoji
    CHECK(s == "A\xC3\xA4\xE2\x82\xAC\xF0\x9F\x98\x80");
    std::string bad;
    textutil::appendUtf8(bad, 0xD800); // lone surrogate
    textutil::appendUtf8(bad, 0x110000); // beyond Unicode
    CHECK(bad == "\xEF\xBF\xBD\xEF\xBF\xBD");

    // UTF-8 <-> UTF-16 round trip incl. a surrogate pair
    const std::u16string u16 = textutil::utf8ToUtf16(s);
    CHECK(u16.size() == 5 && u16[0] == u'A' && u16[1] == 0xE4 && u16[2] == 0x20AC && u16[3] == 0xD83D && u16[4] == 0xDE00);
    CHECK(textutil::utf16ToUtf8(u16) == s);
    CHECK(textutil::utf16ToUtf8(std::u16string(1, char16_t(0xD83D))) == "\xEF\xBF\xBD"); // lone high surrogate
    CHECK(textutil::utf8ToUtf16("\xC3") == std::u16string(1, char16_t(0xFFFD)));          // truncated sequence

    // keysyms: ASCII, Latin-1, direct Unicode, keypad, non-text keys
    CHECK(textutil::keysymToCodepoint('a') == U'a' && textutil::keysymToCodepoint('~') == U'~');
    CHECK(textutil::keysymToCodepoint(0xE4) == U'\u00E4');                // adiaeresis
    CHECK(textutil::keysymToCodepoint(0x01000000 + 0x20AC) == U'\u20AC'); // Unicode keysym
    CHECK(textutil::keysymToCodepoint(0x01000000 + 0x1F600) == U'\U0001F600');
    CHECK(textutil::keysymToCodepoint(0xFFB5) == U'5' && textutil::keysymToCodepoint(0xFFAB) == U'+'); // keypad
    CHECK(textutil::keysymToCodepoint(0xFF0D) == 0 && textutil::keysymToCodepoint(0xFFE1) == 0);        // Return, Shift_L
    CHECK(textutil::keysymToCodepoint(0x7F) == 0 && textutil::keysymToCodepoint(0x1F) == 0);

    // evdev (US layout): digits, letter rows, punctuation, shift, space, non-text keys
    CHECK(textutil::evdevToAscii(2, false) == U'1' && textutil::evdevToAscii(2, true) == U'!');
    CHECK(textutil::evdevToAscii(11, false) == U'0' && textutil::evdevToAscii(11, true) == U')');
    CHECK(textutil::evdevToAscii(16, false) == U'q' && textutil::evdevToAscii(16, true) == U'Q');
    CHECK(textutil::evdevToAscii(17, false) == U'w' && textutil::evdevToAscii(25, false) == U'p');
    CHECK(textutil::evdevToAscii(30, false) == U'a' && textutil::evdevToAscii(38, true) == U'L');
    CHECK(textutil::evdevToAscii(44, false) == U'z' && textutil::evdevToAscii(50, true) == U'M');
    CHECK(textutil::evdevToAscii(43, false) == U'\\' && textutil::evdevToAscii(53, true) == U'?');
    CHECK(textutil::evdevToAscii(57, false) == U' ');
    CHECK(textutil::evdevToAscii(1, false) == 0 && textutil::evdevToAscii(14, false) == 0 &&   // Esc, Backspace
          textutil::evdevToAscii(28, false) == 0 && textutil::evdevToAscii(29, false) == 0 &&   // Enter, LCtrl
          textutil::evdevToAscii(42, false) == 0 && textutil::evdevToAscii(200, false) == 0);   // LShift, out of range
}
