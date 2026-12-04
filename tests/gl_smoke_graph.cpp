// Headless smoke test for F31 RenderGraph: a two-pass graph (fill "a" with red, then
// scale "a" into "b") is compiled, executed and read back; a cyclic graph must fail
// compile(). Skips cleanly without GL >= 3.3.

#include <fuhgl/fuhgl.hpp>
#include <fuhgl/render.hpp>

#include <array>
#include <cstdio>
#include <cstdlib>

namespace {

int g_failures = 0;
void expect(bool cond, const char* what) {
    std::fprintf(stderr, "  [%s] %s\n", cond ? "ok" : "FAIL", what);
    if (!cond) ++g_failures;
}

} // namespace

int main() {
#ifndef _WIN32
    if (!std::getenv("FUHGL_BACKEND")) setenv("FUHGL_BACKEND", "surfaceless", 0);
#else
    if (!std::getenv("FUHGL_BACKEND")) _putenv_s("FUHGL_BACKEND", "surfaceless");
#endif

    fuhgl::Window window;
    if (!window.create("gl_smoke_graph", 64, 64)) {
        std::fprintf(stderr, "gl_smoke_graph: no GL context — SKIP\n");
        return 77;
    }
    if (!fuhgl::gl::version().atLeast(3, 3)) {
        std::fprintf(stderr, "gl_smoke_graph: context below GL 3.3 — SKIP\n");
        return 77;
    }

    const int W = 64, H = 64;
    fuhgl::render::RenderGraph g;
    g.addResource("a", W, H, fuhgl::gl::GL_RGBA8);
    g.addResource("b", W, H, fuhgl::gl::GL_RGBA8);

    fuhgl::render::Material scale;
    if (!scale.create()) return 1;
    {
        fuhgl::Shader vs(fuhgl::Shader::Type::Vertex), fs(fuhgl::Shader::Type::Fragment);
        if (!vs.compile(R"GLSL(#version 330 core
out vec2 vUV;
void main() {
    vec2 pos = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2)) * 2.0 - 1.0;
    vUV = pos * 0.5 + 0.5;
    gl_Position = vec4(pos, 0.0, 1.0);
}
)GLSL")) return 1;
        if (!fs.compile(R"GLSL(#version 330 core
in vec2 vUV;
out vec4 FragColor;
uniform sampler2D uTex;
void main() { FragColor = vec4(texture(uTex, vUV).rgb * 0.5 + vec3(0.0, 0.0, 0.5), 1.0); }
)GLSL")) return 1;
        scale.program().attach(vs);
        scale.program().attach(fs);
        if (!scale.program().link()) return 1;
    }
    fuhgl::VertexArray vao;
    vao.create();
    vao.bind();

    g.addPass("fill", {}, {"a"}, [](fuhgl::render::RenderGraph::PassContext&) {
        fuhgl::gl::disable(fuhgl::gl::Cap::DepthTest);
        fuhgl::gl::clearColor(1.f, 0.f, 0.f, 1.f);
        fuhgl::gl::clear(fuhgl::gl::ClearBit::Color);
    });
    g.addPass("scale", {"a"}, {"b"}, [&](fuhgl::render::RenderGraph::PassContext& ctx) {
        ctx.bindInput(0, "a");
        fuhgl::gl::disable(fuhgl::gl::Cap::DepthTest);
        scale.bind();
        scale.program().setUniform(scale.program().uniformLocation("uTex"), 0);
        vao.bind();
        fuhgl::gl::drawArrays(fuhgl::gl::Primitive::Triangles, 0, 3);
    });

    expect(g.compile(), "graph compiles");
    expect(g.order().size() == 2, "two passes in the execution order");
    g.execute();
    fuhgl::gl::flush();

    // read back "b": expect R ~ 0.5, B ~ 0.5, G ~ 0
    fuhgl::Framebuffer readFbo;
    readFbo.create();
    readFbo.setSize(W, H);
    readFbo.bind();
    readFbo.attachTexture2D(0, *g.texture("b"));
    expect(readFbo.isComplete(), "readback FBO complete");
    unsigned char px[4] = {0, 0, 0, 0};
    fuhgl::gl::readPixels(W / 2, H / 2, 1, 1, fuhgl::gl::GL_RGBA, fuhgl::gl::GL_UNSIGNED_BYTE, px);
    std::fprintf(stderr, "gl_smoke_graph: b center = (%d, %d, %d, %d)\n", px[0], px[1], px[2], px[3]);
    expect(px[0] > 110 && px[0] < 145, "red channel scaled by 0.5 (~127)");
    expect(px[2] > 110 && px[2] < 145, "blue channel added (~127)");
    expect(px[1] < 20, "green stays 0");

    // --- F48: aliasing + pass-through + read validation on a 4-pass chain ------------------
    // fill -> x1 (scale) -> x2 (scale) -> x3 (scale) -> out, all RGBA8 64x64
    auto runChain = [&](bool aliasing, bool bypassMiddle, int* texCount, int* undeclared) {
        fuhgl::render::RenderGraph c;
        for (const char* n : {"c0", "c1", "c2", "c3"}) c.addResource(n, W, H, fuhgl::gl::GL_RGBA8);
        c.setResourcePersistent("c3"); // read back after execute()
        c.addPass("fill", {}, {"c0"}, [](fuhgl::render::RenderGraph::PassContext&) {
            fuhgl::gl::disable(fuhgl::gl::Cap::DepthTest);
            fuhgl::gl::clearColor(1.f, 0.f, 0.f, 1.f);
            fuhgl::gl::clear(fuhgl::gl::ClearBit::Color);
        });
        auto scalePass = [&](const char* in) {
            return [&, in](fuhgl::render::RenderGraph::PassContext& ctx) {
                ctx.bindInput(0, in);
                fuhgl::gl::disable(fuhgl::gl::Cap::DepthTest);
                scale.bind();
                scale.program().setUniform(scale.program().uniformLocation("uTex"), 0);
                vao.bind();
                fuhgl::gl::drawArrays(fuhgl::gl::Primitive::Triangles, 0, 3);
            };
        };
        c.addPass("s1", {"c0"}, {"c1"}, scalePass("c0"));
        c.addPass("s2", {"c1"}, {"c2"}, scalePass("c1"));
        c.addPass("s3", {"c2"}, {"c3"}, scalePass("c2"));
        c.addPass("bad", {}, {"c1"}, [](fuhgl::render::RenderGraph::PassContext& ctx) {
            ctx.texture("c0"); // undeclared read (validation only — this pass stays disabled)
        });
        c.setPassEnabled("bad", false);
        c.setPassThrough("s2");
        c.setAliasingEnabled(aliasing);
        if (!c.compile()) return std::array<int, 4>{-1, -1, -1, -1};
        if (bypassMiddle) c.setPassEnabled("s2", false);
        c.execute();
        c.execute(); // second frame on the same plan
        if (texCount) *texCount = c.allocatedTextureCount();
        // the undeclared read: run the bad pass once in its own frame
        c.setPassEnabled("bad", true);
        c.setPassEnabled("s1", false);
        c.execute();
        if (undeclared) *undeclared = c.undeclaredReadCount();
        c.setPassEnabled("bad", false);
        c.setPassEnabled("s1", true);
        c.execute();
        fuhgl::Framebuffer fb;
        fb.create();
        fb.setSize(W, H);
        fb.bind();
        fb.attachTexture2D(0, *c.texture("c3"));
        unsigned char q[4] = {0, 0, 0, 0};
        fuhgl::gl::readPixels(W / 2, H / 2, 1, 1, fuhgl::gl::GL_RGBA, fuhgl::gl::GL_UNSIGNED_BYTE, q);
        fuhgl::Framebuffer::unbind();
        std::fprintf(stderr, "gl_smoke_graph: chain aliasing=%d bypass=%d -> (%d,%d,%d) resolve(c2)=%s\n", aliasing,
                     bypassMiddle, q[0], q[1], q[2], c.resolve("c2").c_str());
        if (bypassMiddle) expect(c.resolve("c2") == "c1", "bypassed s2: c2 aliases c1");
        return std::array<int, 4>{q[0], q[1], q[2], 0};
    };
    int texPlain = 0, texAliased = 0, undeclared = 0;
    const auto plain = runChain(false, false, &texPlain, nullptr);
    const auto aliased = runChain(true, false, &texAliased, &undeclared);
    expect(plain == aliased && plain[0] > 0, "aliasing does not change the result");
    expect(texPlain == 4 && texAliased == 3, "4 textures plain, 3 aliased (2 pool + persistent c3)");
    expect(undeclared == 1, "undeclared read reported once");
    const auto bypassed = runChain(true, true, nullptr, nullptr);
    // three scales: R = 255*0.5^3 + ..., two scales (bypassed): brighter red, other blue mix
    expect(bypassed[0] > aliased[0], "bypassed pass-through pass skipped (one scale less)");

    // --- A5: self-targeted passes with declare-only external outputs ----------------------
    // "use" is declared BEFORE "own" on purpose: the dependency through the external
    // resources (decl, ownTex) must still order own -> use. "own" renders into a target the
    // graph does not know (ownFbo); its outputs are declared so the planner/culling see it.
    fuhgl::Texture ownTex(fuhgl::Texture::Target::Tex2D);
    ownTex.bind();
    ownTex.texStorage2D(1, fuhgl::gl::GL_RGBA8, W, H);
    ownTex.setParameteri(fuhgl::gl::GL_TEXTURE_MIN_FILTER, fuhgl::gl::GL_LINEAR);
    ownTex.setParameteri(fuhgl::gl::GL_TEXTURE_MAG_FILTER, fuhgl::gl::GL_LINEAR);
    fuhgl::Framebuffer ownFbo;
    ownFbo.create();
    ownFbo.bind();
    ownFbo.attachTexture2D(0, ownTex);
    ownFbo.setSize(W, H);
    expect(ownFbo.isComplete(), "self-targeted: caller FBO complete");
    fuhgl::Framebuffer::unbind();

    int ownRuns = 0, ownW = 0, ownH = 0;
    auto buildSelf = [&](bool selfTargeted, bool aliasing, fuhgl::render::RenderGraph& sg) {
        sg.addExternal("decl", nullptr, W, H); // declare-only: no texture behind it
        sg.addExternal("ownTex", &ownTex, W, H);
        sg.addResource("d", W, H, fuhgl::gl::GL_RGBA8);
        sg.setResourcePersistent("d");
        sg.addPass("use", {"ownTex", "decl"}, {"d"}, [&](fuhgl::render::RenderGraph::PassContext& ctx) {
            ctx.bindInput(0, "ownTex");
            fuhgl::gl::disable(fuhgl::gl::Cap::DepthTest);
            scale.bind();
            scale.program().setUniform(scale.program().uniformLocation("uTex"), 0);
            vao.bind();
            fuhgl::gl::drawArrays(fuhgl::gl::Primitive::Triangles, 0, 3);
        });
        sg.addPass("own", {}, {"decl", "ownTex"}, [&](fuhgl::render::RenderGraph::PassContext& ctx) {
            ++ownRuns;
            ownW = ctx.width;
            ownH = ctx.height;
            ownFbo.bind();
            fuhgl::gl::viewport(0, 0, W, H);
            fuhgl::gl::clearColor(0.f, 1.f, 0.f, 1.f);
            fuhgl::gl::clear(fuhgl::gl::ClearBit::Color);
        });
        if (selfTargeted) sg.setPassSelfTargeted("own");
        sg.setAliasingEnabled(aliasing);
        return sg.compile();
    };
    {
        fuhgl::render::RenderGraph plainSelf;
        expect(!buildSelf(false, false, plainSelf),
               "self-targeted: a declare-only output without the flag cannot compile (premise)");
    }
    for (const bool aliasing : {false, true}) {
        fuhgl::render::RenderGraph sg;
        ownRuns = 0;
        const bool ok = buildSelf(true, aliasing, sg);
        expect(ok, aliasing ? "self-targeted graph compiles (aliasing)" : "self-targeted graph compiles");
        expect(sg.passSelfTargeted("own") && !sg.passSelfTargeted("use") && !sg.passSelfTargeted("nope"),
               "passSelfTargeted() reports the flag");
        expect(sg.order().size() == 2 && sg.order()[0] == 1 && sg.order()[1] == 0,
               "self-targeted: external dependency orders own before use (declared later)");
        sg.execute();
        sg.execute();
        expect(ownRuns == 2 && ownW == W && ownH == H, "self-targeted pass ran each frame with its output size");
        fuhgl::Framebuffer fb;
        fb.create();
        fb.setSize(W, H);
        fb.bind();
        fb.attachTexture2D(0, *sg.texture("d"));
        unsigned char q[4] = {0, 0, 0, 0};
        fuhgl::gl::readPixels(W / 2, H / 2, 1, 1, fuhgl::gl::GL_RGBA, fuhgl::gl::GL_UNSIGNED_BYTE, q);
        fuhgl::Framebuffer::unbind();
        std::fprintf(stderr, "gl_smoke_graph: self-targeted aliasing=%d -> (%d,%d,%d)\n", aliasing, q[0], q[1], q[2]);
        expect(q[0] < 20 && q[1] > 110 && q[1] < 145 && q[2] > 110 && q[2] < 145,
               "downstream pass sampled the self-targeted pass's own render target");
        sg.setPassEnabled("own", false); // culling by the existing enable rules
        sg.execute();
        expect(ownRuns == 2, "disabled self-targeted pass is skipped");
    }

    // cyclic graph must fail compile
    fuhgl::render::RenderGraph bad;
    bad.addResource("x", W, H, fuhgl::gl::GL_RGBA8);
    bad.addResource("y", W, H, fuhgl::gl::GL_RGBA8);
    bad.addPass("p1", {"y"}, {"x"}, [](fuhgl::render::RenderGraph::PassContext&) {});
    bad.addPass("p2", {"x"}, {"y"}, [](fuhgl::render::RenderGraph::PassContext&) {});
    expect(!bad.compile(), "cyclic graph rejected by compile()");

    expect(fuhgl::gl::lastError() == fuhgl::gl::Error::NoError, "no GL errors");

    if (g_failures) {
        std::fprintf(stderr, "gl_smoke_graph: FAIL (%d)\n", g_failures);
        return 1;
    }
    std::fprintf(stderr, "gl_smoke_graph: OK\n");
    return 0;
}
