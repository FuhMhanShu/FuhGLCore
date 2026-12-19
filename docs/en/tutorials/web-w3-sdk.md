# W3 – The FuhGLCore web SDK

[Deutsch](../../de/tutorials/web-w3-sdk.md) · [W2d](web-w2d-effects.md) · [Roadmap](../../ROADMAP.md)

An Emscripten build of FuhGLCore installs as a CMake package, just like the native build. It
contains the browser subset of the library: platform layer (canvas window, input, browser host
services, `App`), GL module (WebGL 2) and render module (forward and deferred renderers, shadows,
post effects, IBL).

> Status: experimental. Tested with Chromium (headless, SwiftShader) and Emscripten 4.0.10.
> Firefox, Safari and real mobile/ARM devices are **not validated yet**.

## Build and install the SDK

```sh
source /path/to/emsdk/emsdk_env.sh            # Emscripten 4.0.10 (as in CI)
emcmake cmake -S FuhGLCore -B build-web -DCMAKE_BUILD_TYPE=Release -DFUHGL_BUILD_EXAMPLES=OFF
cmake --build build-web --parallel
cmake --install build-web --prefix "$HOME/fuhgl-web-sdk"
```

The prefix contains `lib/libfuhglwebplatform.a`, the headers and
`lib/cmake/FuhGLCore/` (package config, `FuhGLCoreWeb.cmake`, default page `web/shell.html`).

## Use it in a project

```cmake
cmake_minimum_required(VERSION 3.20)
project(my_web_app LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
find_package(FuhGLCore 0.1 REQUIRED)
fuhgl_add_web_executable(my_app main.cpp TITLE "My app")   # my_app.html/.js/.wasm
```

```sh
emcmake cmake -S . -B build -DCMAKE_FIND_ROOT_PATH="$HOME/fuhgl-web-sdk"
cmake --build build
python3 -m http.server --directory build     # open http://localhost:8000/my_app.html
```

- The Emscripten toolchain only searches packages below its sysroot. Point
  **`CMAKE_FIND_ROOT_PATH`** (or `FuhGLCore_DIR=<prefix>/lib/cmake/FuhGLCore`) at the SDK;
  `CMAKE_PREFIX_PATH` alone is not enough.
- Targets: `FuhGLCore::web_platform` and `FuhGLCore::fuhglcore`. The second name exists so that
  downstream projects can link the same target name on desktop and in the browser.
- `fuhgl_add_web_executable(<target> <sources>... [SHELL_FILE <html>] [TITLE <text>])` sets the
  `.html` suffix, links the SDK and uses the default page (full-size canvas, `#status` line, a
  WebGL 2 check). Your own page needs a `<canvas id="canvas">` and `{{{ SCRIPT }}}`.
- One package name, two flavours: a native consumer does not accept the web SDK and an Emscripten
  consumer does not accept a native package (`find_package` reports "not found", so a FetchContent
  fallback still works). The 32-bit/64-bit check of the version file catches it as well.
- Without installing: `add_subdirectory(FuhGLCore)` or `FetchContent` under `emcmake` provide the
  same targets and `fuhgl_add_web_executable()`.

`tests/package` is such a consumer. CI builds it against the installed native package (Linux,
Windows, macOS), against the installed web SDK and against a source checkout, and
`tests/web/consumer-smoke.mjs` checks the result in Chromium:

![Chromium: lit box rendered by the web SDK consumer](../../images/web-sdk-consumer.png)

Real screenshot of the local Chromium run (SwiftShader).

## Browser and device limits

| Topic | In the browser |
| --- | --- |
| API | WebGL 2 only (GLES 3.0 feature set, GLSL ES 3.00). Without WebGL 2 the app reports `unsupported`. |
| Float render targets | Need `EXT_color_buffer_float` (current desktop and mobile browsers). Without it the deferred renderer, the IBL bake and the HDR effects (TAA, DoF, volumetric fog, bloom, SSAO) are off; `ForwardRenderer` with shadows and fog still works. Check `gl::queryDeviceInfo().features.floatRenderTargets`. |
| Not available | Compute shaders, SSBOs, indirect draws, GPU culling, `glPolygonMode` (wireframe via geometry), buffer mapping, `glGetTexImage` (read back through a framebuffer), base-vertex draws, bindless textures, debug output. `DeviceInfo::features` reports all of them as `false`. |
| Readback formats | `RGBA/UNSIGNED_BYTE` always; `RGBA/FLOAT` from float targets. RGB16F/RGB32F are not colour-renderable: use RGBA16F for textures you want to read back (e.g. IBL source cubemaps). |
| Texture filtering | Depth textures are sampled with NEAREST (the shaders filter with PCF); LINEAR on 32-bit float textures needs `OES_texture_float_linear`. |
| Feedback loops | WebGL rejects any draw while a texture bound to a sampler unit is also attached to the target framebuffer. Release units before rendering into your own textures (the built-in pipelines do). |
| Threads | Single-threaded; the frame loop is driven by `requestAnimationFrame`. Worker/pthread builds need cross-origin isolation headers and are not supported yet. |
| Context loss | The app stops cleanly (`AppStopReason`); reload the page. GPU resources are not rebuilt automatically. |
| Files, clipboard | Through browser host services (W1b.2): user-initiated file pickers and downloads, async clipboard with permission prompts. |
| HiDPI, resize | Framebuffer follows CSS size × `devicePixelRatio`; query `framebufferWidth()/Height()` every frame. |
| Memory | The default Emscripten heap is fixed; large scenes need `target_link_options(<app> PRIVATE -sALLOW_MEMORY_GROWTH=1)`. |
| Cost of GL calls | Through the loader table and direct: the same (38 vs 37 ns per call, [W2d](web-w2d-effects.md)). |

## Measurements

Local run, Chromium headless with SwiftShader (CPU rendering), Emscripten 4.0.10, Release builds.
Startup = page load until the first result, including the checks the examples run in their first frame.

| page | wasm KiB (gzip) | js KiB (gzip) | startup ms | canvas | frame ms mean / p95 |
| --- | --- | --- | --- | --- | --- |
| platform/web_app | 93 (41) | 103 (22) | 97 | 820x320 | 16.7 / 16.7 |
| platform/web_gl | 139 (59) | 97 (20) | 109 | 820x320 | 16.7 / 16.7 |
| platform/web_forward | 227 (93) | 97 (21) | 757 | 820x320 | 16.7 / 16.8 |
| platform/web_deferred | 310 (117) | 97 (21) | 3180 | 820x320 | 164.9 / 250.0 |
| platform/web_effects | 310 (119) | 97 (21) | 6971 | 820x320 | 289.4 / 316.6 |
| consumer/fuhgl_consumer | 223 (92) | 97 (21) | 662 | 900x667 | 16.7 / 16.7 |

16.7 ms is the 60 Hz `requestAnimationFrame` cap: those scenes finish faster. The deferred and
effects scenes are bound by SwiftShader's CPU rendering at 820×320.

`tests/web/measure.mjs` records these numbers in CI (`build-web/artifacts/web-measurements.json`).
They are not a pass/fail gate and not a promise: headless Chromium renders with SwiftShader on the
CPU, so frame times are an upper bound. Measure on target devices before claiming frame rates.
