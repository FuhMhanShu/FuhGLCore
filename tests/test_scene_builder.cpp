// F57 SceneBuilder unit tests — pure, no GL context needed.
#include "test_framework.hpp"
#include "tests.hpp"

#include <fuhgl/render/scene_builder.hpp>
#include <fuhgl/cam/first_person.hpp>

using namespace fuhgl;
using namespace fuhgl::render;

void runSceneBuilderTests() {
    FirstPersonCamera cam;

    // --- empty builder produces default SceneView ---
    {
        SceneView v = SceneBuilder().build();
        CHECK(v.camera == nullptr);
        CHECK(v.items.empty());
        CHECK(v.lights.empty());
        CHECK(v.aspect == 1.f);
    }

    // --- fluent chaining accumulates correctly ---
    {
        auto b = SceneBuilder()
            .camera(&cam)
            .size(1920, 1080)
            .clearColor({0.2f, 0.3f, 0.4f})
            .ambient({0.1f, 0.1f, 0.1f})
            .addLight(Light::directional({0.f, -1.f, 0.f}, {1.f, 1.f, 1.f}, 2.f))
            .addLight(Light::point({1.f, 2.f, 3.f}, {1.f, 0.f, 0.f}, 5.f))
            .fog({0.05f, 0.05f, 0.08f}, 0.02f)
            .sun({0.f, 1.f, 0.f}, {4.f, 4.f, 3.5f})
            .lodEnabled(false);
        SceneView v = b.build();
        CHECK(v.camera == &cam);
        CHECK(v.width == 1920 && v.height == 1080);
        CHECK_NEAR(v.aspect, 1920.f / 1080.f, 1e-6);
        CHECK(v.clearColor == math::Vec3(0.2f, 0.3f, 0.4f));
        CHECK(v.ambient == math::Vec3(0.1f, 0.1f, 0.1f));
        CHECK(v.lights.size() == 2);
        CHECK(v.fogDensity == 0.02f);
        CHECK(v.sunColor == math::Vec3(4.f, 4.f, 3.5f));
        CHECK(v.lodEnabled == false);
    }

    // --- addItem with and without LOD ---
    {
        SceneBuilder b;
        b.addItem(nullptr, nullptr, math::Mat4{});
        b.addItem(nullptr, nullptr, math::Mat4{}, nullptr);
        SceneView v = b.build();
        CHECK(v.items.size() == 2);
        CHECK(v.items[0].lod == nullptr);
    }

    // --- shadow / cascades / environment / jitter ---
    {
        SceneBuilder b;
        b.shadow(nullptr, math::Mat4{}, 1, 0.5f)
         .cascades(nullptr)
         .environment(nullptr)
         .jitter({0.01f, -0.02f});
        const SceneView& v = b.view();
        CHECK(v.shadowLightIndex == 1);
        CHECK(v.shadowStrength == 0.5f);
        CHECK(v.jitter == math::Vec2(0.01f, -0.02f));
    }

    // --- addLights bulk ---
    {
        std::vector<Light> lights;
        lights.push_back(Light::point({0, 1, 0}, {1, 1, 1}, 1.f));
        lights.push_back(Light::spot({0, 2, 0}, {0, -1, 0}, {1, 0, 0}, 1.f, 30.f, 45.f));
        SceneView v = SceneBuilder().addLights(std::move(lights)).build();
        CHECK(v.lights.size() == 2);
    }
}
