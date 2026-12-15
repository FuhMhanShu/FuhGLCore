# W1a – Browser window and real-time frames

[Deutsch](../../de/tutorials/web-w1a-window.md) · [Roadmap](../../ROADMAP.md)

The experimental Emscripten target `FuhGLCore::web_platform` implements the
existing `fuhgl::Window` API on the host's focusable `#canvas`. The host
controls CSS size; the backend calculates and clamps the actual framebuffer
size using device pixel ratio and GPU limits. Window dimensions and cursor
events are CSS pixels; use framebuffer dimensions for rendering.

`fuhgl::web::FrameLoop` schedules browser animation frames, supplies bounded
delta seconds and stops on false or destruction. Never run a blocking
native while-loop in browser code. Keep the Window and scheduler alive;
stop scheduling before destroying rendering resources.

```sh
# Emscripten SDK 4.0.10 activated, repository root
emcmake cmake -S . -B build-web-platform -DCMAKE_BUILD_TYPE=Release
cmake --build build-web-platform --target web_window
python3 -m http.server 8000 --bind 127.0.0.1 --directory build-web-platform/examples/web_window
```

Open http://127.0.0.1:8000/web_window.html. Resize the page, click the canvas,
hold Right, click outside to release focus, scroll and press Escape.
The animated blue tile and two green corners are real WebGL rendering; the
frame loop reads both corner pixels after resizing. CI runs a DPR=2 browser
test including keyboard, mouse, wheel, blur, stop and deliberate context loss.

W1a is intentionally a platform-only slice: the native loader/render wrappers
and App::run are not browser-ready yet. The sample uses GLES3 directly. Context
loss stops rendering and reports the need to reload; resource reconstruction,
pointer lock, multitouch, gamepad, Unicode/IME, asynchronous clipboard/files
and broader browser/device acceptance remain later work. Clipboard currently
uses local in-process text only; browser file drops are not implemented.
One canvas/context per page; native builds remain unchanged.

CI artifact `fuhgl-webgl2-spike` contains the real screenshot
`web-window-hidpi.png` after successfully running the test.

## Verified browser rendering

![CI screenshot at DPR 2: blue tile and two green framebuffer corners](../../images/web-window-hidpi.png)

Actual Chromium screenshot from the [W1a browser test](https://github.com/FuhMhanShu/FuhGLCore/actions/runs/49643712062): CSS size 500 × 281, framebuffer 1000 × 562. Both corner pixels were verified after resizing; input events were exercised before capturing the image.
