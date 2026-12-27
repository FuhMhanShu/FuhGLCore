// While a mouse button is held AppKit reports motion as "dragged" events. They must reach the cursor callback like
// ordinary motion, or nothing can be dragged on a Mac. Posts synthetic events; skipped (77) without a window server.
#import <Cocoa/Cocoa.h>

#include <fuhgl/window.hpp>

#include <cstdio>

int main() {
    fuhgl::Window window;
    if (!window.create("drag", 200, 100)) { std::puts("no window: skipped"); return 77; }
    int moves = 0, presses = 0, releases = 0;
    double x = -1.0, y = -1.0;
    window.setCursorPosCallback([&](double cx, double cy) { ++moves; x = cx; y = cy; });
    window.setMouseButtonCallback([&](fuhgl::MouseButton, fuhgl::Action action) { ++(action == fuhgl::Action::Press ? presses : releases); });
    const auto post = [](NSEventType type, double px, double py) {
        NSEvent* event = [NSEvent mouseEventWithType:type location:NSMakePoint(px, py) modifierFlags:0 timestamp:0 windowNumber:0 context:nil
                                         eventNumber:0 clickCount:1 pressure:1.f];
        [NSApp postEvent:event atStart:NO];
    };
    int failures = 0;
    const auto check = [&](bool ok, const char* what) { if (!ok) { std::printf("FAILED: %s (moves %d at %g/%g)\n", what, moves, x, y); ++failures; } };
    window.pollEvents();
    moves = 0;
    post(NSEventTypeLeftMouseDragged, 50, 60);
    window.pollEvents();
    check(moves >= 1 && x == 50.0 && y == 40.0, "left drag");
    moves = 0;
    post(NSEventTypeRightMouseDragged, 70, 20);
    window.pollEvents();
    check(moves >= 1 && x == 70.0 && y == 80.0, "right drag");
    moves = 0;
    post(NSEventTypeOtherMouseDragged, 10, 90);
    window.pollEvents();
    check(moves >= 1 && x == 10.0 && y == 10.0, "middle drag");
    check(presses == 0 && releases == 0, "motion is no click");
    if (!failures) std::puts("drag events arrive");
    return failures ? 1 : 0;
}
