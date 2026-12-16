#pragma once

/// @file platform.hpp
/// @brief F54: platform detection and preset profiles — automatic WindowHints and
/// effect defaults for Desktop, Raspberry Pi (V3D), and headless targets.
/// Pure value types + free functions (header-only, no GL handles, no PIMPL).

#include "window.hpp"
#if defined(__EMSCRIPTEN__)
// The experimental web platform does not link the desktop GL loader yet.
// Keep GLES3 header inclusion order independent. W2 supplies device queries.
namespace fuhgl::gl { struct DeviceInfo; }
#else
#include "gl/info.hpp"
#endif

#include <string>
#include <string_view>

#define FUHGL_PLATFORM_F54 1 // feature macro: PlatformKind, PlatformProfile, detectPlatform(), hintsForPlatform()

namespace fuhgl {

/// @brief F54: coarse platform classification for preset selection.
enum class PlatformKind {
    Desktop,        ///< Windows / Linux x86_64 / macOS with a discrete or integrated GPU
    RaspberryPi4,   ///< Linux aarch64, Mesa V3D (VideoCore VI, GL 3.1 / GLES 3.1)
    RaspberryPi5,   ///< Linux aarch64, Mesa V3D-2 (VideoCore VII, GL 3.1 / GLES 3.1)
    Headless,       ///< no display, surfaceless EGL (CI runners, servers)
    Unknown,
    Web,            ///< browser WebGL 2 / GLES 3.0-equivalent platform
};

/// @brief F54: a preset bundle of window hints + a human-readable name for one platform.
struct PlatformProfile {
    PlatformKind kind = PlatformKind::Unknown;
    WindowHints hints{};       ///< ready-to-use WindowHints for Window::create()
    const char* name = "";     ///< human-readable label for logs / UI
};

/// @brief F54: classify from compile-time macros only (no GL context needed).
/// aarch64 + Linux is treated as Raspberry Pi unless the renderer says otherwise
/// (detectPlatform(const gl::DeviceInfo&) refines this at runtime).
inline PlatformKind detectPlatformCompileTime() {
#if defined(__EMSCRIPTEN__)
    return PlatformKind::Web;
#elif defined(__aarch64__) && (defined(__linux__) || defined(__linux))
    return PlatformKind::RaspberryPi4;
#elif defined(__APPLE__) || defined(_WIN32) || (defined(__linux__) && defined(__x86_64__))
    return PlatformKind::Desktop;
#else
    return PlatformKind::Unknown;
#endif
}

/// @brief F54: refine the compile-time guess with the live GL renderer string.
/// "V3D" / "VideoCore" in GL_RENDERER identifies a Raspberry Pi (V3D = Pi 4,
/// V3D-2 / "DRM" with a Broadcom SoC = Pi 5). Requires gl::init() + current context.
inline PlatformKind detectPlatform(const gl::DeviceInfo& info) {
#if defined(__EMSCRIPTEN__)
    (void)info; // do not require desktop GL device queries in W1
    return PlatformKind::Web;
#else
    const std::string& r = info.renderer;
    auto has = [&](std::string_view needle) {
        return r.find(needle) != std::string::npos;
    };
    if (has("V3D-2") || has("VideoCore VII")) return PlatformKind::RaspberryPi5;
    if (has("V3D") || has("VideoCore"))     return PlatformKind::RaspberryPi4;
    if (info.version.major == 0 && info.renderer.empty()) return PlatformKind::Headless;
    // A known renderer that is not V3D/VideoCore means a non-Pi GPU — trust the
    // runtime string over the compile-time arch guess (an aarch64 server with an
    // NVIDIA card is Desktop, not a Pi).
    if (!info.renderer.empty()) return PlatformKind::Desktop;
#if defined(__aarch64__) && (defined(__linux__) || defined(__linux))
    if (info.version.major < 3 || (info.version.major == 3 && info.version.minor < 3))
        return PlatformKind::RaspberryPi4; // aarch64 + low GL version → almost certainly V3D
#endif
    return detectPlatformCompileTime();
#endif
}

/// @brief F54: preset WindowHints for a platform kind (pure, no GL needed).
inline WindowHints hintsForPlatform(PlatformKind kind) {
    WindowHints h{};
    switch (kind) {
    case PlatformKind::RaspberryPi4:
    case PlatformKind::RaspberryPi5:
        // V3D offers desktop GL 3.1 but not 3.3 core — request 3.3, fall back to 3.1.
        h.glMajor = 3; h.glMinor = 3; h.coreProfile = true;
        h.allowVersionFallback = true;
        h.minGlMajor = 3; h.minGlMinor = 1;
        h.samples = 0;       // MSAA is expensive on tile-based GPUs
        h.vsync = true;
        break;
    case PlatformKind::Web:
        h.api = GlApi::Gles;
        h.glMajor = h.minGlMajor = 3; h.glMinor = h.minGlMinor = 0;
        h.coreProfile = false; h.allowVersionFallback = false;
        h.samples = 0; h.vsync = true;
        break;
    case PlatformKind::Headless:
        h.glMajor = 3; h.glMinor = 3; h.coreProfile = true;
        h.allowVersionFallback = true;
        h.minGlMajor = 3; h.minGlMinor = 0;
        h.samples = 0;
        h.vsync = false;
        break;
    case PlatformKind::Desktop:
    default:
        h.glMajor = 3; h.glMinor = 3; h.coreProfile = true;
        h.allowVersionFallback = true;
        h.minGlMajor = 3; h.minGlMinor = 3;
        break;
    }
    return h;
}

/// @brief F54: full profile (kind + hints + label) for a platform kind.
inline PlatformProfile profileFor(PlatformKind kind) {
    PlatformProfile p;
    p.kind = kind;
    p.hints = hintsForPlatform(kind);
    switch (kind) {
    case PlatformKind::Desktop:       p.name = "Desktop"; break;
    case PlatformKind::RaspberryPi4:  p.name = "Raspberry Pi 4 (V3D)"; break;
    case PlatformKind::RaspberryPi5:  p.name = "Raspberry Pi 5 (V3D-2)"; break;
    case PlatformKind::Headless:      p.name = "Headless"; break;
    case PlatformKind::Web:           p.name = "WebGL 2"; break;
    default:                          p.name = "Unknown"; break;
    }
    return p;
}

/// @brief F54+F56: profile with an explicit GL API override (e.g. GlApi::Gles on the Pi).
/// The Pi profiles default to DesktopGL (V3D supports both); pass GlApi::Gles to use
/// the native GLES path (EGL_OPENGL_ES_API, F56).
inline PlatformProfile profileFor(PlatformKind kind, GlApi api) {
    PlatformProfile p = profileFor(kind);
    p.hints.api = api;
    return p;
}

/// @brief F54: detect the platform at runtime (needs a current GL context) and return its profile.
inline PlatformProfile detectPlatformProfile(const gl::DeviceInfo& info) {
    return profileFor(detectPlatform(info));
}

/// @brief F54: detect using only compile-time information (no GL context needed).
inline PlatformProfile detectPlatformProfile() {
    return profileFor(detectPlatformCompileTime());
}

} // namespace fuhgl

