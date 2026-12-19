// PI-3: the same `#version 330 core` source compiled and linked as 330, 140 and 310 es on a real
// (headless) context. For 140 the dropped layout(location) must come back through Program::link().
// Skips (exit 77) when no GL implementation is available.

#include <fuhgl/fuhgl.hpp>

#include <cstdio>
#include <cstdlib>
#include <string>

namespace {

constexpr const char* kVs = R"GLSL(#version 330 core
layout(location = 3) in vec3 aPos;
layout(location = 1) in vec2 aUV;
out vec2 vUV;
void main() { vUV = aUV; gl_Position = vec4(aPos, 1.0); }
)GLSL";

constexpr const char* kFs = R"GLSL(#version 330 core
in vec2 vUV;
layout(location = 0) out vec4 oColor;
void main() { oColor = vec4(vUV, 0.0, 1.0); }
)GLSL";

int g_failures = 0;
void expect(bool cond, const std::string& what) {
    std::fprintf(stderr, "  [%s] %s\n", cond ? "ok" : "FAIL", what.c_str());
    if (!cond) ++g_failures;
}

void runTarget(fuhgl::gl::GlslTarget target) {
    using namespace fuhgl;
    const std::string tag = std::string("GLSL ") + gl::glslTargetName(target);
    gl::setGlslTargetOverride(target);
    Shader vs(Shader::Type::Vertex), fs(Shader::Type::Fragment);
    Program prog;
    prog.create();
    expect(vs.compile(kVs), tag + ": vertex shader compiles " + vs.infoLog());
    expect(fs.compile(kFs), tag + ": fragment shader compiles " + fs.infoLog());
    prog.attach(vs);
    prog.attach(fs);
    expect(prog.link(), tag + ": program links " + prog.infoLog());
    const gl::GLint locPos = gl::functions().glGetAttribLocation(prog.id(), "aPos");
    const gl::GLint locUv = gl::functions().glGetAttribLocation(prog.id(), "aUV");
    expect(locPos == 3, tag + ": aPos keeps location 3 (got " + std::to_string(locPos) + ")");
    expect(locUv == 1, tag + ": aUV keeps location 1 (got " + std::to_string(locUv) + ")");
    const bool converted = target == gl::GlslTarget::Glsl140;
    expect(vs.attributeBindings().empty() == !converted, tag + ": bindings reported only for 140");
    expect(fs.fragOutputBindings().empty() == !converted, tag + ": fragment output bindings only for 140");
}

} // namespace

int main() {
    if (!std::getenv("FUHGL_BACKEND")) {
#ifdef _WIN32
        _putenv_s("FUHGL_BACKEND", "surfaceless");
#else
        setenv("FUHGL_BACKEND", "surfaceless", 0);
#endif
    }
    fuhgl::Window window;
    if (!window.create("gl_smoke_glsl_variants", 64, 64)) {
        std::fprintf(stderr, "gl_smoke_glsl_variants: no GL context available — SKIP\n");
        return 77;
    }
    const auto ver = fuhgl::gl::version();
    std::fprintf(stderr, "gl_smoke_glsl_variants: GL %d.%d\n", ver.major, ver.minor);
    if (!ver.atLeast(3, 1)) { // GDI GL 1.1 on a CI runner: no shader objects at all
        std::fprintf(stderr, "gl_smoke_glsl_variants: context below GL 3.1 — SKIP\n");
        return 77;
    }

    runTarget(fuhgl::gl::GlslTarget::Glsl330);
    runTarget(fuhgl::gl::GlslTarget::Glsl140);
    if (ver.atLeast(4, 3)) // ES 3.1 shaders on desktop need ARB_ES3_1_compatibility (GL 4.5 core has it)
        runTarget(fuhgl::gl::GlslTarget::Glsl310Es);
    else
        std::fprintf(stderr, "  SKIP: 310 es variant needs ARB_ES3_1_compatibility\n");
    if (ver.atLeast(4, 3) || fuhgl::gl::hasExtension("GL_ARB_ES3_compatibility")) // W2: WebGL 2 dialect
        runTarget(fuhgl::gl::GlslTarget::Glsl300Es);
    else
        std::fprintf(stderr, "  SKIP: 300 es variant needs ARB_ES3_compatibility\n");

    // automatic choice: no override -> GL >= 3.3 uses the untouched 330 source
    fuhgl::gl::setGlslTargetOverride(std::nullopt);
    expect(fuhgl::gl::activeGlslTarget() == fuhgl::gl::glslTargetFor(ver), "automatic target follows the context version");
    expect(fuhgl::gl::api().family == fuhgl::gl::ApiFamily::DesktopGL && fuhgl::gl::api().version == ver,
           "desktop context reports the desktop API family");

    std::fprintf(stderr, "gl_smoke_glsl_variants: %s\n", g_failures ? "FAILED" : "OK");
    return g_failures ? 1 : 0;
}
