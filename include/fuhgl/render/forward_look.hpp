#pragma once

/// @file forward_look.hpp
/// @brief ForwardLook: a richer picture for the forward renderer that small graphics chips can afford.
/// Everything happens while a surface is drawn: no extra passes over the picture, no HDR targets.

#include "../math/vec.hpp"

namespace fuhgl::render {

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
};

} // namespace fuhgl::render
