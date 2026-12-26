# FuhGLCore Tutorials (Deutsch)

> 🇬🇧 **English version:** [docs/en/tutorials/README.md](../../en/tutorials/README.md)

Ein kleines Tutorial pro Feature. Jedes ist in sich abgeschlossen: Ziel → Code → Ergebnis.
Screenshots in `docs/images/` werden headless von der CI (`docs`-Job) gerendert
(siehe [12](12-headless-rendering-and-screenshots.md)).

| # | Thema | Datei |
|---|---|---|
| 01 | Fenster + GL-Kontext + erstes Dreieck | [01-window-and-first-triangle.md](01-window-and-first-triangle.md) |
| 02 | Shader, Programme, GLSL-`#include` | [02-shaders-programs-includes.md](02-shaders-programs-includes.md) |
| 03 | Puffer und Vertex-Arrays | [03-buffers-and-vao.md](03-buffers-and-vao.md) |
| 04 | Texturen (2D/3D/Array/Cube) und Sampler | [04-textures-and-samplers.md](04-textures-and-samplers.md) |
| 05 | Framebuffer, Renderbuffer, MSAA-Resolve | [05-framebuffers-and-msaa.md](05-framebuffers-and-msaa.md) |
| 06 | Skybox | [06-skybox.md](06-skybox.md) |
| 07 | Kameras, Frustum-Culling, Picking | [07-cameras-frustum-picking.md](07-cameras-frustum-picking.md) |
| 08 | Uniform-Puffer-Objekte | [08-uniform-buffers.md](08-uniform-buffers.md) |
| 09 | Compute-Shader | [09-compute-shaders.md](09-compute-shaders.md) |
| 10 | Timer-Queries und Fence-Syncs | [10-queries-and-sync.md](10-queries-and-sync.md) |
| 11 | GL-4.5-DSA-Fast-Path (komplette 72-Einträge-Tabelle) | [11-dsa.md](11-dsa.md) |
| 12 | Headless-Rendering und Screenshots (EGL surfaceless) | [12-headless-rendering-and-screenshots.md](12-headless-rendering-and-screenshots.md) |
| 13 | Render-Pipelines: Forward & Deferred | [13-render-pipelines.md](13-render-pipelines.md) |
| 14 | Geräte-Infos & Fähigkeiten (GPU, Erweiterungen, Limits) | [14-device-info-and-capabilities.md](14-device-info-and-capabilities.md) |
| 15 | Puffer-Streaming, GPU-Kopien, GL-4.3-Vertex-Binding | [15-buffer-streaming-and-copies.md](15-buffer-streaming-and-copies.md) |
| 16 | Textur-Upload/Readback, komprimierte Texturen, Compute-Image-I/O | [16-textures-images-and-compute-io.md](16-textures-images-and-compute-io.md) |
| 17 | Prozedurale Texturen & vordefinierte Materialien | [17-procedural-textures-and-materials.md](17-procedural-textures-and-materials.md) |
| 18 | Körper & CSG (Würfel/Kugel/Zylinder/Torus, Vereinigung/Differenz/Schnitt) + texturierte Körper (UV-Modi: planar/sphärisch/zylindrisch) | [18-solids-and-csg.md](18-solids-and-csg.md) |
| 19 | GL-State, Draw-Batching, Debug-Labels & Image-Ops | [19-state-batching-and-debug.md](19-state-batching-and-debug.md) |
| 20 | Lichtquellen: direktional, Punkt & Spot | [20-lights.md](20-lights.md) |
| 21 | Shadow Mapping (Depth-Pass + PCF) | [21-shadows.md](21-shadows.md) |
| 22 | Default-Forward-Renderer (Licht + Schatten + Nebel) | [22-forward-renderer.md](22-forward-renderer.md) |
| 23 | Default-Deferred-Renderer + Post-FX (SSAO, HDR, Bloom, God Rays, Parallax/Bump) | [23-deferred-renderer-postfx.md](23-deferred-renderer-postfx.md) |
| 24 | Text & FPS-Overlay (eingebettete 8x8-Bitmap-Font-HUD) | [24-text-and-fps-overlay.md](24-text-and-fps-overlay.md) |
| 25 | Wireframe: Körper & Bounding Boxes als Liniengitter | [25-wireframe-solids-and-bounding-boxes.md](25-wireframe-solids-and-bounding-boxes.md) |
| 26 | Programm-Pipelines, Transform Feedback, Shader-Binaries, Subroutinen, GL 4.6 (P3) | [26-program-pipelines-transform-feedback-binaries.md](26-program-pipelines-transform-feedback-binaries.md) |
| 27 | Programm-Reflexion (aktive Uniforms, Attribute, Uniform-Blöcke, Ressourcen) | [27-program-reflection.md](27-program-reflection.md) |
| 28 | Instancing: Modellmatrizen pro Instanz, ein Draw-Call pro Mesh | [28-instancing.md](28-instancing.md) |
| 29 | Showcase-Szene: Landschaft mit DeferredRenderer voller FX (README-Hero-Bilder) | [29-showcase-scene.md](29-showcase-scene.md) |
| 30 | Quaternionen & geseedetes Noise (Perlin / fBm) in `fuhgl::math` | [30-math-quaternions-noise.md](30-math-quaternions-noise.md) |
| 31 | PBR-Materialien: Metallic-Roughness (Cook-Torrance GGX) in beiden Pipelines | [31-pbr-materials.md](31-pbr-materials.md) |
| 32 | IBL: Irradiance- + vorgefilterte Env-Cubemap + BRDF-LUT aus beliebiger Cubemap | [32-ibl-environment.md](32-ibl-environment.md) |
| 33 | Cascaded Shadow Maps (CSM): Depth-Textur-Array, eine Ebene pro Kaskade | [33-cascaded-shadow-maps.md](33-cascaded-shadow-maps.md) |
| 34 | Render Graph: deklarative Pässe, auto-sortiert, FBO pro Pass (Post-Kette des DeferredRenderer) | [34-render-graph.md](34-render-graph.md) |
| 35 | TAA: Halton-Subpixel-Jitter + temporäre History-Akkumulation | [35-taa.md](35-taa.md) |
| 36 | SSR: Screen-Space-Reflections auf dem HDR-Bild | [36-ssr.md](36-ssr.md) |
| 37 | GPU-Culling + Indirect Draw: Compute-Shader-Frustum-Cull, ein instanzierter indirekter Draw | [37-gpu-culling-indirect.md](37-gpu-culling-indirect.md) |
| 38 | Bindless Textures (GL_ARB_bindless_texture): 64-Bit-Handles in uint64_t-Uniforms | [38-bindless-textures.md](38-bindless-textures.md) |
| 39 | Depth of Field (Bokeh): Schärfeebene + CoC-Gather nach dem TAA | [39-dof.md](39-dof.md) |
| 40 | Volumetrischer Nebel / Lichtschächte: Raymarching mit Single-Scattering, HG-Phase, Höhennebel | [40-volfog.md](40-volfog.md) |
| 41 | Heightmap-Terrain: Landschafts-Mesh aus einer Heightmap, Gefälle-Färbung, heightAt-Platzierung | [41-heightmap-terrain.md](41-heightmap-terrain.md) |
| 42 | Effekt-Schalter + GPU-Fallback: Effect-Enum, setEffectEnabled, graceful degradation | [42-effects-capabilities.md](42-effects-capabilities.md) |
| 43 | Level of Detail: LodMesh-Stufen + entfernungsbasierte Wahl in allen Pipelines, schaltbar | [43-lod.md](43-lod.md) |
| 44 | Forward-Renderer Post-FX: PostChain über HDR-Pass (Bloom, God Rays, TAA, DoF, Vol-Nebel) | [44-forward-postfx.md](44-forward-postfx.md) |
| 45 | Shadow-Kit: Depth-Targets (2D/Array/Cube, VSM-Momenten), Cube- + Atlas-Schatten, Texel-Snapping, öffentliches GLSL-Sampling-Kit (PCSS/VSM/Contact Shadows) + DeferredRenderer-Anbindung (Filtermodi, Kaskaden-Blend, Punktlicht-Schatten, Contact Shadows) | [45-shadow-kit.md](45-shadow-kit.md) |
| 46 | ForwardLook: Himmel, Dunst, Farben, Licht von oben und Schatten auf Abruf im Forward-Pass, ab OpenGL 3.1 | [46-forward-look.md](46-forward-look.md) |

Voraussetzung für alle: Bibliothek bauen und `FuhGLCore::fuhglcore` linken
(siehe [DEVELOPMENT.md](../../DEVELOPMENT.md#build-options)).
