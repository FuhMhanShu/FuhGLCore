#pragma once

/// @file scene_builder.hpp
/// @brief F57: fluent builder for render::SceneView — declarative scene setup
/// without manual struct field assignment. Header-only, pure value type, no GL handles.
/// Backward compatible: SceneView can still be filled by hand.

#include "scene.hpp"
#include "light.hpp"

#include <vector>

#define FUHGL_SCENE_BUILDER_F57 1 // feature macro: render::SceneBuilder fluent API

namespace fuhgl::render {

/// @brief F57: fluent builder that accumulates a SceneView.
///
/// @code
///   auto scene = render::SceneBuilder()
///       .camera(&cam)
///       .size(1280, 720)
///       .clearColor({0.1f, 0.1f, 0.15f})
///       .ambient({0.1f, 0.1f, 0.12f})
///       .addLight(render::Light::directional({0.f, -1.f, 0.f}, {1.f, 0.95f, 0.85f}, 3.f))
///       .addItem(mesh, material, modelMatrix)
///       .fog({0.05f, 0.05f, 0.08f}, 0.01f)
///       .build();
///   renderer.render(scene);
/// @endcode
class SceneBuilder {
public:
    SceneBuilder() = default;

    /// @brief Set the camera (required for rendering).
    SceneBuilder& camera(const Camera* cam) { view_.camera = cam; return *this; }
    /// @brief Set the viewport size in pixels (sets width, height, aspect).
    SceneBuilder& size(int width, int height) {
        view_.width = width;
        view_.height = height;
        view_.aspect = height > 0 ? static_cast<float>(width) / static_cast<float>(height) : 1.f;
        return *this;
    }
    /// @brief Set the clear color.
    SceneBuilder& clearColor(math::Vec3 c) { view_.clearColor = c; return *this; }
    /// @brief Set the ambient light term.
    SceneBuilder& ambient(math::Vec3 a) { view_.ambient = a; return *this; }
    /// @brief Add one light.
    SceneBuilder& addLight(const Light& light) { view_.lights.push_back(light); return *this; }
    /// @brief Add multiple lights at once.
    SceneBuilder& addLights(std::vector<Light> lights) {
        for (auto& l : lights) view_.lights.push_back(std::move(l));
        return *this;
    }
    /// @brief Add one draw item (mesh + material + model matrix).
    SceneBuilder& addItem(const Mesh* mesh, const Material* material, const math::Mat4& model = {}) {
        view_.items.push_back({mesh, material, model, nullptr});
        return *this;
    }
    /// @brief Add one draw item with LOD (F41).
    SceneBuilder& addItem(const Mesh* mesh, const Material* material, const math::Mat4& model, const LodMesh* lod) {
        view_.items.push_back({mesh, material, model, lod});
        return *this;
    }
    /// @brief Set exponential distance fog (F16).
    SceneBuilder& fog(math::Vec3 color, float density) {
        view_.fogColor = color;
        view_.fogDensity = density;
        return *this;
    }
    /// @brief Set the sun disk / god-ray source (F17).
    SceneBuilder& sun(math::Vec3 direction, math::Vec3 color, float angularCos = 0.99995f) {
        view_.sunDirection = direction;
        view_.sunColor = color;
        view_.sunCos = angularCos;
        return *this;
    }
    /// @brief Attach a shadow map (F15).
    SceneBuilder& shadow(const ShadowMap* map, const math::Mat4& lightVP, int lightIndex = 0, float strength = 1.f) {
        view_.shadowMap = map;
        view_.lightVP = lightVP;
        view_.shadowLightIndex = lightIndex;
        view_.shadowStrength = strength;
        return *this;
    }
    /// @brief Attach cascaded shadow maps (F30).
    SceneBuilder& cascades(const CascadeShadowMap* csm) { view_.cascades = csm; return *this; }
    /// @brief Set the IBL environment (F29).
    SceneBuilder& environment(const Environment* env) { view_.env = env; return *this; }
    /// @brief Set the TAA jitter (F32).
    SceneBuilder& jitter(math::Vec2 j) { view_.jitter = j; return *this; }
    /// @brief Toggle LOD (F41).
    SceneBuilder& lodEnabled(bool on) { view_.lodEnabled = on; return *this; }

    /// @brief Access the underlying SceneView (mutable — for advanced fields not covered above).
    SceneView& view() { return view_; }
    const SceneView& view() const { return view_; }

    /// @brief Move the built SceneView out.
    SceneView build() { return std::move(view_); }

private:
    SceneView view_{};
};

} // namespace fuhgl::render
