#include "fuhgl/render/forward_pipeline.hpp"
#include "fuhgl/render/lod.hpp"
#include "fuhgl/render/shadow.hpp"
#include "fuhgl/render/environment.hpp"
#include "fuhgl/render/forward_look.hpp"
#include "forward_look_glsl.hpp"
#include "lighting_glsl.hpp"
#include "pipeline_internal.hpp"

#include "fuhgl/gl/state.hpp"

namespace fuhgl::render {
namespace {

constexpr const char* kForwardVert = R"GLSL(#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec3 aColor;
layout(location = 3) in vec2 aUV;
layout(location = 4) in mat4 aInstanceModel; // F24 instancing (unused when uInstanced == 0)
uniform mat4 uModel;
uniform mat4 uViewProj;
uniform int uInstanced;
out vec3 vWorldPos;
out vec3 vNormal;
out vec3 vColor;
out vec2 vUV;
void main() {
    mat4 model = (uInstanced == 1) ? (uModel * aInstanceModel) : uModel;
    vec4 wp = model * vec4(aPos, 1.0);
    vWorldPos = wp.xyz;
    vNormal = mat3(model) * aNormal;
    vColor = aColor;
    vUV = aUV;
    gl_Position = uViewProj * wp;
}
)GLSL";

constexpr const char* kForwardFrag = R"GLSL(#version 330 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec3 vColor;
in vec2 vUV;
uniform vec3 uAlbedo;
uniform vec3 uEmissive;
uniform int uUseTex;
uniform sampler2D uMatTex;
uniform vec3 uFogColor;
uniform float uFogDensity;
uniform float uMetallic;   // F28 PBR (per-item uniforms, set from the preset material)
uniform float uRoughness;
uniform float uAo;
)GLSL";

constexpr const char* kForwardFragTail = R"GLSL(
out vec4 FragColor;
void main() {
    vec3 albedo = uAlbedo * vColor;
    if (uUseTex == 1) albedo *= texture(uMatTex, vUV).rgb;
    vec3 N = normalize(vNormal);
    vec3 V = normalize(uCamPos - vWorldPos);
    vec3 lit = shade(albedo, uMetallic, uRoughness, uAo, N, vWorldPos, V) + uEmissive;
    if (uFogDensity > 0.0) {
        float d = length(vWorldPos - uCamPos);
        lit = mix(lit, uFogColor, 1.0 - exp(-uFogDensity * d));
    }
    FragColor = vec4(lit, 1.0);
}
)GLSL";

} // namespace

ForwardPipeline::ForwardPipeline() = default;
ForwardPipeline::~ForwardPipeline() = default;
ForwardPipeline::ForwardPipeline(ForwardPipeline&&) noexcept = default;
ForwardPipeline& ForwardPipeline::operator=(ForwardPipeline&&) noexcept = default;

bool ForwardPipeline::create(int width, int height) {
    (void)width;  // forward pipeline renders into the bound FB / setTarget() FBO;
    (void)height; // size only matters for pipelines with owned targets (deferred)

    if (!defaultMaterial_.create()) return false;
    Shader vs(Shader::Type::Vertex), fs(Shader::Type::Fragment);
    if (!vs.compile(kForwardVert)) return false;
    const std::string fragSrc = std::string(kForwardFrag) + kLightingUniforms + kShadowUniforms + kShadowFunc +
                                kEnvUniforms + kPbrFuncs + kLightVector + kLightingLoop + kForwardFragTail;
    if (!fs.compile(fragSrc.c_str())) return false;
    defaultMaterial_.program().attach(vs);
    defaultMaterial_.program().attach(fs);
    if (!defaultMaterial_.program().link()) return false;
    defaultMaterial_.program().bindUniformBlock("LightBlock", 0);
    if (!lightsUbo_.create()) return false;
    lightsUbo_.bindBase(0);
    // 1x1 dummy depth texture: keeps the uShadowMap sampler bound even when shadows are off
    dummyShadowTex_.bind();
    dummyShadowTex_.texStorage2D(1, gl::GL_DEPTH_COMPONENT24, 1, 1);
    dummyShadowTex_.setParameteri(gl::GL_TEXTURE_MIN_FILTER, gl::GL_NEAREST);
    dummyShadowTex_.setParameteri(gl::GL_TEXTURE_MAG_FILTER, gl::GL_NEAREST);
    dummyShadowTex_.setParameteri(gl::GL_TEXTURE_WRAP_S, gl::GL_CLAMP_TO_EDGE);
    dummyShadowTex_.setParameteri(gl::GL_TEXTURE_WRAP_T, gl::GL_CLAMP_TO_EDGE);
    // F30: 1x1x1 depth array so the sampler2DArray stays valid when CSM is off
    dummyShadowArrayTex_.bind();
    dummyShadowArrayTex_.texStorage3D(1, gl::GL_DEPTH_COMPONENT24, 1, 1, 1);
    dummyShadowArrayTex_.setParameteri(gl::GL_TEXTURE_MIN_FILTER, gl::GL_NEAREST);
    dummyShadowArrayTex_.setParameteri(gl::GL_TEXTURE_MAG_FILTER, gl::GL_NEAREST);
    dummyShadowArrayTex_.setParameteri(gl::GL_TEXTURE_WRAP_S, gl::GL_CLAMP_TO_EDGE);
    dummyShadowArrayTex_.setParameteri(gl::GL_TEXTURE_WRAP_T, gl::GL_CLAMP_TO_EDGE);
    return true;
}

bool ForwardPipeline::createLook() {
    if (lookTried_) return lookReady_;
    lookTried_ = true;
    const auto build = [](Material& material, const char* vertex, const std::string& fragment) {
        Shader vs(Shader::Type::Vertex), fs(Shader::Type::Fragment);
        if (!material.create() || !vs.compile(vertex) || !fs.compile(fragment.c_str())) return false;
        material.program().attach(vs);
        material.program().attach(fs);
        return material.program().link();
    };
    const std::string head = "#version 330 core\n";
    if (!build(lookMaterial_, kForwardVert, head + kLookFrag + kLightingUniforms + kLookSky + kLightVector + kLookFragTail) ||
        !build(skyMaterial_, kSkyVert, head + kLookSky + kSkyFrag) || !skyVao_.create()) return false;
    lookMaterial_.program().bindUniformBlock("LightBlock", 0);
    lookReady_ = true;
    return true;
}

namespace {
void setSkyUniforms(Program& prog, const ForwardLook& look) {
    prog.setUniform("uSkyZenith", look.zenith);
    prog.setUniform("uSkyHorizon", look.horizon);
    prog.setUniform("uSkyToSun", look.toSun);
    prog.setUniform("uSkySun", look.sunColor);
    prog.setUniform("uGrade", math::Vec4{look.exposure, look.contrast, look.saturation, look.grade ? 1.f : 0.f});
}
} // namespace

void ForwardPipeline::setLookUniforms(Program& prog, const SceneView& scene, int lights) const {
    const ForwardLook& look = *scene.look;
    setSkyUniforms(prog, look);
    prog.setUniform("uCamPos", scene.camera->eye());
    prog.setUniform("uAmbient", scene.ambient);
    prog.setUniform("uLightCount", lights);
    prog.setUniform("uSkyTint", look.skyTint);
    prog.setUniform("uGroundTint", look.groundTint);
    prog.setUniform("uHaze", math::Vec4{look.haze, look.hazeStart, 1.f / (look.hazeTop > 1.f ? look.hazeTop : 1.f), look.hazeBase});
    prog.setUniform("uShadowCmp", kTextureUnitShadowMap);
    prog.setUniform("uLightVP", scene.lightVP);
    prog.setUniform("uShadowEnabled", scene.shadowMap ? (look.shadowTaps > 1 ? 4 : 1) : 0);
    prog.setUniform("uShadowLightIndex", scene.shadowLightIndex);
    prog.setUniform("uShadowStrength", scene.shadowStrength);
}

void ForwardPipeline::drawSky(const SceneView& scene, const math::Mat4& viewProj) {
    const ForwardLook& look = *scene.look;
    skyMaterial_.bind();
    Program& prog = skyMaterial_.program();
    setSkyUniforms(prog, look);
    prog.setUniform("uFromClip", viewProj.inverse());
    prog.setUniform("uCamPos", scene.camera->eye());
    prog.setUniform("uClouds", math::Vec4{look.cloudColor.x, look.cloudColor.y, look.cloudColor.z, look.clouds});
    prog.setUniform("uCloudTime", look.seconds);
    // Last of all: only the pixels nobody else has drawn cost something.
    gl::depthFunc(gl::CompareFunc::LessEqual);
    gl::depthMask(false);
    skyVao_.bind();
    gl::drawArrays(gl::Primitive::Triangles, 0, 3);
    gl::depthMask(true);
    gl::depthFunc(gl::CompareFunc::Less);
}

void ForwardPipeline::blitToScreen() {
    if (!target_ || !target_->id()) return;
    gl::GLint vp[4] = {0, 0, 0, 0};
    gl::functions().glGetIntegerv(gl::GL_VIEWPORT, vp);
    Framebuffer::blitToDefault(*target_, vp[2] > 0 ? vp[2] : target_->width(),
                               vp[3] > 0 ? vp[3] : target_->height());
}

void ForwardPipeline::render(const SceneView& scene) {
    if (!scene.camera) return;

    // The pipeline owns the GL state it needs: depth test + CCW back-face culling.
    gl::enable(gl::Cap::DepthTest);
    gl::depthFunc(gl::CompareFunc::Less);
    gl::depthMask(true);
    gl::enable(gl::Cap::CullFace);
    gl::cullFace(gl::Face::Back);
    gl::frontFace(true);

    // upload lights
    LightBlock block{};
    const int n = packLightBlock(scene.lights, block);
    lightsUbo_.upload(block);
    lightsUbo_.bindBase(0);

    if (target_ && target_->id()) {
        target_->bind(Framebuffer::Target::Draw);
        detail::releaseTextureUnits2D(); // W2: the target's own texture may still be bound (feedback loop)
    }
    gl::viewport(0, 0, scene.width, scene.height);
    gl::clearColor(scene.clearColor.x, scene.clearColor.y, scene.clearColor.z, 1.f);
    gl::clear(gl::ClearBit::Color | gl::ClearBit::Depth);

    const math::Mat4 viewProj = math::jitterViewProj(scene.camera->viewProj(scene.aspect), scene.jitter); // F32
    // shadow map on kTextureUnitShadowMap (dummy 1x1 so the sampler stays bound);
    // F30: a CascadeShadowMap binds a GL_TEXTURE_2D_ARRAY on the same unit instead
    const bool csm = scene.cascades && scene.cascades->cascadeCount() > 0;
    // unit kTextureUnitShadowMap: 2D depth map (or dummy); unit kTextureUnitShadowMapArray:
    // CSM depth array (or dummy array) — both sampler types must have a matching texture bound
    gl::activeTexture(gl::GL_TEXTURE0 + kTextureUnitShadowMap);
    gl::functions().glBindTexture(gl::GL_TEXTURE_2D,
                                  scene.shadowMap ? scene.shadowMap->textureId() : dummyShadowTex_.id());
    gl::activeTexture(gl::GL_TEXTURE0 + kTextureUnitShadowMapArray);
    gl::functions().glBindTexture(gl::GL_TEXTURE_2D_ARRAY,
                                  csm ? scene.cascades->textureId() : dummyShadowArrayTex_.id());
    const bool withLook = scene.look && createLook();
    // The shadow map is read either as plain depth or, with a look, through the comparison of the hardware.
    gl::activeTexture(gl::GL_TEXTURE0 + kTextureUnitShadowMap);
    gl::functions().glTexParameteri(gl::GL_TEXTURE_2D, gl::GL_TEXTURE_COMPARE_FUNC, gl::GL_LEQUAL);
    gl::functions().glTexParameteri(gl::GL_TEXTURE_2D, gl::GL_TEXTURE_COMPARE_MODE, withLook ? gl::GL_COMPARE_REF_TO_TEXTURE : gl::GL_NONE);
    auto setShadowUniforms = [&](Program& prog) {
        prog.setUniform("uView", scene.camera->view());
        prog.setUniform(prog.uniformLocation("uShadowMapArray"), kTextureUnitShadowMapArray);
        if (csm) {
            prog.setUniform(prog.uniformLocation("uShadowMode"), 1);
            prog.setUniform(prog.uniformLocation("uCascadeCount"), scene.cascades->cascadeCount());
            prog.setUniform(prog.uniformLocation("uCascadeSplits"), scene.cascades->cascadeCount() + 1,
                            scene.cascades->splits().data());
            prog.setUniform(prog.uniformLocation("uLightVPs"), scene.cascades->cascadeCount(),
                            &scene.cascades->cascadeVP(0));
            prog.setUniform(prog.uniformLocation("uShadowEnabled"), 1);
        } else {
            prog.setUniform(prog.uniformLocation("uShadowMode"), 0);
            prog.setUniform(prog.uniformLocation("uShadowEnabled"), scene.shadowMap ? 1 : 0);
            prog.setUniform(prog.uniformLocation("uShadowMap"), kTextureUnitShadowMap);
            prog.setUniform("uLightVP", scene.lightVP);
        }
        prog.setUniform(prog.uniformLocation("uShadowLightIndex"), scene.shadowLightIndex);
        prog.setUniform("uShadowStrength", scene.shadowStrength);
    };
    // F29: bind the IBL textures (units 7/8/9) when an environment is set
    if (scene.env && scene.env->irradianceMap().id()) {
        gl::activeTexture(gl::GL_TEXTURE0 + kTextureUnitIrradiance);
        gl::functions().glBindTexture(gl::GL_TEXTURE_CUBE_MAP, scene.env->irradianceMap().id());
        gl::activeTexture(gl::GL_TEXTURE0 + kTextureUnitPrefilter);
        gl::functions().glBindTexture(gl::GL_TEXTURE_CUBE_MAP, scene.env->prefilterMap().id());
        gl::activeTexture(gl::GL_TEXTURE0 + kTextureUnitBrdfLut);
        gl::functions().glBindTexture(gl::GL_TEXTURE_2D, scene.env->brdfLut().id());
    }
    const Material& standard = withLook ? lookMaterial_ : defaultMaterial_;
    const Program* prepared = nullptr; // what is the same for the whole picture is set once per change of program
    for (const DrawItem& item : scene.items) {
        int lodLevel = -1;
        const Mesh* mesh = resolveLodMesh(item, scene.camera->eye(), scene.lodEnabled, &lodLevel); // F41
        if (!mesh) continue;
        if (lodLevel >= 0) scene.lastLodLevel = lodLevel;
        detail::bindItem(standard, item, mesh, item.model, viewProj, false);
        Program& prog = const_cast<Program&>(
            (item.material && item.material->builtinShader) ? standard.program()
                                                            : (item.material ? *item.material : standard).program());
        if (&prog == prepared) { mesh->draw(); continue; }
        prepared = &prog;
        if (withLook && &prog == &lookMaterial_.program()) {
            setLookUniforms(prog, scene, n);
            mesh->draw();
            continue;
        }
        prog.setUniform("uCamPos", scene.camera->eye());
        prog.setUniform("uAmbient", scene.ambient);
        prog.setUniform(prog.uniformLocation("uLightCount"), n);
        setShadowUniforms(prog);
        prog.setUniform("uFogColor", scene.fogColor);
        prog.setUniform("uFogDensity", scene.fogDensity);
        // F29: IBL environment (sampler uniforms; texture bindings are global state below)
        prog.setUniform(prog.uniformLocation("uIrradianceMap"), kTextureUnitIrradiance);
        prog.setUniform(prog.uniformLocation("uPrefilterMap"), kTextureUnitPrefilter);
        prog.setUniform(prog.uniformLocation("uBrdfLut"), kTextureUnitBrdfLut);
        prog.setUniform(prog.uniformLocation("uEnvEnabled"), (scene.env && scene.env->irradianceMap().id()) ? 1 : 0);
        if (scene.env && scene.env->irradianceMap().id()) {
            prog.setUniform("uPrefilterMaxLod", static_cast<float>(scene.env->prefilterMaxLod()));
            prog.setUniform("uEnvIntensity", scene.env->intensity);
        }
        mesh->draw();
    }

    if (withLook && scene.look->sky) drawSky(scene, viewProj);
    if (withLook) { // others read this map as plain depth
        gl::activeTexture(gl::GL_TEXTURE0 + kTextureUnitShadowMap);
        gl::functions().glTexParameteri(gl::GL_TEXTURE_2D, gl::GL_TEXTURE_COMPARE_MODE, gl::GL_NONE);
    }

    if (target_ && target_->id()) Framebuffer::unbind(Framebuffer::Target::Draw);
}

} // namespace fuhgl::render
