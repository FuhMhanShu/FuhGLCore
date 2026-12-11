// F53 on a real X11 server: files dropped onto the window through XDND. A forked child plays the
// drag source (raw Xlib: owns XdndSelection, sends XdndEnter / XdndPosition / XdndDrop, answers the
// text/uri-list conversion request, waits for XdndFinished); the parent's fuhgl::Window must call
// its drop callback with the decoded absolute paths. SKIPs (passes) without a display.
// Linux/X11 backend only; run under `xvfb-run`.

#include <fuhgl/window.hpp>

#include "../src/platform/x11_min.hpp"

#include <dlfcn.h>
#include <poll.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

namespace {

int failures = 0;
void expect(bool ok, const char* what) {
    if (!ok) {
        std::fprintf(stderr, "window_x11_drop: FAIL %s\n", what);
        ++failures;
    }
}

using XQueryTreeFn = int (*)(Display*, XWindow, XWindow*, XWindow*, XWindow**, unsigned int*);
using XFetchNameFn = int (*)(Display*, XWindow, char**);
using XSyncFn = int (*)(Display*, Bool_);

const char* kUriList = "# a comment\r\nfile:///tmp/fuhgl%20drop/a%C3%A4.fasset\r\nfile://localhost/tmp/b.png\r\nhttp://example.org/x\r\n";

// the drag source; returns the process exit code (0 = the whole protocol ran and the target accepted)
int runSource(const std::string& targetName) {
    void* lib = dlopen("libX11.so.6", RTLD_LAZY);
    if (!lib) return 10;
#define LOADFN(T, name) auto name = reinterpret_cast<T>(dlsym(lib, #name))
    LOADFN(XOpenDisplayFn, XOpenDisplay);
    LOADFN(XRootWindowFn, XRootWindow);
    LOADFN(XDefaultScreenFn, XDefaultScreen);
    LOADFN(XCreateWindowFn, XCreateWindow);
    LOADFN(XInternAtomFn, XInternAtom);
    LOADFN(XSetSelectionOwnerFn, XSetSelectionOwner);
    LOADFN(XSendEventFn, XSendEvent);
    LOADFN(XPendingFn, XPending);
    LOADFN(XNextEventFn, XNextEvent);
    LOADFN(XFlushFn, XFlush);
    LOADFN(XChangePropertyFn, XChangeProperty);
    LOADFN(XQueryTreeFn, XQueryTree);
    LOADFN(XFetchNameFn, XFetchName);
    LOADFN(XFreeFn, XFree);
#undef LOADFN
    if (!XOpenDisplay || !XCreateWindow || !XQueryTree || !XFetchName) return 11;
    Display* dpy = XOpenDisplay(nullptr);
    if (!dpy) return 12;
    const XWindow root = XRootWindow(dpy, XDefaultScreen(dpy));

    // the target: the toplevel with our title (retry while the window manager-less server maps it)
    XWindow target = 0;
    for (int attempt = 0; attempt < 200 && !target; ++attempt) {
        XWindow r = 0, p = 0, *kids = nullptr;
        unsigned int n = 0;
        if (XQueryTree(dpy, root, &r, &p, &kids, &n)) {
            for (unsigned int i = 0; i < n && !target; ++i) {
                char* nm = nullptr;
                if (XFetchName(dpy, kids[i], &nm) && nm) {
                    if (targetName == nm) target = kids[i];
                    XFree(nm);
                }
            }
            if (kids) XFree(kids);
        }
        if (!target) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if (!target) return 13;

    const XWindow src = XCreateWindow(dpy, root, 0, 0, 1, 1, 0, 0, 1 /*InputOutput*/, nullptr, 0, nullptr);
    const Atom aEnter = XInternAtom(dpy, "XdndEnter", 0), aPos = XInternAtom(dpy, "XdndPosition", 0),
               aStatus = XInternAtom(dpy, "XdndStatus", 0), aDrop = XInternAtom(dpy, "XdndDrop", 0),
               aFinished = XInternAtom(dpy, "XdndFinished", 0), aSel = XInternAtom(dpy, "XdndSelection", 0),
               aCopy = XInternAtom(dpy, "XdndActionCopy", 0), aUri = XInternAtom(dpy, "text/uri-list", 0);
    XSetSelectionOwner(dpy, aSel, src, X11_CurrentTime);

    auto sendClient = [&](Atom type, long l1, long l2, long l3, long l4) {
        XEvent ev{};
        ev.xclient.type = X11_ClientMessage;
        ev.xclient.display = dpy;
        ev.xclient.window = target;
        ev.xclient.message_type = type;
        ev.xclient.format = 32;
        ev.xclient.data.l[0] = static_cast<long>(src);
        ev.xclient.data.l[1] = l1;
        ev.xclient.data.l[2] = l2;
        ev.xclient.data.l[3] = l3;
        ev.xclient.data.l[4] = l4;
        XSendEvent(dpy, target, 0, 0, &ev);
        XFlush(dpy);
    };
    auto waitFor = [&](auto&& handle) { // pump our connection up to ~3 s until handle() returns true
        for (int i = 0; i < 3000; ++i) {
            while (XPending(dpy)) {
                XEvent ev{};
                XNextEvent(dpy, &ev);
                if (handle(ev)) return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    };

    sendClient(aEnter, 5L << 24, static_cast<long>(aUri), 0, 0);
    sendClient(aPos, 0, (10L << 16) | 10L, X11_CurrentTime, static_cast<long>(aCopy));
    bool accepted = false;
    if (!waitFor([&](XEvent& ev) {
            if (ev.type == X11_ClientMessage && ev.xclient.message_type == aStatus) {
                accepted = (ev.xclient.data.l[1] & 1) != 0;
                return true;
            }
            return false;
        }))
        return 14;
    if (!accepted) return 15;
    sendClient(aDrop, 0, X11_CurrentTime, 0, 0);
    bool served = false, finished = false, ok = false;
    waitFor([&](XEvent& ev) {
        if (ev.type == X11_SelectionRequest && ev.xselectionrequest.selection == aSel) {
            const auto& rq = ev.xselectionrequest;
            XChangeProperty(dpy, rq.requestor, rq.property, aUri, 8, X11_PropModeReplace,
                            reinterpret_cast<const unsigned char*>(kUriList), static_cast<int>(std::strlen(kUriList)));
            XEvent reply{};
            reply.xselection.type = X11_SelectionNotify;
            reply.xselection.requestor = rq.requestor;
            reply.xselection.selection = rq.selection;
            reply.xselection.target = rq.target;
            reply.xselection.property = rq.property;
            reply.xselection.time = rq.time;
            XSendEvent(dpy, rq.requestor, 0, 0, &reply);
            XFlush(dpy);
            served = true;
        } else if (ev.type == X11_ClientMessage && ev.xclient.message_type == aFinished) {
            finished = true;
            ok = (ev.xclient.data.l[1] & 1) != 0;
            return true;
        }
        return false;
    });
    if (!served) return 16;
    if (!finished) return 17;
    return ok ? 0 : 18;
}

} // namespace

int main() {
    if (!std::getenv("DISPLAY")) {
        std::fprintf(stderr, "window_x11_drop: no X display - SKIP\n");
        return 77;
    }
    {   // probe: libX11 must open the display before we fork (no connection shared across fork())
        void* lib = dlopen("libX11.so.6", RTLD_LAZY);
        auto open = lib ? reinterpret_cast<XOpenDisplayFn>(dlsym(lib, "XOpenDisplay")) : nullptr;
        auto close = lib ? reinterpret_cast<XCloseDisplayFn>(dlsym(lib, "XCloseDisplay")) : nullptr;
        Display* d = open ? open(nullptr) : nullptr;
        if (!d) {
            std::fprintf(stderr, "window_x11_drop: cannot open the X display - SKIP\n");
            return 77;
        }
        close(d);
    }

    fuhgl::Window w;
    if (!w.create("fuhgl_x11_drop", 64, 64)) {
        std::fprintf(stderr, "window_x11_drop: no GLX window possible here - SKIP\n");
        return 77;
    }
    std::vector<std::string> got;
    int calls = 0;
    w.setDropCallback([&](const std::vector<std::string>& paths) {
        got = paths;
        ++calls;
    });

    const pid_t child = fork();
    if (child == 0) _exit(runSource("fuhgl_x11_drop"));
    int status = 0;
    bool exited = false;
    for (int i = 0; i < 6000 && !exited; ++i) {
        w.pollEvents();
        if (waitpid(child, &status, WNOHANG) == child) exited = true;
        else std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    if (!exited) {
        kill(child, SIGKILL);
        waitpid(child, &status, 0);
    }
    for (int i = 0; i < 50; ++i) w.pollEvents();
    expect(exited && WIFEXITED(status) && WEXITSTATUS(status) == 0, "drag source ran the whole XDND exchange (status/finished accepted)");
    if (exited && WIFEXITED(status)) std::fprintf(stderr, "window_x11_drop: source exit code %d\n", WEXITSTATUS(status));
    expect(calls == 1, "drop callback fired exactly once");
    expect(got.size() == 2, "two local files (comment and http entry skipped)");
    if (got.size() == 2) {
        expect(got[0] == "/tmp/fuhgl drop/a\xC3\xA4.fasset", "percent escapes decoded to UTF-8");
        expect(got[1] == "/tmp/b.png", "file://localhost/ host part dropped");
    }
    if (failures) return 1;
    std::fprintf(stderr, "window_x11_drop: PASS\n");
    return 0;
}
