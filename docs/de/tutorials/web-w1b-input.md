# W1b.1 – Browser-Eingabeadapter

[English](../../en/tutorials/web-w1b-input.md) · [W1a](web-w1a-window.md) · [Roadmap](../../ROADMAP.md)

Das experimentelle Ziel `FuhGLCore::web_platform` enthält den optionalen
RAII-Adapter `fuhgl::web::Input`. Die vorhandene Window-Schnittstelle und
die Desktop-Backends bleiben unverändert. Window bedient Tastatur, Maus
und Resize; Input ergänzt Touch, Pointer Lock und Standard-Gamepads.
Beide verwenden den fokussierbaren Canvas (`#canvas`).

Im Browser-Frame nach `window.pollEvents()` genau einmal
`const auto& frame = input.poll();` aufrufen. Das vollständige C++-Beispiel
steht im [englischen Tutorial](../../en/tutorials/web-w1b-input.md).
Fenster, Input und FrameLoop müssen weiterleben; Input und FrameLoop vor
dem Fenster beenden.

- **Multi-Touch:** bis zu zehn Kontakte mit stabilen IDs, Koordinaten in
  CSS-Pixeln, Druckwert und Begin/Move/End/Cancel-Ereignissen. Nur auf dem
  Canvas sind Browser-Touchgesten unterdrückt. Fokusverlust bricht Kontakte
  ab. Bei mehr als 128 Ereignissen pro Frame meldet ein Flag einen Überlauf;
  dann die Spiellogik mit der vollständigen Kontaktliste abgleichen.
- **Pointer Lock:** `input.requestPointerLock()` direkt aus einer echten
  Benutzeraktion aufrufen (z.B. Button-Klick). true bedeutet nur, dass die
  Anfrage gesendet wurde. Den Status im nächsten Frame prüfen und Ablehnung
  bzw. fehlende Unterstützung behandeln. Escape oder Fokusverlust kann die
  Sperre aufheben. Relative Mausbewegung wird pro Frame aufsummiert.
- **Gamepad:** Standard-Mapping an Browser-Indizes 0–15, vier Achsen in
  [-1,1] und 17 analoge Tastenwerte in [0,1]. Deadzones und Aktionsbelegung
  gehören in die Spiellogik. Nicht-standardisierte Controller werden nicht
  automatisch umgedeutet; ohne Fokus oder nach Trennung wird kein aktiver
  Controller gemeldet.

## Demo starten

```sh
# Emscripten SDK 4.0.10 aktiviert, im Repository
emcmake cmake -S . -B build-web-platform -DCMAKE_BUILD_TYPE=Release
cmake --build build-web-platform --target web_input
python3 -m http.server 8000 --bind 127.0.0.1 --directory build-web-platform/examples/web_input
```

Im Browser http://127.0.0.1:8000/web_input.html öffnen. Grüne Markierungen
zeigen Touch-Kontakte, blau folgt dem Gamepad-Stick und orange der relativen
Mausbewegung. Pointer Lock per Button anfragen, mit Escape lösen. Stop
entfernt die Eingabe-Listener und beendet das Rendering.

CI testet WebAssembly in Chromium mit Browser-Protokoll-Toucheingaben,
einer kontrollierten Gamepad-API-Testquelle (kein echtes Gamepad),
echtem Pointer Lock soweit im Browser erlaubt, injizierten relativen DOM-
Mausereignissen (Headless-CDP liefert keine Hardware-Deltas), simulierten Lock-/Bewegungs-/
Ablehnungsfällen, Fokusverlust und Beenden. Reale Touchscreen-/Gamepad-Hardware
und Firefox/Safari müssen noch geprüft werden. ## Geprüfte Multi-Touch-Darstellung

![Echter Chromium-Screenshot: zwei aktive Touch-Kontakte und Gamepad-Testquelle](../../images/web-input-multitouch.png)

Der Screenshot stammt aus dem erfolgreichen Touch-/Gamepad-Teil des
[ersten W1b.1-CI-Laufs](https://github.com/FuhMhanShu/FuhGLCore/actions/runs/49647819899). Sichtbar sind beide Touch-Kontakte und die kontrollierte
Gamepad-Testquelle, keine Prüfung physischer Controller oder Mäuse.
Die ursprüngliche Headless-Mausbewegungsprüfung musste angepasst werden.

W1b.1 ist noch keine vollständige App-Integration: Unicode/IME, asynchrone
Zwischenablage/Dateien, nichtblockierender App-Lebenszyklus und weitere
Geräte-Abnahmen folgen. W2 portiert gemeinsamen GL-Loader und Renderer.
