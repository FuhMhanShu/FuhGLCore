# W3 – Das Web-SDK von FuhGLCore

[English](../../en/tutorials/web-w3-sdk.md) · [W2d](web-w2d-effects.md) · [Roadmap](../../ROADMAP.md)

Ein Emscripten-Build von FuhGLCore installiert sich wie der native Build als CMake-Paket. Es
enthält den Browser-Teil der Bibliothek: Plattformschicht (Canvas-Fenster, Eingabe,
Browser-Dienste, `App`), GL-Modul (WebGL 2) und Render-Modul (Forward- und Deferred-Renderer,
Schatten, Post-Effekte, IBL).

> Stand: experimentell. Getestet mit Chromium (headless, SwiftShader) und Emscripten 4.0.10.
> Firefox, Safari und echte Mobil-/ARM-Geräte sind **noch nicht geprüft**.

## SDK bauen und installieren

```sh
source /pfad/zu/emsdk/emsdk_env.sh            # Emscripten 4.0.10 (wie in der CI)
emcmake cmake -S FuhGLCore -B build-web -DCMAKE_BUILD_TYPE=Release -DFUHGL_BUILD_EXAMPLES=OFF
cmake --build build-web --parallel
cmake --install build-web --prefix "$HOME/fuhgl-web-sdk"
```

Das Präfix enthält `lib/libfuhglwebplatform.a`, die Header und `lib/cmake/FuhGLCore/`
(Paketkonfiguration, `FuhGLCoreWeb.cmake`, Standardseite `web/shell.html`).

## In einem Projekt verwenden

```cmake
cmake_minimum_required(VERSION 3.20)
project(my_web_app LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
find_package(FuhGLCore 0.1 REQUIRED)
fuhgl_add_web_executable(my_app main.cpp TITLE "Meine App")   # my_app.html/.js/.wasm
```

```sh
emcmake cmake -S . -B build -DCMAKE_FIND_ROOT_PATH="$HOME/fuhgl-web-sdk"
cmake --build build
python3 -m http.server --directory build     # http://localhost:8000/my_app.html öffnen
```

- Die Emscripten-Toolchain sucht Pakete nur unterhalb ihres Sysroots. **`CMAKE_FIND_ROOT_PATH`**
  (oder `FuhGLCore_DIR=<präfix>/lib/cmake/FuhGLCore`) muss auf das SDK zeigen;
  `CMAKE_PREFIX_PATH` allein reicht nicht.
- Targets: `FuhGLCore::web_platform` und `FuhGLCore::fuhglcore`. Den zweiten Namen gibt es, damit
  abhängige Projekte auf dem Desktop und im Browser denselben Target-Namen linken.
- `fuhgl_add_web_executable(<target> <quellen>... [SHELL_FILE <html>] [TITLE <text>])` setzt die
  Endung `.html`, linkt das SDK und nutzt die Standardseite (Canvas in voller Größe, Statuszeile
  `#status`, WebGL-2-Prüfung). Eine eigene Seite braucht `<canvas id="canvas">` und `{{{ SCRIPT }}}`.
- Ein Paketname, zwei Varianten: Ein nativer Consumer nimmt das Web-SDK nicht an, ein
  Emscripten-Consumer kein natives Paket (`find_package` meldet „nicht gefunden“, ein
  FetchContent-Rückfall funktioniert also weiter). Die 32-/64-Bit-Prüfung der Versionsdatei fängt
  das ebenfalls ab.
- Ohne Installation: `add_subdirectory(FuhGLCore)` oder `FetchContent` unter `emcmake` liefern
  dieselben Targets und `fuhgl_add_web_executable()`.

`tests/package` ist so ein Consumer. Die CI baut ihn gegen das installierte native Paket (Linux,
Windows, macOS), gegen das installierte Web-SDK und gegen einen Quell-Checkout;
`tests/web/consumer-smoke.mjs` prüft das Ergebnis in Chromium:

![Chromium: vom Web-SDK-Consumer gerenderte beleuchtete Box](../../images/web-sdk-consumer.png)

Echter Screenshot des lokalen Chromium-Laufs (SwiftShader).

## Grenzen von Browser und Gerät

| Thema | Im Browser |
| --- | --- |
| API | Nur WebGL 2 (Funktionsumfang GLES 3.0, GLSL ES 3.00). Ohne WebGL 2 meldet die App `unsupported`. |
| Float-Renderziele | Brauchen `EXT_color_buffer_float` (aktuelle Desktop- und Mobilbrowser). Ohne sie sind Deferred-Renderer, IBL-Bake und HDR-Effekte (TAA, DoF, Volumennebel, Bloom, SSAO) aus; `ForwardRenderer` mit Schatten und Nebel funktioniert weiter. Prüfen mit `gl::queryDeviceInfo().features.floatRenderTargets`. |
| Nicht verfügbar | Compute-Shader, SSBOs, indirekte Draws, GPU-Culling, `glPolygonMode` (Drahtgitter über Geometrie), Buffer-Mapping, `glGetTexImage` (Rücklesen über einen Framebuffer), Base-Vertex-Draws, bindless Texturen, Debug-Ausgabe. `DeviceInfo::features` meldet all das als `false`. |
| Rücklese-Formate | `RGBA/UNSIGNED_BYTE` immer; `RGBA/FLOAT` aus Float-Zielen. RGB16F/RGB32F sind keine Farbziele: Für Texturen, die zurückgelesen werden sollen (z. B. IBL-Quell-Cubemaps), RGBA16F verwenden. |
| Texturfilter | Tiefentexturen werden mit NEAREST gelesen (die Shader filtern per PCF); LINEAR auf 32-Bit-Float-Texturen braucht `OES_texture_float_linear`. |
| Feedback-Loops | WebGL verwirft jeden Draw, solange eine an eine Sampler-Unit gebundene Textur auch am Ziel-Framebuffer hängt. Vor dem Rendern in eigene Texturen die Units freigeben (die eingebauten Pipelines tun das). |
| Threads | Ein Thread; die Bildschleife läuft über `requestAnimationFrame`. Worker-/pthread-Builds brauchen Cross-Origin-Isolation-Header und werden noch nicht unterstützt. |
| Kontextverlust | Die App hält sauber an (`AppStopReason`); Seite neu laden. GPU-Ressourcen werden nicht automatisch neu aufgebaut. |
| Dateien, Zwischenablage | Über die Browser-Dienste (W1b.2): vom Nutzer ausgelöste Dateiauswahl und Downloads, asynchrone Zwischenablage mit Berechtigungsabfrage. |
| HiDPI, Größenänderung | Framebuffer folgt CSS-Größe × `devicePixelRatio`; `framebufferWidth()/Height()` in jedem Bild abfragen. |
| Speicher | Der Emscripten-Heap ist standardmäßig fest; große Szenen brauchen `target_link_options(<app> PRIVATE -sALLOW_MEMORY_GROWTH=1)`. |
| Kosten von GL-Aufrufen | Über die Loader-Tabelle und direkt gleich (38 vs. 37 ns pro Aufruf, [W2d](web-w2d-effects.md)). |

## Messwerte

Lokaler Lauf, Chromium headless mit SwiftShader (CPU-Rendering), Emscripten 4.0.10, Release-Builds.
Start = Laden der Seite bis zum ersten Ergebnis, einschließlich der Prüfungen, die die Beispiele im ersten Bild ausführen.

| Seite | wasm KiB (gzip) | js KiB (gzip) | Start ms | Canvas | Bild ms Mittel / p95 |
| --- | --- | --- | --- | --- | --- |
| platform/web_app | 93 (41) | 103 (22) | 97 | 820x320 | 16,7 / 16,7 |
| platform/web_gl | 139 (59) | 97 (20) | 109 | 820x320 | 16,7 / 16,7 |
| platform/web_forward | 227 (93) | 97 (21) | 757 | 820x320 | 16,7 / 16,8 |
| platform/web_deferred | 310 (117) | 97 (21) | 3180 | 820x320 | 164,9 / 250,0 |
| platform/web_effects | 310 (119) | 97 (21) | 6971 | 820x320 | 289,4 / 316,6 |
| consumer/fuhgl_consumer | 223 (92) | 97 (21) | 662 | 900x667 | 16,7 / 16,7 |

16,7 ms ist die 60-Hz-Grenze von `requestAnimationFrame`: Diese Szenen sind schneller fertig. Die
Deferred- und Effekt-Szenen begrenzt das CPU-Rendering von SwiftShader bei 820×320.

`tests/web/measure.mjs` erfasst diese Werte in der CI (`build-web/artifacts/web-measurements.json`).
Sie sind weder Bestehensgrenze noch Zusage: Headless-Chromium rendert mit SwiftShader auf der CPU,
die Bildzeiten sind also eine Obergrenze. Vor Aussagen zu Bildraten auf Zielgeräten messen.
