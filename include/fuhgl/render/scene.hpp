#pragma once

/// @file scene.hpp
/// @brief Plain data types for the render pipelines: lights, draw items, scene view.
/// Deliberately NOT a scene graph — just a flat list the pipeline iterates.

#include "../cam.hpp"
#include "../gl/types.hpp"
#include "../math.hpp"
#include "light.hpp"

#include <vector>

namespace fuhgl::render {

class Mesh;
class Material;
class ShadowMap;
class CascadeShadowMap;
class Environment;
class LodMesh;

/// @brief One drawable object: mesh + material + model matrix.
struct DrawItem {
    const Mesh* mesh = nullptr;
    const Material* material = nullptr; ///< nullptr = pipeline default material
    math::Mat4 model{};                  ///< identity by default
    const LodMesh* lod = nullptr;        ///< F41: when set, the pipelines pick the level by camera distance
};

struct ForwardLook;

/// @brief Everything a pipeline needs for one frame.
struct SceneView {
    const Camera* camera = nullptr;
    int width = 0;              ///< viewport size in pixels
    int height = 0;
    float aspect = 1.f;         ///< width / height
    math::Vec3 clearColor{0.05f, 0.05f, 0.08f};
    math::Vec3 ambient{0.06f, 0.06f, 0.07f};
    std::vector<DrawItem> items;
    std::vector<Light> lights;
    // --- shadows (F15): optional depth map of one "main" light --------------------
    const ShadowMap* shadowMap = nullptr; ///< depth texture rendered from lightVP
    math::Mat4 lightVP{};                  ///< light view-projection matching shadowMap
    int shadowLightIndex = 0;              ///< index into lights[] the shadow map belongs to
    float shadowStrength = 1.f;            ///< 0 = shadows off, 1 = full darkening
    // --- cascaded shadow maps (F30): optional depth texture array, one layer per cascade ---
    const CascadeShadowMap* cascades = nullptr; ///< when set, takes precedence over shadowMap
    // --- F46: advanced shadow sampling via the shadow kit (render/shadow_kit.hpp) ------------
    int shadowFilterMode = 0;             ///< 0 = legacy 3x3 PCF, 1 = poisson PCF, 2 = PCSS, 3 = VSM
    gl::GLuint shadowMomentsTex = 0;      ///< 2D VSM moments (RGBA32F) matching shadowMap, 0 = none
    gl::GLuint shadowMomentsArrayTex = 0; ///< array VSM moments matching cascades, 0 = none
    float shadowLightSize = 1.f;          ///< PCSS: world-space light size (penumbra)
    float shadowWorldWidth = 20.f;        ///< PCSS: world width covered by one map layer
    float shadowMinVariance = 5e-4f;      ///< VSM: min-variance clamp against light bleeding
    float shadowCascadeBlend = 0.f;       ///< CSM cross-fade fraction of a cascade span (0 = hard switch)
    int pointShadows = 0;                 ///< 1 = also sample the cube map for pointShadowLightIndex
    int pointShadowLightIndex = -1;       ///< index into lights[] casting via shadowCubeTex
    gl::GLuint shadowCubeTex = 0;         ///< point-light cube depth map, 0 = none
    gl::GLuint shadowCubeMomentsTex = 0;  ///< point-light cube VSM moments, 0 = none
    math::Vec3 pointLightPos{0.f};        ///< position of the cube-shadow light
    float pointShadowFar = 100.f;         ///< cube far plane (depth normalization in the shader)
    float pointShadowStrength = 1.f;
    int contactShadows = 0;               ///< screen-space contact shadows on the shadow light
    float contactShadowStrength = 1.f;
    float contactShadowMaxDist = 3.f;     ///< raymarch length in world units
    float contactShadowThickness = 0.2f;  ///< depth thickness treated as occluder
    int contactShadowSteps = 16;
    gl::GLuint sceneDepthTex = 0;         ///< sampleable G-buffer depth for contact shadows, 0 = off
    /// Sky, haze, colours and light from above in the forward pass (forward_look.hpp); null = plain. With a
    /// look, `env` and `cascades` are ignored and shadowMap is read with hardware comparison.
    const ForwardLook* look = nullptr;
    // --- distance fog (F16) ----------------------------------------------------------
    math::Vec3 fogColor{0.05f, 0.05f, 0.08f};
    float fogDensity = 0.f;                ///< 0 = off; visibility = exp(-density * distance)
    // --- sky sun disk / god-ray source (F17, deferred lighting pass) -------------------
    math::Vec3 sunDirection{0.f, 1.f, 0.f}; ///< direction TO the sun (from the first directional light)
    math::Vec3 sunColor{0.f, 0.f, 0.f};     ///< 0 = no sun disk (HDR brightness for bloom/rays)
    float sunCos = 0.99995f;                ///< cos of the sun's angular radius
    // --- IBL (F29): optional environment for image-based ambient lighting -----------
    const Environment* env = nullptr;       ///< nullptr = flat uAmbient term only
    // --- TAA (F32): subpixel jitter in NDC units, applied by the pipelines -----------
    math::Vec2 jitter{0.f, 0.f};            ///< 0 = off (no jitter)
    // --- LOD (F41) ---------------------------------------------------------------------
    bool lodEnabled = true;                 ///< false = always LOD level 0 (set by the renderers)
    mutable int lastLodLevel = -1;          ///< level chosen for the last item with a LodMesh (introspection/tests)
};

/// @brief Vertex attribute layout for Mesh::setData.
struct VertexAttrib {
    gl::GLuint index;
    gl::GLint size;
    gl::GLenum type;
    bool normalized;
    gl::GLsizei stride;
    gl::GLintptr offset;
};

} // namespace fuhgl::render
