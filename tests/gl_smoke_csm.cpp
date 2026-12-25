// Headless smoke test for F30 cascaded shadow maps: floor + caster box, directional
// light, ForwardRenderer with enableCsmShadows() — the shadow blob must get darker
// both in a near view (cascade 0) and in a far view (a higher cascade).
// Skips cleanly without GL >= 3.3.

#include <fuhgl/fuhgl.hpp>
#include <fuhgl/render.hpp>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

int g_failures = 0;
void expect(bool cond, const char* what) {
    std::fprintf(stderr, "  [%s] %s\n", cond ? "ok" : "FAIL", what);
    if (!cond) ++g_failures;
}

// Diagnostics for drivers where the forward pass comes out dark (Apple Software Renderer): the
// validation log of the program left current by the last draw, the units its samplers use with
// what is bound there, and a coarse brightness map of the image.
void dumpDrawState(const char* label) {
    auto& f = fuhgl::gl::functions();
    fuhgl::gl::GLint prog = 0;
    f.glGetIntegerv(fuhgl::gl::GL_CURRENT_PROGRAM, &prog);
    if (prog == 0) return;
    if (f.glValidateProgram) {
        f.glValidateProgram(static_cast<fuhgl::gl::GLuint>(prog));
        fuhgl::gl::GLint ok = 0, len = 0;
        f.glGetProgramiv(static_cast<fuhgl::gl::GLuint>(prog), fuhgl::gl::GL_VALIDATE_STATUS, &ok);
        f.glGetProgramiv(static_cast<fuhgl::gl::GLuint>(prog), 0x8B84 /*GL_INFO_LOG_LENGTH*/, &len);
        std::string log(static_cast<size_t>(len > 1 ? len : 1), '\0');
        if (len > 1) f.glGetProgramInfoLog(static_cast<fuhgl::gl::GLuint>(prog), len, nullptr, &log[0]);
        std::fprintf(stderr, "gl_smoke_csm: [%s] validate=%d log=\"%s\"\n", label, ok, log.c_str());
    }
    if (!f.glGetActiveUniform || !f.glGetUniformiv) return;
    fuhgl::gl::GLint count = 0;
    f.glGetProgramiv(static_cast<fuhgl::gl::GLuint>(prog), 0x8B86 /*GL_ACTIVE_UNIFORMS*/, &count);
    for (fuhgl::gl::GLint i = 0; i < count; ++i) {
        char name[128] = {};
        fuhgl::gl::GLint size = 0;
        fuhgl::gl::GLenum type = 0;
        f.glGetActiveUniform(static_cast<fuhgl::gl::GLuint>(prog), static_cast<fuhgl::gl::GLuint>(i), sizeof(name),
                             nullptr, &size, &type, name);
        const bool sampler = type == 0x8B5E /*2D*/ || type == 0x8DC1 /*2D_ARRAY*/ || type == 0x8B60 /*CUBE*/ ||
                             type == 0x8B62 /*2D_SHADOW*/ || type == 0x8DC4 /*2D_ARRAY_SHADOW*/;
        if (!sampler) continue;
        fuhgl::gl::GLint unit = -1;
        f.glGetUniformiv(static_cast<fuhgl::gl::GLuint>(prog), f.glGetUniformLocation(static_cast<fuhgl::gl::GLuint>(prog), name), &unit);
        fuhgl::gl::activeTexture(fuhgl::gl::GL_TEXTURE0 + static_cast<fuhgl::gl::GLenum>(unit));
        fuhgl::gl::GLint b2d = 0, bArr = 0, bCube = 0;
        f.glGetIntegerv(0x8069 /*GL_TEXTURE_BINDING_2D*/, &b2d);
        f.glGetIntegerv(0x8C1D /*GL_TEXTURE_BINDING_2D_ARRAY*/, &bArr);
        f.glGetIntegerv(0x8514 /*GL_TEXTURE_BINDING_CUBE_MAP*/, &bCube);
        std::fprintf(stderr, "gl_smoke_csm: [%s] sampler %s type=0x%x unit=%d bound 2d=%d array=%d cube=%d\n", label,
                     name, type, unit, b2d, bArr, bCube);
    }
    fuhgl::gl::activeTexture(fuhgl::gl::GL_TEXTURE0);
}

void brightnessMap(const char* label, const std::vector<unsigned char>& px, int w, int h) {
    static const char kRamp[] = " .:-=+*#%@";
    std::fprintf(stderr, "gl_smoke_csm: [%s] red map (top row first)\n", label);
    for (int cy = 11; cy >= 0; --cy) {
        char row[25] = {};
        for (int cx = 0; cx < 24; ++cx) {
            long sum = 0, n = 0;
            for (int y = cy * h / 12; y < (cy + 1) * h / 12; ++y)
                for (int x = cx * w / 24; x < (cx + 1) * w / 24; ++x, ++n) sum += px[(static_cast<size_t>(y) * w + x) * 4];
            row[cx] = kRamp[(n ? sum / n : 0) * 9 / 255];
        }
        std::fprintf(stderr, "gl_smoke_csm:   |%s|\n", row);
    }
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
    {   // diagnostics: the near view in a renderer that never had CSM, a big floor (needs
        // clipping at the screen edges) vs a small one (fully on screen); pixels, depth, errors
        auto& f = fuhgl::gl::functions();
        while (f.glGetError() != 0) {}
        fuhgl::render::ForwardRenderer probe;
        probe.create(W, H);
        probe.setAmbient({0.10f, 0.10f, 0.11f});
        probe.setClearColor({0.f, 0.f, 1.f});
        probe.addLight(fuhgl::render::Light::directional({0.55f, -1.f, 0.3f}, {1.f, 0.9f, 0.75f}, 1.5f));
        fuhgl::render::Mesh big, small, tile2, tile1;
        fuhgl::render::shapes::box(big, {8.f, 0.25f, 8.f}, {0.6f, 0.6f, 0.62f});
        fuhgl::render::shapes::box(small, {1.5f, 0.25f, 1.5f}, {0.6f, 0.6f, 0.62f});
        fuhgl::render::shapes::box(tile2, {2.f, 0.25f, 2.f}, {0.6f, 0.6f, 0.62f});
        fuhgl::render::shapes::box(tile1, {1.f, 0.25f, 1.f}, {0.6f, 0.6f, 0.62f});
        static const char* kVariant[6] = {"big", "small", "big-back", "big-z6", "tiles4", "tiles8"};
        fuhgl::FirstPersonCamera pc;
        pc.position = {0.f, 4.f, 8.f};
        pc.pitch = -0.38f;
        const int probeX[5] = {W / 2, W / 8, W - W / 8, W / 2, W / 2};
        const int probeY[5] = {H / 8, H / 8, H / 8, H / 2, H * 5 / 8};
        for (int variant = 0; variant < 6; ++variant) {
            std::vector<fuhgl::render::DrawItem> it;
            if (variant < 4) {
                const float dz = variant == 2 ? -6.f : variant == 3 ? -2.f : 0.f;
                it.push_back({variant == 1 ? &small : &big, nullptr, fuhgl::math::translate({0.f, -0.25f, dz})});
            } else { // the same 16x16 floor as 4x4 or 8x8 tiles
                const int n = variant == 4 ? 4 : 8;
                const float size = 16.f / static_cast<float>(n);
                for (int tz = 0; tz < n; ++tz)
                    for (int tx = 0; tx < n; ++tx)
                        it.push_back({variant == 4 ? &tile2 : &tile1, nullptr,
                                      fuhgl::math::translate({-8.f + size * (tx + 0.5f), -0.25f,
                                                              -8.f + size * (tz + 0.5f)})});
            }
            probe.render(pc, it, W, H);
            const unsigned err = f.glGetError();
            std::vector<unsigned char> px(static_cast<size_t>(W) * H * 4, 0);
            probe.target()->bind();
            fuhgl::gl::readPixels(0, 0, W, H, fuhgl::gl::GL_RGBA, fuhgl::gl::GL_UNSIGNED_BYTE, px.data());
            std::vector<float> depth(static_cast<size_t>(W) * H, -1.f);
            fuhgl::gl::readPixels(0, 0, W, H, fuhgl::gl::GL_DEPTH_COMPONENT, fuhgl::gl::GL_FLOAT, depth.data());
            const unsigned err2 = f.glGetError();
            int lit = 0, clear = 0;
            for (size_t i = 0; i < px.size(); i += 4) {
                if (px[i] > 100) ++lit;
                if (px[i] == 0 && px[i + 1] == 0 && px[i + 2] == 255) ++clear;
            }
            std::fprintf(stderr, "gl_smoke_csm: probe %s: lit=%d clear=%d err=0x%x/0x%x\n",
                         kVariant[variant], lit, clear, err, err2);
            for (int p = 0; p < 5; ++p) {
                const size_t i = static_cast<size_t>(probeY[p]) * W + probeX[p];
                std::fprintf(stderr, "gl_smoke_csm:   px(%d,%d) rgb=%d,%d,%d depth=%.4f\n", probeX[p], probeY[p],
                             px[i * 4], px[i * 4 + 1], px[i * 4 + 2], depth[i]);
            }
            brightnessMap(kVariant[variant], px, W, H);
        }
        fuhgl::Framebuffer::unbind();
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

    // The 16x16 floor is built from 8x8 tiles: the Apple Software Renderer drops whole triangles
    // of one big floor quad that reach far past the screen edges in the near view (no CSM needed
    // to see it, see the probe above); small tiles keep every triangle close to the viewport.
    fuhgl::render::Mesh floorTile, caster;
    fuhgl::render::shapes::box(floorTile, {1.f, 0.25f, 1.f}, {0.6f, 0.6f, 0.62f});
    fuhgl::render::shapes::box(caster, {0.7f, 1.4f, 0.7f}, {0.9f, 0.35f, 0.25f});
    std::vector<fuhgl::render::DrawItem> items;
    for (int tz = 0; tz < 8; ++tz)
        for (int tx = 0; tx < 8; ++tx)
            items.push_back({&floorTile, nullptr,
                             fuhgl::math::translate({-7.f + 2.f * static_cast<float>(tx), -0.25f,
                                                     -7.f + 2.f * static_cast<float>(tz)})});
    items.push_back({&caster, nullptr, fuhgl::math::translate({-0.5f, 1.4f, 0.2f})});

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
    dumpDrawState("near no-shadow");
    renderer.enableCsmShadows(1024, 4);
    const auto nearCsm = renderImage({0.f, 4.f, 8.f}, -0.38f);
    dumpDrawState("near csm");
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
    {   // casters chosen per cascade: each is asked once, nullptr keeps the cascade and its VP
        fuhgl::render::CascadeShadowMap map;
        expect(map.create(64, 3), "cascade map for the caster choice");
        fuhgl::render::SceneView view, none;
        view.camera = none.camera = &cam;
        view.width = W;
        view.height = H;
        view.items = items;
        const auto sun = fuhgl::render::Light::directional({0.55f, -1.f, 0.3f}, {1.f, 1.f, 1.f}, 1.f);
        std::vector<int> asked;
        map.render(view, cam, sun, {0.f, 0.5f, 0.f}, 12.f, 0.5f, 120.f, [&](int cascade, const fuhgl::math::Mat4&) {
            asked.push_back(cascade);
            return cascade == 1 ? &none : &view;
        });
        expect(asked == std::vector<int>({0, 1, 2}), "every cascade is asked once, in order");
        const auto before0 = map.cascadeVP(0), before2 = map.cascadeVP(2);
        cam.position.x += 5.f;
        map.render(view, cam, sun, {0.f, 0.5f, 0.f}, 12.f, 0.5f, 120.f,
                   [&](int cascade, const fuhgl::math::Mat4&) { return cascade == 2 ? nullptr : &view; });
        const auto same = [](const fuhgl::math::Mat4& a, const fuhgl::math::Mat4& b) {
            for (int i = 0; i < 16; ++i) if (a.m[i] != b.m[i]) return false;
            return true;
        };
        expect(!same(before0, map.cascadeVP(0)) && same(before2, map.cascadeVP(2)), "a kept cascade keeps its VP");
    }
    if (litOf(nearNoShadow) < 15000) { // far below the reference (llvmpipe 21508): show where
        brightnessMap("near no-shadow", nearNoShadow, W, H);
        brightnessMap("near csm", nearCsm, W, H);
        brightnessMap("far no-shadow", farNoShadow, W, H);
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
