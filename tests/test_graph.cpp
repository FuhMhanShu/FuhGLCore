#include "test_framework.hpp"
#include "tests.hpp"

#include <fuhgl/math.hpp>
#include <fuhgl/render/graph.hpp>

#include <algorithm>
#include <cmath>

using namespace fuhgl;
using namespace fuhgl::render;

void runGraphTests() {
    // --- resolvePassOrder: linear chain a -> b -> c --------------------------------
    {
        std::vector<GraphPassDef> passes = {
            {"a", {}, {"x"}},
            {"b", {"x"}, {"y"}},
            {"c", {"y"}, {"z"}},
        };
        std::vector<int> order;
        CHECK(resolvePassOrder(passes, order));
        CHECK(order.size() == 3);
        const auto pos = [&](int p) { return std::find(order.begin(), order.end(), p) - order.begin(); };
        CHECK(pos(0) < pos(1) && pos(1) < pos(2));
    }
    // --- diamond: d depends on b and c ----------------------------------------------
    {
        std::vector<GraphPassDef> passes = {
            {"a", {}, {"x"}},
            {"b", {"x"}, {"y"}},
            {"c", {"x"}, {"z"}},
            {"d", {"y", "z"}, {"w"}},
        };
        std::vector<int> order;
        CHECK(resolvePassOrder(passes, order));
        const auto pos = [&](int p) { return std::find(order.begin(), order.end(), p) - order.begin(); };
        CHECK(pos(0) < pos(1) && pos(0) < pos(2) && pos(1) < pos(3) && pos(2) < pos(3));
    }
    // --- cycle: a <-> b ---------------------------------------------------------------
    {
        std::vector<GraphPassDef> passes = {
            {"a", {"y"}, {"x"}},
            {"b", {"x"}, {"y"}},
        };
        std::vector<int> order;
        CHECK(!resolvePassOrder(passes, order));
    }
    // --- feedback pass (TAA-style): reads+writes its own output, no false cycle --------
    {
        std::vector<GraphPassDef> passes = {
            {"light", {}, {"hdr"}},
            {"taa", {"hdr", "taa"}, {"taa"}, /*feedback=*/true},
            {"out", {"taa"}, {}},
        };
        std::vector<int> order;
        CHECK(resolvePassOrder(passes, order));
        const auto pos = [&](int p) { return std::find(order.begin(), order.end(), p) - order.begin(); };
        CHECK(pos(0) < pos(1) && pos(1) < pos(2));
    }
    // --- ping-pong: multiple writers of one resource are ordered by declaration -------
    {
        std::vector<GraphPassDef> passes = {
            {"bright", {}, {"a"}},
            {"h", {"a"}, {"b"}},
            {"v", {"b"}, {"a"}},
            {"done", {"a"}, {}},
        };
        std::vector<int> order;
        CHECK(resolvePassOrder(passes, order));
        const auto pos = [&](int p) { return std::find(order.begin(), order.end(), p) - order.begin(); };
        CHECK(pos(0) < pos(1) && pos(1) < pos(2) && pos(2) < pos(3));
    }

    // --- stable order: independent passes keep their declaration order ----------------
    // (frame pre-passes: reflection and shadows are independent roots, gbuffer needs shadows,
    // water needs gbuffer + reflection — the reflection must not slip behind the chain)
    {
        std::vector<GraphPassDef> passes = {
            {"reflection", {}, {"refl"}},
            {"shadows", {}, {"shadowMaps"}},
            {"gbuffer", {"shadowMaps"}, {"gbuf"}},
            {"lighting", {"gbuf"}, {"hdr"}},
            {"water", {"hdr", "refl"}, {"hdrW"}},
        };
        std::vector<int> order;
        CHECK(resolvePassOrder(passes, order));
        CHECK((order == std::vector<int>{0, 1, 2, 3, 4}));
        // the same graph, passes declared in the opposite order of the roots
        std::vector<GraphPassDef> swapped = {
            {"shadows", {}, {"shadowMaps"}},
            {"reflection", {}, {"refl"}},
            {"gbuffer", {"shadowMaps"}, {"gbuf"}},
            {"lighting", {"gbuf"}, {"hdr"}},
            {"water", {"hdr", "refl"}, {"hdrW"}},
        };
        CHECK(resolvePassOrder(swapped, order));
        CHECK((order == std::vector<int>{0, 1, 2, 3, 4}));
    }

    // --- math: halton + jitterViewProj (F32 helpers) ----------------------------------
    const math::Vec2 h0 = math::halton(0);
    CHECK_NEAR(h0.x, 0.f, 1e-6f);
    CHECK_NEAR(h0.y, 0.f, 1e-6f);
    const math::Vec2 h1 = math::halton(1);
    CHECK_NEAR(h1.x, 0.5f, 1e-6f);       // base 2: 0.1b = 0.5
    CHECK_NEAR(h1.y, 1.f / 3.f, 1e-6f);   // base 3: 0.1b = 1/3
    for (std::uint32_t i = 0; i < 100; ++i) {
        const math::Vec2 h = math::halton(i);
        CHECK(h.x >= 0.f && h.x < 1.f && h.y >= 0.f && h.y < 1.f);
    }
    CHECK_NEAR(math::radicalInverse(1), 0.5f, 1e-7f);
    // jitterViewProj: a jitter of (0.1, 0) shifts NDC x by +0.1 for any point
    {
        const math::Mat4 vp = math::perspective(math::radians(60.f), 1.f, 0.1f, 100.f) *
                              math::lookAt({0.f, 0.f, 5.f}, {0.f, 0.f, 0.f}, {0.f, 1.f, 0.f});
        const math::Vec3 p{1.f, 0.5f, 0.f};
        const math::Vec4 c0 = vp * math::Vec4(p, 1.f);
        const math::Vec4 c1 = math::jitterViewProj(vp, {0.1f, 0.f}) * math::Vec4(p, 1.f);
        CHECK_NEAR(c1.x / c1.w - c0.x / c0.w, 0.1f, 1e-5f);
        CHECK_NEAR(c1.y / c1.w - c0.y / c0.w, 0.f, 1e-5f);
    }

    // --- F48 planTransientAliasing ------------------------------------------------------
    {
        const gl::GLenum F = gl::GL_RGBA16F;
        // chain r0 -> r1 -> r2 -> r3 (pass k reads r(k-1), writes r(k))
        std::vector<AliasPlanResource> res(4, AliasPlanResource{8, 8, F, false, false});
        std::vector<AliasPlanPass> passes = {{{}, {0}}, {{0}, {1}}, {{1}, {2}}, {{2}, {3}}};
        AliasPlan plan = planTransientAliasing(res, passes);
        CHECK(plan.slotCount() == 2);               // ping-pong: two textures for four resources
        CHECK(plan.slot[0] == plan.slot[2] && plan.slot[1] == plan.slot[3]);
        CHECK(plan.slot[0] != plan.slot[1]);         // a pass never reads and writes one texture
        // persistent resource stays dedicated, the others still alias
        res[3].persistent = true;
        plan = planTransientAliasing(res, passes);
        CHECK(plan.slot[3] == -1 && plan.dedicated[3]);
        CHECK(plan.slotCount() == 2);
        // a long-lived resource (r0 read again by the last pass) blocks its slot
        res[3].persistent = false;
        passes[3].reads.push_back(0);
        plan = planTransientAliasing(res, passes);
        CHECK(plan.slot[0] != plan.slot[2] && plan.slot[0] != plan.slot[1] && plan.slot[0] != plan.slot[3]);
        CHECK(plan.slotCount() == 3);
        // different size/format never share
        std::vector<AliasPlanResource> mixed = {{8, 8, F, false, false}, {4, 4, F, false, false},
                                                {8, 8, gl::GL_RGBA8, false, false}};
        std::vector<AliasPlanPass> seq = {{{}, {0}}, {{}, {1}}, {{}, {2}}};
        plan = planTransientAliasing(mixed, seq);
        CHECK(plan.slotCount() == 3);
        // read before written in the frame (content from the previous frame) -> dedicated;
        // unused and external resources get nothing
        std::vector<AliasPlanResource> r2 = {{8, 8, F, false, false}, {8, 8, F, false, false},
                                             {8, 8, F, false, false}, {8, 8, F, false, true}};
        std::vector<AliasPlanPass> p2 = {{{0, 3}, {1}}};
        plan = planTransientAliasing(r2, p2);
        CHECK(plan.dedicated[0] && plan.slot[0] == -1);
        CHECK(!plan.used[2] && plan.slot[2] == -1 && !plan.dedicated[2]);
        CHECK(!plan.used[3] && plan.slot[3] == -1);
        CHECK(plan.slot[1] == 0);
        // written but never read still needs a target
        std::vector<AliasPlanPass> p3 = {{{}, {0}}};
        plan = planTransientAliasing(std::vector<AliasPlanResource>(1, AliasPlanResource{8, 8, F, false, false}), p3);
        CHECK(plan.slotCount() == 1 && plan.slot[0] == 0);
    }
}
