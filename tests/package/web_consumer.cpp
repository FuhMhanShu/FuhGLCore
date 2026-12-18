// W3: web SDK consumer, built with fuhgl_add_web_executable() against the installed package (or
// a source checkout). Renders a lit box with ForwardRenderer, checks the brightest pixel and keeps
// drawing; tests/web/consumer-smoke.mjs reads the result from the page.
#include <fuhgl/app.hpp>
#include <fuhgl/cam.hpp>
#include <fuhgl/gl/info.hpp>
#include <fuhgl/gl/state.hpp>
#include <fuhgl/render.hpp>
#include <emscripten.h>
#include <memory>
#include <string>
#include <vector>

namespace {
using namespace fuhgl;

struct Scene {
    render::ForwardRenderer renderer;
    render::Mesh box;
    std::vector<render::DrawItem> items;
    FirstPersonCamera camera;
    int frames = 0;
};
std::unique_ptr<App> app;
std::unique_ptr<Scene> scene;

void report(const char* result, const std::string& text, int brightest) {
    EM_ASM({
        const d = document.documentElement.dataset;
        d.result = UTF8ToString($0);
        d.brightest = String($2);
        document.getElementById('status').textContent = UTF8ToString($1);
    }, result, text.c_str(), brightest);
}

bool init(Window& window) {
    scene = std::make_unique<Scene>();
    Scene& s = *scene;
    const int w = window.framebufferWidth() > 0 ? window.framebufferWidth() : 640;
    const int h = window.framebufferHeight() > 0 ? window.framebufferHeight() : 360;
    if (!s.renderer.create(w, h)) return false;
    s.renderer.setClearColor({0.05f, 0.06f, 0.09f});
    s.renderer.setAmbient({0.12f, 0.12f, 0.14f});
    s.renderer.addLight(render::Light::directional({0.5f, -0.8f, -1.f}, {1.f, 0.95f, 0.85f}, 1.4f));
    render::shapes::box(s.box, {1.f, 1.f, 1.f}, {0.85f, 0.45f, 0.2f});
    s.items.push_back({&s.box, nullptr, math::Mat4{}});
    s.camera.position = {0.f, 0.f, 4.f};
    return true;
}

void frame(Window& window, float) {
    Scene& s = *scene;
    const int w = window.framebufferWidth(), h = window.framebufferHeight();
    if (w <= 8 || h <= 8) return;
    s.items[0].model = math::rotateX(0.45f) * math::rotateY(0.6f + 0.01f * static_cast<float>(s.frames));
    s.renderer.render(s.camera, s.items, w, h);
    if (++s.frames == 1) {
        // brightest pixel of the frame: the lit faces of the box
        std::vector<unsigned char> px(static_cast<size_t>(w) * h * 4, 0);
        s.renderer.target()->bind();
        gl::readPixels(0, 0, w, h, gl::GL_RGBA, gl::GL_UNSIGNED_BYTE, px.data());
        Framebuffer::unbind();
        int red = 0, blue = 0;
        for (size_t i = 0; i < px.size(); i += 4)
            if (px[i] > red) {
                red = px[i];
                blue = px[i + 2];
            }
        const bool lit = red > 120 && red > blue + 40;
        report(lit ? "passed" : "failed", lit ? "FuhGLCore web SDK: lit box rendered" : "box not lit", red);
    }
    s.renderer.blitToScreen();
}
} // namespace

int main() {
    app = std::make_unique<App>();
    app->setTitle("FuhGLCore web SDK consumer").setSize(640, 360)
        .onInit([](Window& w) {
            const bool ok = init(w);
            if (!ok) report("failed", "ForwardRenderer::create failed", 0);
            return ok;
        })
        .onRender(frame)
        .onShutdown([](Window&, AppStopReason) { scene.reset(); });
    return app->run();
}
