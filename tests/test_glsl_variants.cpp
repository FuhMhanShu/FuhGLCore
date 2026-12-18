#include "test_framework.hpp"
#include "tests.hpp"

#include <fuhgl/gl/glsl_variants.hpp>

#include <algorithm>
#include <string>

using namespace fuhgl::gl;

namespace {

const char* kVert = R"GLSL(#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec2 aUV;
layout(location = 4) in mat4 aModel;
uniform mat4 uViewProj;
out vec2 vUV;
void main() {
    vUV = aUV;
    gl_Position = uViewProj * aModel * vec4(aPos, 1.0);
}
)GLSL";

const char* kFrag = R"GLSL(#version 330 core
in vec2 vUV;
uniform sampler2D uTex;
layout(location = 0) out vec4 oColor;
layout(location = 1) out vec4 oNormal;
layout(std140) uniform Block {
    vec4 data[4];
};
void main() { oColor = texture(uTex, vUV) + data[0]; oNormal = vec4(0.0); }
)GLSL";

const char* kCompute = R"GLSL(#version 430 core
layout(local_size_x = 64) in;
layout(std430, binding = 0) buffer B { uint v[]; };
void main() { v[gl_GlobalInvocationID.x] = 1u; }
)GLSL";

bool contains(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }
long lines(const std::string& s) { return static_cast<long>(std::count(s.begin(), s.end(), '\n')); }

} // namespace

// PI-3: GLSL variant generation is a pure text transformation, tested without GL.
void runGlslVariantTests() {
    // 3.30 must stay bit-identical (also for sources the converter would otherwise touch)
    for (const char* src : {kVert, kFrag, kCompute, "", "garbage without version"}) {
        const GlslVariant v = makeGlslVariant(src, GlslTarget::Glsl330);
        CHECK(v.source == src);
        CHECK(v.attributes.empty() && v.fragOutputs.empty());
    }

    // 1.40 vertex shader: version swapped, locations stripped and reported (mat4 keeps its first slot)
    {
        const GlslVariant v = makeGlslVariant(kVert, GlslTarget::Glsl140);
        CHECK(v.source.rfind("#version 140\n", 0) == 0);
        CHECK(!contains(v.source, "layout"));
        CHECK(!contains(v.source, "#version 330"));
        CHECK(contains(v.source, "in vec3 aPos;"));
        CHECK(contains(v.source, "in mat4 aModel;"));
        CHECK(contains(v.source, "gl_Position = uViewProj * aModel * vec4(aPos, 1.0);")); // body untouched
        CHECK(v.attributes.size() == 3);
        CHECK(v.attributes[0].name == "aPos" && v.attributes[0].location == 0);
        CHECK(v.attributes[1].name == "aUV" && v.attributes[1].location == 1);
        CHECK(v.attributes[2].name == "aModel" && v.attributes[2].location == 4);
        CHECK(v.fragOutputs.empty());
        // line count is preserved (compile-error line numbers stay valid)
        CHECK(lines(v.source) == lines(kVert));
    }

    // 1.40 fragment shader: outputs reported, std140 block qualifier survives
    {
        const GlslVariant v = makeGlslVariant(kFrag, GlslTarget::Glsl140);
        CHECK(v.source.rfind("#version 140\n", 0) == 0);
        CHECK(contains(v.source, "out vec4 oColor;"));
        CHECK(contains(v.source, "out vec4 oNormal;"));
        CHECK(contains(v.source, "layout(std140) uniform Block {"));
        CHECK(!contains(v.source, "location"));
        CHECK(v.attributes.empty()); // `in vec2 vUV` was never a location input
        CHECK(v.fragOutputs.size() == 2);
        CHECK(v.fragOutputs[0].name == "oColor" && v.fragOutputs[0].location == 0);
        CHECK(v.fragOutputs[1].name == "oNormal" && v.fragOutputs[1].location == 1);
    }

    // leading blank line / indentation before #version and mixed qualifiers
    {
        const GlslVariant v = makeGlslVariant("\n  #version 330 core\n  layout(std140, location = 2) in vec4 aX;\nvoid main(){gl_Position=aX;}\n",
                                              GlslTarget::Glsl140);
        CHECK(v.source.rfind("\n  #version 140\n", 0) == 0);
        CHECK(contains(v.source, "layout(std140) in vec4 aX;"));
        CHECK(v.attributes.size() == 1 && v.attributes[0].location == 2);
    }

    // sources with another #version (compute 430) are never touched, whatever the target
    for (GlslTarget t : {GlslTarget::Glsl140, GlslTarget::Glsl310Es, GlslTarget::Glsl300Es}) {
        CHECK(makeGlslVariant(kCompute, t).source == kCompute);
        CHECK(makeGlslVariant("#version 400 core\nvoid main(){}\n", t).source == "#version 400 core\nvoid main(){}\n");
    }

    // 3.10 es: version + default precisions, layout(location) kept, line count preserved
    {
        const GlslVariant v = makeGlslVariant(kFrag, GlslTarget::Glsl310Es);
        CHECK(v.source.rfind("#version 310 es\nprecision highp float;", 0) == 0);
        CHECK(contains(v.source, "precision highp sampler2DShadow;"));
        CHECK(contains(v.source, "layout(location = 0) out vec4 oColor;"));
        CHECK(v.attributes.empty() && v.fragOutputs.empty());
        CHECK(lines(v.source) == lines(kFrag));
        // a directive on the next line must keep its own line
        const GlslVariant d = makeGlslVariant("#version 330 core\n#define X 1\nvoid main(){}\n", GlslTarget::Glsl310Es);
        CHECK(contains(d.source, "precision highp float;"));
        CHECK(contains(d.source, "\n#define X 1\n"));
        CHECK(!contains(d.source, "highp sampler2DArrayShadow; #define"));
    }

    // W2: 3.00 es (WebGL 2 / GLES 3.0): same rules as 3.10 es, only the version line differs
    {
        const GlslVariant v = makeGlslVariant(kFrag, GlslTarget::Glsl300Es);
        CHECK(v.source.rfind("#version 300 es\nprecision highp float;", 0) == 0);
        CHECK(contains(v.source, "precision highp sampler2DArrayShadow;"));
        CHECK(contains(v.source, "layout(location = 0) out vec4 oColor;"));
        CHECK(v.attributes.empty() && v.fragOutputs.empty());
        CHECK(lines(v.source) == lines(kFrag));
        const GlslVariant es31 = makeGlslVariant(kFrag, GlslTarget::Glsl310Es);
        CHECK(v.source.substr(15) == es31.source.substr(15)); // identical after "#version 3x0 es"
    }

    // target selection
    CHECK(glslTargetFor(Api{ApiFamily::WebGL, {3, 0}}) == GlslTarget::Glsl300Es);
    CHECK(glslTargetFor(Api{ApiFamily::GLES, {3, 0}}) == GlslTarget::Glsl300Es);
    CHECK(glslTargetFor(Api{ApiFamily::GLES, {3, 1}}) == GlslTarget::Glsl310Es);
    CHECK(glslTargetFor(Api{ApiFamily::GLES, {3, 2}}) == GlslTarget::Glsl310Es);
    CHECK(glslTargetFor(Api{ApiFamily::DesktopGL, {3, 0}}) == GlslTarget::Glsl140); // not confused with ES 3.0
    CHECK(glslTargetFor(Api{ApiFamily::DesktopGL, {4, 6}}) == GlslTarget::Glsl330);
    CHECK(std::string(glslTargetName(GlslTarget::Glsl300Es)) == "300es");
    CHECK(glslTargetFor(Version{3, 1}) == GlslTarget::Glsl140);
    CHECK(glslTargetFor(Version{3, 2}) == GlslTarget::Glsl140);
    CHECK(glslTargetFor(Version{3, 3}) == GlslTarget::Glsl330);
    CHECK(glslTargetFor(Version{4, 6}) == GlslTarget::Glsl330);
    CHECK(std::string(glslTargetName(GlslTarget::Glsl140)) == "140");
    CHECK(std::string(glslTargetName(GlslTarget::Glsl310Es)) == "310es");

    // override beats the automatic choice (no GL context here: version() is 0.0 -> 140)
    setGlslTargetOverride(GlslTarget::Glsl310Es);
    CHECK(activeGlslTarget() == GlslTarget::Glsl310Es);
    setGlslTargetOverride(GlslTarget::Glsl330);
    CHECK(activeGlslTarget() == GlslTarget::Glsl330);
    setGlslTargetOverride(std::nullopt);
}
