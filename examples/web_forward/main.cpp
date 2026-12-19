// W2b: the render module in the browser. The same ForwardRenderer scene and checks as the
// native gl_smoke_forward test (shadow pass darkens a blob, fog tints the far floor), run on
// WebGL 2 through the shared GL module, then an animated view of the scene.
#include <fuhgl/app.hpp>
#include <fuhgl/cam.hpp>
#include <fuhgl/gl/error.hpp>
#include <fuhgl/gl/info.hpp>
#include <fuhgl/gl/state.hpp>
#include <fuhgl/render.hpp>
#include <emscripten.h>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

namespace {
using namespace fuhgl;
namespace m = fuhgl::math;

constexpr int kSize = 192; // same size as gl_smoke_forward

struct Scene {
    render::ForwardRenderer checker;  // fixed size: pixel checks
    render::ForwardRenderer view;     // canvas size: what the user sees
    render::Mesh floor, caster, pillar;
    std::vector<render::DrawItem> items;
    FirstPersonCamera camera;
    int frames = 0, viewW = 0, viewH = 0;
    std::string failure;
};

std::unique_ptr<App> app;
std::unique_ptr<Scene> scene;

void status(const char* result, const std::string& message) {
    EM_ASM({
        document.documentElement.dataset.result = UTF8ToString($0);
        document.getElementById('status').textContent = UTF8ToString($1);
    }, result, message.c_str());
}

void setData(const char* key, const std::string& value) {
    EM_ASM({ document.documentElement.dataset[UTF8ToString($0)] = UTF8ToString($1); }, key, value.c_str());
}

void setupRenderer(render::ForwardRenderer& r) {
    r.enableShadows(256);
    r.setShadowSceneBounds({0.f, 0.5f, 0.f}, 7.f);
    r.setAmbient({0.10f, 0.10f, 0.11f});
    r.setClearColor({0.05f, 0.06f, 0.09f});
    r.addLight(render::Light::directional({0.55f, -1.f, 0.3f}, {1.f, 0.9f, 0.75f}, 1.5f));
}

std::vector<unsigned char> renderImage(Scene& s, bool shadows) {
    if (shadows) s.checker.enableShadows(256);
    else s.checker.disableShadows();
    s.checker.render(s.camera, s.items, kSize, kSize);
    std::vector<unsigned char> px(static_cast<size_t>(kSize) * kSize * 4, 0);
    s.checker.target()->bind();
    gl::readPixels(0, 0, kSize, kSize, gl::GL_RGBA, gl::GL_UNSIGNED_BYTE, px.data());
    Framebuffer::unbind();
    return px;
}

// The checks of tests/gl_smoke_forward.cpp, with the same thresholds.
bool runChecks(Scene& s) {
    const std::vector<unsigned char> withShadow = renderImage(s, true);
    const std::vector<unsigned char> noShadow = renderImage(s, false);
    int darker = 0, lit = 0;
    for (size_t i = 0; i < withShadow.size(); i += 4) {
        if (static_cast<int>(noShadow[i]) - static_cast<int>(withShadow[i]) > 12) ++darker;
        if (noShadow[i] > 100) ++lit;
    }
    s.checker.setFog({1.f, 0.f, 0.f}, 0.3f);
    const std::vector<unsigned char> fogged = renderImage(s, false);
    s.checker.setFog({0.f, 0.f, 0.f}, 0.f);
    int redFar = 0, redFarUnfogged = 0;
    for (size_t o = 0; o < fogged.size(); o += 8) {
        if (fogged[o] > 140 && fogged[o + 1] < 70) ++redFar;
        if (noShadow[o] > 140 && noShadow[o + 1] < 70) ++redFarUnfogged;
    }
    setData("lit", std::to_string(lit));
    setData("darker", std::to_string(darker));
    setData("redFar", std::to_string(redFar));
    setData("redFarUnfogged", std::to_string(redFarUnfogged));
    const gl::Error error = gl::lastError();
    setData("glError", error == gl::Error::NoError ? "none" : std::to_string(static_cast<int>(error)));
    if (lit <= 500) s.failure = "floor not lit (" + std::to_string(lit) + ")";
    else if (darker <= 150) s.failure = "no shadow blob (" + std::to_string(darker) + ")";
    else if (darker >= lit / 4) s.failure = "shadow covers the whole floor (" + std::to_string(darker) + ")";
    else if (redFar <= 300 || redFarUnfogged >= redFar / 4) s.failure = "fog check failed";
    else if (error != gl::Error::NoError) s.failure = "GL error " + std::to_string(static_cast<int>(error));
    return s.failure.empty();
}

bool init(Window& window) {
    scene = std::make_unique<Scene>();
    Scene& s = *scene;
    const gl::DeviceInfo info = gl::queryDeviceInfo();
    setData("api", gl::apiFamilyName(info.api.family));
    setData("glsl", gl::glslTargetName(gl::activeGlslTarget()));
    render::shapes::box(s.floor, {6.f, 0.25f, 6.f}, {0.6f, 0.6f, 0.62f});
    render::shapes::box(s.caster, {0.6f, 1.2f, 0.6f}, {0.9f, 0.35f, 0.25f});
    render::shapes::box(s.pillar, {0.35f, 0.9f, 0.35f}, {0.3f, 0.55f, 0.9f});
    s.items = {
        {&s.floor, nullptr, m::translate({0.f, -0.25f, 0.f})},
        {&s.caster, nullptr, m::translate({-0.5f, 1.2f, 0.2f})},
    };
    s.camera.position = {0.f, 4.f, 8.f};
    s.camera.pitch = -0.38f;
    if (!s.checker.create(kSize, kSize)) {
        s.failure = "ForwardRenderer::create failed";
        return false;
    }
    setupRenderer(s.checker);
    const bool ok = runChecks(s);
    s.viewW = window.framebufferWidth();
    s.viewH = window.framebufferHeight();
    if (!s.view.create(s.viewW > 0 ? s.viewW : 640, s.viewH > 0 ? s.viewH : 360)) {
        s.failure = "view renderer create failed";
        return false;
    }
    setupRenderer(s.view);
    s.view.setShadowStrength(0.85f);
    s.items.push_back({&s.pillar, nullptr, m::translate({1.4f, 0.9f, -0.6f})});
    return ok;
}

void renderFrame(Window& window, float) {
    Scene& s = *scene;
    ++s.frames;
    const int w = window.framebufferWidth(), h = window.framebufferHeight();
    if (w <= 8 || h <= 8) return;
    if (w != s.viewW || h != s.viewH) {
        s.view.resize(w, h);
        s.viewW = w;
        s.viewH = h;
    }
    // orbit the camera around the scene
    const float a = static_cast<float>(s.frames) * 0.01f;
    s.camera.position = {8.f * std::sin(a), 4.f, 8.f * std::cos(a)};
    s.camera.yaw = -a; // forward = (sin yaw, ., -cos yaw) points at the origin
    s.view.render(s.camera, s.items, w, h);
    s.view.blitToScreen();
    setData("frames", std::to_string(s.frames));
    if (s.frames == 1)
        status("passed", "WebGL 2: ForwardRenderer with shadows and fog (same checks as gl_smoke_forward)");
}

void shutdown(Window&, AppStopReason) { scene.reset(); }
} // namespace

int main() {
    app = std::make_unique<App>();
    app->setTitle("FuhGLCore – WebGL 2 forward renderer").setSize(640, 360)
        .onInit([](Window& w) {
            const bool ok = init(w);
            if (!ok) status("failed", scene ? scene->failure : "init failed");
            return ok;
        })
        .onRender(renderFrame)
        .onShutdown(shutdown);
    const int result = app->run();
    if (result != 0 && !scene) status("unsupported", "WebGL 2 or browser canvas unavailable.");
    return result;
}
