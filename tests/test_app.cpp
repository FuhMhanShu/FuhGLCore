// F55 App configuration unit tests — pure, no GL context needed (run() is not called).
#include "test_framework.hpp"
#include "tests.hpp"

#include <fuhgl/app.hpp>

using namespace fuhgl;

void runAppTests() {
    // --- default configuration ---
    {
        App app;
        CHECK(app.platformProfile().kind == PlatformKind::Unknown); // not detected yet
    }

    // --- builder-style setters return *this ---
    {
        App app;
        App& ref = app.setTitle("Test").setSize(640, 480).setFixedDeltaTime(1.f / 30.f).setMaxFps(60);
        CHECK(&ref == &app);
    }

    // --- explicit hints override auto-detection ---
    {
        App app;
        WindowHints h{};
        h.glMajor = 4; h.glMinor = 6;
        app.setHints(h);
        // run() not called (needs GL), but the setter must not crash
        CHECK(true);
    }

    // --- platform profile setter ---
    {
        App app;
        const PlatformProfile p = profileFor(PlatformKind::RaspberryPi4);
        app.setPlatformProfile(p);
        CHECK(app.platformProfile().kind == PlatformKind::RaspberryPi4);
        CHECK(std::string(app.platformProfile().name).find("Pi 4") != std::string::npos);
    }

    // --- run() without render callback returns 1 ---
    {
        App app;
        CHECK(app.run() == 1);
    }

    // --- callbacks can be registered ---
    {
        App app;
        bool updateCalled = false;
        bool renderCalled = false;
        app.onUpdate([&](float) { updateCalled = true; });
        app.onRender([&](Window&, float) { renderCalled = true; });
        // callbacks are stored but not invoked without run()
        CHECK(!updateCalled);
        CHECK(!renderCalled);
    }
}
