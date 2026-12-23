#include <fuhgl/render/sculpt.hpp>

#include <array>
#include <cmath>
#include <iostream>
#include <map>

using namespace fuhgl::render;
using fuhgl::math::Vec3;

int main() {
    int failures = 0;
    const auto check = [&](bool ok, const char* what) {
        if (!ok) { std::cerr << "FAIL: " << what << '\n'; ++failures; }
    };
    sculpt::Sculpt s;
    s.add(sculpt::capsule({0, 0, 0}, {0, 1, 0}, 0.2f, 0.2f), {0, 1, 0}, 0);
    s.add(sculpt::capsule({0, 1, 0}, {0, 2, 0}, 0.2f, 0.1f), {0, 1, 0}, 1, 0.02f);
    s.cut(sculpt::ball({0, 0.5f, 0.2f}, 0.1f), {1, 0, 0});
    check(s.distance({0, 0.3f, 0}) < 0.f, "inside");
    check(s.distance({0, 0.5f, 0.18f}) > 0.f, "cut");
    const auto model = s.build(0.03f);
    const auto& mesh = model.mesh;
    check(!mesh.indices.empty() && model.weights.size() == mesh.vertexCount() * 4, "meshed with weights");
    // Closed: every directed edge of positions has its opposite (colour splits weld by position).
    std::map<std::pair<std::array<float, 3>, std::array<float, 3>>, int> edges;
    const auto at = [&](unsigned i) {
        const float* f = &mesh.vertices[i * MeshData::kFloatsPerVertex];
        return std::array<float, 3>{f[0], f[1], f[2]};
    };
    for (std::size_t i = 0; i < mesh.indices.size(); i += 3)
        for (int k = 0; k < 3; ++k) ++edges[{at(mesh.indices[i + k]), at(mesh.indices[i + (k + 1) % 3])}];
    int open = 0;
    for (const auto& [edge, count] : edges) {
        const auto other = edges.find({edge.second, edge.first});
        open += other == edges.end() || other->second != count;
    }
    check(open == 0, "closed and consistently oriented");
    bool red = false;
    for (std::size_t v = 0; v < mesh.vertexCount(); ++v) red |= mesh.vertices[v * 11 + 6] > 0.5f;
    check(red, "cut colour");
    // Bending joint 1 by 90 degrees around Z moves the tip towards -X.
    const std::vector<sculpt::Bone> bones{{-1, {0, 0, 0}}, {0, {0, 1, 0}}};
    std::vector<sculpt::JointPose> poses(2);
    poses[1].rotation = fuhgl::math::fromAxisAngle(1.5707963f, {0, 0, 1});
    const auto posed = sculpt::pose(model, bones, poses);
    float minX = 0.f, maxY = 0.f;
    for (std::size_t v = 0; v < posed.vertexCount(); ++v) {
        minX = std::min(minX, posed.vertices[v * 11]);
        maxY = std::max(maxY, posed.vertices[v * 11 + 1]);
    }
    check(minX < -0.9f && maxY < 1.4f, "posed by the skeleton");
    check(sculpt::Sculpt{}.build(0.1f).mesh.indices.empty(), "empty model");
    std::cout << (failures ? "sculpt FAILED\n" : "sculpt OK\n");
    return failures;
}
