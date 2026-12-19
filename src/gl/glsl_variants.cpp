#include "fuhgl/gl/glsl_variants.hpp"

#include <cctype>
#include <cstdlib>
#include <cstring>

namespace fuhgl::gl {

namespace {

constexpr std::string_view kVersion330 = "#version 330 core";

std::string_view trim(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    return s;
}

bool isIdentChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

// Name declared by the rest of a line like "in vec3 aPos;" / "out vec4 oColor;" / "in mat4 aModel;".
// Sets `dir` to "in"/"out" (first token) and returns the identifier before ';' (array suffix removed).
std::string declaredName(std::string_view decl, std::string_view& dir) {
    decl = trim(decl);
    const auto semi = decl.find(';');
    if (semi == std::string_view::npos) return {};
    decl = trim(decl.substr(0, semi));
    const auto sp = decl.find_first_of(" \t");
    dir = sp == std::string_view::npos ? decl : decl.substr(0, sp);
    if (dir != "in" && dir != "out") return {};
    const auto br = decl.find('[');
    if (br != std::string_view::npos) decl = trim(decl.substr(0, br));
    std::size_t end = decl.size(), begin = end;
    while (begin > 0 && isIdentChar(decl[begin - 1])) --begin;
    return std::string(decl.substr(begin, end - begin));
}

// Strips `location = N` from a layout(...) line. Returns the rewritten line and the location (-1: none).
std::string stripLocation(std::string_view line, long& location) {
    location = -1;
    const auto pos = line.find("layout");
    if (pos == std::string_view::npos) return std::string(line);
    std::size_t open = pos + 6;
    while (open < line.size() && std::isspace(static_cast<unsigned char>(line[open]))) ++open;
    if (open >= line.size() || line[open] != '(') return std::string(line);
    const auto close = line.find(')', open);
    if (close == std::string_view::npos) return std::string(line);

    std::string kept;
    std::string_view inside = line.substr(open + 1, close - open - 1);
    while (!inside.empty()) {
        const auto comma = inside.find(',');
        std::string_view item = trim(inside.substr(0, comma));
        inside = comma == std::string_view::npos ? std::string_view{} : inside.substr(comma + 1);
        if (item.empty()) continue;
        if (item.rfind("location", 0) == 0) {
            const auto eq = item.find('=');
            if (eq != std::string_view::npos) location = std::strtol(std::string(trim(item.substr(eq + 1))).c_str(), nullptr, 10);
            continue;
        }
        if (!kept.empty()) kept += ", ";
        kept += std::string(item);
    }
    if (location < 0) return std::string(line); // not a location qualifier: leave the line alone
    std::string out(line.substr(0, pos));
    std::string_view rest = line.substr(close + 1);
    if (!kept.empty()) out += "layout(" + kept + ")";
    else
        while (!rest.empty() && (rest.front() == ' ' || rest.front() == '\t')) rest.remove_prefix(1);
    out += rest;
    return out;
}

} // namespace

GlslVariant makeGlslVariant(std::string_view source, GlslTarget target) {
    GlslVariant v;
    // locate the #version line (first non-blank line); only `330 core` sources are converted
    std::size_t lineStart = 0;
    while (lineStart < source.size() && std::isspace(static_cast<unsigned char>(source[lineStart]))) ++lineStart;
    const std::size_t lineEnd = source.find('\n', lineStart);
    const std::string_view versionLine =
        trim(source.substr(lineStart, lineEnd == std::string_view::npos ? std::string_view::npos : lineEnd - lineStart));
    if (target == GlslTarget::Glsl330 || versionLine != kVersion330) {
        v.source = std::string(source);
        return v;
    }
    const std::string_view head = source.substr(0, lineStart);
    const std::string_view body = lineEnd == std::string_view::npos ? std::string_view{} : source.substr(lineEnd);

    if (target == GlslTarget::Glsl310Es || target == GlslTarget::Glsl300Es) {
        // ES: layout(location) is legal, only the version and default precisions change. The precision
        // block is glued to the next source line so line numbers of compile errors stay the same.
        // GLSL ES 3.00 (WebGL 2) knows the same sampler types, so both targets share the block.
        static constexpr const char* kPrecision =
            "precision highp float; precision highp int; precision highp sampler2D; precision highp sampler3D; "
            "precision highp samplerCube; precision highp sampler2DArray; precision highp sampler2DShadow; "
            "precision highp samplerCubeShadow; precision highp sampler2DArrayShadow; ";
        v.source = std::string(head) + (target == GlslTarget::Glsl300Es ? "#version 300 es\n" : "#version 310 es\n");
        std::string_view rest = body.empty() ? body : body.substr(1); // drop the '\n' after the version line
        const std::string_view nextLine = trim(rest.substr(0, rest.find('\n')));
        v.source += kPrecision;
        if (!nextLine.empty() && nextLine.front() == '#') v.source += '\n'; // a directive must start its own line
        v.source += std::string(rest);
        return v;
    }

    // Glsl140: version line + drop layout(location = N) from vertex inputs / fragment outputs.
    const bool vertexStage = source.find("gl_Position") != std::string_view::npos;
    v.source = std::string(head) + "#version 140";
    std::size_t pos = lineEnd;
    while (pos != std::string_view::npos && pos < source.size()) {
        const std::size_t next = source.find('\n', pos + 1);
        const std::string_view line = source.substr(pos + 1, next == std::string_view::npos ? std::string_view::npos : next - pos - 1);
        long loc = -1;
        std::string out = stripLocation(line, loc);
        if (loc >= 0) {
            std::string_view dir;
            const auto layoutAt = line.find("layout");
            const auto close = line.find(')', layoutAt);
            const std::string name = declaredName(line.substr(close + 1), dir);
            if (!name.empty()) {
                if (dir == "in" && vertexStage) v.attributes.push_back({name, static_cast<unsigned>(loc)});
                else if (dir == "out" && !vertexStage) v.fragOutputs.push_back({name, static_cast<unsigned>(loc)});
            }
        }
        v.source += '\n';
        v.source += out;
        pos = next;
    }
    return v;
}

GlslTarget glslTargetFor(Version v) { return v.atLeast(3, 3) ? GlslTarget::Glsl330 : GlslTarget::Glsl140; }

GlslTarget glslTargetFor(Api a) {
    if (a.family == ApiFamily::DesktopGL) return glslTargetFor(a.version);
    return a.version.atLeast(3, 1) ? GlslTarget::Glsl310Es : GlslTarget::Glsl300Es; // GLES 3.0 and WebGL 2
}

namespace {
bool g_overrideInit = false;
std::optional<GlslTarget> g_override;

void initOverrideFromEnv() {
    if (g_overrideInit) return;
    g_overrideInit = true;
    const char* e = std::getenv("FUHGL_GLSL_TARGET");
    if (!e) return;
    if (std::strcmp(e, "330") == 0) g_override = GlslTarget::Glsl330;
    else if (std::strcmp(e, "140") == 0) g_override = GlslTarget::Glsl140;
    else if (std::strcmp(e, "310es") == 0) g_override = GlslTarget::Glsl310Es;
    else if (std::strcmp(e, "300es") == 0) g_override = GlslTarget::Glsl300Es;
}
} // namespace

void setGlslTargetOverride(std::optional<GlslTarget> target) {
    g_overrideInit = true; // an explicit call wins over the environment
    g_override = target;
}

GlslTarget activeGlslTarget() {
    initOverrideFromEnv();
    if (g_override) return *g_override;
    return glslTargetFor(api());
}

const char* glslTargetName(GlslTarget t) {
    switch (t) {
        case GlslTarget::Glsl330: return "330";
        case GlslTarget::Glsl140: return "140";
        case GlslTarget::Glsl310Es: return "310es";
        case GlslTarget::Glsl300Es: return "300es";
    }
    return "330";
}

} // namespace fuhgl::gl
