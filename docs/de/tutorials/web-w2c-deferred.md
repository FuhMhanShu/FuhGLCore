# W2c – Der Deferred-Renderer im Browser

[English](../../en/tutorials/web-w2c-deferred.md) · [W2b](web-w2b-forward.md) · [Roadmap](../../ROADMAP.md)

`DeferredRenderer` läuft in WebGL 2, wenn der Browser Float-Farbziele anbietet
(`GL_EXT_color_buffer_float`, in aktuellen Desktop- und Mobil-Browsern vorhanden). Ohne sie lässt
sich der G-Buffer nicht anlegen; prüfe `gl::queryDeviceInfo().features.floatRenderTargets` und
weiche auf `ForwardRenderer` aus ([W2b](web-w2b-forward.md)).

```cpp
const auto info = fuhgl::gl::queryDeviceInfo();
if (info.features.floatRenderTargets) {
    deferred.create(width, height);
    deferred.enableShadows(1024);
    deferred.enablePointShadow(1, 512); // Licht Nr. 1 muss ein Punktlicht sein
} else {
    forward.create(width, height);      // RGBA8-Weg, Schatten funktionieren trotzdem
}
```

## Browser-Test

`examples/web_deferred` führt mit denselben Szenen und Schwellen aus:

- `gl_smoke_deferred_fx`: G-Buffer-Beleuchtung, Himmel, SSAO, Bloom einer HDR-Lampe,
  Lichtstrahlen, Parallax-Boden und (neu) den Punktlicht-Würfelschatten,
- `gl_smoke_csm`: nahe und ferne Kaskade der Kaskaden-Schattenkarte, jetzt auch mit Obergrenze
  (der Schatten ist ein Fleck, nicht der Boden).

`tests/web/deferred-smoke.mjs` prüft die Werte in Chromium und schlägt bei **jedem WebGL-Fehler in
der Konsole** fehl. WebGL verwirft einen Draw, den Desktop-GL ausführen würde (z. B. bei einer
Framebuffer-/Textur-Rückkopplung); die Bildprüfungen allein haben das nicht bemerkt.

| Prüfung | Browser | Nativ |
| --- | --- | --- |
| SSAO, dunklere Pixel | 663 | 659 |
| CSM nah / fern | 741 / 31 | 746 / 38 |
| Punktlicht-Schatten | 1013 | 1013 |

![Chromium: Deferred-Szene mit Parallax-Ziegeln, SSAO, Bloom, Sonne und Punktlicht-Schatten](../../images/web-deferred-renderer.png)

Echte Aufnahme des lokalen Chromium-Laufs (SwiftShader).

## Unterwegs gefundene Fehler

- **Rückkopplung im G-Buffer-Pass.** Texturen aus dem Lighting-Pass des vorherigen Bildes blieben
  an Einheiten gebunden, die die G-Buffer-Shader abtasten. WebGL lehnte diese Draws mit
  `GL_INVALID_OPERATION: Feedback loop formed between Framebuffer and active Texture` ab.
  `DeferredPipeline::renderGBuffer()` gibt jetzt zuerst die Einheiten 0..15 frei.
- **Punktlicht-Schatten wirkten nicht, auch auf dem Desktop.** Der Würfel-Tiefenpass schrieb normale
  (nichtlineare) perspektivische Tiefe, die Beleuchtung verglich sie mit `length(dir) / far` – jeder
  Punkt galt als beleuchtet. Der vorhandene Test prüfte nur, dass die Szene hell bleibt.
  Würfel-Ziele schreiben jetzt die lineare Entfernung (`kSkCubeDepthFrag`, `kSkCubeMomentsFrag`),
  und der Test prüft, dass der Schatten einen Fleck verdunkelt.
