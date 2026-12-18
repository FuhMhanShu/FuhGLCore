// W2a: the portable GL module in the browser. Everything below uses the same
// fuhgl wrappers and `#version 330 core` shaders as the native examples; the
// loader resolves WebGL 2 entry points and Shader::compile() converts the
// sources to GLSL ES 3.00. Capability flags pick the fallbacks: no compute or
// SSBO, float colour targets only with EXT_color_buffer_float, and readback
// through a framebuffer instead of glGetTexImage.
#include <fuhgl/app.hpp>
#include <fuhgl/gl/buffer.hpp>
#include <fuhgl/gl/framebuffer.hpp>
#include <fuhgl/gl/glsl_variants.hpp>
#include <fuhgl/gl/info.hpp>
#include <fuhgl/gl/program.hpp>
#include <fuhgl/gl/renderbuffer.hpp>
#include <fuhgl/gl/shader.hpp>
#include <fuhgl/gl/texture.hpp>
#include <fuhgl/gl/vao.hpp>
#include <fuhgl/math.hpp>
#include <emscripten.h>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

namespace {
using namespace fuhgl;
namespace m = fuhgl::math;

constexpr const char* kSceneVs = R"GLSL(#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aOffset;   // per instance: xyz position, w scale
layout(location = 3) in vec3 aAlbedo;   // per instance colour
uniform mat4 uViewProj;
uniform mat4 uModel;
out vec3 vNormal;
out vec3 vAlbedo;
void main() {
    vec4 world = uModel * vec4(aPos * aOffset.w, 1.0) + vec4(aOffset.xyz, 0.0);
    vNormal = mat3(uModel) * aNormal;
    vAlbedo = aAlbedo;
    gl_Position = uViewProj * world;
}
)GLSL";

constexpr const char* kSceneFs = R"GLSL(#version 330 core
in vec3 vNormal;
in vec3 vAlbedo;
uniform vec3 uLightDir;
layout(location = 0) out vec4 oColor;
void main() {
    float diffuse = max(dot(normalize(vNormal), normalize(uLightDir)), 0.0);
    oColor = vec4(vAlbedo * (0.2 + 0.8 * diffuse), 1.0);
}
)GLSL";

constexpr const char* kPresentVs = R"GLSL(#version 330 core
out vec2 vUV;
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    vUV = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";

constexpr const char* kPresentFs = R"GLSL(#version 330 core
in vec2 vUV;
uniform sampler2D uScene;
layout(location = 0) out vec4 oColor;
void main() { oColor = texture(uScene, vUV); }
)GLSL";

constexpr int kTarget = 256;          // offscreen size, fixed for the pixel checks
constexpr float kClear[3] = {0.055f, 0.095f, 0.14f};

struct Scene {
    Program lit, present;
    Buffer mesh{Buffer::Target::Array}, instances{Buffer::Target::Array};
    VertexArray vao, emptyVao;
    Texture color{Texture::Target::Tex2D};
    Renderbuffer depth;
    Framebuffer target;
    gl::DeviceInfo info;
    std::string floatTarget = "unchecked";
    int frames = 0;
    bool checked = false, passed = false;
    std::string failure;
};

std::unique_ptr<App> app;
std::unique_ptr<Scene> scene;

void status(const char* result, const std::string& message) {
    EM_ASM({
        document.documentElement.dataset.result = UTF8ToString($0);
        document.getElementById('status').textContent = UTF8ToString($1);
    }, result, message.c_str());
}

void setData(const char* key, const std::string& value) {
    EM_ASM({ document.documentElement.dataset[UTF8ToString($0)] = UTF8ToString($1); }, key, value.c_str());
}

bool build(Program& program, const char* vs, const char* fs, std::string& error) {
    Shader v(Shader::Type::Vertex), f(Shader::Type::Fragment);
    if (!v.compile(vs)) { error = "vertex: " + v.infoLog(); return false; }
    if (!f.compile(fs)) { error = "fragment: " + f.infoLog(); return false; }
    program.create();
    program.attach(v);
    program.attach(f);
    if (!program.link()) { error = "link: " + program.infoLog(); return false; }
    return true;
}

// Cube with per-face normals: 36 vertices of position + normal.
std::vector<float> cube() {
    const float n[6][3] = {{0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}};
    std::vector<float> v;
    for (const auto& f : n) {
        const m::Vec3 normal{f[0], f[1], f[2]};
        const m::Vec3 up = std::abs(f[1]) > 0.5f ? m::Vec3{0, 0, 1} : m::Vec3{0, 1, 0};
        const m::Vec3 side = m::cross(up, normal);
        const m::Vec3 c[4] = {normal - side - up, normal + side - up, normal + side + up, normal - side + up};
        for (int i : {0, 1, 2, 0, 2, 3}) {
            const m::Vec3 p = c[i] * 0.5f;
            v.insert(v.end(), {p.x, p.y, p.z, normal.x, normal.y, normal.z});
        }
    }
    return v;
}

// Float colour targets: render-to-RGBA16F only where the capability says so, otherwise the
// documented RGBA8 fallback. Clearing to an HDR value proves the target keeps values above 1.
std::string probeFloatTarget(const gl::Features& features) {
    if (!features.floatRenderTargets) return "fallback-rgba8";
    Texture hdr(Texture::Target::Tex2D);
    hdr.bind(); // the wrappers edit the bound object (no DSA in WebGL)
    hdr.setImage2D(0, gl::GL_RGBA16F, 4, 4, gl::GL_RGBA, gl::GL_HALF_FLOAT, nullptr);
    hdr.setParameteri(gl::GL_TEXTURE_MIN_FILTER, gl::GL_NEAREST);
    hdr.setParameteri(gl::GL_TEXTURE_MAG_FILTER, gl::GL_NEAREST);
    Framebuffer fb;
    fb.create();
    fb.bind();
    fb.attachTexture(Framebuffer::Attachment::Color0, hdr);
    if (fb.status() != gl::GL_FRAMEBUFFER_COMPLETE) {
        Framebuffer::unbind();
        return "incomplete";
    }
    const auto& f = gl::functions();
    f.glViewport(0, 0, 4, 4);
    f.glClearColor(2.5f, 0.5f, 0.f, 1.f);
    f.glClear(gl::GL_COLOR_BUFFER_BIT);
    float px[4] = {};
    f.glReadPixels(1, 1, 1, 1, gl::GL_RGBA, gl::GL_FLOAT, px);
    Framebuffer::unbind();
    return std::abs(px[0] - 2.5f) < 0.01f && std::abs(px[1] - 0.5f) < 0.01f ? "rgba16f" : "clamped";
}

bool init(Window&) {
    scene = std::make_unique<Scene>();
    Scene& s = *scene;
    s.info = gl::queryDeviceInfo();
    const gl::Features& feat = s.info.features;
    setData("api", gl::apiFamilyName(s.info.api.family));
    setData("esVersion", std::to_string(s.info.api.version.major) + "." + std::to_string(s.info.api.version.minor));
    setData("glsl", gl::glslTargetName(gl::activeGlslTarget()));
    setData("compute", feat.compute ? "1" : "0");
    setData("ssbo", feat.shaderStorage ? "1" : "0");
    setData("texReadback", feat.textureReadback ? "1" : "0");
    setData("instancing", feat.instancedArrays ? "1" : "0");
    setData("functions", std::to_string(gl::isInitialized() ? 1 : 0));
    EM_ASM({ console.log(UTF8ToString($0)); }, s.info.report().c_str());

    std::string error;
    if (!build(s.lit, kSceneVs, kSceneFs, error) || !build(s.present, kPresentVs, kPresentFs, error)) {
        s.failure = "shader " + error;
        return false;
    }
    const std::vector<float> mesh = cube();
    s.mesh.bind();
    s.mesh.setData(static_cast<gl::GLsizeiptr>(mesh.size() * sizeof(float)), mesh.data(), Buffer::Usage::StaticDraw);
    // three instances: offset xyz + scale, albedo
    const float inst[] = {
        -0.62f, 0.f, 0.f, 0.5f, 0.9f, 0.4f, 0.2f,
         0.0f,  0.f, 0.f, 0.5f, 0.2f, 0.7f, 0.4f,
         0.62f, 0.f, 0.f, 0.5f, 0.3f, 0.5f, 0.95f,
    };
    s.instances.bind();
    s.instances.setData(sizeof inst, inst, Buffer::Usage::StaticDraw);
    s.vao.create();
    s.vao.bind();
    s.mesh.bind();
    s.vao.setAttrib(0, 3, gl::GL_FLOAT, false, 6 * sizeof(float), 0);
    s.vao.setAttrib(1, 3, gl::GL_FLOAT, false, 6 * sizeof(float), 3 * sizeof(float));
    s.vao.enableAttrib(0);
    s.vao.enableAttrib(1);
    s.instances.bind();
    s.vao.setAttrib(2, 4, gl::GL_FLOAT, false, 7 * sizeof(float), 0);
    s.vao.setAttrib(3, 3, gl::GL_FLOAT, false, 7 * sizeof(float), 4 * sizeof(float));
    s.vao.enableAttrib(2);
    s.vao.enableAttrib(3);
    s.vao.setDivisor(2, 1);
    s.vao.setDivisor(3, 1);
    VertexArray::unbind();
    s.emptyVao.create();

    s.color.bind();
    s.color.setImage2D(0, gl::GL_RGBA8, kTarget, kTarget, gl::GL_RGBA, gl::GL_UNSIGNED_BYTE, nullptr);
    s.color.setParameteri(gl::GL_TEXTURE_MIN_FILTER, gl::GL_LINEAR);
    s.color.setParameteri(gl::GL_TEXTURE_MAG_FILTER, gl::GL_LINEAR);
    s.color.setParameteri(gl::GL_TEXTURE_WRAP_S, gl::GL_CLAMP_TO_EDGE);
    s.color.setParameteri(gl::GL_TEXTURE_WRAP_T, gl::GL_CLAMP_TO_EDGE);
    s.depth.create();
    s.depth.bind();
    s.depth.storage(gl::GL_DEPTH_COMPONENT24, kTarget, kTarget);
    s.target.create();
    s.target.bind();
    s.target.attachTexture(Framebuffer::Attachment::Color0, s.color);
    s.target.attachRenderbuffer(Framebuffer::Attachment::Depth, s.depth);
    if (s.target.status() != gl::GL_FRAMEBUFFER_COMPLETE) {
        s.failure = "offscreen framebuffer incomplete";
        return false;
    }
    Framebuffer::unbind();
    s.floatTarget = probeFloatTarget(feat);
    setData("floatTarget", s.floatTarget);
    const gl::GLenum err = gl::functions().glGetError();
    if (err != gl::GL_NO_ERROR) {
        s.failure = "GL error during setup: " + std::to_string(err);
        return false;
    }
    return true;
}

void drawScene(float angle, bool check) {
    Scene& s = *scene;
    const auto& f = gl::functions();
    s.target.bind();
    f.glViewport(0, 0, kTarget, kTarget);
    f.glEnable(gl::GL_DEPTH_TEST);
    f.glClearColor(kClear[0], kClear[1], kClear[2], 1.f);
    f.glClear(gl::GL_COLOR_BUFFER_BIT | gl::GL_DEPTH_BUFFER_BIT);
    // the check frame is orthographic and unrotated: the front faces look straight at the
    // light, so the expected colour is exactly the albedo; later frames rotate in perspective
    const m::Mat4 viewProj = check ? m::ortho(-1.f, 1.f, -1.f, 1.f, 0.1f, 10.f) * m::translate({0, 0, -3})
                                   : m::perspective(0.8f, 1.f, 0.1f, 10.f) *
                                         m::lookAt({0.f, 0.9f, 2.4f}, {0, 0, 0}, {0, 1, 0});
    const m::Mat4 model = check ? m::Mat4{} : m::rotateY(angle) * m::rotateX(angle * 0.6f);
    s.lit.use();
    s.lit.setUniform("uViewProj", viewProj);
    s.lit.setUniform("uModel", model);
    s.lit.setUniform("uLightDir", check ? m::Vec3{0, 0, 1} : m::Vec3{0.4f, 0.8f, 0.6f});
    s.vao.bind();
    f.glDrawArraysInstanced(gl::GL_TRIANGLES, 0, 36, 3);
    VertexArray::unbind();
    f.glDisable(gl::GL_DEPTH_TEST);
}

bool near(const unsigned char* px, int r, int g, int b) {
    return std::abs(px[0] - r) <= 3 && std::abs(px[1] - g) <= 3 && std::abs(px[2] - b) <= 3 && px[3] == 255;
}

// Readback without glGetTexImage: read the offscreen framebuffer (the W2 fallback path).
bool checkPixels(std::string& why) {
    const auto& f = gl::functions();
    unsigned char bg[4] = {}, left[4] = {}, mid[4] = {}, right[4] = {};
    f.glReadPixels(2, 2, 1, 1, gl::GL_RGBA, gl::GL_UNSIGNED_BYTE, bg);
    // instance centres in NDC x = -0.62, 0, 0.62 -> pixels
    const auto px = [](float ndc) { return static_cast<int>((ndc * 0.5f + 0.5f) * kTarget); };
    f.glReadPixels(px(-0.62f), kTarget / 2, 1, 1, gl::GL_RGBA, gl::GL_UNSIGNED_BYTE, left);
    f.glReadPixels(px(0.f), kTarget / 2, 1, 1, gl::GL_RGBA, gl::GL_UNSIGNED_BYTE, mid);
    f.glReadPixels(px(0.62f), kTarget / 2, 1, 1, gl::GL_RGBA, gl::GL_UNSIGNED_BYTE, right);
    const auto rgb = [](const unsigned char* p) {
        return std::to_string(p[0]) + "," + std::to_string(p[1]) + "," + std::to_string(p[2]);
    };
    setData("pixels", rgb(bg) + ";" + rgb(left) + ";" + rgb(mid) + ";" + rgb(right));
    if (!near(bg, 14, 24, 36)) { why = "background " + rgb(bg); return false; }
    if (!near(left, 230, 102, 51)) { why = "instance 0 " + rgb(left); return false; }
    if (!near(mid, 51, 179, 102)) { why = "instance 1 " + rgb(mid); return false; }
    if (!near(right, 77, 128, 242)) { why = "instance 2 " + rgb(right); return false; }
    return true;
}

void render(Window& window, float) {
    Scene& s = *scene;
    const auto& f = gl::functions();
    ++s.frames;
    if (!s.checked) {
        drawScene(0.f, true);
        std::string why;
        s.passed = checkPixels(why) && f.glGetError() == gl::GL_NO_ERROR;
        s.checked = true;
        if (!s.passed) s.failure = "pixel check failed: " + why;
    } else {
        drawScene(static_cast<float>(s.frames) * 0.02f, false);
    }
    Framebuffer::unbind();
    f.glViewport(0, 0, window.framebufferWidth(), window.framebufferHeight());
    f.glClearColor(kClear[0], kClear[1], kClear[2], 1.f);
    f.glClear(gl::GL_COLOR_BUFFER_BIT);
    const int w = window.framebufferWidth(), h = window.framebufferHeight();
    const int side = w < h ? w : h;
    f.glViewport((w - side) / 2, (h - side) / 2, side, side);
    s.present.use();
    s.present.setUniform("uScene", 0);
    s.color.bind(gl::GL_TEXTURE0);
    s.emptyVao.bind();
    f.glDrawArrays(gl::GL_TRIANGLES, 0, 3);
    VertexArray::unbind();
    setData("frames", std::to_string(s.frames));
    if (s.frames == 1) {
        if (s.passed) status("passed", "WebGL 2: lit instanced scene via the fuhgl GL module (GLSL " +
                                           std::string(gl::glslTargetName(gl::activeGlslTarget())) + ")");
        else {
            status("failed", s.failure);
            app->requestStop();
        }
    }
}

void shutdown(Window&, AppStopReason) { scene.reset(); }
} // namespace

extern "C" EMSCRIPTEN_KEEPALIVE void fuhgl_web_gl_stop() { if (app) app->requestStop(); }

int main() {
    app = std::make_unique<App>();
    app->setTitle("FuhGLCore – WebGL 2 GL module").setSize(640, 360)
        .onInit([](Window& w) {
            const bool ok = init(w);
            if (!ok) status("failed", scene ? scene->failure : "init failed");
            return ok;
        })
        .onRender(render)
        .onShutdown(shutdown);
    const int result = app->run();
    if (result != 0 && !scene) status("unsupported", "WebGL 2 or browser canvas unavailable.");
    return result;
}
