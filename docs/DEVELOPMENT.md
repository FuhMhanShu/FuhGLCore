# FuhGLCore — Development (technical)

This is the *development-technical* part: architecture, conventions, build, tests, CI.
The descriptive part is the [README](../README.md) and [USER_GUIDE.md](USER_GUIDE.md);
the agreed requirements are in [REQUIREMENTS.md](REQUIREMENTS.md).
The planned additive browser platform track is in [ROADMAP.md](ROADMAP.md).

## Repository layout

```
include/fuhgl/          public API (headers)
  gl/                   GL types, loader, error, state, RAII wrappers, sampler, sync, ubo
  math/                 vec / mat / func / frustum (header-only)
  cam/                  camera controllers (header-only)
  render/               render pipelines: scene/mesh/material/forward/deferred (+ scene_builder.hpp F57)
  window.hpp            native window API (PIMPL)
  platform.hpp          F54: platform detection + preset profiles (header-only)
  app.hpp               F55: framework entry point (App::run)
  skybox.hpp            skybox renderer
src/gl/                 loader + wrapper implementations (PIMPL targets)
src/platform/           window backends: window_x11.cpp, window_win32.cpp,
                        window_cocoa.mm, window_egl.cpp, window_unsupported.cpp
src/skybox.cpp
src/render/             mesh/material/forward/deferred pipeline implementations
examples/               triangle (windowed demo), screenshot (headless PNG renderer),
                        deferred (forward/deferred demo, headless --screenshot mode)
tests/                  unit tests (own mini runner, no framework) + gl_smoke
cmake/                  package config template
README.md / README.de.md  project readme (English / German)
SECURITY.md             vulnerability reporting policy
docs/                   README.md (language picker), USER_GUIDE.md, DEVELOPMENT.md,
                        REQUIREMENTS.md (English-only), en/tutorials/, de/tutorials/
                        (tutorials in English and German), Doxyfile,
                        images/ (committed screenshots), doxygen/ (gitignored)
.github/workflows/ci.yml
```

## Architecture & conventions

- **C++17, zero third-party dependencies.** Only the standard library and platform
  system APIs. GL functions are resolved at runtime (`dlopen`/`wglGetProcAddress`/
  `dlsym`), so building needs no GL dev packages.
- **PIMPL by default** for classes that wrap GL/platform resources (`Shader`, `Buffer`,
  `Window`, …): public header declares `struct Impl; std::unique_ptr<Impl>`, the `.cpp`
  defines it. Math, camera, device-info and solid types (`gl::DeviceInfo`/`Limits`/`Features`,
  `render::Solid`) are plain value types (no PIMPL — they hold only floats/strings/pointers,
  no GL handles; meshes are uploaded only on demand via `buildMesh()`).
- **No exceptions.** Fallible APIs return `bool` + info-log; `FUHGL_ASSERT` in debug.
- **Namespace `fuhgl`** (`fuhgl::math` for math, `fuhgl::gl` for GL functions/state).
- **Performance**: wrappers are thin inline pass-throughs; no state tracking, no
  allocations in the render path. The loader table (`gl::functions()`) is filled once
  in `gl::init()`; `gl::procAddress(name)` covers everything else (extensions, DSA).
- **English** comments/Doxygen throughout.

## Loader design

`gl::init()` opens the platform GL library and fills a curated `Functions` table
(124 core entry points used by the wrappers, GL 1.0–4.6) plus a `DsaFunctions` table
(GL 4.5, all-null when unsupported — check `gl::hasDsa()`). Anything else is available
via `gl::procAddress("glAnyName")`. Windows note: functions above GL 1.1 need
`wglGetProcAddress` with a current context — `Window::create()` handles the bootstrap
(dummy context → `wglCreateContextAttribsARB` → real context → `gl::init()`).

## Window backends

One backend is compiled per platform (CMake): Win32/WGL, X11/GLX, Cocoa, and on Linux
optionally EGL (`-DFUHGL_LINUX_BACKEND=EGL`) which supports Wayland/xdg-shell windows
and surfaceless headless contexts (`FUHGL_BACKEND=surfaceless`). X11/EGL are loaded
via `dlopen` with own minimal ABI declarations (`src/platform/x11_min.hpp`), so no
X11/Wayland dev packages are needed. The hand-marshalled Wayland protocol in
`window_egl.cpp` is compile-verified only — X11 remains the Linux default.

## Build options

| Option | Values | Default |
|---|---|---|
| `FUHGL_BUILD_EXAMPLES` | ON/OFF | ON |
| `FUHGL_BUILD_TESTS` | ON/OFF | ON |
| `FUHGL_LINUX_BACKEND` | `X11` / `EGL` | `X11` |
| `FUHGL_ENABLE_HARDENING` | ON/OFF | ON |

`FUHGL_ENABLE_HARDENING=ON` (GNU/Clang only) adds compiler/linker hardening flags,
each applied only when the toolchain supports it (`check_cxx_compiler_flag` /
`check_linker_flag`): `-fstack-protector-strong` everywhere, and on Linux
`-fstack-clash-protection`, `-D_FORTIFY_SOURCE=2` in optimized configs
(Release/RelWithDebInfo/MinSizeRel), plus full RELRO (`-z relro -z now`) and
`-z noexecstack` at link time (PUBLIC, so consumers inherit them).

Install/export provides `find_package(FuhGLCore)` → target `FuhGLCore::fuhglcore`.

**qmake alternative** (same sources, Qt build system): `fuhglcore.pro` builds the standalone
static library (`qmake6 fuhglcore.pro && make` → `libfuhglcore.a`), and `fuhglcore.pri` is the
dependency include for qmake consumers — `include($$FUHGLCORE_DIR/fuhglcore.pri)` compiles the
FuhGLCore sources directly into the consuming target (`FUHGLCORE_DIR` as qmake variable or
environment variable; `FUHGL_LINUX_BACKEND=EGL` works as qmake variable, default `X11`).
Both files mirror `CMakeLists.txt` (same source lists, platform backends, C++17, warnings).
CI smoke-builds both on Linux (`qt6-qmake`).

## Tests

- `fuhgl_tests` — headless unit tests (own mini runner, no framework): math, cameras,
  frustum/picking, loader tables, shader-include resolver. No GL context needed.
- `gl_smoke` — headless GL render test: creates a surfaceless context (EGL backend),
  renders a triangle into an FBO, verifies the center pixel via `readPixels`.
  Skips cleanly (exit 0) when no GL implementation is available.

Run: `ctest --test-dir build --output-on-failure`

## CI (`.github/workflows/ci.yml`)

- `build-and-test` on ubuntu/windows/macos: build (Debug-equivalent Release), unit
  tests; on Linux additionally the EGL-backend build + `gl_smoke` under Mesa, and the
  windowed example under Xvfb.
- `docs` (ubuntu): builds **Doxygen HTML** (`cd docs && doxygen Doxyfile`) and renders
  the **tutorial screenshots** headless (`examples/screenshot`, surfaceless EGL →
  `docs/images/*.png`); both are uploaded as artifacts (`doxygen-html`,
  `tutorial-screenshots`). The committed screenshots in `docs/images/` were produced
  by this job.
- `hardening` (ubuntu): strict `-Werror` build (with the hardening flags ON) plus an
  ASan+UBSan build running the `unit` tests with leak detection — catches memory
  errors/UB in the CPU-side code.

Workflow-level hardening: top-level `permissions: contents: read` (least privilege),
`concurrency` with `cancel-in-progress`, and all third-party actions pinned to
immutable commit SHAs (e.g. `actions/checkout@11bd71901bbe5b1630ceea73d27597364c9af683
# v4.2.2`) so a repointed tag cannot change what CI executes.

## Hardening

- **CI**: see above — least-privilege token, SHA-pinned actions, sanitizer job.
- **Build flags**: `FUHGL_ENABLE_HARDENING=ON` (default, GNU/Clang) — see the build
  options table above.
- **Code**: `Shader::compile(nullptr)` is safe (treated as empty source);
  `Shader::resolveIncludes()` is bounded (include depth ≤ 16, resolved output
  ≤ 4 MiB) so a pathological include graph cannot exhaust memory; platform loaders
  (`dlopen` of libGL/libX11/libEGL/libwayland) validate that the mandatory symbols
  resolved before use. Unit tests cover the include guards
  (`tests/test_shader_includes.cpp`).
- **Reporting**: see [SECURITY.md](../SECURITY.md) — private vulnerability reporting
  via GitHub, no public issues for security bugs.

## Adding a feature

1. Public API in `include/fuhgl/…` (Doxygen comments, English), PIMPL impl in `src/`.
2. Extend the curated loader table in `src/gl/loader.cpp` if you need new GL entry points.
3. Unit tests in `tests/` (headless where possible).
4. Tutorial in `docs/en/tutorials/` in English (+ screenshot via the `docs` CI job if it
   renders), then translate it into `docs/de/tutorials/` (same file name; cross-links at
   the top of each file, see the InMemDB-style `docs/README.md` language picker).
5. Update `README.md` / `USER_GUIDE.md` feature table.
