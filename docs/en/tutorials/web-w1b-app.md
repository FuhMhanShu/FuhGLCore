# W1b.3 – One App API, browser-controlled frames

[Deutsch](../../de/tutorials/web-w1b-app.md) · [W1b.2](web-w1b-host.md) · [Roadmap](../../ROADMAP.md)

The experimental `FuhGLCore::web_platform` target now implements the existing
`fuhgl::App` API. Native App runs its blocking loop as before; in a browser,
`run()` returns after starting `requestAnimationFrame`. The App and its callback
dependencies must remain alive; do not move/destroy the App or replace its
callback registrations inside callbacks. Callbacks must return normally.

The new optional `onInit`, `onShutdown`, `requestStop` and `running` methods
are shared with desktop builds. `PlatformKind::Web` describes WebGL 2
(GLES 3.0-equivalent), not desktop OpenGL. Since W2a the browser window also
fills the shared GL loader ([W2a](web-w2a-gl.md)). Explicit native profiles are now honored unless explicit
window hints override them; the web profile always describes the real WebGL
context (only the MSAA hint affects W1 browser context creation).

```cpp
#include <GLES3/gl3.h> // Emscripten only; direct GLES until W2
#include <fuhgl/app.hpp>
#include <fuhgl/web_input.hpp>
#include <fuhgl/web_host.hpp>

static fuhgl::web::Input input;
static fuhgl::web::HostServices host;
static fuhgl::App app;

int main() {
    app.setTitle("My browser game").setSize(1280, 720)
       .setFixedDeltaTime(0) // use bounded real elapsed seconds
       .onInit([](fuhgl::Window&) {
           return input.start() && host.start();
       })
       .onUpdate([](float dt) {
           const auto& inputFrame = input.poll();
           const auto& text = host.pollText();
           // Process input and host results; update game state using dt.
           (void)inputFrame; (void)text; (void)dt;
       })
       .onRender([](fuhgl::Window& window, float) {
           glViewport(0, 0, window.framebufferWidth(), window.framebufferHeight());
           glClearColor(0.055f, 0.095f, 0.14f, 1);
           glClear(GL_COLOR_BUFFER_BIT);
       })
       .onShutdown([](fuhgl::Window& window, fuhgl::AppStopReason reason) {
           // Release GPU objects only if window.isOpen(); never issue GL
           // calls after context loss. Stop browser services in either case.
           input.stop(); host.stop();
           (void)window; (void)reason;
       });
    return app.run(); // browser owns scheduling from here
}
```

The example shows the optional browser input and text/file adapters; the App
itself does not require either. Host services require a labeled textarea
(`#fuhgl-text`); the canvas must remain focusable (`#canvas`).
Use `requestStop()` for orderly shutdown; requests during an app callback are
deferred until it returns, and a request during update prevents rendering
that frame. Outside browser callbacks a stop cancels pending frames immediately,
including in a backgrounded tab. Shutdown runs once, before browser window
destruction, with an explicit reason: requested, lost context, failed
initialization, or failed browser scheduling. If a window cannot be created,
there is no initialization or shutdown callback. Returning false from
`onInit` invokes shutdown for partial resource cleanup. Destruction itself
cancels the browser loop without calling user code (captured objects might be
gone); use explicit shutdown for application-owned cleanup. In native builds,
normal loop exit retains the Window as before, while failed initialization
releases it. `run()` returns 1 for an already active App.

Browser pacing checks input/window events on every animation tick, even when
`setMaxFps()` skips rendering. It never sleeps or catches up missed ticks.
A fixed delta is independent of refresh; real elapsed delta is accumulated
between updates and capped at 0.25 s. The cap is conservative and subject to
browser display/visibility scheduling, not a guaranteed frame rate.
After normal stop, a new run creates a fresh Window handle and reattaches
services. After context loss reload the page; GPU resource reconstruction is W2.
No full renderer/device compatibility is claimed.

## Run the demo

```sh
# Emscripten SDK 4.0.10 activated, repository root
emcmake cmake -S . -B build-web-platform -DCMAKE_BUILD_TYPE=Release
cmake --build build-web-platform --target web_app
python3 -m http.server 8000 --bind 127.0.0.1 --directory build-web-platform/examples/web_app
```

Open http://127.0.0.1:8000/web_app.html. Stop and start the same App with a
real-time or fixed-delta capped loop. The tile and green corners are actual
WebGL rendering. The demo attaches Input and HostServices during init and removes
them before window destruction. CI tests real WebGL context and lifecycle,
including restart, stop during callbacks, context loss and unsupported browser;
deterministic C++ tests additionally exercise scheduling failures and native
blocking semantics.

## Verified browser rendering

![Chromium WebGL App demo with active frame callbacks and attached input/host services](../../images/web-app-running.png)

Actual screenshot from the [successful browser CI run](https://github.com/FuhMhanShu/FuhGLCore/actions/runs/49738168888).
The C++ App has returned from main and is rendering WebGL frames with both
adapter services attached; DOM text entry remains responsive. The test
verified real pixel colors, repeated normal restart, stop inside update/render,
failed-init cleanup, teardown, deliberate context loss and an unsupported
WebGL device. Native unit tests separately cover blocking lifecycle;
deterministic rAF tests cover initial and subsequent scheduling failures.
No physical-device frame rate or cross-browser acceptance is implied.
