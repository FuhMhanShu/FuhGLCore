# W0 – erster WebGL-2-/WebAssembly-Prototyp

[English](../../en/tutorials/web-w0-spike.md) · [Web-Roadmap](../../ROADMAP.md)

Der W0-Prototyp kompiliert ein C++17-Dreieck und die vorhandene
FuhGLCore-Matrixmathematik nach WebAssembly. WebGL 2 erzeugt einen echten
Grafikkontext, nutzt GLSL ES 300 und zeichnet über VBO/VAO. Zwei Pixel des
Framebuffer-Inhalts werden geprüft. Die Webseite zeigt das Ergebnis sowie
die tatsächlich verfügbaren Farbziele, Texturgrenzen und Float-Fähigkeiten.

Noch kein Browser-SDK: Der separate Versuch kompiliert den nativen Loader
und die Fenster-Backends bewusst nicht mit. W1/W2 integrieren Fenster,
Eingabe, Shader und Renderer. Desktop-Builds bleiben unangetastet.

## Ausprobieren

[Emscripten SDK](https://emscripten.org/docs/getting_started/downloads.html)
in Version 4.0.10 installieren und aktivieren. Dann im Repository:

```sh
emcmake cmake -S examples/web_spike -B build-web -DCMAKE_BUILD_TYPE=Release
cmake --build build-web --target web_triangle
python3 -m http.server 8000 --bind 127.0.0.1 --directory build-web
```

Im Browser [das Beispiel öffnen](http://127.0.0.1:8000/web_triangle.html).
Bei Erfolg erscheint ein grünes Dreieck auf dunklem Hintergrund und die
Bestätigung der Pixelprüfung. Ohne WebGL 2 wird eine verständliche Meldung
angezeigt. Das Beispiel nicht direkt über eine lokale Datei-URL starten.

## Nachgewiesenes Browser-Ergebnis

![Echter Chromium-Screenshot mit WebGL-Dreieck und Fähigkeiten](../../images/webgl2-triangle.png)

Der erfolgreiche [Browser-CI-Lauf](https://github.com/FuhMhanShu/FuhGLCore/actions/runs/49606315818) vom 15.12.2026 hat dieses Bild tatsächlich aus C++/WASM gerendert.
Vordergrund- und Hintergrundpixel sowie der Fehlerfall ohne Grafik-Kontext wurden überprüft.

## Automatische Prüfung

```sh
cmake -S examples/web_spike -B build-web-unit
cmake --build build-web-unit
ctest --test-dir build-web-unit --output-on-failure
```

Der Browser-CI-Test prüft zusätzlich die tatsächliche WASM-Datei, WebGL-Pixel,
Fähigkeiten und den Fehlerfall ohne WebGL 2. Das CI-Artefakt
`fuhgl-webgl2-spike` enthält den Browser-Build und den echten Screenshot
`webgl2-triangle.png`, sobald der Test erfolgreich war.
Software-Chromium beweist noch keine FPS oder Unterstützung aller Geräte.
