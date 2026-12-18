# W2a – The GL module in the browser

[Deutsch](../../de/tutorials/web-w2a-gl.md) · [W1b.3](web-w1b-app.md) · [Roadmap](../../ROADMAP.md)

From W2a on, a browser build uses the same GL wrappers as the desktop:
`Shader`, `Program`, `Buffer`, `VertexArray`, `Texture`, `Renderbuffer`,
`Framebuffer`, `Sampler`, state and sync. `fuhgl::Window` fills the loader
table as soon as the WebGL 2 context is current, exactly like the native
windows. The render module (lights, forward renderer, shadows) follows in
later W2 slices.

## What changes for you

- **Shaders stay `#version 330 core`.** `Shader::compile()` converts them to
  GLSL ES 3.00 (`#version 300 es` plus default precisions). Line numbers in
  compile errors stay the same. `FUHGL_GLSL_TARGET=300es` forces this dialect
  on the desktop too; the CI compiles and renders every embedded shader with it.
- **Ask for the API family, not only the version.** `gl::api()` returns
  `{WebGL, 3.0}` in a browser, `{GLES, 3.2}` on a GLES driver and
  `{DesktopGL, 4.6}` on the desktop. OpenGL ES 3.0 is not desktop GL 3.0, so
  `gl::version()` stays the desktop number (0.0 on ES).
- **Check features before you use them.** `gl::queryDeviceInfo().features`
  now follows the ES rules in a browser:

| Feature | WebGL 2 | Fallback |
| --- | --- | --- |
| `compute`, `shaderStorage` | never | CPU path or vertex/fragment pass |
| `floatRenderTargets` | only with `GL_EXT_color_buffer_float` | RGBA8 target |
| `textureReadback` (`glGetTexImage`) | never | attach to a framebuffer, `glReadPixels` |
| `bufferMapping` | never | `setSubData` |
| `polygonMode` | never | draw lines |
| `drawIndirect`, `baseVertex` | never | direct draws, rebased indices |
| `instancedArrays`, `samplerObjects`, `textureArrays` | always | – |

- **Bind, then edit.** Without DSA, the wrappers change the *bound* object:
  call `buffer.bind()` before `setData()`, `texture.bind()` before
  `setImage2D()`, `framebuffer.bind()` before `attachTexture()`.
  `Framebuffer::attachTexture()` now falls back to `glFramebufferTexture2D`
  for 2D textures when `glFramebufferTexture` is missing (WebGL 2, GLES 3.0, GL 3.1).

```cpp
#include <fuhgl/app.hpp>
#include <fuhgl/gl/info.hpp>
#include <fuhgl/gl/shader.hpp>

app.onInit([](fuhgl::Window&) {
    const auto info = fuhgl::gl::queryDeviceInfo();
    if (info.api.family == fuhgl::gl::ApiFamily::WebGL && !info.features.floatRenderTargets) {
        // use an RGBA8 target instead of RGBA16F
    }
    fuhgl::Shader vs(fuhgl::Shader::Type::Vertex);
    return vs.compile(kMyVertexShader330); // becomes GLSL ES 3.00 in the browser
});
```

Function pointers come from `emscripten_webgl_get_proc_address`. Each call is
one indirect call; Emscripten documents this as slower and larger than direct
static GLES calls. It keeps one code path for all platforms. A later W2 slice
measures the cost and can switch hot paths to direct calls.

## Example and test

`examples/web_gl` draws three instanced, lit cubes into an RGBA8 framebuffer
and shows it on the canvas. The first frame is an exact check frame: it reads
four pixels back through the framebuffer and compares them with the expected
colours. It also probes an RGBA16F target with an HDR clear value (2.5).
`tests/web/gl-smoke.mjs` checks in Chromium: API family WebGL / ES 3.0,
GLSL `300es`, no compute, no SSBO, no `glGetTexImage`, instancing present,
the float-target result and the pixels.

![Chromium: three lit, instanced cubes rendered with the fuhgl GL module](../../images/web-gl-module.png)

Real screenshot of the local Chromium run (SwiftShader). The
capability report is also printed to the browser console.

The first real browser run found two bugs that the desktop never showed:
`GL_MAX_ELEMENTS_VERTICES/INDICES` had wrong enum values, and
`attachTexture` silently did nothing without `glFramebufferTexture`.
Both are fixed and covered by tests.
