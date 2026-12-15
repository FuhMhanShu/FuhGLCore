// W0: C++/WASM -> actual WebGL 2 context, GLSL ES 300, VBO/VAO, GL draw and
// pixel verification. Deliberately does not use or replace the native loader.
#include "capabilities.hpp"
#include <fuhgl/math/func.hpp>
#include <GLES3/gl3.h>
#include <emscripten.h>
#include <emscripten/html5.h>

#include <array>
#include <cmath>
#include <cstdio>

namespace {

using fuhgl::web_spike::Capabilities;

constexpr const char* kCanvas = "#canvas";
constexpr const char* kVertexSource = R"GLSL(#version 300 es
layout(location = 0) in vec3 aPosition;
uniform mat4 uModel;
void main() { gl_Position = uModel * vec4(aPosition, 1.0); }
)GLSL";
constexpr const char* kFragmentSource = R"GLSL(#version 300 es
precision highp float;
out vec4 outColor;
void main() { outColor = vec4(0.20, 0.80, 0.55, 1.0); }
)GLSL";

void report(const char* state, const char* message) {
    std::printf("%s: %s\n", state, message);
    EM_ASM({
        document.documentElement.dataset.result = UTF8ToString($0);
        document.getElementById('status').textContent = UTF8ToString($1);
    }, state, message);
}

/// Lifetime of the actual GL objects ends while the browser context is current.
/// Keeping the context alive preserves the verified image in the canvas.
struct TriangleResources {
    GLuint vertexShader = 0, fragmentShader = 0, program = 0, vao = 0, vbo = 0;
    ~TriangleResources() {
        if (vbo) glDeleteBuffers(1, &vbo);
        if (vao) glDeleteVertexArrays(1, &vao);
        if (program) glDeleteProgram(program);
        if (vertexShader) glDeleteShader(vertexShader);
        if (fragmentShader) glDeleteShader(fragmentShader);
    }
    TriangleResources() = default;
    TriangleResources(const TriangleResources&) = delete;
    TriangleResources& operator=(const TriangleResources&) = delete;
};

bool compileShader(GLuint shader, const char* source) {
    if (!shader) return false;
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024] = {};
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        std::fprintf(stderr, "Shader error: %s\n", log);
    }
    return ok == GL_TRUE;
}

bool linkProgram(GLuint program) {
    glLinkProgram(program);
    GLint ok = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024] = {};
        glGetProgramInfoLog(program, sizeof(log), nullptr, log);
        std::fprintf(stderr, "Program error: %s\n", log);
    }
    return ok == GL_TRUE;
}

Capabilities queryCapabilities(EMSCRIPTEN_WEBGL_CONTEXT_HANDLE context) {
    Capabilities caps;
    glGetIntegerv(GL_MAX_DRAW_BUFFERS, &caps.maxDrawBuffers);
    glGetIntegerv(GL_MAX_COLOR_ATTACHMENTS, &caps.maxColorAttachments);
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &caps.maxTextureSize);
    caps.floatColorBuffer = emscripten_webgl_enable_extension(context, "EXT_color_buffer_float");
    EM_ASM({
        const inventory = {};
        inventory.maxDrawBuffers = $0;
        inventory.maxColorAttachments = $1;
        inventory.maxTextureSize = $2;
        inventory.floatColorBuffer = !!$3;
        inventory.compute = false;
        inventory.shaderStorage = false;
        document.getElementById('capabilities').textContent = JSON.stringify(inventory, null, 2);
    }, caps.maxDrawBuffers, caps.maxColorAttachments, caps.maxTextureSize,
       static_cast<int>(caps.floatColorBuffer));
    return caps;
}

using Pixel = std::array<GLubyte, 4>;

bool matches(const Pixel& actual, const Pixel& expected) {
    // Small tolerance allows normal framebuffer quantization/dithering.
    for (std::size_t channel = 0; channel < actual.size(); ++channel) {
        if (std::abs(static_cast<int>(actual[channel]) - expected[channel]) > 4)
            return false;
    }
    return true;
}

bool drawVerifiedTriangle(int width, int height) {
    TriangleResources resources;
    resources.vertexShader = glCreateShader(GL_VERTEX_SHADER);
    resources.fragmentShader = glCreateShader(GL_FRAGMENT_SHADER);
    if (!compileShader(resources.vertexShader, kVertexSource) ||
        !compileShader(resources.fragmentShader, kFragmentSource)) return false;

    resources.program = glCreateProgram();
    if (!resources.program) return false;
    glAttachShader(resources.program, resources.vertexShader);
    glAttachShader(resources.program, resources.fragmentShader);
    if (!linkProgram(resources.program)) return false;

    // Use the existing FuhGLCore transform math in the compiled WASM binary.
    const auto model = fuhgl::math::scale({0.85f, 0.85f, 1.0f});
    constexpr float vertices[] = {-0.8f, -0.65f, 0.0f, 0.8f, -0.65f, 0.0f, 0.0f, 0.8f, 0.0f};

    glGenVertexArrays(1, &resources.vao);
    glBindVertexArray(resources.vao);
    glGenBuffers(1, &resources.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, resources.vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), nullptr);

    glViewport(0, 0, width, height);
    glClearColor(0.05f, 0.10f, 0.15f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glUseProgram(resources.program);
    const GLint modelLocation = glGetUniformLocation(resources.program, "uModel");
    if (modelLocation < 0) return false;
    glUniformMatrix4fv(modelLocation, 1, GL_FALSE, model.data());
    glDrawArrays(GL_TRIANGLES, 0, 3);

    // Check an interior fragment AND the untouched background, not just a
    // successful context or a clear colour. readPixels synchronizes the draw.
    Pixel center{}, corner{};
    glReadPixels(width / 2, height / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, center.data());
    glReadPixels(1, 1, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, corner.data());
    std::printf("Center RGBA %u %u %u %u, corner %u %u %u %u\n",
                static_cast<unsigned>(center[0]), static_cast<unsigned>(center[1]),
                static_cast<unsigned>(center[2]), static_cast<unsigned>(center[3]),
                static_cast<unsigned>(corner[0]), static_cast<unsigned>(corner[1]),
                static_cast<unsigned>(corner[2]), static_cast<unsigned>(corner[3]));
    const bool verified = glGetError() == GL_NO_ERROR &&
           matches(center, {51, 204, 140, 255}) && matches(corner, {13, 26, 38, 255});
    glUseProgram(0);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    return verified;
}

} // namespace

int main() {
    EmscriptenWebGLContextAttributes attributes;
    emscripten_webgl_init_context_attributes(&attributes);
    attributes.majorVersion = 2;
    attributes.minorVersion = 0;
    attributes.alpha = false;
    attributes.antialias = false;
    attributes.depth = false;
    attributes.stencil = false;
    attributes.preserveDrawingBuffer = true; // one-shot proof/screenshot only

    const auto context = emscripten_webgl_create_context(kCanvas, &attributes);
    if (context <= 0 || emscripten_webgl_make_context_current(context) != EMSCRIPTEN_RESULT_SUCCESS) {
        if (context > 0) emscripten_webgl_destroy_context(context);
        report("unsupported", "WebGL 2 is unavailable. Use a compatible browser/device.");
        return 1;
    }

    const Capabilities caps = queryCapabilities(context);
    if (!caps.meetsWebGl2Minimum() || glGetError() != GL_NO_ERROR) {
        report("failed", "WebGL 2 capability query failed.");
        emscripten_webgl_destroy_context(context);
        return 1;
    }

    int width = 0, height = 0;
    if (emscripten_get_canvas_element_size(kCanvas, &width, &height) != EMSCRIPTEN_RESULT_SUCCESS ||
        width < 4 || height < 4 || !drawVerifiedTriangle(width, height)) {
        report("failed", "WebGL 2 triangle or framebuffer pixel check failed.");
        emscripten_webgl_destroy_context(context);
        return 1;
    }

    report("passed", "WebGL 2 triangle rendered by C++/WebAssembly; pixels verified.");
    return 0; // the canvas stays available; no blocking native main loop
}
