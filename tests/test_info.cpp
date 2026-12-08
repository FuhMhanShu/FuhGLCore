#include "test_framework.hpp"
#include "tests.hpp"

#include <fuhgl/gl/info.hpp>

#include <cstring>
#include <string>

using namespace fuhgl::gl;

void runInfoTests() {
    // DeviceInfo is a plain value type: defaults are empty/zero
    DeviceInfo d;
    CHECK(d.vendor.empty());
    CHECK(d.renderer.empty());
    CHECK((d.version == Version{0, 0}));
    CHECK(d.extensions.empty());
    CHECK(d.limits.maxTextureSize2D == 0);
    CHECK(d.limits.maxUniformBufferSize == 0);
    CHECK(d.limits.maxComputeWorkGroupSize[0] == 0);
    CHECK(!d.features.coreProfile);
    CHECK(!d.features.dsa);
    CHECK(!d.hasExtension("GL_KHR_debug"));
    CHECK(!d.hasExtension(nullptr));

    // hasExtension: exact match only
    d.extensions = {"GL_ARB_texture_storage", "GL_KHR_debug", "GL_EXT_texture_filter_anisotropic"};
    CHECK(d.hasExtension("GL_KHR_debug"));
    CHECK(d.hasExtension("GL_ARB_texture_storage"));
    CHECK(!d.hasExtension("GL_KHR"));        // no prefix matching
    CHECK(!d.hasExtension("gl_khr_debug"));  // case-sensitive
    CHECK(!d.hasExtension(""));

    // report(): contains the key sections and values
    d.vendor = "Mesa";
    d.renderer = "llvmpipe (LLVM 17)";
    d.versionString = "4.5 (Core Profile) Mesa 23.0.4";
    d.glslVersion = "4.50";
    d.version = Version{4, 5};
    d.features.coreProfile = true;
    d.features.dsa = true;
    d.features.compute = true;
    d.limits.maxTextureSize2D = 16384;
    d.limits.maxDrawBuffers = 8;
    d.limits.maxUniformBufferSize = 65536;
    const std::string r = d.report();
    CHECK(r.find("OpenGL 4.5 (core profile)") != std::string::npos);
    CHECK(r.find("Vendor:     Mesa") != std::string::npos);
    CHECK(r.find("Renderer:   llvmpipe (LLVM 17)") != std::string::npos);
    CHECK(r.find("GLSL:       4.50") != std::string::npos);
    CHECK(r.find("Extensions: 3") != std::string::npos);
    CHECK(r.find("DSA 4.5") != std::string::npos);
    CHECK(r.find("compute") != std::string::npos);
    CHECK(r.find("max 2D texture size") != std::string::npos);
    CHECK(r.find("16384") != std::string::npos);
    CHECK(r.find("65536") != std::string::npos);

    // PI-2: featuresFor() is a pure function of version + extensions
    {
        const Features gl31 = featuresFor(Version{3, 1}, {});
        CHECK(gl31.floatRenderTargets);   // required by GL 3.0
        CHECK(gl31.textureArrays);
        CHECK(!gl31.instancedArrays);     // glVertexAttribDivisor needs 3.3 or the ARB extension
        CHECK(!gl31.samplerObjects);
        CHECK(!gl31.timerQuery);
        CHECK(!gl31.compute);
        CHECK(!gl31.textureCompressionS3tc && !gl31.textureCompressionBc);
        CHECK(!gl31.textureCompressionEtc2 && !gl31.textureCompressionAstc);

        const Features pi = featuresFor(Version{3, 1},
            {"GL_ARB_instanced_arrays", "GL_ARB_sampler_objects", "GL_ARB_timer_query",
             "GL_EXT_texture_compression_s3tc", "GL_KHR_texture_compression_astc_ldr",
             "GL_ARB_ES3_compatibility", "GL_ARB_texture_compression_bptc"});
        CHECK(pi.instancedArrays && pi.samplerObjects && pi.timerQuery);
        CHECK(pi.textureCompressionS3tc && pi.textureCompressionAstc);
        CHECK(pi.textureCompressionEtc2 && pi.textureCompressionBc);
        CHECK(!pi.compute);

        const Features gl33 = featuresFor(Version{3, 3}, {});
        CHECK(gl33.instancedArrays && gl33.samplerObjects && gl33.timerQuery);
        CHECK(!gl33.textureCompressionBc && !gl33.textureCompressionEtc2);

        const Features gl45 = featuresFor(Version{4, 5}, {});
        CHECK(gl45.compute && gl45.shaderStorage && gl45.debugOutput);
        CHECK(gl45.textureCompressionBc && gl45.textureCompressionEtc2);
        CHECK(!gl45.coreProfile && !gl45.dsa); // those two need a live context

        CHECK(!featuresFor(Version{3, 1}, {"GL_FOO_instanced_arrays"}).instancedArrays); // exact names only
    }

    // report() lists the tier capabilities on their own line
    {
        DeviceInfo r;
        r.features.instancedArrays = true;
        r.features.textureCompressionAstc = true;
        const std::string text = r.report();
        CHECK(text.find("Tier caps: instanced arrays, ASTC") != std::string::npos);
        CHECK(DeviceInfo{}.report().find("Tier caps: (none)") != std::string::npos);
    }

    // without GL context: queryDeviceInfo() returns the empty default
    if (!isInitialized()) {
        const DeviceInfo empty = queryDeviceInfo();
        CHECK(empty.vendor.empty());
        CHECK(empty.extensions.empty());
        CHECK((empty.version == Version{0, 0}));
    }
}
