#include "fuhgl/render/sculpt.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

namespace fuhgl::render::sculpt {

using math::Vec3;

namespace {
float len(const Vec3& v) { return std::sqrt(math::dot(v, v)); }
Vec3 minOf(const Vec3& a, const Vec3& b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
Vec3 maxOf(const Vec3& a, const Vec3& b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }
float smoothMin(float a, float b, float k) {
    if (k <= 0.f) return std::min(a, b);
    const float h = std::clamp(0.5f + 0.5f * (b - a) / k, 0.f, 1.f);
    return b + (a - b) * h - k * h * (1.f - h);
}
} // namespace

float Shape::distance(const Vec3& p) const {
    if (kind == Kind::Ball) {
        const Vec3 q{(p.x - a.x) / b.x, (p.y - a.y) / b.y, (p.z - a.z) / b.z};
        return (len(q) - 1.f) * std::min({b.x, b.y, b.z});
    }
    if (kind == Kind::Capsule) {
        const Vec3 d = b - a;
        const float t = std::clamp(math::dot(p - a, d) / std::max(math::dot(d, d), 1e-12f), 0.f, 1.f);
        return len(p - a - d * t) - (ra + (rb - ra) * t);
    }
    const Vec3 q{std::abs(p.x - a.x) - (b.x - ra), std::abs(p.y - a.y) - (b.y - ra), std::abs(p.z - a.z) - (b.z - ra)};
    return len(maxOf(q, Vec3{0.f})) + std::min(std::max({q.x, q.y, q.z}), 0.f) - ra;
}

Vec3 Shape::boundsMin() const {
    if (kind == Kind::Capsule) return minOf(a - Vec3{ra}, b - Vec3{rb});
    return a - b;
}
Vec3 Shape::boundsMax() const {
    if (kind == Kind::Capsule) return maxOf(a + Vec3{ra}, b + Vec3{rb});
    return a + b;
}

Shape ball(const Vec3& centre, const Vec3& radii) { return {Kind::Ball, centre, radii, 0.f, 0.f}; }
Shape ball(const Vec3& centre, float radius) { return ball(centre, Vec3{radius}); }
Shape capsule(const Vec3& a, const Vec3& b, float ra, float rb) { return {Kind::Capsule, a, b, ra, rb}; }
Shape box(const Vec3& centre, const Vec3& size, float rounding) {
    const Vec3 half = size * 0.5f;
    return {Kind::Box, centre, half, std::min({rounding, half.x, half.y, half.z}), 0.f};
}

void Sculpt::add(const Shape& shape, const Vec3& colour, int joint, float blend) {
    ops_.push_back({shape, colour, joint, blend, false});
}
void Sculpt::cut(const Shape& shape, const Vec3& colour) { ops_.push_back({shape, colour, 0, 0.f, true}); }

float Sculpt::distance(const Vec3& p) const {
    float d = 1e9f;
    for (const auto& op : ops_) {
        const float v = op.shape.distance(p);
        d = op.subtract ? std::max(d, -v) : smoothMin(d, v, op.blend);
    }
    return d;
}

Model Sculpt::build(float voxel, const Paint& paint, float skinWidth) const {
    Model out;
    if (voxel <= 0.f) return out;
    Vec3 lo{1e9f}, hi{-1e9f};
    for (const auto& op : ops_)
        if (!op.subtract) { lo = minOf(lo, op.shape.boundsMin()); hi = maxOf(hi, op.shape.boundsMax()); }
    if (lo.x > hi.x) return out;
    lo = lo - Vec3{voxel * 3.f};
    hi = hi + Vec3{voxel * 3.f};
    const int nx = int((hi.x - lo.x) / voxel) + 2, ny = int((hi.y - lo.y) / voxel) + 2, nz = int((hi.z - lo.z) / voxel) + 2;
    if (double(nx) * ny * nz > 3e7) return out;
    const auto at = [&](int x, int y, int z) { return (std::size_t(z) * ny + y) * nx + x; };
    const auto point = [&](int x, int y, int z) { return lo + Vec3{float(x), float(y), float(z)} * voxel; };

    // Sample shape by shape, only near each shape.
    std::vector<float> field(std::size_t(nx) * ny * nz, 1.f);
    for (const auto& op : ops_) {
        const float margin = op.blend + voxel * 3.f;
        const Vec3 a = (op.shape.boundsMin() - lo - Vec3{margin}) * (1.f / voxel);
        const Vec3 b = (op.shape.boundsMax() - lo + Vec3{margin}) * (1.f / voxel);
        for (int z = std::max(0, int(a.z)); z <= std::min(nz - 1, int(b.z) + 1); ++z)
            for (int y = std::max(0, int(a.y)); y <= std::min(ny - 1, int(b.y) + 1); ++y)
                for (int x = std::max(0, int(a.x)); x <= std::min(nx - 1, int(b.x) + 1); ++x) {
                    float& d = field[at(x, y, z)];
                    const float v = op.shape.distance(point(x, y, z));
                    d = op.subtract ? std::max(d, -v) : smoothMin(d, v, op.blend);
                }
    }

    // Surface nets: one vertex per cell the surface crosses, one quad per crossed grid edge.
    struct Sum { Vec3 p{0.f}; int n = 0; };
    std::map<std::size_t, Sum> cells;
    std::vector<std::pair<std::size_t, bool>> quadCells; // 4 cell keys per quad; flag = flip
    for (int axis = 0; axis < 3; ++axis) {
        const int step[3] = {axis == 0, axis == 1, axis == 2};
        const int u = (axis + 1) % 3, v = (axis + 2) % 3;
        for (int z = 1; z < nz - 1; ++z)
            for (int y = 1; y < ny - 1; ++y)
                for (int x = 1; x < nx - 1; ++x) {
                    const float va = field[at(x, y, z)], vb = field[at(x + step[0], y + step[1], z + step[2])];
                    if ((va < 0.f) == (vb < 0.f)) continue;
                    const float t = va / (va - vb);
                    const Vec3 p = point(x, y, z) + Vec3{float(step[0]), float(step[1]), float(step[2])} * (t * voxel);
                    const int offsets[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
                    for (const auto& o : offsets) {
                        int c[3] = {x, y, z};
                        c[u] -= o[0];
                        c[v] -= o[1];
                        const std::size_t key = at(c[0], c[1], c[2]);
                        auto& sum = cells[key];
                        sum.p += p;
                        ++sum.n;
                        quadCells.push_back({key, va >= 0.f});
                    }
                }
    }
    std::vector<Vec3> points, normals;
    std::map<std::size_t, unsigned> ids;
    const float e = voxel * 0.25f;
    for (const auto& [key, sum] : cells) {
        const Vec3 p = sum.p * (1.f / float(sum.n));
        Vec3 n{distance(p + Vec3{e, 0, 0}) - distance(p - Vec3{e, 0, 0}),
               distance(p + Vec3{0, e, 0}) - distance(p - Vec3{0, e, 0}),
               distance(p + Vec3{0, 0, e}) - distance(p - Vec3{0, 0, e})};
        const float l = len(n);
        ids[key] = unsigned(points.size());
        points.push_back(p);
        normals.push_back(l > 0.f ? n * (1.f / l) : Vec3{0, 1, 0});
    }

    // Joint weights per surface point: nearest shape of each joint.
    int jointCount = 1;
    for (const auto& op : ops_) jointCount = std::max(jointCount, op.joint + 1);
    std::vector<float> nearest(jointCount);
    std::vector<std::uint8_t> pointJoints(points.size() * 4, 0);
    std::vector<float> pointWeights(points.size() * 4, 0.f);
    for (std::size_t i = 0; i < points.size(); ++i) {
        std::fill(nearest.begin(), nearest.end(), 1e9f);
        for (const auto& op : ops_)
            if (!op.subtract) nearest[op.joint] = std::min(nearest[op.joint], op.shape.distance(points[i]));
        const float best = *std::min_element(nearest.begin(), nearest.end());
        std::vector<std::pair<float, int>> w;
        for (int j = 0; j < jointCount; ++j) {
            const float value = std::exp(-(nearest[j] - best) / std::max(skinWidth, 1e-5f));
            if (value >= 0.02f) w.push_back({value, j});
        }
        std::sort(w.rbegin(), w.rend());
        float total = 0.f;
        for (std::size_t k = 0; k < std::min<std::size_t>(4, w.size()); ++k) total += w[k].first;
        for (std::size_t k = 0; k < std::min<std::size_t>(4, w.size()); ++k) {
            pointJoints[i * 4 + k] = std::uint8_t(w[k].second);
            pointWeights[i * 4 + k] = w[k].first / total;
        }
    }

    // Material of a face = last shape that shaped the surface there; vertices are split
    // between materials so colour borders stay crisp.
    const auto material = [&](const Vec3& p) {
        float d = 1e9f;
        std::size_t m = 0;
        for (std::size_t i = 0; i < ops_.size(); ++i) {
            const auto& op = ops_[i];
            const float v = op.shape.distance(p);
            if (!op.subtract) {
                if (v < d) m = i;
                d = smoothMin(d, v, op.blend);
            } else {
                if (-v > d - 0.002f) m = i;
                d = std::max(d, -v);
            }
        }
        return m;
    };
    std::map<std::pair<unsigned, std::size_t>, unsigned> split;
    const auto vertex = [&](unsigned point_, std::size_t m, const Vec3& colour) {
        const auto [it, fresh] = split.try_emplace({point_, m}, unsigned(out.mesh.vertexCount()));
        if (fresh) {
            const Vec3 &p = points[point_], &n = normals[point_];
            out.mesh.vertices.insert(out.mesh.vertices.end(),
                                     {p.x, p.y, p.z, n.x, n.y, n.z, colour.x, colour.y, colour.z, p.x, p.z});
            out.joints.insert(out.joints.end(), pointJoints.begin() + point_ * 4, pointJoints.begin() + point_ * 4 + 4);
            out.weights.insert(out.weights.end(), pointWeights.begin() + point_ * 4, pointWeights.begin() + point_ * 4 + 4);
        }
        return it->second;
    };
    const auto triangle = [&](unsigned a, unsigned b, unsigned c) {
        const Vec3 face = math::cross(points[b] - points[a], points[c] - points[a]);
        if (math::dot(face, normals[a] + normals[b] + normals[c]) < 0.f) std::swap(b, c);
        const Vec3 centre = (points[a] + points[b] + points[c]) * (1.f / 3.f);
        const std::size_t m = material(centre);
        const Vec3 colour = paint ? paint(centre, ops_[m].colour) : ops_[m].colour;
        // Painted spots need their own vertices too: key by material and colour.
        const std::size_t key = m * 4096 + (std::size_t(colour.x * 15.f) * 256 + std::size_t(colour.y * 15.f) * 16 +
                                            std::size_t(colour.z * 15.f));
        const unsigned ia = vertex(a, key, colour), ib = vertex(b, key, colour), ic = vertex(c, key, colour);
        out.mesh.indices.insert(out.mesh.indices.end(), {ia, ib, ic});
    };
    for (std::size_t q = 0; q + 3 < quadCells.size(); q += 4) {
        unsigned v[4];
        for (int k = 0; k < 4; ++k) v[k] = ids.at(quadCells[q + k].first);
        if (quadCells[q].second) std::swap(v[1], v[3]);
        triangle(v[0], v[1], v[2]);
        triangle(v[0], v[2], v[3]);
    }
    return out;
}

MeshData pose(const Model& model, const std::vector<Bone>& bones, const std::vector<JointPose>& poses) {
    MeshData out = model.mesh;
    if (poses.size() != bones.size() || model.joints.size() != out.vertexCount() * 4) return out;
    std::vector<math::Quat> rotation(bones.size());
    std::vector<Vec3> position(bones.size());
    for (std::size_t i = 0; i < bones.size(); ++i) {
        const int parent = bones[i].parent;
        if (parent < 0 || std::size_t(parent) >= i) {
            rotation[i] = poses[i].rotation;
            position[i] = bones[i].rest + poses[i].offset;
        } else {
            rotation[i] = rotation[parent] * poses[i].rotation;
            position[i] = position[parent] + rotation[parent] * (bones[i].rest - bones[parent].rest + poses[i].offset);
        }
    }
    for (std::size_t v = 0; v < out.vertexCount(); ++v) {
        float* f = &out.vertices[v * MeshData::kFloatsPerVertex];
        const Vec3 p{f[0], f[1], f[2]}, n{f[3], f[4], f[5]};
        Vec3 sp{0.f}, sn{0.f};
        for (int k = 0; k < 4; ++k) {
            const float w = model.weights[v * 4 + k];
            const std::size_t j = model.joints[v * 4 + k];
            if (w <= 0.f || j >= bones.size()) continue;
            sp += (rotation[j] * (p - bones[j].rest) + position[j]) * w;
            sn += (rotation[j] * n) * w;
        }
        const float l = len(sn);
        if (l > 0.f) sn = sn * (1.f / l);
        f[0] = sp.x; f[1] = sp.y; f[2] = sp.z; f[3] = sn.x; f[4] = sn.y; f[5] = sn.z;
    }
    return out;
}

void append(MeshData& into, const MeshData& add) {
    const auto base = static_cast<unsigned>(into.vertexCount());
    into.vertices.insert(into.vertices.end(), add.vertices.begin(), add.vertices.end());
    for (const auto i : add.indices) into.indices.push_back(base + i);
}

} // namespace fuhgl::render::sculpt
