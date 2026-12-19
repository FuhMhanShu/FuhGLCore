// W2c: deferred renderer, post chain and cascaded shadows in the browser. The first frame runs
// the checks of the native gl_smoke_deferred_fx (G-buffer lighting, sky, SSAO, bloom, god rays,
// parallax floor) and gl_smoke_csm (near and far cascades) with the same scenes and thresholds,
// then shows the deferred scene with an orbiting camera.
#include <fuhgl/app.hpp>
#include <fuhgl/cam.hpp>
#include <fuhgl/gl/error.hpp>
#include <fuhgl/gl/info.hpp>
#include <fuhgl/gl/state.hpp>
#include <fuhgl/render.hpp>
#include <emscripten.h>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

namespace {
using namespace fuhgl;
namespace m = fuhgl::math;
namespace proc = fuhgl::render::procedural;
using Pixels = std::vector<unsigned char>;

constexpr int kSize = 192; // same size as the native tests

struct DeferredScene {
    render::DeferredRenderer renderer;
    Texture heightTex, normalTex, bricksTex;
    render::Material floorMat, plainMat, lampMat;
    render::Mesh floor, box, lamp;
    FirstPersonCamera camera;
    render::SceneView scene;
};

struct State {
    DeferredScene check, view;
    int frames = 0, viewW = 0, viewH = 0;
    std::string failure;
};

std::unique_ptr<App> app;
std::unique_ptr<State> state;
bool initRan = false; // onInit reported its own result (state is gone after shutdown)

void status(const char* result, const std::string& message) {
    EM_ASM({
        document.documentElement.dataset.result = UTF8ToString($0);
        document.getElementById('status').textContent = UTF8ToString($1);
    }, result, message.c_str());
}
void setData(const char* key, const std::string& value) {
    EM_ASM({ document.documentElement.dataset[UTF8ToString($0)] = UTF8ToString($1); }, key, value.c_str());
}
void setData(const char* key, long value) { setData(key, std::to_string(value)); }

void fail(const std::string& why) {
    if (state && state->failure.empty()) state->failure = why;
}

Pixels readTarget(Framebuffer& fb, int w, int h) {
    Pixels px(static_cast<size_t>(w) * h * 4, 0);
    fb.bind();
    gl::readPixels(0, 0, w, h, gl::GL_RGBA, gl::GL_UNSIGNED_BYTE, px.data());
    Framebuffer::unbind();
    return px;
}
int countDelta(const Pixels& a, const Pixels& b, int thresh, int sign) { // sign +1: a > b, -1: a < b, 0: |a-b|
    int n = 0;
    for (size_t i = 0; i < a.size(); i += 4) {
        const int d = static_cast<int>(a[i]) - static_cast<int>(b[i]);
        if ((sign > 0 && d > thresh) || (sign < 0 && -d > thresh) || (sign == 0 && std::abs(d) > thresh)) ++n;
    }
    return n;
}
int litOf(const Pixels& px) {
    int lit = 0;
    for (size_t i = 0; i < px.size(); i += 4)
        if (px[i] > 100) ++lit;
    return lit;
}

// --- scene of gl_smoke_deferred_fx -----------------------------------------------------------
bool buildDeferred(DeferredScene& d, int w, int h) {
    d.renderer.ssaoSamples = 16;
    if (!d.renderer.create(w, h)) return false;
    d.renderer.enableShadows(256);
    d.renderer.setShadowSceneBounds({0.f, 0.5f, 0.f}, 7.f);
    d.renderer.ssaoRadius = 0.8f;
    d.renderer.ssaoStrength = 1.5f;
    const proc::Image heightImg = proc::noise(128, 128, 7u, 4);
    d.heightTex = proc::makeTexture(heightImg);
    d.normalTex = proc::makeNormalMap(heightImg, 2.5f);
    d.bricksTex = proc::makeTexture(proc::bricks(256, 256, 6, 8, {0.55f, 0.3f, 0.22f}, {0.75f, 0.72f, 0.68f}));
    d.floorMat = render::materials::parallax(d.bricksTex, d.heightTex, 0.04f, 16);
    d.floorMat.normalMap = &d.normalTex;
    d.plainMat = render::materials::matte({0.6f, 0.55f, 0.5f});
    d.lampMat = render::materials::emissive({1.f, 0.85f, 0.5f}, 8.f);
    render::shapes::box(d.floor, {6.f, 0.25f, 6.f}, {1.f, 1.f, 1.f});
    render::shapes::box(d.box, {0.8f, 1.2f, 0.8f}, {0.3f, 0.5f, 0.9f});
    render::shapes::box(d.lamp, {0.25f, 0.25f, 0.25f}, {1.f, 1.f, 1.f});
    d.camera.position = {0.f, 3.5f, 8.f};
    d.camera.pitch = -0.3f;
    d.scene.camera = &d.camera;
    d.scene.width = w;
    d.scene.height = h;
    d.scene.aspect = static_cast<float>(w) / static_cast<float>(h);
    d.scene.clearColor = {0.05f, 0.06f, 0.09f};
    d.scene.ambient = {0.12f, 0.12f, 0.14f};
    d.scene.items.push_back({&d.floor, &d.floorMat, m::translate({0.f, -0.25f, 0.f})});
    d.scene.items.push_back({&d.box, nullptr, m::translate({-1.6f, 1.2f, -0.5f})});
    d.scene.items.push_back({&d.lamp, &d.lampMat, m::translate({1.8f, 0.25f, 0.8f})});
    d.scene.lights.push_back(render::Light::directional({-0.3f, -0.08f, 1.f}, {1.f, 0.9f, 0.75f}, 1.6f));
    d.scene.lights.push_back(render::Light::point({2.f, 2.5f, 2.f}, {0.5f, 0.65f, 1.f}, 10.f, 12.f));
    return true;
}

Pixels renderDeferred(DeferredScene& d, const render::Material* floorOverride) {
    render::SceneView s = d.scene;
    if (floorOverride) s.items[0].material = floorOverride;
    d.renderer.render(s);
    return readTarget(d.renderer.output(), kSize, kSize);
}

void deferredChecks(DeferredScene& d) {
    const Pixels base = renderDeferred(d, nullptr);
    const int lit = litOf(base);
    const size_t corner = (static_cast<size_t>(kSize - 3) * kSize + 2) * 4;
    setData("deferredLit", lit);
    setData("sky", std::to_string(base[corner]) + "," + std::to_string(base[corner + 1]) + "," + std::to_string(base[corner + 2]));
    if (lit <= 300) fail("deferred: scene not lit (" + std::to_string(lit) + ")");
    if (base[corner + 2] <= base[corner] + 4) fail("deferred: no sky in the corner");

    d.renderer.ssaoEnabled = false;
    const int aoDarker = countDelta(base, renderDeferred(d, nullptr), 8, -1);
    d.renderer.ssaoEnabled = true;
    setData("ssao", aoDarker);
    if (aoDarker <= 20) fail("SSAO darkens nothing (" + std::to_string(aoDarker) + ")");

    const float savedBloom = d.renderer.bloomStrength;
    d.renderer.bloomStrength = 0.f;
    const int bloom = countDelta(base, renderDeferred(d, nullptr), 10, 1);
    d.renderer.bloomStrength = savedBloom;
    setData("bloom", bloom);
    if (bloom <= 20) fail("bloom adds no light (" + std::to_string(bloom) + ")");

    d.renderer.godRaysEnabled = false;
    const Pixels noRays = renderDeferred(d, nullptr);
    d.renderer.godRaysEnabled = true;
    long on = 0, off = 0;
    for (int y = kSize - kSize / 4; y < kSize; ++y)
        for (int x = 0; x < kSize; ++x) {
            const size_t o = (static_cast<size_t>(y) * kSize + x) * 4;
            on += base[o];
            off += noRays[o];
        }
    setData("rays", on - off);
    if (on <= off + 150) fail("god rays add no light (" + std::to_string(on - off) + ")");

    // point-light cube shadow (light 1): a blob, not the whole scene (also in gl_smoke_deferred_fx)
    d.renderer.enablePointShadow(1, 256);
    const int pointDarker = countDelta(renderDeferred(d, nullptr), base, 8, -1);
    d.renderer.disablePointShadow();
    setData("pointShadow", pointDarker);
    if (pointDarker <= 20 || pointDarker >= lit / 4) fail("point shadow (" + std::to_string(pointDarker) + ")");

    const int parallax = countDelta(base, renderDeferred(d, &d.plainMat), 10, 0);
    setData("parallax", parallax);
    if (parallax <= 50) fail("parallax floor equals the plain floor");
}

// --- scene of gl_smoke_csm ---------------------------------------------------------------------
void csmChecks() {
    render::ForwardRenderer renderer;
    if (!renderer.create(kSize, kSize)) {
        fail("CSM renderer create failed");
        return;
    }
    renderer.enableCsmShadows(1024, 4);
    renderer.setShadowZRange(0.5f, 120.f);
    renderer.setShadowSceneBounds({0.f, 0.5f, 0.f}, 12.f);
    renderer.setAmbient({0.10f, 0.10f, 0.11f});
    renderer.setClearColor({0.05f, 0.06f, 0.09f});
    renderer.addLight(render::Light::directional({0.55f, -1.f, 0.3f}, {1.f, 0.9f, 0.75f}, 1.5f));
    if (!renderer.csmShadowsEnabled()) {
        fail("CSM refused by effect gating");
        return;
    }
    render::Mesh floor, caster;
    render::shapes::box(floor, {8.f, 0.25f, 8.f}, {0.6f, 0.6f, 0.62f});
    render::shapes::box(caster, {0.7f, 1.4f, 0.7f}, {0.9f, 0.35f, 0.25f});
    const std::vector<render::DrawItem> items = {
        {&floor, nullptr, m::translate({0.f, -0.25f, 0.f})},
        {&caster, nullptr, m::translate({-0.5f, 1.4f, 0.2f})},
    };
    FirstPersonCamera cam;
    const auto image = [&](const m::Vec3& pos, float pitch, bool csm) {
        if (csm) renderer.enableCsmShadows(1024, 4);
        else renderer.disableCsmShadows();
        cam.position = pos;
        cam.yaw = 0.f;
        cam.pitch = pitch;
        renderer.render(cam, items, kSize, kSize);
        return readTarget(*renderer.target(), kSize, kSize);
    };
    const Pixels nearOff = image({0.f, 4.f, 8.f}, -0.38f, false), nearOn = image({0.f, 4.f, 8.f}, -0.38f, true);
    const Pixels farOff = image({0.f, 14.f, 32.f}, -0.42f, false), farOn = image({0.f, 14.f, 32.f}, -0.42f, true);
    const int nearDarker = countDelta(nearOn, nearOff, 12, -1), nearLit = litOf(nearOff);
    const int farDarker = countDelta(farOn, farOff, 12, -1), farLit = litOf(farOff);
    setData("csmNear", nearDarker);
    setData("csmFar", farDarker);
    setData("csmNearLit", nearLit);
    setData("csmFarLit", farLit);
    if (nearLit <= 500 || farLit <= 1000) fail("CSM floor not lit");
    if (nearDarker <= 100 || nearDarker >= nearLit / 4) fail("CSM near cascade (" + std::to_string(nearDarker) + ")");
    if (farDarker <= 15 || farDarker >= farLit / 4) fail("CSM far cascade (" + std::to_string(farDarker) + ")");
}

bool init(Window& window) {
    state = std::make_unique<State>();
    State& s = *state;
    const gl::DeviceInfo info = gl::queryDeviceInfo();
    setData("api", gl::apiFamilyName(info.api.family));
    setData("floatTargets", info.features.floatRenderTargets ? "1" : "0");
    if (!info.features.floatRenderTargets) {
        // documented degradation: no G-buffer without float colour targets
        status("unsupported", "WebGL 2 without EXT_color_buffer_float: the deferred renderer needs float targets.");
        return false;
    }
    if (!buildDeferred(s.check, kSize, kSize)) {
        fail("DeferredRenderer::create failed");
        return false;
    }
    deferredChecks(s.check);
    csmChecks();
    const gl::Error error = gl::lastError();
    setData("glError", error == gl::Error::NoError ? "none" : std::to_string(static_cast<int>(error)));
    if (error != gl::Error::NoError) fail("GL error " + std::to_string(static_cast<int>(error)));
    s.viewW = window.framebufferWidth() > 0 ? window.framebufferWidth() : 640;
    s.viewH = window.framebufferHeight() > 0 ? window.framebufferHeight() : 360;
    if (!buildDeferred(s.view, s.viewW, s.viewH)) fail("view renderer create failed");
    s.view.renderer.enablePointShadow(1, 512);
    return s.failure.empty();
}

void renderFrame(Window& window, float) {
    State& s = *state;
    ++s.frames;
    const int w = window.framebufferWidth(), h = window.framebufferHeight();
    if (w <= 8 || h <= 8) return;
    if (w != s.viewW || h != s.viewH) {
        s.view.renderer.resize(w, h);
        s.viewW = w;
        s.viewH = h;
    }
    DeferredScene& v = s.view;
    v.scene.width = w;
    v.scene.height = h;
    v.scene.aspect = static_cast<float>(w) / static_cast<float>(h);
    const float a = static_cast<float>(s.frames) * 0.006f;
    v.camera.position = {7.5f * std::sin(a), 3.2f, 7.5f * std::cos(a)};
    v.camera.yaw = -a; // looks at the origin
    v.camera.pitch = -0.32f;
    v.renderer.render(v.scene);
    Framebuffer::blitToDefault(v.renderer.output(), w, h);
    setData("frames", s.frames);
    if (s.frames == 1)
        status("passed", "WebGL 2: deferred renderer (SSAO, bloom, god rays, parallax, point shadow) and cascaded shadows");
}

void shutdown(Window&, AppStopReason) { state.reset(); }
} // namespace

int main() {
    app = std::make_unique<App>();
    app->setTitle("FuhGLCore – WebGL 2 deferred renderer").setSize(640, 360)
        .onInit([](Window& w) {
            initRan = true;
            const bool ok = init(w);
            if (!ok && state && !state->failure.empty()) status("failed", state->failure);
            return ok;
        })
        .onRender(renderFrame)
        .onShutdown(shutdown);
    const int result = app->run();
    if (result != 0 && !initRan) status("unsupported", "WebGL 2 or browser canvas unavailable.");
    return result;
}
