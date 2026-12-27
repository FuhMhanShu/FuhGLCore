# 46 — ForwardLook: a richer picture for small GPUs

> 🇩🇪 **Deutsche Version:** [docs/de/tutorials/46-forward-look.md](../../de/tutorials/46-forward-look.md)

**Goal:** sky, haze, colour grading, light from above and soft sun shadows on hardware such as the Raspberry Pi 5
(OpenGL 3.1), where every full-screen pass hurts.

![ForwardLook: sky with clouds, haze, soft shadows](../../images/tutorial-forward-look.png)

```cpp
fuhgl::render::ForwardRenderer renderer;
renderer.create();                       // draws into the window
renderer.enableShadows(1024);

fuhgl::render::ForwardLook look;
look.sky = true;                         // zenith, horizon, toSun, sunColor, clouds
look.skyTint = {1.1f, 1.25f, 1.5f};      // ambient light from above ...
look.groundTint = {0.8f, 0.7f, 0.55f};   // ... and bounced off the ground
look.haze = 0.002f;                      // per metre, takes the colour of the sky
look.grade = true;                       // exposure, contrast, saturation
renderer.setLook(&look);                 // nullptr = the plain picture

// every other frame: only what throws a shadow near the place looked at
renderer.drawShadows(camera, casters, sun, focus, 40.f);
renderer.render(camera, items, width, height);
```

`examples/forward --look --screenshot out.png` renders the picture above.

## How it works

- **No extra passes, no HDR targets.** Haze, grading and light are computed while a surface is drawn; the sky is one triangle
  behind everything, so it only costs the pixels nobody else covered.
- **Cheaper shading.** Lamps are plain diffuse light, only the sun has a highlight. This pays for much of the rest. Use the default
  path (`setLook(nullptr)`) or the deferred renderer for full PBR and image-based light.
- **Shadows** use the comparison of the hardware (`sampler2DShadow`), four filtered taps or one (`shadowTaps`). They fade out at the
  edge of the map.
- **`drawShadows()`** draws the map from a list of your choice and keeps it. Leave out the ground and far things and skip every other
  frame: the map is always read with the matrix it was drawn with, so nothing swims.
- `Effect::Shadows` of the forward renderer is available from OpenGL 3.1 on; all other gates are unchanged.

## Wind and figures

`render::tagSway(mesh, bend)` marks a mesh as a plant (tree about 0.15, bush 0.5, grass 1.5). `look.wind` with `windX`/`windZ` bends it, gusts run
through a wood as waves, and `look.pushes` (position, radius) bends bushes away from up to eight figures. `look.seconds` moves it all. The mark
sits in the texture coordinates: plants can be merged into one mesh, but not textured.

## Test

`gl_smoke_forward_look` checks every part on its own, that a neutral look is as bright as the plain picture, and that turning it off
restores the old one. It also runs with `MESA_GL_VERSION_OVERRIDE=3.1 MESA_GLSL_VERSION_OVERRIDE=140`.
