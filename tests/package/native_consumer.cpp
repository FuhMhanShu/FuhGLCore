// W3: native package consumer. Needs no GL context: it only checks that headers, the library
// and the CPU-side API link and behave.
#include <fuhgl/fuhgl.hpp>
#include <fuhgl/gl/loader.hpp>
#include <fuhgl/render.hpp>
#include <cstdio>

int main() {
    const fuhgl::gl::Api es = fuhgl::gl::parseApi("OpenGL ES 3.0 Mesa");
    const fuhgl::math::Mat4 m = fuhgl::math::translate({1.f, 2.f, 3.f});
    fuhgl::render::Light sun = fuhgl::render::Light::directional({0.f, -1.f, 0.f}, {1.f, 1.f, 1.f}, 1.f);
    const bool ok = es.family == fuhgl::gl::ApiFamily::GLES && es.version.atLeast(3, 0) && m.m[12] == 1.f &&
                    sun.intensity == 1.f && !fuhgl::gl::isInitialized();
    std::printf("fuhgl_consumer: %s\n", ok ? "OK" : "FAIL");
    return ok ? 0 : 1;
}
