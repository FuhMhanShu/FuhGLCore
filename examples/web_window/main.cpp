#include <fuhgl/window.hpp>
#include <fuhgl/web_frame_loop.hpp>
#include <GLES3/gl3.h>
#include <emscripten.h>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace {
fuhgl::Window window;
fuhgl::web::FrameLoop loop; // destroyed before window
int frameCount = 0, resizeCount = 0, presses = 0, releases = 0, mousePresses = 0, mouseReleases = 0, scrolls = 0;
double pointerX = 0, pointerY = 0, elapsed = 0;
bool rightHeld = false, contextLost = false;

void status(const char* state, const char* message) {
    EM_ASM({
        document.documentElement.dataset.result = UTF8ToString($0);
        document.getElementById('status').textContent = UTF8ToString($1);
    }, state, message);
}

void rect(int x, int y, int width, int height, float red, float green, float blue) {
    glScissor(x, y, width, height);
    glClearColor(red, green, blue, 1);
    glClear(GL_COLOR_BUFFER_BIT);
}
bool pixelIs(int x, int y, int r, int g, int b) {
    GLubyte pixel[4]{};
    glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
    return std::abs(int(pixel[0]) - r) <= 4 && std::abs(int(pixel[1]) - g) <= 4 &&
           std::abs(int(pixel[2]) - b) <= 4 && pixel[3] == 255;
}

bool frame(double delta) {
    window.pollEvents();
    if (window.shouldClose()) {
        status(contextLost ? "context-lost" : "stopped",
               contextLost ? "WebGL 2 context lost — reload to restart." : "Render loop stopped.");
        window.destroy();
        return false;
    }
    const int width = window.framebufferWidth(), height = window.framebufferHeight();
    if (width < 8 || height < 8) return true;
    elapsed += delta;
    glViewport(0, 0, width, height);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0.055f, 0.095f, 0.14f, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    // Edge/corner pixels are a regression test for clipped HiDPI viewports.
    const int corner = std::max(2, std::min(width, height) / 15);
    rect(0, 0, corner, corner, 0.12f, 0.75f, 0.56f);
    rect(width-corner, height-corner, corner, corner, 0.12f, 0.75f, 0.56f);
    const int square = std::max(2, std::min(width, height) / 7);
    const double position = rightHeld ? 0.8 : 0.5 + 0.28 * std::sin(elapsed);
    rect(std::clamp(int(width*position)-square/2, 0, width-square), height/2-square/2,
         square, square, 0.25f, 0.55f, 0.95f);
    glDisable(GL_SCISSOR_TEST);
    if (!pixelIs(1, 1, 31, 191, 143) || !pixelIs(width-2, height-2, 31, 191, 143) ||
        glGetError() != GL_NO_ERROR) {
        status("failed", "Framebuffer edge-pixel check failed.");
        window.destroy();
        return false;
    }
    ++frameCount;
    EM_ASM({
        const d = document.documentElement.dataset;
        d.frames=$0; d.resizes=$1; d.cssWidth=$2; d.cssHeight=$3;
        d.fbWidth=$4; d.fbHeight=$5; d.keyPresses=$6; d.keyReleases=$7;
        d.mousePresses=$8; d.mouseReleases=$9; d.scrolls=$10;
        d.pointerX=$11; d.pointerY=$12; d.held=$13;
        document.getElementById('metrics').textContent =
            'CSS: ' + $2 + ' × ' + $3 + ' | framebuffer: ' + $4 + ' × ' + $5 +
            ' | frames: ' + $0 + ' | keyboard: ' + $6 + '/' + $7 +
            ' | mouse: ' + $8 + '/' + $9 + ' | scroll: ' + $10;
    }, frameCount, resizeCount, window.width(), window.height(), width, height, presses, releases,
       mousePresses, mouseReleases, scrolls, pointerX, pointerY, static_cast<int>(rightHeld));
    status("running", "WebGL 2 active — both framebuffer corners verified.");
    window.swapBuffers();
    return true;
}
} // namespace

int main() {
    window.setResizeCallback([](int, int) { ++resizeCount; });
    window.setKeyCallback([](fuhgl::Key key, fuhgl::Action action) {
        if (action == fuhgl::Action::Press) ++presses;
        if (action == fuhgl::Action::Release) ++releases;
        if (key == fuhgl::Key::Right) rightHeld = action != fuhgl::Action::Release;
        if (key == fuhgl::Key::Escape && action == fuhgl::Action::Press) window.setShouldClose(true);
    });
    window.setMouseButtonCallback([](fuhgl::MouseButton, fuhgl::Action action) {
        if (action == fuhgl::Action::Press) ++mousePresses;
        if (action == fuhgl::Action::Release) ++mouseReleases;
    });
    window.setCursorPosCallback([](double x, double y) { pointerX=x; pointerY=y; });
    window.setScrollCallback([](double, double) { ++scrolls; });
    window.setCloseCallback([] { contextLost = true; });
    if (!window.create("FuhGLCore W1a", 640, 360)) {
        status("unsupported", "WebGL 2 or the browser canvas is unavailable.");
        return 1;
    }
    if (!loop.start(frame)) {
        status("failed", "Could not schedule browser animation frames.");
        return 1;
    }
    return 0; // the browser owns scheduling; globals retain the window/loop
}
