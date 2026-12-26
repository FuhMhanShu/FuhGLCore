# FuhGLCore on the Raspberry Pi

FuhGLCore builds and runs natively on Raspberry Pi 4 and 5 (ARM64, Mesa V3D driver).
The Raspberry Pi 5 is the reference ARM device. Pi 4 support is kept but has **very low priority**
(no dedicated work or acceptance planned; it may be dropped).
This guide covers setup, automatic platform detection, the GLES path, cross-compiling,
and performance tips. Everything here is backward compatible — desktop builds are
unaffected.

## Quick start on the Pi

```sh
# On Raspberry Pi OS (64-bit, Bookworm or newer):
sudo apt-get update
sudo apt-get install -y cmake g++ libegl1-mesa libgl1-mesa-dri
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DFUHGL_LINUX_BACKEND=EGL
cmake --build build -j$(nproc)
./build/examples/app_demo        # uses F54 auto-detection + F55 App framework
```

The `app_demo` example uses `fuhgl::App` (F55), which auto-detects the Pi (F54) and
requests GL 3.3 with a fallback to GL 3.1 (what V3D provides).

## Automatic platform detection (F54)

`fuhgl::detectPlatformProfile()` inspects the GL renderer string at runtime:

| GL_RENDERER contains | Detected as |
|---|---|
| `V3D-2` / `VideoCore VII` | `PlatformKind::RaspberryPi5` |
| `V3D` / `VideoCore` | `PlatformKind::RaspberryPi4` |
| empty + no context | `PlatformKind::Headless` |
| anything else | `PlatformKind::Desktop` |

Use it to pick window hints without hard-coding:

```cpp
fuhgl::App app;
// hints are chosen automatically from the detected profile:
// Pi 4/5 → GL 3.3 request, fallback to 3.1, no MSAA, vsync on
app.onRender([](fuhgl::Window& w, float dt) { /* ... */ });
app.run();
```

Or query it yourself:

```cpp
fuhgl::Window window;
window.create("Demo", 800, 600, fuhgl::hintsForPlatform(fuhgl::PlatformKind::RaspberryPi4));
auto info = fuhgl::gl::queryDeviceInfo();
auto profile = fuhgl::detectPlatformProfile(info);
std::printf("Running on: %s (GL %d.%d)\n", profile.name, info.version.major, info.version.minor);
```

## GLES path (F56)

V3D supports both desktop GL (3.1) and OpenGL ES (3.1). The default is desktop GL.
To request a GLES context through the EGL backend:

```cpp
fuhgl::WindowHints hints{};
hints.api = fuhgl::GlApi::Gles;          // F56: EGL_OPENGL_ES_API
hints.glMajor = 3; hints.glMinor = 1;    // GLES 3.1
hints.allowVersionFallback = false;
window.create("GLES Demo", 800, 600, hints);
```

The embedded shaders are automatically converted to `#version 310 es` (F54/PI-3,
`FUHGL_GLSL_TARGET=310es`) when the context is GLES. Compute shaders (`#version 430`)
are **not** available on GLES 3.1 — GPU culling (F34) and other compute features are
skipped automatically via `gl::Features::compute == false`.

Or via environment variable (no code change):

```sh
FUHGL_GLSL_TARGET=310es ./build/examples/app_demo
```

## Cross-compiling from x86_64

```sh
# On the host (Debian/Ubuntu):
sudo apt-get install -y g++-aarch64-linux-gnu cmake
cmake -S . -B build-pi \
  -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=aarch64 \
  -DCMAKE_C_COMPILER=aarch64-linux-gnu-gcc \
  -DCMAKE_CXX_COMPILER=aarch64-linux-gnu-g++ \
  -DCMAKE_BUILD_TYPE=Release \
  -DFUHGL_LINUX_BACKEND=EGL
cmake --build build-pi -j$(nproc)
scp -r build-pi/examples/app_demo pi@raspberrypi.local:/home/pi/
```

The library uses the portable `armv8-a` baseline (no `-march=native`), so the same
binary runs on Pi 4 and Pi 5.

## Performance tips for the Pi

- **Disable MSAA**: Pi profiles set `samples = 0` by default (tile-based rendering makes MSAA expensive).
- **Use `ForwardLook`** ([tutorial 46](en/tutorials/46-forward-look.md)) for sky, haze, grading and shadows without extra passes.
- **Lower shadow-map resolution**: `renderer.enableShadows(1024)` instead of 2048.
- **Disable expensive effects**: SSAO, SSR, TAA, volumetric fog are auto-gated by `gl::Features`,
  but you can also turn them off explicitly: `renderer.setEffectEnabled(fuhgl::render::Effect::Ssao, false)`.
- **Use the `ForwardRenderer`** for simple scenes — it avoids the G-buffer bandwidth of the deferred path.
- **Reduce resolution**: render at 1280×720 or lower; the Pi's fill rate is the bottleneck.
- **Prefer compressed textures**: ASTC (`textureCompressionAstc`) is hardware-supported on V3D.

## CI

The `arm64` CI job (`ubuntu-24.04-arm`) builds the library natively with the EGL backend
and runs all unit + GL-context smoke tests under llvmpipe — no real GPU needed for CI.
