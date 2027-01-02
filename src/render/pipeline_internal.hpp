#pragma once

// Internal helpers shared by the built-in pipelines (forward + deferred).

#include "fuhgl/render/material.hpp"
#include "fuhgl/render/scene.hpp"
#include "fuhgl/gl/loader.hpp"
#include "fuhgl/gl/state.hpp"

namespace fuhgl::render::detail {

/// @brief W2: releases GL_TEXTURE_2D on units 0..15 before a pass draws into a framebuffer.
/// Earlier passes (or the caller) can leave the pass's own target texture bound; the default
/// shaders keep samplers on some of those units even when an item has no texture. WebGL rejects
/// every draw while a bound texture is also attached to the target ("feedback loop"), desktop
/// GL only misbehaves when it is actually sampled.
inline void releaseTextureUnits2D() {
    for (int unit = 0; unit < 16; ++unit) {
        gl::activeTexture(gl::GL_TEXTURE0 + static_cast<gl::GLenum>(unit));
        gl::functions().glBindTexture(gl::GL_TEXTURE_2D, 0);
    }
    gl::activeTexture(gl::GL_TEXTURE0);
}

/// @brief Binds the material for a draw item and sets the per-item uniforms
/// (uModel/uViewProj + material fields). Preset materials (builtinShader = true)
/// drive the pipeline's default program via uAlbedo/uEmissive/uUseTex/uMatTex
/// (albedo texture on kTextureUnitAlbedo); custom materials get their own program bound.
/// `reliefMaps` false: the forward pass has no use for normal and height maps, and their units hold its shadow map.
inline void bindItem(const Material& defaultMat, const DrawItem& item, const Mesh* mesh,
                     const math::Mat4& model, const math::Mat4& viewProj, bool reliefMaps = true) {
    const Material* preset = (item.material && item.material->builtinShader) ? item.material : nullptr;
    const Material& mat = preset ? defaultMat : (item.material ? *item.material : defaultMat);
    mat.bind();
    Program& prog = const_cast<Program&>(mat.program());
    prog.setUniform("uModel", model);
    prog.setUniform("uViewProj", viewProj);
    prog.setUniform("uInstanced", (mesh && mesh->instanceCount() > 0) ? 1 : 0); // F24 (mesh = LOD-resolved, F41)
    if (preset) {
        prog.setUniform("uAlbedo", preset->albedo);
        prog.setUniform("uEmissive", preset->emissive);
        prog.setUniform("uUseTex", preset->albedoTexture ? 1 : 0);
        if (preset->albedoTexture) {
            gl::activeTexture(gl::GL_TEXTURE0 + kTextureUnitAlbedo);
            gl::functions().glBindTexture(static_cast<gl::GLenum>(preset->albedoTexture->target()),
                                          preset->albedoTexture->id());
            prog.setUniform("uMatTex", kTextureUnitAlbedo);
        }
        // bump / parallax maps (used by the deferred G-buffer pass; harmless elsewhere)
        if (reliefMaps) {
            prog.setUniform("uUseNormalMap", preset->normalMap ? 1 : 0);
            prog.setUniform("uUseHeightMap", preset->heightMap ? 1 : 0);
            if (preset->normalMap) {
                gl::activeTexture(gl::GL_TEXTURE0 + kTextureUnitNormalMap);
                gl::functions().glBindTexture(static_cast<gl::GLenum>(preset->normalMap->target()),
                                              preset->normalMap->id());
                prog.setUniform("uNormalTex", kTextureUnitNormalMap);
            }
            if (preset->heightMap) {
                gl::activeTexture(gl::GL_TEXTURE0 + kTextureUnitHeightMap);
                gl::functions().glBindTexture(static_cast<gl::GLenum>(preset->heightMap->target()),
                                              preset->heightMap->id());
                prog.setUniform("uHeightTex", kTextureUnitHeightMap);
            }
            prog.setUniform("uParallaxScale", preset->parallaxScale);
            prog.setUniform("uParallaxLayers", preset->parallaxLayers);
            prog.setUniform("uUseSurfaceMap", preset->surfaceMap ? 1 : 0);
            prog.setUniform("uUseEmissiveMap", preset->emissiveMap ? 1 : 0);
            if (preset->surfaceMap) {
                gl::activeTexture(gl::GL_TEXTURE0 + kTextureUnitSurfaceMap);
                gl::functions().glBindTexture(static_cast<gl::GLenum>(preset->surfaceMap->target()), preset->surfaceMap->id());
                prog.setUniform("uSurfaceTex", kTextureUnitSurfaceMap);
            }
            if (preset->emissiveMap) {
                gl::activeTexture(gl::GL_TEXTURE0 + kTextureUnitEmissiveMap);
                gl::functions().glBindTexture(static_cast<gl::GLenum>(preset->emissiveMap->target()), preset->emissiveMap->id());
                prog.setUniform("uEmissiveTex", kTextureUnitEmissiveMap);
            }
        }
        // PBR (F28): metallic/roughness/ao — stored in the deferred G-buffer, uniforms in forward
        prog.setUniform("uMetallic", preset->metallic);
        prog.setUniform("uRoughness", preset->roughness);
        prog.setUniform("uAo", preset->ao);
        prog.setUniform("uAlphaCutoff", preset->alphaCutoff);
    } else {
        prog.setUniform("uAlbedo", math::Vec3{1.f, 1.f, 1.f});
        prog.setUniform("uEmissive", math::Vec3{0.f, 0.f, 0.f});
        prog.setUniform("uUseTex", 0);
        prog.setUniform("uMetallic", 0.f);
        prog.setUniform("uRoughness", 0.5f);
        prog.setUniform("uAo", 1.f);
        prog.setUniform("uAlphaCutoff", 0.f);
        if (reliefMaps) {
            prog.setUniform("uUseSurfaceMap", 0);
            prog.setUniform("uUseEmissiveMap", 0);
        }
    }
}

} // namespace fuhgl::render::detail
