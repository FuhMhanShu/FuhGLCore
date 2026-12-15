#pragma once

namespace fuhgl::web_spike {

/// W0 probe only. Collect the actual browser's limits rather than inferring
/// desktop GL features from a GLES version string. No GL handles or calls.
struct Capabilities {
    int maxDrawBuffers = 0;
    int maxColorAttachments = 0;
    int maxTextureSize = 0;
    bool floatColorBuffer = false;

    /// A necessary, not sufficient, condition for a multi-target G-buffer.
    /// Format support and framebuffer completeness must also be tested.
    constexpr bool hasColorTargets(int count) const {
        return count > 0 && maxDrawBuffers >= count && maxColorAttachments >= count;
    }

    /// The portable WebGL 2 minimum is four simultaneous color targets.
    constexpr bool meetsWebGl2Minimum() const {
        return hasColorTargets(4) && maxTextureSize >= 2048;
    }
};

} // namespace fuhgl::web_spike
