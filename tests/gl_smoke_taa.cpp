// Headless smoke test for F32 TAA in DeferredRenderer: with taaEnabled the G-buffer is
// rendered with Halton subpixel jitter and accumulated over frames. Measured in HDR float
// on the post-graph resources ("ssr" = raw jittered frame, "taa" = accumulated), because
// the subpixel jitter is quantized away in the 8-bit LDR output. The scene uses flat
// shaded surfaces (only silhouette edges move under jitter) so the TAA neighborhood clamp
// does not dominate the convergence measurement.
// Skips cleanly without GL >= 3.3.

#include <fuhgl/fuhgl.hpp>
#include <fuhgl/render.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

int g_failures = 0;
void expect(bool cond, const char* what) {
    std::fprintf(stderr, "  [%s] %s\n", cond ? "ok" : "FAIL", what);
    if (!cond) ++g_failures;
}

double meanAbsDiff(const std::vector<float>& a, const std::vector<float>& b) {
    double s = 0.0;
    for (size_t i = 0; i < a.size(); i += 4) s += std::abs(static_cast<double>(a[i]) - static_cast<double>(b[i]));
    return s / (a.size() / 4);
}
double meanAbs(const std::vector<float>& a) {
    double s = 0.0;
    for (size_t i = 0; i < a.size(); i += 4) s += std::abs(static_cast<double>(a[i]));
    return s / (a.size() / 4);
}

} // namespace

int main() {
#ifndef _WIN32
    if (!std::getenv("FUHGL_BACKEND")) setenv("FUHGL_BACKEND", "surfaceless", 0);
#else
    if (!std::getenv("FUHGL_BACKEND")) _putenv_s("FUHGL_BACKEND", "surfaceless");
#endif

    fuhgl::Window window;
    if (!window.create("gl_smoke_taa", 128, 128)) {
        std::fprintf(stderr, "gl_smoke_taa: no GL context — SKIP\n");
        return 77;
    }
    if (!fuhgl::gl::version().atLeast(3, 3)) {
        std::fprintf(stderr, "gl_smoke_taa: context below GL 3.3 — SKIP\n");
        return 77;
    }

    const int W = 128, H = 128;
    fuhgl::render::DeferredRenderer r;
    if (!r.create(W, H)) {
        std::fprintf(stderr, "gl_smoke_taa: renderer create failed\n");
        return 1;
    }
    r.ssaoEnabled = false;
    r.godRaysEnabled = false;
    r.ssrEnabled = false;

    // flat shaded floor + boxes: subpixel jitter moves the silhouette edges
    fuhgl::render::Mesh floorMesh, boxA, boxB, boxC;
    // 8x8 tiles instead of one big box: the Apple Software Renderer now and then drops whole triangles that
    // reach far past the screen edges (see gl_smoke_csm), and two equal frames then differ.
    fuhgl::render::shapes::box(floorMesh, {1.f, 0.25f, 1.f}, {0.55f, 0.55f, 0.58f});
    fuhgl::render::shapes::box(boxA, {0.9f, 1.4f, 0.9f}, {0.8f, 0.3f, 0.25f});
    fuhgl::render::shapes::box(boxB, {0.7f, 0.7f, 0.7f}, {0.25f, 0.5f, 0.85f});
    fuhgl::render::shapes::box(boxC, {0.6f, 1.0f, 0.6f}, {0.3f, 0.75f, 0.4f});

    fuhgl::FirstPersonCamera cam;
    cam.position = {0.f, 1.4f, 3.4f};
    cam.pitch = -0.42f;

    fuhgl::render::SceneView scene;
    scene.camera = &cam;
    scene.width = W;
    scene.height = H;
    scene.aspect = 1.f;
    scene.clearColor = {0.05f, 0.06f, 0.09f};
    scene.ambient = {0.15f, 0.15f, 0.17f};
    for (int tz = 0; tz < 8; ++tz)
        for (int tx = 0; tx < 8; ++tx)
            scene.items.push_back({&floorMesh, nullptr, fuhgl::math::translate({-7.f + 2.f * static_cast<float>(tx), -0.25f, -7.f + 2.f * static_cast<float>(tz)})});
    scene.items.push_back({&boxA, nullptr, fuhgl::math::translate({-1.1f, 0.7f, -0.4f})});
    scene.items.push_back({&boxB, nullptr, fuhgl::math::translate({0.9f, 0.35f, 0.3f})});
    scene.items.push_back({&boxC, nullptr, fuhgl::math::translate({0.1f, 0.5f, -1.6f})});
    scene.lights.push_back(fuhgl::render::Light::directional({0.4f, -1.f, 0.3f}, {1.f, 0.95f, 0.85f}, 1.2f));

    // read an HDR (float) resource of the post graph
    fuhgl::Framebuffer hdrFbo;
    hdrFbo.create();
    hdrFbo.setSize(W, H);
    auto readHdr = [&](const char* res) {
        const fuhgl::Texture* t = r.postGraph().texture(res);
        std::vector<float> px(static_cast<size_t>(W) * H * 4, 0.f);
        if (t) {
            hdrFbo.bind();
            hdrFbo.attachTexture2D(0, *t);
            fuhgl::gl::readPixels(0, 0, W, H, fuhgl::gl::GL_RGBA, fuhgl::gl::GL_FLOAT, px.data());
        }
        return px;
    };
    auto renderFrame = [&]() {
        r.render(scene);
        fuhgl::gl::flush();
    };

    // TAA off: two frames must be identical (no jitter) and the readback non-zero
    r.taaEnabled = false;
    renderFrame();
    const auto rawOffA = readHdr("ssr");
    renderFrame();
    const auto rawOffB = readHdr("ssr");
    const double lumOff = meanAbs(rawOffA);
    const double dOff = meanAbsDiff(rawOffA, rawOffB);
    std::fprintf(stderr, "gl_smoke_taa: lumOff=%.4f dOff=%.6f\n", lumOff, dOff);
    expect(lumOff > 0.005, "HDR readback is non-zero (scene visible)");
    expect(dOff < 0.001, "TAA off: consecutive frames are identical (no jitter)");

    // TAA on: raw jittered frames differ, the first accumulated frame equals the raw
    // frame (uAlpha = 1), history is blended in, and the accumulation stabilizes
    r.taaEnabled = true;
    std::vector<std::vector<float>> raws, accs;
    for (int i = 0; i < 11; ++i) {
        renderFrame();
        raws.push_back(readHdr("ssr"));
        accs.push_back(readHdr("taa"));
    }

    const double dRaw = meanAbsDiff(raws[0], raws[1]);
    const double dFirst = meanAbsDiff(accs[0], raws[0]);
    const double dAcc = meanAbsDiff(accs[9], accs[10]);
    const double dAccRaw = meanAbsDiff(accs[10], raws[10]);
    std::fprintf(stderr, "gl_smoke_taa: dRaw=%.4f dFirst=%.6f dAcc=%.6f dAccRaw=%.6f\n", dRaw, dFirst, dAcc, dAccRaw);
    expect(dRaw > 0.001, "subpixel jitter changes the raw HDR frame");
    expect(dFirst < 0.001, "first TAA frame resolves with alpha=1 (equals the raw frame)");
    expect(dAccRaw > 0.001, "accumulated frame differs from the raw frame (history blended in)");
    expect(dAcc < dRaw * 0.5, "TAA accumulation stabilizes across frames");
    expect(fuhgl::gl::lastError() == fuhgl::gl::Error::NoError, "no GL errors");

    if (g_failures) {
        std::fprintf(stderr, "gl_smoke_taa: FAIL (%d)\n", g_failures);
        return 1;
    }
    std::fprintf(stderr, "gl_smoke_taa: OK\n");
    return 0;
}
