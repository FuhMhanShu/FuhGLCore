# W1b.1 – Browser input adapter

[Deutsch](../../de/tutorials/web-w1b-input.md) · [W1a](web-w1a-window.md) · [Roadmap](../../ROADMAP.md)

The experimental `FuhGLCore::web_platform` target now includes an optional
RAII `fuhgl::web::Input` adapter. It is intentionally separate from the
existing cross-platform Window API: native applications and their backends
remain unchanged. Use Window for keyboard/mouse/resize, Input for touch,
pointer lock and Standard Gamepad snapshots. The same focusable host canvas
(`#canvas`) is used for both.

```cpp
#include <fuhgl/window.hpp>
#include <fuhgl/web_input.hpp>
#include <fuhgl/web_frame_loop.hpp>

// Keep all three objects alive; stop input and the scheduler before
// destroying the window. Application callbacks run in the frame, not DOM events.
fuhgl::Window window;
fuhgl::web::Input input;
fuhgl::web::FrameLoop loop;

bool start() {
    if (!window.create("My web game", 640, 360) || !input.start()) {
        input.stop();
        window.destroy();
        return false;
    }
    if (loop.start([](double deltaSeconds) {
        window.pollEvents();
        if (window.shouldClose()) {
            input.stop();
            window.destroy();
            return false;
        }
        const auto& frame = input.poll();
        // Update the game with deltaSeconds and frame, then render.
        // frame.contacts, frame.touchEvents, frame.gamepads,
        // frame.relativeX/Y, frame.pointerLock
        window.swapBuffers();
        return true;
    })) return true;
    input.stop();
    window.destroy();
    return false;
}
```

- **Multi-touch:** up to ten active contacts with stable pointer IDs, CSS-pixel
  coordinates, pressure, and Begin/Move/End/Cancel events. Touch handling
  suppresses page gestures only on the canvas. Focus loss cancels contacts.
  If more than 128 transitions arrive between polls, the overflow flag is set;
  reconcile your gameplay state with the complete active-contact snapshot.
- **Pointer lock:** call `input.requestPointerLock()` synchronously from a
  trusted user gesture. A true return means the request was issued, not granted.
  Inspect the next frame's state; handle unavailable/rejected/pending without
  blocking. Escape or focus loss may release lock. Relative movements are
  accumulated until the next poll and cleared on unlocking.
- **Gamepad:** use the Standard Gamepad mapping at browser indices 0–15,
  with four axes in [-1,1] and 17 analog button values in [0,1]. Poll once
  per frame, apply dead zones/action mapping in gameplay, and compare states
  for button transitions. Unknown mappings are skipped. Unfocused,
  disconnected or blocked controllers are reported as disconnected.

## Run the demo

```sh
# Emscripten SDK 4.0.10 activated, repository root
emcmake cmake -S . -B build-web-platform -DCMAKE_BUILD_TYPE=Release
cmake --build build-web-platform --target web_input
python3 -m http.server 8000 --bind 127.0.0.1 --directory build-web-platform/examples/web_input
```

Open http://127.0.0.1:8000/web_input.html. Green marks represent held touches,
the blue mark follows the gamepad stick, and the amber mark follows relative
mouse motion. Click Lock pointer to request browser capture, Escape to release,
and Stop to remove input listeners and stop rendering.

CI builds the real WASM demo and exercises Chromium via browser-protocol
multi-touch, a controlled Gamepad API fixture (not a physical controller),
actual pointer lock when the browser grants it, injected relative DOM mouse
events (headless CDP mouse movement does not supply hardware deltas), simulated
lock/motion/denial, focus loss and teardown. Browser/device acceptance on
physical touchscreen/controller hardware and Safari/Firefox is still pending.
## Verified multi-touch visualization

![Actual Chromium screenshot: two active touch contacts and gamepad fixture](../../images/web-input-multitouch.png)

The screenshot comes from the successful touch/gamepad portion of the
[first W1b.1 CI run](https://github.com/FuhMhanShu/FuhGLCore/actions/runs/49647819899). Both touches and the controlled Standard Gamepad
fixture are visible; no physical controller or mouse acceptance is implied.
The initial headless relative-mouse assertion needed adjustment.

W1b.1 is not yet a full App integration: Unicode/IME, asynchronous browser
clipboard/files, non-blocking App lifecycle and wider device validation remain
follow-up work. W2 ports the common GL loader and render wrappers.
