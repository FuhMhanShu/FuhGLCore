// PI-2: context version fallback chain on a real (headless) context.
// An impossible GL 9.0 request must fall back to the 3.1 minimum (what the Raspberry Pi 4 offers)
// and report it; with the fallback disabled the same request must fail.
// Skips (exit 77) when no GL implementation is available.

#include <fuhgl/fuhgl.hpp>

#include <cstdio>
#include <cstdlib>
#include <string>

int main() {
    if (!std::getenv("FUHGL_BACKEND")) {
#ifdef _WIN32
        _putenv_s("FUHGL_BACKEND", "surfaceless");
#else
        setenv("FUHGL_BACKEND", "surfaceless", 0);
#endif
    }

    fuhgl::WindowHints hints;
    hints.glMajor = 9;
    hints.glMinor = 0;

    int failures = 0;
    {
        fuhgl::Window window;
        if (!window.create("gl_smoke_context_fallback", 64, 64, hints)) {
            std::fprintf(stderr, "gl_smoke_context_fallback: no GL context available — SKIP\n");
            return 77;
        }
        const fuhgl::ContextRequest got = window.contextRequest();
        const fuhgl::gl::DeviceInfo info = fuhgl::gl::queryDeviceInfo();
        if (got == fuhgl::ContextRequest{} || !info.version.atLeast(3, 1)) {
            // only the legacy context (glXCreateContext / wglCreateContext, e.g. GDI GL 1.1 on a CI runner)
            std::fprintf(stderr, "gl_smoke_context_fallback: legacy context only (GL %d.%d) — SKIP\n",
                         info.version.major, info.version.minor);
            return 77;
        }
        std::fprintf(stderr, "gl_smoke_context_fallback: asked 9.0, got request %d.%d, GL %d.%d (%s)\n",
                     got.major, got.minor, info.version.major, info.version.minor, info.versionString.c_str());
        if (!window.usedVersionFallback()) { std::fprintf(stderr, "FAIL: fallback not reported\n"); ++failures; }
        if (!(got == fuhgl::ContextRequest{3, 1, fuhgl::ContextRequest::Profile::None})) {
            std::fprintf(stderr, "FAIL: unexpected context request\n");
            ++failures;
        }
        if (!info.version.atLeast(3, 1)) { std::fprintf(stderr, "FAIL: obtained GL below 3.1\n"); ++failures; }
        // PI-2 feature flags are filled from the live context
        if (!info.features.floatRenderTargets) { std::fprintf(stderr, "FAIL: GL >= 3.0 must report float render targets\n"); ++failures; }
        const std::string report = info.report();
        if (report.find("Tier caps:") == std::string::npos) { std::fprintf(stderr, "FAIL: report() lacks tier caps\n"); ++failures; }
        window.destroy();
    }
    {
        // Without the fallback GL 9.0 can only succeed through the legacy contexts that GLX/WGL still
        // try last (EGL has none and must fail); it must never be reported as the 3.1 minimum.
        hints.allowVersionFallback = false;
        fuhgl::Window window;
        if (window.create("gl_smoke_context_fallback_off", 64, 64, hints) &&
            !(window.contextRequest() == fuhgl::ContextRequest{})) {
            std::fprintf(stderr, "FAIL: GL 9.0 without fallback must not report a versioned context\n");
            ++failures;
        }
    }
    std::fprintf(stderr, "gl_smoke_context_fallback: %s\n", failures ? "FAILED" : "OK");
    return failures ? 1 : 0;
}
