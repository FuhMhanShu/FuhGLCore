# W0 – first WebGL 2 / WebAssembly proof

[Deutsch](../../de/tutorials/web-w0-spike.md) · [Web roadmap](../../ROADMAP.md)

The W0 spike compiles a C++17 triangle and existing FuhGLCore matrix math to
WebAssembly. It opens a real WebGL 2 context, compiles GLSL ES 300, uploads a
VBO/VAO, draws and reads two framebuffer pixels. The page displays the result
and the actual color-target / texture limits and float-buffer capability.
Compute and shader storage buffers are not part of baseline WebGL 2.

This is **not** a browser SDK yet. The stand-alone experimental example does
not compile the native loader/window implementation; W1/W2 will integrate
the window lifecycle, shader variants and renderer. Native targets are not
changed. The static proof intentionally preserves the drawing buffer for
the screenshot; a real-time renderer should not rely on that setting.

## Build and try it

Install [Emscripten SDK](https://emscripten.org/docs/getting_started/downloads.html)
version 4.0.10 (the CI pin) and activate it. With the SDK environment sourced,
run from the repository root:

```sh
emcmake cmake -S examples/web_spike -B build-web -DCMAKE_BUILD_TYPE=Release
cmake --build build-web --target web_triangle
python3 -m http.server 8000 --bind 127.0.0.1 --directory build-web
```

Open [the local example](http://127.0.0.1:8000/web_triangle.html). A compatible
browser should show a green triangle on a dark background, a verified-pixels
message and a JSON capability inventory. If WebGL 2 is unavailable, the page
explains this. Do not serve from a file URL.

## Tests and screenshots

The independent native unit test verifies synthetic capability limits:
```sh
cmake -S examples/web_spike -B build-web-unit
cmake --build build-web-unit
ctest --test-dir build-web-unit --output-on-failure
```

CI builds the WASM output and uses pinned Playwright Chromium with software
WebGL to test real pixels, the optional capability report, WASM download and
the explicit unsupported-device path. With the HTTP server running:

```sh
npm install --prefix tests/web --ignore-scripts
tests/web/node_modules/.bin/playwright install chromium
node tests/web/smoke.mjs
```

The CI artifact `fuhgl-webgl2-spike` includes the generated HTML/JS/WASM
and a real screenshot `webgl2-triangle.png` after the positive browser test.
Do not claim hardware FPS or complete browser support from this smoke test.
