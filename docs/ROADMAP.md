# FuhGLCore — Web platform roadmap

Status: planned (2026-12-15). This is an additive platform track; existing [requirements](REQUIREMENTS.md),
native OpenGL backends, Raspberry Pi support and their test gates remain in force.
W0 implementation: [experimental triangle and tests](en/tutorials/web-w0-spike.md) ([Deutsch](de/tutorials/web-w0-spike.md)).
The W0 WASM build and real Chromium pixel/unsupported-context smoke passed in the [browser CI run](https://github.com/FuhMhanShu/FuhGLCore/actions/runs/49606315818); the native CI gate must also remain green.
No device performance result or browser SDK support is claimed.

W1a implementation: [browser Window and requestAnimationFrame scheduler](en/tutorials/web-w1a-window.md) ([Deutsch](de/tutorials/web-w1a-window.md)).
The [W1a browser CI run](https://github.com/FuhMhanShu/FuhGLCore/actions/runs/49643712062) verified HiDPI resize, input, stop and context loss; the tutorials include the actual Chromium screenshot. W1a was merged after the native and WebGL CI gates passed.
W1b.1 implementation: [browser input adapter](en/tutorials/web-w1b-input.md)
([Deutsch](de/tutorials/web-w1b-input.md)): multi-touch, pointer lock and Standard Gamepad
snapshots; merged after [browser CI](https://github.com/FuhMhanShu/FuhGLCore/actions/runs/49648472362)
and native CI passed. Physical input hardware and wider device acceptance remain open.
W1b.2 implementation: [browser host services](en/tutorials/web-w1b-host.md)
([Deutsch](de/tutorials/web-w1b-host.md)): UTF-8/IME-aware text snapshots and
asynchronous clipboard, file import and download. The [browser CI run](https://github.com/FuhMhanShu/FuhGLCore/actions/runs/49653600706)
verified real clipboard, exact file round-trips, size/permission/cancellation and stale result handling;
tutorials include the actual Chromium screenshot; W1b.2 merged after native CI passed.
W1b.3 implementation: [non-blocking App lifecycle](en/tutorials/web-w1b-app.md)
([Deutsch](de/tutorials/web-w1b-app.md)). Common App initialization/update/render/shutdown
callbacks, non-blocking browser pacing, deterministic teardown and restart.
The [browser CI run](https://github.com/FuhMhanShu/FuhGLCore/actions/runs/49738168888) passed real rendering, lifecycle/restart, context
loss and W0/W1 regressions; tutorials include the actual Chromium screenshot.
W1 implementation is complete on the experimental target once native CI passes;
real hardware and broader browser acceptance remain separate.
The common loader/render portability remains W2.
W2a implementation: [GL module in the browser](en/tutorials/web-w2a-gl.md)
([Deutsch](de/tutorials/web-w2a-gl.md)). Loader via Emscripten, API family detection
(`gl::api()`: desktop GL / GLES / WebGL), capability rules per family with documented
fallbacks, GLSL ES 3.00 variant (`300es`, also forced over the whole native GL suite in CI),
and a browser-lit instanced scene with pixel checks and a float-render-target probe
(`examples/web_gl`, `tests/web/gl-smoke.mjs`).
W2b implementation: [render module in the browser](en/tutorials/web-w2b-forward.md)
([Deutsch](de/tutorials/web-w2b-forward.md)). The web library contains the render module;
effect gating is API-family aware (WebGL 2 / GLES 3.0 count as GL 3.3 for shader effects, HDR
effects need float colour targets, GPU culling stays off on ES); shadow textures use NEAREST on
GLES/WebGL. `examples/web_forward` runs the checks of `gl_smoke_forward` (lit floor, shadow blob, fog)
through ForwardRenderer in Chromium (`tests/web/forward-smoke.mjs`).
W2c implementation: [deferred renderer in the browser](en/tutorials/web-w2c-deferred.md)
([Deutsch](de/tutorials/web-w2c-deferred.md)). `examples/web_deferred` runs the checks of
`gl_smoke_deferred_fx` (G-buffer lighting, sky, SSAO, bloom, god rays, parallax, point-light shadow)
and `gl_smoke_csm` (near/far cascades) in Chromium; any WebGL console error fails the test.
Fixed on the way: G-buffer draws formed a framebuffer/texture feedback loop that WebGL rejects, and
point-light cube shadows never darkened anything (non-linear depth compared with a linear distance).
W2d implementation: [IBL, TAA, DoF and volumetric fog in the browser](en/tutorials/web-w2d-effects.md)
([Deutsch](de/tutorials/web-w2d-effects.md)). `examples/web_effects` runs the checks of `gl_smoke_pbr`,
`gl_smoke_taa`, `gl_smoke_dof` and `gl_smoke_volfog` in Chromium with native values. The IBL bake reads
its source cubemap through a framebuffer on GLES/WebGL (`Texture` remembers its level-0 shape), the
forward pipeline releases texture units after binding its target (feedback loop). Indirect GL calls
through the loader table cost the same as direct calls (38 vs 37 ns in Chromium): no change needed.
W2 is complete.
W3a implementation: [web SDK](en/tutorials/web-w3-sdk.md) ([Deutsch](de/tutorials/web-w3-sdk.md)).
An Emscripten build installs as the `FuhGLCore` CMake package (`FuhGLCore::web_platform`,
`FuhGLCore::fuhglcore`, `fuhgl_add_web_executable()`, default page); native and web packages reject
each other's consumers. `tests/package` is built in CI against the installed native package (Linux,
Windows, macOS), the installed web SDK and a source checkout, and checked in Chromium. The guide
documents browser/device limits; `tests/web/measure.mjs` records download size, startup and frame
time of the reference scenes.
W3b implementation (in FuhGlGraphics): `examples/web_demo` renders the G3 demo scene (deferred, TAA,
IBL, CSM) in Chromium on the web SDK, pinned to a tested Core revision
(`FUHGLGRAPHICS_FUHGLCORE_WEB_GIT_TAG`); move the pin to the merge commit once the web SDK is on
`main`. `FUHGL_GL_API_FAMILY_W2A` in `loader.hpp` lets consumers detect `gl::Api`. W3 is complete.

## Priority and dependencies

Start the small WebGL 2 feasibility spike now, independently of the active native editor,
physics and content work in downstream projects. FuhGLCore owns the browser platform and
graphics abstractions; [FuhGlGraphics](https://github.com/FuhMhanShu/FuhGlGraphics)
owns graphics effects, generators and its editor; [FuhGameEngine](https://github.com/FuhMhanShu/FuhGameEngine)
owns game logic, the game editor and player. Dependencies remain one-way.
The initial browser target uses C++17 and Emscripten/WebAssembly; do not rewrite the
engine in JavaScript. Keep the existing native API compatible.

| Stage | Planned work | Exit gate |
| --- | --- | --- |
| W0 | Pinned Emscripten/CMake toolchain; experimental CI target; GLES/WebGL capability inventory; triangle prototype | Reproducible browser build, verified rendered pixels, useful failure message without WebGL 2, native CI remains green |
| W1 | Canvas window/context and input adapter; browser-controlled non-blocking frame callbacks; resize, device-pixel ratio, focus, pointer lock, keyboard/mouse/touch/gamepad; context loss and cleanup | Browser tests for frame progression, resize/HiDPI, input and context recovery/failure; no clipped viewport; native lifecycle unchanged |
| W2 | WebGL 2 / GLSL ES 300 shader variant; loader and capability checks by API family; buffers/textures/FBOs, forward lighting, instancing, shadow and readback fallbacks | Browser-lit scene, screenshot and pixel tests; shader and capability unit tests, including absent compute/SSBO/float-render-target features; no mandatory unsupported desktop GL calls |
| W3 | Publish usable browser SDK target; support downstream WebGL scene/editor integration and document browser/device limits | FuhGlGraphics sample consumes the pinned Core revision; browser smoke tests and native package-consumer checks |
| W4 (after W2/W3) | Evaluate an optional WebGPU backend and WGSL, using shared resource/render-pass abstractions; choose a concrete C/C++ API/toolchain via an ADR | Render the same reference scene on WebGL and WebGPU; compute/indirect-draw proof where supported; measured feature matrix; graceful fallback to WebGL 2 |

WebGL 2 is based on GLES 3.0, **not** GLES 3.1 or desktop GL 3.3: do not advertise
compute shaders, SSBOs, arbitrary GL entry points or unverified extensions based solely on a
version number. Query draw-buffer limits and float color formats. Start single-threaded
and keep the main thread responsive; worker/pthread variants require explicit testing
and, for shared memory, the required cross-origin isolation headers.
Use adapters for platform services and backend selection based on measured capabilities.
Do not attempt to map every OpenGL function one-to-one onto WebGPU; share higher-level
resource/pass contracts as needed and keep the existing OpenGL path intact.
No mandatory WebGPU dependency, native GUI toolkit or new renderer inside the platform layer.

Each stage lands as small reviewable PRs with unit tests, real-browser smoke tests in
CI where applicable, documentation in English and German and genuine screenshots for
visible features. Start with Chromium CI; validate Firefox, Safari and target ARM/touch
devices before claiming support. Record frame time, memory and download size on reference
scenes; do not promise FPS or feature parity before measurement.

References: [Emscripten OpenGL support](https://emscripten.org/docs/porting/multimedia_and_graphics/OpenGL-support.html),
[Emscripten runtime](https://emscripten.org/docs/porting/emscripten-runtime-environment.html),
[WebGL 2 specification](https://registry.khronos.org/webgl/specs/latest/2.0/),
[Emscripten pthreads](https://emscripten.org/docs/porting/pthreads.html),
[Emscripten WebGPU support](https://emscripten.org/docs/porting/multimedia_and_graphics/WebGPU-support.html).



