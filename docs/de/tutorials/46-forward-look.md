# 46 — ForwardLook: ein reicheres Bild für kleine Grafikchips

> 🇬🇧 **English version:** [docs/en/tutorials/46-forward-look.md](../../en/tutorials/46-forward-look.md)

**Ziel:** Himmel, Dunst, Farben, Licht von oben und weiche Sonnenschatten auf Geräten wie dem Raspberry Pi 5 (OpenGL 3.1), auf denen
jeder Durchgang über das ganze Bild weh tut.

![ForwardLook: Himmel mit Wolken, Dunst, weiche Schatten](../../images/tutorial-forward-look.png)

```cpp
fuhgl::render::ForwardRenderer renderer;
renderer.create();                       // zeichnet ins Fenster
renderer.enableShadows(1024);

fuhgl::render::ForwardLook look;
look.sky = true;                         // zenith, horizon, toSun, sunColor, clouds
look.skyTint = {1.1f, 1.25f, 1.5f};      // Umgebungslicht von oben ...
look.groundTint = {0.8f, 0.7f, 0.55f};   // ... und vom Boden zurück
look.haze = 0.002f;                      // je Meter, in der Farbe des Himmels
look.grade = true;                       // Helligkeit, Kontrast, Sättigung
renderer.setLook(&look);                 // nullptr = das schlichte Bild

// jedes zweite Bild: nur was nahe am Blickpunkt Schatten wirft
renderer.drawShadows(camera, casters, sun, focus, 40.f);
renderer.render(camera, items, width, height);
```

`examples/forward --look --screenshot out.png` erzeugt das Bild oben.

## So funktioniert es

- **Keine zusätzlichen Durchgänge, keine HDR-Ziele.** Dunst, Farben und Licht entstehen, während eine Fläche gezeichnet wird. Der Himmel ist
  ein Dreieck hinter allem und kostet nur die Bildpunkte, die sonst niemand bedeckt.
- **Günstigere Beleuchtung.** Lampen sind einfaches diffuses Licht, nur die Sonne hat ein Glanzlicht. Das bezahlt vieles vom Rest. Volles PBR und
  Umgebungsbilder gibt es mit `setLook(nullptr)` oder im Deferred-Renderer.
- **Schatten** nutzen den Vergleich der Grafikkarte (`sampler2DShadow`), vier gefilterte Abfragen oder eine (`shadowTaps`). Am Rand der Karte laufen sie aus.
- **`drawShadows()`** zeichnet die Karte aus einer eigenen Liste und behält sie. Boden und Fernes weglassen, jedes zweite Bild auslassen: Gelesen wird
  immer mit der Matrix, mit der gezeichnet wurde, darum schwimmt nichts.
- `Effect::Shadows` gibt es im Forward-Renderer ab OpenGL 3.1, alle anderen Grenzen bleiben.

## Wind und Figuren

`render::tagSway(mesh, bend)` kennzeichnet ein Mesh als Pflanze (Baum etwa 0,15, Busch 0,5, Gras 1,5). `look.wind` mit `windX`/`windZ` biegt sie,
Böen laufen als Wellen durch einen Wald, und `look.pushes` (Position, Radius) drückt Büsche vor bis zu acht Figuren zur Seite. `look.seconds`
bewegt alles. Die Kennzeichnung steht in den Texturkoordinaten: Pflanzen lassen sich zu einem Mesh zusammenfassen, aber nicht texturieren.

## Test

`gl_smoke_forward_look` prüft jeden Teil einzeln, dass ein neutraler Look so hell ist wie das schlichte Bild und dass Abschalten das alte Bild
zurückbringt. Er läuft auch mit `MESA_GL_VERSION_OVERRIDE=3.1 MESA_GLSL_VERSION_OVERRIDE=140`.
