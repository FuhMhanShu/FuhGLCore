#include "test_framework.hpp"
#include "tests.hpp"

#include <cstdio>

int main() {
    runMathTests();
    runQuatTests();
    runNoiseTests();
    runCameraTests();
    runLoaderTests();
    runFrustumTests();
    runShaderIncludeTests();
    runInfoTests();
    runContextChainTests();
    runGlslVariantTests();
    runSolidTests();
    runLightTests();
    runMeshTests();
    runShadowTests();
    runShadowKitTests();
    runTextTests();
    runWireframeTests();
    runEnvironmentTests();
    runGraphTests();
    runCullingTests();
    runDofTests();
    runVolFogTests();
    runTerrainTests();
    runEffectsTests();
    runLodTests();
    runSimplifyTests();
    runWindowTextTests();
    runPlatformTests();
    runAppTests();
    runSceneBuilderTests();
    runGamepadTests();
    std::fprintf(stderr, "fuhgl_tests: %d checks, %d failures\n", fuhgltest::checks(), fuhgltest::failures());
    return fuhgltest::failures() == 0 ? 0 : 1;
}
