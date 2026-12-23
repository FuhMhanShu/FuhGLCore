// Unit tests for F47 mesh simplification: QEM simplifyMesh (budget, error bound, flat plane
// collapse, sphere shape + orientation, locked borders, UV seams, preserveDetail), reduceMesh,
// clusterSimplify,
// flatShaded, computeSmoothNormals, lowPoly, buildLodChain. Pure CPU, no GL.

#include "test_framework.hpp"
#include "tests.hpp"

#include <fuhgl/math.hpp>
#include <fuhgl/render/simplify.hpp>
#include <fuhgl/render/terrain.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace fuhgl;
using render::MeshData;

namespace {

constexpr int kF = MeshData::kFloatsPerVertex;

void pushVertex(MeshData& m, float x, float y, float z, float nx, float ny, float nz, float u, float v) {
    const float f[kF] = {x, y, z, nx, ny, nz, 0.5f, 0.6f, 0.7f, u, v};
    m.vertices.insert(m.vertices.end(), f, f + kF);
}

// UV sphere with a duplicated seam column (u = 0 and u = 1 share positions).
MeshData uvSphere(int seg, int rings, float r) {
    MeshData m;
    for (int j = 0; j <= rings; ++j) {
        const float th = 3.14159265f * static_cast<float>(j) / rings;
        for (int i = 0; i <= seg; ++i) {
            const float ph = 2.f * 3.14159265f * static_cast<float>(i) / seg;
            const float st = (j == 0 || j == rings) ? 0.f : std::sin(th); // exact poles
            const float x = st * std::cos(ph), y = std::cos(th), z = st * std::sin(ph);
            pushVertex(m, r * x, r * y, r * z, x, y, z, static_cast<float>(i) / seg, static_cast<float>(j) / rings);
        }
    }
    for (int j = 0; j < rings; ++j)
        for (int i = 0; i < seg; ++i) {
            const unsigned a = j * (seg + 1) + i, b = a + seg + 1;
            // CCW seen from outside
            m.indices.insert(m.indices.end(), {a, a + 1, b, a + 1, b + 1, b});
        }
    return m;
}

float px(const MeshData& m, unsigned v, int c) { return m.vertices[v * kF + c]; }

// all triangles face outward (geometric normal . centroid > 0) for a sphere at the origin
bool outward(const MeshData& m) {
    const std::size_t n = m.indices.empty() ? m.vertexCount() : m.indices.size();
    for (std::size_t t = 0; t + 2 < n; t += 3) {
        unsigned i[3];
        for (int k = 0; k < 3; ++k)
            i[k] = m.indices.empty() ? static_cast<unsigned>(t + k) : m.indices[t + k];
        const math::Vec3 a(px(m, i[0], 0), px(m, i[0], 1), px(m, i[0], 2));
        const math::Vec3 b(px(m, i[1], 0), px(m, i[1], 1), px(m, i[1], 2));
        const math::Vec3 c(px(m, i[2], 0), px(m, i[2], 1), px(m, i[2], 2));
        const math::Vec3 nrm = math::cross(b - a, c - a);
        if (math::dot(nrm, a + b + c) <= 0.f) return false;
    }
    return true;
}

} // namespace

void runSimplifyTests() {
    // flat grid: every interior vertex is coplanar -> collapses to very few triangles, error 0
    {
        std::vector<float> h(33 * 33, 0.f);
        MeshData grid = render::heightmapTerrainData(h.data(), 33, 33, 10.f, 10.f, 1.f);
        const std::size_t before = render::triangleCount(grid);
        CHECK(before == 32u * 32u * 2u);
        render::SimplifyOptions o;
        o.targetTriangles = 2;
        render::SimplifyStats st;
        MeshData s = render::simplifyMesh(grid, o, &st);
        CHECK(st.trianglesIn == before);
        CHECK(st.trianglesOut <= 64);          // borders slide, the plane collapses
        CHECK(st.maxError < 1e-3f);            // planar: no visible error
        for (std::size_t v = 0; v < s.vertexCount(); ++v) CHECK_NEAR(px(s, static_cast<unsigned>(v), 1), 0.f, 1e-6f);
        // corners of the square must survive (border planes keep the outline)
        int corners = 0;
        for (std::size_t v = 0; v < s.vertexCount(); ++v)
            if (std::abs(std::abs(px(s, static_cast<unsigned>(v), 0)) - 5.f) < 1e-4f &&
                std::abs(std::abs(px(s, static_cast<unsigned>(v), 2)) - 5.f) < 1e-4f) ++corners;
        CHECK(corners == 4);
    }
    // double-sided sheet (front + reversed back with flipped normals, shared positions, like
    // leaf cards): the sides are not welded together, so it still simplifies
    {
        std::vector<float> h(17 * 17, 0.f);
        MeshData sheet = render::heightmapTerrainData(h.data(), 17, 17, 4.f, 4.f, 1.f);
        const std::size_t nv = sheet.vertexCount(), ni = sheet.indices.size();
        for (std::size_t v = 0; v < nv; ++v) {
            std::vector<float> f(sheet.vertices.begin() + v * kF, sheet.vertices.begin() + (v + 1) * kF);
            f[3] = -f[3]; f[4] = -f[4]; f[5] = -f[5];
            sheet.vertices.insert(sheet.vertices.end(), f.begin(), f.end());
        }
        for (std::size_t t = 0; t < ni; t += 3) {
            const unsigned a = sheet.indices[t], b = sheet.indices[t + 1], c = sheet.indices[t + 2];
            sheet.indices.insert(sheet.indices.end(), {static_cast<unsigned>(a + nv), static_cast<unsigned>(c + nv), static_cast<unsigned>(b + nv)});
        }
        render::SimplifyOptions o;
        o.targetRatio = 0.1f;
        render::SimplifyStats st;
        render::simplifyMesh(sheet, o, &st);
        CHECK(st.trianglesOut * 4 < st.trianglesIn);
    }
    // lockBorders: all 4*32 border vertices are kept
    {
        std::vector<float> h(33 * 33, 0.f);
        MeshData grid = render::heightmapTerrainData(h.data(), 33, 33, 10.f, 10.f, 1.f);
        render::SimplifyOptions o;
        o.targetTriangles = 2;
        o.lockBorders = true;
        MeshData s = render::simplifyMesh(grid, o);
        int borderVerts = 0;
        for (std::size_t v = 0; v < s.vertexCount(); ++v)
            if (std::abs(std::abs(px(s, static_cast<unsigned>(v), 0)) - 5.f) < 1e-4f ||
                std::abs(std::abs(px(s, static_cast<unsigned>(v), 2)) - 5.f) < 1e-4f) ++borderVerts;
        CHECK(borderVerts == 128);
    }
    // sphere: budget honoured, shape + orientation preserved, seams don't block reduction
    {
        MeshData sph = uvSphere(48, 24, 2.f);
        const std::size_t before = render::triangleCount(sph);
        render::SimplifyOptions o;
        o.targetRatio = 0.1f;
        render::SimplifyStats st;
        MeshData s = render::simplifyMesh(sph, o, &st);
        CHECK(st.trianglesOut <= before / 10 + 2);
        CHECK(st.trianglesOut >= before / 20);
        CHECK(st.verticesOut < sph.vertexCount());
        CHECK(outward(s));
        for (std::size_t v = 0; v < s.vertexCount(); ++v) {
            const math::Vec3 p(px(s, static_cast<unsigned>(v), 0), px(s, static_cast<unsigned>(v), 1), px(s, static_cast<unsigned>(v), 2));
            CHECK_NEAR(math::length(p), 2.f, 1e-4f); // half-edge collapse keeps original vertices
        }
        // maxError bound stops early
        render::SimplifyOptions oe;
        oe.targetTriangles = 4;
        oe.maxError = 0.01f;
        render::SimplifyStats se;
        render::simplifyMesh(sph, oe, &se);
        CHECK(se.maxError <= 0.01f);
        CHECK(se.trianglesOut > 4);
    }
    // preserveDetail: a colour border on a flat plate has no shape, only the detail term sees it
    {
        std::vector<float> h(41 * 41, 0.f);
        MeshData plate = render::heightmapTerrainData(h.data(), 41, 41, 10.f, 10.f, 1.f);
        const auto red = [](float x, float z) { return x * x + z * z < 9.f ? 1.f : 0.f; };
        for (std::size_t v = 0; v < plate.vertexCount(); ++v) {
            float* f = &plate.vertices[v * kF];
            f[6] = red(f[0], f[2]); f[7] = f[8] = 0.f;
        }
        // mean colour error at the original vertices, sampled on the reduced plate
        const auto colourError = [&](const MeshData& s) {
            double sum = 0;
            for (std::size_t v = 0; v < plate.vertexCount(); ++v) {
                const float* p = &plate.vertices[v * kF];
                for (std::size_t t = 0; t + 2 < s.indices.size(); t += 3) {
                    const float* a = &s.vertices[s.indices[t] * kF];
                    const float* b = &s.vertices[s.indices[t + 1] * kF];
                    const float* c = &s.vertices[s.indices[t + 2] * kF];
                    const float area = (b[0] - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (b[2] - a[2]);
                    if (area == 0.f) continue;
                    const float wb = ((p[0] - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (p[2] - a[2])) / area;
                    const float wc = ((b[0] - a[0]) * (p[2] - a[2]) - (p[0] - a[0]) * (b[2] - a[2])) / area;
                    if (wb < -1e-4f || wc < -1e-4f || wb + wc > 1.0001f) continue;
                    sum += std::abs(a[6] * (1 - wb - wc) + b[6] * wb + c[6] * wc - p[6]);
                    break;
                }
            }
            return sum / static_cast<double>(plate.vertexCount());
        };
        render::SimplifyOptions o;
        o.targetTriangles = 320; // of 3200
        const double shapeOnly = colourError(render::simplifyMesh(plate, o));
        o.preserveDetail = 1.f;
        render::SimplifyStats st;
        const double detail = colourError(render::simplifyMesh(plate, o, &st));
        CHECK(st.trianglesOut <= 320);
        CHECK(detail < 0.02);
        CHECK(detail * 3 < shapeOnly);
        CHECK(st.maxError < 1e-3f); // reports the shape error only
    }
    // reduceMesh: finds the count itself, finer tolerance keeps more, budget wins over tolerance
    {
        MeshData sph = uvSphere(96, 48, 2.f);
        render::ReduceOptions fine, coarse, budget;
        fine.tolerance = 0.0005f;
        coarse.tolerance = 0.005f;
        budget.tolerance = 0.0005f;
        budget.maxTriangles = 200;
        render::SimplifyStats a, b, c;
        CHECK(outward(render::reduceMesh(sph, fine, &a)));
        CHECK(outward(render::reduceMesh(sph, coarse, &b)));
        CHECK(outward(render::reduceMesh(sph, budget, &c)));
        CHECK(a.trianglesOut < a.trianglesIn);
        CHECK(b.trianglesOut < a.trianglesOut);
        CHECK(b.maxError <= 0.005f * 4.f * 1.7321f);
        CHECK(c.trianglesOut <= 200);
        CHECK(c.trianglesOut > 100);
        // hard edges: a finely divided cube without shared corners (every face its own normals)
        MeshData cube;
        for (int face = 0; face < 6; ++face) {
            const unsigned base = static_cast<unsigned>(cube.vertexCount());
            const int ax = face / 2;
            const float s = face % 2 ? 1.f : -1.f;
            for (int j = 0; j <= 10; ++j)
                for (int i = 0; i <= 10; ++i) {
                    float p[3], n[3] = {0, 0, 0};
                    p[ax] = s; n[ax] = s;
                    p[(ax + 1) % 3] = s * (static_cast<float>(i) / 5.f - 1.f);
                    p[(ax + 2) % 3] = static_cast<float>(j) / 5.f - 1.f;
                    pushVertex(cube, p[0], p[1], p[2], n[0], n[1], n[2], i / 10.f, j / 10.f);
                }
            for (unsigned j = 0; j < 10; ++j)
                for (unsigned i = 0; i < 10; ++i) {
                    const unsigned q = base + j * 11 + i;
                    cube.indices.insert(cube.indices.end(), {q, q + 1, q + 11, q + 1, q + 12, q + 11});
                }
        }
        CHECK(outward(cube));
        render::SimplifyStats e;
        MeshData box = render::reduceMesh(cube, {}, &e);
        CHECK(e.trianglesIn == 1200);
        CHECK(e.trianglesOut >= 12);
        CHECK(e.trianglesOut <= 16); // 12 is ideal; ties between equal collapses are up to the platform
        CHECK(outward(box));
        for (std::size_t t = 0; t + 2 < box.indices.size(); t += 3)
            for (int k = 3; k < 6; ++k) // each face keeps its own flat normal
                CHECK_NEAR(px(box, box.indices[t], k), px(box, box.indices[t + 1], k), 1e-6f);
        // the same as loose triangles, and harmless edge cases
        CHECK(render::triangleCount(render::reduceMesh(render::flatShaded(cube, false))) <= 16);
        CHECK(render::triangleCount(render::reduceMesh(MeshData{})) == 0);
    }
    // simplifyFrames: same vertices in every frame; parts that move apart are never joined
    {
        MeshData lower = uvSphere(24, 12, 1.f);
        const std::size_t half = lower.vertexCount();
        MeshData first = lower, second = lower;
        for (int f = 0; f < 2; ++f) { // a second sphere at the same place that lifts off in frame 1
            MeshData& m = f == 0 ? first : second;
            for (std::size_t v = 0; v < half; ++v) {
                std::vector<float> p(lower.vertices.begin() + v * kF, lower.vertices.begin() + (v + 1) * kF);
                if (f == 1) p[1] += 5.f;
                m.vertices.insert(m.vertices.end(), p.begin(), p.end());
            }
            for (std::size_t i = 0; i < lower.indices.size(); ++i)
                m.indices.push_back(lower.indices[i] + static_cast<unsigned>(half));
        }
        render::SimplifyOptions o;
        o.targetRatio = 0.25f;
        o.preserveDetail = 1.f;
        render::SimplifyStats st;
        const auto frames = render::simplifyFrames({first, second}, o, &st);
        CHECK(frames.size() == 2);
        CHECK(st.trianglesOut * 3 < st.trianglesIn);
        CHECK(frames[0].indices == frames[1].indices);
        CHECK(frames[0].vertexCount() == frames[1].vertexCount());
        for (std::size_t t = 0; t + 2 < frames[1].indices.size(); t += 3) { // no triangle spans both spheres
            float lo = 1e9f, hi = -1e9f;
            for (int k = 0; k < 3; ++k) {
                const float y = px(frames[1], frames[1].indices[t + k], 1);
                lo = std::min(lo, y); hi = std::max(hi, y);
            }
            CHECK(hi < 2.f || lo > 2.f);
        }
        // different topology: each frame on its own; no frames: nothing
        const auto mixed = render::simplifyFrames({first, lower}, o);
        CHECK(mixed.size() == 2);
        CHECK(render::triangleCount(mixed[1]) < render::triangleCount(lower));
        CHECK(render::simplifyFrames({}, o).empty());
    }
    // non-indexed input works too
    {
        MeshData flat = render::flatShaded(uvSphere(16, 8, 1.f), false);
        CHECK(flat.indices.empty());
        CHECK(flat.vertexCount() == render::triangleCount(flat) * 3);
        CHECK(outward(flat));
        render::SimplifyOptions o;
        o.targetRatio = 0.5f;
        MeshData s = render::simplifyMesh(flat, o);
        CHECK(!s.indices.empty());
        CHECK(render::triangleCount(s) < render::triangleCount(flat));
        CHECK(outward(s));
    }
    // flatShaded: face normals + face color
    {
        MeshData sph = uvSphere(8, 4, 1.f);
        sph.vertices[6] = 1.f; // tint one corner
        MeshData f = render::flatShaded(sph, true);
        for (std::size_t t = 0; t < f.vertexCount(); t += 3)
            for (int c = 3; c < 9; ++c) {
                CHECK_NEAR(px(f, static_cast<unsigned>(t), c), px(f, static_cast<unsigned>(t + 1), c), 1e-6f);
                CHECK_NEAR(px(f, static_cast<unsigned>(t), c), px(f, static_cast<unsigned>(t + 2), c), 1e-6f);
            }
        // smooth normals of a sphere point radially again
        render::computeSmoothNormals(f);
        for (std::size_t v = 0; v < f.vertexCount(); ++v) {
            const math::Vec3 p(px(f, static_cast<unsigned>(v), 0), px(f, static_cast<unsigned>(v), 1), px(f, static_cast<unsigned>(v), 2));
            const math::Vec3 n(px(f, static_cast<unsigned>(v), 3), px(f, static_cast<unsigned>(v), 4), px(f, static_cast<unsigned>(v), 5));
            CHECK(math::dot(math::normalize(p), n) > 0.8f);
        }
    }
    // clusterSimplify: fast reduction, no degenerate triangles
    {
        MeshData sph = uvSphere(64, 32, 1.f);
        render::SimplifyStats st;
        MeshData c = render::clusterSimplify(sph, render::clusterCellSize(sph, 6), &st);
        CHECK(st.trianglesOut > 0);
        CHECK(st.trianglesOut < st.trianglesIn / 4);
        for (std::size_t t = 0; t + 2 < c.indices.size(); t += 3) {
            CHECK(c.indices[t] != c.indices[t + 1]);
            CHECK(c.indices[t + 1] != c.indices[t + 2]);
            CHECK(c.indices[t] != c.indices[t + 2]);
        }
        MeshData same = render::clusterSimplify(sph, 0.f);
        CHECK(render::triangleCount(same) == render::triangleCount(sph));
    }
    // lowPoly + LOD chain
    {
        MeshData sph = uvSphere(48, 24, 1.f);
        render::LowPolyOptions lo;
        lo.targetRatio = 0.05f;
        render::SimplifyStats st;
        MeshData lp = render::lowPoly(sph, lo, &st);
        CHECK(lp.indices.empty());
        CHECK(lp.vertexCount() == st.trianglesOut * 3);
        CHECK(outward(lp));

        auto chain = render::buildLodChain(sph, 4, 0.5f);
        CHECK(chain.size() == 4);
        for (std::size_t i = 1; i < chain.size(); ++i)
            CHECK(render::triangleCount(chain[i]) < render::triangleCount(chain[i - 1]));
        CHECK(render::triangleCount(chain[0]) == render::triangleCount(sph));
        // a single triangle cannot get smaller -> chain stops at level 0
        MeshData tri;
        pushVertex(tri, 0, 0, 0, 0, 0, 1, 0, 0);
        pushVertex(tri, 1, 0, 0, 0, 0, 1, 1, 0);
        pushVertex(tri, 0, 1, 0, 0, 0, 1, 0, 1);
        CHECK(render::buildLodChain(tri, 4).size() == 1);
        // empty input is harmless
        MeshData empty;
        CHECK(render::triangleCount(render::simplifyMesh(empty)) == 0);
        CHECK(render::triangleCount(render::clusterSimplify(empty, 1.f)) == 0);
    }
}
