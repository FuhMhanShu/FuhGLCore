# W1b.2 – Browser-Text- und Dateidienste

[English](../../en/tutorials/web-w1b-host.md) · [W1b.1](web-w1b-input.md) · [Roadmap](../../ROADMAP.md)

Der optionale Adapter `fuhgl::web::HostServices` im experimentellen
`FuhGLCore::web_platform` verbindet ein zugängliches HTML-Textfeld und
asynchrone Browserdienste mit C++. Native Window-, Zwischenablage- und
Dateisystem-Schnittstellen bleiben unverändert.

Der HTML-Host benötigt den fokussierbaren Canvas (`#canvas`) und ein
beschriftetes `<textarea id="fuhgl-text">`. Dieses Textfeld verwendet
Browser-Cursor, Auswahl, Bildschirmtastatur und IME. Nach dem Fenster
`host.start()` aufrufen; pro Frame `host.pollText()` und `host.pollResult()`
abfragen. Vor dem Fenster `host.stop()` aufrufen. Das [englische Tutorial](../../en/tutorials/web-w1b-host.md)
enthält den C++-Einstieg.

- **Texteingabe:** UTF-8-Snapshot des gesamten Textfeldes, einschließlich
  Emojis und kombinierender Zeichen. Während IME-Komposition gilt er als
  Entwurf; erst nach Ende übernehmen. Die Revision ändert sich nur bei
  Änderungen von Text oder Zustand. Normale Zeilenumbruch-Normalisierung
  des Textfeldes gilt. Das Limit beträgt 64 KiB UTF-8; bei Überlauf wird
  `tooLarge` gesetzt und kein gültiger Text ersetzt. `setText()` verweigert
  ungültiges UTF-8, zu große Texte und laufende Kompositionen.
- **Zwischenablage:** asynchrone Lese-/Schreibanfragen, abhängig von sicherem
  Browserkontext und Berechtigung. Leseergebnisse enthalten UTF-8-Bytes;
  die Demo überträgt sie ausdrücklich in das Textfeld.
- **Dateiimport:** Eine Benutzeraktion öffnet die Dateiauswahl. Maximal
  16 MiB werden asynchron als unveränderte Bytes eingelesen. Der Dateiname
  ist nur Metadatum, kein lokaler Pfad. Abbruch und fehlende Unterstützung
  werden gemeldet.
- **Download:** maximal 16 MiB als Blob, mit gültigem UTF-8-Dateinamen
  ohne Pfadangaben. Der Browser erhält eine Download-Anfrage, keine
  Bestätigung einer Speicherung auf dem Datenträger. Kein festes Assetformat.
- **Nebenläufigkeit:** jeweils eine laufende Anfrage oder ein noch nicht
  abgeholtes Ergebnis. Browseroperationen direkt aus einer Benutzeraktion
  heraus starten. Stopp/Neustart entfernt Listener und verwirft veraltete
  Ergebnisse; bereits extern ausgelöste Operationen lassen sich nicht
  rückgängig machen.

## Demo starten

```sh
# Emscripten SDK 4.0.10 aktiviert, im Repository
emcmake cmake -S . -B build-web-platform -DCMAKE_BUILD_TYPE=Release
cmake --build build-web-platform --target web_host
python3 -m http.server 8000 --bind 127.0.0.1 --directory build-web-platform/examples/web_host
```

Im Browser http://127.0.0.1:8000/web_host.html öffnen. Unicode-Text eingeben,
Zwischenablage anfragen, eine Binärdatei importieren und wieder herunterladen.
Die WebGL-Balken zeigen Textgröße, importierte Bytes sowie IME-/Anfragestatus.
Für nichtlokales Hosting HTTPS verwenden. Chromium-CI testet die echte
Browser-Zwischenablage, Downloads und Dateiauswahl sowie kontrollierte
IME-, Ablehnungs- und Abbruchfälle. Reale OS-IME und Firefox/Safari sind
noch nicht abgenommen.

## Geprüfte Browser-Darstellung

![Chromium-WebGL-Demo mit Unicode-Text und erfolgreichem Binärdateiimport](../../images/web-host-text-file.png)

Echter Screenshot aus dem [erfolgreichen Browser-CI-Lauf](https://github.com/FuhMhanShu/FuhGLCore/actions/runs/49653600706).
Die Demo erhielt 23 UTF-8-Bytes mit deutschen, CJK-, Emoji- und kombinierenden
Zeichen sowie eine Datei mit zehn Binärbytes und Unicode-Dateinamen.
CI prüfte die exakte Text-Zwischenablage, Textdownloads und den Binärdatei-
Roundtrip (einschließlich Null- und Nicht-UTF-8-Bytes), Abbruch, Größenlimit,
Ablehnung, laufende Anfragen und veraltete Promise-Ergebnisse.

Die Demo verwendet Window + FrameLoop direkt. Der nichtblockierende
App-Lebenszyklus folgt als W1b.3, gemeinsamer GL-Loader und Renderer als W2.
