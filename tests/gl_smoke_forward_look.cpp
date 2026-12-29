// Headless test of render::ForwardLook: light from above, sky, haze, colours and the shadow map that is
// drawn on demand. Must also run on OpenGL 3.1 (Raspberry Pi 5), so it only skips without a context.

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
    using namespace fuhgl;
    using math::Vec3;
    const int W = 160, H = 120;
    Window window;
    if (!window.create("gl_smoke_forward_look", W, H)) {
        std::fprintf(stderr, "gl_smoke_forward_look: no GL context — SKIP\n");
        return 77;
    }
    render::ForwardRenderer r;
    if (!r.create(W, H)) { std::fprintf(stderr, "gl_smoke_forward_look: create failed — SKIP\n"); return 77; }

    render::Mesh floor, box;
    // All of it lies in view: the software renderer of macOS drops triangles that cross the edge of the picture.
    render::shapes::box(floor, {3.8f, 0.5f, 15.f}, {0.5f, 0.5f, 0.5f});
    render::shapes::box(box, {1.f, 2.f, 1.f}, {0.5f, 0.5f, 0.5f});
    const std::vector<render::DrawItem> items{{&floor, nullptr, math::translate({0.f, -0.5f, -15.f})}, {&box, nullptr, math::translate({0.f, 2.f, -4.f})}};
    FirstPersonCamera cam;
    cam.position = {0.f, 5.f, 8.f};
    cam.pitch = -0.35f;
    const auto sun = render::Light::directional({1.f, -1.f, 0.f}, {1.f, 1.f, 1.f}, 0.6f);
    r.setLights({sun});
    r.setAmbient({0.3f, 0.3f, 0.3f});
    r.setClearColor({0.f, 0.f, 0.f});

    const Vec3 lit{-3.f, 0.f, -4.f}, behind{2.2f, 0.f, -4.f}, far{-3.6f, 0.f, -20.f};
    const auto pixel = [&](Vec3 at) { // where a point of the scene was drawn
        const auto clip = cam.viewProj(float(W) / float(H)) * math::Vec4{at.x, at.y, at.z, 1.f};
        r.target()->bind();
        unsigned char rgba[4] = {};
        gl::readPixels(int((clip.x / clip.w * 0.5f + 0.5f) * W), int((clip.y / clip.w * 0.5f + 0.5f) * H), 1, 1, gl::GL_RGBA, gl::GL_UNSIGNED_BYTE, rgba);
        Framebuffer::unbind();
        return Vec3{float(rgba[0]), float(rgba[1]), float(rgba[2])};
    };
    const auto show = [&](const char* step) { // for machines nobody can look at
        const auto a = pixel(lit), b = pixel(behind), c = pixel(far);
        std::fprintf(stderr, "  %s: lit %.0f %.0f %.0f, behind %.0f, far %.0f\n", step, a.x, a.y, a.z, b.x, c.x);
    };
    const auto corner = [&] { // the sky
        r.target()->bind();
        unsigned char rgba[4] = {};
        gl::readPixels(3, H - 2, 1, 1, gl::GL_RGBA, gl::GL_UNSIGNED_BYTE, rgba);
        Framebuffer::unbind();
        return Vec3{float(rgba[0]), float(rgba[1]), float(rgba[2])};
    };

    r.render(cam, items, W, H);
    show("plain");
    const auto plainLit = pixel(lit), plainBehind = pixel(behind);
    expect(plainLit.x > 60.f && std::abs(plainLit.x - plainBehind.x) < 6.f, "plain picture: no shadow");
    expect(corner().x == 0.f, "plain picture: clear colour");

    render::ForwardLook look;
    r.setLook(&look);
    r.render(cam, items, W, H);
    show("look");
    expect(std::abs(pixel(lit).x - plainLit.x) < 12.f, "a neutral look is as bright as the plain picture");
    expect(corner().x == 0.f, "no sky unless asked for");

    look.skyTint = {0.8f, 1.f, 1.4f};
    look.sky = true;
    look.clouds = 0.5f;
    r.setLook(&look);
    r.render(cam, items, W, H);
    show("sky");
    const auto cool = pixel(lit), sky = corner();
    expect(cool.z > cool.x + 10.f, "light from the sky colours the ground");
    expect(sky.z > 100.f, "sky behind the scene");

    look = {};
    look.haze = 0.03f;
    look.horizon = look.zenith = {1.f, 1.f, 1.f};
    look.sunColor = {0.f, 0.f, 0.f};
    r.setLook(&look);
    r.render(cam, items, W, H);
    show("look");
    expect(pixel(far).x > pixel(lit).x + 25.f, "haze grows with the distance");

    look = {};
    look.grade = true;
    look.exposure = 3.f;
    r.setLook(&look);
    r.render(cam, items, W, H);
    show("look");
    expect(pixel(lit).x > plainLit.x + 40.f && pixel(lit).x < 255.f, "brighter without clipping");

    look = {};
    r.enableShadows(1024);
    for (const int taps : {1, 4}) {
        look.shadowTaps = taps;
        r.setLook(&look);
        expect(r.drawShadows(cam, {items[1]}, sun, {0.f, 0.f, -4.f}, 12.f), "shadow map drawn on demand");
        r.render(cam, items, W, H);
        r.render(cam, items, W, H); // kept for the next picture
        show("shadow");
        expect(pixel(behind).x < pixel(lit).x * 0.75f, "the box throws a shadow");
        expect(std::abs(pixel(lit).x - plainLit.x) < 12.f, "and nothing else gets darker");
    }
    // A material with a normal map must not take the place of the shadow map.
    Texture bumps(Texture::Target::Tex2D);
    bumps.bind();
    const unsigned char flat[4] = {128, 128, 255, 255};
    bumps.setImage2D(0, gl::GL_RGBA8, 1, 1, gl::GL_RGBA, gl::GL_UNSIGNED_BYTE, flat);
    bumps.setParameteri(gl::GL_TEXTURE_MIN_FILTER, gl::GL_NEAREST);
    render::Material relief;
    relief.builtinShader = true;
    relief.normalMap = &bumps;
    auto bumpy = items;
    bumpy[0].material = &relief;
    r.render(cam, bumpy, W, H);
    expect(pixel(behind).x < pixel(lit).x * 0.75f, "shadows on a surface with a normal map");
    { // normal and height maps, on demand and only near the eye
        const unsigned char leaning[4] = {218, 128, 218, 255}; // towards +u
        bumps.bind();
        bumps.setImage2D(0, gl::GL_RGBA8, 1, 1, gl::GL_RGBA, gl::GL_UNSIGNED_BYTE, leaning);
        render::MeshData sheet;
        for (const float x : {-3.8f, 3.8f}) for (const float z : {-30.f, 0.f}) sheet.vertices.insert(sheet.vertices.end(), {x, 0.f, z, 0.f, 1.f, 0.f, .5f, .5f, .5f, x, z});
        sheet.indices = {0, 1, 3, 0, 3, 2};
        render::Mesh ground;
        ground.setMeshData(sheet);
        const auto see = [&](float metres, Vec3 at) {
            render::ForwardLook close;
            close.relief = metres;
            r.setLook(&close);
            r.render(cam, {{&ground, &relief, math::Mat4{}}}, W, H);
            return pixel(at).x;
        };
        r.disableShadows();
        const float even = see(0.f, lit);
        expect(see(60.f, lit) < even - 15.f, "a normal map that leans away from the sun is darker"); // the sun shines towards +x
        expect(std::abs(see(5.f, lit) - even) < 2.f, "not beyond its distance");
        Texture steps(Texture::Target::Tex2D), stripes(Texture::Target::Tex2D);
        steps.bind();
        const unsigned char low[4] = {0, 0, 0, 255};
        steps.setImage2D(0, gl::GL_RGBA8, 1, 1, gl::GL_RGBA, gl::GL_UNSIGNED_BYTE, low);
        steps.setParameteri(gl::GL_TEXTURE_MIN_FILTER, gl::GL_NEAREST);
        stripes.bind();
        const unsigned char rows[8] = {255, 255, 255, 255, 40, 40, 40, 255};
        stripes.setImage2D(0, gl::GL_RGBA8, 1, 2, gl::GL_RGBA, gl::GL_UNSIGNED_BYTE, rows);
        stripes.setParameteri(gl::GL_TEXTURE_MIN_FILTER, gl::GL_NEAREST);
        stripes.setParameteri(gl::GL_TEXTURE_MAG_FILTER, gl::GL_NEAREST);
        relief.normalMap = nullptr;
        relief.heightMap = &steps;
        relief.albedoTexture = &stripes;
        relief.parallaxScale = .5f;
        int moved = 0;
        for (float z = -2.f; z > -6.f; z -= .1f) moved += std::abs(see(60.f, {-1.f, 0.f, z}) - see(0.f, {-1.f, 0.f, z})) > 20.f;
        expect(moved > 5, "what lies deeper is seen shifted");
        r.setLook(&look);
    }
    r.disableShadows();
    r.render(cam, items, W, H);
    show("look");
    expect(std::abs(pixel(behind).x - pixel(lit).x) < 6.f, "shadows off");

    { // wind bends what is marked, a figure pushes it aside, everything else stands still
        const auto picture = [&](const render::Mesh& mesh, float wind, bool figure) {
            render::ForwardLook windy;
            windy.wind = wind; windy.seconds = 1.f;
            if (figure) { windy.pushCount = 1; windy.pushes[0] = {-0.6f, 0.f, -4.f, 1.6f}; }
            r.setLook(&windy);
            r.render(cam, {{&mesh, nullptr, math::translate({0.f, 0.f, -4.f})}}, W, H);
            r.target()->bind();
            std::vector<unsigned char> all(std::size_t(W * H * 4));
            gl::readPixels(0, 0, W, H, gl::GL_RGBA, gl::GL_UNSIGNED_BYTE, all.data());
            Framebuffer::unbind();
            return all;
        };
        render::MeshData blade;
        for (const float x : {-0.4f, 0.4f}) for (const float y : {0.f, 3.f}) blade.vertices.insert(blade.vertices.end(), {x, y, 0.f, 0.f, 0.f, 1.f, 1.f, 1.f, 1.f, 0.f, 0.f});
        blade.indices = {0, 2, 3, 0, 3, 1};
        render::Mesh stiff, plant;
        stiff.setMeshData(blade);
        render::tagSway(blade, 0.6f);
        plant.setMeshData(blade);
        expect(picture(stiff, 1.f, true) == picture(stiff, 0.f, false), "unmarked meshes ignore wind and figures");
        expect(picture(plant, 0.f, false) == picture(stiff, 0.f, false), "without wind a plant stands as it is");
        expect(picture(plant, 1.f, false) != picture(plant, 0.f, false), "wind bends a plant");
        expect(picture(plant, 0.f, true) != picture(plant, 0.f, false), "a figure pushes a plant aside");
    }

    r.setLook(nullptr);
    r.render(cam, items, W, H);
    show("look");
    expect(std::abs(pixel(lit).x - plainLit.x) < 1.f && corner().x == 0.f, "back to the plain picture");
    // The automatic shadow map of the plain picture still reads plain depth after a look used it.
    r.enableShadows(1024);
    r.setShadowSceneBounds({0.f, 0.f, -4.f}, 12.f);
    r.render(cam, items, W, H);
    show("look");
    expect(pixel(behind).x < pixel(lit).x * 0.75f, "automatic shadows without a look");
    expect(gl::functions().glGetError() == gl::GL_NO_ERROR, "no GL errors");
    std::fprintf(stderr, "gl_smoke_forward_look: %d failures\n", g_failures);
    return g_failures ? 1 : 0;
}
