# W1a – Browser-Fenster und Echtzeit-Frames

[English](../../en/tutorials/web-w1a-window.md) · [Roadmap](../../ROADMAP.md)

Das experimentelle Emscripten-Ziel `FuhGLCore::web_platform` implementiert
das vorhandene `fuhgl::Window` auf dem Canvas der Webseite. Die CSS-Größe
bleibt vom Webseiten-Layout bestimmt; der Framebuffer wird aus Pixeldichte
und GPU-Grenzen berechnet. Mauskoordinaten bleiben in CSS-Pixeln, der
Renderer nutzt die tatsächlichen Framebuffer-Abmessungen.

`fuhgl::web::FrameLoop` verwendet Browser-Animationsframes, liefert
begrenzte Zeitschritte und beendet die Planung bei false oder Zerstörung.
Fenster und Loop müssen während der Ausführung weiterleben.

```sh
# Emscripten SDK 4.0.10 aktiviert, im Repository
emcmake cmake -S . -B build-web-platform -DCMAKE_BUILD_TYPE=Release
cmake --build build-web-platform --target web_window
python3 -m http.server 8000 --bind 127.0.0.1 --directory build-web-platform/examples/web_window
```

Browser: http://127.0.0.1:8000/web_window.html. Fenster verkleinern, Canvas
anklicken und Rechtspfeil halten; bei Fokusverlust wird die Taste freigegeben.
Mausrad und Escape testen. Zwei grüne Ecken prüfen echte Framebuffer-Pixel
auch nach Größenänderungen bei DPR 2, der blaue Block bewegt sich.

W1a ist noch kein vollständiges Browser-SDK: GLES3-Aufrufe sind direkt,
der gemeinsame GL-Loader und `App::run()` werden später integriert.
Kontextverlust stoppt die Schleife mit verständlicher Meldung; Ressourcen-
Wiederherstellung, Pointer Lock, Touch, Gamepad, Texteingabe/IME,
asynchrone Zwischenablage/Dateien und weitere Browser-Abnahmen folgen.
Zwischenablage ist vorläufig nur lokal, Datei-Drop noch nicht unterstützt.
Native Builds bleiben unverändert.

Der CI-Test erzeugt den echten Screenshot `web-window-hidpi.png`
im Artefakt `fuhgl-webgl2-spike`.

## Geprüfte Browser-Darstellung

![CI-Screenshot bei DPR 2: blauer Block und zwei grüne Framebuffer-Ecken](../../images/web-window-hidpi.png)

Echter Chromium-Screenshot aus dem [W1a-Browsertest](https://github.com/FuhMhanShu/FuhGLCore/actions/runs/49643712062): CSS-Größe 500 × 281, Framebuffer 1000 × 562. Beide Eckpixel wurden nach der Größenänderung geprüft; vor der Aufnahme wurden auch Eingabeereignisse getestet.
