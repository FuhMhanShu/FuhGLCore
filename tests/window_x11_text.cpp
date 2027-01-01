// F52 on a real X11 server: typed text (KeyPress -> char callback with Shift / Caps Lock / Ctrl),
// the extended Key set, the CLIPBOARD selection across two processes (owner answers the
// requestor's SelectionRequest from its own event loop), and cursor shapes.
// SKIPs (passes) without a display. Linux/X11 backend only; run under `xvfb-run`.

#include <fuhgl/window.hpp>

#include "../src/platform/x11_min.hpp"

#include <dlfcn.h>
#include <poll.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <functional>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

namespace {

int failures = 0;
void expect(bool ok, const char* what) {
    if (!ok) {
        std::fprintf(stderr, "window_x11_text: FAIL %s\n", what);
        ++failures;
    }
}

// the few Xlib calls the injector needs (the library itself is dlopen'ed like in the backend)
using XQueryTreeFn = int (*)(Display*, XWindow, XWindow*, XWindow*, XWindow**, unsigned int*);
using XFetchNameFn = int (*)(Display*, XWindow, char**);
using XKeysymToKeycodeFn = unsigned char (*)(Display*, unsigned long);
using XSyncFn = int (*)(Display*, Bool_);

struct Injector {
    void* lib = nullptr;
    XOpenDisplayFn open = nullptr;
    XCloseDisplayFn close = nullptr;
    XRootWindowFn root = nullptr;
    XDefaultScreenFn screen = nullptr;
    XQueryTreeFn queryTree = nullptr;
    XFetchNameFn fetchName = nullptr;
    XKeysymToKeycodeFn keycode = nullptr;
    XSendEventFn send = nullptr;
    XSyncFn sync = nullptr;
    XFreeFn xfree = nullptr;
    Display* dpy = nullptr;
    XWindow target = 0;

    bool init() {
        lib = dlopen("libX11.so.6", RTLD_LAZY);
        if (!lib) return false;
        open = reinterpret_cast<XOpenDisplayFn>(dlsym(lib, "XOpenDisplay"));
        close = reinterpret_cast<XCloseDisplayFn>(dlsym(lib, "XCloseDisplay"));
        root = reinterpret_cast<XRootWindowFn>(dlsym(lib, "XRootWindow"));
        screen = reinterpret_cast<XDefaultScreenFn>(dlsym(lib, "XDefaultScreen"));
        queryTree = reinterpret_cast<XQueryTreeFn>(dlsym(lib, "XQueryTree"));
        fetchName = reinterpret_cast<XFetchNameFn>(dlsym(lib, "XFetchName"));
        keycode = reinterpret_cast<XKeysymToKeycodeFn>(dlsym(lib, "XKeysymToKeycode"));
        send = reinterpret_cast<XSendEventFn>(dlsym(lib, "XSendEvent"));
        sync = reinterpret_cast<XSyncFn>(dlsym(lib, "XSync"));
        xfree = reinterpret_cast<XFreeFn>(dlsym(lib, "XFree"));
        if (!open || !close || !root || !queryTree || !fetchName || !keycode || !send || !sync || !xfree) return false;
        dpy = open(nullptr);
        return dpy != nullptr;
    }
    XWindow find(XWindow parent, const std::string& name, int depth) {
        XWindow r = 0, p = 0, *kids = nullptr;
        unsigned int n = 0;
        if (!queryTree(dpy, parent, &r, &p, &kids, &n)) return 0;
        XWindow found = 0;
        for (unsigned int i = 0; i < n && !found; ++i) {
            char* nm = nullptr;
            if (fetchName(dpy, kids[i], &nm) && nm) {
                if (name == nm) found = kids[i];
                xfree(nm);
            }
            if (!found && depth > 0) found = find(kids[i], name, depth - 1);
        }
        if (kids) xfree(kids);
        return found;
    }
    void key(unsigned long keysym, unsigned int state) {
        XEvent ev{};
        ev.xkey.type = X11_KeyPress;
        ev.xkey.display = dpy;
        ev.xkey.window = target;
        ev.xkey.root = root(dpy, screen(dpy));
        ev.xkey.state = state;
        ev.xkey.keycode = keycode(dpy, keysym);
        ev.xkey.same_screen = 1;
        send(dpy, target, 0, X11_KeyPressMask, &ev);
        sync(dpy, 0);
    }
};

bool pumpUntil(fuhgl::Window& w, const std::function<bool()>& done, int ms = 1500) {
    for (int i = 0; i < ms && !done(); ++i) {
        w.pollEvents();
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return done();
}

const char* kChildText = "from child: \xC3\xA4\xC3\xB6\xC3\xBC \xE2\x82\xAC \xF0\x9F\x98\x80";

} // namespace

int main() {
    // probe the server BEFORE forking: no X connection may be shared across fork()
    {
        Injector probe;
        if (!std::getenv("DISPLAY") || !probe.init()) {
            std::fprintf(stderr, "window_x11_text: no X display — SKIP\n");
            return 77;
        }
        probe.close(probe.dpy);
    }

    int fds[2];
    if (pipe(fds) != 0) return 1;
    const pid_t child = fork();
    if (child == 0) { // clipboard owner process
        close(fds[0]);
        fuhgl::Window w;
        if (!w.create("fuhgl_x11_owner", 64, 64) || !w.setClipboardText(kChildText)) {
            _exit(2);
        }
        const char ready = 1;
        if (write(fds[1], &ready, 1) != 1) _exit(3);
        for (int i = 0; i < 6000; ++i) { // serve SelectionRequests for up to 6 s
            w.pollEvents();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        _exit(0);
    }
    close(fds[1]);
    pollfd pfd{fds[0], POLLIN, 0};
    char ready = 0;
    const bool childReady = poll(&pfd, 1, 5000) > 0 && read(fds[0], &ready, 1) == 1;
    if (!childReady) {
        kill(child, SIGKILL);
        waitpid(child, nullptr, 0);
        std::fprintf(stderr, "window_x11_text: no GLX window possible here — SKIP\n");
        return 77;
    }

    fuhgl::Window w;
    expect(w.create("fuhgl_x11_text", 64, 64), "window created");
    if (failures) return 1;

    // --- clipboard: another process owns CLIPBOARD; we request it, it answers in its poll loop ---
    expect(w.clipboardText() == kChildText, "clipboard text from the owning process (UTF-8, 4-byte emoji)");
    // taking ownership ourselves: reads are local, an empty clipboard is ""
    expect(w.setClipboardText("mine \xC3\xA4"), "set clipboard");
    expect(w.clipboardText() == "mine \xC3\xA4", "own clipboard round trip");
    kill(child, SIGKILL);
    waitpid(child, nullptr, 0);

    // --- cursor shapes (no crash; X applies them to the window) ---
    for (int i = 0; i < 7; ++i) w.setCursorShape(static_cast<fuhgl::CursorShape>(i));
    w.setCursorShape(fuhgl::CursorShape::Arrow);

    // --- typed text: synthetic KeyPress events delivered by the server ---
    std::u32string typed;
    std::vector<std::pair<fuhgl::Key, fuhgl::Action>> keys;
    w.setCharCallback([&](char32_t c) { typed += c; });
    w.setKeyCallback([&](fuhgl::Key k, fuhgl::Action a) { keys.emplace_back(k, a); });
    Injector inj;
    expect(inj.init(), "injector connects");
    inj.target = inj.find(inj.root(inj.dpy, inj.screen(inj.dpy)), "fuhgl_x11_text", 2);
    expect(inj.target != 0, "window found by title");
    if (inj.target) {
        inj.key('a', 0);
        inj.key('a', X11_ShiftMask);
        inj.key('a', X11_LockMask);          // Caps Lock -> 'A'
        inj.key('a', X11_LockMask | X11_ShiftMask); // Caps + Shift -> 'a'
        inj.key('a', X11_ControlMask);       // Ctrl+A: key event, no text
        inj.key('1', X11_ShiftMask);         // '!' on a US layout
        inj.key(0xFF0D, 0);                  // Return: key event, no text
        inj.key(0xFF08, 0);                  // BackSpace
        inj.key(0xFFBE, 0);                  // F1
        inj.key(' ', 0);
        expect(pumpUntil(w, [&] { return keys.size() >= 10; }), "all key events arrived");
        // a, Shift+a, Caps+a, Caps+Shift+a, (Ctrl+a: nothing), Shift+1, (Return/BackSpace/F1: nothing), space
        expect(typed == U"aAAa! ", "typed text (layout levels, Caps Lock, no text for Ctrl/Enter/Backspace/F-keys)");
        bool sawEnter = false, sawBack = false, sawF1 = false, sawA = false;
        for (const auto& k : keys) {
            sawEnter |= k.first == fuhgl::Key::Enter;
            sawBack |= k.first == fuhgl::Key::Backspace;
            sawF1 |= k.first == fuhgl::Key::F1;
            sawA |= k.first == fuhgl::Key::A;
        }
        expect(sawEnter && sawBack && sawF1 && sawA, "extended keys map (Enter, Backspace, F1)");
        std::fprintf(stderr, "window_x11_text: typed %zu chars, %zu key events\n", typed.size(), keys.size());
        // Real server-side capture and cursor motion, not synthetic motion events.
        auto setFocus = reinterpret_cast<int (*)(Display*, XWindow, int, Time_)>(dlsym(inj.lib, "XSetInputFocus"));
        auto getFocus = reinterpret_cast<XGetInputFocusFn>(dlsym(inj.lib, "XGetInputFocus"));
        auto warp = reinterpret_cast<XWarpPointerFn>(dlsym(inj.lib, "XWarpPointer"));
        expect(setFocus && getFocus && warp, "pointer test Xlib symbols");
        if (setFocus && getFocus && warp) {
            XWindow previousFocus = 0;
            int previousRevert = 0;
            getFocus(inj.dpy, &previousFocus, &previousRevert);
            setFocus(inj.dpy, inj.target, 0, 0);
            inj.sync(inj.dpy, 0);
            w.pollEvents();
            int absoluteEvents = 0, relativeEvents = 0;
            double dx = 0, dy = 0;
            w.setCursorPosCallback([&](double, double) { ++absoluteEvents; });
            w.setRelativeCursorCallback([&](double x, double y) {
                ++relativeEvents;
                dx += x; dy += y;
            });
            expect(w.setPointerLocked(true) && w.pointerLocked(), "focused pointer capture");
            w.pollEvents(); // Ensure initial centering has reached the server.
            expect(relativeEvents == 0, "initial centering generates no relative motion");
            warp(inj.dpy, 0, inj.target, 0, 0, 0, 0, w.width() / 2 + 7, w.height() / 2 - 4);
            inj.sync(inj.dpy, 0);
            expect(pumpUntil(w, [&] { return relativeEvents > 0; }), "relative pointer callback arrives");
            expect(dx == 7 && dy == -4, "relative pointer direction and magnitude");
            w.pollEvents();
            expect(relativeEvents == 1 && absoluteEvents == 0, "no warp feedback or absolute events");
            setFocus(inj.dpy, inj.root(inj.dpy, inj.screen(inj.dpy)), 0, 0);
            inj.sync(inj.dpy, 0);
            expect(pumpUntil(w, [&] { return !w.pointerLocked(); }), "capture releases on focus loss");
            expect(!w.setPointerLocked(true), "unfocused capture rejected");
            expect(w.setPointerLocked(false), "idempotent unlock");
            setFocus(inj.dpy, inj.target, 0, 0);
            inj.sync(inj.dpy, 0);
            w.pollEvents();
            expect(w.setPointerLocked(true), "capture explicitly reacquired");
            w.setShouldClose(true);
            expect(!w.pointerLocked(), "programmatic close releases capture");
            setFocus(inj.dpy, previousFocus, previousRevert, 0);
            inj.sync(inj.dpy, 0);
            w.setCursorPosCallback({});
            w.setRelativeCursorCallback({});
        }

    }
    inj.close(inj.dpy);

    if (failures) return 1;
    std::fprintf(stderr, "window_x11_text: PASS\n");
    return 0;
}
