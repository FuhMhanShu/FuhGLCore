#include "../../src/platform/web_window_detail.hpp"
#include <limits>
#include <cstdio>
using namespace fuhgl::web::detail;
int main() {
    // Explicit runtime checks remain active in Release builds.
    const auto check=[](bool pass) { if (!pass) { std::fprintf(stderr,"web window detail check failed\n"); return false; } return true; };
    const auto normal=canvasExtent(500,250,2,8192,8192);
    const auto clamped=canvasExtent(5000,3000,2,4096,4096);
    const auto hidden=canvasExtent(0,1,1,4096,4096);
    const auto invalid=canvasExtent(std::numeric_limits<double>::quiet_NaN(),1,1,4096,4096);
    return !(check(normal.width==500 && normal.framebufferWidth==1000 && normal.framebufferHeight==500) &&
             check(clamped.framebufferWidth==4096 && clamped.framebufferHeight==4096) &&
             check(hidden.framebufferWidth==0 && invalid.framebufferWidth==0) &&
             check(canvasExtent(500,250,0,8192,8192).framebufferWidth==500) &&
             check(keyFromCode("KeyA")==fuhgl::Key::A && keyFromCode("Digit9")==fuhgl::Key::Digit9) &&
             check(keyFromCode("ArrowRight")==fuhgl::Key::Right && keyFromCode("F12")==fuhgl::Key::F12) &&
             check(keyFromCode("Unidentified")==fuhgl::Key::Unknown) &&
             check(frameDelta(1000,0,false)==0.25 && frameDelta(0,0,true)==1.0/60.0));
}
