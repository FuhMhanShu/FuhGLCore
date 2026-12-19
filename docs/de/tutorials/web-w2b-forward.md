# W2b – Der Forward-Renderer im Browser

[English](../../en/tutorials/web-w2b-forward.md) · [W2a](web-w2a-gl.md) · [Roadmap](../../ROADMAP.md)

Seit W2b enthält der Browser-Build das Render-Modul: Meshes, Materialien, Lichter, Schattenkarten,
`ForwardRenderer`, `DeferredRenderer`, Post-Kette, Text und Drahtgitter. Derselbe C++-Szenencode
rendert auf dem Desktop und in WebGL 2.

```cpp
fuhgl::render::ForwardRenderer renderer;
renderer.create(width, height);
renderer.enableShadows(1024);
renderer.addLight(fuhgl::render::Light::directional({0.55f, -1.f, 0.3f}, {1.f, 0.9f, 0.75f}, 1.5f));
// jedes Bild
renderer.render(camera, items, width, height);
renderer.blitToScreen();
```

## Welche Effekte im Browser laufen

Renderer fragen einmal `render::effectCaps(gl::queryDeviceInfo())` und lehnen nicht unterstützte
Effekte mit einer Warnung in der Konsole ab (die Szene wird trotzdem gezeichnet):

| Effekt | WebGL 2 |
| --- | --- |
| Schatten, LOD, Gelände | ja (im Browser getestet: Schatten) |
| CSM, Punktlicht-Schatten | erlaubt, noch nicht im Browser getestet |
| Bloom, Lichtstrahlen, TAA, Tiefenschärfe, Volumennebel, IBL, SSAO, SSR, Kontaktschatten | nur mit `GL_EXT_color_buffer_float` (HDR-Ziele) |
| GPU-Culling | nein (Compute-Shader, GLSL 4.30) |
| Bindless-Texturen | nein |

WebGL 2 und GLES 3.0 gelten für die Shader-Effekte als GL 3.3: Jeder eingebettete Shader wird in
der CI als GLSL ES 3.00 übersetzt und gerendert (`FUHGL_GLSL_TARGET=300es`).

## Vom Browser-Test gefundener Fehler

Der erste Browser-Lauf bestand die alten Prüfungen, aber fast der ganze Boden war dunkel
(20 266 „Schatten“-Pixel statt etwa 580 auf dem Desktop). Ursache: Schattenkarten sind
`DEPTH_COMPONENT24`-Texturen mit LINEAR-Filter. GLES 3.0 / WebGL 2 können Tiefentexturen ohne
Vergleichsmodus nicht filtern; die Textur ist unvollständig, jeder Zugriff liefert 0.
`render::shadowTextureFilter()` wählt unter GLES/WebGL jetzt NEAREST (die Shader filtern selbst per
PCF), auch für RGBA32F-Momente ohne `OES_texture_float_linear`. Der native `gl_smoke_forward` und der
Browser-Test prüfen jetzt beide, dass der Schatten ein Fleck ist und nicht der ganze Boden.

## Beispiel und Test

`examples/web_forward` führt zuerst die Prüfungen von `gl_smoke_forward` mit derselben Szene und
denselben Schwellen aus (beleuchteter Boden, Schattenfleck aus dem automatischen Schattenpass,
Nebel) und zeigt die Szene danach mit kreisender Kamera. `tests/web/forward-smoke.mjs` prüft in
Chromium die Werte sowie, dass keine GL-Fehler, abgeschalteten Effekte und WebGL-Warnungen auftreten.

![Chromium: ForwardRenderer mit gerichtetem Licht, Schattenkarte und zwei Quadern](../../images/web-forward-renderer.png)

Echte Aufnahme des lokalen Chromium-Laufs (SwiftShader): 572 Schattenpixel im Browser,
585 im nativen Test.
