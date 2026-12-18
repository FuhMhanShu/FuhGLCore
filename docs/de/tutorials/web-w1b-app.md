# W1b.3 – Gemeinsame App-Schnittstelle im Browser

[English](../../en/tutorials/web-w1b-app.md) · [W1b.2](web-w1b-host.md) · [Roadmap](../../ROADMAP.md)

Das experimentelle Ziel `FuhGLCore::web_platform` implementiert die vorhandene
`fuhgl::App`-Schnittstelle. Auf dem Desktop bleibt `run()` blockierend;
im Browser kehrt es nach dem Start von `requestAnimationFrame` zurück.
Die App und alle Callback-Abhängigkeiten müssen weiterleben, z.B. als statische
oder vom Host verwaltete Objekte. Nicht innerhalb eines Callbacks verschieben,
zerstören oder Callback-Registrierungen ändern.

Die neuen Methoden `onInit`, `onShutdown`, `requestStop` und `running`
sind auch nativ verfügbar. Das Profil `PlatformKind::Web` beschreibt WebGL 2
(GLES 3.0-äquivalent), nicht Desktop-OpenGL. Explizite native Plattformprofile
werden berücksichtigt, außer wenn explizite Fensterhints gesetzt sind.
Im Browser ist das Profil immer WebGL 2; nur der MSAA-Hinweis beeinflusst
die W1-Kontexterstellung. Seit W2a füllt auch das Browser-Fenster den gemeinsamen
GL-Loader ([W2a](web-w2a-gl.md)).

Das vollständige C++-Beispiel steht im [englischen Tutorial](../../en/tutorials/web-w1b-app.md).
Der Host benötigt einen fokussierbaren Canvas (`#canvas`), für den optionalen
Text-/Datei-Adapter zusätzlich ein beschriftetes Textfeld (`#fuhgl-text`).

- **Start:** Fenster/GL-Kontext erstellen, einmal `onInit` aufrufen,
  Frame-Planung starten. false aus `onInit` löst die Aufräumroutine aus.
  Ein zweiter Start während einer laufenden App wird abgelehnt.
- **Frames:** Eingaben werden bei jedem Browser-Tick abgefragt. Ein FPS-Limit
  überspringt Update/Render, blockiert aber nicht. Echtzeit-Delta wird zwischen
  Updates gesammelt und auf 0,25 Sekunden begrenzt; ein festes Delta bleibt
  unabhängig von der Bildwiederholrate. Die Browser-Zeitplanung bleibt maßgeblich.
- **Stopp:** `requestStop()` innerhalb eines Callbacks wartet auf dessen Ende.
  Nach Stopp im Update wird nicht mehr gerendert. Zwischen Browser-Frames
  wird die Planung sofort beendet. `onShutdown` läuft genau einmal vor der
  Fensterzerstörung, auch bei Initialisierungs-/Schedulerfehler oder Kontextverlust.
  Ohne erfolgreich erstelltes Fenster erfolgen keine Init-/Shutdown-Callbacks.
- **Aufräumen:** Bei Kontextverlust sind GPU-Handles ungültig. Nur CPU-/Host-
  Ressourcen räumen, keine GL-Aufrufe; Reload zum Neustart. Bei normalem Stopp
  können GPU-Ressourcen noch freigegeben werden. Ein App-Destruktor beendet
  die Planung ohne Benutzer-Callbacks, expliziter Stopp ist daher der normale
  Aufräumpfad. Nativ bleibt das Fenster nach normalem Loop-Ende wie bisher
  im Besitz der App; fehlgeschlagene Initialisierung zerstört es.

## Demo starten

```sh
# Emscripten SDK 4.0.10 aktiviert, im Repository
emcmake cmake -S . -B build-web-platform -DCMAKE_BUILD_TYPE=Release
cmake --build build-web-platform --target web_app
python3 -m http.server 8000 --bind 127.0.0.1 --directory build-web-platform/examples/web_app
```

Im Browser http://127.0.0.1:8000/web_app.html öffnen. Die WebGL-Demo zeigt
laufende Updates/Render-Frames, Delta-Zeit, Start-/Stopp-Zähler und
angehängte Dienste. Stopp und Neustart erfolgen ohne Seitenreload; ein
15-FPS-Limit mit festem Delta steht zur Verfügung.

CI prüft WebGL-Rendering, Start, Stopp im Callback, Neustart, Initialisierungsfehler,
Destruktor, Kontextverlust und nicht unterstützte Browser. Die deterministischen
C++-Tests prüfen zusätzlich Scheduling-Fehler, Frame-Pacing und den nativen
blockierenden Ablauf.

## Geprüfte Browser-Darstellung

![Chromium-WebGL-App mit aktiven Frame-Callbacks und angehängten Eingabediensten](../../images/web-app-running.png)

Echter Screenshot aus dem [erfolgreichen Browser-CI-Lauf](https://github.com/FuhMhanShu/FuhGLCore/actions/runs/49738168888).
Die C++-App ist aus main zurückgekehrt und rendert WebGL-Frames mit beiden
angehängten Diensten; das DOM-Textfeld bleibt bedienbar. CI prüfte echte
Pixelfarben, mehrfachen Neustart, Stopp im Update/Render, Aufräumen nach
Initialisierungsfehler, Destruktor, absichtlichen Kontextverlust und fehlendes
WebGL. Native Unit-Tests prüfen den blockierenden Ablauf separat; deterministische
rAF-Tests prüfen initiale und spätere Scheduling-Fehler. Keine Aussage zu
Bildrate auf echter Hardware oder anderen Browsern.

Der Renderer ist noch nicht komplett portiert. W2 übernimmt gemeinsame
GL-Wrapper, Shader und schrittweisen Aufbau einer echten 3D-Szene.
