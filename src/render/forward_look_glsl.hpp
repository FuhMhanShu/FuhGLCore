#pragma once

// Fragment shaders of render::ForwardLook. Cheaper than the PBR path where it counts on small chips:
// lamps are plain diffuse light, only the sun has a highlight, and the shadow uses hardware comparison.

namespace fuhgl::render {

constexpr const char* kLookSky = R"GLSL(
uniform vec3 uSkyZenith;
uniform vec3 uSkyHorizon;
uniform vec3 uSkyToSun;
uniform vec3 uSkySun;
uniform vec4 uGrade; // exposure, contrast, saturation, 1 = on
vec3 skyBase(vec3 dir) {
    float up = max(dir.y, 0.0);
    float s = max(dot(dir, uSkyToSun), 0.0);
    float s2 = s * s, s8 = s2 * s2 * s2 * s2;
    return mix(uSkyHorizon, uSkyZenith, 1.0 - (1.0 - up) * (1.0 - up) * (1.0 - up)) + uSkySun * (0.10 * s2 + 0.28 * s8 * s8);
}
vec3 graded(vec3 c) {
    if (uGrade.w < 0.5) return c;
    c *= uGrade.x;
    float grey = dot(c, vec3(0.30, 0.59, 0.11));
    c = max(mix(vec3(grey), c, uGrade.z), 0.0);
    c = max((c - 0.42) * uGrade.y + 0.42, c * 0.35);
    return mix(c, 1.0 - 0.28 * exp(-(c - 0.72) / 0.28), step(vec3(0.72), c)); // the last quarter runs out softly
}
)GLSL";

constexpr const char* kLookFrag = R"GLSL(
in vec3 vWorldPos;
in vec3 vNormal;
in vec3 vColor;
in vec2 vUV;
uniform vec3 uAlbedo;
uniform vec3 uEmissive;
uniform int uUseTex;
uniform sampler2D uMatTex;
uniform float uMetallic;
uniform float uRoughness;
uniform float uAo;
uniform float uAlphaCutoff;
uniform vec3 uSkyTint;
uniform vec3 uGroundTint;
uniform vec4 uHaze; // per metre, start, 1 / height, base
uniform sampler2DShadow uShadowCmp;
uniform mat4 uLightVP;
uniform int uShadowEnabled; // 0, or the number of taps
uniform int uShadowLightIndex;
uniform float uShadowStrength;
uniform float uRelief; // metres, 0 = off
uniform int uReliefMaps; // 1 = normal map, 2 = height map, 3 = both
uniform float uReliefDepth;
uniform sampler2D uReliefNormal;
uniform sampler2D uReliefHeight;
)GLSL";

constexpr const char* kLookFragTail = R"GLSL(
out vec4 FragColor;
float sunVisible(vec3 N, vec3 L) {
    // Along the normal: walls that the sun grazes would shade themselves.
    vec4 lp = uLightVP * vec4(vWorldPos + N * (0.05 + 0.16 * (1.0 - max(dot(N, L), 0.0))), 1.0);
    vec3 p = lp.xyz / lp.w * 0.5 + 0.5;
    if (p.z >= 1.0) return 1.0;
    vec2 edge = abs(p.xy - 0.5) * 2.0;
    float inside = 1.0 - smoothstep(0.86, 0.98, max(edge.x, edge.y)); // the map ends without a line
    if (inside <= 0.0) return 1.0;
    float z = p.z - 0.0006, sum;
    if (uShadowEnabled > 1) {
        vec2 t = 0.9 / vec2(textureSize(uShadowCmp, 0));
        sum = 0.25 * (texture(uShadowCmp, vec3(p.xy + vec2(-t.x, -0.4 * t.y), z)) + texture(uShadowCmp, vec3(p.xy + vec2(0.4 * t.x, -t.y), z)) +
                      texture(uShadowCmp, vec3(p.xy + vec2(t.x, 0.4 * t.y), z)) + texture(uShadowCmp, vec3(p.xy + vec2(-0.4 * t.x, t.y), z)));
    } else sum = texture(uShadowCmp, vec3(p.xy, z));
    return mix(1.0, sum, inside * uShadowStrength);
}
void main() {
    vec2 uv = vUV;
    vec3 N = normalize(vNormal);
    if (uRelief > 0.0 && uReliefMaps > 0) {
        vec3 eye = uCamPos - vWorldPos;
        float shown = 1.0 - smoothstep(0.55, 1.0, length(eye) / uRelief);
        vec2 du = dFdx(vUV), dv = dFdy(vUV);
        vec3 px = dFdx(vWorldPos), py = dFdy(vWorldPos);
        if (shown > 0.0) { // the axes of the texture in the world, from how both change across the picture
            vec3 a = cross(py, N), b = cross(N, px);
            vec3 T = a * du.x + b * dv.x, B = a * du.y + b * dv.y;
            float size = max(dot(T, T), dot(B, B));
            if (size > 0.0) {
                float turn = (dot(px, a) < 0.0 ? -1.0 : 1.0) * inversesqrt(size); // which way round the picture is
                T *= turn;
                B *= turn;
                if (uReliefMaps > 1) { // one step along the view: enough for joints, nothing swims at a flat angle
                    vec3 V = normalize(eye);
                    float deep = (textureGrad(uReliefHeight, uv, du, dv).r - 1.0) * uReliefDepth * shown;
                    uv += vec2(dot(T, V), dot(B, V)) * deep / (0.45 + max(dot(N, V), 0.0));
                }
                if (uReliefMaps != 2) {
                    vec3 n = textureGrad(uReliefNormal, uv, du, dv).rgb * 2.0 - 1.0;
                    N = normalize(T * n.x * shown + B * n.y * shown + N * max(n.z, 0.1));
                }
            }
        }
    }
    vec3 albedo = uAlbedo * vColor;
    if (vColor.b < -0.5) { // worn surface: r = brightness, g = how much is left; the dark joints go first
        float h = uUseTex == 1 ? clamp(dot(texture(uMatTex, uv).rgb, vec3(0.4)), 0.0, 1.0) : 1.0;
        float need = (1.0 - vColor.g) * 1.05;
        if (h < need || vColor.g < 0.02) discard;
        float dirt = (1.0 - smoothstep(0.0, 0.22, h - need)) * smoothstep(0.0, 0.25, need);
        albedo = uAlbedo * vColor.r * mix(vec3(1.0), vec3(0.50, 0.40, 0.28), dirt);
    }
    if (uUseTex == 1) {
        vec4 texel = texture(uMatTex, uv);
        if (texel.a < uAlphaCutoff) discard;
        albedo *= texel.rgb;
    }
    if (vColor.b < -0.5 && uUseTex == 1 && (uRelief <= 0.0 || uReliefMaps == 0)) { // bump mapping without a map: the texture's brightness is its height
        float b = dot(texture(uMatTex, vUV).rgb, vec3(0.6));
        vec3 px = dFdx(vWorldPos), py = dFdy(vWorldPos), r1 = cross(py, N), r2 = cross(N, px);
        float det = dot(px, r1);
        vec3 grad = sign(det) * (dFdx(b) * r1 + dFdy(b) * r2) * 0.11;
        N = normalize(abs(det) * N - grad);
    }
    vec3 toEye = uCamPos - vWorldPos;
    float far = length(toEye);
    vec3 V = toEye / max(far, 1e-4);
    vec3 light = uAmbient * uAo * mix(uGroundTint, uSkyTint, N.y * 0.5 + 0.5);
    vec3 shine = vec3(0.0);
    for (int i = 0; i < uLightCount && i < 64; ++i) {
        if (lightDirType[i].w > 0.5 && lightDirType[i].w < 1.5) {
            vec3 L = normalize(-lightDirType[i].xyz);
            float ndotl = dot(N, L);
            if (ndotl <= 0.0) continue;
            vec3 c = lightColor[i].rgb * lightPosIntensity[i].w;
            if (uShadowEnabled > 0 && i == uShadowLightIndex) c *= sunVisible(N, L);
            light += c * (0.96 * ndotl * (1.0 - uMetallic));
            float smooth1 = 1.0 - uRoughness;
            if (smooth1 > 0.15) {
                float h = max(dot(N, normalize(L + V)), 0.0);
                shine += c * mix(vec3(0.04), albedo, uMetallic) * (ndotl * (1.0 + 24.0 * smooth1 * smooth1) * pow(h, 4.0 + 120.0 * smooth1 * smooth1));
            }
        } else {
            vec3 L;
            float atten;
            lightVector(i, vWorldPos, L, atten);
            light += lightColor[i].rgb * (atten * 0.96 * max(dot(N, L), 0.0));
        }
    }
    vec3 lit = albedo * light + shine + uEmissive;
    if (uHaze.x > 0.0) {
        float path = max(far - uHaze.y, 0.0) * exp(-max(vWorldPos.y - uHaze.w, 0.0) * uHaze.z);
        vec3 dir = -V;
        dir.y = max(dir.y, 0.0) * 0.5; // the ground fades into the horizon, not into the zenith
        lit = mix(skyBase(normalize(dir + vec3(0.0, 0.02, 0.0))), lit, exp(-uHaze.x * path));
    }
    FragColor = vec4(graded(lit), 1.0);
}
)GLSL";

constexpr const char* kSkyVert = R"GLSL(#version 330 core
uniform mat4 uFromClip;
uniform vec3 uCamPos;
out vec3 vDir;
void main() {
    vec2 pos = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2)) * 2.0 - 1.0;
    vec4 p = uFromClip * vec4(pos, 1.0, 1.0);
    vDir = p.xyz / p.w - uCamPos;
    gl_Position = vec4(pos, 1.0, 1.0); // farther than everything
}
)GLSL";

constexpr const char* kSkyFrag = R"GLSL(
in vec3 vDir;
uniform vec4 uClouds; // colour, cover
uniform float uCloudTime;
out vec4 FragColor;
float hash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}
float noise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), f.x), mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), f.x), f.y);
}
void main() {
    vec3 dir = normalize(vDir);
    vec3 sky = skyBase(dir);
    float s = dot(dir, uSkyToSun);
    float disc = smoothstep(0.99955, 0.9998, s), veil = 0.0;
    if (uClouds.w > 0.0 && dir.y > 0.01) {
        vec2 at = dir.xz / (dir.y + 0.12) * 1.7 + vec2(uCloudTime * 0.006, uCloudTime * 0.002);
        float n = 0.55 * noise(at) + 0.28 * noise(at * 2.3 + 7.1) + 0.17 * noise(at * 5.1 - 3.7);
        veil = smoothstep(0.78 - 0.62 * uClouds.w, 1.02 - 0.55 * uClouds.w, n) * smoothstep(0.01, 0.16, dir.y);
        vec3 cloud = uClouds.rgb * (0.80 + 0.30 * smoothstep(0.35, 0.85, n)) + uSkySun * (0.18 * max(s, 0.0));
        sky = mix(sky, cloud, 0.9 * veil);
    }
    FragColor = vec4(graded(sky + uSkySun * (3.0 * disc * (1.0 - veil))), 1.0);
}
)GLSL";

} // namespace fuhgl::render
