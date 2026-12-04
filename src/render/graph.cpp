#include "fuhgl/render/graph.hpp"

#include "fuhgl/gl/state.hpp"

#include <algorithm>
#include <cstdio>
#include <set>
#include <unordered_map>

namespace fuhgl::render {

namespace {

std::size_t bytesPerTexel(gl::GLenum f) {
    switch (f) {
    case 0x8229: return 1;  // R8
    case 0x822B: return 2;  // RG8
    case 0x8058: return 4;  // RGBA8
    case 0x8C43: return 4;  // SRGB8_ALPHA8
    case 0x822D: return 2;  // R16F
    case 0x822F: return 4;  // RG16F
    case 0x881A: return 8;  // RGBA16F
    case 0x822E: return 4;  // R32F
    case 0x8230: return 8;  // RG32F
    case 0x8814: return 16; // RGBA32F
    case 0x8C3A: return 4;  // R11F_G11F_B10F
    default: return 4;
    }
}

void allocTexture(Texture& t, gl::GLenum internal, int w, int h) {
    t = Texture(Texture::Target::Tex2D);
    t.bind();
    t.texStorage2D(1, internal, w, h);
    t.setParameteri(gl::GL_TEXTURE_MIN_FILTER, gl::GL_LINEAR);
    t.setParameteri(gl::GL_TEXTURE_MAG_FILTER, gl::GL_LINEAR);
    t.setParameteri(gl::GL_TEXTURE_WRAP_S, gl::GL_CLAMP_TO_EDGE);
    t.setParameteri(gl::GL_TEXTURE_WRAP_T, gl::GL_CLAMP_TO_EDGE);
}

} // namespace

struct RenderGraph::Impl {
    struct Resource {
        std::string name;
        bool external = false;
        const Texture* tex = nullptr; // external
        int w = 0, h = 0;
        gl::GLenum internal = 0;
        Texture owned; // no GL name until allocated
        bool persistent = false; // F48: user flag
        bool hidden = false;     // feedback scratch (always dedicated)
        int pool = -1;           // F48: shared pool texture index, -1 = owned/dedicated
    };
    struct Pass {
        std::string name;
        std::vector<std::string> inputs, outputs;
        PassFn fn;
        bool feedback = false;
        bool enabled = true;
        bool passthrough = false; // F48
        bool selfTargeted = false; // A5: callback binds its own target, no graph FBO
        Framebuffer fbo;
        // feedback inputs (read + write the same resource): the previous content is
        // copied into a hidden scratch resource before the pass runs, so the pass
        // never samples the texture it renders into (that would be undefined in GL)
        struct Feedback {
            std::string input;
            int scratch = -1; // hidden resource index
            Framebuffer srcFbo, dstFbo;
        };
        std::vector<Feedback> feedbacks;
    };
    struct PoolTex {
        int w = 0, h = 0;
        gl::GLenum internal = 0;
        Texture tex; // no GL name until allocated
    };
    std::vector<Resource> resources;
    std::vector<Pass> passes;
    std::vector<PoolTex> pool;
    std::unordered_map<std::string, int> resIndex;
    std::unordered_map<std::string, int> passIndex;
    int baseW = 0, baseH = 0;
    bool compiled = false;
    // F48
    bool aliasing = false;
    bool validate = true;
    std::vector<int> alias;            // per resource: bypass alias target (-1 = none)
    std::vector<char> planSignature;   // enabled flags the current plan was made for
    bool planValid = false;
    std::set<std::pair<int, int>> undeclared; // (pass, resource) reported once

    int findResource(std::string_view name) const {
        const auto it = resIndex.find(std::string(name));
        return it == resIndex.end() ? -1 : it->second;
    }
    int findPass(std::string_view name) const {
        const auto it = passIndex.find(std::string(name));
        return it == passIndex.end() ? -1 : it->second;
    }
    int resolveIndex(int r) const {
        for (int guard = 0; r >= 0 && guard < 256; ++guard) {
            const int a = static_cast<std::size_t>(r) < alias.size() ? alias[static_cast<std::size_t>(r)] : -1;
            if (a < 0) break;
            r = a;
        }
        return r;
    }
    const Texture* physical(int r) const {
        if (r < 0) return nullptr;
        const Resource& res = resources[static_cast<std::size_t>(r)];
        if (res.external) return res.tex;
        if (res.pool >= 0) return &pool[static_cast<std::size_t>(res.pool)].tex;
        return res.owned.id() ? &res.owned : nullptr;
    }
    bool isFeedbackOutput(int r) const {
        for (const Pass& p : passes)
            for (const auto& fb : p.feedbacks)
                if (findResource(fb.input) == r) return true;
        return false;
    }
    // the effective frame graph: bypass aliases from the enabled flags (execution order)
    void buildAliases(const std::vector<int>& order) {
        alias.assign(resources.size(), -1);
        for (int pi : order) {
            const Pass& p = passes[static_cast<std::size_t>(pi)];
            if (p.enabled || !p.passthrough || p.inputs.empty() || p.outputs.empty()) continue;
            const int out = findResource(p.outputs[0]);
            const int in = resolveIndex(findResource(p.inputs[0]));
            if (out >= 0 && in >= 0 && in != out) alias[static_cast<std::size_t>(out)] = in;
        }
    }
    bool attachPass(Pass& p) {
        if (p.outputs.empty()) return true;
        p.fbo.bind();
        std::vector<gl::GLenum> bufs;
        int w = 0, h = 0;
        for (std::size_t k = 0; k < p.outputs.size(); ++k) {
            const int ri = findResource(p.outputs[k]);
            const Resource& r = resources[static_cast<std::size_t>(ri)];
            const Texture* t = physical(ri);
            if (!t) { Framebuffer::unbind(); return false; }
            p.fbo.attachTexture2D(static_cast<int>(k), *t);
            bufs.push_back(gl::GL_COLOR_ATTACHMENT0 + static_cast<gl::GLenum>(k));
            if (k == 0) { w = r.w; h = r.h; }
        }
        p.fbo.setSize(w, h);
        gl::drawBuffers(static_cast<gl::GLsizei>(bufs.size()), bufs.data());
        const bool ok = p.fbo.isComplete();
        if (!ok) std::fprintf(stderr, "RenderGraph: FBO of pass '%s' incomplete (0x%x)\n", p.name.c_str(), p.fbo.status());
        Framebuffer::unbind();
        return ok;
    }
    // F48: plan + (re)allocate textures for the enabled pass set, re-attach the pass FBOs
    void replan(const std::vector<int>& order) {
        std::vector<AliasPlanResource> pr(resources.size());
        for (std::size_t r = 0; r < resources.size(); ++r) {
            const Resource& res = resources[r];
            pr[r].width = res.w;
            pr[r].height = res.h;
            pr[r].format = res.internal;
            pr[r].external = res.external;
            pr[r].persistent = res.persistent || res.hidden || isFeedbackOutput(static_cast<int>(r));
        }
        std::vector<AliasPlanPass> pp;
        for (int pi : order) {
            const Pass& p = passes[static_cast<std::size_t>(pi)];
            if (!p.enabled || !p.fn) continue;
            AliasPlanPass a;
            for (const std::string& in : p.inputs) {
                if (p.feedback && std::find(p.outputs.begin(), p.outputs.end(), in) != p.outputs.end()) continue;
                a.reads.push_back(resolveIndex(findResource(in)));
            }
            for (const std::string& out : p.outputs) a.writes.push_back(findResource(out));
            pp.push_back(std::move(a));
        }
        const AliasPlan plan = planTransientAliasing(pr, pp);
        // pool: one texture per slot (reuse matching textures, drop the rest)
        std::vector<PoolTex> next(static_cast<std::size_t>(plan.slotCount()));
        std::vector<char> taken(pool.size(), 0);
        for (int s = 0; s < plan.slotCount(); ++s) {
            const Resource& o = resources[static_cast<std::size_t>(plan.slotOwner[static_cast<std::size_t>(s)])];
            PoolTex& nt = next[static_cast<std::size_t>(s)];
            nt.w = o.w;
            nt.h = o.h;
            nt.internal = o.internal;
            for (std::size_t k = 0; k < pool.size(); ++k)
                if (!taken[k] && pool[k].w == o.w && pool[k].h == o.h && pool[k].internal == o.internal) {
                    nt.tex = std::move(pool[k].tex);
                    taken[k] = 1;
                    break;
                }
            if (!nt.tex.id()) allocTexture(nt.tex, o.internal, o.w, o.h);
        }
        pool = std::move(next);
        for (std::size_t r = 0; r < resources.size(); ++r) {
            Resource& res = resources[r];
            if (res.external) continue;
            res.pool = plan.slot[r];
            if (plan.dedicated[r] || (!plan.used[r] && pr[r].persistent)) {
                if (!res.owned.id()) allocTexture(res.owned, res.internal, res.w, res.h);
            } else if (res.owned.id()) {
                res.owned = Texture(); // transient/unused: free it (no GL name)
            }
        }
        for (Pass& p : passes) {
            if (p.selfTargeted) continue;
            bool allOutputs = true;
            for (const std::string& o : p.outputs) allOutputs = allOutputs && physical(findResource(o));
            if (allOutputs) attachPass(p);
        }
        planValid = true;
    }
    void reportRead(int pass, std::string_view name) {
        if (!validate || pass < 0) return;
        const int r = findResource(name);
        if (r < 0 || resources[static_cast<std::size_t>(r)].external || resources[static_cast<std::size_t>(r)].hidden) return;
        const Pass& p = passes[static_cast<std::size_t>(pass)];
        const int rr = resolveIndex(r);
        for (const std::string& in : p.inputs) {
            const int d = findResource(in);
            if (d == r || resolveIndex(d) == rr) return;
        }
        for (const std::string& out : p.outputs)
            if (findResource(out) == r) return;
        if (undeclared.insert({pass, r}).second)
            std::fprintf(stderr, "RenderGraph: pass '%s' reads undeclared resource '%s'%s\n", p.name.c_str(),
                         std::string(name).c_str(), aliasing ? " (unsafe with aliasing)" : "");
    }
};

const Texture* RenderGraph::PassContext::texture(std::string_view name) const {
    Impl& im = *graph.impl_;
    const Impl::Pass& p = im.passes[pass];
    for (const auto& fb : p.feedbacks)
        if (fb.input == name) {
            const Impl::Resource& sc = im.resources[fb.scratch];
            return sc.owned.id() ? &sc.owned : nullptr;
        }
    im.reportRead(pass, name);
    return graph.texture(name);
}

void RenderGraph::PassContext::bindInput(int unit, std::string_view name) const {
    const Texture* t = texture(name); // feedback inputs resolve to the scratch copy
    if (!t) return;
    gl::activeTexture(gl::GL_TEXTURE0 + unit);
    gl::functions().glBindTexture(static_cast<gl::GLenum>(t->target()), t->id());
}

Framebuffer& RenderGraph::PassContext::framebuffer() { return graph.impl_->passes[pass].fbo; }

RenderGraph::RenderGraph() : impl_(std::make_unique<Impl>()) {}
RenderGraph::~RenderGraph() = default;
RenderGraph::RenderGraph(RenderGraph&&) noexcept = default;
RenderGraph& RenderGraph::operator=(RenderGraph&&) noexcept = default;

int RenderGraph::addResource(std::string name, int width, int height, gl::GLenum internalFormat) {
    Impl::Resource r;
    r.name = name;
    r.w = width;
    r.h = height;
    r.internal = internalFormat;
    impl_->resIndex[name] = static_cast<int>(impl_->resources.size());
    impl_->resources.push_back(std::move(r));
    return static_cast<int>(impl_->resources.size()) - 1;
}

int RenderGraph::addExternal(std::string name, const Texture* tex, int width, int height) {
    Impl::Resource r;
    r.name = name;
    r.external = true;
    r.tex = tex;
    r.w = width;
    r.h = height;
    impl_->resIndex[name] = static_cast<int>(impl_->resources.size());
    impl_->resources.push_back(std::move(r));
    return static_cast<int>(impl_->resources.size()) - 1;
}

int RenderGraph::addPass(std::string name, std::vector<std::string> inputs, std::vector<std::string> outputs,
                         PassFn fn, bool feedback) {
    Impl::Pass p;
    p.name = name;
    p.inputs = std::move(inputs);
    p.outputs = std::move(outputs);
    p.fn = std::move(fn);
    p.feedback = feedback;
    impl_->passIndex[name] = static_cast<int>(impl_->passes.size());
    impl_->passes.push_back(std::move(p));
    passCount_ = static_cast<int>(impl_->passes.size());
    return passCount_ - 1;
}

void RenderGraph::setPassEnabled(std::string_view name, bool enabled) {
    const int i = impl_->findPass(name);
    if (i >= 0) impl_->passes[i].enabled = enabled;
}

bool RenderGraph::passEnabled(std::string_view name) const {
    const int i = impl_->findPass(name);
    return i >= 0 && impl_->passes[i].enabled;
}

void RenderGraph::setPassThrough(std::string_view name, bool passthrough) {
    const int i = impl_->findPass(name);
    if (i >= 0) impl_->passes[i].passthrough = passthrough;
}

void RenderGraph::setPassSelfTargeted(std::string_view name, bool selfTargeted) {
    const int i = impl_->findPass(name);
    if (i < 0 || impl_->passes[i].selfTargeted == selfTargeted) return;
    impl_->passes[i].selfTargeted = selfTargeted;
    impl_->planValid = false;
}

bool RenderGraph::passSelfTargeted(std::string_view name) const {
    const int i = impl_->findPass(name);
    return i >= 0 && impl_->passes[i].selfTargeted;
}

std::string RenderGraph::resolve(std::string_view name) const {
    const int r = impl_->resolveIndex(impl_->findResource(name));
    return r >= 0 ? impl_->resources[static_cast<std::size_t>(r)].name : std::string(name);
}

void RenderGraph::setResourcePersistent(std::string_view name, bool persistent) {
    const int r = impl_->findResource(name);
    if (r >= 0 && impl_->resources[static_cast<std::size_t>(r)].persistent != persistent) {
        impl_->resources[static_cast<std::size_t>(r)].persistent = persistent;
        impl_->planValid = false;
    }
}

void RenderGraph::setAliasingEnabled(bool on) {
    if (impl_->aliasing == on) return;
    impl_->aliasing = on;
    impl_->planValid = false;
    if (!on && impl_->compiled) compile(); // back to one dedicated texture per resource
}

bool RenderGraph::aliasingEnabled() const { return impl_->aliasing; }
void RenderGraph::setValidateReads(bool on) { impl_->validate = on; }
int RenderGraph::undeclaredReadCount() const { return static_cast<int>(impl_->undeclared.size()); }

int RenderGraph::allocatedTextureCount() const {
    int n = static_cast<int>(impl_->pool.size());
    for (const Impl::Resource& r : impl_->resources)
        if (!r.external && r.owned.id()) ++n;
    return n;
}

std::size_t RenderGraph::allocatedTextureBytes() const {
    std::size_t b = 0;
    for (const Impl::PoolTex& p : impl_->pool)
        b += static_cast<std::size_t>(p.w) * static_cast<std::size_t>(p.h) * bytesPerTexel(p.internal);
    for (const Impl::Resource& r : impl_->resources)
        if (!r.external && r.owned.id())
            b += static_cast<std::size_t>(r.w) * static_cast<std::size_t>(r.h) * bytesPerTexel(r.internal);
    return b;
}

const Texture* RenderGraph::texture(std::string_view name) const {
    const int i = impl_->findResource(name);
    if (i < 0) return nullptr;
    return impl_->physical(impl_->resolveIndex(i));
}

bool RenderGraph::compile() {
    Impl& im = *impl_;
    im.compiled = false;
    // drop the hidden scratches of a previous compile (re-created below)
    // (F31 appended new scratches on every compile(), e.g. on each resize)
    im.resources.erase(std::remove_if(im.resources.begin(), im.resources.end(),
                                      [](const Impl::Resource& r) { return r.hidden; }),
                       im.resources.end());
    im.resIndex.clear();
    for (std::size_t r = 0; r < im.resources.size(); ++r) im.resIndex[im.resources[r].name] = static_cast<int>(r);
    // validate resource references and build the pure pass defs
    std::vector<GraphPassDef> defs;
    defs.reserve(im.passes.size());
    for (const Impl::Pass& p : im.passes) {
        for (const std::string& r : p.inputs)
            if (im.findResource(r) < 0) {
                std::fprintf(stderr, "RenderGraph: pass '%s' reads unknown resource '%s'\n", p.name.c_str(), r.c_str());
                return false;
            }
        for (const std::string& r : p.outputs)
            if (im.findResource(r) < 0) {
                std::fprintf(stderr, "RenderGraph: pass '%s' writes unknown resource '%s'\n", p.name.c_str(), r.c_str());
                return false;
            }
        GraphPassDef d;
        d.name = p.name;
        d.inputs = p.inputs;
        d.outputs = p.outputs;
        d.feedback = p.feedback;
        defs.push_back(std::move(d));
    }
    if (!resolvePassOrder(defs, order_)) {
        std::fprintf(stderr, "RenderGraph: dependency cycle detected\n");
        return false;
    }
    // hidden scratch resources for feedback inputs (resource read + written by one pass)
    for (Impl::Pass& p : im.passes) {
        p.feedbacks.clear();
        for (const std::string& in : p.inputs) {
            if (std::find(p.outputs.begin(), p.outputs.end(), in) == p.outputs.end()) continue;
            const int ri = im.findResource(in);
            const Impl::Resource& r = im.resources[ri];
            if (r.external) {
                std::fprintf(stderr, "RenderGraph: feedback on external resource '%s' unsupported\n", in.c_str());
                return false;
            }
            Impl::Resource sc;
            sc.name = "__scratch_" + p.name + "_" + in;
            sc.w = r.w;
            sc.h = r.h;
            sc.internal = r.internal;
            sc.hidden = true;
            im.resIndex[sc.name] = static_cast<int>(im.resources.size());
            im.resources.push_back(std::move(sc));
            Impl::Pass::Feedback fb;
            fb.input = in;
            fb.scratch = static_cast<int>(im.resources.size()) - 1;
            p.feedbacks.push_back(std::move(fb));
        }
    }
    // allocate owned resources: all of them (F31 behavior), or with aliasing only the ones
    // that are always dedicated (persistent, feedback, scratch) — the rest at replan()
    im.pool.clear();
    for (std::size_t r = 0; r < im.resources.size(); ++r) {
        Impl::Resource& res = im.resources[r];
        if (res.external) continue;
        res.pool = -1;
        const bool dedicated = res.persistent || res.hidden || im.isFeedbackOutput(static_cast<int>(r));
        if (!im.aliasing || dedicated) allocTexture(res.owned, res.internal, res.w, res.h);
        else res.owned = Texture(); // allocated by replan() when dedicated
    }
    // one FBO per pass with its outputs attached
    for (Impl::Pass& p : im.passes) {
        if (p.outputs.empty() || p.selfTargeted) continue;
        p.fbo = Framebuffer();
        p.fbo.create();
        if (!im.aliasing && !im.attachPass(p)) return false;
    }
    // blit FBOs for the feedback scratches (resource -> scratch before the pass runs)
    for (Impl::Pass& p : im.passes) {
        for (Impl::Pass::Feedback& fb : p.feedbacks) {
            const Impl::Resource& src = im.resources[im.findResource(fb.input)];
            const Impl::Resource& sc = im.resources[fb.scratch];
            fb.srcFbo = Framebuffer();
            fb.srcFbo.create();
            fb.srcFbo.bind();
            fb.srcFbo.attachTexture2D(0, src.owned);
            fb.srcFbo.setSize(src.w, src.h);
            fb.dstFbo = Framebuffer();
            fb.dstFbo.create();
            fb.dstFbo.bind();
            fb.dstFbo.attachTexture2D(0, sc.owned);
            fb.dstFbo.setSize(sc.w, sc.h);
            Framebuffer::unbind();
        }
    }
    im.alias.assign(im.resources.size(), -1);
    im.planValid = false;
    im.planSignature.clear();
    im.compiled = true;
    return true;
}

void RenderGraph::execute() {
    Impl& im = *impl_;
    // F48: effective graph of this frame — bypass aliases, then (aliasing) the texture plan
    im.buildAliases(order_);
    if (im.aliasing) {
        std::vector<char> sig(im.passes.size());
        for (std::size_t k = 0; k < im.passes.size(); ++k) sig[k] = im.passes[k].enabled ? 1 : 0;
        if (!im.planValid || sig != im.planSignature) {
            im.replan(order_);
            im.planSignature = std::move(sig);
        }
    }
    for (int pi : order_) {
        Impl::Pass& p = im.passes[pi];
        if (!p.enabled || !p.fn) continue;
        // snapshot feedback inputs into their scratch (read-write on one texture is UB)
        for (Impl::Pass::Feedback& fb : p.feedbacks) {
            const Impl::Resource& sc = im.resources[fb.scratch];
            fb.srcFbo.blitTo(fb.dstFbo, sc.w, sc.h, sc.w, sc.h, gl::GL_COLOR_BUFFER_BIT, false);
        }
        if (p.outputs.empty() || p.selfTargeted) {
            // pass without graph-owned render targets: the callback binds its own target
            // (e.g. the pipeline output, a G-buffer, shadow maps). Size = first declared
            // output, else the graph base size.
            int w = im.baseW, h = im.baseH;
            if (!p.outputs.empty()) {
                const int fo = im.findResource(p.outputs[0]);
                if (fo >= 0) {
                    w = im.resources[static_cast<std::size_t>(fo)].w;
                    h = im.resources[static_cast<std::size_t>(fo)].h;
                }
            }
            PassContext ctx{*this, pi, w, h};
            p.fn(ctx);
            continue;
        }
        const int ri = im.findResource(p.outputs[0]);
        const Impl::Resource& r = im.resources[ri];
        p.fbo.bind();
        {
            std::vector<gl::GLenum> bufs;
            for (std::size_t k = 0; k < p.outputs.size(); ++k)
                bufs.push_back(gl::GL_COLOR_ATTACHMENT0 + static_cast<gl::GLenum>(k));
            gl::drawBuffers(static_cast<gl::GLsizei>(bufs.size()), bufs.data());
        }
        gl::viewport(0, 0, r.w, r.h);
        PassContext ctx{*this, pi, r.w, r.h};
        p.fn(ctx);
        Framebuffer::unbind();
    }
}

void RenderGraph::resize(int width, int height) {
    if (width == impl_->baseW && height == impl_->baseH) return;
    impl_->baseW = width;
    impl_->baseH = height;
    for (Impl::Resource& r : impl_->resources)
        if (!r.external) {
            r.w = width;
            r.h = height;
        }
    compile(); // reallocates owned textures + FBOs (order unchanged)
}

} // namespace fuhgl::render
