// W2d: image-based lighting, TAA, depth of field and volumetric fog in the browser. The first
// frame runs the checks of the native gl_smoke_pbr, gl_smoke_taa, gl_smoke_dof and
// gl_smoke_volfog tests with the same scenes and thresholds, measures the cost of a GL call
// through the loader's function table against a direct call, then shows a deferred PBR scene
// with IBL, TAA and volumetric fog.
#include <fuhgl/app.hpp>
#include <fuhgl/cam.hpp>
#include <fuhgl/gl/error.hpp>
#include <fuhgl/gl/info.hpp>
#include <fuhgl/gl/state.hpp>
#include <fuhgl/render.hpp>
#include <emscripten.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

void webEffectsDirectUniform1f(int location, float value); // direct_calls.cpp

namespace {
using namespace fuhgl;
namespace m = fuhgl::math;
using Floats = std::vector<float>;

constexpr int kSize = 128; // same size as the native tests

struct ViewScene {
    render::DeferredRenderer renderer;
    Texture sky{Texture::Target::Cube};
    render::Environment env;
    render::Material metal, dielectric, rough;
    render::Mesh floor, boxA, boxB, boxC;
    FirstPersonCamera camera;
    render::SceneView scene;
};

struct State {
    ViewScene view;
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
void setData(const char* key, double value) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.4f", value);
    setData(key, std::string(buffer));
}
void fail(const std::string& why) {
    if (state && state->failure.empty()) state->failure = why;
}
std::string num(double v) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.4f", v);
    return buffer;
}

// HDR (float) readback of a post-graph resource; WebGL 2 allows RGBA/FLOAT reads from float
// colour attachments when EXT_color_buffer_float is enabled
Floats readHdr(Framebuffer& fbo, const Texture* t) {
    Floats px(static_cast<size_t>(kSize) * kSize * 4, 0.f);
    if (!t) return px;
    fbo.bind();
    fbo.attachTexture2D(0, *t);
    gl::readPixels(0, 0, kSize, kSize, gl::GL_RGBA, gl::GL_FLOAT, px.data());
    Framebuffer::unbind();
    return px;
}
double meanAbsDiff(const Floats& a, const Floats& b) {
    double s = 0.0;
    for (size_t i = 0; i < a.size(); i += 4) s += std::abs(static_cast<double>(a[i]) - static_cast<double>(b[i]));
    return s / static_cast<double>(a.size() / 4);
}
double meanAbs(const Floats& a) {
    double s = 0.0;
    for (size_t i = 0; i < a.size(); i += 4) s += std::abs(static_cast<double>(a[i]));
    return s / static_cast<double>(a.size() / 4);
}
size_t at(int x, int y) { return (static_cast<size_t>(y) * kSize + x) * 4; }
double edgeEnergy(const Floats& img, int cx, int cy, int half) {
    double s = 0.0;
    int n = 0;
    for (int y = std::max(1, cy - half); y < std::min(kSize - 1, cy + half); ++y)
        for (int x = std::max(1, cx - half); x < std::min(kSize - 1, cx + half); ++x) {
            s += std::abs(static_cast<double>(img[at(x, y)]) - static_cast<double>(img[at(x + 1, y)]));
            ++n;
        }
    return n > 0 ? s / n : 0.0;
}
double meanDiff(const Floats& a, const Floats& b, int cx, int cy, int half) {
    double s = 0.0;
    int n = 0;
    for (int y = std::max(0, cy - half); y < std::min(kSize, cy + half); ++y)
        for (int x = std::max(0, cx - half); x < std::min(kSize, cx + half); ++x) {
            const size_t i = at(x, y);
            for (int c = 0; c < 3; ++c) s += std::abs(static_cast<double>(a[i + c]) - static_cast<double>(b[i + c])) / 3.0;
            ++n;
        }
    return n > 0 ? s / n : 0.0;
}
double lum(const Floats& img, size_t i) { return 0.2126 * img[i] + 0.7152 * img[i + 1] + 0.0722 * img[i + 2]; }
double meanLum(const Floats& img, int cx, int cy, int half) {
    double s = 0.0;
    int n = 0;
    for (int y = std::max(0, cy - half); y < std::min(kSize, cy + half); ++y)
        for (int x = std::max(0, cx - half); x < std::min(kSize, cx + half); ++x) {
            s += lum(img, at(x, y));
            ++n;
        }
    return n > 0 ? s / n : 0.0;
}
double globalLum(const Floats& img) {
    double s = 0.0;
    for (size_t i = 0; i < img.size(); i += 4) s += lum(img, i);
    return s / static_cast<double>(img.size() / 4);
}
int nanCount(const Floats& img) {
    int n = 0;
    for (size_t i = 0; i < img.size(); i += 4)
        if (!std::isfinite(img[i]) || !std::isfinite(img[i + 1]) || !std::isfinite(img[i + 2])) ++n;
    return n;
}
std::pair<int, int> project(const FirstPersonCamera& cam, const m::Vec3& p) {
    const m::Vec4 c = cam.viewProj(1.f) * m::Vec4(p.x, p.y, p.z, 1.f);
    return {static_cast<int>((c.x / c.w * 0.5f + 0.5f) * kSize), static_cast<int>((c.y / c.w * 0.5f + 0.5f) * kSize)};
}
void grayCube(Texture& cube, unsigned char value) {
    cube.bind();
    std::vector<unsigned char> face(32 * 32 * 3, value);
    for (int f = 0; f < 6; ++f)
        cube.setImageCubeFace(static_cast<Texture::CubeFace>(gl::GL_TEXTURE_CUBE_MAP_POSITIVE_X + f), 0, gl::GL_RGB8,
                              32, gl::GL_RGB, gl::GL_UNSIGNED_BYTE, face.data());
}

// --- gl_smoke_pbr: forward PBR, IBL bake, deferred 5-attachment G-buffer ----------------------
void pbrChecks() {
    Texture cube(Texture::Target::Cube);
    grayCube(cube, 128);
    render::Environment env;
    if (!env.createFromCubemap(cube, 16, 32, 64)) return fail("IBL environment bake failed");
    if (env.prefilterMaxLod() <= 0) fail("IBL: prefilter cubemap has no mip chain");
    if (env.irradianceMap().id() == 0 || env.prefilterMap().id() == 0 || env.brdfLut().id() == 0)
        fail("IBL textures missing");

    render::ForwardPipeline pipeline;
    if (!pipeline.create()) return fail("PBR forward pipeline create failed");
    Texture shotTex(Texture::Target::Tex2D);
    shotTex.bind();
    shotTex.texStorage2D(1, gl::GL_RGBA8, kSize, kSize);
    Renderbuffer depth;
    depth.create();
    depth.bind();
    depth.storage(gl::GL_DEPTH_COMPONENT24, kSize, kSize);
    Framebuffer target;
    target.create();
    target.setSize(kSize, kSize);
    target.bind();
    target.attachTexture2D(0, shotTex);
    target.attachRenderbuffer(Framebuffer::Attachment::Depth, depth);
    if (!target.isComplete()) return fail("PBR target incomplete");
    pipeline.setTarget(&target);

    render::Mesh box;
    render::shapes::box(box, {1.f, 1.f, 1.f}, {0.8f, 0.8f, 0.8f});
    FirstPersonCamera cam;
    cam.position = {0.f, 0.5f, 6.f};
    const render::Light sun = render::Light::directional({0.f, 0.f, -1.f}, {1.f, 1.f, 1.f}, 0.5f);
    const auto sceneWith = [&](const render::Material* mat, const render::Environment* e) {
        render::SceneView scene;
        scene.camera = &cam;
        scene.width = kSize;
        scene.height = kSize;
        scene.aspect = 1.f;
        scene.clearColor = {0.f, 0.f, 0.f};
        scene.ambient = {0.06f, 0.06f, 0.06f};
        scene.items.push_back({&box, mat, m::Mat4{}});
        scene.lights.push_back(sun);
        scene.env = e;
        return scene;
    };
    const auto center = [&](const render::Material* mat, const render::Environment* e) {
        pipeline.render(sceneWith(mat, e));
        unsigned char px[4] = {0, 0, 0, 0};
        target.bind();
        gl::readPixels(kSize / 2, kSize / 2, 1, 1, gl::GL_RGBA, gl::GL_UNSIGNED_BYTE, px);
        Framebuffer::unbind();
        return static_cast<int>(px[0]);
    };
    const render::Material dielectric = render::materials::pbr({0.8f, 0.8f, 0.8f}, 0.f, 0.6f);
    const render::Material metal = render::materials::pbr({0.8f, 0.8f, 0.8f}, 1.f, 0.15f);
    const render::Material roughMetal = render::materials::pbr({0.8f, 0.8f, 0.8f}, 1.f, 1.f);
    const int cDielectric = center(&dielectric, nullptr), cMetal = center(&metal, nullptr);
    const int cRough = center(&roughMetal, nullptr), cEnv = center(&dielectric, &env);
    setData("pbrDielectric", static_cast<long>(cDielectric));
    setData("pbrMetal", static_cast<long>(cMetal));
    setData("pbrRoughMetal", static_cast<long>(cRough));
    setData("pbrDielectricEnv", static_cast<long>(cEnv));
    if (cDielectric <= 60) fail("PBR dielectric not lit (" + std::to_string(cDielectric) + ")");
    if (std::abs(cMetal - cDielectric) <= 8) fail("PBR metal equals dielectric");
    if (std::abs(cRough - cMetal) <= 8) fail("PBR roughness has no effect");
    if (cEnv <= cDielectric + 30) fail("IBL does not brighten the ambient term (" + std::to_string(cEnv) + ")");

    render::DeferredPipeline deferred;
    if (!deferred.create(kSize, kSize)) return fail("deferred PBR pipeline create failed");
    deferred.render(sceneWith(&metal, &env));
    unsigned char dpx[4] = {0, 0, 0, 0};
    deferred.output().bind();
    gl::readPixels(kSize / 2, kSize / 2, 1, 1, gl::GL_RGBA, gl::GL_UNSIGNED_BYTE, dpx);
    // no glGetTexImage on WebGL: read the PBR G-buffer attachment through a framebuffer
    Framebuffer readFbo;
    readFbo.create();
    readFbo.setSize(kSize, kSize);
    readFbo.bind();
    readFbo.attachTexture2D(0, deferred.texPbr());
    unsigned char mpx[4] = {0, 0, 0, 0};
    gl::readPixels(kSize / 2, kSize / 2, 1, 1, gl::GL_RGBA, gl::GL_UNSIGNED_BYTE, mpx);
    Framebuffer::unbind();
    setData("pbrDeferred", static_cast<long>(dpx[0]));
    setData("pbrMetallic", static_cast<long>(mpx[0]));
    if (dpx[0] <= 40) fail("deferred PBR box dark (" + std::to_string(dpx[0]) + ")");
    if (mpx[0] <= 240) fail("G-buffer PBR attachment lost metallic (" + std::to_string(mpx[0]) + ")");
}

// shared floor-and-boxes scene of the TAA/DoF/volfog checks
render::SceneView baseScene(FirstPersonCamera& cam) {
    render::SceneView scene;
    scene.camera = &cam;
    scene.width = kSize;
    scene.height = kSize;
    scene.aspect = 1.f;
    scene.clearColor = {0.05f, 0.06f, 0.09f};
    scene.ambient = {0.15f, 0.15f, 0.17f};
    return scene;
}
bool plainRenderer(render::DeferredRenderer& r) {
    if (!r.create(kSize, kSize)) return false;
    r.ssaoEnabled = false;
    r.godRaysEnabled = false;
    r.ssrEnabled = false;
    return true;
}

// --- gl_smoke_taa -----------------------------------------------------------------------------
void taaChecks() {
    render::DeferredRenderer r;
    if (!plainRenderer(r)) return fail("TAA renderer create failed");
    render::Mesh floor, boxA, boxB, boxC;
    render::shapes::box(floor, {8.f, 0.25f, 8.f}, {0.55f, 0.55f, 0.58f});
    render::shapes::box(boxA, {0.9f, 1.4f, 0.9f}, {0.8f, 0.3f, 0.25f});
    render::shapes::box(boxB, {0.7f, 0.7f, 0.7f}, {0.25f, 0.5f, 0.85f});
    render::shapes::box(boxC, {0.6f, 1.0f, 0.6f}, {0.3f, 0.75f, 0.4f});
    FirstPersonCamera cam;
    cam.position = {0.f, 1.4f, 3.4f};
    cam.pitch = -0.42f;
    render::SceneView scene = baseScene(cam);
    scene.items.push_back({&floor, nullptr, m::translate({0.f, -0.25f, 0.f})});
    scene.items.push_back({&boxA, nullptr, m::translate({-1.1f, 0.7f, -0.4f})});
    scene.items.push_back({&boxB, nullptr, m::translate({0.9f, 0.35f, 0.3f})});
    scene.items.push_back({&boxC, nullptr, m::translate({0.1f, 0.5f, -1.6f})});
    scene.lights.push_back(render::Light::directional({0.4f, -1.f, 0.3f}, {1.f, 0.95f, 0.85f}, 1.2f));
    Framebuffer fbo;
    fbo.create();
    fbo.setSize(kSize, kSize);
    const auto read = [&](const char* res) { return readHdr(fbo, r.postGraph().texture(res)); };

    r.taaEnabled = false;
    r.render(scene);
    const Floats offA = read("ssr");
    r.render(scene);
    const Floats offB = read("ssr");
    const double lumOff = meanAbs(offA), dOff = meanAbsDiff(offA, offB);
    r.taaEnabled = true;
    std::vector<Floats> raws, accs;
    for (int i = 0; i < 11; ++i) {
        r.render(scene);
        raws.push_back(read("ssr"));
        accs.push_back(read("taa"));
    }
    const double dRaw = meanAbsDiff(raws[0], raws[1]), dFirst = meanAbsDiff(accs[0], raws[0]);
    const double dAcc = meanAbsDiff(accs[9], accs[10]), dAccRaw = meanAbsDiff(accs[10], raws[10]);
    setData("taaLum", lumOff);
    setData("taaRaw", dRaw);
    setData("taaFirst", dFirst);
    setData("taaAcc", dAcc);
    setData("taaAccRaw", dAccRaw);
    if (lumOff <= 0.005) fail("TAA: HDR readback is zero");
    if (dOff >= 0.001) fail("TAA off: frames differ (" + num(dOff) + ")");
    if (dRaw <= 0.001) fail("TAA: no subpixel jitter (" + num(dRaw) + ")");
    if (dFirst >= 0.001) fail("TAA: first frame not alpha=1 (" + num(dFirst) + ")");
    if (dAccRaw <= 0.001) fail("TAA: history not blended in (" + num(dAccRaw) + ")");
    if (dAcc >= dRaw * 0.5) fail("TAA: accumulation does not stabilize (" + num(dAcc) + ")");
}

// --- gl_smoke_dof -----------------------------------------------------------------------------
void dofChecks() {
    render::DeferredRenderer r;
    if (!plainRenderer(r)) return fail("DoF renderer create failed");
    r.taaEnabled = false;
    render::Mesh floor, nearBox, farBox;
    render::shapes::box(floor, {8.f, 0.25f, 8.f}, {0.5f, 0.5f, 0.52f});
    render::shapes::box(nearBox, {0.5f, 0.5f, 0.5f}, {0.85f, 0.3f, 0.25f});
    render::shapes::box(farBox, {0.5f, 0.5f, 0.5f}, {0.3f, 0.5f, 0.85f});
    FirstPersonCamera cam;
    cam.position = {0.f, 1.f, 4.f};
    cam.pitch = -0.12f;
    const m::Vec3 nearPos{-1.2f, 0.5f, -1.0f}, farPos{1.2f, 0.5f, -7.0f};
    render::SceneView scene = baseScene(cam);
    scene.items.push_back({&floor, nullptr, m::translate({0.f, -0.25f, 0.f})});
    scene.items.push_back({&nearBox, nullptr, m::translate(nearPos)});
    scene.items.push_back({&farBox, nullptr, m::translate(farPos)});
    scene.lights.push_back(render::Light::directional({0.4f, -1.f, 0.3f}, {1.f, 0.95f, 0.85f}, 1.2f));
    Framebuffer fbo;
    fbo.create();
    fbo.setSize(kSize, kSize);
    const auto [nx, ny] = project(cam, nearPos);
    const auto [fx, fy] = project(cam, farPos);

    r.dofEnabled = false;
    r.render(scene);
    const Floats off = readHdr(fbo, r.postGraph().texture("dof"));
    r.dofEnabled = true;
    r.dofFocusDist = m::length(nearPos - cam.position);
    r.dofFocusRange = 3.f;
    r.dofStrength = 16.f;
    r.dofTaps = 24;
    r.render(scene);
    const Floats on = readHdr(fbo, r.postGraph().texture("dof"));
    const double nearOff = edgeEnergy(off, nx, ny, 10), nearOn = edgeEnergy(on, nx, ny, 10);
    const double farOff = edgeEnergy(off, fx, fy, 10), farOn = edgeEnergy(on, fx, fy, 10);
    setData("dofNearOff", nearOff);
    setData("dofNearOn", nearOn);
    setData("dofFarOff", farOff);
    setData("dofFarOn", farOn);
    if (farOff <= 0.01) fail("DoF: far box has no edges (" + num(farOff) + ")");
    if (farOn >= farOff * 0.7) fail("DoF does not blur the far box (" + num(farOn) + ")");
    if (nearOn <= nearOff * 0.6) fail("DoF blurs the focused near box");
}

// --- gl_smoke_volfog --------------------------------------------------------------------------
void volfogChecks() {
    render::DeferredRenderer r;
    if (!plainRenderer(r)) return fail("volfog renderer create failed");
    r.enableCsmShadows(1024, 4);
    r.setShadowZRange(0.5f, 60.f);
    r.setShadowSceneBounds({0.f, 2.f, 0.f}, 12.f);
    r.setShadowStrength(1.f);
    r.taaEnabled = false;
    render::Mesh floor, caster;
    render::shapes::box(floor, {20.f, 0.25f, 20.f}, {0.5f, 0.5f, 0.52f});
    render::shapes::box(caster, {0.4f, 3.f, 0.2f}, {0.6f, 0.6f, 0.62f});
    FirstPersonCamera cam;
    cam.position = {0.f, 1.2f, 6.f};
    cam.pitch = -0.06f;
    render::SceneView scene = baseScene(cam);
    scene.items.push_back({&floor, nullptr, m::translate({0.f, -0.25f, 0.f})});
    scene.items.push_back({&caster, nullptr, m::translate({0.f, 3.f, 2.f})});
    scene.lights.push_back(render::Light::directional({0.f, -1.f, 0.45f}, {1.f, 0.9f, 0.75f}, 2.5f));
    Framebuffer fbo;
    fbo.create();
    fbo.setSize(kSize, kSize);
    const auto read = [&] { return readHdr(fbo, r.postGraph().texture("volfog")); };
    const auto [fx, fy] = project(cam, {0.5f, 0.f, -18.f});
    const auto [nx, ny] = project(cam, {2.5f, 0.f, 4.5f});
    const auto [sx, sy] = project(cam, {0.f, 0.f, 3.0f});

    r.volFogEnabled = false;
    r.render(scene);
    const Floats off = read();
    r.volFogEnabled = true;
    r.volFogDensity = 0.15f;
    r.volFogColor = {0.75f, 0.80f, 0.88f};
    r.volFogAnisotropy = 0.3f;
    r.volFogHeight = 0.f;
    r.volFogShadows = false;
    r.volFogSteps = 24;
    r.volFogMaxDist = 120.f;
    r.render(scene);
    const Floats on = read();
    r.volFogShadows = true;
    r.render(scene);
    const Floats sh = read();

    const int nans = nanCount(off) + nanCount(on) + nanCount(sh);
    const double farDiff = meanDiff(off, on, fx, fy, 5), nearDiff = meanDiff(off, on, nx, ny, 5);
    const double lumNoSh = meanLum(on, sx, sy, 5), lumSh = meanLum(sh, sx, sy, 5);
    const double gOn = globalLum(on), gSh = globalLum(sh);
    setData("fogNaN", static_cast<long>(nans));
    setData("fogFar", farDiff);
    setData("fogNear", nearDiff);
    setData("fogShaftOff", lumNoSh);
    setData("fogShaftOn", lumSh);
    if (nans != 0) fail("volfog: NaN in the HDR output");
    if (farDiff <= 0.02) fail("volfog: far pixels unchanged (" + num(farDiff) + ")");
    if (nearDiff >= farDiff * 0.7) fail("volfog: near pixels change as much as far ones");
    if (lumNoSh <= 0.01) fail("volfog: shadow window dark");
    if (lumSh >= lumNoSh * 0.75) fail("volFogShadows: no light shaft (" + num(lumSh) + ")");
    if (gSh >= gOn * 0.99) fail("volFogShadows: frame not darker");
}

// --- cost of a GL call through the loader's function table vs. a direct call -----------------
void callCost() {
    constexpr int kCalls = 200000;
    const auto uniform = gl::functions().glUniform1f;
    double best[2] = {1e9, 1e9};
    for (int round = 0; round < 3; ++round) {
        double t0 = emscripten_get_now();
        for (int i = 0; i < kCalls; ++i) uniform(-1, static_cast<float>(i));
        double t1 = emscripten_get_now();
        best[0] = std::min(best[0], t1 - t0);
        t0 = emscripten_get_now();
        for (int i = 0; i < kCalls; ++i) webEffectsDirectUniform1f(-1, static_cast<float>(i));
        t1 = emscripten_get_now();
        best[1] = std::min(best[1], t1 - t0);
    }
    setData("callNs", static_cast<long>(best[0] * 1e6 / kCalls));
    setData("directNs", static_cast<long>(best[1] * 1e6 / kCalls));
}

// --- view: deferred PBR scene with IBL, TAA and volumetric fog --------------------------------
bool buildView(ViewScene& v, int w, int h) {
    if (!v.renderer.create(w, h)) return false;
    v.renderer.ssaoEnabled = false;
    v.renderer.godRaysEnabled = false;
    v.renderer.taaEnabled = true;
    v.renderer.enableCsmShadows(1024, 4);
    v.renderer.setShadowZRange(0.5f, 60.f);
    v.renderer.setShadowSceneBounds({0.f, 1.f, 0.f}, 10.f);
    v.renderer.volFogEnabled = true;
    v.renderer.volFogDensity = 0.03f;
    v.renderer.volFogColor = {0.55f, 0.62f, 0.75f};
    v.renderer.volFogShadows = true;
    grayCube(v.sky, 70);
    if (!v.env.createFromCubemap(v.sky, 16, 32, 64)) return false;
    v.metal = render::materials::pbr({0.95f, 0.75f, 0.35f}, 1.f, 0.2f);
    v.dielectric = render::materials::pbr({0.25f, 0.45f, 0.85f}, 0.f, 0.4f);
    v.rough = render::materials::pbr({0.35f, 0.36f, 0.4f}, 0.f, 0.9f);
    render::shapes::box(v.floor, {8.f, 0.25f, 8.f}, {1.f, 1.f, 1.f});
    render::shapes::box(v.boxA, {0.9f, 1.4f, 0.9f}, {1.f, 1.f, 1.f});
    render::shapes::box(v.boxB, {0.7f, 0.7f, 0.7f}, {1.f, 1.f, 1.f});
    render::shapes::box(v.boxC, {0.4f, 2.4f, 0.4f}, {1.f, 1.f, 1.f});
    v.scene.camera = &v.camera;
    v.scene.clearColor = {0.05f, 0.06f, 0.09f};
    v.scene.ambient = {0.05f, 0.05f, 0.06f};
    v.scene.env = &v.env;
    v.scene.items.push_back({&v.floor, &v.rough, m::translate({0.f, -0.25f, 0.f})});
    v.scene.items.push_back({&v.boxA, &v.metal, m::translate({-1.2f, 1.4f, -0.4f})});
    v.scene.items.push_back({&v.boxB, &v.dielectric, m::translate({1.1f, 0.7f, 0.5f})});
    v.scene.items.push_back({&v.boxC, &v.metal, m::translate({0.3f, 2.4f, -2.2f})});
    v.scene.lights.push_back(render::Light::directional({0.5f, -1.f, 0.35f}, {1.f, 0.9f, 0.75f}, 1.5f));
    return true;
}

bool init(Window& window) {
    state = std::make_unique<State>();
    State& s = *state;
    const gl::DeviceInfo info = gl::queryDeviceInfo();
    setData("api", gl::apiFamilyName(info.api.family));
    setData("floatTargets", info.features.floatRenderTargets ? "1" : "0");
    if (!info.features.floatRenderTargets) {
        status("unsupported", "WebGL 2 without EXT_color_buffer_float: IBL bake, TAA, DoF and fog need float targets.");
        return false;
    }
    pbrChecks();
    taaChecks();
    dofChecks();
    volfogChecks();
    callCost();
    const gl::Error error = gl::lastError();
    setData("glError", error == gl::Error::NoError ? "none" : std::to_string(static_cast<int>(error)));
    if (error != gl::Error::NoError) fail("GL error " + std::to_string(static_cast<int>(error)));
    s.viewW = window.framebufferWidth() > 0 ? window.framebufferWidth() : 640;
    s.viewH = window.framebufferHeight() > 0 ? window.framebufferHeight() : 360;
    if (!buildView(s.view, s.viewW, s.viewH)) fail("view renderer create failed");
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
    ViewScene& v = s.view;
    v.scene.width = w;
    v.scene.height = h;
    v.scene.aspect = static_cast<float>(w) / static_cast<float>(h);
    const float a = static_cast<float>(s.frames) * 0.006f;
    v.camera.position = {6.5f * std::sin(a), 2.6f, 6.5f * std::cos(a)};
    v.camera.yaw = -a; // looks at the origin
    v.camera.pitch = -0.28f;
    v.renderer.render(v.scene);
    Framebuffer::blitToDefault(v.renderer.output(), w, h);
    setData("frames", static_cast<long>(s.frames));
    if (s.frames == 1) status("passed", "WebGL 2: PBR with IBL, TAA, depth of field and volumetric fog");
}

void shutdown(Window&, AppStopReason) { state.reset(); }
} // namespace

int main() {
    app = std::make_unique<App>();
    app->setTitle("FuhGLCore – WebGL 2 effects").setSize(640, 360)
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
