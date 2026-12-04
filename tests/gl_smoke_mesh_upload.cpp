// Headless smoke test for F51: Mesh::computeBoundingSphere / precomputed sphere and the sliced
// beginMeshData()/continueMeshData() upload, verified by buffer readback against setMeshData().
// Skips cleanly without a GL >= 3.3 context.

#include <fuhgl/fuhgl.hpp>
#include <fuhgl/gl/loader.hpp>
#include <fuhgl/render.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {

int g_failures = 0;
void expect(bool cond, const char* what) {
    std::fprintf(stderr, "  [%s] %s\n", cond ? "ok" : "FAIL", what);
    if (!cond) ++g_failures;
}

fuhgl::render::MeshData makeMesh(int vertices, int indices) {
    fuhgl::render::MeshData d;
    d.vertices.resize(static_cast<std::size_t>(vertices) * fuhgl::render::MeshData::kFloatsPerVertex);
    for (std::size_t i = 0; i < d.vertices.size(); ++i) d.vertices[i] = std::sin(static_cast<float>(i) * 0.37f) * 5.f + 2.f;
    d.indices.resize(static_cast<std::size_t>(indices));
    for (int i = 0; i < indices; ++i) d.indices[static_cast<std::size_t>(i)] = static_cast<unsigned>((i * 7) % vertices);
    return d;
}

std::vector<unsigned char> readBuffer(const fuhgl::Buffer& b, fuhgl::gl::GLenum target, std::size_t bytes) {
    std::vector<unsigned char> out(bytes);
    b.bind();
    fuhgl::gl::functions().glGetBufferSubData(target, 0,
                                              static_cast<fuhgl::gl::GLsizeiptr>(bytes), out.data());
    return out;
}

} // namespace

int main() {
#ifndef _WIN32
    if (!std::getenv("FUHGL_BACKEND")) setenv("FUHGL_BACKEND", "surfaceless", 0);
#endif
    fuhgl::Window window;
    if (!window.create("gl_smoke_mesh_upload", 64, 64) || !fuhgl::gl::version().atLeast(3, 3)) {
        std::fprintf(stderr, "gl_smoke_mesh_upload: no GL >= 3.3 context — SKIP\n");
        return 77;
    }
    using fuhgl::render::Mesh;
    const fuhgl::render::MeshData data = makeMesh(5000, 9000);

    Mesh ref;
    ref.setMeshData(data);
    const fuhgl::math::Vec4 sphere = fuhgl::render::computeBoundingSphere(data);
    const fuhgl::math::Vec4 rs = ref.boundingSphere();
    expect(sphere.x == rs.x && sphere.y == rs.y && sphere.z == rs.z && sphere.w == rs.w,
           "computeBoundingSphere == the sphere setMeshData derives");

    // precomputed sphere: used as given (a sentinel proves the scan is skipped)
    Mesh pre;
    const fuhgl::math::Vec4 sentinel{1.f, 2.f, 3.f, 4.f};
    pre.setMeshData(data, fuhgl::Buffer::Usage::StaticDraw, &sentinel);
    expect(pre.boundingSphere().w == 4.f && pre.vertexCount() == ref.vertexCount(), "setMeshData takes the precomputed sphere");

    // sliced upload: odd slice size crosses the vertex/index boundary
    Mesh sl;
    expect(sl.beginMeshData(data, &sphere), "beginMeshData");
    expect(sl.uploadPending() && sl.vertexCount() == ref.vertexCount() && sl.indexCount() == ref.indexCount(),
           "counts set at begin, upload pending");
    int steps = 0;
    while (!sl.continueMeshData(data, 7001)) {
        ++steps;
        if (steps > 100000) break;
    }
    const std::size_t total = (data.vertices.size() + data.indices.size()) * 4;
    expect(!sl.uploadPending() && steps + 1 >= static_cast<int>(total / 7001), "needs one step per slice");
    const auto vr = readBuffer(ref.vertexBuffer(), 0x8892, data.vertices.size() * 4);
    const auto vs = readBuffer(sl.vertexBuffer(), 0x8892, data.vertices.size() * 4);
    const auto ir = readBuffer(ref.indexBuffer(), 0x8893, data.indices.size() * 4);
    const auto is = readBuffer(sl.indexBuffer(), 0x8893, data.indices.size() * 4);
    expect(std::memcmp(vr.data(), vs.data(), vr.size()) == 0, "vertex buffer identical to setMeshData");
    expect(std::memcmp(ir.data(), is.data(), ir.size()) == 0, "index buffer identical to setMeshData");
    expect(sl.boundingSphere().w == rs.w, "sphere kept");
    expect(sl.continueMeshData(data, 100), "continue after completion is a no-op (true)");

    // non-indexed mesh and maxBytes == 0 (treated as 1 byte of progress)
    fuhgl::render::MeshData flat = makeMesh(9, 0);
    Mesh nf;
    expect(nf.beginMeshData(flat), "begin (non-indexed, sphere computed)");
    int n = 0;
    while (!nf.continueMeshData(flat, 0) && n < 100000) ++n;
    expect(n + 1 == static_cast<int>(flat.vertices.size() * 4) && nf.indexCount() == 0, "maxBytes 0 advances by one byte");
    const auto fr = readBuffer(nf.vertexBuffer(), 0x8892, flat.vertices.size() * 4);
    expect(std::memcmp(fr.data(), flat.vertices.data(), fr.size()) == 0, "non-indexed contents");

    expect(fuhgl::gl::lastError() == fuhgl::gl::Error::NoError, "no GL errors");
    if (g_failures) {
        std::fprintf(stderr, "gl_smoke_mesh_upload: FAIL (%d)\n", g_failures);
        return 1;
    }
    std::fprintf(stderr, "gl_smoke_mesh_upload: OK\n");
    return 0;
}
