#include "fuhgl/render/simplify.hpp"

#include "fuhgl/math.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <queue>
#include <unordered_map>
#include <unordered_set>

namespace fuhgl::render {

namespace {

constexpr int kF = MeshData::kFloatsPerVertex;

// preserveDetail = 1: a full colour change (0 -> 1) counts like a shape error of this fraction
// of the bounding-box diagonal; normals count less because they mostly follow the shape.
constexpr double kDetailScale = 0.006;
constexpr double kNormalWeight = 0.3;
// Squared attribute difference across an edge that makes it a visible border.
constexpr double kSeamJump = 0.05;
constexpr double kSeamWeight = 0.2;

struct D3 {
    double x = 0, y = 0, z = 0;
};
D3 operator-(const D3& a, const D3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
D3 cross(const D3& a, const D3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
double dot(const D3& a, const D3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
double len(const D3& a) { return std::sqrt(dot(a, a)); }

/// Symmetric 4x4 quadric (plane n.p + d = 0 -> (n,d)(n,d)^T).
struct Quadric {
    double a2 = 0, ab = 0, ac = 0, ad = 0, b2 = 0, bc = 0, bd = 0, c2 = 0, cd = 0, d2 = 0;
    void addPlane(const D3& n, double d, double w) {
        a2 += w * n.x * n.x; ab += w * n.x * n.y; ac += w * n.x * n.z; ad += w * n.x * d;
        b2 += w * n.y * n.y; bc += w * n.y * n.z; bd += w * n.y * d;
        c2 += w * n.z * n.z; cd += w * n.z * d;
        d2 += w * d * d;
    }
    void add(const Quadric& q) {
        a2 += q.a2; ab += q.ab; ac += q.ac; ad += q.ad; b2 += q.b2;
        bc += q.bc; bd += q.bd; c2 += q.c2; cd += q.cd; d2 += q.d2;
    }
    double eval(const D3& p) const {
        const double x = p.x, y = p.y, z = p.z;
        return a2 * x * x + 2 * ab * x * y + 2 * ac * x * z + 2 * ad * x +
               b2 * y * y + 2 * bc * y * z + 2 * bd * y +
               c2 * z * z + 2 * cd * z + d2;
    }
};

constexpr int kAttr = kF - 3; // normal(3), color(3), uv(2)

/// Attribute quadric (Hoppe 1999): area-weighted squared difference between the attributes of a
/// vertex and the linear attribute functions g.p + d of the original triangles around it.
struct AttrQuadric {
    Quadric q;                             // sum over attributes of (g,d)(g,d)^T
    std::array<double, kAttr> gx{}, gy{}, gz{}, d{};
    double w = 0;
    void add(const AttrQuadric& o) {
        q.add(o.q);
        w += o.w;
        for (int i = 0; i < kAttr; ++i) {
            const auto k = static_cast<std::size_t>(i);
            gx[k] += o.gx[k]; gy[k] += o.gy[k]; gz[k] += o.gz[k]; d[k] += o.d[k];
        }
    }
    double eval(const D3& p, const double* s) const {
        double e = q.eval(p);
        for (int i = 0; i < kAttr; ++i) {
            const auto k = static_cast<std::size_t>(i);
            e += s[i] * (w * s[i] - 2 * (gx[k] * p.x + gy[k] * p.y + gz[k] * p.z + d[k]));
        }
        return std::max(e, 0.0);
    }
};

/// Triangle list of the input (indexed view; non-indexed input -> 0..n-1).
std::vector<unsigned int> indexView(const MeshData& in) {
    const std::size_t nv = in.vertexCount();
    std::vector<unsigned int> idx;
    if (in.indices.empty()) {
        idx.resize(nv - nv % 3);
        for (std::size_t i = 0; i < idx.size(); ++i) idx[i] = static_cast<unsigned int>(i);
    } else {
        idx.reserve(in.indices.size());
        for (std::size_t t = 0; t + 2 < in.indices.size(); t += 3) {
            const unsigned a = in.indices[t], b = in.indices[t + 1], c = in.indices[t + 2];
            if (a >= nv || b >= nv || c >= nv) continue;
            idx.push_back(a); idx.push_back(b); idx.push_back(c);
        }
    }
    return idx;
}

D3 vpos(const MeshData& m, std::size_t v) {
    const float* f = &m.vertices[v * kF];
    return {f[0], f[1], f[2]};
}

void bounds(const MeshData& m, D3& mn, D3& mx) {
    const std::size_t nv = m.vertexCount();
    if (nv == 0) { mn = mx = D3{}; return; }
    mn = mx = vpos(m, 0);
    for (std::size_t v = 1; v < nv; ++v) {
        const D3 p = vpos(m, v);
        mn.x = std::min(mn.x, p.x); mn.y = std::min(mn.y, p.y); mn.z = std::min(mn.z, p.z);
        mx.x = std::max(mx.x, p.x); mx.y = std::max(mx.y, p.y); mx.z = std::max(mx.z, p.z);
    }
}

struct Key3 {
    std::int64_t x, y, z;
    bool operator==(const Key3& o) const { return x == o.x && y == o.y && z == o.z; }
};
struct Key3Hash {
    std::size_t operator()(const Key3& k) const {
        std::uint64_t h = static_cast<std::uint64_t>(k.x) * 0x9E3779B97F4A7C15ull;
        h ^= static_cast<std::uint64_t>(k.y) * 0xC2B2AE3D27D4EB4Full + (h << 6) + (h >> 2);
        h ^= static_cast<std::uint64_t>(k.z) * 0x165667B19E3779F9ull + (h << 6) + (h >> 2);
        return static_cast<std::size_t>(h);
    }
};

/// Welds vertices by quantized position; returns position id per vertex + positions.
/// Vertices at the same position whose normals point in opposite directions (dot < -0.3:
/// double-sided leaf cards, back-to-back walls) stay separate, so the two sides do not form
/// non-manifold 4-triangle edges (which would lock them against simplification).
std::vector<int> weldPositions(const MeshData& m, double eps, std::vector<D3>& outPos) {
    const std::size_t nv = m.vertexCount();
    std::vector<int> id(nv, -1);
    std::unordered_map<Key3, std::vector<int>, Key3Hash> map; // key -> position ids at that key
    map.reserve(nv * 2);
    std::vector<D3> groupNormal;
    const double inv = 1.0 / eps;
    outPos.clear();
    for (std::size_t v = 0; v < nv; ++v) {
        const D3 p = vpos(m, v);
        const float* f = &m.vertices[v * kF];
        const D3 n{f[3], f[4], f[5]};
        const double nl = len(n);
        const Key3 k{static_cast<std::int64_t>(std::llround(p.x * inv)),
                     static_cast<std::int64_t>(std::llround(p.y * inv)),
                     static_cast<std::int64_t>(std::llround(p.z * inv))};
        std::vector<int>& ids = map[k];
        int found = -1;
        for (int g : ids) {
            const D3& gn = groupNormal[static_cast<std::size_t>(g)];
            const double gl = len(gn);
            if (nl <= 0 || gl <= 0 || dot(n, gn) >= -0.3 * nl * gl) { found = g; break; }
        }
        if (found < 0) {
            found = static_cast<int>(outPos.size());
            outPos.push_back(p);
            groupNormal.push_back(n);
            ids.push_back(found);
        }
        id[v] = found;
    }
    return id;
}

double weldEps(const MeshData& m, float rel) {
    D3 mn, mx;
    bounds(m, mn, mx);
    const double diag = len(mx - mn);
    return std::max(diag * std::max(static_cast<double>(rel), 1e-9), 1e-12);
}

MeshData compact(const MeshData& in, const std::vector<unsigned int>& corners,
                 std::vector<unsigned int>* sources = nullptr) {
    MeshData out;
    std::vector<int> remap(in.vertexCount(), -1);
    out.indices.reserve(corners.size());
    for (unsigned w : corners) {
        if (remap[w] < 0) {
            remap[w] = static_cast<int>(out.vertexCount());
            if (sources) sources->push_back(w);
            out.vertices.insert(out.vertices.end(), in.vertices.begin() + w * kF,
                                in.vertices.begin() + (w + 1) * kF);
        }
        out.indices.push_back(static_cast<unsigned int>(remap[w]));
    }
    return out;
}

std::uint64_t edgeKey(int a, int b) {
    if (a > b) std::swap(a, b);
    return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(a)) << 32) |
           static_cast<std::uint32_t>(b);
}

/// Squared attribute distance (normal, color, uv) between two input vertices.
float attribDist(const MeshData& m, unsigned a, unsigned b) {
    const float* fa = &m.vertices[a * kF];
    const float* fb = &m.vertices[b * kF];
    float s = 0.f;
    for (int i = 3; i < kF; ++i) {
        const float d = fa[i] - fb[i];
        s += d * d;
    }
    return s;
}

/// Splits position ids whose vertices drift apart in another frame of the same animation.
void splitMoving(const MeshData& frame, double eps, std::vector<int>& id, std::vector<D3>& pos) {
    struct Point { D3 at; int id; };
    std::vector<std::vector<Point>> seen(pos.size()); // per old id: positions in this frame
    for (std::size_t v = 0; v < id.size(); ++v) {
        const D3 p = vpos(frame, v);
        auto& points = seen[static_cast<std::size_t>(id[v])];
        int found = -1;
        for (const Point& q : points)
            if (len(q.at - p) <= 2 * eps) { found = q.id; break; }
        if (found < 0) {
            found = id[v];
            if (!points.empty()) { found = static_cast<int>(pos.size()); pos.push_back(D3(pos[static_cast<std::size_t>(id[v])])); }
            points.push_back({p, found});
        }
        id[v] = found;
    }
}

} // namespace

std::size_t triangleCount(const MeshData& data) {
    return data.indices.empty() ? data.vertexCount() / 3 : data.indices.size() / 3;
}

// ------------------------------------------------------------------------------------
// QEM half-edge collapse
// ------------------------------------------------------------------------------------

namespace {
/// simplifyMesh() with optional further frames (same topology) and the kept input vertices.
MeshData simplify(const MeshData& in, const SimplifyOptions& opt, SimplifyStats* stats,
                  const std::vector<MeshData>* frames, std::vector<unsigned int>* sources) {
    struct Tri {
        int p[3];
        unsigned w[3];
        bool alive;
    };
    SimplifyStats st;
    st.verticesIn = in.vertexCount();
    st.trianglesIn = triangleCount(in);

    const std::vector<unsigned int> idx = indexView(in);
    std::vector<D3> pos;
    std::vector<int> pid = weldPositions(in, weldEps(in, opt.weldEpsilon), pos);
    if (frames)
        for (std::size_t f = 1; f < frames->size(); ++f)
            splitMoving((*frames)[f], weldEps(in, opt.weldEpsilon), pid, pos);
    const int np = static_cast<int>(pos.size());

    // triangles on welded positions (degenerate ones dropped)
    std::vector<Tri> tris;
    tris.reserve(idx.size() / 3);
    for (std::size_t t = 0; t + 2 < idx.size(); t += 3) {
        Tri tr{{pid[idx[t]], pid[idx[t + 1]], pid[idx[t + 2]]},
               {idx[t], idx[t + 1], idx[t + 2]}, true};
        if (tr.p[0] == tr.p[1] || tr.p[1] == tr.p[2] || tr.p[0] == tr.p[2]) continue;
        tris.push_back(tr);
    }

    std::vector<std::vector<int>> vtris(static_cast<std::size_t>(np));
    for (int t = 0; t < static_cast<int>(tris.size()); ++t)
        for (int k = 0; k < 3; ++k) vtris[static_cast<std::size_t>(tris[t].p[k])].push_back(t);

    // quadrics: area-weighted face planes
    std::vector<Quadric> Q(static_cast<std::size_t>(np));
    std::vector<double> W(static_cast<std::size_t>(np), 0.0);
    std::unordered_map<std::uint64_t, int> edgeCount;
    edgeCount.reserve(tris.size() * 3);
    for (const Tri& tr : tris) {
        const D3 n = cross(pos[tr.p[1]] - pos[tr.p[0]], pos[tr.p[2]] - pos[tr.p[0]]);
        const double l = len(n);
        if (l > 0) {
            const D3 nn{n.x / l, n.y / l, n.z / l};
            const double d = -dot(nn, pos[tr.p[0]]);
            const double area = 0.5 * l;
            for (int k = 0; k < 3; ++k) {
                Q[tr.p[k]].addPlane(nn, d, area);
                W[tr.p[k]] += area;
            }
        }
        for (int k = 0; k < 3; ++k) ++edgeCount[edgeKey(tr.p[k], tr.p[(k + 1) % 3])];
    }
    // borders (1 triangle) get perpendicular constraint planes; non-manifold edges lock
    std::vector<char> border(static_cast<std::size_t>(np), 0), locked(static_cast<std::size_t>(np), 0);
    for (const Tri& tr : tris) {
        const D3 n = cross(pos[tr.p[1]] - pos[tr.p[0]], pos[tr.p[2]] - pos[tr.p[0]]);
        for (int k = 0; k < 3; ++k) {
            const int a = tr.p[k], b = tr.p[(k + 1) % 3];
            const int c = edgeCount[edgeKey(a, b)];
            if (c > 2) { locked[a] = locked[b] = 1; continue; }
            if (c != 1) continue;
            border[a] = border[b] = 1;
            const D3 e = pos[b] - pos[a];
            D3 pn = cross(e, n);
            const double l = len(pn);
            if (l <= 0) continue;
            pn = {pn.x / l, pn.y / l, pn.z / l};
            const double w = 10.0 * dot(e, e);
            const double d = -dot(pn, pos[a]);
            Q[a].addPlane(pn, d, w); W[a] += w;
            Q[b].addPlane(pn, d, w); W[b] += w;
        }
    }
    // Surface detail (preserveDetail > 0): attributes scaled to object-space distances, one
    // attribute quadric per wedge (corner vertex), constraint planes along colour/normal/UV jumps.
    const bool detail = opt.preserveDetail > 0.f && !tris.empty();
    std::vector<double> attr;
    std::vector<AttrQuadric> AQ;
    if (detail) {
        // equal corners become one wedge, so non-indexed input is not one big seam
        {
            std::vector<std::vector<unsigned>> groups(static_cast<std::size_t>(np));
            for (Tri& tr : tris)
                for (int k = 0; k < 3; ++k) {
                    auto& g = groups[static_cast<std::size_t>(tr.p[k])];
                    bool found = false;
                    for (unsigned w : g)
                        if (attribDist(in, w, tr.w[k]) < 1e-8f) { tr.w[k] = w; found = true; break; }
                    if (!found) g.push_back(tr.w[k]);
                }
        }
        D3 mn, mx;
        bounds(in, mn, mx);
        const double scale = kDetailScale * static_cast<double>(opt.preserveDetail) * len(mx - mn);
        // UVs may tile: measure them relative to their own range
        double uvMin[2] = {1e300, 1e300}, uvMax[2] = {-1e300, -1e300};
        for (const Tri& tr : tris)
            for (unsigned w : tr.w)
                for (int i = 0; i < 2; ++i) {
                    const double t = in.vertices[w * kF + 9 + i];
                    uvMin[i] = std::min(uvMin[i], t);
                    uvMax[i] = std::max(uvMax[i], t);
                }
        const double uvRange = std::max({uvMax[0] - uvMin[0], uvMax[1] - uvMin[1], 1e-12});
        attr.resize(in.vertexCount() * kAttr);
        for (std::size_t v = 0; v < in.vertexCount(); ++v)
            for (int i = 0; i < kAttr; ++i) {
                const double f = i < 3 ? kNormalWeight : i < 6 ? 1.0 : 1.0 / uvRange;
                attr[v * kAttr + i] = scale * f * in.vertices[v * kF + 3 + i];
            }
        AQ.resize(in.vertexCount());
        struct Side { int tri; unsigned a, b; }; // wedges at the smaller / larger position id
        std::unordered_map<std::uint64_t, Side> first;
        first.reserve(tris.size() * 2);
        for (int t = 0; t < static_cast<int>(tris.size()); ++t) {
            const Tri& tr = tris[t];
            const D3 p0 = pos[tr.p[0]], e1 = pos[tr.p[1]] - p0, e2 = pos[tr.p[2]] - p0;
            const D3 n = cross(e1, e2);
            const double nn = dot(n, n);
            const double longest = std::max({dot(e1, e1), dot(e2, e2), dot(e2 - e1, e2 - e1)});
            if (nn > 1e-6 * longest * longest) { // slivers have no usable gradient
                const D3 g1 = cross(e2, n), g2 = cross(n, e1); // times 1/nn: barycentric gradients
                const double area = 0.5 * std::sqrt(nn);
                AttrQuadric q;
                q.w = area;
                for (int i = 0; i < kAttr; ++i) {
                    const auto k = static_cast<std::size_t>(i);
                    const double s0 = attr[tr.w[0] * kAttr + k];
                    const double d1 = (attr[tr.w[1] * kAttr + k] - s0) / nn;
                    const double d2 = (attr[tr.w[2] * kAttr + k] - s0) / nn;
                    const D3 g{g1.x * d1 + g2.x * d2, g1.y * d1 + g2.y * d2, g1.z * d1 + g2.z * d2};
                    const double d = s0 - dot(g, p0);
                    q.q.addPlane(g, d, area);
                    q.gx[k] = area * g.x; q.gy[k] = area * g.y; q.gz[k] = area * g.z;
                    q.d[k] = area * d;
                }
                for (unsigned w : tr.w) AQ[w].add(q);
            }
            for (int k = 0; k < 3; ++k) {
                int a = tr.p[k], b = tr.p[(k + 1) % 3];
                unsigned wa = tr.w[k], wb = tr.w[(k + 1) % 3];
                if (a > b) { std::swap(a, b); std::swap(wa, wb); }
                const auto [it, isNew] = first.emplace(edgeKey(a, b), Side{t, wa, wb});
                if (isNew) continue;
                const Side& o = it->second;
                const double jump = std::max(attribDist(in, wa, o.a), attribDist(in, wb, o.b));
                if (jump < kSeamJump) continue;
                // keep the jump line in place: a plane through the edge, perpendicular to each side
                const D3 e = pos[b] - pos[a];
                for (int side : {t, o.tri}) {
                    const Tri& st2 = tris[static_cast<std::size_t>(side)];
                    D3 pn = cross(e, cross(pos[st2.p[1]] - pos[st2.p[0]], pos[st2.p[2]] - pos[st2.p[0]]));
                    const double l = len(pn);
                    if (l <= 0) continue;
                    pn = {pn.x / l, pn.y / l, pn.z / l};
                    const double w = kSeamWeight * opt.preserveDetail * std::min(jump, 1.0) * dot(e, e);
                    const double d = -dot(pn, pos[a]);
                    Q[a].addPlane(pn, d, w); Q[b].addPlane(pn, d, w);
                }
            }
        }
    }
    if (opt.lockBorders)
        for (int p = 0; p < np; ++p) if (border[p]) locked[p] = 1;

    std::size_t live = tris.size();
    std::size_t target = opt.targetTriangles > 0
        ? opt.targetTriangles
        : static_cast<std::size_t>(std::ceil(std::clamp(opt.targetRatio, 0.f, 1.f) *
                                             static_cast<float>(live)));
    target = std::max<std::size_t>(target, 1);

    std::vector<char> alive(static_cast<std::size_t>(np), 1);
    std::vector<std::uint32_t> ver(static_cast<std::size_t>(np), 0);

    auto sharedTris = [&](int u, int v, std::vector<int>* out) {
        int n = 0;
        for (int t : vtris[u]) {
            const Tri& tr = tris[t];
            if (!tr.alive) continue;
            if (tr.p[0] == v || tr.p[1] == v || tr.p[2] == v) {
                ++n;
                if (out) out->push_back(t);
            }
        }
        return n;
    };
    // u may move onto v?
    auto allowed = [&](int u, int v) {
        if (locked[u]) return false;
        if (border[u] && sharedTris(u, v, nullptr) != 1) return false; // borders slide along themselves
        return true;
    };
    // Wedge of v that takes over the corner w of u: the one across a dying triangle, otherwise
    // the most similar one (same rule as the wedge remap of the collapse below).
    std::vector<std::pair<unsigned, unsigned>> across;
    std::vector<unsigned> uWedges, vCand;
    auto attrCost = [&](int u, int v) {
        across.clear(); uWedges.clear(); vCand.clear();
        for (int t : vtris[u]) {
            const Tri& tr = tris[t];
            if (!tr.alive) continue;
            unsigned wu = 0, wv = 0;
            bool hasV = false;
            for (int k = 0; k < 3; ++k) {
                if (tr.p[k] == u) wu = tr.w[k];
                if (tr.p[k] == v) { wv = tr.w[k]; hasV = true; }
            }
            if (std::find(uWedges.begin(), uWedges.end(), wu) == uWedges.end()) uWedges.push_back(wu);
            if (hasV) across.emplace_back(wu, wv);
        }
        double e = 0;
        for (unsigned wu : uWedges) {
            unsigned best = wu;
            bool found = false;
            for (const auto& pr : across)
                if (pr.first == wu) { best = pr.second; found = true; break; }
            if (!found) {
                if (vCand.empty())
                    for (int t : vtris[v]) {
                        const Tri& tr = tris[t];
                        if (!tr.alive) continue;
                        for (int k = 0; k < 3; ++k) if (tr.p[k] == v) vCand.push_back(tr.w[k]);
                    }
                float bd = 1e30f;
                for (unsigned c : vCand) {
                    const float d = attribDist(in, wu, c);
                    if (d < bd) { bd = d; best = c; }
                }
            }
            e += AQ[wu].eval(pos[v], &attr[best * kAttr]);
            e += AQ[best].eval(pos[v], &attr[best * kAttr]);
        }
        return e;
    };
    auto cost = [&](int u, int v) {
        Quadric q = Q[u];
        q.add(Q[v]);
        const double w = W[u] + W[v];
        const double e = q.eval(pos[v]);
        return std::max(e, 0.0) / (w > 0 ? w : 1.0);
    };

    auto totalCost = [&](int u, int v) {
        const double g = cost(u, v);
        if (!detail) return g;
        const double w = W[u] + W[v];
        return g + attrCost(u, v) / (w > 0 ? w : 1.0);
    };

    struct Cand {
        double cost;
        int u, v;
        std::uint32_t vu, vv;
        bool operator>(const Cand& o) const { return cost > o.cost; }
    };
    std::priority_queue<Cand, std::vector<Cand>, std::greater<Cand>> heap;
    auto pushPair = [&](int a, int b) {
        const bool ab = allowed(a, b), ba = allowed(b, a);
        if (!ab && !ba) return;
        const double cab = ab ? totalCost(a, b) : 1e300;
        const double cba = ba ? totalCost(b, a) : 1e300;
        if (cab <= cba) heap.push({cab, a, b, ver[a], ver[b]});
        else heap.push({cba, b, a, ver[b], ver[a]});
    };
    {
        std::unordered_set<std::uint64_t> seen;
        seen.reserve(tris.size() * 3);
        for (const Tri& tr : tris)
            for (int k = 0; k < 3; ++k) {
                const int a = tr.p[k], b = tr.p[(k + 1) % 3];
                if (seen.insert(edgeKey(a, b)).second) pushPair(a, b);
            }
    }

    const double maxErr2 = opt.maxError > 0 ? static_cast<double>(opt.maxError) * opt.maxError : 0.0;
    std::vector<int> nu, nv2, shared;
    std::vector<std::pair<unsigned, unsigned>> wmap;
    std::vector<std::pair<unsigned, unsigned>> moved;
    std::vector<unsigned> vWedges;
    double worst = 0.0;

    // A collapse can be refused (flip, link) now and be fine after its surroundings changed, or be
    // fine in the other direction. With preserveDetail such leftovers get further passes.
    int passes = detail ? 4 : 0;
    bool progress = false;
    auto refill = [&]() {
        if (passes == 0 || !progress) return false;
        --passes;
        progress = false;
        heap = {};
        for (const Tri& tr : tris) {
            if (!tr.alive) continue;
            for (int k = 0; k < 3; ++k) {
                const int a = tr.p[k], b = tr.p[(k + 1) % 3];
                // both directions; an edge of two triangles comes up twice with a, b swapped
                if (allowed(a, b)) heap.push({totalCost(a, b), a, b, ver[a], ver[b]});
                if (border[a] && border[b] && allowed(b, a))
                    heap.push({totalCost(b, a), b, a, ver[b], ver[a]});
            }
        }
        return !heap.empty();
    };

    while (live > target) {
        if (heap.empty() || (maxErr2 > 0 && heap.top().cost > maxErr2)) {
            if (refill()) continue;
            break;
        }
        const Cand c = heap.top();
        heap.pop();
        const int u = c.u, v = c.v;
        if (!alive[u] || !alive[v] || c.vu != ver[u] || c.vv != ver[v]) continue;
        if (!allowed(u, v)) continue;

        // link condition: common neighbours == opposite vertices of the shared triangles
        shared.clear();
        const int ns = sharedTris(u, v, &shared);
        if (ns == 0 || ns > 2) continue;
        auto collect = [&](int x, std::vector<int>& out) {
            out.clear();
            for (int t : vtris[x]) {
                if (!tris[t].alive) continue;
                for (int k = 0; k < 3; ++k) {
                    const int p = tris[t].p[k];
                    if (p != x) out.push_back(p);
                }
            }
            std::sort(out.begin(), out.end());
            out.erase(std::unique(out.begin(), out.end()), out.end());
        };
        collect(u, nu);
        collect(v, nv2);
        int common = 0;
        for (std::size_t i = 0, j = 0; i < nu.size() && j < nv2.size();) {
            if (nu[i] < nv2[j]) ++i;
            else if (nu[i] > nv2[j]) ++j;
            else { ++common; ++i; ++j; }
        }
        if (common != ns) continue;

        // flip / degeneration test for the triangles that move
        bool ok = true;
        for (int t : vtris[u]) {
            const Tri& tr = tris[t];
            if (!tr.alive) continue;
            if (tr.p[0] == v || tr.p[1] == v || tr.p[2] == v) continue;
            D3 a = pos[tr.p[0]], b = pos[tr.p[1]], cc = pos[tr.p[2]];
            const D3 n0 = cross(b - a, cc - a);
            if (tr.p[0] == u) a = pos[v];
            if (tr.p[1] == u) b = pos[v];
            if (tr.p[2] == u) cc = pos[v];
            const D3 n1 = cross(b - a, cc - a);
            const double l0 = len(n0), l1 = len(n1);
            if (l1 <= 1e-12 * (l0 + 1e-30)) { ok = false; break; }
            if (opt.preventFlips && l0 > 0 && dot(n0, n1) < 0.2 * l0 * l1) { ok = false; break; }
        }
        if (!ok) continue;

        progress = true;
        worst = std::max(worst, detail ? cost(u, v) : c.cost);

        // wedge remap: u-corner wedge -> v-corner wedge of a dying triangle
        wmap.clear();
        for (int t : shared) {
            Tri& tr = tris[t];
            unsigned wu = 0, wv = 0;
            for (int k = 0; k < 3; ++k) {
                if (tr.p[k] == u) wu = tr.w[k];
                if (tr.p[k] == v) wv = tr.w[k];
            }
            wmap.emplace_back(wu, wv);
            tr.alive = false;
            --live;
        }
        vWedges.clear();
        for (int t : vtris[v]) {
            const Tri& tr = tris[t];
            if (!tr.alive) continue;
            for (int k = 0; k < 3; ++k)
                if (tr.p[k] == v) vWedges.push_back(tr.w[k]);
        }
        for (const auto& pr : wmap) vWedges.push_back(pr.second);
        std::sort(vWedges.begin(), vWedges.end());
        vWedges.erase(std::unique(vWedges.begin(), vWedges.end()), vWedges.end());

        if (detail) for (const auto& pr : wmap) moved.push_back(pr);
        for (int t : vtris[u]) {
            Tri& tr = tris[t];
            if (!tr.alive) continue;
            for (int k = 0; k < 3; ++k) {
                if (tr.p[k] != u) continue;
                tr.p[k] = v;
                const unsigned w = tr.w[k];
                unsigned best = w;
                bool found = false;
                for (const auto& pr : wmap)
                    if (pr.first == w) { best = pr.second; found = true; break; }
                if (!found) {
                    float bd = 1e30f;
                    for (unsigned cand : vWedges) {
                        const float d = attribDist(in, w, cand);
                        if (d < bd) { bd = d; best = cand; }
                    }
                }
                tr.w[k] = best;
                if (detail) moved.emplace_back(w, best);
            }
            vtris[v].push_back(t);
        }
        if (detail) {
            std::sort(moved.begin(), moved.end());
            unsigned last = ~0u;
            for (const auto& pr : moved) // every wedge of u hands its history over once
                if (pr.first != last) { AQ[pr.second].add(AQ[pr.first]); last = pr.first; }
            moved.clear();
        }
        vtris[u].clear();
        alive[u] = 0;
        Q[v].add(Q[u]);
        W[v] += W[u];
        ++ver[v];

        auto& vt = vtris[v];
        vt.erase(std::remove_if(vt.begin(), vt.end(), [&](int t) { return !tris[t].alive; }), vt.end());
        std::sort(vt.begin(), vt.end());
        vt.erase(std::unique(vt.begin(), vt.end()), vt.end());
        collect(v, nv2);
        for (int n : nv2) pushPair(v, n);
    }

    std::vector<unsigned int> corners;
    corners.reserve(live * 3);
    for (const Tri& tr : tris)
        if (tr.alive) { corners.push_back(tr.w[0]); corners.push_back(tr.w[1]); corners.push_back(tr.w[2]); }
    MeshData out = compact(in, corners, sources);

    st.trianglesOut = out.indices.size() / 3;
    st.verticesOut = out.vertexCount();
    st.maxError = static_cast<float>(std::sqrt(worst));
    if (stats) *stats = st;
    return out;
}

} // namespace

MeshData simplifyMesh(const MeshData& in, const SimplifyOptions& opt, SimplifyStats* stats) {
    return simplify(in, opt, stats, nullptr, nullptr);
}

std::vector<MeshData> simplifyFrames(const std::vector<MeshData>& frames, const SimplifyOptions& opt,
                                     SimplifyStats* stats) {
    std::vector<MeshData> out;
    if (frames.empty()) { if (stats) *stats = {}; return out; }
    out.reserve(frames.size());
    const bool shared = std::all_of(frames.begin() + 1, frames.end(), [&](const MeshData& f) {
        return f.vertices.size() == frames[0].vertices.size() && f.indices == frames[0].indices;
    });
    if (!shared) {
        for (std::size_t f = 0; f < frames.size(); ++f)
            out.push_back(simplifyMesh(frames[f], opt, f == 0 ? stats : nullptr));
        return out;
    }
    std::vector<unsigned int> sources;
    out.push_back(simplify(frames[0], opt, stats, &frames, &sources));
    for (std::size_t f = 1; f < frames.size(); ++f) {
        MeshData m;
        m.indices = out[0].indices;
        m.vertices.reserve(sources.size() * kF);
        for (unsigned v : sources)
            m.vertices.insert(m.vertices.end(), frames[f].vertices.begin() + v * kF,
                              frames[f].vertices.begin() + (v + 1) * kF);
        out.push_back(std::move(m));
    }
    return out;
}

MeshData reduceMesh(const MeshData& in, const ReduceOptions& opt, SimplifyStats* stats) {
    D3 mn, mx;
    bounds(in, mn, mx);
    SimplifyOptions so;
    so.targetTriangles = 1; // the tolerance decides
    so.maxError = static_cast<float>(std::max(static_cast<double>(opt.tolerance), 1e-7) *
                                     std::max(len(mx - mn), 1e-12));
    so.preserveDetail = opt.preserveDetail;
    so.lockBorders = opt.lockBorders;
    SimplifyStats st;
    MeshData out = simplifyMesh(in, so, &st);
    if (opt.maxTriangles > 0 && st.trianglesOut > opt.maxTriangles) {
        so.targetTriangles = opt.maxTriangles;
        so.maxError = 0.f;
        out = simplifyMesh(in, so, &st);
    }
    if (stats) *stats = st;
    return out;
}

// ------------------------------------------------------------------------------------
// vertex clustering
// ------------------------------------------------------------------------------------

float clusterCellSize(const MeshData& in, int cells) {
    D3 mn, mx;
    bounds(in, mn, mx);
    const double ext = std::max({mx.x - mn.x, mx.y - mn.y, mx.z - mn.z, 1e-9});
    return static_cast<float>(ext / std::max(cells, 1));
}

MeshData clusterSimplify(const MeshData& in, float cellSize, SimplifyStats* stats) {
    SimplifyStats st;
    st.verticesIn = in.vertexCount();
    st.trianglesIn = triangleCount(in);
    const std::vector<unsigned int> idx = indexView(in);
    MeshData out;
    if (cellSize <= 0.f || idx.empty()) {
        out = compact(in, idx);
    } else {
        D3 mn, mx;
        bounds(in, mn, mx);
        const double inv = 1.0 / cellSize;
        const std::size_t nv = in.vertexCount();
        std::unordered_map<Key3, int, Key3Hash> map;
        map.reserve(nv);
        std::vector<int> cl(nv);
        std::vector<double> sum;
        std::vector<int> cnt;
        for (std::size_t v = 0; v < nv; ++v) {
            const D3 p = vpos(in, v) - mn;
            const Key3 k{static_cast<std::int64_t>(std::floor(p.x * inv)),
                         static_cast<std::int64_t>(std::floor(p.y * inv)),
                         static_cast<std::int64_t>(std::floor(p.z * inv))};
            auto it = map.find(k);
            int id;
            if (it == map.end()) {
                id = static_cast<int>(cnt.size());
                map.emplace(k, id);
                cnt.push_back(0);
                sum.resize(sum.size() + kF, 0.0);
            } else {
                id = it->second;
            }
            cl[v] = id;
            ++cnt[static_cast<std::size_t>(id)];
            for (int i = 0; i < kF; ++i) sum[static_cast<std::size_t>(id) * kF + i] += in.vertices[v * kF + i];
        }
        // triangles: drop collapsed + duplicates (orientation of the first one wins)
        std::unordered_set<Key3, Key3Hash> seen;
        std::vector<int> used(cnt.size(), -1);
        for (std::size_t t = 0; t + 2 < idx.size(); t += 3) {
            const int a = cl[idx[t]], b = cl[idx[t + 1]], c = cl[idx[t + 2]];
            if (a == b || b == c || a == c) continue;
            std::array<int, 3> s{a, b, c};
            std::sort(s.begin(), s.end());
            if (!seen.insert(Key3{s[0], s[1], s[2]}).second) continue;
            for (int id : {a, b, c}) {
                if (used[static_cast<std::size_t>(id)] < 0) {
                    used[static_cast<std::size_t>(id)] = static_cast<int>(out.vertexCount());
                    const double n = cnt[static_cast<std::size_t>(id)];
                    float f[kF];
                    for (int i = 0; i < kF; ++i)
                        f[i] = static_cast<float>(sum[static_cast<std::size_t>(id) * kF + i] / n);
                    const float nl = std::sqrt(f[3] * f[3] + f[4] * f[4] + f[5] * f[5]);
                    if (nl > 1e-8f) { f[3] /= nl; f[4] /= nl; f[5] /= nl; }
                    out.vertices.insert(out.vertices.end(), f, f + kF);
                }
                out.indices.push_back(static_cast<unsigned int>(used[static_cast<std::size_t>(id)]));
            }
        }
    }
    st.trianglesOut = out.indices.size() / 3;
    st.verticesOut = out.vertexCount();
    if (stats) *stats = st;
    return out;
}

// ------------------------------------------------------------------------------------
// shading helpers
// ------------------------------------------------------------------------------------

MeshData flatShaded(const MeshData& in, bool averageFaceColor) {
    const std::vector<unsigned int> idx = indexView(in);
    MeshData out;
    out.vertices.reserve(idx.size() * kF);
    for (std::size_t t = 0; t + 2 < idx.size(); t += 3) {
        const float* v[3] = {&in.vertices[idx[t] * kF], &in.vertices[idx[t + 1] * kF],
                             &in.vertices[idx[t + 2] * kF]};
        const D3 a{v[0][0], v[0][1], v[0][2]}, b{v[1][0], v[1][1], v[1][2]}, c{v[2][0], v[2][1], v[2][2]};
        D3 n = cross(b - a, c - a);
        const double l = len(n);
        if (l <= 0) continue; // degenerate
        n = {n.x / l, n.y / l, n.z / l};
        float col[3] = {0, 0, 0};
        for (int k = 0; k < 3; ++k)
            for (int i = 0; i < 3; ++i) col[i] += v[k][6 + i] / 3.f;
        for (int k = 0; k < 3; ++k) {
            float f[kF];
            std::copy(v[k], v[k] + kF, f);
            f[3] = static_cast<float>(n.x); f[4] = static_cast<float>(n.y); f[5] = static_cast<float>(n.z);
            if (averageFaceColor) { f[6] = col[0]; f[7] = col[1]; f[8] = col[2]; }
            out.vertices.insert(out.vertices.end(), f, f + kF);
        }
    }
    return out; // non-indexed
}

void computeSmoothNormals(MeshData& data, float weldEpsilon) {
    const std::vector<unsigned int> idx = indexView(data);
    std::vector<D3> pos;
    const std::vector<int> pid = weldPositions(data, weldEps(data, weldEpsilon), pos);
    std::vector<D3> acc(pos.size());
    for (std::size_t t = 0; t + 2 < idx.size(); t += 3) {
        const D3 a = vpos(data, idx[t]), b = vpos(data, idx[t + 1]), c = vpos(data, idx[t + 2]);
        const D3 n = cross(b - a, c - a); // length = 2 * area -> area weighting
        for (int k = 0; k < 3; ++k) {
            D3& s = acc[static_cast<std::size_t>(pid[idx[t + k]])];
            s.x += n.x; s.y += n.y; s.z += n.z;
        }
    }
    for (std::size_t v = 0; v < data.vertexCount(); ++v) {
        const D3 n = acc[static_cast<std::size_t>(pid[v])];
        const double l = len(n);
        if (l <= 0) continue;
        float* f = &data.vertices[v * kF];
        f[3] = static_cast<float>(n.x / l); f[4] = static_cast<float>(n.y / l); f[5] = static_cast<float>(n.z / l);
    }
}

MeshData lowPoly(const MeshData& in, const LowPolyOptions& opt, SimplifyStats* stats) {
    SimplifyOptions so;
    so.targetRatio = opt.targetRatio;
    so.targetTriangles = opt.targetTriangles;
    so.lockBorders = opt.lockBorders;
    MeshData s = simplifyMesh(in, so, stats);
    if (!opt.flat) return s;
    MeshData f = flatShaded(s, opt.averageFaceColor);
    if (stats) stats->verticesOut = f.vertexCount();
    return f;
}

// ------------------------------------------------------------------------------------
// LOD chain
// ------------------------------------------------------------------------------------

std::vector<MeshData> buildLodChain(const MeshData& in, int levels, float ratioPerLevel,
                                    bool lockBorders, float preserveDetail) {
    std::vector<MeshData> out;
    levels = std::clamp(levels, 1, 8);
    ratioPerLevel = std::clamp(ratioPerLevel, 0.01f, 0.95f);
    out.push_back(compact(in, indexView(in)));
    const std::size_t base = triangleCount(out.front());
    double ratio = 1.0;
    for (int l = 1; l < levels; ++l) {
        ratio *= ratioPerLevel;
        SimplifyOptions so;
        so.targetTriangles = std::max<std::size_t>(4, static_cast<std::size_t>(base * ratio));
        so.lockBorders = lockBorders;
        so.preserveDetail = preserveDetail;
        MeshData m = simplifyMesh(in, so);
        const std::size_t prev = triangleCount(out.back());
        if (triangleCount(m) == 0 || triangleCount(m) * 100 >= prev * 95) break; // no real gain
        out.push_back(std::move(m));
    }
    return out;
}

LodMesh makeLodMesh(const MeshData& in, int levels, float ratioPerLevel, float fovYDeg,
                    bool lockBorders, float preserveDetail) {
    std::vector<MeshData> chain = buildLodChain(in, levels, ratioPerLevel, lockBorders, preserveDetail);
    std::vector<Mesh> meshes;
    meshes.reserve(chain.size());
    for (const MeshData& d : chain) {
        Mesh m;
        if (!m.create()) return LodMesh{};
        m.setMeshData(d);
        meshes.push_back(std::move(m));
    }
    const float radius = meshes.front().boundingSphere().w;
    std::vector<float> fractions;
    float f = 0.5f;
    for (std::size_t i = 1; i < meshes.size(); ++i, f *= 0.5f) fractions.push_back(f);
    LodMesh out;
    out.create(std::move(meshes),
               LodMesh::defaultDistances(math::radians(fovYDeg), radius, fractions));
    return out;
}

} // namespace fuhgl::render
