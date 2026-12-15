#include <fuhgl/web_input.hpp>
#include "web_input_detail.hpp"
#include <emscripten.h>

// DOM handlers call these narrow C ABI entry points; they never invoke game
// code. The receiver lives until all listeners have been synchronously removed.
using fuhgl::web::detail::InputState;
extern "C" {
EMSCRIPTEN_KEEPALIVE void fuhgl_web_input_touch(InputState* state, int phase, int id,
                                                double x, double y, double pressure) {
    if (phase >= 0 && phase <= 3)
        state->touch(static_cast<fuhgl::web::TouchPhase>(phase), id, x, y, pressure);
}
EMSCRIPTEN_KEEPALIVE void fuhgl_web_input_lock(InputState* state, int status) {
    if (status >= 0 && status <= 4) state->setLock(static_cast<fuhgl::web::PointerLockState>(status));
}
EMSCRIPTEN_KEEPALIVE void fuhgl_web_input_motion(InputState* state, double x, double y) {
    state->motion(x, y);
}
EMSCRIPTEN_KEEPALIVE void fuhgl_web_input_cancel(InputState* state) { state->cancel(); }
}

namespace {
// One session per WASM module/page; every handler is paired with cleanup.
// The JavaScript layer stays a thin browser API adapter; state and event
// buffering are implemented and unit-tested in C++.
EM_JS(int, attachInput, (InputState* state), {
    const canvas = document.querySelector('#canvas');
    if (!canvas || Module.fuhglInputSession) return 0;
    const session = { canvas, state, listeners: [], pointers: new Set(),
        touchAction: canvas.style.touchAction, lockGeneration: 0 };
    Module.fuhglInputSession = session;
    const active = () => Module.fuhglInputSession === session;
    const lock = status => { if (active()) Module._fuhgl_web_input_lock(state, status); };
    const on = (target, type, listener, options = false) => {
        target.addEventListener(type, listener, options);
        session.listeners.push([target, type, listener, options]);
    };
    const emit = (event, phase) => {
        const bounds = canvas.getBoundingClientRect();
        Module._fuhgl_web_input_touch(state, phase, event.pointerId,
            event.clientX - bounds.left, event.clientY - bounds.top, event.pressure);
    };
    const releasePointers = () => {
        for (const id of session.pointers) {
            try { if (canvas.hasPointerCapture(id)) canvas.releasePointerCapture(id); } catch (_) {}
        }
        session.pointers.clear();
    };
    const cancel = () => {
        Module._fuhgl_web_input_cancel(state);
        releasePointers();
        ++session.lockGeneration;
        if (document.pointerLockElement === canvas) document.exitPointerLock();
        lock(typeof canvas.requestPointerLock === 'function' ? 1 : 0);
    };
    session.releasePointers = releasePointers;
    canvas.style.touchAction = 'none';
    on(canvas, 'pointerdown', event => {
        if (event.pointerType !== 'touch') return;
        event.preventDefault();
        if (session.pointers.has(event.pointerId) || session.pointers.size >= 10) return;
        canvas.focus({preventScroll: true});
        session.pointers.add(event.pointerId);
        try { canvas.setPointerCapture(event.pointerId); } catch (_) {}
        emit(event, 0);
    }, {passive: false});
    on(canvas, 'pointermove', event => {
        if (!session.pointers.has(event.pointerId)) return;
        event.preventDefault();
        emit(event, 1);
    }, {passive: false});
    const end = (event, phase) => {
        if (!session.pointers.delete(event.pointerId)) return;
        emit(event, phase);
        try { if (canvas.hasPointerCapture(event.pointerId)) canvas.releasePointerCapture(event.pointerId); } catch (_) {}
    };
    // Window-level terminal events cover release outside the canvas even if
    // browser pointer capture was denied.
    on(window, 'pointerup', event => end(event, 2));
    on(window, 'pointercancel', event => end(event, 3));
    on(canvas, 'lostpointercapture', event => end(event, 3));
    on(document, 'mousemove', event => {
        if (document.pointerLockElement === canvas)
            Module._fuhgl_web_input_motion(state, event.movementX, event.movementY);
    });
    on(document, 'pointerlockchange', () => {
        if (document.pointerLockElement === canvas && document.activeElement !== canvas) {
            document.exitPointerLock();
            lock(1);
        } else lock(document.pointerLockElement === canvas ? 3 : 1);
    });
    on(document, 'pointerlockerror', () => lock(4));
    on(canvas, 'blur', cancel);
    on(window, 'blur', cancel);
    on(document, 'visibilitychange', () => { if (document.hidden) cancel(); });
    lock(typeof canvas.requestPointerLock === 'function' ? 1 : 0);
    return 1;
});

EM_JS(void, detachInput, (InputState* state), {
    const session = Module.fuhglInputSession;
    if (!session || session.state !== state) return;
    Module.fuhglInputSession = null;
    for (const [target, type, listener, options] of session.listeners)
        target.removeEventListener(type, listener, options);
    session.releasePointers();
    session.canvas.style.touchAction = session.touchAction;
    if (document.pointerLockElement === session.canvas) document.exitPointerLock();
});

EM_JS(int, requestLock, (InputState* state), {
    const session = Module.fuhglInputSession;
    if (!session || session.state !== state) return 0;
    const canvas = session.canvas;
    const report = status => {
        if (Module.fuhglInputSession === session) Module._fuhgl_web_input_lock(state, status);
    };
    if (typeof canvas.requestPointerLock !== 'function') { report(0); return 0; }
    if (document.pointerLockElement === canvas) { report(3); return 1; }
    const generation = ++session.lockGeneration;
    try {
        canvas.focus({preventScroll: true});
        report(2);
        // No await: the call itself must be inside the trusted user gesture.
        const result = canvas.requestPointerLock();
        if (result && typeof result.then === 'function') result.then(() => {
            if (Module.fuhglInputSession !== session && !Module.fuhglInputSession &&
                document.pointerLockElement === canvas) document.exitPointerLock();
        }, () => {
            if (session.lockGeneration === generation && document.pointerLockElement !== canvas) report(4);
        });
        return 1;
    } catch (_) {
        report(4);
        return 0;
    }
});

EM_JS(void, exitLock, (InputState* state), {
    const session = Module.fuhglInputSession;
    if (!session || session.state !== state) return;
    ++session.lockGeneration;
    if (document.pointerLockElement === session.canvas) document.exitPointerLock();
});

// Fixed-size wire format: 4 axes and 17 analog button values for each of
// the 16 slots. HEAPF64 stores double values with no C++ ABI layout assumptions.
EM_JS(int, sampleGamepads, (InputState* state, double* output, int slots, int stride), {
    const session = Module.fuhglInputSession;
    if (!session || session.state !== state || document.hidden ||
        document.activeElement !== session.canvas || !document.hasFocus() ||
        typeof navigator.getGamepads !== 'function') return 0;
    let mask = 0;
    try {
        for (const pad of navigator.getGamepads()) {
            if (!pad || !pad.connected || pad.mapping !== 'standard' ||
                !Number.isInteger(pad.index) || pad.index < 0 || pad.index >= slots ||
                pad.axes.length < 4 || pad.buttons.length < 17) continue;
            const offset = (output >> 3) + pad.index * stride;
            for (let i = 0; i < 4; ++i) HEAPF64[offset+i] = pad.axes[i];
            for (let i = 0; i < 17; ++i) HEAPF64[offset+4+i] = pad.buttons[i].value;
            mask |= 1 << pad.index;
        }
    } catch (_) { return 0; } // blocked API or privacy permissions
    return mask;
});
} // namespace

namespace fuhgl::web {
struct Input::Impl {
    detail::InputState state;
    InputFrame frame;
    bool active = false;
};
Input::Input() : impl_(std::make_unique<Impl>()) {}
Input::~Input() { stop(); }
bool Input::start() {
    if (impl_->active) return false;
    impl_->state = {};
    impl_->frame = {};
    impl_->active = attachInput(&impl_->state) != 0;
    return impl_->active;
}
void Input::stop() {
    if (impl_->active) detachInput(&impl_->state);
    impl_->active = false;
    impl_->state = {};
    impl_->frame = {};
}
bool Input::isActive() const { return impl_->active; }
const InputFrame& Input::poll() {
    if (!impl_->active) return impl_->frame;
    impl_->state.consume(impl_->frame);
    constexpr int stride = 4 + 17;
    std::array<double, InputFrame::gamepadSlots * stride> values{};
    const unsigned connectedMask = static_cast<unsigned>(sampleGamepads(
        &impl_->state, values.data(), static_cast<int>(InputFrame::gamepadSlots), stride));
    for (std::size_t i = 0; i < InputFrame::gamepadSlots; ++i)
        impl_->frame.gamepads[i] = detail::gamepadFromSample(
            (connectedMask & (1u << i)) != 0, values.data() + i * stride);
    return impl_->frame;
}
bool Input::requestPointerLock() { return impl_->active && requestLock(&impl_->state) != 0; }
void Input::exitPointerLock() { if (impl_->active) exitLock(&impl_->state); }
} // namespace fuhgl::web
