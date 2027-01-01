// X11/GLX backend for fuhgl::Window. libX11 and libGL are dlopen'ed at runtime,
// so the library builds and links without any X11/OpenGL dev packages.

#include "fuhgl/window.hpp"

#include <cstdio>
#include "fuhgl/gl/loader.hpp"

#include "text_util.hpp"
#include "x11_min.hpp"

#include <chrono>
#include <cstring>
#include <dlfcn.h>
#include <string>
#include <thread>

namespace fuhgl {
namespace {

struct X11Api {
    void* libX11 = nullptr;
    void* libGL = nullptr;
    XOpenDisplayFn XOpenDisplay = nullptr;
    XCloseDisplayFn XCloseDisplay = nullptr;
    XDefaultScreenFn XDefaultScreen = nullptr;
    XRootWindowFn XRootWindow = nullptr;
    XCreateColormapFn XCreateColormap = nullptr;
    XCreateWindowFn XCreateWindow = nullptr;
    XDestroyWindowFn XDestroyWindow = nullptr;
    XMapWindowFn XMapWindow = nullptr;
    XStoreNameFn XStoreName = nullptr;
    XSelectInputFn XSelectInput = nullptr;
    XPendingFn XPending = nullptr;
    XNextEventFn XNextEvent = nullptr;
    XInternAtomFn XInternAtom = nullptr;
    XSetWMProtocolsFn XSetWMProtocols = nullptr;
    XFreeFn XFree = nullptr;
    XLookupKeysymFn XLookupKeysym = nullptr;
    XkbKeycodeToKeysymFn XkbKeycodeToKeysym = nullptr;
    XSetSelectionOwnerFn XSetSelectionOwner = nullptr;
    XGetSelectionOwnerFn XGetSelectionOwner = nullptr;
    XConvertSelectionFn XConvertSelection = nullptr;
    XChangePropertyFn XChangeProperty = nullptr;
    XGetWindowPropertyFn XGetWindowProperty = nullptr;
    XDeletePropertyFn XDeleteProperty = nullptr;
    XSendEventFn XSendEvent = nullptr;
    XCheckTypedWindowEventFn XCheckTypedWindowEvent = nullptr;
    XFlushFn XFlush = nullptr;
    XSyncFn XSync = nullptr;
    XSetErrorHandlerFn XSetErrorHandler = nullptr;
    XCreateFontCursorFn XCreateFontCursor = nullptr;
    XDefineCursorFn XDefineCursor = nullptr;
    XFreeCursorFn XFreeCursor = nullptr;
    XGetInputFocusFn XGetInputFocus = nullptr;
    XGrabPointerFn XGrabPointer = nullptr;
    XUngrabPointerFn XUngrabPointer = nullptr;
    XQueryPointerFn XQueryPointer = nullptr;
    XWarpPointerFn XWarpPointer = nullptr;
    XCreateBitmapFromDataFn XCreateBitmapFromData = nullptr;
    XCreatePixmapCursorFn XCreatePixmapCursor = nullptr;
    XFreePixmapFn XFreePixmap = nullptr;

    GlXChooseFBConfigFn glXChooseFBConfig = nullptr;
    GlXGetVisualFromFBConfigFn glXGetVisualFromFBConfig = nullptr;
    GlXCreateContextFn glXCreateContext = nullptr;
    GlXCreateContextAttribsFn glXCreateContextAttribsARB = nullptr;
    GlXMakeCurrentFn glXMakeCurrent = nullptr;
    GlXSwapBuffersFn glXSwapBuffers = nullptr;
    GlXDestroyContextFn glXDestroyContext = nullptr;
    GlXGetProcAddressFn glXGetProcAddress = nullptr;
    GlXSwapIntervalEXTFn glXSwapIntervalEXT = nullptr;
    GlXSwapIntervalSGIFn glXSwapIntervalSGI = nullptr;
    bool loaded = false;
};

// A driver that lacks the requested GL version answers with an X error (e.g. GLXBadFBConfig on the Raspberry Pi).
// Xlib's default handler ends the program, so context creation runs with this one and tries the next version.
bool gContextError = false;
int onContextError(Display*, XErrorEvent*) { gContextError = true; return 0; }

template <typename T>
void load(void* lib, const char* name, T& out) {
    out = reinterpret_cast<T>(dlsym(lib, name));
}

bool loadX11Api(X11Api& api) {
    if (api.loaded) return api.libX11 != nullptr;
    api.libX11 = dlopen("libX11.so.6", RTLD_LAZY | RTLD_GLOBAL);
    if (!api.libX11) api.libX11 = dlopen("libX11.so", RTLD_LAZY | RTLD_GLOBAL);
    if (!api.libX11) return false;
    api.libGL = dlopen("libGL.so.1", RTLD_LAZY | RTLD_GLOBAL);
    if (!api.libGL) api.libGL = dlopen("libGL.so", RTLD_LAZY | RTLD_GLOBAL);

    load(api.libX11, "XOpenDisplay", api.XOpenDisplay);
    load(api.libX11, "XCloseDisplay", api.XCloseDisplay);
    load(api.libX11, "XDefaultScreen", api.XDefaultScreen);
    load(api.libX11, "XRootWindow", api.XRootWindow);
    load(api.libX11, "XCreateColormap", api.XCreateColormap);
    load(api.libX11, "XCreateWindow", api.XCreateWindow);
    load(api.libX11, "XDestroyWindow", api.XDestroyWindow);
    load(api.libX11, "XMapWindow", api.XMapWindow);
    load(api.libX11, "XStoreName", api.XStoreName);
    load(api.libX11, "XSelectInput", api.XSelectInput);
    load(api.libX11, "XPending", api.XPending);
    load(api.libX11, "XNextEvent", api.XNextEvent);
    load(api.libX11, "XInternAtom", api.XInternAtom);
    load(api.libX11, "XSetWMProtocols", api.XSetWMProtocols);
    load(api.libX11, "XFree", api.XFree);
    load(api.libX11, "XLookupKeysym", api.XLookupKeysym);
    load(api.libX11, "XkbKeycodeToKeysym", api.XkbKeycodeToKeysym);
    load(api.libX11, "XSetSelectionOwner", api.XSetSelectionOwner);
    load(api.libX11, "XGetSelectionOwner", api.XGetSelectionOwner);
    load(api.libX11, "XConvertSelection", api.XConvertSelection);
    load(api.libX11, "XChangeProperty", api.XChangeProperty);
    load(api.libX11, "XGetWindowProperty", api.XGetWindowProperty);
    load(api.libX11, "XDeleteProperty", api.XDeleteProperty);
    load(api.libX11, "XSendEvent", api.XSendEvent);
    load(api.libX11, "XCheckTypedWindowEvent", api.XCheckTypedWindowEvent);
    load(api.libX11, "XFlush", api.XFlush);
    load(api.libX11, "XSync", api.XSync);
    load(api.libX11, "XSetErrorHandler", api.XSetErrorHandler);
    load(api.libX11, "XCreateFontCursor", api.XCreateFontCursor);
    load(api.libX11, "XDefineCursor", api.XDefineCursor);
    load(api.libX11, "XFreeCursor", api.XFreeCursor);
    load(api.libX11, "XGetInputFocus", api.XGetInputFocus);
    load(api.libX11, "XGrabPointer", api.XGrabPointer);
    load(api.libX11, "XUngrabPointer", api.XUngrabPointer);
    load(api.libX11, "XQueryPointer", api.XQueryPointer);
    load(api.libX11, "XWarpPointer", api.XWarpPointer);
    load(api.libX11, "XCreateBitmapFromData", api.XCreateBitmapFromData);
    load(api.libX11, "XCreatePixmapCursor", api.XCreatePixmapCursor);
    load(api.libX11, "XFreePixmap", api.XFreePixmap);


    if (api.libGL) {
        load(api.libGL, "glXChooseFBConfig", api.glXChooseFBConfig);
        load(api.libGL, "glXGetVisualFromFBConfig", api.glXGetVisualFromFBConfig);
        load(api.libGL, "glXCreateContext", api.glXCreateContext);
        load(api.libGL, "glXCreateContextAttribsARB", api.glXCreateContextAttribsARB);
        load(api.libGL, "glXMakeCurrent", api.glXMakeCurrent);
        load(api.libGL, "glXSwapBuffers", api.glXSwapBuffers);
        load(api.libGL, "glXDestroyContext", api.glXDestroyContext);
        load(api.libGL, "glXGetProcAddressARB", api.glXGetProcAddress);
        if (!api.glXGetProcAddress) load(api.libGL, "glXGetProcAddress", api.glXGetProcAddress);
        if (api.glXGetProcAddress) {
            api.glXSwapIntervalEXT = reinterpret_cast<GlXSwapIntervalEXTFn>(
                api.glXGetProcAddress(reinterpret_cast<const unsigned char*>("glXSwapIntervalEXT")));
            api.glXSwapIntervalSGI = reinterpret_cast<GlXSwapIntervalSGIFn>(
                api.glXGetProcAddress(reinterpret_cast<const unsigned char*>("glXSwapIntervalSGI")));
        }
    }
    api.loaded = true;
    return api.XOpenDisplay && api.XCreateWindow && api.glXChooseFBConfig && api.glXMakeCurrent && api.glXSwapBuffers;
}

Key mapKey(unsigned long keysym) {
    switch (keysym) {
        case XK_Escape_: return Key::Escape;
        case XK_space_: return Key::Space;
        case XK_Left_: return Key::Left;
        case XK_Up_: return Key::Up;
        case XK_Right_: return Key::Right;
        case XK_Down_: return Key::Down;
        case XK_Shift_L_: return Key::LeftShift;
        case XK_Shift_R_: return Key::RightShift;
        case XK_Control_L_: return Key::LeftControl;
        case XK_Control_R_: return Key::RightControl;
        case XK_Return_: case XK_KP_Enter_: return Key::Enter;
        case XK_BackSpace_: return Key::Backspace;
        case XK_Tab_: return Key::Tab;
        case XK_Delete_: return Key::Delete;
        case XK_Insert_: return Key::Insert;
        case XK_Home_: return Key::Home;
        case XK_End_: return Key::End;
        case XK_Page_Up_: return Key::PageUp;
        case XK_Page_Down_: return Key::PageDown;
        case XK_Alt_L_: return Key::LeftAlt;
        case XK_Alt_R_: return Key::RightAlt;
        default: break;
    }
    if (keysym >= XK_F1_ && keysym < XK_F1_ + 12) return static_cast<Key>(static_cast<int>(Key::F1) + static_cast<int>(keysym - XK_F1_));
    if (keysym >= 'a' && keysym <= 'z') return static_cast<Key>(static_cast<int>(Key::A) + (keysym - 'a'));
    if (keysym >= 'A' && keysym <= 'Z') return static_cast<Key>(static_cast<int>(Key::A) + (keysym - 'A'));
    if (keysym >= '0' && keysym <= '9') return static_cast<Key>(static_cast<int>(Key::Digit0) + (keysym - '0'));
    return Key::Unknown;
}

} // namespace

struct Window::Impl {
    X11Api api;
    Display* display = nullptr;
    XWindow window = 0;
    GLXContext context = nullptr;
    GLXFBConfig fbConfig = nullptr;
    Atom wmDelete = 0;
    int width = 0, height = 0;
    bool open = false;
    bool closeRequested = false;
    std::chrono::steady_clock::time_point startTime;
    bool fullscreen = false;

    ResizeCallback onResize;
    KeyCallback onKey;
    MouseButtonCallback onMouseButton;
    CursorPosCallback onCursorPos;
    RelativeCursorCallback onRelativeCursor;
    bool pointerLocked = false;
    Cursor hiddenCursor = 0;
    ScrollCallback onScroll;
    CloseCallback onClose;
    CharCallback onChar;
    DropCallback onDrop;

    // F53: XDND (target side, protocol version 5)
    Atom xdndEnter = 0, xdndPosition = 0, xdndStatus = 0, xdndLeave = 0, xdndDrop = 0, xdndFinished = 0;
    Atom xdndSelection = 0, xdndActionCopy = 0, xdndTypeList = 0, atomUriList = 0, atomDropProperty = 0;
    XWindow dragSource = 0;
    bool dragAccepts = false;

    // F52: clipboard (we own CLIPBOARD while `ownsClipboard`) + cursors
    Atom atomClipboard = 0, atomUtf8 = 0, atomTargets = 0, atomProperty = 0;
    bool ownsClipboard = false;
    std::string clipboard;
    Cursor cursors[7] = {};

    /// F53: XdndFinished to the drag source (accepted = we took the data).
    void finishDrop(bool accepted) {
        if (!dragSource) return;
        XEvent reply{};
        reply.xclient.type = X11_ClientMessage;
        reply.xclient.display = display;
        reply.xclient.window = dragSource;
        reply.xclient.message_type = xdndFinished;
        reply.xclient.format = 32;
        reply.xclient.data.l[0] = static_cast<long>(window);
        reply.xclient.data.l[1] = accepted ? 1 : 0;
        reply.xclient.data.l[2] = accepted ? static_cast<long>(xdndActionCopy) : 0;
        api.XSendEvent(display, dragSource, 0, 0, &reply);
        api.XFlush(display);
        dragSource = 0;
        dragAccepts = false;
    }

    /// Typed text of a key press: level = shift + 2 * AltGr(Level3) in the event's effective group
    /// (XkbKeycodeToKeysym; XLookupKeysym column 2/3 would be the *second group*, not AltGr).
    unsigned long symbolAt(XKeyEvent& ke, int level) {
        if (api.XkbKeycodeToKeysym) {
            const int group = static_cast<int>((ke.state >> 13) & 3u);
            unsigned long sym = api.XkbKeycodeToKeysym(display, ke.keycode, group, level);
            if (sym == 0 && group != 0) sym = api.XkbKeycodeToKeysym(display, ke.keycode, 0, level);
            return sym;
        }
        return api.XLookupKeysym ? api.XLookupKeysym(&ke, level & 1) : 0;
    }
    char32_t charOf(XKeyEvent& ke) {
        if (ke.state & (X11_ControlMask | X11_Mod1Mask)) return 0;
        const bool shift = (ke.state & X11_ShiftMask) != 0;
        const bool altGr = (ke.state & X11_Mod5Mask) != 0;
        unsigned long sym = symbolAt(ke, (shift ? 1 : 0) + (altGr ? 2 : 0));
        if (sym == 0 && altGr) sym = symbolAt(ke, shift ? 1 : 0);
        char32_t cp = textutil::keysymToCodepoint(sym);
        // Caps Lock capitalises letters (and lower-cases them again with Shift)
        if ((ke.state & X11_LockMask) && !altGr) {
            const unsigned long base = symbolAt(ke, 0);
            if (base >= 'a' && base <= 'z') cp = static_cast<char32_t>(shift ? base : base - 'a' + 'A');
        }
        return cp;
    }

    void answerSelectionRequest(const XSelectionRequestEvent& rq) {
        XEvent reply{};
        reply.xselection.type = X11_SelectionNotify;
        reply.xselection.requestor = rq.requestor;
        reply.xselection.selection = rq.selection;
        reply.xselection.target = rq.target;
        reply.xselection.time = rq.time;
        reply.xselection.property = 0; // refused unless handled below
        const Atom prop = rq.property ? rq.property : rq.target;
        if (rq.selection == atomClipboard && ownsClipboard) {
            if (rq.target == atomTargets) {
                const Atom targets[] = {atomTargets, atomUtf8, X11_XA_STRING};
                api.XChangeProperty(display, rq.requestor, prop, X11_XA_ATOM, 32, X11_PropModeReplace,
                                    reinterpret_cast<const unsigned char*>(targets), 3);
                reply.xselection.property = prop;
            } else if (rq.target == atomUtf8 || rq.target == X11_XA_STRING) {
                api.XChangeProperty(display, rq.requestor, prop, rq.target, 8, X11_PropModeReplace,
                                    reinterpret_cast<const unsigned char*>(clipboard.data()), static_cast<int>(clipboard.size()));
                reply.xselection.property = prop;
            }
        }
        api.XSendEvent(display, rq.requestor, 0, 0, &reply);
        api.XFlush(display);
    }
};

namespace {
/// XStoreName is Latin-1 at best; window managers read this one for everything else.
void nameUtf8(Window::Impl& w, std::string_view title) {
    if (!w.api.XChangeProperty) return;
    w.api.XChangeProperty(w.display, w.window, w.api.XInternAtom(w.display, "_NET_WM_NAME", 0),
                          w.api.XInternAtom(w.display, "UTF8_STRING", 0), 8, X11_PropModeReplace,
                          reinterpret_cast<const unsigned char*>(title.data()), static_cast<int>(title.size()));
}

} // namespace

Window::Window() : impl_(std::make_unique<Impl>()) {}
Window::~Window() { destroy(); }
Window::Window(Window&&) noexcept = default;
Window& Window::operator=(Window&& other) noexcept {
    if (this != &other) {
        destroy(); // Release native capture and resources before taking ownership.
        impl_ = std::move(other.impl_);
        obtained_ = other.obtained_;
        fellBack_ = other.fellBack_;
    }
    return *this;
}

bool Window::create(std::string_view title, int width, int height, const WindowHints& hints) {
    destroy();
    if (!loadX11Api(impl_->api)) return false;
    auto& api = impl_->api;

    impl_->display = api.XOpenDisplay(nullptr);
    if (!impl_->display) return false; // headless environment
    const int screen = api.XDefaultScreen(impl_->display);
    const XWindow root = api.XRootWindow(impl_->display, screen);

    int fbAttribs[] = {
        GLX_DOUBLEBUFFER, 1,
        GLX_RED_SIZE, 8, GLX_GREEN_SIZE, 8, GLX_BLUE_SIZE, 8, GLX_ALPHA_SIZE, 8,
        GLX_DEPTH_SIZE, 24, GLX_STENCIL_SIZE, 8,
        GLX_SAMPLE_BUFFERS, hints.samples > 0 ? 1 : 0,
        GLX_SAMPLES, hints.samples > 0 ? hints.samples : 0,
        GLX_NONE,
    };
    int fbCount = 0;
    GLXFBConfig* configs = api.glXChooseFBConfig(impl_->display, screen, fbAttribs, &fbCount);
    if (!configs || fbCount <= 0) return false;
    impl_->fbConfig = configs[0];
    XVisualInfo* visual = api.glXGetVisualFromFBConfig(impl_->display, impl_->fbConfig);
    if (!visual) { api.XFree(configs); return false; }

    Colormap colormap = api.XCreateColormap(impl_->display, root, visual->visual, X11_AllocNone);
    XSetWindowAttributes swa{};
    swa.colormap = colormap;
    swa.event_mask = X11_KeyPressMask | X11_KeyReleaseMask | X11_ButtonPressMask |
                     X11_ButtonReleaseMask | X11_PointerMotionMask | X11_StructureNotifyMask | X11_FocusChangeMask;

    impl_->window = api.XCreateWindow(impl_->display, root, 0, 0, static_cast<unsigned int>(width),
                                      static_cast<unsigned int>(height), 0, visual->depth, X11_InputOutput,
                                      visual->visual, X11_CWColormap | X11_CWEventMask, &swa);
    api.XFree(visual);
    api.XFree(configs);
    if (!impl_->window) return false;

    std::string titleStr(title);
    api.XStoreName(impl_->display, impl_->window, titleStr.c_str());
    nameUtf8(*impl_, title);
    impl_->fullscreen = false;
    api.XSelectInput(impl_->display, impl_->window, swa.event_mask);
    impl_->wmDelete = api.XInternAtom(impl_->display, "WM_DELETE_WINDOW", 0);
    api.XSetWMProtocols(impl_->display, impl_->window, &impl_->wmDelete, 1);
    api.XMapWindow(impl_->display, impl_->window);
    impl_->atomClipboard = api.XInternAtom(impl_->display, "CLIPBOARD", 0);
    impl_->atomUtf8 = api.XInternAtom(impl_->display, "UTF8_STRING", 0);
    impl_->atomTargets = api.XInternAtom(impl_->display, "TARGETS", 0);
    impl_->atomProperty = api.XInternAtom(impl_->display, "FUHGL_CLIPBOARD", 0);
    impl_->ownsClipboard = false;
    // F53: announce XDND support (version 5) and intern the protocol atoms
    impl_->xdndEnter = api.XInternAtom(impl_->display, "XdndEnter", 0);
    impl_->xdndPosition = api.XInternAtom(impl_->display, "XdndPosition", 0);
    impl_->xdndStatus = api.XInternAtom(impl_->display, "XdndStatus", 0);
    impl_->xdndLeave = api.XInternAtom(impl_->display, "XdndLeave", 0);
    impl_->xdndDrop = api.XInternAtom(impl_->display, "XdndDrop", 0);
    impl_->xdndFinished = api.XInternAtom(impl_->display, "XdndFinished", 0);
    impl_->xdndSelection = api.XInternAtom(impl_->display, "XdndSelection", 0);
    impl_->xdndActionCopy = api.XInternAtom(impl_->display, "XdndActionCopy", 0);
    impl_->xdndTypeList = api.XInternAtom(impl_->display, "XdndTypeList", 0);
    impl_->atomUriList = api.XInternAtom(impl_->display, "text/uri-list", 0);
    impl_->atomDropProperty = api.XInternAtom(impl_->display, "FUHGL_DROP", 0);
    {
        const Atom xdndAware = api.XInternAtom(impl_->display, "XdndAware", 0);
        const long version = 5;
        api.XChangeProperty(impl_->display, impl_->window, xdndAware, X11_XA_ATOM, 32, X11_PropModeReplace,
                            reinterpret_cast<const unsigned char*>(&version), 1);
    }

    // Create the GL context: requested version, then (PI-2) the configured minimum version,
    // then the legacy glXCreateContext below.
    const bool trapErrors = api.XSync && api.XSetErrorHandler;
    XErrorHandler previousHandler = nullptr;
    if (trapErrors) {
        api.XSync(impl_->display, 0); // earlier errors still go to the previous handler
        previousHandler = api.XSetErrorHandler(onContextError);
    }
    const auto chain = contextRequestChain(hints);
    for (std::size_t i = 0; api.glXCreateContextAttribsARB && i < chain.size() && !impl_->context; ++i) {
        const ContextRequest& r = chain[i];
        int attribs[9];
        int n = 0;
        attribs[n++] = GLX_CONTEXT_MAJOR_VERSION_ARB; attribs[n++] = r.major;
        attribs[n++] = GLX_CONTEXT_MINOR_VERSION_ARB; attribs[n++] = r.minor;
        if (r.profile != ContextRequest::Profile::None) {
            attribs[n++] = GLX_CONTEXT_PROFILE_MASK_ARB;
            attribs[n++] = r.profile == ContextRequest::Profile::Core ? GLX_CONTEXT_CORE_PROFILE_BIT_ARB
                                                                      : GLX_CONTEXT_COMPATIBILITY_PROFILE_BIT_ARB;
        }
        attribs[n++] = GLX_NONE;
        gContextError = false;
        impl_->context = api.glXCreateContextAttribsARB(impl_->display, impl_->fbConfig, nullptr, 1, attribs);
        if (trapErrors) api.XSync(impl_->display, 0); // the error arrives with the server's answer
        if (gContextError && impl_->context) {
            api.glXDestroyContext(impl_->display, impl_->context);
            impl_->context = nullptr;
        }
        if (impl_->context) {
            obtained_ = r;
            fellBack_ = i > 0;
        }
    }
    if (!impl_->context) {
        XVisualInfo* vis2 = api.glXGetVisualFromFBConfig(impl_->display, impl_->fbConfig);
        if (vis2 && api.glXCreateContext) {
            impl_->context = api.glXCreateContext(impl_->display, vis2, nullptr, 1);
            api.XFree(vis2);
            fellBack_ = true; // legacy context, version unknown (obtained_ stays zero)
        }
    }
    if (trapErrors) {
        api.XSync(impl_->display, 0);
        api.XSetErrorHandler(previousHandler);
    }
    if (!impl_->context) return false;
    if (fellBack_) std::fprintf(stderr, "[fuhgl] GL %d.%d context not available, using %d.%d\n", hints.glMajor, hints.glMinor, obtained_.major, obtained_.minor);

    api.glXMakeCurrent(impl_->display, impl_->window, impl_->context);

    // Vsync (best effort).
    if (api.glXSwapIntervalEXT) api.glXSwapIntervalEXT(impl_->display, impl_->window, hints.vsync ? 1 : 0);
    else if (api.glXSwapIntervalSGI) api.glXSwapIntervalSGI(hints.vsync ? 1 : 0);

    impl_->width = impl_->height = 0;
    XEvent ev{};
    // Drain the initial ConfigureNotify so width/height are correct.
    api.XNextEvent(impl_->display, &ev); // MapNotify
    while (api.XPending(impl_->display)) {
        api.XNextEvent(impl_->display, &ev);
        if (ev.type == X11_ConfigureNotify) {
            impl_->width = ev.xconfigure.width;
            impl_->height = ev.xconfigure.height;
        }
    }
    if (impl_->width <= 0) impl_->width = width;
    if (impl_->height <= 0) impl_->height = height;

    impl_->open = true;
    impl_->closeRequested = false;
    impl_->startTime = std::chrono::steady_clock::now();

    gl::init(); // load the GL function table now that a context is current
    return true;
}

void Window::destroy() {
    if (!impl_) return;
    setPointerLocked(false);
    if (impl_->hiddenCursor && impl_->display) {
        impl_->api.XFreeCursor(impl_->display, impl_->hiddenCursor);
        impl_->hiddenCursor = 0;
    }
    if (impl_->display && impl_->context) {
        impl_->api.glXMakeCurrent(impl_->display, 0, nullptr);
        impl_->api.glXDestroyContext(impl_->display, impl_->context);
    }
    if (impl_->display)
        for (Cursor& c : impl_->cursors)
            if (c && impl_->api.XFreeCursor) { impl_->api.XFreeCursor(impl_->display, c); c = 0; }
    if (impl_->display && impl_->window) impl_->api.XDestroyWindow(impl_->display, impl_->window);
    if (impl_->display) impl_->api.XCloseDisplay(impl_->display);
    impl_->display = nullptr;
    impl_->window = 0;
    impl_->context = nullptr;
    impl_->open = false;
}

bool Window::isOpen() const { return impl_->open; }
bool Window::shouldClose() const { return impl_->closeRequested; }
void Window::setShouldClose(bool value) { if (value) setPointerLocked(false); impl_->closeRequested = value; }

void Window::pollEvents() {
    if (!impl_->display) return;
    auto& api = impl_->api;
    XEvent ev{};
    while (api.XPending(impl_->display)) {
        api.XNextEvent(impl_->display, &ev);
        switch (ev.type) {
            case X11_FocusOut: case X11_UnmapNotify:
                setPointerLocked(false);
                break;
            case X11_ConfigureNotify:
                if (impl_->width != ev.xconfigure.width || impl_->height != ev.xconfigure.height) setPointerLocked(false);
                impl_->width = ev.xconfigure.width;
                impl_->height = ev.xconfigure.height;
                if (impl_->onResize) impl_->onResize(impl_->width, impl_->height);
                break;
            case X11_ClientMessage:
                if (ev.xclient.message_type == impl_->xdndEnter) {
                    impl_->dragSource = static_cast<XWindow>(ev.xclient.data.l[0]);
                    // types: up to three inline (l[2..4]); more than three live in the source's XdndTypeList
                    bool uri = false;
                    for (int i = 2; i < 5; ++i) uri = uri || static_cast<Atom>(ev.xclient.data.l[i]) == impl_->atomUriList;
                    if (!uri && (ev.xclient.data.l[1] & 1)) uri = true; // many types: optimistic, the convert request tells
                    impl_->dragAccepts = uri;
                } else if (ev.xclient.message_type == impl_->xdndPosition) {
                    XEvent reply{};
                    reply.xclient.type = X11_ClientMessage;
                    reply.xclient.display = impl_->display;
                    reply.xclient.window = impl_->dragSource;
                    reply.xclient.message_type = impl_->xdndStatus;
                    reply.xclient.format = 32;
                    reply.xclient.data.l[0] = static_cast<long>(impl_->window);
                    reply.xclient.data.l[1] = impl_->dragAccepts ? 1 : 0;
                    reply.xclient.data.l[4] = impl_->dragAccepts ? static_cast<long>(impl_->xdndActionCopy) : 0;
                    api.XSendEvent(impl_->display, impl_->dragSource, 0, 0, &reply);
                    api.XFlush(impl_->display);
                } else if (ev.xclient.message_type == impl_->xdndLeave) {
                    impl_->dragSource = 0;
                    impl_->dragAccepts = false;
                } else if (ev.xclient.message_type == impl_->xdndDrop) {
                    if (impl_->dragAccepts && impl_->onDrop) {
                        api.XConvertSelection(impl_->display, impl_->xdndSelection, impl_->atomUriList, impl_->atomDropProperty,
                                              impl_->window, static_cast<unsigned long>(ev.xclient.data.l[2]));
                        api.XFlush(impl_->display); // the SelectionNotify below finishes the drop
                    } else {
                        impl_->finishDrop(false);
                    }
                } else if (static_cast<Atom>(ev.xclient.data.l[0]) == impl_->wmDelete) {
                    setPointerLocked(false);
                    impl_->closeRequested = true;
                    if (impl_->onClose) impl_->onClose();
                }
                break;
            case X11_SelectionNotify:
                if (ev.xselection.selection == impl_->xdndSelection) {
                    std::vector<std::string> paths;
                    if (ev.xselection.property != 0) {
                        Atom type = 0;
                        int format = 0;
                        unsigned long count = 0, rest = 0;
                        unsigned char* data = nullptr;
                        if (api.XGetWindowProperty(impl_->display, impl_->window, impl_->atomDropProperty, 0, 1 << 20, 1, 0, &type,
                                                   &format, &count, &rest, &data) == 0 && data && format == 8)
                            paths = textutil::parseUriList(std::string_view(reinterpret_cast<const char*>(data), count));
                        if (data) api.XFree(data);
                    }
                    impl_->finishDrop(!paths.empty());
                    if (!paths.empty() && impl_->onDrop) impl_->onDrop(paths);
                }
                break;
            case X11_KeyPress:
            case X11_KeyRelease: {
                const unsigned long sym = api.XLookupKeysym ? api.XLookupKeysym(&ev.xkey, 0) : 0;
                const Key key = mapKey(sym);
                if (key != Key::Unknown && impl_->onKey)
                    impl_->onKey(key, ev.type == X11_KeyPress ? Action::Press : Action::Release);
                if (ev.type == X11_KeyPress && impl_->onChar) {
                    const char32_t cp = impl_->charOf(ev.xkey);
                    if (cp) impl_->onChar(cp);
                }
                break;
            }
            case X11_SelectionRequest:
                impl_->answerSelectionRequest(ev.xselectionrequest);
                break;
            case X11_SelectionClear:
                if (ev.xselectionclear.selection == impl_->atomClipboard) impl_->ownsClipboard = false;
                break;
            case X11_ButtonPress:
            case X11_ButtonRelease: {
                const bool press = ev.type == X11_ButtonPress;
                if (ev.xbutton.button == X11_Button4 || ev.xbutton.button == X11_Button5) {
                    if (impl_->onScroll)
                        impl_->onScroll(0.0, ev.xbutton.button == X11_Button4 ? 1.0 : -1.0);
                } else if (impl_->onMouseButton) {
                    MouseButton b = MouseButton::Left;
                    if (ev.xbutton.button == X11_Button2) b = MouseButton::Middle;
                    else if (ev.xbutton.button == X11_Button3) b = MouseButton::Right;
                    impl_->onMouseButton(b, press ? Action::Press : Action::Release);
                }
                break;
            }
            case X11_MotionNotify:
                if (!pointerLocked() && impl_->onCursorPos) impl_->onCursorPos(ev.xmotion.x, ev.xmotion.y);
                break;
            default:
                break;
        }
    }
    if (pointerLocked()) {
        XWindow focus = 0, root = 0, child = 0;
        int revert = 0, rootX = 0, rootY = 0, x = 0, y = 0;
        unsigned int mask = 0;
        api.XGetInputFocus(impl_->display, &focus, &revert);
        if (focus != impl_->window ||
            !api.XQueryPointer(impl_->display, impl_->window, &root, &child, &rootX, &rootY, &x, &y, &mask)) {
            setPointerLocked(false);
            return;
        }
        const int centerX = impl_->width / 2, centerY = impl_->height / 2;
        if (x != centerX || y != centerY) {
            api.XWarpPointer(impl_->display, 0, impl_->window, 0, 0, 0, 0, centerX, centerY);
            api.XFlush(impl_->display);
            if (impl_->onRelativeCursor) impl_->onRelativeCursor(x - centerX, y - centerY);
        }
    }
}

void Window::swapBuffers() {
    if (impl_->display && impl_->window) impl_->api.glXSwapBuffers(impl_->display, impl_->window);
}

void Window::makeCurrent() {
    if (impl_->display && impl_->context) impl_->api.glXMakeCurrent(impl_->display, impl_->window, impl_->context);
}

int Window::width() const { return impl_->width; }
int Window::height() const { return impl_->height; }
int Window::framebufferWidth() const { return impl_->width; }  // X11: 1:1 unless WM scales
int Window::framebufferHeight() const { return impl_->height; }

double Window::time() const {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - impl_->startTime).count();
}

void Window::setTitle(std::string_view title) {
    if (impl_->display && impl_->window) {
        std::string s(title);
        impl_->api.XStoreName(impl_->display, impl_->window, s.c_str());
        nameUtf8(*impl_, title);
    }
}

bool Window::fullscreen() const { return impl_->fullscreen; }

bool Window::setFullscreen(bool on) {
    auto& api = impl_->api;
    if (!impl_->display || !impl_->window || !api.XSendEvent || !api.XGetWindowProperty) return false;
    const XWindow root = api.XRootWindow(impl_->display, api.XDefaultScreen(impl_->display));
    const Atom wanted = api.XInternAtom(impl_->display, "_NET_WM_STATE_FULLSCREEN", 0);
    // Only a window manager can do it (EWMH); it lists what it knows on the root window.
    bool known = false;
    {
        Atom type = 0;
        int format = 0;
        unsigned long count = 0, rest = 0;
        unsigned char* data = nullptr;
        if (api.XGetWindowProperty(impl_->display, root, api.XInternAtom(impl_->display, "_NET_SUPPORTED", 0), 0, 4096, 0, X11_XA_ATOM,
                                   &type, &format, &count, &rest, &data) == 0 && data && format == 32)
            for (unsigned long i = 0; i < count; ++i) known = known || reinterpret_cast<const Atom*>(data)[i] == wanted;
        if (data) api.XFree(data);
    }
    if (!known) return false;
    if (on == impl_->fullscreen) return true;
    XEvent ask{};
    ask.xclient.type = X11_ClientMessage;
    ask.xclient.window = impl_->window;
    ask.xclient.message_type = api.XInternAtom(impl_->display, "_NET_WM_STATE", 0);
    ask.xclient.format = 32;
    ask.xclient.data.l[0] = on ? 1 : 0; // _NET_WM_STATE_ADD / _REMOVE
    ask.xclient.data.l[1] = static_cast<long>(wanted);
    ask.xclient.data.l[3] = 1; // from a normal application
    constexpr long redirectAndNotify = (1L << 20) | (1L << 19); // SubstructureRedirectMask | SubstructureNotifyMask
    if (!api.XSendEvent(impl_->display, root, 0, redirectAndNotify, &ask)) return false;
    if (api.XFlush) api.XFlush(impl_->display);
    impl_->fullscreen = on;
    return true;
}

bool Window::setClipboardText(std::string_view utf8) {
    auto& api = impl_->api;
    impl_->clipboard.assign(utf8);
    if (!impl_->display || !api.XSetSelectionOwner) return false;
    api.XSetSelectionOwner(impl_->display, impl_->atomClipboard, impl_->window, X11_CurrentTime);
    api.XFlush(impl_->display);
    impl_->ownsClipboard = api.XGetSelectionOwner(impl_->display, impl_->atomClipboard) == impl_->window;
    return impl_->ownsClipboard;
}

std::string Window::clipboardText() const {
    auto& api = impl_->api;
    if (!impl_->display || !api.XConvertSelection) return impl_->clipboard;
    if (impl_->ownsClipboard) return impl_->clipboard; // we are the owner: no round trip
    if (api.XGetSelectionOwner(impl_->display, impl_->atomClipboard) == 0) return {};
    api.XDeleteProperty(impl_->display, impl_->window, impl_->atomProperty);
    api.XConvertSelection(impl_->display, impl_->atomClipboard, impl_->atomUtf8, impl_->atomProperty, impl_->window, X11_CurrentTime);
    api.XFlush(impl_->display);
    XEvent ev{};
    bool got = false;
    for (int i = 0; i < 500 && !got; ++i) { // up to ~0.5 s
        if (api.XCheckTypedWindowEvent(impl_->display, impl_->window, X11_SelectionNotify, &ev)) { got = true; break; }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    if (!got || ev.xselection.property == 0) return {};
    Atom type = 0;
    int format = 0;
    unsigned long count = 0, rest = 0;
    unsigned char* data = nullptr;
    std::string out;
    if (api.XGetWindowProperty(impl_->display, impl_->window, impl_->atomProperty, 0, 1 << 20, 1, 0, &type, &format, &count, &rest, &data) == 0 &&
        data && format == 8) {
        out.assign(reinterpret_cast<const char*>(data), count);
    }
    if (data) api.XFree(data);
    return out;
}

bool Window::pointerLocked() const { return impl_ && impl_->pointerLocked; }

bool Window::setPointerLocked(bool locked) {
    if (!impl_) return !locked;
    auto& p = *impl_;
    auto& api = p.api;
    if (locked == p.pointerLocked) return true;
    if (!locked) {
        api.XUngrabPointer(p.display, 0); // CurrentTime
        api.XFlush(p.display);
        p.pointerLocked = false;
        return true;
    }
    if (!p.open || p.closeRequested || p.width < 2 || p.height < 2 || !api.XGetInputFocus ||
        !api.XGrabPointer || !api.XUngrabPointer || !api.XQueryPointer || !api.XWarpPointer ||
        !api.XCreateBitmapFromData || !api.XCreatePixmapCursor || !api.XFreePixmap || !api.XFreeCursor)
        return false;
    XWindow focus = 0;
    int revert = 0;
    api.XGetInputFocus(p.display, &focus, &revert);
    if (focus != p.window) return false;
    if (!p.hiddenCursor) {
        const char blank = 0;
        const Pixmap bitmap = api.XCreateBitmapFromData(p.display, p.window, &blank, 1, 1);
        if (!bitmap) return false;
        XColor color{};
        p.hiddenCursor = api.XCreatePixmapCursor(p.display, bitmap, bitmap, &color, &color, 0, 0);
        api.XFreePixmap(p.display, bitmap);
        if (!p.hiddenCursor) return false;
    }
    // GrabModeAsync=1; GrabSuccess=0. Confine to this window and hide the cursor.
    if (api.XGrabPointer(p.display, p.window, 1, X11_PointerMotionMask | X11_ButtonPressMask |
        X11_ButtonReleaseMask, 1, 1, p.window, p.hiddenCursor, 0) != 0) return false;
    p.pointerLocked = true;
    api.XWarpPointer(p.display, 0, p.window, 0, 0, 0, 0, p.width / 2, p.height / 2);
    api.XFlush(p.display);
    return true;
}

void Window::setRelativeCursorCallback(RelativeCursorCallback cb) {
    if (impl_) impl_->onRelativeCursor = std::move(cb);
}

void Window::setCursorShape(CursorShape shape) {
    auto& api = impl_->api;
    if (!impl_->display || !impl_->window || !api.XCreateFontCursor || !api.XDefineCursor) return;
    static const unsigned int kShapes[] = {XC_left_ptr_, XC_xterm_, XC_hand2_, XC_crosshair_, XC_sb_h_double_arrow_, XC_sb_v_double_arrow_, XC_fleur_};
    const int i = static_cast<int>(shape);
    if (i < 0 || i >= 7) return;
    if (!impl_->cursors[i]) impl_->cursors[i] = api.XCreateFontCursor(impl_->display, kShapes[i]);
    api.XDefineCursor(impl_->display, impl_->window, impl_->cursors[i]);
    api.XFlush(impl_->display);
}

void Window::setCharCallback(CharCallback cb) { impl_->onChar = std::move(cb); }
void Window::setDropCallback(DropCallback cb) { impl_->onDrop = std::move(cb); }

void Window::setResizeCallback(ResizeCallback cb) { impl_->onResize = std::move(cb); }
void Window::setKeyCallback(KeyCallback cb) { impl_->onKey = std::move(cb); }
void Window::setMouseButtonCallback(MouseButtonCallback cb) { impl_->onMouseButton = std::move(cb); }
void Window::setCursorPosCallback(CursorPosCallback cb) { impl_->onCursorPos = std::move(cb); }
void Window::setScrollCallback(ScrollCallback cb) { impl_->onScroll = std::move(cb); }
void Window::setCloseCallback(CloseCallback cb) { impl_->onClose = std::move(cb); }

} // namespace fuhgl
