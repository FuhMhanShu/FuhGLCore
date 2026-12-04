#pragma once

/// @file graph.hpp
/// @brief RenderGraph (F31): a small declarative render-pass graph. Declare named
/// texture resources and passes (inputs = sampled resources, outputs = render targets,
/// plus a callback); compile() resolves the execution order (topological sort with
/// cycle detection) and creates one FBO per pass; execute() runs the enabled passes
/// in order. A pass may declare `feedback = true` to also read its own output
/// (previous frame) — used for temporal accumulation (TAA, F32); the previous
/// content is copied into a hidden scratch texture before the pass runs, so a
/// pass never samples the texture it renders into (undefined behavior in GL).
///
/// F48 (all opt-in, the F31 behavior is the default):
/// - pass-through passes (setPassThrough): a *disabled* pass-through pass is bypassed — its
///   first output aliases its first input, and PassContext/texture() lookups follow the alias,
///   so readers get the upstream data without a copy pass;
/// - read validation: PassContext::bindInput()/texture() of an owned resource the pass did not
///   declare (directly or via an alias) is reported once per pass/resource and counted
///   (undeclaredReadCount()) — undeclared reads break ordering and aliasing;
/// - transient aliasing (setAliasingEnabled): owned resources share pooled textures of equal
///   size/format when their lifetimes in the *effective* frame graph (enabled passes, bypass
///   aliases resolved) do not overlap. Re-planned whenever the set of enabled passes changes.
///   Persistent resources keep a dedicated texture: setResourcePersistent() (read outside the
///   graph or across frames), feedback outputs, and resources read before being written in
///   a frame. With aliasing on, a transient resource's texture is only valid while it is live
///   inside execute().
///
/// The pure dependency resolution `resolvePassOrder()` and the aliasing planner
/// `planTransientAliasing()` are header-only and unit-testable without a GL context.

#include "../gl/framebuffer.hpp"
#include "../gl/texture.hpp"

#include <cstddef>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/// @brief Feature macro: the F48 graph API (pass-through, aliasing, read validation) exists.
#define FUHGL_RENDER_GRAPH_F48 1
/// A5/F50: self-targeted passes (`setPassSelfTargeted`) and declare-only external resources.
#define FUHGL_RENDER_GRAPH_F50 1

namespace fuhgl::render {

/// @brief Pass declaration for the pure order resolver (no GL).
struct GraphPassDef {
    std::string name;
    std::vector<std::string> inputs;   ///< sampled resources
    std::vector<std::string> outputs;  ///< render-target resources
    bool feedback = false;             ///< may also read its own outputs (previous frame)
};

/// @brief Resolves the execution order of the passes: an edge A -> B exists when B
/// reads a resource that A writes (a resource may have several writers — ping-pong
/// targets; they are ordered by declaration). Feedback self-edges are ignored.
/// Deterministic: among passes that are ready, the lowest declaration index runs first.
/// @return false on a dependency cycle. `orderOut` receives pass indices in execution order.
inline bool resolvePassOrder(const std::vector<GraphPassDef>& passes, std::vector<int>& orderOut) {
    const std::size_t n = passes.size();
    orderOut.clear();
    std::vector<std::vector<int>> adj(n);
    std::vector<int> indeg(n, 0);
    auto writersOf = [&](const std::string& res) {
        std::vector<int> w;
        for (std::size_t i = 0; i < n; ++i)
            for (const std::string& o : passes[i].outputs)
                if (o == res) w.push_back(static_cast<int>(i));
        return w;
    };
    for (std::size_t i = 0; i < n; ++i) {
        for (const std::string& in : passes[i].inputs) {
            const std::vector<int> ws = writersOf(in);
            int latestBefore = -1;
            for (int w : ws)
                if (w < static_cast<int>(i) && w != (passes[i].feedback ? static_cast<int>(i) : -2) && w > latestBefore)
                    latestBefore = w;
            if (latestBefore >= 0) {
                // ping-pong safe: depend only on the latest writer declared before this pass
                adj[latestBefore].push_back(static_cast<int>(i));
                ++indeg[i];
            } else {
                // no earlier writer: forward references — all of them become edges
                // (this is what makes real cycles detectable)
                for (int w : ws) {
                    if (w == static_cast<int>(i) && passes[i].feedback) continue; // previous frame
                    adj[w].push_back(static_cast<int>(i));
                    ++indeg[i];
                }
            }
        }
    }
    // Kahn's algorithm, stable: among the passes that are ready, the one declared first runs
    // first, so independent passes keep their declaration order (a LIFO queue used to push
    // an early independent pass behind the whole chain of a later one)
    std::set<int> ready;
    for (std::size_t i = 0; i < n; ++i)
        if (indeg[i] == 0) ready.insert(static_cast<int>(i));
    while (!ready.empty()) {
        const int p = *ready.begin();
        ready.erase(ready.begin());
        orderOut.push_back(p);
        for (int nxt : adj[p])
            if (--indeg[nxt] == 0) ready.insert(nxt);
    }
    return orderOut.size() == n; // false when a cycle remains
}

/// @brief Resource description for the pure aliasing planner (F48).
struct AliasPlanResource {
    int width = 0, height = 0;
    gl::GLenum format = 0;
    bool persistent = false; ///< never shares a texture (dedicated)
    bool external = false;   ///< not owned by the graph: ignored by the planner
};

/// @brief One executed pass of the effective frame graph (execution order), resource indices.
struct AliasPlanPass {
    std::vector<int> reads;
    std::vector<int> writes;
};

/// @brief Result of planTransientAliasing().
struct AliasPlan {
    std::vector<int> slot;        ///< per resource: shared slot index, -1 = dedicated or unused
    std::vector<char> dedicated;  ///< per resource: needs its own texture this frame
    std::vector<char> used;       ///< per resource: read or written this frame
    std::vector<int> slotOwner;   ///< per slot: first resource assigned (size/format source)
    int slotCount() const { return static_cast<int>(slotOwner.size()); }
};

/// @brief Lifetime-based transient aliasing: a non-persistent owned resource is live from its
/// first write to its last read (inclusive) in `passes`; resources with equal size/format
/// share a slot when their live intervals do not overlap (greedy in first-write order, so a
/// pass never reads and writes the same texture). Resources read before their first write in
/// the frame keep content across frames and are made dedicated, like persistent ones.
inline AliasPlan planTransientAliasing(const std::vector<AliasPlanResource>& resources,
                                       const std::vector<AliasPlanPass>& passes) {
    const std::size_t n = resources.size();
    AliasPlan plan;
    plan.slot.assign(n, -1);
    plan.dedicated.assign(n, 0);
    plan.used.assign(n, 0);
    std::vector<int> firstWrite(n, -1), firstRead(n, -1), lastRead(n, -1);
    for (std::size_t p = 0; p < passes.size(); ++p) {
        const int pi = static_cast<int>(p);
        for (int r : passes[p].reads) {
            if (r < 0 || static_cast<std::size_t>(r) >= n) continue;
            if (firstRead[r] < 0) firstRead[r] = pi;
            lastRead[r] = pi;
        }
        for (int w : passes[p].writes) {
            if (w < 0 || static_cast<std::size_t>(w) >= n) continue;
            if (firstWrite[w] < 0) firstWrite[w] = pi;
        }
    }
    struct Interval { int res, begin, end; };
    std::vector<Interval> transients;
    for (std::size_t r = 0; r < n; ++r) {
        if (resources[r].external) continue;
        const bool used = firstWrite[r] >= 0 || firstRead[r] >= 0;
        plan.used[r] = used ? 1 : 0;
        if (!used) continue;
        const bool readBeforeWrite = firstRead[r] >= 0 && (firstWrite[r] < 0 || firstRead[r] < firstWrite[r]);
        if (resources[r].persistent || readBeforeWrite) {
            plan.dedicated[r] = 1;
            continue;
        }
        transients.push_back({static_cast<int>(r), firstWrite[r], lastRead[r] > firstWrite[r] ? lastRead[r] : firstWrite[r]});
    }
    // stable order by first write (ties: declaration order)
    for (std::size_t i = 1; i < transients.size(); ++i)
        for (std::size_t j = i; j > 0 && transients[j - 1].begin > transients[j].begin; --j)
            std::swap(transients[j - 1], transients[j]);
    std::vector<int> slotEnd; // last live pass of the slot's current occupant
    for (const Interval& iv : transients) {
        const AliasPlanResource& rr = resources[static_cast<std::size_t>(iv.res)];
        int chosen = -1;
        for (std::size_t s = 0; s < plan.slotOwner.size(); ++s) {
            const AliasPlanResource& o = resources[static_cast<std::size_t>(plan.slotOwner[s])];
            if (o.width == rr.width && o.height == rr.height && o.format == rr.format && slotEnd[s] < iv.begin) {
                chosen = static_cast<int>(s);
                break;
            }
        }
        if (chosen < 0) {
            chosen = static_cast<int>(plan.slotOwner.size());
            plan.slotOwner.push_back(iv.res);
            slotEnd.push_back(iv.end);
        } else {
            slotEnd[static_cast<std::size_t>(chosen)] = iv.end;
        }
        plan.slot[static_cast<std::size_t>(iv.res)] = chosen;
    }
    return plan;
}

/// @brief Render graph (PIMPL, movable, non-copyable). Declare resources + passes,
/// compile(), then execute() every frame.
class RenderGraph {
public:
    /// @brief Per-pass context handed to the pass callback.
    struct PassContext {
        RenderGraph& graph;
        int pass = 0;             ///< index of the running pass (in declaration order)
        int width = 0;            ///< output size of this pass
        int height = 0;
        /// @brief Looks up a resource texture (owned or external), nullptr when unknown.
        /// Follows bypass aliases; undeclared owned reads are reported (F48).
        const Texture* texture(std::string_view name) const;
        /// @brief Binds a resource to a texture unit (activeTexture + bind).
        void bindInput(int unit, std::string_view name) const;
        /// @brief The pass's own framebuffer (outputs attached in order).
        Framebuffer& framebuffer();
    };

    using PassFn = std::function<void(PassContext&)>;

    RenderGraph();
    ~RenderGraph();

    RenderGraph(const RenderGraph&) = delete;
    RenderGraph& operator=(const RenderGraph&) = delete;
    RenderGraph(RenderGraph&&) noexcept;
    RenderGraph& operator=(RenderGraph&&) noexcept;

    /// @brief Declares an owned texture resource (allocated at compile/resize).
    int addResource(std::string name, int width, int height, gl::GLenum internalFormat);
    /// @brief Declares an external (borrowed) texture resource, e.g. a pipeline G-buffer.
    int addExternal(std::string name, const Texture* tex, int width, int height);
    /// @brief Declares a pass. `feedback` allows reading its own outputs (previous frame).
    int addPass(std::string name, std::vector<std::string> inputs, std::vector<std::string> outputs,
                PassFn fn, bool feedback = false);
    /// @brief Enables/disables a pass at runtime (disabled passes are skipped in execute()).
    void setPassEnabled(std::string_view name, bool enabled);
    /// @brief Whether a pass is currently enabled (false for unknown names).
    bool passEnabled(std::string_view name) const;
    /// @brief F48: marks a pass as pass-through — while disabled, its first output aliases
    /// its (resolved) first input. Its off-path must be an exact copy of input 0.
    void setPassThrough(std::string_view name, bool passthrough = true);
    /// @brief A5: marks a pass as self-targeted — it renders into targets the graph does not own
    /// (a pipeline G-buffer with MSAA + depth attachments, shadow maps, a caller-owned
    /// reflection FBO). The pass still takes part in dependency ordering, `setPassEnabled()`
    /// culling and introspection through its declared inputs/outputs, but the graph creates no
    /// FBO for it, attaches nothing and binds nothing: `fn` binds its own target and viewport.
    /// Its outputs may be external resources declared with `addExternal(name, nullptr, w, h)`
    /// (declare-only: no texture needed). `PassContext::width/height` are the size of the first
    /// output (graph base size without outputs). Call before `compile()`.
    void setPassSelfTargeted(std::string_view name, bool selfTargeted = true);
    /// @brief Whether `name` is self-targeted (false for unknown names).
    bool passSelfTargeted(std::string_view name) const;
    /// @brief F48: the resource that holds `name`'s data in the current/last frame (follows
    /// the aliases of bypassed pass-through passes; `name` itself otherwise).
    std::string resolve(std::string_view name) const;
    /// @brief F48: never alias this resource (it is read outside the graph or across frames).
    void setResourcePersistent(std::string_view name, bool persistent = true);
    /// @brief F48: lifetime-based sharing of owned textures (default off). Takes effect at the
    /// next compile()/execute().
    void setAliasingEnabled(bool on);
    bool aliasingEnabled() const;
    /// @brief F48: report undeclared reads in PassContext (default on; reporting only).
    void setValidateReads(bool on);
    /// @brief F48: number of distinct (pass, resource) undeclared owned-resource reads seen.
    int undeclaredReadCount() const;
    /// @brief F48: textures currently allocated for owned resources (dedicated + pool).
    int allocatedTextureCount() const;
    /// @brief F48: their estimated size in bytes (common color/depth formats).
    std::size_t allocatedTextureBytes() const;

    /// @brief Resolves the order and creates the per-pass FBOs. false on cycle/bad refs.
    bool compile();
    /// @brief Runs all enabled passes in the compiled order.
    void execute();
    /// @brief Reallocates owned resources and FBOs at a new size (passes stay).
    void resize(int width, int height);

    /// @brief Texture currently holding resource `name` (follows bypass aliases).
    const Texture* texture(std::string_view name) const;
    int passCount() const { return passCount_; }
    /// @brief Compiled execution order (pass indices), valid after compile().
    const std::vector<int>& order() const { return order_; }

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    int passCount_ = 0;
    std::vector<int> order_;
};

} // namespace fuhgl::render
