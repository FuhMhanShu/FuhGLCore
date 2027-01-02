# Changelog

All notable changes to FuhGLCore are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/); versions follow
[Semantic Versioning](https://semver.org/) (the CMake project version is
`0.1.0` with same-major compatibility).

## [Unreleased]

### Added

- `Material::surfaceMap` (R occlusion, G roughness, B metallic), `emissiveMap` and `alphaCutoff`: the remaining maps of imported
  glTF models. The maps work in the deferred G-buffer pass, the cut-out also in both forward shaders. Without them nothing changes.
- `fuhgl/gamepad.hpp`: `Gamepads::poll()` reads game controllers on Linux (evdev), Windows (XInput) and macOS (GameController).
- `ForwardLook::wind` and `pushes`, `render::tagSway()`: plants bend in the wind and make way for figures in the forward pass,
  computed per vertex, also on OpenGL 3.1. Meshes without the mark stay as they were.

### Fixed

- macOS: Esc no longer leaves fullscreen; keys go to the callbacks alone, shortcuts with Command still reach the system.
- macOS: the cursor callback also fires while a mouse button is held (AppKit sends `LeftMouseDragged`, `RightMouseDragged`,
  `OtherMouseDragged` instead of `MouseMoved`). Until now nothing could be dragged on a Mac: sliders, selections, turning a
  camera. Test `window_cocoa_drag`.
- X11: when the driver refuses the requested GL version with an X error, `Window::create()` now tries the
  configured minimum version instead of ending the program (`GLXBadFBConfig` on the Raspberry Pi 5).

### Changed

- Forward and deferred lighting skip lights that add nothing to a pixel (out of `Light::range` or outside the
  spot cone) before the PBR terms. Same picture, less work per pixel: 66 to 57 ms per frame in a night scene on
  a Raspberry Pi 5.

### Changed (license)

- License changed from MIT to PolyForm Noncommercial 1.0.0: free for private, educational and other
  noncommercial use, paid license for commercial use. Earlier revisions keep their license. See
  [LICENSING.md](LICENSING.md).

### Added

- `CascadeShadowMap::render()` with a `SceneFor` callback: the caller chooses the casters of each cascade, or keeps a
  cascade as it was drawn last. Until now every cascade drew the whole scene. The old call is unchanged.
- `render::reduceMesh()` and `SimplifyOptions::preserveDetail` (`render/simplify.hpp`): fewer
  triangles with little visible loss. Vertex colours, hard edges and UVs now count next to the
  shape, and `reduceMesh()` finds the triangle count itself from a tolerance. `buildLodChain()` and
  `makeLodMesh()` take an optional `preserveDetail`. Defaults are unchanged.
- `render::simplifyFrames()`: reduces all frames of a vertex animation alike, without flicker.
- `render::sculpt` (`render/sculpt.hpp`): organic CSG models (smooth union and cut, ellipsoid,
  tapered capsule, rounded box) with one colour and joint per shape, meshed with surface nets and
  posed by linear blend skinning; pure CPU.
- W2a GL module in the browser (experimental web target): the Emscripten window fills the GL loader
  (`emscripten_webgl_get_proc_address`), the web library now contains the GL wrappers. New
  `gl::ApiFamily`/`gl::Api`, `gl::parseApi()`, `gl::api()`, `featuresFor(Api, ...)`,
  `apiFamilyName()`, `DeviceInfo::api`, Features `textureReadback`, `bufferMapping`, `polygonMode`,
  `drawIndirect`, `baseVertex`; `GlslTarget::Glsl300Es` (`FUHGL_GLSL_TARGET=300es`) chosen
  automatically for WebGL 2 / GLES 3.0. Example `examples/web_gl`, browser test `tests/web/gl-smoke.mjs`,
  CI runs the whole GL suite with `300es`.
- W2b render module in the browser: the web library builds the render module. `render::EffectCaps`,
  `effectCaps(DeviceInfo)`, `effectNeedsFloatTargets()` and a `hasFloatTargets` argument for
  `effectSupported()`; renderers and the post chain gate effects with them (WebGL 2 / GLES 3.0 count as
  GL 3.3, HDR effects need float colour targets, GPU culling stays off on ES).
  `render::shadowTextureFilter()`. Example `examples/web_forward`, browser test `tests/web/forward-smoke.mjs`.
- W2c deferred renderer in the browser: example `examples/web_deferred` and browser test
  `tests/web/deferred-smoke.mjs` (checks of `gl_smoke_deferred_fx` and `gl_smoke_csm`, fails on any
  WebGL console error). Shadow kit: `kSkCubeDepthVert`, `kSkCubeDepthFrag`, `kSkCubeMomentsFrag`,
  `ShadowTarget::setCubeDepthParams()`.
- W2d IBL, TAA, depth of field and volumetric fog in the browser: example `examples/web_effects` and
  browser test `tests/web/effects-smoke.mjs` (checks of `gl_smoke_pbr`, `gl_smoke_taa`, `gl_smoke_dof`,
  `gl_smoke_volfog`, plus a measurement of indirect vs. direct GL calls). `Texture::width()`, `height()`,
  `depth()`, `internalFormat()` report the level-0 shape given through the wrapper.

- W3a web SDK: the Emscripten build installs as the `FuhGLCore` CMake package with
  `FuhGLCore::web_platform`, `FuhGLCore::fuhglcore` (browser subset) and `fuhgl_add_web_executable()`
  (`cmake/FuhGLCoreWeb.cmake`, default page `cmake/web/shell.html`). Native and web packages reject each
  other's consumers. Package consumer `tests/package` (CI: native on Linux/Windows/macOS, web SDK,
  source checkout), browser test `tests/web/consumer-smoke.mjs`, measurements `tests/web/measure.mjs`,
  guide with browser/device limits.
- Feature macro `FUHGL_GL_API_FAMILY_W2A` (`fuhgl/gl/loader.hpp`): downstream code can gate on
  `gl::api()` instead of `gl::version()` (0.0 on GLES/WebGL) while still building against older Core.

### Fixed

- `render::Solid::buildMeshData()`/`buildMesh()`: triangles of parts about one cell thin and of cuts into
  round bodies could be wound backwards and showed as holes with back-face culling. The winding now comes
  from the inside and outside corners of each tetrahedron. Vertex positions, UVs and triangle counts are
  unchanged; vertex normals change where triangles were reversed.
- `Environment::createFromCubemap()` failed on GLES/WebGL: the source size came from
  `glGetTexLevelParameteriv` and the faces from `glGetTexImage`. It now uses the shape recorded by
  `Texture` and reads the faces through a framebuffer.
- `ForwardPipeline` with its own target releases the 2D texture units first: a target texture still
  bound to unit 0 formed a feedback loop, and WebGL dropped every draw.
- `gl_smoke_shadow_kit` and `gl_smoke_deferred_kit` carry the `gl_context` label (they never ran in
  CI and failed instead of skipping without a GL context).

- `GL_MAX_ELEMENTS_VERTICES` / `GL_MAX_ELEMENTS_INDICES` had wrong enum values (0x8D6A/0x8D6B instead of
  0x80E8/0x80E9); `DeviceInfo::limits.maxElements*` now report the real limits.
- `Framebuffer::attachTexture()` silently did nothing without `glFramebufferTexture` (WebGL 2, GLES 3.0,
  GL 3.1); 2D textures now fall back to `glFramebufferTexture2D`.
- Shadow maps on GLES / WebGL: depth textures (and RGBA32F moments without
  `OES_texture_float_linear`) used a LINEAR filter, which is incomplete there — every sample read 0 and
  the whole scene was in shadow. They now use NEAREST on ES (the shaders filter with PCF).
  `gl_smoke_forward` additionally checks that the shadow is a blob, not the whole floor.
- Point-light cube shadows (`DeferredRenderer::enablePointShadow`, `CubeShadowMap`) never darkened
  anything: the depth pass stored non-linear perspective depth, the lighting compared it with the
  linear distance / far plane. Cube targets now write the linear distance (hard and VSM).
  `gl_smoke_deferred_fx` checks that the point shadow darkens a blob.
- `DeferredPipeline::renderGBuffer()` releases texture units 0..15 first: G-buffer textures left bound
  from the previous frame formed a framebuffer/texture feedback loop, and WebGL dropped those draws.
- `queryDeviceInfo()` no longer queries desktop-only enums (profile mask, compute/SSBO limits) on
  GLES/WebGL contexts.

- F57 render scene builder (`render/scene_builder.hpp`): fluent `render::SceneBuilder` API for declarative `SceneView` setup (camera, size, lights, items, fog, sun, shadows, environment, jitter, LOD); header-only, pure value type, backward compatible with manual `SceneView` filling. Feature macro `FUHGL_SCENE_BUILDER_F57`. Test: `test_scene_builder.cpp`.
- F56 GLES context path (EGL backend): `WindowHints::api` (`GlApi::DesktopGL` default, `GlApi::Gles` for `EGL_OPENGL_ES_API`); context version via `EGL_CONTEXT_CLIENT_VERSION`, no profile mask on GLES. Feature macro `FUHGL_WINDOW_GLES_F56`. `profileFor(kind, GlApi::Gles)` in F54 produces a GLES Pi profile.
- F55 framework entry point `fuhgl::App` (`app.hpp`, `src/app.cpp`): encapsulates window creation, event loop, delta-time, and swapBuffers into one `run()` call with `onUpdate`/`onRender` callbacks; auto-detects the platform (F54) and picks matching `WindowHints`; optional fixed delta time and FPS cap. Backward compatible — existing direct `Window` code is unaffected. Feature macro `FUHGL_APP_F55`. Example `examples/app_demo`, test `test_app.cpp`.
- F54 platform detection (`platform.hpp`): `PlatformKind` (Desktop/RaspberryPi4/RaspberryPi5/Headless/Unknown), `detectPlatform()` from compile-time macros + GL renderer string ("V3D"/"VideoCore"), `hintsForPlatform()` / `profileFor()` presets (Pi: GL 3.3 request, fallback 3.1, no MSAA; headless: no vsync), `detectPlatformProfile()`. Header-only, pure. Feature macro `FUHGL_PLATFORM_F54`. Test: `test_platform.cpp`. Doc: `docs/RASPBERRY_PI.md`.
- F53 window file drop: `Window::setDropCallback()` delivers absolute UTF-8 file paths dropped onto the window; feature macro `FUHGL_WINDOW_DROP_F53`; implemented for X11 (XDND v5), Win32 and Cocoa; Wayland and surfaceless backends store the callback but never fire it. Test `window_x11_drop` (Xvfb).
- F52 window text support: `Window::setCharCallback()`, `setClipboardText()/clipboardText()`, `setCursorShape()`, extended `Key` set (Enter, Backspace, Delete, Insert, Tab, Home, End, PageUp/Down, Alt, F1–F12); feature macro `FUHGL_WINDOW_TEXT_F52`; implemented for X11, Win32, Cocoa, Wayland (US-layout text, in-process clipboard) and unsupported/surfaceless stubs. Fixes: Wayland letter key mapping, Win32 Shift/Ctrl/Alt side. Tests `test_window_text`, `window_x11_text` (Xvfb).
- F51 mesh upload for streaming: `render::computeBoundingSphere()`, `Mesh::setMeshData(..., const Vec4*
  boundingSphere)` (no vertex scan on the calling thread) and the sliced `beginMeshData()` /
  `continueMeshData(maxBytes)` / `uploadPending()` upload. Backward compatible, test
  `gl_smoke_mesh_upload`.

### Changed

- `resolvePassOrder()` is stable: among ready passes the lowest declaration index runs first
  (was LIFO, which delayed an early independent pass behind the whole chain of a later one).
  Every previous order stays valid (only dependencies are binding); declaration order of
  independent passes is now reliable. Test: `test_graph.cpp`.

### Added

- **F50 render graph: self-targeted passes** (`render/graph.hpp`, opt-in, backward compatible):
  `setPassSelfTargeted(pass)` / `passSelfTargeted(pass)` — the pass is ordered, culled and
  introspected through its declared inputs/outputs, but the graph creates and binds no FBO;
  the callback renders into its own target (MSAA G-buffer, shadow maps, reflection FBO).
  Outputs may be declare-only externals (`addExternal(name, nullptr, w, h)`). Prerequisite
  for FuhGlGraphics' whole-frame render graph (A5 steps 1–2). Feature macro
  `FUHGL_RENDER_GRAPH_F50`. Test: `gl_smoke_graph.cpp` (33/33 GL smoke tests green on Mesa
  llvmpipe, `fuhgl_tests` 39 794 checks).
- **F49 GpuCuller distance bands** (`render/culling.hpp`): `cull(viewProj, cameraPos)` with `setDistanceRange(min, max)` keeps only instances whose sphere centre lies in the camera-distance band — one culler per LOD level partitions the instances exactly (used by FuhGlGraphics LOD instance batches); `setBoundingSphere()` shares the sphere between levels. `cull(viewProj)` unchanged. Feature macro `FUHGL_GPU_CULLER_F49`. Test: `gl_smoke_culling.cpp`.
- **F48 render graph: pass-through bypass, read validation, transient aliasing** (`render/graph.hpp`,
  all opt-in, F31 behavior unchanged by default): `setPassThrough()` makes a disabled pass
  alias its first output to its first input (`resolve()`, `texture()` and `PassContext` follow
  the alias, no copy pass); `PassContext` reports reads of undeclared owned resources once
  (`undeclaredReadCount()`, `setValidateReads()`); `setAliasingEnabled(true)` shares pooled
  textures of equal size/format between resources whose lifetimes in the effective frame graph
  do not overlap — planned by the pure `planTransientAliasing()` and re-planned when the set of
  enabled passes changes; `setResourcePersistent()` keeps resources read outside the graph;
  `allocatedTextureCount()` / `allocatedTextureBytes()`, `passEnabled()`, feature macro
  `FUHGL_RENDER_GRAPH_F48`. Tests: `test_graph.cpp`, `gl_smoke_graph.cpp`.
- **F47 mesh simplification / low poly** (`render/simplify.hpp`): `simplifyMesh()` reduces any
  `MeshData` with a quadric-error half-edge collapse (seam-aware, border-preserving, flip-safe;
  budget via `targetRatio` / `targetTriangles`, optional `maxError`), `clusterSimplify()` is an
  O(n) grid clustering for far LODs of huge generated meshes, `flatShaded()` / `lowPoly()` give
  the faceted low-poly look, `buildLodChain()` / `makeLodMesh()` turn one mesh into a ready
  F41 `LodMesh`. Pure CPU except `makeLodMesh()` — can run on a worker thread during world
  generation. Positions with opposite normals (double-sided leaf cards) are not welded, so
  foliage simplifies instead of locking on non-manifold edges. Tests: `test_simplify.cpp`,
  `gl_smoke_lod.cpp`.

### Fixed

- **RenderGraph `compile()` duplicated the feedback scratch textures** on every call (each
  `resize()` added another hidden copy per feedback input); the graph also created GL texture
  names for every declared resource up front. Both fixed with F48.
- **Deferred renderer parallax occlusion mapping inverted every relief**: the G-buffer POM loop
  stopped at `layerDepth >= h`, i.e. treated the height map as a depth map, while the height
  textures (and `procedural::normalFromHeight`) use 1 = surface / bright = raised — grooves stood
  out and raised areas sank. The ray now marches to the surface depth `1 - h`, with an occlusion
  refinement between the last two layers (no stair-step banding). The convention is documented
  on `Material::heightMap` / `materials::parallax`; `docs/images/tutorial-deferred-fx.png`
  re-rendered.

## [0.1.0-alpha.1] - 2026-11-22

- qmake support so FuhGLCore can be consumed as a dependency from Qt/qmake projects:
  `fuhglcore.pro` builds the standalone static library (`qmake6 fuhglcore.pro && make`),
  `fuhglcore.pri` is the include-as-dependency file (`include($$FUHGLCORE_DIR/fuhglcore.pri)`
  compiles the sources into the consumer; `FUHGLCORE_DIR` via qmake var or environment).
  Both mirror `CMakeLists.txt` (source lists, platform backends, C++17, `-Wall -Wextra
  -Wpedantic`, `FUHGL_LINUX_BACKEND=X11|EGL`). CI smoke-builds both on Linux (`qt6-qmake`),
  including a minimal consumer app. Documented in README.md / README.de.md / DEVELOPMENT.md;
  REQUIREMENTS.md N4 updated.
- README reworked: the "lightweight OpenGL wrapper" headline is replaced by a
  description of the current scope (zero-dependency GL core + built-in render
  layer); complete German translation added as `README.de.md` (cross-linked).
- All 29 tutorials translated into German (`docs/de/tutorials/`, same file names)
  following the InMemDB docs convention: English tutorials moved to
  `docs/en/tutorials/`, new `docs/README.md` language picker, per-file
  cross-language links at the top of each tutorial. All links updated
  (README.md, README.de.md, USER_GUIDE.md, DEVELOPMENT.md).
- Project hardening:
  - CI: top-level `permissions: contents: read`, `concurrency` with
    `cancel-in-progress`, all actions pinned to commit SHAs
    (`actions/checkout` v4.2.2, `actions/upload-artifact` v4.6.2), new `hardening`
    job (strict `-Werror` build + ASan/UBSan unit tests with leak detection).
  - Build: new option `FUHGL_ENABLE_HARDENING=ON` (default, GNU/Clang) — stack
    protector, stack-clash protection, `_FORTIFY_SOURCE=2` (optimized configs),
    full RELRO + noexec stack on Linux, each guarded by a feature check.
  - New `SECURITY.md` with private vulnerability reporting.
  - `Shader::compile(nullptr)` is now safe (treated as empty source) and
    `Shader::resolveIncludes()` caps the resolved output at 4 MiB in addition to
    the include-depth limit (16); covered by new unit tests.
  - Fixed two warnings (`-Werror`-clean now): unused variable in
    `src/render/deferred.cpp`, unused `ext` in `src/render/solid.cpp`.

### Added
- F27 — `fuhgl::math::Quat` (`math/quat.hpp`): quaternions for rotations —
  `fromAxisAngle` / `fromEuler` / `lookRotation` / `fromMat3`, `toMat3` / `toMat4`
  (`toMat4(q)` matches `rotate(angle, axis)`), `slerp` / `nlerp`, `inverse`,
  `angle` / `toAxisAngle`; and `fuhgl::math::Noise` (`math/noise.hpp`): deterministic
  seeded improved-Perlin 2D/3D + fBm (amplitude-normalized). Header-only value types,
  unit tests (`test_quat.cpp`, `test_noise.cpp`), tutorials 30 (en + de).

### Added
- F28 — PBR (metallic-roughness, Cook-Torrance GGX) in the built-in forward + deferred
  pipelines: `Material::metallic/roughness/ao`, presets `materials::pbr()` /
  `pbrTextured()`, 5th G-buffer attachment (unit `kTextureUnitGBufferPbr`), shared GLSL
  `kPbrFuncs` + new `shade()` in `lighting_glsl.hpp`.
- F29 — IBL: `render::Environment` (`render/environment.hpp`) bakes an irradiance
  cubemap, a GGX-prefiltered env cubemap (mip per roughness) and a BRDF LUT from any
  source cubemap on the CPU (deterministic, GL 3.3-safe); `SceneView::env` /
  `ForwardRenderer::setEnvironment()`; texture units 7/8/9; `kEnvUniforms` +
  `pbrAmbient()` in GLSL. Tests: `test_environment.cpp` (unit), `gl_smoke_pbr.cpp`
  (gl_context); tutorials 31 + 32 (en + de).

### Added
- F30 — cascaded shadow maps: `render::CascadeShadowMap` (depth texture array, one layer
  per cascade via `glFramebufferTextureLayer`), `cascadeSplits()` (practical log+uniform
  split) + `cascadeViewProj()` (per-slice fitted ortho box for directional lights);
  `SceneView::cascades`; pipelines sample `sampler2DArray` with per-cascade PCF and
  view-depth cascade selection; `ForwardRenderer`/`DeferredRenderer::enableCsmShadows()`
  + `setShadowZRange()`. New `Program::setUniform` overloads (`float[]`, `Mat4[]`) and
  loader entry `glUniform1fv`. Tests: `test_shadow.cpp` (unit) + `gl_smoke_csm.cpp`
  (gl_context); tutorial 33 (en + de).

### Added
- F31 — `render::RenderGraph` (`render/graph.hpp`): declarative render-pass graph — named
  texture resources (owned/external) + passes with input/output lists and callbacks;
  `compile()` topologically orders the passes (cycle-safe, ping-pong aware, `feedback`
  passes for temporal accumulation) and creates one FBO per pass; `execute()`,
  `setPassEnabled()`, `resize()`. The `DeferredRenderer` post chain (SSAO → lighting →
  SSR → TAA → bloom → god rays → composite) now runs through a graph (`postGraph()`).
  Math: `math::halton()`, `math::jitterViewProj()`, `SceneView::jitter`.
- F32 — TAA in `DeferredRenderer` (`taaEnabled`, `taaBlend`): Halton subpixel jitter on
  the G-buffer pass + history accumulation with 3x3 neighborhood clamp.
- F33 — SSR in `DeferredRenderer` (`ssrEnabled`, `ssrStrength`, `ssrMaxSteps`,
  `ssrThickness`): world-space raymarch against the G-buffer position texture.

### Added
- F34 — GPU culling + indirect draw: `render::GpuCuller` (`render/culling.hpp`) — compute
  shader (GL 4.3) frustum-culls instances via world bounding spheres
  (`math::transformSphere` + `math::Frustum`), compacts visible model matrices into an
  SSBO that doubles as the divisor-1 instance attribute (locations 4..7), writes the
  visible count into the indirect command (`atomicMax`), and `draw()` issues a single
  `glDrawElementsIndirect`/`glDrawArraysIndirect`. `Mesh` gained `boundingSphere()` +
  `vertexBuffer()/indexBuffer()`; new `Buffer::Target::DrawIndirect` + barrier-bit
  constants. Tests: `test_culling.cpp` (unit), `gl_smoke_culling.cpp` (gl_context, skips
  < GL 4.3); tutorial 37 (en + de).
- F35 — bindless textures: `gl/ext/bindless.hpp` — `GL_ARB_bindless_texture` entry points
  via `gl::procAddress`, RAII `ext::BindlessTexture`, `ext::setUniformHandle()`,
  `ext::supported()`; guarded (macOS without the extension reports false). Test:
  `gl_smoke_bindless.cpp` (gl_context, skips 77 without the extension); tutorial 38
  (en + de).
- Tests: `test_graph.cpp` (unit), `gl_smoke_graph.cpp` / `gl_smoke_taa.cpp` /
  `gl_smoke_ssr.cpp` (gl_context); tutorials 34–36 (en + de).

### Added
- F36 — depth of field (bokeh) in `DeferredRenderer`: `dofEnabled`, `dofFocusDist`,
  `dofFocusRange`, `dofStrength`, `dofTaps`. New `dof` pass in the post graph (after TAA)
  computes the circle of confusion from the G-buffer position via the pure, unit-tested
  `math::cocRadius()` and gathers on a golden-angle spiral weighted by
  `max(tapCoC, ownCoC)`; the composite reads `dof`. Tests: `test_dof.cpp` (unit),
  `gl_smoke_dof.cpp` (gl_context); screenshot `examples/features --scene dof`; tutorial 39
  (en + de).
- F37 — volumetric fog / light shafts in `DeferredRenderer`: `volFogEnabled`,
  `volFogDensity`, `volFogColor`, `volFogAnisotropy`, `volFogHeight`/`volFogFalloff`,
  `volFogShadows`, `volFogSteps`, `volFogMaxDist`. New `volfog` pass in the post graph
  (after DoF) raymarches the world-space view ray per pixel (G-buffer depth for geometry,
  far plane for sky) and accumulates single scattering from the sun with the pure,
  unit-tested `math::henyeyGreenstein()` phase function; optional exponential height fog;
  optional shadow-map/CSM attenuation of the in-scattering (reuses `kShadowUniforms` +
  `kShadowFunc` from `lighting_glsl.hpp`, texture units 4/10 with 1x1 dummies when off).
  The composite reads `volfog`; disabled = copy. Tests: `test_volfog.cpp` (unit),
  `gl_smoke_volfog.cpp` (gl_context); screenshot `examples/features --scene volfog`;
  tutorial 40 (en + de).
- F38 — heightmap terrain (`render/terrain.hpp`): `render::HeightmapTerrain` builds a
  landscape mesh from a heightmap (float grid or grayscale `procedural::Image`) — grid
  mesh with finite-difference normals, height/slope vertex coloring (low→high, steep→rock),
  texturing UVs, +Y CCW winding; `heightAt(x, z)` gives bilinear world-space heights for
  placing objects. Free helpers: `heightmapSample()` (float grid + Image),
  `heightmapTerrainData()` (raw `MeshData`), and `procedural::heightmap(w, h, seed, ...)`
  as a deterministic seeded fBm heightmap source. Tests: `test_terrain.cpp` (unit),
  `gl_smoke_terrain.cpp` (gl_context); screenshot `examples/features --scene heightmap`;
  tutorial 41 (en + de).
- F39 — backward compatibility via capability detection: `render::effectSupported()`
  (render/effects.hpp) is a pure, unit-tested mapping from (GL version, bindless, compute)
  to feature support; `gl::Features` gained `textureArrays` + `bindlessTextures`. Both
  renderers capture `gl::queryDeviceInfo()` at `create()` and clear unsupported effect
  flags in `render()` (`applyCapabilities()`, one-time `warnUnsupported()` warning; the IBL
  environment is dropped the same way) — features are simply not used when the GPU cannot
  run them. Tests: `test_effects.cpp` (unit), `gl_smoke_effects.cpp` (gl_context).
- F40 — uniform effect toggle API on `DeferredRenderer` AND `ForwardRenderer`:
  `render::Effect` enum + `setEffectEnabled()` / `effectEnabled()` (requested AND
  supported) / `setAllEffects()` / `effectSupported()`; the existing public fields stay
  valid and are routed through the same gating; `DeferredRenderer` gained `bloomEnabled`.
  Tutorial 42 (en + de).
- F41 — level of detail: `render::LodMesh` (render/lod.hpp) holds the detail levels +
  ascending switch distances (`selectLevel`/`select`, `defaultDistances()` screen-space
  heuristic, `setDistances()`); all pipelines resolve `DrawItem::lod` per item by camera
  distance (`resolveLodMesh()` in the deferred G-buffer, forward and both shadow passes);
  both renderers expose `lodEnabled` (also `Effect::Lod`, always supported — CPU-side) and
  `lastLodLevel()`; `terrainLods()` builds a multi-resolution terrain LodMesh from a
  heightmap. Tests: `test_lod.cpp` (unit), `gl_smoke_lod.cpp` (gl_context); screenshot
  `examples/features --scene lod`; tutorial 43 (en + de).
- F42 — post-processing for the forward renderer: new `render::PostChain`
  (render/post_chain.hpp) runs a RenderGraph over any HDR input (TAA → DoF → volumetric
  fog → bloom → god rays → ACES composite into an LDR target); DoF/vol fog reconstruct
  world positions from the depth texture, so no G-buffer is needed (SSAO/SSR remain
  deferred-only). `ForwardRenderer::enablePostFX()` switches to an HDR forward pass +
  post chain (off by default — the old direct-LDR path is unchanged), `postChain()` exposes
  the config, post effects are part of the F40 `Effect` toggle API and F39-gated.
  Shared post shaders moved to `src/render/postfx_glsl.hpp` (used by both chains).
  `examples/forward --fx` renders a post-FX screenshot. Test: `gl_smoke_forward_fx.cpp`
  (gl_context). Tutorial 44 (en + de).
- F45 — shadow kit (building blocks for advanced shadow techniques, NOT wired into the
  renderers): `render::ShadowTarget` (`render/shadow_kit.hpp`, PIMPL) — generic depth
  target in 2D / 2D-array / cube geometry with an optional RGBA32F moments attachment
  for VSM; `render::CubeShadowMap` (6-face cube map for one point light) and
  `render::ShadowAtlas` (one array layer per shadow-casting light); CPU helpers
  `pointLightFaceVPs()`, `snapLightVPToTexels()` (cascade stabilization) and the
  deterministic sample-pattern generators `hemisphereKernel()` / `poissonDisk()`;
  public composable GLSL in `render/shadow_glsl.hpp` (`kSkDepthVert/kSkDepthFrag/
  kSkMomentsFrag` depth passes, `kSkUniforms + kSkFuncs`: poisson PCF, PCSS blocker
  search + penumbra filter, VSM Chebyshev, cube sampling, cascade cross-fade,
  slope/normal-offset bias, screen-space contact-shadow raymarch). `ShadowMap` and
  `CascadeShadowMap` are now thin wrappers over `ShadowTarget` (additive
  `moments` create-flag, `momentsTextureId()`, `CascadeShadowMap::snapToTexels`);
  public API unchanged otherwise. Tests: `test_shadow_kit.cpp` (unit) +
  `gl_smoke_shadow_kit.cpp` (gl_context). Tutorial 45 (en + de).
- F46 — DeferredRenderer on top of the shadow kit: `shadowFilter` (`ShadowFilter`:
  Pcf3x3 = legacy default, PoissonPcf, Pcss, Vsm — VSM auto-creates the moments
  attachments via `syncShadowTargets()`), `shadowSnapToTexels`, `shadowCascadeBlend`
  (cross-fade near cascade splits), `shadowLightSize`/`shadowMinVariance`,
  `enablePointShadow(lightIndex, size)` (cube shadow for one point light via
  `CubeShadowMap`), and screen-space `contactShadowsEnabled` (raymarched in the
  lighting pass against a sampleable G-buffer depth texture —
  `DeferredPipeline::ensureSampleableDepth()`, non-MSAA only). New `SceneView` fields
  carry the config; the deferred lighting shader is assembled with
  `FUHGL_SHADOW_KIT` (`kShadowKitUniforms + kShadowKitFuncs` in `lighting_glsl.hpp`,
  texture units 11–15), the forward pipeline keeps the legacy path. New
  `Effect::PointShadows` / `Effect::ContactShadows` (kEffectCount 16) in the F40
  toggle API; `Camera::zNear()/zFar()` virtuals (defaults 0.1/1000, overridden by the
  built-in cameras). Test: `gl_smoke_deferred_kit.cpp` (gl_context: every filter still
  darkens the shadow blob, snap+blend, point shadow, contact shadows, no GL errors).
  Tutorial 45 (en + de).

### Changed
- All tutorial screenshots re-rendered with restrained, aesthetic effect settings: lower
  bloom/god-ray weights, subtle DoF (strength 9/6/7 instead of 18/10/10), gentler
  volumetric fog densities, softer showcase exposure (1.0). Scenes themselves unchanged.
- Showcase reworked into an organic landscape: noise heightfield terrain with a clearing
  and a pond basin, 40 CSG trees (pine + broadleaf), 22 bushes, 14 rocks, the monolith,
  3000 instanced grass blades (`Mesh::setInstanceData`, F24) and a metallic pond slab
  reflecting the sky via SSR; the renderer now also runs F36 DoF (focus on the monolith)
  and F37 volumetric fog (mode-dependent, shadowed shafts on day/sunset).
  `readme-showcase-{day,sunset,night}.png` re-rendered by the CI `docs` job.
- Screenshots reworked: new `examples/features` renders one deterministic headless PNG
  per feature scene (`--scene noise|pbr|ibl|csm|taa|ssr|culling|bindless|dof|volfog`) for
  tutorials 30–40; the CI `docs` job renders them plus a new `readme-showcase-night.png`.
  `examples/showcase` gained `--mode night` (dark sky, IBL environment baked from a
  gradient cubemap, emissive lamp posts reflected via SSR) and now uses CSM shadows, TAA
  and SSR in all modes (headless renders 8 frames so the TAA history accumulates).
  Tutorials 12, 29–38 (en + de) and both READMEs reference the new images.

## [0.1.0] — initial release

Zero-dependency C++17 OpenGL wrapper + built-in render layer. Highlights:

- Runtime GL loader (`fuhgl::gl::init()`, curated core table GL 1.0–4.6 by name,
  `gl::procAddress()` for anything else, optional GL 4.5 DSA table `gl::dsa()`),
  error handling (`gl::lastError()`, debug output/callbacks, `FUHGL_ASSERT`).
- RAII GL wrappers (PIMPL, movable): `Shader`, `Program` (+ reflection: active
  uniforms/attributes/uniform blocks), `Buffer`, `VertexArray`, `Texture`
  (2D/3D/array/cube/MSAA/buffer), `Sampler`, `Framebuffer`, `Renderbuffer`,
  `UniformBuffer`, `Query`, `Fence`; plus `ProgramPipeline` / `TransformFeedback`.
- Native window + GL context per platform (Win32/WGL, X11/GLX via `dlopen`,
  macOS Cocoa; experimental EGL/Wayland/headless backend as a build option),
  header-only math module, camera controllers (first-person / free / isometric).
- Render layer (`fuhgl/render.hpp`): forward + deferred pipelines and ready-to-use
  `ForwardRenderer` / `DeferredRenderer` with lights (directional/point/spot),
  PCF shadow mapping, SSAO, HDR + bloom + crepuscular god rays, parallax/bump
  mapping, fog, ACES tone mapping; procedural textures & preset materials; CSG
  solids with UV-mapped texturing; instancing; wireframe overlay; bitmap-text/FPS
  overlay. 29 tutorials with CI-rendered screenshots.
- Tests: CPU unit tests (label `unit`) + GL-context smoke tests (label `gl_context`,
  reported as *Skipped* via exit code 77 when no context is available).

[0.1.0]: https://github.com/FuhMhanShu/FuhGLCore/releases/tag/v0.1.0
