#pragma once

/// @file forward_look.hpp
/// @brief ForwardLook: a richer picture for the forward renderer that small graphics chips can afford.
/// Everything happens while a surface is drawn: no extra passes over the picture, no HDR targets.

#include "../math/vec.hpp"

#include <cstddef>

namespace fuhgl::render {

struct MeshData;

/// @brief Look of an outdoor scene in the forward pass. All colours are display values like those of the
/// materials. Every part can be left out on its own; without any of them give the renderer no look at all.
struct ForwardLook {
    // --- light from the sky and from the ground, both times the ambient light of the scene ---
    math::Vec3 skyTint{1.f, 1.f, 1.f};    ///< on surfaces that face up
    math::Vec3 groundTint{1.f, 1.f, 1.f}; ///< on surfaces that face down
    // --- sky, drawn behind everything; the haze takes its colour ---
    bool sky = false;
    math::Vec3 zenith{0.28f, 0.47f, 0.78f};
    math::Vec3 horizon{0.74f, 0.82f, 0.90f};
    math::Vec3 toSun{0.f, 1.f, 0.f};      ///< normalized direction towards the sun or moon
    math::Vec3 sunColor{1.f, 0.9f, 0.7f}; ///< its disc and the glow around it
    float clouds = 0.f;                   ///< cover, 0 = clear .. 1
    math::Vec3 cloudColor{1.f, 1.f, 1.f};
    float seconds = 0.f;                  ///< moves the clouds
    // --- haze ---
    float haze = 0.f;                     ///< per metre, 0 = off; 0.002 hides a third at 200 m
    float hazeStart = 0.f;                ///< metres from the eye that stay clear
    float hazeTop = 60.f;                 ///< metres above hazeBase where a third of it is left
    float hazeBase = 0.f;                 ///< world height it lies on
    // --- colours of the finished pixel ---
    bool grade = false;                   ///< off = the next three are ignored
    float exposure = 1.f, contrast = 1.f, saturation = 1.f; ///< bright values run out softly instead of clipping
    // --- shadows ---
    int shadowTaps = 4;                   ///< 4 = soft edge, 1 = cheapest; each is filtered by the hardware
    // --- normal and height maps of the materials ---
    float relief = 0.f;                   ///< metres from the eye up to which they show, fading out; 0 = not at all, as before
    // --- wind: moves what tagSway() marked, see there ---
    float windX = 1.f, windZ = 0.f;       ///< direction it blows toward, normalized
    float wind = 0.f;                     ///< 0 = still, 0.4 = breeze, 1 = strong, 1.6 = storm
    static constexpr int maxPushes = 8;
    math::Vec4 pushes[maxPushes]{};       ///< figures that bend what they walk through: position (feet), radius
    int pushCount = 0;
};

/// @brief Marks the vertices `first`.. of `mesh` as a plant that stands at height `base` of the mesh: a ForwardLook with
/// wind bends it, more the higher a vertex is. `bend`: tree about 0.15, bush 0.5, grass 1.5; from 0.3 on figures push it
/// aside. The mark sits in the texture coordinates, so meshes can be merged and moved afterwards, but not textured.
void tagSway(MeshData& mesh, float bend, float base = 0.f, std::size_t first = 0);

} // namespace fuhgl::render
