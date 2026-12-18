// Headless smoke test for F30 cascaded shadow maps: floor + caster box, directional
// light, ForwardRenderer with enableCsmShadows() — the shadow blob must get darker
// both in a near view (cascade 0) and in a far view (a higher cascade).
// Skips cleanly without GL >= 3.3.

#include <fuhgl/fuhgl.hpp>
#include <fuhgl/render.hpp>

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

int g_failures = 0;
void expect(bool cond, const char* what) {
    std::fprintf(stderr, "  [%s] %s\n", cond ? "ok" : "FAIL", what);
    if (!cond) ++g_failures;
}

} // namespace

int main() {
#ifndef _WIN32
    if (!std::getenv("FUHGL_BACKEND")) setenv("FUHGL_BACKEND", "surfaceless", 0);
#else
    if (!std::getenv("FUHGL_BACKEND")) _putenv_s("FUHGL_BACKEND", "surfaceless");
#endif

    fuhgl::Window window;
    if (!window.create("gl_smoke_csm", 192, 192)) {
        std::fprintf(stderr, "gl_smoke_csm: no GL context — SKIP\n");
        return 77;
    }
    if (!fuhgl::gl::version().atLeast(3, 3)) {
        std::fprintf(stderr, "gl_smoke_csm: context below GL 3.3 — SKIP\n");
        return 77;
    }

    const int W = 192, H = 192;
    fuhgl::render::ForwardRenderer renderer;
    if (!renderer.create(W, H)) {
        std::fprintf(stderr, "gl_smoke_csm: renderer create failed\n");
        return 1;
    }
    renderer.enableCsmShadows(1024, 4);
    renderer.setShadowZRange(0.5f, 120.f);
    renderer.setShadowSceneBounds({0.f, 0.5f, 0.f}, 12.f);
    renderer.setAmbient({0.10f, 0.10f, 0.11f});
    renderer.setClearColor({0.05f, 0.06f, 0.09f});
    renderer.addLight(fuhgl::render::Light::directional({0.55f, -1.f, 0.3f}, {1.f, 0.9f, 0.75f}, 1.5f));
    expect(renderer.csmShadowsEnabled() && renderer.cascadeShadowMap() &&
               renderer.cascadeShadowMap()->cascadeCount() == 4,
           "CSM created with 4 cascades");

    fuhgl::render::Mesh floorMesh, caster;
    fuhgl::render::shapes::box(floorMesh, {8.f, 0.25f, 8.f}, {0.6f, 0.6f, 0.62f});
    fuhgl::render::shapes::box(caster, {0.7f, 1.4f, 0.7f}, {0.9f, 0.35f, 0.25f});
    std::vector<fuhgl::render::DrawItem> items = {
        {&floorMesh, nullptr, fuhgl::math::translate({0.f, -0.25f, 0.f})},
        {&caster, nullptr, fuhgl::math::translate({-0.5f, 1.4f, 0.2f})},
    };

    fuhgl::FirstPersonCamera cam;

    auto renderImage = [&](const fuhgl::math::Vec3& camPos, float pitch) {
        cam.position = camPos;
        cam.yaw = 0.f;
        cam.pitch = pitch;
        renderer.render(cam, items, W, H);
        fuhgl::gl::flush();
        std::vector<unsigned char> px(static_cast<size_t>(W) * H * 4, 0);
        renderer.target()->bind();
        fuhgl::gl::readPixels(0, 0, W, H, fuhgl::gl::GL_RGBA, fuhgl::gl::GL_UNSIGNED_BYTE, px.data());
        return px;
    };

    auto countDarker = [](const std::vector<unsigned char>& a, const std::vector<unsigned char>& b) {
        int darker = 0, lit = 0;
        for (size_t i = 0; i < a.size(); i += 4) {
            if (static_cast<int>(b[i]) - static_cast<int>(a[i]) > 12) ++darker;
            if (b[i] > 100) ++lit;
        }
        return std::pair<int, int>{darker, lit};
    };
    auto litOf = [](const std::vector<unsigned char>& px) {
        int lit = 0;
        for (size_t i = 0; i < px.size(); i += 4)
            if (px[i] > 100) ++lit;
        return lit;
    };

    // near view (cascade 0 covers it) and far view (higher cascade); noShadow first
    renderer.disableCsmShadows();
    const auto nearNoShadow = renderImage({0.f, 4.f, 8.f}, -0.38f);
    renderer.enableCsmShadows(1024, 4);
    const auto nearCsm = renderImage({0.f, 4.f, 8.f}, -0.38f);
    // diagnostics (printed always, cheap): GPU, cascade splits and the depth range per layer,
    // so a driver-specific failure (e.g. a layer that stays uncleared) shows in the CI log
    {
        const fuhgl::gl::DeviceInfo info = fuhgl::gl::queryDeviceInfo();
        const fuhgl::render::CascadeShadowMap* c = renderer.cascadeShadowMap();
        std::fprintf(stderr, "gl_smoke_csm: renderer=\"%s\" splits=", info.renderer.c_str());
        for (int i = 0; i <= c->cascadeCount(); ++i) std::fprintf(stderr, "%.2f ", c->splits()[i]);
        std::fprintf(stderr, "\n");
        if (fuhgl::gl::functions().glGetTexImage) {
            const int size = 1024, layers = c->cascadeCount();
            std::vector<float> depth(static_cast<size_t>(size) * size * layers, -1.f);
            fuhgl::gl::activeTexture(fuhgl::gl::GL_TEXTURE0);
            fuhgl::gl::functions().glBindTexture(fuhgl::gl::GL_TEXTURE_2D_ARRAY, c->textureId());
            fuhgl::gl::getTexImage(fuhgl::gl::GL_TEXTURE_2D_ARRAY, 0, fuhgl::gl::GL_DEPTH_COMPONENT,
                                   fuhgl::gl::GL_FLOAT, depth.data());
            for (int l = 0; l < layers; ++l) {
                float lo = 2.f, hi = -2.f;
                long written = 0;
                const size_t n = static_cast<size_t>(size) * size;
                for (size_t i = 0; i < n; ++i) {
                    const float d = depth[static_cast<size_t>(l) * n + i];
                    lo = d < lo ? d : lo;
                    hi = d > hi ? d : hi;
                    if (d < 0.9999f) ++written;
                }
                std::fprintf(stderr, "gl_smoke_csm: layer %d depth min=%.4f max=%.4f written=%ld\n", l, lo, hi, written);
            }
        }
    }
    renderer.disableCsmShadows();
    const auto farNoShadow = renderImage({0.f, 14.f, 32.f}, -0.42f);
    renderer.enableCsmShadows(1024, 4);
    const auto farCsm = renderImage({0.f, 14.f, 32.f}, -0.42f);

    const auto [nearDarker, nearLit] = countDarker(nearCsm, nearNoShadow);
    const auto [farDarker, farLit] = countDarker(farCsm, farNoShadow);
    std::fprintf(stderr,
                 "gl_smoke_csm: near darker=%d lit=%d (csmLit=%d) | far darker=%d lit=%d (csmLit=%d) | center near csm=%d noshadow=%d\n",
                 nearDarker, nearLit, litOf(nearCsm), farDarker, farLit, litOf(farCsm),
                 nearCsm[(H / 2 * W + W / 2) * 4], nearNoShadow[(H / 2 * W + W / 2) * 4]);
    {   // diagnostics: repeat the near pair (first-frame effects show as a difference)
        renderer.disableCsmShadows();
        const auto again = renderImage({0.f, 4.f, 8.f}, -0.38f);
        renderer.enableCsmShadows(1024, 4);
        const auto againCsm = renderImage({0.f, 4.f, 8.f}, -0.38f);
        const auto [d2, l2] = countDarker(againCsm, again);
        std::fprintf(stderr, "gl_smoke_csm: near repeat darker=%d lit=%d | first-pass noshadow lit=%d\n", d2, l2,
                     litOf(nearNoShadow));
    }
    expect(nearLit > 500, "near view: floor is lit");
    expect(nearDarker > 100, "near view: CSM darkens the shadow blob (cascade 0)");
    expect(farLit > 1000, "far view: floor is lit");
    expect(farDarker > 15, "far view: CSM still shadows at distance (higher cascade)");
    // W2: an unreadable cascade (e.g. LINEAR depth on GLES/WebGL) darkens the whole floor
    expect(nearDarker < nearLit / 4 && farDarker < farLit / 4, "the shadows are blobs, not the whole floor");
    expect(fuhgl::gl::lastError() == fuhgl::gl::Error::NoError, "no GL errors");

    if (g_failures) {
        std::fprintf(stderr, "gl_smoke_csm: FAIL (%d)\n", g_failures);
        return 1;
    }
    std::fprintf(stderr, "gl_smoke_csm: OK\n");
    return 0;
}
