#pragma once

/// @file sculpt.hpp
/// @brief Organic CSG models with a skeleton: smooth union and cut of signed distance shapes,
/// one colour and one joint per shape, meshed with surface nets and posed with linear blend
/// skinning. Pure CPU (no GL). Use solid.hpp for hard-edged boolean bodies.
///
/// @code
///   sculpt::Sculpt s;
///   s.add(sculpt::capsule({0,0,0}, {0,1,0}, .2f, .1f), {0.4f,0.5f,0.3f}, 0, 0.02f);
///   s.cut(sculpt::ball({0,0.5f,0.2f}, {.1f,.1f,.1f}), {0.4f,0.05f,0.05f});
///   sculpt::Model model = s.build(0.02f);
///   MeshData posed = sculpt::pose(model, bones, jointPoses);
/// @endcode

#include "mesh.hpp"
#include "../math.hpp"

#include <cstdint>
#include <functional>
#include <vector>

namespace fuhgl::render::sculpt {

enum class Kind { Ball, Capsule, Box };

/// @brief One signed distance shape (negative inside).
struct Shape {
    Kind kind = Kind::Ball;
    math::Vec3 a, b;             ///< ball/box: centre in a, radii/half size in b; capsule: ends
    float ra = 0.f, rb = 0.f;    ///< capsule radii; box: edge rounding in ra
    float distance(const math::Vec3& p) const;
    math::Vec3 boundsMin() const;
    math::Vec3 boundsMax() const;
};

Shape ball(const math::Vec3& centre, const math::Vec3& radii); ///< ellipsoid
Shape ball(const math::Vec3& centre, float radius);
Shape capsule(const math::Vec3& a, const math::Vec3& b, float ra, float rb); ///< tapered
Shape box(const math::Vec3& centre, const math::Vec3& size, float rounding = 0.004f);

/// @brief Meshed model in its rest pose. 4 joint indices and weights per vertex.
struct Model {
    MeshData mesh;
    std::vector<std::uint8_t> joints;
    std::vector<float> weights;
};

/// @brief Changes a surface colour by position, e.g. spots on skin.
using Paint = std::function<math::Vec3(const math::Vec3& position, const math::Vec3& colour)>;

class Sculpt {
public:
    /// @brief Unites a shape; `blend` > 0 rounds the transition (smooth union).
    void add(const Shape& shape, const math::Vec3& colour, int joint = 0, float blend = 0.f);
    /// @brief Cuts a shape out; the cut surface gets `colour`.
    void cut(const Shape& shape, const math::Vec3& colour);
    float distance(const math::Vec3& p) const;
    /// @brief Surface nets with cubic cells of size `voxel`. `skinWidth` = falloff of the
    /// joint weights around a joint. Empty model when there is nothing to mesh.
    Model build(float voxel, const Paint& paint = {}, float skinWidth = 0.018f) const;

private:
    struct Op { Shape shape; math::Vec3 colour; int joint; float blend; bool subtract; };
    std::vector<Op> ops_;
};

/// @brief One joint of the skeleton; parents come before their children.
struct Bone {
    int parent = -1;
    math::Vec3 rest; ///< position in the rest pose, model space
};

/// @brief Rotation of a joint around itself and an extra offset (mostly for the root).
struct JointPose {
    math::Quat rotation;
    math::Vec3 offset;
};

/// @brief Forward kinematics + linear blend skinning. `poses` must match `bones`;
/// otherwise the rest mesh is returned.
MeshData pose(const Model& model, const std::vector<Bone>& bones, const std::vector<JointPose>& poses);

/// @brief Appends `add` to `into` (indices are shifted).
void append(MeshData& into, const MeshData& add);

} // namespace fuhgl::render::sculpt
