// Unit tests for F39/F40: render::effectSupported mapping (pure function, no GL),
// effectName, and the Effect enum size.

#include "test_framework.hpp"
#include "tests.hpp"

#include <fuhgl/render/effects.hpp>

using namespace fuhgl;

void runEffectsTests() {
    using render::Effect;
    using render::effectSupported;

    // GL 2.1: nothing GPU-side
    CHECK(!effectSupported(Effect::Shadows, 2, 1, false, false));
    CHECK(!effectSupported(Effect::DoF, 2, 1, false, false));
    CHECK(!effectSupported(Effect::CsmShadows, 3, 2, false, false)); // needs 3.3 shaders
    // GL 3.3: all shader-based effects on
    for (Effect e : {Effect::Shadows, Effect::CsmShadows, Effect::Ssao, Effect::Ibl, Effect::Bloom,
                     Effect::GodRays, Effect::Taa, Effect::Ssr, Effect::DoF, Effect::VolFog})
        CHECK(effectSupported(e, 3, 3, false, false));
    CHECK(effectSupported(Effect::VolFog, 4, 6, false, false));
    // compute/culling: only with 4.3+ or the ARB extension flag
    CHECK(!effectSupported(Effect::GpuCulling, 3, 3, false, false));
    CHECK(effectSupported(Effect::GpuCulling, 3, 3, false, true));
    CHECK(effectSupported(Effect::GpuCulling, 4, 3, false, false));
    // bindless: only with the extension
    CHECK(!effectSupported(Effect::BindlessTextures, 4, 6, false, false));
    CHECK(effectSupported(Effect::BindlessTextures, 4, 6, true, false));
    // CPU-side features: always
    CHECK(effectSupported(Effect::Lod, 2, 1, false, false));
    CHECK(effectSupported(Effect::HeightmapTerrain, 0, 0, false, false));
    // names: all effects have a non-empty name, enum count matches
    for (int i = 0; i < render::kEffectCount; ++i) {
        const char* n = render::effectName(static_cast<Effect>(i));
        CHECK(n != nullptr && n[0] != '\0');
    }
    // F46: point shadows + contact shadows are GLSL 330 features (GL >= 3.3)
    CHECK(!effectSupported(Effect::PointShadows, 3, 2, false, false));
    CHECK(effectSupported(Effect::PointShadows, 3, 3, false, false));
    CHECK(effectSupported(Effect::ContactShadows, 4, 0, false, false));
    CHECK(render::kEffectCount == 16);

    // W2: effect gating by API family
    {
        using namespace fuhgl::render;
        fuhgl::gl::DeviceInfo web;
        web.api = {fuhgl::gl::ApiFamily::WebGL, {3, 0}};
        web.version = web.api.version;
        web.features = fuhgl::gl::featuresFor(web.api, {});
        const EffectCaps bare = effectCaps(web);
        CHECK(bare.glMajor == 3 && bare.glMinor == 3 && !bare.compute && !bare.floatTargets);
        CHECK(effectSupported(Effect::Shadows, web));        // depth only
        CHECK(effectSupported(Effect::CsmShadows, web));
        CHECK(!effectSupported(Effect::Bloom, web));         // HDR target needs EXT_color_buffer_float
        CHECK(!effectSupported(Effect::Ibl, web));
        CHECK(!effectSupported(Effect::GpuCulling, web));    // GLSL 430 compute
        web.features = fuhgl::gl::featuresFor(web.api, {"GL_EXT_color_buffer_float"});
        CHECK(effectSupported(Effect::Bloom, web) && effectSupported(Effect::Taa, web));

        fuhgl::gl::DeviceInfo es32;
        es32.api = {fuhgl::gl::ApiFamily::GLES, {3, 2}};
        es32.features = fuhgl::gl::featuresFor(es32.api, {});
        CHECK(es32.features.compute && !effectSupported(Effect::GpuCulling, es32));

        fuhgl::gl::DeviceInfo gl31; // desktop rules unchanged
        gl31.api = {fuhgl::gl::ApiFamily::DesktopGL, {3, 1}};
        gl31.version = {3, 1};
        gl31.features = fuhgl::gl::featuresFor(gl31.version, {});
        CHECK(!effectSupported(Effect::Shadows, gl31));
        CHECK(effectCaps(gl31).floatTargets);
        CHECK(effectNeedsFloatTargets(Effect::Ssao) && !effectNeedsFloatTargets(Effect::PointShadows));
        CHECK(!effectSupported(Effect::Bloom, 4, 6, false, true, false));
        CHECK(effectSupported(Effect::Bloom, 4, 6, false, true));
    }
}
