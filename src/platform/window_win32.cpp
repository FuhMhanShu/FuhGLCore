// Win32/WGL backend for fuhgl::Window. Uses only system libraries
// (user32/gdi32/opengl32); wglCreateContextAttribsARB is obtained at runtime
// via wglGetProcAddress through fuhgl::gl::procAddress().

#include "fuhgl/window.hpp"

#include <cstdio>
#include "fuhgl/gl/loader.hpp"

#include "text_util.hpp"

#ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <windowsx.h> // GET_X_LPARAM / GET_Y_LPARAM / GET_WHEEL_DELTA_WPARAM
#include <shellapi.h>  // DragAcceptFiles / DragQueryFileW (WM_DROPFILES)

#include <chrono>
#include <cstring>
#include <string>

namespace fuhgl {

// PIMPL definition at namespace scope (the forward declaration is public in
// window.hpp); must precede wndProc, which dereferences it.
struct Window::Impl {
    HWND hwnd = nullptr;
    HDC hdc = nullptr;
    HGLRC context = nullptr;
    int width = 0, height = 0;
    bool open = false;
    bool closeRequested = false;
    std::chrono::steady_clock::time_point startTime;
    bool fullscreen = false;
    LONG_PTR windowedStyle = 0;            // before setFullscreen(true)
    WINDOWPLACEMENT windowedPlace{};

    ResizeCallback onResize;
    KeyCallback onKey;
    MouseButtonCallback onMouseButton;
    CursorPosCallback onCursorPos;
    RelativeCursorCallback onRelativeCursor;
    bool pointerLocked = false;
    POINT pointerCenter{};
    ScrollCallback onScroll;
    CloseCallback onClose;
    CharCallback onChar;
    DropCallback onDrop;
    wchar_t highSurrogate = 0; // pending first half of a surrogate pair (WM_CHAR)
    HCURSOR cursor = nullptr;  // F52: shape applied on WM_SETCURSOR over the client area

    void releasePointer() {
        if (!pointerLocked) return;
        pointerLocked = false;
        ClipCursor(nullptr);
        SetCursor(cursor ? cursor : LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)));
    }
};

namespace {

constexpr const wchar_t* kClassName = L"FuhGLCoreWindow";

Key mapVKey(WPARAM vk, LPARAM lParam) {
    const bool extended = (lParam & (1 << 24)) != 0;
    switch (vk) {
        case VK_ESCAPE: return Key::Escape;
        case VK_SPACE: return Key::Space;
        case VK_LEFT: return Key::Left;
        case VK_UP: return Key::Up;
        case VK_RIGHT: return Key::Right;
        case VK_DOWN: return Key::Down;
        case VK_LSHIFT: return Key::LeftShift;
        case VK_RSHIFT: return Key::RightShift;
        case VK_LCONTROL: return Key::LeftControl;
        case VK_RCONTROL: return Key::RightControl;
        // WM_KEYDOWN reports the generic VK_SHIFT/CONTROL/MENU: the side comes from scan code / extended bit
        case VK_SHIFT:
            return MapVirtualKeyW(static_cast<UINT>((lParam >> 16) & 0xFF), MAPVK_VSC_TO_VK_EX) == VK_RSHIFT ? Key::RightShift
                                                                                                          : Key::LeftShift;
        case VK_CONTROL: return extended ? Key::RightControl : Key::LeftControl;
        case VK_MENU: return extended ? Key::RightAlt : Key::LeftAlt;
        case VK_LMENU: return Key::LeftAlt;
        case VK_RMENU: return Key::RightAlt;
        case VK_RETURN: return Key::Enter;
        case VK_BACK: return Key::Backspace;
        case VK_TAB: return Key::Tab;
        case VK_DELETE: return Key::Delete;
        case VK_INSERT: return Key::Insert;
        case VK_HOME: return Key::Home;
        case VK_END: return Key::End;
        case VK_PRIOR: return Key::PageUp;
        case VK_NEXT: return Key::PageDown;
        default: break;
    }
    if (vk >= VK_F1 && vk <= VK_F12) return static_cast<Key>(static_cast<int>(Key::F1) + static_cast<int>(vk - VK_F1));
    if (vk >= 'A' && vk <= 'Z') return static_cast<Key>(static_cast<int>(Key::A) + (vk - 'A'));
    if (vk >= '0' && vk <= '9') return static_cast<Key>(static_cast<int>(Key::Digit0) + (vk - '0'));
    return Key::Unknown;
}

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* impl = reinterpret_cast<Window::Impl*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!impl) return DefWindowProcW(hwnd, msg, wParam, lParam);
    switch (msg) {
        case WM_KILLFOCUS:
        case WM_MOVE:
            impl->releasePointer();
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        case WM_CLOSE:
            impl->releasePointer();
            impl->closeRequested = true;
            if (impl->onClose) impl->onClose();
            return 0;
        case WM_SIZE:
            impl->releasePointer();
            impl->width = LOWORD(lParam);
            impl->height = HIWORD(lParam);
            if (impl->onResize) impl->onResize(impl->width, impl->height);
            return 0;
        case WM_KEYDOWN:
        case WM_KEYUP:
        case WM_SYSKEYDOWN:
        case WM_SYSKEYUP: {
            const bool up = msg == WM_KEYUP || msg == WM_SYSKEYUP;
            const Key key = mapVKey(wParam, lParam);
            if (key != Key::Unknown && impl->onKey) {
                Action action = up ? Action::Release : ((lParam & (1 << 30)) ? Action::Repeat : Action::Press);
                impl->onKey(key, action);
            }
            // system keys (Alt, Alt+F4, F10) keep their default handling
            return (msg == WM_SYSKEYDOWN || msg == WM_SYSKEYUP) ? DefWindowProcW(hwnd, msg, wParam, lParam) : 0;
        }
        case WM_CHAR: {
            const wchar_t c = static_cast<wchar_t>(wParam);
            if (c >= 0xD800 && c <= 0xDBFF) { impl->highSurrogate = c; return 0; }
            char32_t cp = c;
            if (c >= 0xDC00 && c <= 0xDFFF) {
                cp = impl->highSurrogate ? 0x10000 + ((impl->highSurrogate - 0xD800) << 10) + (c - 0xDC00) : 0xFFFD;
            }
            impl->highSurrogate = 0;
            if (cp >= 0x20 && cp != 0x7F && !(cp >= 0x80 && cp < 0xA0) && impl->onChar) impl->onChar(cp);
            return 0;
        }
        case WM_DROPFILES: {
            HDROP drop = reinterpret_cast<HDROP>(wParam);
            std::vector<std::string> paths;
            const UINT n = DragQueryFileW(drop, 0xFFFFFFFFu, nullptr, 0);
            for (UINT i = 0; i < n; ++i) {
                const UINT len = DragQueryFileW(drop, i, nullptr, 0);
                std::wstring w16(len + 1, L'\0');
                DragQueryFileW(drop, i, w16.data(), len + 1);
                w16.resize(len);
                if (w16.empty()) continue;
                std::u16string u16(w16.begin(), w16.end());
                paths.push_back(textutil::utf16ToUtf8(u16));
            }
            DragFinish(drop);
            if (!paths.empty() && impl->onDrop) impl->onDrop(paths);
            return 0;
        }
        case WM_SETCURSOR:
            if (impl->pointerLocked) { SetCursor(nullptr); return TRUE; }
            if (LOWORD(lParam) == HTCLIENT && impl->cursor) {
                SetCursor(impl->cursor);
                return TRUE;
            }
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        case WM_LBUTTONDOWN: case WM_LBUTTONUP:
        case WM_RBUTTONDOWN: case WM_RBUTTONUP:
        case WM_MBUTTONDOWN: case WM_MBUTTONUP: {
            if (impl->onMouseButton) {
                MouseButton b = msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP ? MouseButton::Left
                              : msg == WM_RBUTTONDOWN || msg == WM_RBUTTONUP ? MouseButton::Right
                                                                           : MouseButton::Middle;
                const bool press = msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN || msg == WM_MBUTTONDOWN;
                impl->onMouseButton(b, press ? Action::Press : Action::Release);
            }
            return 0;
        }
        case WM_MOUSEMOVE:
            if (!impl->pointerLocked && impl->onCursorPos)
                impl->onCursorPos(static_cast<double>(GET_X_LPARAM(lParam)), static_cast<double>(GET_Y_LPARAM(lParam)));
            return 0;
        case WM_MOUSEWHEEL:
            if (impl->onScroll)
                impl->onScroll(0.0, static_cast<double>(GET_WHEEL_DELTA_WPARAM(wParam)) / WHEEL_DELTA);
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

void registerClass(HINSTANCE inst) {
    static bool done = false;
    if (done) return;
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_OWNDC;
    wc.lpfnWndProc = wndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)); // IDC_ARROW
    wc.lpszClassName = kClassName;
    RegisterClassExW(&wc);
    done = true;
}

std::wstring wide(std::string_view utf8) {
    const std::u16string text = textutil::utf8ToUtf16(utf8);
    return {text.begin(), text.end()};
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
    HINSTANCE inst = GetModuleHandleW(nullptr);
    registerClass(inst);

    const std::wstring wtitle = wide(title);
    DWORD style = WS_OVERLAPPEDWINDOW;
    if (!hints.resizable) style &= ~(WS_THICKFRAME | WS_MAXIMIZEBOX);

    RECT rc{0, 0, width, height};
    AdjustWindowRect(&rc, style, FALSE);
    impl_->hwnd = CreateWindowExW(0, kClassName, wtitle.c_str(), style, CW_USEDEFAULT, CW_USEDEFAULT,
                                  rc.right - rc.left, rc.bottom - rc.top, nullptr, nullptr, inst, nullptr);
    if (!impl_->hwnd) return false;
    SetWindowLongPtrW(impl_->hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(impl_.get()));
    DragAcceptFiles(impl_->hwnd, TRUE); // F53

    impl_->hdc = GetDC(impl_->hwnd);
    if (!impl_->hdc) return false;

    PIXELFORMATDESCRIPTOR pfd{};
    pfd.nSize = sizeof(pfd);
    pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA;
    pfd.cColorBits = 32;
    pfd.cDepthBits = 24;
    pfd.cStencilBits = 8;
    pfd.iLayerType = PFD_MAIN_PLANE;
    const int pf = ChoosePixelFormat(impl_->hdc, &pfd);
    if (!pf || !SetPixelFormat(impl_->hdc, pf, &pfd)) return false;

    // Temporary legacy context so wglGetProcAddress can hand us
    // wglCreateContextAttribsARB before any modern context exists.
    HGLRC temp = wglCreateContext(impl_->hdc);
    if (!temp) return false;
    wglMakeCurrent(impl_->hdc, temp);

    using WglCreateContextAttribsFn = HGLRC (*)(HDC, HGLRC, const int*);
    auto wglCreateContextAttribsARB = reinterpret_cast<WglCreateContextAttribsFn>(
        gl::procAddress("wglCreateContextAttribsARB"));

    constexpr int WGL_CONTEXT_MAJOR_VERSION_ARB = 0x2091;
    constexpr int WGL_CONTEXT_MINOR_VERSION_ARB = 0x2092;
    constexpr int WGL_CONTEXT_PROFILE_MASK_ARB = 0x9126;
    constexpr int WGL_CONTEXT_CORE_PROFILE_BIT_ARB = 0x00000001;
    constexpr int WGL_CONTEXT_COMPATIBILITY_PROFILE_BIT_ARB = 0x00000002;

    // PI-2: requested version first, then the configured minimum, then the legacy context.
    const auto chain = contextRequestChain(hints);
    for (std::size_t i = 0; wglCreateContextAttribsARB && i < chain.size() && !impl_->context; ++i) {
        const ContextRequest& r = chain[i];
        int attribs[9];
        int n = 0;
        attribs[n++] = WGL_CONTEXT_MAJOR_VERSION_ARB; attribs[n++] = r.major;
        attribs[n++] = WGL_CONTEXT_MINOR_VERSION_ARB; attribs[n++] = r.minor;
        if (r.profile != ContextRequest::Profile::None) {
            attribs[n++] = WGL_CONTEXT_PROFILE_MASK_ARB;
            attribs[n++] = r.profile == ContextRequest::Profile::Core ? WGL_CONTEXT_CORE_PROFILE_BIT_ARB
                                                                      : WGL_CONTEXT_COMPATIBILITY_PROFILE_BIT_ARB;
        }
        attribs[n++] = 0;
        impl_->context = wglCreateContextAttribsARB(impl_->hdc, nullptr, attribs);
        if (impl_->context) {
            obtained_ = r;
            fellBack_ = i > 0;
        }
    }
    if (!impl_->context) {
        impl_->context = wglCreateContext(impl_->hdc); // legacy fallback (version unknown)
        fellBack_ = true;
    }
    wglMakeCurrent(impl_->hdc, impl_->context);
    wglDeleteContext(temp);
    if (!impl_->context) return false;
    if (fellBack_) std::fprintf(stderr, "[fuhgl] GL %d.%d context not available, using %d.%d\n", hints.glMajor, hints.glMinor, obtained_.major, obtained_.minor);

    using WglSwapIntervalFn = BOOL (*)(int);
    if (auto wglSwapIntervalEXT = reinterpret_cast<WglSwapIntervalFn>(gl::procAddress("wglSwapIntervalEXT")))
        wglSwapIntervalEXT(hints.vsync ? 1 : 0);

    impl_->width = width;
    impl_->height = height;
    impl_->open = true;
    impl_->closeRequested = false;
    impl_->fullscreen = false;
    impl_->startTime = std::chrono::steady_clock::now();

    ShowWindow(impl_->hwnd, SW_SHOW);
    UpdateWindow(impl_->hwnd);

    gl::init();
    return true;
}

void Window::destroy() {
    if (!impl_) return;
    impl_->releasePointer();
    if (impl_->context) {
        wglMakeCurrent(nullptr, nullptr);
        wglDeleteContext(impl_->context);
        impl_->context = nullptr;
    }
    if (impl_->hwnd && impl_->hdc) ReleaseDC(impl_->hwnd, impl_->hdc);
    if (impl_->hwnd) DestroyWindow(impl_->hwnd);
    impl_->hwnd = nullptr;
    impl_->hdc = nullptr;
    impl_->open = false;
}

bool Window::isOpen() const { return impl_->open; }
bool Window::shouldClose() const { return impl_->closeRequested; }
void Window::setShouldClose(bool value) { if (value) setPointerLocked(false); impl_->closeRequested = value; }

void Window::pollEvents() {
    if (!impl_->hwnd) return;
    MSG msg{};
    while (PeekMessageW(&msg, impl_->hwnd, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (pointerLocked()) {
        POINT cursorPosition{};
        if (GetFocus() != impl_->hwnd || GetForegroundWindow() != impl_->hwnd || !GetCursorPos(&cursorPosition)) {
            impl_->releasePointer();
            return;
        }
        const LONG dx = cursorPosition.x - impl_->pointerCenter.x;
        const LONG dy = cursorPosition.y - impl_->pointerCenter.y;
        if (dx || dy) {
            if (!SetCursorPos(impl_->pointerCenter.x, impl_->pointerCenter.y)) {
                impl_->releasePointer();
                return;
            }
            if (impl_->onRelativeCursor) impl_->onRelativeCursor(dx, dy);
        }
    }
}

void Window::swapBuffers() {
    if (impl_->hdc) SwapBuffers(impl_->hdc);
}

void Window::makeCurrent() {
    if (impl_->hdc && impl_->context) wglMakeCurrent(impl_->hdc, impl_->context);
}

int Window::width() const { return impl_->width; }
int Window::height() const { return impl_->height; }
int Window::framebufferWidth() const {
    if (!impl_->hwnd) return impl_->width;
    RECT rc{};
    GetClientRect(impl_->hwnd, &rc);
    return rc.right - rc.left;
}
int Window::framebufferHeight() const {
    if (!impl_->hwnd) return impl_->height;
    RECT rc{};
    GetClientRect(impl_->hwnd, &rc);
    return rc.bottom - rc.top;
}

double Window::time() const {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - impl_->startTime).count();
}

void Window::setTitle(std::string_view title) {
    if (!impl_->hwnd) return;
    SetWindowTextW(impl_->hwnd, wide(title).c_str());
}

bool Window::fullscreen() const { return impl_->fullscreen; }

bool Window::setFullscreen(bool on) {
    if (!impl_->hwnd) return false;
    if (on == impl_->fullscreen) return true;
    if (on) {
        MONITORINFO monitor{};
        monitor.cbSize = sizeof(monitor);
        impl_->windowedPlace.length = sizeof(impl_->windowedPlace);
        if (!GetMonitorInfoW(MonitorFromWindow(impl_->hwnd, MONITOR_DEFAULTTONEAREST), &monitor) ||
            !GetWindowPlacement(impl_->hwnd, &impl_->windowedPlace)) return false;
        impl_->windowedStyle = GetWindowLongPtrW(impl_->hwnd, GWL_STYLE);
        impl_->fullscreen = true;
        SetWindowLongPtrW(impl_->hwnd, GWL_STYLE, (impl_->windowedStyle & ~LONG_PTR(WS_OVERLAPPEDWINDOW)) | LONG_PTR(WS_POPUP));
        const RECT& r = monitor.rcMonitor;
        SetWindowPos(impl_->hwnd, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    } else {
        impl_->fullscreen = false;
        SetWindowLongPtrW(impl_->hwnd, GWL_STYLE, impl_->windowedStyle);
        SetWindowPlacement(impl_->hwnd, &impl_->windowedPlace);
        SetWindowPos(impl_->hwnd, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
    return true;
}

void Window::setCharCallback(CharCallback cb) { impl_->onChar = std::move(cb); }
void Window::setDropCallback(DropCallback cb) { impl_->onDrop = std::move(cb); }

bool Window::setClipboardText(std::string_view utf8) {
    if (!impl_->hwnd || !OpenClipboard(impl_->hwnd)) return false;
    const std::u16string w = textutil::utf8ToUtf16(utf8);
    const SIZE_T bytes = (w.size() + 1) * sizeof(char16_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    bool ok = false;
    if (mem) {
        void* dst = GlobalLock(mem);
        if (dst) {
            std::memcpy(dst, w.c_str(), bytes);
            GlobalUnlock(mem);
            EmptyClipboard();
            ok = SetClipboardData(CF_UNICODETEXT, mem) != nullptr;
        }
        if (!ok) GlobalFree(mem);
    }
    CloseClipboard();
    return ok;
}

std::string Window::clipboardText() const {
    std::string out;
    if (!impl_->hwnd || !IsClipboardFormatAvailable(CF_UNICODETEXT) || !OpenClipboard(impl_->hwnd)) return out;
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
        if (const char16_t* p = static_cast<const char16_t*>(GlobalLock(h))) {
            out = textutil::utf16ToUtf8(p);
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    return out;
}

bool Window::pointerLocked() const { return impl_ && impl_->pointerLocked; }

bool Window::setPointerLocked(bool locked) {
    if (!impl_) return !locked;
    auto& p = *impl_;
    if (locked == p.pointerLocked) return true;
    if (!locked) { p.releasePointer(); return true; }
    if (!p.open || p.closeRequested || GetFocus() != p.hwnd || GetForegroundWindow() != p.hwnd) return false;
    RECT client{};
    if (!GetClientRect(p.hwnd, &client) || client.right < 2 || client.bottom < 2) return false;
    POINT topLeft{client.left, client.top}, bottomRight{client.right, client.bottom};
    if (!ClientToScreen(p.hwnd, &topLeft) || !ClientToScreen(p.hwnd, &bottomRight)) return false;
    const RECT clip{topLeft.x, topLeft.y, bottomRight.x, bottomRight.y};
    p.pointerCenter = {topLeft.x + (bottomRight.x - topLeft.x) / 2,
                       topLeft.y + (bottomRight.y - topLeft.y) / 2};
    if (!ClipCursor(&clip)) return false;
    if (!SetCursorPos(p.pointerCenter.x, p.pointerCenter.y)) { ClipCursor(nullptr); return false; }
    p.pointerLocked = true;
    SetCursor(nullptr);
    return true;
}

void Window::setRelativeCursorCallback(RelativeCursorCallback cb) {
    if (impl_) impl_->onRelativeCursor = std::move(cb);
}

void Window::setCursorShape(CursorShape shape) {
    static const int kIds[] = {32512, 32513, 32649, 32515, 32644, 32645, 32646}; // ARROW IBEAM HAND CROSS SIZEWE SIZENS SIZEALL
    const int i = static_cast<int>(shape);
    if (i < 0 || i >= 7) return;
    impl_->cursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(kIds[i]));
    if (!pointerLocked() && impl_->cursor) SetCursor(impl_->cursor);
}

void Window::setResizeCallback(ResizeCallback cb) { impl_->onResize = std::move(cb); }
void Window::setKeyCallback(KeyCallback cb) { impl_->onKey = std::move(cb); }
void Window::setMouseButtonCallback(MouseButtonCallback cb) { impl_->onMouseButton = std::move(cb); }
void Window::setCursorPosCallback(CursorPosCallback cb) { impl_->onCursorPos = std::move(cb); }
void Window::setScrollCallback(ScrollCallback cb) { impl_->onScroll = std::move(cb); }
void Window::setCloseCallback(CloseCallback cb) { impl_->onClose = std::move(cb); }

} // namespace fuhgl
