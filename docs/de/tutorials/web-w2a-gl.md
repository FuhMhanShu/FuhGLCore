# W2a – Das GL-Modul im Browser

[English](../../en/tutorials/web-w2a-gl.md) · [W1b.3](web-w1b-app.md) · [Roadmap](../../ROADMAP.md)

Ab W2a nutzt ein Browser-Build dieselben GL-Wrapper wie der Desktop:
`Shader`, `Program`, `Buffer`, `VertexArray`, `Texture`, `Renderbuffer`,
`Framebuffer`, `Sampler`, State und Sync. `fuhgl::Window` füllt die
Loader-Tabelle, sobald der WebGL-2-Kontext aktiv ist – genau wie die
nativen Fenster. Das Render-Modul (Lichter, Forward-Renderer, Schatten)
folgt in weiteren W2-Schritten.

## Was sich für dich ändert

- **Shader bleiben `#version 330 core`.** `Shader::compile()` wandelt sie in
  GLSL ES 3.00 um (`#version 300 es` plus Standard-Genauigkeiten). Die
  Zeilennummern in Fehlermeldungen bleiben gleich. `FUHGL_GLSL_TARGET=300es`
  erzwingt diesen Dialekt auch auf dem Desktop; die CI übersetzt und rendert
  damit jeden eingebetteten Shader.
- **Frag nach der API-Familie, nicht nur nach der Version.** `gl::api()` liefert
  im Browser `{WebGL, 3.0}`, auf einem GLES-Treiber `{GLES, 3.2}` und auf dem
  Desktop `{DesktopGL, 4.6}`. OpenGL ES 3.0 ist nicht Desktop-GL 3.0, deshalb
  bleibt `gl::version()` die Desktop-Nummer (0.0 unter ES).
- **Prüfe Fähigkeiten, bevor du sie nutzt.** `gl::queryDeviceInfo().features`
  folgt im Browser den ES-Regeln:

| Fähigkeit | WebGL 2 | Ersatzweg |
| --- | --- | --- |
| `compute`, `shaderStorage` | nie | CPU-Weg oder Vertex-/Fragment-Pass |
| `floatRenderTargets` | nur mit `GL_EXT_color_buffer_float` | RGBA8-Ziel |
| `textureReadback` (`glGetTexImage`) | nie | an Framebuffer hängen, `glReadPixels` |
| `bufferMapping` | nie | `setSubData` |
| `polygonMode` | nie | Linien zeichnen |
| `drawIndirect`, `baseVertex` | nie | direkte Draws, verschobene Indizes |
| `instancedArrays`, `samplerObjects`, `textureArrays` | immer | – |

- **Erst binden, dann bearbeiten.** Ohne DSA ändern die Wrapper das *gebundene*
  Objekt: `buffer.bind()` vor `setData()`, `texture.bind()` vor `setImage2D()`,
  `framebuffer.bind()` vor `attachTexture()`. `Framebuffer::attachTexture()`
  nutzt jetzt für 2D-Texturen `glFramebufferTexture2D`, wenn
  `glFramebufferTexture` fehlt (WebGL 2, GLES 3.0, GL 3.1).

```cpp
#include <fuhgl/app.hpp>
#include <fuhgl/gl/info.hpp>
#include <fuhgl/gl/shader.hpp>

app.onInit([](fuhgl::Window&) {
    const auto info = fuhgl::gl::queryDeviceInfo();
    if (info.api.family == fuhgl::gl::ApiFamily::WebGL && !info.features.floatRenderTargets) {
        // RGBA8-Ziel statt RGBA16F verwenden
    }
    fuhgl::Shader vs(fuhgl::Shader::Type::Vertex);
    return vs.compile(kMyVertexShader330); // wird im Browser zu GLSL ES 3.00
});
```

Die Funktionszeiger kommen aus `emscripten_webgl_get_proc_address`. Jeder Aufruf
ist ein indirekter Aufruf; laut Emscripten langsamer und größer als direkte
statische GLES-Aufrufe. Dafür bleibt es ein Code-Weg für alle Plattformen. Ein
späterer W2-Schritt misst die Kosten und kann heiße Pfade auf direkte Aufrufe
umstellen.

## Beispiel und Test

`examples/web_gl` zeichnet drei instanzierte, beleuchtete Würfel in einen
RGBA8-Framebuffer und zeigt ihn im Canvas. Das erste Bild ist ein exaktes
Prüfbild: Es liest vier Pixel über den Framebuffer zurück und vergleicht sie mit
den erwarteten Farben. Außerdem prüft es ein RGBA16F-Ziel mit einem HDR-Wert
(2,5). `tests/web/gl-smoke.mjs` prüft in Chromium: API-Familie WebGL / ES 3.0,
GLSL `300es`, kein Compute, keine SSBOs, kein `glGetTexImage`, Instancing
vorhanden, das Float-Ziel-Ergebnis und die Pixel.

![Chromium: drei beleuchtete, instanzierte Würfel mit dem fuhgl-GL-Modul](../../images/web-gl-module.png)

Echte Aufnahme des lokalen Chromium-Laufs (SwiftShader). Der
Fähigkeitsbericht steht zusätzlich in der Browser-Konsole.

Der erste echte Browser-Lauf fand zwei Fehler, die auf dem Desktop nie auffielen:
`GL_MAX_ELEMENTS_VERTICES/INDICES` hatten falsche Enum-Werte, und
`attachTexture` tat ohne `glFramebufferTexture` still nichts. Beide sind
behoben und durch Tests abgedeckt.
