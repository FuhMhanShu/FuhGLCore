# W1b.2 – Browser host services

[Deutsch](../../de/tutorials/web-w1b-host.md) · [W1b.1](web-w1b-input.md) · [Roadmap](../../ROADMAP.md)

The optional `fuhgl::web::HostServices` adapter in the experimental
`FuhGLCore::web_platform` target connects an accessible HTML text surface
and browser permissions/file services to C++. It does not change the native
Window clipboard, drop callback or filesystem APIs.

## Application lifecycle

Supply the existing focusable `#canvas` and a labeled
`<textarea id="fuhgl-text">` in the host HTML. The textarea is a regular
browser control (including its caret, selection, platform keyboard and IME);
it does not intercept game keyboard or mouse events when unfocused. Attach
the service after creating the Window, and stop it before destroying it.

```cpp
#include <fuhgl/web_host.hpp>

fuhgl::web::HostServices host; // keep alive across browser animation frames
// After Window::create():
// if (!host.start()) { /* report unavailable host */ }

// Within the existing non-blocking FrameLoop:
void processHost() {
    const auto& text = host.pollText();
    if (!text.composing && !text.tooLarge) {
        // Use text.utf8 and text.revision to update an editor field.
    }
    if (auto result = host.pollResult()) {
        // Inspect operation and status before consuming filename/bytes.
    }
}

// Call requestClipboardRead/Write, requestImport, or requestDownload
// directly inside a trusted host button click (not a later animation frame).
// Stop the adapter before destroying the window: host.stop().
```

- **Text:** snapshots of the whole DOM textarea value, encoded as UTF-8,
  including combining characters and supplementary-plane characters. While
  composing, the snapshot is a draft; do not commit it. The revision changes
  only when text or its flags change. Normal textarea line-ending
  normalization applies. The 64 KiB limit counts UTF-8 bytes, not characters.
  An overflow yields empty text plus `tooLarge`; do not overwrite existing data.
  `setText()` rejects invalid UTF-8, oversized input and an active composition.
- **Clipboard:** requests are asynchronous and require a secure context and
  browser permissions. Completion distinguishes success, permission denial,
  unavailability, invalid input and size/failure. The read result contains
  UTF-8 bytes; the sample explicitly transfers them to the textarea.
- **File import:** a trusted user gesture opens a single-file picker. The
  selected file is read asynchronously into raw bytes (maximum 16 MiB).
  The browser basename is metadata only, not a local filesystem path.
  Cancellation and unsupported picker cancellation APIs are handled.
- **Download:** submit raw bytes (maximum 16 MiB) and a single valid UTF-8
  basename; path separators and invalid filename characters are rejected.
  The browser receives a Blob download request, not a disk-write guarantee.
  The adapter does not store files permanently or impose an asset format.
- **Concurrency:** one in-flight request or unconsumed result per instance;
  an accepted request is not a successful operation. Poll for completion.
  Stop/restart removes listeners and abandons pending results; it cannot
  revoke an external clipboard operation or download already issued.

## Run the demo

```sh
# Emscripten SDK 4.0.10 activated, repository root
emcmake cmake -S . -B build-web-platform -DCMAKE_BUILD_TYPE=Release
cmake --build build-web-platform --target web_host
python3 -m http.server 8000 --bind 127.0.0.1 --directory build-web-platform/examples/web_host
```

Open http://127.0.0.1:8000/web_host.html. The browser surface accepts Unicode
text, requests clipboard permissions and offers binary import plus download.
The WebGL bars visualize UTF-8 size, imported bytes and operation/IME state.
Use HTTPS for non-local hosting. The Chromium CI test uses actual browser
clipboard permissions, downloads and file selection with controlled IME and
denial/cancellation fixtures. Real OS IME, physical device and Firefox/Safari
acceptance remain separate.

## Verified browser rendering

![Chromium WebGL demo with Unicode text and successful binary file import](../../images/web-host-text-file.png)

Actual screenshot from the [successful browser CI run](https://github.com/FuhMhanShu/FuhGLCore/actions/runs/49653600706).
The sample received 23 UTF-8 bytes containing German, CJK, emoji and combining
characters, and imported a file with 10 binary bytes and a Unicode filename.
CI checked the exact text clipboard/download and binary download round-trip
(including zero and non-UTF-8 bytes), plus cancellation, size limits,
denial, busy state and stale promise isolation.

The demo uses Window + FrameLoop directly, not the blocking desktop App::run().
W1b.3 will address non-blocking App lifecycle; W2 will port loader/render wrappers.
