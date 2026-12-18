# W2b – The forward renderer in the browser

[Deutsch](../../de/tutorials/web-w2b-forward.md) · [W2a](web-w2a-gl.md) · [Roadmap](../../ROADMAP.md)

Since W2b the browser build contains the render module: meshes, materials, lights, shadow maps,
`ForwardRenderer`, `DeferredRenderer`, post chain, text and wireframe. The same C++ scene code
renders on the desktop and on WebGL 2.

```cpp
fuhgl::render::ForwardRenderer renderer;
renderer.create(width, height);
renderer.enableShadows(1024);
renderer.addLight(fuhgl::render::Light::directional({0.55f, -1.f, 0.3f}, {1.f, 0.9f, 0.75f}, 1.5f));
// every frame
renderer.render(camera, items, width, height);
renderer.blitToScreen();
```

## Which effects run in the browser

Renderers ask `render::effectCaps(gl::queryDeviceInfo())` once and refuse unsupported effects
with a console warning (the scene still renders):

| Effect | WebGL 2 |
| --- | --- |
| Shadows, LOD, terrain | yes (browser-tested: shadows) |
| CSM, point shadows | allowed, not yet browser-tested |
| Bloom, god rays, TAA, DoF, volumetric fog, IBL, SSAO, SSR, contact shadows | only with `GL_EXT_color_buffer_float` (HDR targets) |
| GPU culling | no (compute shader, GLSL 4.30) |
| Bindless textures | no |

WebGL 2 and GLES 3.0 count as GL 3.3 for the shader-based effects: every embedded shader is
compiled and rendered as GLSL ES 3.00 in CI (`FUHGL_GLSL_TARGET=300es`).

## Bug found by the browser test

The first browser run passed the old checks, but almost the whole floor was dark
(20 266 "shadow" pixels instead of about 580 on the desktop). Cause: shadow maps are
`DEPTH_COMPONENT24` textures with a LINEAR filter. GLES 3.0 / WebGL 2 cannot filter depth
textures without compare mode; the texture is incomplete and every sample reads 0.
`render::shadowTextureFilter()` now picks NEAREST on GLES/WebGL (the shaders filter with PCF
themselves), also for RGBA32F moments without `OES_texture_float_linear`. Both the native
`gl_smoke_forward` and the browser test now check that the shadow is a blob, not the floor.

## Example and test

`examples/web_forward` first runs the checks of `gl_smoke_forward` with the same scene and
thresholds (lit floor, shadow blob from the automatic shadow pass, fog), then shows the scene with
an orbiting camera. `tests/web/forward-smoke.mjs` checks the values, the absence of GL errors,
disabled effects and WebGL warnings in Chromium.

![Chromium: ForwardRenderer with a directional light, shadow map and two boxes](../../images/web-forward-renderer.png)

Real screenshot of the local Chromium run (SwiftShader): 572 shadow pixels in the browser,
585 in the native test.
