#pragma once

/// @file glsl_variants.hpp
/// @brief PI-3/W2: derives GLSL 1.40 (desktop GL 3.1), 3.00 es (WebGL 2 / GLES 3.0) and 3.10 es variants from the embedded
/// `#version 330 core` shader sources, so one source serves GL 3.3+ and the Raspberry Pi 4.
///
/// Supported GLSL subset of the embedded shaders (what the variants guarantee):
///  - `in` / `out` / `uniform` / `layout(std140) uniform` blocks, `texture()`, `texelFetch()`,
///    `sampler2D/3D/Cube/2DArray` and the matching `*Shadow` samplers, `flat`/`smooth`.
///  - `layout(location = N)` ONLY on vertex inputs and fragment outputs (declared on one line with
///    the variable). 1.40 has no such qualifier: the variant drops it and reports the bindings,
///    which Program::link() applies with glBindAttribLocation / glBindFragDataLocation.
///  - No `binding =`, `layout(location)` on varyings, `#extension`, `textureGather`, bit packing,
///    `fma`, `findMSB`, images, SSBOs, compute (compute shaders are `#version 430` and are never
///    touched; they need GL >= 4.3 / ES 3.1).
/// Sources that do not start with `#version 330 core` (e.g. 430) pass through unchanged.

#include "loader.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace fuhgl::gl {

/// @brief Dialect a shader source is converted to before it is handed to the GL.
enum class GlslTarget {
    Glsl330,   ///< `#version 330 core` — the embedded sources verbatim (bit-identical)
    Glsl140,   ///< `#version 140` — desktop GL 3.1 (Mesa V3D on the Pi 4)
    Glsl310Es, ///< `#version 310 es` — OpenGL ES 3.1 (prepared for the PI-7 GLES path)
    Glsl300Es, ///< `#version 300 es` — WebGL 2 / OpenGL ES 3.0 (W2 browser path)
};

/// @brief A name bound to a location that Program::link() must set before linking.
struct LocationBinding {
    std::string name;
    unsigned location = 0;
};

/// @brief Result of makeGlslVariant().
struct GlslVariant {
    std::string source;                      ///< GLSL text for the target
    std::vector<LocationBinding> attributes; ///< vertex inputs (only filled for Glsl140)
    std::vector<LocationBinding> fragOutputs;///< fragment outputs (only filled for Glsl140)
};

/// @brief Converts a `#version 330 core` source for @p target. Glsl330 returns the input unchanged;
/// a source with another `#version` line is returned unchanged for every target. Pure function.
GlslVariant makeGlslVariant(std::string_view source330, GlslTarget target);

/// @brief Target for a desktop context version: >= 3.3 -> Glsl330, otherwise Glsl140.
GlslTarget glslTargetFor(Version contextVersion);

/// @brief Target for an API family: desktop as above; GLES >= 3.1 -> Glsl310Es;
/// GLES 3.0 and WebGL 2 -> Glsl300Es.
GlslTarget glslTargetFor(Api contextApi);

/// @brief Forces a target (for tests / CI), or restores the automatic choice with std::nullopt.
/// The environment variable FUHGL_GLSL_TARGET (330 | 140 | 310es | 300es) sets the initial override.
void setGlslTargetOverride(std::optional<GlslTarget> target);

/// @brief Target used by Shader::compile(): the override if set, otherwise glslTargetFor(api()).
GlslTarget activeGlslTarget();

/// @brief "330", "140", "310es" or "300es".
const char* glslTargetName(GlslTarget target);

} // namespace fuhgl::gl
