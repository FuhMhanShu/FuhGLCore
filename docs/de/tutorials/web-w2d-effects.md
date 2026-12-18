# W2d – IBL, TAA, Tiefenunschärfe und Volumennebel im Browser

[English](../../en/tutorials/web-w2d-effects.md) · [W2c](web-w2c-deferred.md) · [Roadmap](../../ROADMAP.md)

Die übrigen HDR-Effekte laufen auf WebGL 2 mit Float-Farbzielen (`GL_EXT_color_buffer_float`):
der IBL-Bake von `render::Environment`, PBR-Materialien im Forward- und Deferred-Pfad, TAA,
Tiefenunschärfe und Volumennebel (mit CSM-Lichtstrahlen). An der API ändert sich nichts:

```cpp
fuhgl::Texture sky(fuhgl::Texture::Target::Cube);
sky.bind();
for (int f = 0; f < 6; ++f)
    sky.setImageCubeFace(static_cast<fuhgl::Texture::CubeFace>(fuhgl::gl::GL_TEXTURE_CUBE_MAP_POSITIVE_X + f),
                         0, fuhgl::gl::GL_RGB8, 32, fuhgl::gl::GL_RGB, fuhgl::gl::GL_UNSIGNED_BYTE, pixels[f]);
fuhgl::render::Environment env;
env.createFromCubemap(sky, 16, 32, 64); // liest die Seiten zurück, backt auf der CPU, lädt hoch
scene.env = &env;
renderer.taaEnabled = true;
renderer.volFogEnabled = true;
renderer.volFogShadows = true;          // braucht enableCsmShadows()
```

**Quell-Cubemap auf WebGL.** GLES/WebGL haben weder `glGetTexImage` noch
`glGetTexLevelParameteriv`. `Texture` merkt sich jetzt Größe und internes Format von Level 0
(`width()`, `height()`, `depth()`, `internalFormat()`), und `readCubemap()` liest jede Seite über
einen temporären Framebuffer. Die Quellseiten müssen deshalb als Farbziel taugen: RGB8/RGBA8 immer,
RGBA16F/RGBA32F mit Float-Farbzielen. RGB16F/RGB32F lassen sich auf WebGL nicht zurücklesen – dort
RGBA16F verwenden.

## Browser-Test

`examples/web_effects` führt mit denselben Szenen und Schwellen wie die nativen Tests aus:

- `gl_smoke_pbr`: Dielektrikum vs. Metall vs. raues Metall, IBL hellt den Ambient-Anteil auf,
  Deferred-PBR-Beleuchtung, Metallic-Wert im 5. G-Buffer-Attachment (über einen Framebuffer statt
  `glGetTexImage` gelesen),
- `gl_smoke_taa`: kein Jitter ohne TAA, Subpixel-Jitter, erstes Bild mit Alpha 1, Verlauf wird
  eingemischt, Akkumulation stabilisiert sich,
- `gl_smoke_dof`: die ferne Box ist unscharf, die fokussierte nahe bleibt scharf,
- `gl_smoke_volfog`: ferne Pixel ändern sich viel stärker als nahe, kein NaN, `volFogShadows`
  dunkelt den beschatteten Nebel ab.

`tests/web/effects-smoke.mjs` prüft die Werte in Chromium und schlägt bei jedem WebGL-Fehler in
der Konsole fehl.

| Prüfung | Browser | Nativ |
| --- | --- | --- |
| PBR Dielektrikum / Metall / rau / mit IBL | 91 / 255 / 16 / 164 | 91 / 255 / 16 / 164 |
| TAA roh Δ / akkumuliert Δ | 0,0058 / 0,0003 | 0,0057 / 0,0003 |
| DoF Kantenenergie fern aus → an | 0,0237 → 0,0085 | 0,0237 → 0,0085 |
| Volumennebel fern Δ, Strahl aus → an | 0,237, 0,231 → 0,144 | 0,237, 0,232 → 0,143 |

![Chromium: Deferred-PBR-Szene mit IBL, TAA, CSM-Schatten und Volumennebel](../../images/web-effects-renderer.png)

Echter Screenshot des lokalen Chromium-Laufs (SwiftShader).

## Kosten indirekter GL-Aufrufe

Der Loader ruft jede GL-Funktion über einen Zeiger seiner Funktionstabelle auf
(`gl::functions().glUniform1f(...)`); unter Emscripten ist das ein `call_indirect` in die
WebGL-Anbindung. Das Beispiel misst je 200 000 `glUniform1f`-Aufrufe (bester von 3 Läufen):

| Aufruf | Chromium (SwiftShader), ns pro Aufruf |
| --- | --- |
| über `gl::functions()` | 38 |
| direkt `glUniform1f` (statisch gelinkt) | 37 |

Der Unterschied liegt im Rauschen; die Kosten stecken in der JavaScript/WebGL-Anbindung, nicht in
der Indirektion. Die Funktionstabelle bleibt daher auf allen Zielen der einzige Aufrufweg.

## Unterwegs gefundene Fehler

- **`Environment::createFromCubemap()` scheiterte auf WebGL** (`bake failed`): Größenabfrage und
  Rücklesen nutzten Desktop-Aufrufe. Behoben wie oben beschrieben.
- **Feedback-Loop in `ForwardPipeline` mit eigenem Ziel.** Eine noch an Unit 0 gebundene
  Zieltextur (wie nach `texStorage2D()`) wird vom Standard-Shader gesampelt; WebGL verwarf jeden
  Draw. Die Forward-Pipeline gibt nach dem Binden ihres Ziels jetzt die 2D-Units frei – derselbe
  Helfer wie im Deferred-G-Buffer-Pass.
- `gl_smoke_shadow_kit` und `gl_smoke_deferred_kit` fehlten im Label `gl_context`: Sie liefen nie
  in CI und meldeten ohne GL-Kontext einen Fehler statt eines Skips. Beide sind jetzt gelabelt (und
  bestehen mit allen GLSL-Varianten).
