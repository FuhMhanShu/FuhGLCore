# W2c – The deferred renderer in the browser

[Deutsch](../../de/tutorials/web-w2c-deferred.md) · [W2b](web-w2b-forward.md) · [Roadmap](../../ROADMAP.md)

`DeferredRenderer` runs on WebGL 2 when the browser offers float colour targets
(`GL_EXT_color_buffer_float`, available in current desktop and mobile browsers). Without them the
G-buffer cannot be created; check `gl::queryDeviceInfo().features.floatRenderTargets` and fall back
to `ForwardRenderer` ([W2b](web-w2b-forward.md)).

```cpp
const auto info = fuhgl::gl::queryDeviceInfo();
if (info.features.floatRenderTargets) {
    deferred.create(width, height);
    deferred.enableShadows(1024);
    deferred.enablePointShadow(1, 512); // light index 1 must be a point light
} else {
    forward.create(width, height);      // RGBA8 path, shadows still work
}
```

## Browser test

`examples/web_deferred` runs, with the same scenes and thresholds:

- `gl_smoke_deferred_fx`: G-buffer lighting, sky, SSAO, bloom from an HDR lamp, god rays,
  parallax floor and (new) the point-light cube shadow,
- `gl_smoke_csm`: near and far cascades of the cascaded shadow map, now also with an upper bound
  (the shadow is a blob, not the floor).

`tests/web/deferred-smoke.mjs` checks the values in Chromium and fails on **any WebGL error in the
console**. WebGL drops a draw that desktop GL would execute (for example a framebuffer/texture
feedback loop); the image checks alone did not notice that.

| Check | Browser | Native |
| --- | --- | --- |
| SSAO darker pixels | 663 | 659 |
| CSM near / far | 741 / 31 | 746 / 38 |
| Point-light shadow | 1013 | 1013 |

![Chromium: deferred scene with parallax bricks, SSAO, bloom, sun and point-light shadows](../../images/web-deferred-renderer.png)

Real screenshot of the local Chromium run (SwiftShader).

## Bugs found on the way

- **Feedback loop in the G-buffer pass.** Textures of the previous frame's lighting pass stayed
  bound to units the G-buffer shaders sample. WebGL rejected those draws with
  `GL_INVALID_OPERATION: Feedback loop formed between Framebuffer and active Texture`.
  `DeferredPipeline::renderGBuffer()` now releases units 0..15 first.
- **Point-light shadows had no effect, also on the desktop.** The cube depth pass wrote normal
  (non-linear) perspective depth, the lighting compared it with `length(dir) / far`, so every
  point read as lit. The existing test only checked that the scene stays lit. Cube targets now
  write the linear distance (`kSkCubeDepthFrag`, `kSkCubeMomentsFrag`), and the test checks that
  the shadow darkens a blob.
