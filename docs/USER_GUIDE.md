# FuhGLCore — User Guide (descriptive)

This is the *descriptive* part of the documentation: what FuhGLCore does and how to use
it. For architecture, build internals and CI see [DEVELOPMENT.md](DEVELOPMENT.md).
Step-by-step examples live in [tutorials/](en/tutorials/README.md)
(🇩🇪 German translation: [docs/de/tutorials/](de/tutorials/README.md)).

## Mental model

FuhGLCore is a thin layer over OpenGL, not a framework. You own the render loop; the
library gives you safe, modern-C++ handles for GL objects:

1. **Create a window/context** — `fuhgl::Window::create()` opens a native window and a
   GL context (3.3 core by default) and calls `gl::init()` for you.
   ([tutorial 01](en/tutorials/01-window-and-first-triangle.md))
2. **Create GL objects** — RAII classes (`Shader`, `Program`, `Buffer`, …) create,
   use and destroy GL objects; move-only, no leaks.
3. **Render** — thin `fuhgl::gl::*` functions for state and draw calls; math types for
   matrices; cameras for view/projection.

![first triangle](images/tutorial-first-triangle.png)

## Features at a glance

| Feature | Entry point | Tutorial |
|---|---|---|
| Native window + GL context | `fuhgl::Window` | [01](en/tutorials/01-window-and-first-triangle.md) |
| Text input, clipboard, cursor shapes, file drop | `Window::setCharCallback()`, `setClipboardText()`, `setDropCallback()` | [01](en/tutorials/01-window-and-first-triangle.md) |
| Relative pointer capture | `Window::setPointerLocked()`, `setRelativeCursorCallback()` | See below |
| Fullscreen | `Window::setFullscreen()`, `fullscreen()`; the new size arrives in the resize callback | [01](en/tutorials/01-window-and-first-triangle.md) |
| Gamepads on Windows, Linux, macOS | `fuhgl::Gamepads::poll()`, `padStick()` (F59) | — |
| Framework entry point (window + loop + delta-time) | `fuhgl::App` (F55) | [Raspberry Pi guide](RASPBERRY_PI.md) |
| Platform auto-detection + presets (Pi/Desktop/Headless) | `fuhgl::detectPlatformProfile()` (F54) | [Raspberry Pi guide](RASPBERRY_PI.md) |
| GLES context path (EGL backend) | `WindowHints::api = GlApi::Gles` (F56) | [Raspberry Pi guide](RASPBERRY_PI.md) |
| Fluent scene builder | `render::SceneBuilder` (F57) | — |
| Shaders / programs (+ GLSL `#include`) | `Shader`, `Program` | [02](en/tutorials/02-shaders-programs-includes.md) |
| Vertex buffers / VAOs | `Buffer`, `VertexArray` | [03](en/tutorials/03-buffers-and-vao.md) |
| Textures 2D/3D/array/cube + samplers | `Texture`, `Sampler` | [04](en/tutorials/04-textures-and-samplers.md) |
| Framebuffers, MSAA resolve | `Framebuffer`, `Renderbuffer` | [05](en/tutorials/05-framebuffers-and-msaa.md) |
| Skybox | `fuhgl::Skybox` | [06](en/tutorials/06-skybox.md) |
| Cameras, frustum culling, picking | `FirstPersonCamera` …, `math::Frustum` | [07](en/tutorials/07-cameras-frustum-picking.md) |
| Quaternions & seeded gradient noise (Perlin / fBm) | `math::Quat`, `math::Noise` | [30](en/tutorials/30-math-quaternions-noise.md) |
| Uniform buffer objects | `UniformBuffer` | [08](en/tutorials/08-uniform-buffers.md) |
| Compute shaders | `gl::dispatchCompute` | [09](en/tutorials/09-compute-shaders.md) |
| GPU timing / fences | `Query`, `Fence` | [10](en/tutorials/10-queries-and-sync.md) |
| GL 4.5 DSA fast path (72 entries) | `gl::dsa()`, `gl::hasDsa()`, `gl::dsaFunctionNames()` | [11](en/tutorials/11-dsa.md) |
| Headless rendering + screenshots | EGL backend, `examples/screenshot` | [12](en/tutorials/12-headless-rendering-and-screenshots.md) |
| Render pipelines: forward & deferred | `fuhgl::render::ForwardPipeline`, `DeferredPipeline` | [13](en/tutorials/13-render-pipelines.md) |
| Device info & capabilities | `gl::queryDeviceInfo()` | [14](en/tutorials/14-device-info-and-capabilities.md) |
| Buffer streaming / copies / readback | `Buffer::mapRange()`, `gl::copyBufferSubData()` | [15](en/tutorials/15-buffer-streaming-and-copies.md) |
| Texture upload/readback/compressed, compute images | `Texture::compressedImage2D()`, `gl::bindImageTexture()` | [16](en/tutorials/16-textures-images-and-compute-io.md) |
| Procedural textures & predefined materials | `render::procedural::voronoi()`, `render::materials::matte/textured/emissive` | [17](en/tutorials/17-procedural-textures-and-materials.md) |
| Solids & CSG (bodies + boolean ops), textured via UV modes | `render::Solid`, `makeCube(...) - makeSphere(...)`, `buildMesh(res, color, render::SolidUv::Spherical)` | [18](en/tutorials/18-solids-and-csg.md) |
| GL state, batching, debug labels, image ops | `gl::stencilOp()`, `gl::multiDrawElements()`, `gl::objectLabel()`, … | [19](en/tutorials/19-state-batching-and-debug.md) |
| Lights: directional / point / spot | `render::Light::directional/point/spot()`, `SceneView::lights` | [20](en/tutorials/20-lights.md) |
| Shadow mapping (depth pass + PCF) | `render::ShadowMap`, `render::lightViewProj()`, `SceneView::shadowMap` | [21](en/tutorials/21-shadows.md) |
| Cascaded shadow maps (CSM, depth texture array) | `render::CascadeShadowMap`, `enableCsmShadows()`, `SceneView::cascades` | [33](en/tutorials/33-cascaded-shadow-maps.md) |
| Render graph (declarative passes, auto-ordered) | `render::RenderGraph`, `DeferredRenderer::postGraph()` | [34](en/tutorials/34-render-graph.md) |
| Temporal anti-aliasing (Halton jitter + history) | `DeferredRenderer::taaEnabled`, `SceneView::jitter` | [35](en/tutorials/35-taa.md) |
| Screen-space reflections | `DeferredRenderer::ssrEnabled` | [36](en/tutorials/36-ssr.md) |
| GPU culling + indirect draw (GL 4.3 compute) | `render::GpuCuller`, `Mesh::boundingSphere()` | [37](en/tutorials/37-gpu-culling-indirect.md) |
| Bindless textures (GL_ARB_bindless_texture) | `gl::ext::BindlessTexture`, `gl::ext::setUniformHandle()` | [38](en/tutorials/38-bindless-textures.md) |
| Depth of field (bokeh, focus plane + CoC) | `DeferredRenderer::dofEnabled`, `dofFocusDist/Range/Strength` | [39](en/tutorials/39-dof.md) |
| Volumetric fog / light shafts (raymarched) | `DeferredRenderer::volFogEnabled`, `volFogDensity/Color/Anisotropy/Shadows` | [40](en/tutorials/40-volfog.md) |
| Heightmap terrain (landscape from a heightmap) | `render::HeightmapTerrain`, `procedural::heightmap()` | [41](en/tutorials/41-heightmap-terrain.md) |
| Effect toggles + GPU capability fallback | `setEffectEnabled(Effect, bool)`, `effectEnabled()`, `effectSupported()`, `setAllEffects()` on both renderers | [42](en/tutorials/42-effects-capabilities.md) |
| Level of detail (per-item, distance-based) | `render::LodMesh`, `DrawItem::lod`, `renderer.lodEnabled` | [43](en/tutorials/43-lod.md) |
| Forward renderer post FX (bloom/rays/TAA/DoF/vol fog) | `ForwardRenderer::enablePostFX()`, `postChain()` | [44](en/tutorials/44-forward-postfx.md) |
| Shadow kit: 2D/array/cube depth targets, VSM moments, cube + atlas maps, texel snapping, GLSL sampling kit (PCSS/VSM/contact shadows) | `render::ShadowTarget`, `render::CubeShadowMap`, `render::ShadowAtlas`, `snapLightVPToTexels()`, `render/shadow_glsl.hpp` | [45](en/tutorials/45-shadow-kit.md) |
| Deferred advanced shadows: filter modes (poisson/PCSS/VSM), cascade snap+blend, point-light cube shadow, contact shadows | `DeferredRenderer::shadowFilter`, `shadowSnapToTexels`, `shadowCascadeBlend`, `enablePointShadow()`, `contactShadowsEnabled` | [45](en/tutorials/45-shadow-kit.md) |
| PBR materials (metallic-roughness, GGX) | `materials::pbr(...)`, `Material::metallic/roughness/ao` | [31](en/tutorials/31-pbr-materials.md) |
| IBL environment (irradiance / prefilter / BRDF LUT) | `render::Environment`, `SceneView::env` | [32](en/tutorials/32-ibl-environment.md) |
| Sky, haze, colours and light from above for small GPUs, shadows on demand | `render::ForwardLook`, `ForwardRenderer::setLook()`, `drawShadows()` | [46](en/tutorials/46-forward-look.md) |
| Default forward renderer | `render::ForwardRenderer` (lights + auto shadows + fog) | [22](en/tutorials/22-forward-renderer.md) |
| Default deferred renderer + post FX | `render::DeferredRenderer` (SSAO, HDR, bloom, god rays, parallax/bump, ACES) | [23](en/tutorials/23-deferred-renderer-postfx.md) |
| Text & FPS overlay (bitmap font HUD) | `render::TextRenderer`, `render::FpsCounter` | [24](en/tutorials/24-text-and-fps-overlay.md) |
| Wireframe (solids + bounding boxes) | `render::Wireframe` (`addSolid`/`addBoundingBox`/`addMesh`) | [25](en/tutorials/25-wireframe-solids-and-bounding-boxes.md) |
| Program pipelines / transform feedback (P3) | `gl::ProgramPipeline`, `gl::TransformFeedback`, `Program::setTransformFeedbackVaryings` | [26](en/tutorials/26-program-pipelines-transform-feedback-binaries.md) |
| Program reflection (uniforms/attributes/UBOs) | `Program::activeUniforms()`, `activeAttributes()`, `uniformBlocks()` | [27](en/tutorials/27-program-reflection.md) |
| Instancing (one draw call per mesh, many copies) | `Mesh::setInstanceData(models, n)`, `updateInstanceData()`, `instanceCount()` | [28](en/tutorials/28-instancing.md) |
| Showcase scene (README hero images) | `examples/showcase` — DeferredRenderer landscape, day/sunset | [29](en/tutorials/29-showcase-scene.md) |

![deferred rendering](images/tutorial-deferred.png)

![isometric skybox](images/tutorial-isometric-skybox.png)

## Worn surfaces

A forward-lit mesh can thin out along its own texture, for old roads, walls or carpets. No extra shader, map or
blending: a vertex colour with **blue below -0.5** (use -1) switches it on.

| Channel | Meaning |
| --- | --- |
| red | brightness, takes the place of the vertex colour |
| green | how much is left, 0..1; low values keep only what is bright in the texture (the stones, not the joints) |
| blue | -1 |

The texture's brightness also bends the normal (bump mapping without a normal map; with `ForwardLook::relief` the
maps of the material take over). Pixels are discarded, so
draw the surface a little above the ground that shows through. All other meshes look as before.

## Relief on small GPUs

`ForwardLook::relief = 60.f` shows the normal and height maps of built-in materials up to 60 m from the eye, fading out: the
normal map bends the light, the height map shifts the texture by one parallax step (`Material::parallaxScale`). No tangents are
needed, only texture coordinates. 0 (the default) costs nothing. The deferred renderer marches through many layers instead.

## Error handling

No exceptions: fallible operations return `bool` and expose an info log
(`Shader::compile` → `infoLog()`). `gl::lastError()` wraps `glGetError`, and
`gl::setDebugCallback(...)` forwards GL 4.3/`KHR_debug` messages to your callback.
In debug builds `FUHGL_ASSERT(cond)` aborts on programmer errors.

## Platforms

Windows (WGL), Linux (X11/GLX by default; EGL backend with Wayland or surfaceless via
`-DFUHGL_LINUX_BACKEND=EGL`), macOS (Cocoa). Baseline GL 3.3 core; up to 4.6 loaded
opportunistically.

### Relative pointer capture (desktop)

For first-person controls, use `setRelativeCursorCallback` and explicitly call
`setPointerLocked(true)` after the player enters mouse-look with a focused
window. Check the returned value and `pointerLocked()`; never assume capture
succeeded. Call `setPointerLocked(false)` when showing menus or leaving play.
Normal absolute cursor events are suppressed only while capture is active; a
relative delta is positive right/down. Mouse buttons and scrolling are unchanged.

- X11 and Win32 hide/confine the cursor, sample displacement once per
  `pollEvents()`, and recenter. These are accelerated cursor deltas, not raw
  hardware counts; large movements can be clipped between polls. Window
  geometry changes can release capture.
- Cocoa hides and disconnects the cursor from physical mouse movement, using
  native event deltas.
- Desktop capture releases on focus loss, close or destroy and is never
  automatically restored. Wayland/EGL, surfaceless and browser backends
  currently reject capture; disabling succeeds harmlessly on all backends.
- Use only from the window thread. Callers should provide a visible indication
  and a way to leave mouse-look (e.g. Escape).

The Linux Xvfb integration test checks capture, relative direction, suppression
of absolute events, focus-loss release and explicit reacquisition. The CPU
test checks the inactive-window contract without a display.
