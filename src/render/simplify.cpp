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

MeshData compact(const MeshData& in, const std::vector<unsigned int>& corners) {
    MeshData out;
    std::vector<int> remap(in.vertexCount(), -1);
    out.indices.reserve(corners.size());
    for (unsigned w : corners) {
        if (remap[w] < 0) {
            remap[w] = static_cast<int>(out.vertexCount());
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

} // namespace

std::size_t triangleCount(const MeshData& data) {
    return data.indices.empty() ? data.vertexCount() / 3 : data.indices.size() / 3;
}

// ------------------------------------------------------------------------------------
// QEM half-edge collapse
// ------------------------------------------------------------------------------------

MeshData simplifyMesh(const MeshData& in, const SimplifyOptions& opt, SimplifyStats* stats) {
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
    const std::vector<int> pid = weldPositions(in, weldEps(in, opt.weldEpsilon), pos);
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
    auto cost = [&](int u, int v) {
        Quadric q = Q[u];
        q.add(Q[v]);
        const double w = W[u] + W[v];
        const double e = q.eval(pos[v]);
        return std::max(e, 0.0) / (w > 0 ? w : 1.0);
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
        const double cab = ab ? cost(a, b) : 1e300;
        const double cba = ba ? cost(b, a) : 1e300;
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
    std::vector<unsigned> vWedges;
    double worst = 0.0;

    while (live > target && !heap.empty()) {
        const Cand c = heap.top();
        heap.pop();
        const int u = c.u, v = c.v;
        if (!alive[u] || !alive[v] || c.vu != ver[u] || c.vv != ver[v]) continue;
        if (maxErr2 > 0 && c.cost > maxErr2) break;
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
            }
            vtris[v].push_back(t);
        }
        vtris[u].clear();
        alive[u] = 0;
        Q[v].add(Q[u]);
        W[v] += W[u];
        ++ver[v];
        worst = std::max(worst, c.cost);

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
    MeshData out = compact(in, corners);

    st.trianglesOut = out.indices.size() / 3;
    st.verticesOut = out.vertexCount();
    st.maxError = static_cast<float>(std::sqrt(worst));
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
                                    bool lockBorders) {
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
        MeshData m = simplifyMesh(in, so);
        const std::size_t prev = triangleCount(out.back());
        if (triangleCount(m) == 0 || triangleCount(m) * 100 >= prev * 95) break; // no real gain
        out.push_back(std::move(m));
    }
    return out;
}

LodMesh makeLodMesh(const MeshData& in, int levels, float ratioPerLevel, float fovYDeg,
                    bool lockBorders) {
    std::vector<MeshData> chain = buildLodChain(in, levels, ratioPerLevel, lockBorders);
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
