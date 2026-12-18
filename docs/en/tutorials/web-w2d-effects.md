# W2d – IBL, TAA, depth of field and volumetric fog in the browser

[Deutsch](../../de/tutorials/web-w2d-effects.md) · [W2c](web-w2c-deferred.md) · [Roadmap](../../ROADMAP.md)

The remaining HDR effects run on WebGL 2 with float colour targets (`GL_EXT_color_buffer_float`):
the IBL bake of `render::Environment`, PBR materials in the forward and deferred pipelines, TAA,
depth of field and volumetric fog (with CSM light shafts). Nothing changes in the API:

```cpp
fuhgl::Texture sky(fuhgl::Texture::Target::Cube);
sky.bind();
for (int f = 0; f < 6; ++f)
    sky.setImageCubeFace(static_cast<fuhgl::Texture::CubeFace>(fuhgl::gl::GL_TEXTURE_CUBE_MAP_POSITIVE_X + f),
                         0, fuhgl::gl::GL_RGB8, 32, fuhgl::gl::GL_RGB, fuhgl::gl::GL_UNSIGNED_BYTE, pixels[f]);
fuhgl::render::Environment env;
env.createFromCubemap(sky, 16, 32, 64); // reads the faces back, bakes on the CPU, uploads
scene.env = &env;
renderer.taaEnabled = true;
renderer.volFogEnabled = true;
renderer.volFogShadows = true;          // needs enableCsmShadows()
```

**Source cubemap on WebGL.** There is no `glGetTexImage` or `glGetTexLevelParameteriv` on
GLES/WebGL. `Texture` now remembers the level-0 size and internal format it was given
(`width()`, `height()`, `depth()`, `internalFormat()`), and `readCubemap()` reads each face through a
temporary framebuffer. The source faces must therefore be colour-renderable: RGB8/RGBA8 always,
RGBA16F/RGBA32F with float colour targets. RGB16F/RGB32F sources cannot be read back on WebGL –
use RGBA16F there.

## Browser test

`examples/web_effects` runs, with the same scenes and thresholds as the native tests:

- `gl_smoke_pbr`: dielectric vs. metal vs. rough metal, IBL brightens the ambient term, deferred
  PBR lighting, metallic value in the 5th G-buffer attachment (read through a framebuffer instead
  of `glGetTexImage`),
- `gl_smoke_taa`: no jitter with TAA off, subpixel jitter, first frame with alpha 1, history
  blended in, accumulation stabilises,
- `gl_smoke_dof`: the far box is blurred, the focused near box stays sharp,
- `gl_smoke_volfog`: far pixels change much more than near ones, no NaN, `volFogShadows` darkens
  the shadowed fog.

`tests/web/effects-smoke.mjs` checks the values in Chromium and fails on any WebGL console error.

| Check | Browser | Native |
| --- | --- | --- |
| PBR dielectric / metal / rough / with IBL | 91 / 255 / 16 / 164 | 91 / 255 / 16 / 164 |
| TAA raw Δ / accumulated Δ | 0.0058 / 0.0003 | 0.0057 / 0.0003 |
| DoF far edge energy off → on | 0.0237 → 0.0085 | 0.0237 → 0.0085 |
| Volfog far Δ, shaft off → on | 0.237, 0.231 → 0.144 | 0.237, 0.232 → 0.143 |

![Chromium: deferred PBR scene with IBL, TAA, CSM shadows and volumetric fog](../../images/web-effects-renderer.png)

Real screenshot of the local Chromium run (SwiftShader).

## Cost of indirect GL calls

The loader calls every GL function through a pointer of its function table
(`gl::functions().glUniform1f(...)`); on Emscripten that is a `call_indirect` into the WebGL
binding. The example measures 200 000 `glUniform1f` calls each way (best of 3):

| Call | Chromium (SwiftShader), ns per call |
| --- | --- |
| through `gl::functions()` | 38 |
| direct `glUniform1f` (statically linked) | 37 |

The difference is within the noise; the cost is the JavaScript/WebGL binding, not the indirection.
The function table therefore stays the only call path on all targets.

## Bugs found on the way

- **`Environment::createFromCubemap()` failed on WebGL** (`bake failed`): the size query and the
  readback used desktop-only calls. Fixed as described above.
- **Feedback loop in `ForwardPipeline` with its own target.** A target texture still bound to
  unit 0 (as after `texStorage2D()`) is sampled by the default shader; WebGL dropped every draw.
  The forward pipeline now releases the 2D texture units after binding its target, the same helper
  the deferred G-buffer pass uses.
- `gl_smoke_shadow_kit` and `gl_smoke_deferred_kit` were missing from the `gl_context` label: they
  never ran in CI and reported a failure instead of a skip without a GL context. Both are labelled
  now (and pass with all GLSL variants).
