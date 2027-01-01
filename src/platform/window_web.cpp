// W1a: actual fuhgl::Window browser backend, built in the experimental
// WebAssembly platform target. W2a: like the native windows it fills the
// fuhgl::gl function table once the context is current, so the GL wrappers
// (Shader, Program, Buffer, Texture, Framebuffer, ...) work in the browser.
#include <fuhgl/window.hpp>
#include <fuhgl/gl/loader.hpp>
#include "web_window_detail.hpp"
#include <GLES3/gl3.h>
#include <emscripten.h>
#include <emscripten/html5.h>
#include <array>
#include <cstdio>
#include <utility>
#include <vector>

namespace fuhgl {
namespace {
constexpr char kCanvas[] = "#canvas";
Window::Impl* activeWindow = nullptr; // one host canvas/context on the main thread

enum class EventKind { Key, Button, Cursor, Scroll };
struct InputEvent {
    EventKind kind;
    Key key = Key::Unknown;
    MouseButton button = MouseButton::Left;
    Action action = Action::Press;
    double x = 0, y = 0;
};

int buttonIndex(int domButton) {
    switch (domButton) {
    case 0: return static_cast<int>(MouseButton::Left);
    case 1: return static_cast<int>(MouseButton::Middle);
    case 2: return static_cast<int>(MouseButton::Right);
    default: return -1;
    }
}
} // namespace

struct Window::Impl {
    EMSCRIPTEN_WEBGL_CONTEXT_HANDLE context = 0;
    web::detail::CanvasExtent extent;
    int maxWidth = 0, maxHeight = 0;
    bool closeRequested = false, lost = false, closePending = false;
    double started = 0;
    ResizeCallback resize;
    KeyCallback key;
    MouseButtonCallback button;
    CursorPosCallback cursor;
    ScrollCallback scroll;
    CloseCallback close;
    CharCallback character;
    DropCallback drop;
    std::string clipboard;
    std::vector<InputEvent> pending;
    std::array<bool, static_cast<std::size_t>(Key::F12) + 1> keys{};
    std::array<bool, 3> buttons{};

    ~Impl() { release(); }

    // Browser event handlers only queue input. User callbacks run from pollEvents,
    // just like in the native platform API. Mouse motion is coalesced.
    void enqueue(InputEvent event) {
        if (event.kind == EventKind::Cursor && !pending.empty() &&
            pending.back().kind == EventKind::Cursor) pending.back() = event;
        else pending.push_back(event);
    }
    void releaseInput() {
        for (std::size_t i = 0; i < keys.size(); ++i) if (keys[i]) {
            keys[i] = false;
            enqueue({EventKind::Key, static_cast<Key>(i), MouseButton::Left, Action::Release});
        }
        for (std::size_t i = 0; i < buttons.size(); ++i) if (buttons[i]) {
            buttons[i] = false;
            enqueue({EventKind::Button, Key::Unknown, static_cast<MouseButton>(i), Action::Release});
        }
    }

    static EM_BOOL keyEvent(int type, const EmscriptenKeyboardEvent* event, void* user) {
        auto& self = *static_cast<Impl*>(user);
        const Key key = web::detail::keyFromCode(event->code);
        if (key == Key::Unknown || key == Key::Tab || key == Key::F11 || key == Key::F12 ||
            event->ctrlKey || event->metaKey) {
            // Do not trap focus or browser/system shortcuts. A tracked release
            // still has to be delivered if the modifier state changed.
            if (key == Key::Unknown) return EM_FALSE;
            const auto idx = static_cast<std::size_t>(key);
            if (type != EMSCRIPTEN_EVENT_KEYUP || !self.keys[idx]) return EM_FALSE;
        }
        const auto index = static_cast<std::size_t>(key);
        const bool down = type == EMSCRIPTEN_EVENT_KEYDOWN;
        if (!down && !self.keys[index]) return EM_FALSE;
        const Action action = down ? (self.keys[index] ? Action::Repeat : Action::Press) : Action::Release;
        self.keys[index] = down;
        self.enqueue({EventKind::Key, key, MouseButton::Left, action});
        return EM_TRUE;
    }

    static EM_BOOL mouseEvent(int type, const EmscriptenMouseEvent* event, void* user) {
        auto& self = *static_cast<Impl*>(user);
        if (type == EMSCRIPTEN_EVENT_MOUSEMOVE) {
            self.enqueue({EventKind::Cursor, Key::Unknown, MouseButton::Left, Action::Press,
                          static_cast<double>(event->targetX), static_cast<double>(event->targetY)});
            return EM_FALSE;
        }
        const int index = buttonIndex(event->button);
        if (index < 0) return EM_FALSE;
        const bool down = type == EMSCRIPTEN_EVENT_MOUSEDOWN;
        if (!down && !self.buttons[static_cast<std::size_t>(index)]) return EM_FALSE;
        if (down) {
            EM_ASM({ document.querySelector('#canvas').focus({preventScroll: true}); });
            self.enqueue({EventKind::Cursor, Key::Unknown, MouseButton::Left, Action::Press,
                          static_cast<double>(event->targetX), static_cast<double>(event->targetY)});
        }
        self.buttons[static_cast<std::size_t>(index)] = down;
        self.enqueue({EventKind::Button, Key::Unknown, static_cast<MouseButton>(index),
                      down ? Action::Press : Action::Release});
        return EM_TRUE;
    }
    static EM_BOOL wheelEvent(int, const EmscriptenWheelEvent* event, void* user) {
        auto& self = *static_cast<Impl*>(user);
        const double scale = event->deltaMode == 0 ? 0.01 : 1.0;
        self.enqueue({EventKind::Scroll, Key::Unknown, MouseButton::Left, Action::Press,
                      -event->deltaX * scale, -event->deltaY * scale});
        return EM_TRUE;
    }
    static EM_BOOL blurEvent(int, const EmscriptenFocusEvent*, void* user) {
        static_cast<Impl*>(user)->releaseInput();
        return EM_FALSE;
    }
    static EM_BOOL contextLost(int, const void*, void* user) {
        auto& self = *static_cast<Impl*>(user);
        self.lost = self.closeRequested = self.closePending = true;
        self.releaseInput();
        return EM_FALSE; // do not promise recovery of invalid GPU handles; W2 owns recreation
    }

    bool registerEvents() {
        const auto ok = [](EMSCRIPTEN_RESULT result) { return result == EMSCRIPTEN_RESULT_SUCCESS; };
        return ok(emscripten_set_keydown_callback(kCanvas, this, true, &keyEvent)) &&
               ok(emscripten_set_keyup_callback(kCanvas, this, true, &keyEvent)) &&
               ok(emscripten_set_mousedown_callback(kCanvas, this, true, &mouseEvent)) &&
               ok(emscripten_set_mousemove_callback(kCanvas, this, true, &mouseEvent)) &&
               ok(emscripten_set_mouseup_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, this, true, &mouseEvent)) &&
               ok(emscripten_set_wheel_callback(kCanvas, this, true, &wheelEvent)) &&
               ok(emscripten_set_blur_callback(kCanvas, this, true, &blurEvent)) &&
               ok(emscripten_set_blur_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, this, true, &blurEvent)) &&
               ok(emscripten_set_webglcontextlost_callback(kCanvas, this, true, &contextLost));
    }

    void release() {
        if (activeWindow == this) {
            emscripten_set_keydown_callback(kCanvas, nullptr, true, nullptr);
            emscripten_set_keyup_callback(kCanvas, nullptr, true, nullptr);
            emscripten_set_mousedown_callback(kCanvas, nullptr, true, nullptr);
            emscripten_set_mousemove_callback(kCanvas, nullptr, true, nullptr);
            emscripten_set_mouseup_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, true, nullptr);
            emscripten_set_wheel_callback(kCanvas, nullptr, true, nullptr);
            emscripten_set_blur_callback(kCanvas, nullptr, true, nullptr);
            emscripten_set_blur_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, nullptr, true, nullptr);
            emscripten_set_webglcontextlost_callback(kCanvas, nullptr, true, nullptr);
            activeWindow = nullptr;
        }
        if (context > 0) emscripten_webgl_destroy_context(context);
        context = 0;
        extent = {};
        pending.clear();
        keys.fill(false);
        buttons.fill(false);
        closeRequested = lost = closePending = false;
    }

    void synchronizeSize() {
        if (lost || context <= 0) return;
        double cssWidth = 0, cssHeight = 0;
        if (emscripten_get_element_css_size(kCanvas, &cssWidth, &cssHeight) != EMSCRIPTEN_RESULT_SUCCESS) return;
        auto next = web::detail::canvasExtent(cssWidth, cssHeight, emscripten_get_device_pixel_ratio(),
                                              maxWidth, maxHeight);
        if (next.framebufferWidth > 0 && next.framebufferHeight > 0) {
            int canvasWidth = 0, canvasHeight = 0;
            if (emscripten_get_canvas_element_size(kCanvas, &canvasWidth, &canvasHeight) != EMSCRIPTEN_RESULT_SUCCESS) return;
            if ((canvasWidth != next.framebufferWidth || canvasHeight != next.framebufferHeight) &&
                emscripten_set_canvas_element_size(kCanvas, next.framebufferWidth, next.framebufferHeight) != EMSCRIPTEN_RESULT_SUCCESS) return;
            if (emscripten_webgl_get_drawing_buffer_size(context, &next.framebufferWidth, &next.framebufferHeight) != EMSCRIPTEN_RESULT_SUCCESS) return;
        }
        const bool changed = next.width != extent.width || next.height != extent.height ||
                             next.framebufferWidth != extent.framebufferWidth ||
                             next.framebufferHeight != extent.framebufferHeight;
        extent = next;
        if (changed && resize) resize(extent.width, extent.height);
    }
};

Window::Window() : impl_(std::make_unique<Impl>()) {}
Window::~Window() = default;
Window::Window(Window&&) noexcept = default;
Window& Window::operator=(Window&&) noexcept = default;

bool Window::create(std::string_view title, int width, int height, const WindowHints& hints) {
    destroy();
    if (activeWindow || width <= 0 || height <= 0) return false;
    if (!impl_) impl_ = std::make_unique<Impl>();
    auto& self = *impl_;
    EmscriptenWebGLContextAttributes attributes;
    emscripten_webgl_init_context_attributes(&attributes);
    attributes.majorVersion = 2;
    attributes.minorVersion = 0;
    attributes.alpha = false;
    attributes.antialias = hints.samples > 0;
    attributes.preserveDrawingBuffer = false; // normal browser compositing
    self.context = emscripten_webgl_create_context(kCanvas, &attributes);
    if (self.context <= 0 ||
        emscripten_webgl_make_context_current(self.context) != EMSCRIPTEN_RESULT_SUCCESS ||
        !fuhgl::gl::init()) {
        self.release();
        return false;
    }
    activeWindow = &self;
    // The host controls CSS size. Initialize the backing dimensions, then
    // reconcile with the actual CSS rectangle and DPR on the first frame.
    GLint maxViewport[2] = {};
    GLint maxRenderbuffer = 0;
    glGetIntegerv(GL_MAX_VIEWPORT_DIMS, maxViewport);
    glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &maxRenderbuffer);
    self.maxWidth = std::min(maxViewport[0], maxRenderbuffer);
    self.maxHeight = std::min(maxViewport[1], maxRenderbuffer);
    if (self.maxWidth <= 0 || self.maxHeight <= 0 || !self.registerEvents()) {
        self.release();
        return false;
    }
    self.started = emscripten_get_now();
    obtained_ = {3, 0, ContextRequest::Profile::None}; // WebGL 2 / GLES 3.0 equivalent, not desktop GL
    fellBack_ = false;
    setTitle(title);
    self.synchronizeSize();
    return true;
}

void Window::destroy() {
    if (impl_) impl_->release();
    obtained_ = {};
    fellBack_ = false;
}
bool Window::isOpen() const { return impl_ && impl_->context > 0 && !impl_->lost; }
bool Window::shouldClose() const { return !isOpen() || impl_->closeRequested; }
void Window::setShouldClose(bool value) { if (impl_) impl_->closeRequested = value; }

void Window::pollEvents() {
    if (!impl_) return;
    auto& self = *impl_;
    self.synchronizeSize();
    auto events = std::move(self.pending);
    self.pending.clear();
    for (const auto& event : events) {
        switch (event.kind) {
        case EventKind::Key: if (self.key) self.key(event.key, event.action); break;
        case EventKind::Button: if (self.button) self.button(event.button, event.action); break;
        case EventKind::Cursor: if (self.cursor) self.cursor(event.x, event.y); break;
        case EventKind::Scroll: if (self.scroll) self.scroll(event.x, event.y); break;
        }
    }
    if (self.closePending) {
        self.closePending = false;
        if (self.close) self.close();
    }
}
void Window::swapBuffers() {} // browser presents after requestAnimationFrame returns
void Window::makeCurrent() {
    if (isOpen()) emscripten_webgl_make_context_current(impl_->context);
}
int Window::width() const { return impl_ ? impl_->extent.width : 0; }
int Window::height() const { return impl_ ? impl_->extent.height : 0; }
int Window::framebufferWidth() const { return impl_ ? impl_->extent.framebufferWidth : 0; }
int Window::framebufferHeight() const { return impl_ ? impl_->extent.framebufferHeight : 0; }
double Window::time() const { return isOpen() ? (emscripten_get_now() - impl_->started) / 1000.0 : 0; }
void Window::setTitle(std::string_view title) {
    const std::string copy(title);
    EM_ASM({ document.title = UTF8ToString($0); }, copy.c_str());
}
// Browsers only allow it from inside a click handler of the page.
bool Window::setFullscreen(bool) { return false; }
bool Window::fullscreen() const { return false; }
void Window::setResizeCallback(ResizeCallback cb) { if (impl_) impl_->resize = std::move(cb); }
void Window::setKeyCallback(KeyCallback cb) { if (impl_) impl_->key = std::move(cb); }
void Window::setMouseButtonCallback(MouseButtonCallback cb) { if (impl_) impl_->button = std::move(cb); }
bool Window::setPointerLocked(bool locked) { return !locked; }
bool Window::pointerLocked() const { return false; }
void Window::setRelativeCursorCallback(RelativeCursorCallback) {}
void Window::setCursorPosCallback(CursorPosCallback cb) { if (impl_) impl_->cursor = std::move(cb); }
void Window::setScrollCallback(ScrollCallback cb) { if (impl_) impl_->scroll = std::move(cb); }
void Window::setCloseCallback(CloseCallback cb) { if (impl_) impl_->close = std::move(cb); }
void Window::setCharCallback(CharCallback cb) { if (impl_) impl_->character = std::move(cb); } // W1b
void Window::setDropCallback(DropCallback cb) { if (impl_) impl_->drop = std::move(cb); } // W1b
bool Window::setClipboardText(std::string_view utf8) {
    if (!impl_) return false;
    impl_->clipboard = utf8;
    return true;
}
std::string Window::clipboardText() const { return impl_ ? impl_->clipboard : std::string{}; }
void Window::setCursorShape(CursorShape shape) {
    const char* css = "default";
    switch (shape) {
    case CursorShape::IBeam: css = "text"; break;
    case CursorShape::Hand: css = "pointer"; break;
    case CursorShape::Crosshair: css = "crosshair"; break;
    case CursorShape::ResizeHorizontal: css = "ew-resize"; break;
    case CursorShape::ResizeVertical: css = "ns-resize"; break;
    case CursorShape::ResizeAll: css = "move"; break;
    default: break;
    }
    EM_ASM({ const canvas = document.querySelector('#canvas'); if (canvas) canvas.style.cursor = UTF8ToString($0); }, css);
}

} // namespace fuhgl
