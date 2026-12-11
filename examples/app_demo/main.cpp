// F55: minimal FuhGLCore app using the fuhgl::App framework entry point.
// Draws a clear-color flashing background — no manual event loop needed.
#include <fuhgl/fuhgl.hpp>

#include <cmath>

int main() {
    fuhgl::App app;
    app.setTitle("FuhGLCore App Demo").setSize(800, 600);

    // F54: the app auto-detects the platform and picks matching WindowHints.
    // On a Raspberry Pi 4 it falls back to GL 3.1 automatically.

    float hue = 0.f;
    app.onUpdate([&](float dt) { hue += dt * 0.1f; if (hue > 1.f) hue -= 1.f; });
    app.onRender([&](fuhgl::Window& w, float /*dt*/) {
        const float r = 0.5f + 0.5f * std::sin(hue * 6.2831f);
        const float g = 0.5f + 0.5f * std::sin(hue * 6.2831f + 2.094f);
        const float b = 0.5f + 0.5f * std::sin(hue * 6.2831f + 4.188f);
        fuhgl::gl::clearColor(r, g, b, 1.f);
        fuhgl::gl::clear(fuhgl::gl::ClearBit::Color);
        // swapBuffers() is called automatically by App::run()
    });

    return app.run();
}
