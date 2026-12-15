#include <fuhgl/window.hpp>
#include <fuhgl/web_frame_loop.hpp>
#include <fuhgl/web_input.hpp>
#include <GLES3/gl3.h>
#include <emscripten.h>
#include <algorithm>
#include <cmath>

namespace {
fuhgl::Window window;
fuhgl::web::Input input;
fuhgl::web::FrameLoop loop; // destroyed before input and Window
int frames = 0, begins = 0, moves = 0, ends = 0, cancels = 0;
double movementX = 0, movementY = 0;
bool contextLost = false;

void status(const char* result, const char* message) {
    EM_ASM({
        document.documentElement.dataset.result = UTF8ToString($0);
        document.getElementById('status').textContent = UTF8ToString($1);
    }, result, message);
}

void square(int x, int y, int size, int width, int height, float r, float g, float b) {
    const int left = std::clamp(x-size/2, 0, width-1);
    const int bottom = std::clamp(y-size/2, 0, height-1);
    glScissor(left, bottom, std::min(size, width-left), std::min(size, height-bottom));
    glClearColor(r, g, b, 1);
    glClear(GL_COLOR_BUFFER_BIT);
}

bool frame(double) {
    window.pollEvents();
    if (window.shouldClose()) {
        input.stop(); // remove listeners before destroying the window
        window.destroy();
        status(contextLost ? "context-lost" : "stopped",
               contextLost ? "WebGL context lost — reload to restart." : "Input and rendering stopped.");
        return false;
    }
    const auto& data = input.poll();
    for (const auto& event : data.touchEvents) {
        switch (event.phase) {
        case fuhgl::web::TouchPhase::Begin: ++begins; break;
        case fuhgl::web::TouchPhase::Move: ++moves; break;
        case fuhgl::web::TouchPhase::End: ++ends; break;
        case fuhgl::web::TouchPhase::Cancel: ++cancels; break;
        }
    }
    movementX += data.relativeX;
    movementY += data.relativeY;
    const auto pad = std::find_if(data.gamepads.begin(), data.gamepads.end(),
        [](const auto& value) { return value.connected; });
    const bool connected = pad != data.gamepads.end();
    const double axisX = connected ? pad->axes[0] : 0;
    const double axisY = connected ? pad->axes[1] : 0;
    const double button = connected ? pad->buttons[0] : 0;
    const int width = window.framebufferWidth(), height = window.framebufferHeight();
    if (width <= 0 || height <= 0 || window.width() <= 0 || window.height() <= 0) return true;
    glViewport(0, 0, width, height);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(.055f, .095f, .14f, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    // Blue controller marker follows a standard gamepad's left stick.
    square(int(width*(.5 + .35*axisX)), int(height*(.5 - .35*axisY)),
           std::max(3, height/8), width, height, .26f, .58f, .96f);
    // Amber marker represents accumulated relative mouse motion.
    square(int(width*(.5 + .35*std::tanh(movementX/200))),
           int(height*(.25 - .15*std::tanh(movementY/100))),
           std::max(3, height/14), width, height, .97f, .67f, .22f);
    // Each active touch is shown in its own CSS-to-framebuffer position.
    for (const auto& contact : data.contacts) {
        square(int(width*std::clamp(contact.x/window.width(), 0.0, 1.0)),
               int(height*(1-std::clamp(contact.y/window.height(), 0.0, 1.0))),
               std::max(4, height/10), width, height, .10f, .82f, .58f);
    }
    glDisable(GL_SCISSOR_TEST);
    if (glGetError() != GL_NO_ERROR) {
        input.stop();
        window.destroy();
        status("failed", "GL error");
        return false;
    }
    ++frames;
    EM_ASM({
        const d = document.documentElement.dataset;
        const names = (['Unavailable', 'Unlocked', 'Pending', 'Locked', 'Rejected']);
        d.frames=$0; d.lock=$1; d.dx=$2; d.dy=$3; d.contacts=$4;
        d.begins=$5; d.moves=$6; d.ends=$7; d.cancels=$8;
        d.gamepad=$9; d.axisX=$10; d.axisY=$11; d.button=$12;
        d.touchX=$13; d.touchY=$14;
        document.getElementById('lock-state').textContent = names[$1] + ' · Δ ' + Math.round($2) + ', ' + Math.round($3);
        document.getElementById('touch-state').textContent = $4 + ' active · ' + $5 + ' begin · ' + $6 + ' move';
        document.getElementById('gamepad-state').textContent = $9 ? 'Standard · stick ' + $10.toFixed(2) + ', ' + $11.toFixed(2) + ' · button ' + $12.toFixed(2) : 'No focused standard controller';
    }, frames, static_cast<int>(data.pointerLock), movementX, movementY, static_cast<int>(data.contacts.size()),
       begins, moves, ends, cancels, static_cast<int>(connected), axisX, axisY, button,
       data.contacts.empty()?0:data.contacts.front().x, data.contacts.empty()?0:data.contacts.front().y);
    status("running", "WebGL 2 active");
    return true;
}
} // namespace

extern "C" {
EMSCRIPTEN_KEEPALIVE void fuhgl_demo_request_lock() { input.requestPointerLock(); }
EMSCRIPTEN_KEEPALIVE void fuhgl_demo_exit_lock() { input.exitPointerLock(); }
EMSCRIPTEN_KEEPALIVE void fuhgl_demo_stop_input() { window.setShouldClose(true); }
}

int main() {
    window.setCloseCallback([] { contextLost = true; });
    if (!window.create("FuhGLCore W1b – Browser input", 640, 360)) {
        status("unsupported", "WebGL 2 unavailable.");
        return 1;
    }
    if (!input.start() || !loop.start(frame)) {
        input.stop();
        window.destroy();
        status("failed", "Could not start browser input.");
        return 1;
    }
    return 0;
}
