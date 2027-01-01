// macOS Cocoa backend for fuhgl::Window (Objective-C++).
// Uses only system frameworks (Cocoa, OpenGL); GL functions are loaded at
// runtime via fuhgl::gl::init().

#include "fuhgl/window.hpp"
#include "fuhgl/gl/loader.hpp"

#include "text_util.hpp"

#import <Cocoa/Cocoa.h>
#import <ApplicationServices/ApplicationServices.h>

#include <chrono>
#include <cmath>
#include <functional>
#include <string>
#include <vector>

// F53: the GL view is the drag destination for files (delivers through Window::Impl::onDrop,
// which outlives the view: the Impl is heap-allocated and owns the window).
@interface FuhglGLView : NSOpenGLView {
    fuhgl::Window::DropCallback* _dropCb;
}
- (void)setDropCallbackPtr:(fuhgl::Window::DropCallback*)cb;
@end

@implementation FuhglGLView
- (void)setDropCallbackPtr:(fuhgl::Window::DropCallback*)cb {
    _dropCb = cb;
}
- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)sender {
    (void)sender;
    return (_dropCb && *_dropCb) ? NSDragOperationCopy : NSDragOperationNone;
}
- (BOOL)performDragOperation:(id<NSDraggingInfo>)sender {
    if (!_dropCb || !*_dropCb) return NO;
    NSArray* urls = [[sender draggingPasteboard] readObjectsForClasses:@[ [NSURL class] ]
                                                               options:@{NSPasteboardURLReadingFileURLsOnlyKey : @YES}];
    std::vector<std::string> paths;
    for (NSURL* u in urls) {
        const char* p = [[u path] UTF8String];
        if (p && *p) paths.emplace_back(p);
    }
    if (paths.empty()) return NO;
    (*_dropCb)(paths);
    return YES;
}
@end

namespace fuhgl {
namespace {

Key mapKeyCode(unsigned short keyCode) {
    switch (keyCode) {
        case 0x35: return Key::Escape;   // kVK_Escape
        case 0x31: return Key::Space;    // kVK_Space
        case 0x7B: return Key::Left;     // kVK_LeftArrow
        case 0x7E: return Key::Up;       // kVK_UpArrow
        case 0x7D: return Key::Right;    // kVK_RightArrow
        case 0x7C: return Key::Down;     // kVK_DownArrow
        case 0x38: return Key::LeftShift;
        case 0x3C: return Key::RightShift;
        case 0x3B: return Key::LeftControl;
        case 0x3E: return Key::RightControl;
        case 0x24: case 0x4C: return Key::Enter;     // kVK_Return / kVK_ANSI_KeypadEnter
        case 0x33: return Key::Backspace;            // kVK_Delete
        case 0x30: return Key::Tab;
        case 0x75: return Key::Delete;               // kVK_ForwardDelete
        case 0x72: return Key::Insert;               // kVK_Help
        case 0x73: return Key::Home;
        case 0x77: return Key::End;
        case 0x74: return Key::PageUp;
        case 0x79: return Key::PageDown;
        case 0x3A: return Key::LeftAlt;              // kVK_Option
        case 0x3D: return Key::RightAlt;
        case 0x7A: return Key::F1;  case 0x78: return Key::F2;  case 0x63: return Key::F3;  case 0x76: return Key::F4;
        case 0x60: return Key::F5;  case 0x61: return Key::F6;  case 0x62: return Key::F7;  case 0x64: return Key::F8;
        case 0x65: return Key::F9;  case 0x6D: return Key::F10; case 0x67: return Key::F11; case 0x6F: return Key::F12;
        case 0x00: return Key::A; case 0x0B: return Key::B; case 0x08: return Key::C;
        case 0x02: return Key::D; case 0x0E: return Key::E; case 0x03: return Key::F;
        case 0x05: return Key::G; case 0x04: return Key::H; case 0x22: return Key::I;
        case 0x26: return Key::J; case 0x28: return Key::K; case 0x25: return Key::L;
        case 0x2E: return Key::M; case 0x2D: return Key::N; case 0x1F: return Key::O;
        case 0x23: return Key::P; case 0x0C: return Key::Q; case 0x0F: return Key::R;
        case 0x01: return Key::S; case 0x11: return Key::T; case 0x20: return Key::U;
        case 0x09: return Key::V; case 0x0D: return Key::W; case 0x07: return Key::X;
        case 0x10: return Key::Y; case 0x06: return Key::Z;
        case 0x1D: return Key::Digit0; case 0x12: return Key::Digit1; case 0x13: return Key::Digit2;
        case 0x14: return Key::Digit3; case 0x15: return Key::Digit4; case 0x17: return Key::Digit5;
        case 0x16: return Key::Digit6; case 0x18: return Key::Digit7; case 0x19: return Key::Digit8;
        case 0x1A: return Key::Digit9;
        default: return Key::Unknown;
    }
}

} // namespace

struct Window::Impl {
    NSWindow* window = nil;
    NSOpenGLContext* context = nil;
    id closeObserver = nil;
    id resignKeyObserver = nil;
    int width = 0, height = 0;
    int fbWidth = 0, fbHeight = 0;
    bool open = false;
    bool closeRequested = false;
    std::chrono::steady_clock::time_point startTime;

    ResizeCallback onResize;
    KeyCallback onKey;
    MouseButtonCallback onMouseButton;
    CursorPosCallback onCursorPos;
    RelativeCursorCallback onRelativeCursor;
    bool pointerLocked = false;
    ScrollCallback onScroll;
    CloseCallback onClose;
    CharCallback onChar;
    DropCallback onDrop;
    NSCursor* cursor = nil; // F52: re-applied on mouse moves (AppKit resets it otherwise)

    void releasePointer() {
        if (!pointerLocked) return;
        pointerLocked = false;
        CGAssociateMouseAndMouseCursorPosition(true);
        [NSCursor unhide];
        [(cursor ? cursor : [NSCursor arrowCursor]) set];
    }

    // Cocoa measures the view in points, whereas OpenGL's drawable is in
    // backing pixels. Refresh both even on a backing-scale-only change.
    // Publish the dimensions only after the actual rendering context has
    // updated its drawable; clients may render directly from the callback.
    void synchronizeDrawable(bool initial = false) {
        NSView* view = window.contentView;
        if (!view || !context) return;
        const NSRect bounds = view.bounds;
        const NSRect backing = [view convertRectToBacking:bounds];
        const int nextWidth = int(std::lround(bounds.size.width));
        const int nextHeight = int(std::lround(bounds.size.height));
        const int nextFbWidth = window.miniaturized ? 0 : int(std::lround(backing.size.width));
        const int nextFbHeight = window.miniaturized ? 0 : int(std::lround(backing.size.height));
        if (!initial && nextWidth == width && nextHeight == height &&
            nextFbWidth == fbWidth && nextFbHeight == fbHeight) return;
        [context update];
        width = nextWidth;
        height = nextHeight;
        fbWidth = nextFbWidth;
        fbHeight = nextFbHeight;
        if (!initial && onResize) onResize(width, height);
    }
};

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
    @autoreleasepool {
        NSApplication* app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyRegular];
        [app finishLaunching];

        NSOpenGLPixelFormatAttribute attrs[] = {
            NSOpenGLPFAOpenGLProfile, hints.glMajor >= 4 ? NSOpenGLProfileVersion4_1Core
                                                          : NSOpenGLProfileVersion3_2Core,
            NSOpenGLPFADoubleBuffer,
            NSOpenGLPFAColorSize, 24,
            NSOpenGLPFADepthSize, 24,
            NSOpenGLPFAStencilSize, 8,
            NSOpenGLPFASampleBuffers, hints.samples > 0 ? (NSOpenGLPixelFormatAttribute)1 : (NSOpenGLPixelFormatAttribute)0,
            NSOpenGLPFASamples, hints.samples > 0 ? (NSOpenGLPixelFormatAttribute)hints.samples : (NSOpenGLPixelFormatAttribute)0,
            NSOpenGLPFANoRecovery,
            0,
        };
        NSOpenGLPixelFormat* format = [[NSOpenGLPixelFormat alloc] initWithAttributes:attrs];
        if (!format) return false;
        impl_->context = [[NSOpenGLContext alloc] initWithFormat:format shareContext:nil];
        if (!impl_->context) return false;

        NSRect frame = NSMakeRect(0, 0, width, height);
        NSWindowStyleMask style = NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable;
        if (hints.resizable) style |= NSWindowStyleMaskResizable;
        std::string t(title);
        impl_->window = [[NSWindow alloc] initWithContentRect:frame styleMask:style
                                                    backing:NSBackingStoreBuffered defer:NO];
        if (!impl_->window) return false;
        // ARC/PIMPL owns this window until destroy(). AppKit must not release
        // it independently when the user clicks the red close button.
        [impl_->window setReleasedWhenClosed:NO];
        if (hints.resizable) [impl_->window setCollectionBehavior:NSWindowCollectionBehaviorFullScreenPrimary];
        [impl_->window setTitle:[NSString stringWithUTF8String:t.c_str()]];
        [impl_->window setAcceptsMouseMovedEvents:YES];
        FuhglGLView* glView = [[FuhglGLView alloc] initWithFrame:frame pixelFormat:format];
        // NSOpenGLView must manage the very same context we render into.
        // Opt into a pixel-sized Retina surface before attaching the context.
        [glView setWantsBestResolutionOpenGLSurface:YES];
        [glView setAutoresizingMask:NSViewWidthSizable | NSViewHeightSizable];
        [glView setOpenGLContext:impl_->context];
        [glView setDropCallbackPtr:&impl_->onDrop];
        [glView registerForDraggedTypes:@[ NSPasteboardTypeFileURL ]]; // F53
        [impl_->window setContentView:glView];
        [impl_->context setView:glView];
        [impl_->context makeCurrentContext];

        GLint swap = hints.vsync ? 1 : 0;
        [impl_->context setValues:&swap forParameter:NSOpenGLCPSwapInterval];

        // Raw pointer capture is safe: destroy() removes the observer before the window dies.
        Window::Impl* implPtr = impl_.get();
        impl_->closeObserver = [[NSNotificationCenter defaultCenter]
            addObserverForName:NSWindowWillCloseNotification object:impl_->window queue:nil
            usingBlock:^(NSNotification*) {
                implPtr->releasePointer();
                implPtr->closeRequested = true;
                if (implPtr->onClose) implPtr->onClose();
            }];

        impl_->resignKeyObserver = [[NSNotificationCenter defaultCenter]
            addObserverForName:NSWindowDidResignKeyNotification object:impl_->window queue:nil
            usingBlock:^(NSNotification*) { implPtr->releasePointer(); }];

        [impl_->window makeKeyAndOrderFront:nil];
        [app activateIgnoringOtherApps:YES];

        impl_->synchronizeDrawable(true);
        impl_->open = true;
        impl_->closeRequested = false;
        impl_->startTime = std::chrono::steady_clock::now();

        gl::init();
        return true;
    }
}

void Window::destroy() {
    if (!impl_) return;
    impl_->releasePointer();
    if (impl_->resignKeyObserver) {
        [[NSNotificationCenter defaultCenter] removeObserver:impl_->resignKeyObserver];
        impl_->resignKeyObserver = nil;
    }
    if (impl_->closeObserver) {
        [[NSNotificationCenter defaultCenter] removeObserver:impl_->closeObserver];
        impl_->closeObserver = nil;
    }
    @autoreleasepool {
        if (impl_->context) {
            if ([NSOpenGLContext currentContext] == impl_->context)
                [NSOpenGLContext clearCurrentContext];
            // Break the view/context association before releasing the window.
            // NSOpenGLView also owns the context assigned during create().
            NSView* view = impl_->window.contentView;
            if ([view isKindOfClass:[NSOpenGLView class]])
                [(NSOpenGLView*)view clearGLContext];
            [impl_->context clearDrawable];
            impl_->context = nil; // ARC releases
        }
        if (impl_->window) {
            // The close observer was removed above, so explicit destruction
            // cannot reenter the application's user-close callback.
            if ([impl_->window isVisible] || [impl_->window isMiniaturized])
                [impl_->window close];
            impl_->window = nil; // ARC releases
        }
    }
    impl_->open = false;
}

bool Window::isOpen() const { return impl_->open; }
bool Window::shouldClose() const { return impl_->closeRequested; }
void Window::setShouldClose(bool value) { if (value) setPointerLocked(false); impl_->closeRequested = value; }

void Window::pollEvents() {
    if (!impl_->window) return;
    @autoreleasepool {
        if (![impl_->window isKeyWindow] || ![NSApp isActive]) impl_->releasePointer();
        impl_->synchronizeDrawable();
        NSEvent* ev = nil;
        while ((ev = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:nil
                                            inMode:NSDefaultRunLoopMode dequeue:YES]) != nil) {
            switch (ev.type) {
                case NSEventTypeKeyDown:
                case NSEventTypeKeyUp: {
                    const Key key = mapKeyCode(ev.keyCode);
                    if (key != Key::Unknown && impl_->onKey) {
                        Action a = ev.type == NSEventTypeKeyUp ? Action::Release
                                   : ev.isARepeat ? Action::Repeat : Action::Press;
                        impl_->onKey(key, a);
                    }
                    if (ev.type == NSEventTypeKeyDown && impl_->onChar &&
                        !(ev.modifierFlags & (NSEventModifierFlagCommand | NSEventModifierFlagControl))) {
                        NSString* chars = ev.characters; // layout / Option / dead-key composed text
                        for (NSUInteger i = 0; i < chars.length; ++i) {
                            char32_t cp = [chars characterAtIndex:i];
                            if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < chars.length) {
                                const char32_t lo = [chars characterAtIndex:i + 1];
                                if (lo >= 0xDC00 && lo <= 0xDFFF) { cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00); ++i; }
                            }
                            // skip controls, lone surrogates and AppKit's function-key range (arrows etc.)
                            if (cp >= 0x20 && cp != 0x7F && !(cp >= 0x80 && cp < 0xA0) && !(cp >= 0xD800 && cp <= 0xDFFF) &&
                                !(cp >= 0xF700 && cp <= 0xF8FF))
                                impl_->onChar(cp);
                        }
                    }
                    break;
                }
                case NSEventTypeFlagsChanged: {
                    // modifier keys arrive as flag changes, not key down/up
                    const Key key = mapKeyCode(ev.keyCode);
                    if (key != Key::Unknown && impl_->onKey) {
                        NSEventModifierFlags f = ev.modifierFlags;
                        bool down = false;
                        if (key == Key::LeftShift || key == Key::RightShift) down = (f & NSEventModifierFlagShift) != 0;
                        else if (key == Key::LeftControl || key == Key::RightControl) down = (f & NSEventModifierFlagControl) != 0;
                        else if (key == Key::LeftAlt || key == Key::RightAlt) down = (f & NSEventModifierFlagOption) != 0;
                        impl_->onKey(key, down ? Action::Press : Action::Release);
                    }
                    break;
                }
                case NSEventTypeLeftMouseDown: case NSEventTypeLeftMouseUp:
                case NSEventTypeRightMouseDown: case NSEventTypeRightMouseUp:
                case NSEventTypeOtherMouseDown: case NSEventTypeOtherMouseUp: {
                    if (impl_->onMouseButton) {
                        MouseButton b = ev.type == NSEventTypeLeftMouseDown || ev.type == NSEventTypeLeftMouseUp
                                            ? MouseButton::Left
                                            : ev.type == NSEventTypeRightMouseDown || ev.type == NSEventTypeRightMouseUp
                                                  ? MouseButton::Right : MouseButton::Middle;
                        const bool press = ev.type == NSEventTypeLeftMouseDown || ev.type == NSEventTypeRightMouseDown ||
                                           ev.type == NSEventTypeOtherMouseDown;
                        impl_->onMouseButton(b, press ? Action::Press : Action::Release);
                    }
                    break;
                }
                // While a button is held AppKit reports motion as "dragged", never as "moved".
                case NSEventTypeLeftMouseDragged: case NSEventTypeRightMouseDragged: case NSEventTypeOtherMouseDragged:
                case NSEventTypeMouseMoved: {
                    if (pointerLocked()) {
                        if (impl_->onRelativeCursor && (ev.deltaX || ev.deltaY))
                            impl_->onRelativeCursor(ev.deltaX, ev.deltaY);
                        break;
                    }
                    if (impl_->cursor) [impl_->cursor set];
                    if (impl_->onCursorPos) {
                        NSPoint p = [ev locationInWindow];
                        impl_->onCursorPos(p.x, impl_->height - p.y);
                    }
                    break;
                }
                case NSEventTypeScrollWheel:
                    if (impl_->onScroll) impl_->onScroll(ev.deltaX, ev.deltaY);
                    break;
                default:
                    break;
            }
            // AppKit applies resize/backing changes while dispatching events.
            // Keys are delivered above. Passed on, Esc would leave fullscreen (AppKit's cancelOperation:) and others
            // would beep. Shortcuts with Command still belong to the system and the menu bar.
            if (ev.type != NSEventTypeKeyDown || (ev.modifierFlags & NSEventModifierFlagCommand)) [NSApp sendEvent:ev];
            impl_->synchronizeDrawable();
        }
        // A resize or screen change can also arrive without a queued NSEvent.
        impl_->synchronizeDrawable();
    }
}

void Window::swapBuffers() {
    if (impl_->context) [impl_->context flushBuffer];
}

void Window::makeCurrent() {
    if (impl_->context) [impl_->context makeCurrentContext];
}

int Window::width() const { return impl_->width; }
int Window::height() const { return impl_->height; }
int Window::framebufferWidth() const { return impl_->fbWidth; }
int Window::framebufferHeight() const { return impl_->fbHeight; }

double Window::time() const {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - impl_->startTime).count();
}

void Window::setTitle(std::string_view title) {
    if (!impl_->window) return;
    std::string t(title);
    [impl_->window setTitle:[NSString stringWithUTF8String:t.c_str()]];
}

bool Window::fullscreen() const {
    return impl_->window && ([impl_->window styleMask] & NSWindowStyleMaskFullScreen) != 0;
}

bool Window::setFullscreen(bool on) {
    if (!impl_->window || !([impl_->window collectionBehavior] & NSWindowCollectionBehaviorFullScreenPrimary)) return false;
    // AppKit animates into a space of its own; synchronizeDrawable() reports the size as it changes.
    if (on != fullscreen()) [impl_->window toggleFullScreen:nil];
    return true;
}

void Window::setCharCallback(CharCallback cb) { impl_->onChar = std::move(cb); }
void Window::setDropCallback(DropCallback cb) { impl_->onDrop = std::move(cb); }

bool Window::setClipboardText(std::string_view utf8) {
    @autoreleasepool {
        std::string t(utf8);
        NSString* str = [NSString stringWithUTF8String:t.c_str()];
        if (!str) return false;
        NSPasteboard* pb = [NSPasteboard generalPasteboard];
        [pb clearContents];
        return [pb setString:str forType:NSPasteboardTypeString] == YES;
    }
}

std::string Window::clipboardText() const {
    @autoreleasepool {
        NSString* str = [[NSPasteboard generalPasteboard] stringForType:NSPasteboardTypeString];
        return str ? std::string([str UTF8String]) : std::string();
    }
}

bool Window::pointerLocked() const { return impl_ && impl_->pointerLocked; }

bool Window::setPointerLocked(bool locked) {
    if (!impl_) return !locked;
    auto& p = *impl_;
    if (locked == p.pointerLocked) return true;
    if (!locked) { p.releasePointer(); return true; }
    if (!p.open || p.closeRequested || ![p.window isKeyWindow] || ![NSApp isActive]) return false;
    if (CGAssociateMouseAndMouseCursorPosition(false) != kCGErrorSuccess) return false;
    [NSCursor hide];
    p.pointerLocked = true;
    return true;
}

void Window::setRelativeCursorCallback(RelativeCursorCallback cb) {
    if (impl_) impl_->onRelativeCursor = std::move(cb);
}

void Window::setCursorShape(CursorShape shape) {
    switch (shape) {
        case CursorShape::IBeam: impl_->cursor = [NSCursor IBeamCursor]; break;
        case CursorShape::Hand: impl_->cursor = [NSCursor pointingHandCursor]; break;
        case CursorShape::Crosshair: impl_->cursor = [NSCursor crosshairCursor]; break;
        case CursorShape::ResizeHorizontal: impl_->cursor = [NSCursor resizeLeftRightCursor]; break;
        case CursorShape::ResizeVertical: impl_->cursor = [NSCursor resizeUpDownCursor]; break;
        case CursorShape::ResizeAll: impl_->cursor = [NSCursor openHandCursor]; break;
        default: impl_->cursor = [NSCursor arrowCursor]; break;
    }
    if (!pointerLocked()) [impl_->cursor set];
}

void Window::setResizeCallback(ResizeCallback cb) { impl_->onResize = std::move(cb); }
void Window::setKeyCallback(KeyCallback cb) { impl_->onKey = std::move(cb); }
void Window::setMouseButtonCallback(MouseButtonCallback cb) { impl_->onMouseButton = std::move(cb); }
void Window::setCursorPosCallback(CursorPosCallback cb) { impl_->onCursorPos = std::move(cb); }
void Window::setScrollCallback(ScrollCallback cb) { impl_->onScroll = std::move(cb); }
void Window::setCloseCallback(CloseCallback cb) { impl_->onClose = std::move(cb); }

} // namespace fuhgl
