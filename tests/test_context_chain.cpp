#include "test_framework.hpp"
#include "tests.hpp"

#include <fuhgl/window.hpp>

using namespace fuhgl;

// PI-2: Window::create() tries contextRequestChain() in order. The chain is pure, so it is
// tested here without a display or GL.
void runContextChainTests() {
    using P = ContextRequest::Profile;

    // defaults: 3.3 core, then the 3.1 minimum without a profile (GL < 3.2 has none)
    {
        const auto c = contextRequestChain(WindowHints{});
        CHECK(c.size() == 2);
        CHECK((c[0] == ContextRequest{3, 3, P::Core}));
        CHECK((c[1] == ContextRequest{3, 1, P::None}));
    }
    // fallback disabled: only the requested context
    {
        WindowHints h;
        h.allowVersionFallback = false;
        const auto c = contextRequestChain(h);
        CHECK(c.size() == 1);
        CHECK((c[0] == ContextRequest{3, 3, P::Core}));
    }
    // compatibility profile is kept for requests >= 3.2
    {
        WindowHints h;
        h.glMajor = 4; h.glMinor = 5; h.coreProfile = false;
        const auto c = contextRequestChain(h);
        CHECK(c.size() == 2);
        CHECK((c[0] == ContextRequest{4, 5, P::Compatibility}));
        CHECK((c[1] == ContextRequest{3, 1, P::None}));
    }
    // a minimum that is not lower than the request adds nothing
    {
        WindowHints h;
        h.glMajor = 3; h.glMinor = 1;
        CHECK(contextRequestChain(h).size() == 1);
        h.glMajor = 3; h.glMinor = 3; h.minGlMajor = 3; h.minGlMinor = 3;
        CHECK(contextRequestChain(h).size() == 1);
        h.minGlMajor = 4; h.minGlMinor = 0;
        CHECK(contextRequestChain(h).size() == 1);
    }
    // a minimum >= 3.2 keeps the requested profile kind
    {
        WindowHints h;
        h.glMajor = 4; h.glMinor = 5; h.minGlMajor = 3; h.minGlMinor = 2;
        const auto c = contextRequestChain(h);
        CHECK(c.size() == 2);
        CHECK((c[1] == ContextRequest{3, 2, P::Core}));
    }
    // a Window that was never created reports "nothing obtained"
    {
        Window w;
        CHECK((w.contextRequest() == ContextRequest{}));
        CHECK(!w.usedVersionFallback());
        CHECK(!w.setFullscreen(true) && !w.fullscreen());
    }
}
