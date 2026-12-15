#include "capabilities.hpp"
#include <cstdio>

using fuhgl::web_spike::Capabilities;

int main() {
    // These are synthetic limits, not claims about any particular device.
    constexpr Capabilities minimum{4, 4, 2048, false};
    constexpr Capabilities moreAttachments{8, 4, 8192, true};
    constexpr Capabilities highLimits{8, 8, 8192, true};
    constexpr Capabilities incomplete{3, 8, 8192, true};
    static_assert(minimum.meetsWebGl2Minimum());
    static_assert(minimum.hasColorTargets(4));
    static_assert(!minimum.hasColorTargets(6));
    static_assert(!minimum.floatColorBuffer); // float color rendering is optional
    static_assert(!moreAttachments.hasColorTargets(6));
    static_assert(highLimits.hasColorTargets(6));
    static_assert(!incomplete.meetsWebGl2Minimum());
    static_assert(!Capabilities{4, 4, 1024, true}.meetsWebGl2Minimum());
    static_assert(!highLimits.hasColorTargets(0));
    static_assert(!highLimits.hasColorTargets(-1));
    std::puts("Web capability inventory tests passed");
    return 0;
}
