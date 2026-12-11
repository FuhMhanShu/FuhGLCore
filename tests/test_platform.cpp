// F54 platform detection unit tests — pure, no GL context needed.
#include "test_framework.hpp"
#include "tests.hpp"

#include <fuhgl/platform.hpp>
#include <fuhgl/gl/info.hpp>

#include <string>

using namespace fuhgl;

void runPlatformTests() {
    // --- compile-time detection ---
    {
        const PlatformKind k = detectPlatformCompileTime();
#if defined(__aarch64__) && defined(__linux__)
        CHECK(k == PlatformKind::RaspberryPi4);
#else
        CHECK(k == PlatformKind::Desktop || k == PlatformKind::Unknown);
#endif
    }

    // --- hints: desktop ---
    {
        const WindowHints h = hintsForPlatform(PlatformKind::Desktop);
        CHECK(h.glMajor == 3 && h.glMinor == 3);
        CHECK(h.coreProfile == true);
        CHECK(h.allowVersionFallback == true);
        CHECK(h.minGlMajor == 3 && h.minGlMinor == 3);
    }

    // --- hints: Pi (V3D fallback to GL 3.1, no MSAA) ---
    for (PlatformKind k : {PlatformKind::RaspberryPi4, PlatformKind::RaspberryPi5}) {
        const WindowHints h = hintsForPlatform(k);
        CHECK(h.glMajor == 3 && h.glMinor == 3);
        CHECK(h.allowVersionFallback == true);
        CHECK(h.minGlMajor == 3 && h.minGlMinor == 1);
        CHECK(h.samples == 0);
    }

    // --- hints: headless ---
    {
        const WindowHints h = hintsForPlatform(PlatformKind::Headless);
        CHECK(h.allowVersionFallback == true);
        CHECK(h.minGlMajor == 3 && h.minGlMinor == 0);
        CHECK(h.vsync == false);
    }

    // --- profile names ---
    CHECK(std::string(profileFor(PlatformKind::Desktop).name) == "Desktop");
    CHECK(std::string(profileFor(PlatformKind::RaspberryPi4).name).find("Pi 4") != std::string::npos);
    CHECK(std::string(profileFor(PlatformKind::RaspberryPi5).name).find("Pi 5") != std::string::npos);
    CHECK(std::string(profileFor(PlatformKind::Headless).name) == "Headless");

    // --- runtime detection from renderer string ---
    {
        gl::DeviceInfo info;
        info.renderer = "Mesa V3D 2.1 (VideoCore VI)";
        CHECK(detectPlatform(info) == PlatformKind::RaspberryPi4);

        info.renderer = "V3D-2 1.0 (VideoCore VII)";
        CHECK(detectPlatform(info) == PlatformKind::RaspberryPi5);

        info.renderer = "NVIDIA GeForce RTX 4070";
        info.version = {4, 6};
        CHECK(detectPlatform(info) == PlatformKind::Desktop);

        info.renderer = "";
        info.version = {0, 0};
        CHECK(detectPlatform(info) == PlatformKind::Headless);
    }

    // --- profile round-trip ---
    {
        const PlatformProfile p = detectPlatformProfile();
        CHECK(p.kind == detectPlatformCompileTime());
        CHECK(p.hints.glMajor == 3);
    }

    // --- F56: GLES profile override ---
    {
        const PlatformProfile p = profileFor(PlatformKind::RaspberryPi4, GlApi::Gles);
        CHECK(p.hints.api == GlApi::Gles);
        CHECK(p.hints.minGlMajor == 3 && p.hints.minGlMinor == 1);
        // default profile keeps DesktopGL (backward compatible)
        CHECK(profileFor(PlatformKind::RaspberryPi4).hints.api == GlApi::DesktopGL);
    }
}
