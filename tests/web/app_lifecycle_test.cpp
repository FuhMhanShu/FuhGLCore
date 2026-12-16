#include <fuhgl/app.hpp>
#include <fuhgl/web_frame_timing.hpp>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <utility>
#if defined(__EMSCRIPTEN__)
#include <emscripten/html5.h>
#endif

using namespace fuhgl;
#define CHECK(condition) do { if (!(condition)) { std::cerr << "Failed: " #condition << " at " << __LINE__ << '\n'; std::abort(); } } while (false)

namespace {
bool failCreate = false, loseAtPoll = false;
int created = 0, destroyed = 0, polls = 0, swaps = 0;
WindowHints observedHints{};
void resetWindowFixture() { failCreate = loseAtPoll = false; created = destroyed = polls = swaps = 0; }
#if defined(__EMSCRIPTEN__)
struct Scheduled { FakeAnimationCallback callback; void* user; };
std::map<long, Scheduled> pending;
long nextId = 1;
bool failSchedule = false;
void tick(double milliseconds) {
    CHECK(pending.size() == 1);
    auto item = pending.begin()->second;
    pending.erase(pending.begin()); // one-shot, exactly like browser rAF
    CHECK(item.callback(milliseconds, item.user) == EM_FALSE);
}
#endif
} // namespace

// Fake only Window and the browser scheduling boundary. The App and actual
// FrameLoop sources are compiled unchanged in this deterministic test.
namespace fuhgl {
struct Window::Impl { bool open = false, close = false; double seconds = 0; };
Window::Window() : impl_(std::make_unique<Impl>()) {}
Window::~Window() { if (impl_) destroy(); }
Window::Window(Window&&) noexcept = default;
Window& Window::operator=(Window&&) noexcept = default;
bool Window::create(std::string_view, int, int, const WindowHints& hints) {
    destroy();
    observedHints = hints;
    if (failCreate) return false;
    ++created;
    impl_->open = true; impl_->close = false; impl_->seconds = 0;
    return true;
}
void Window::destroy() { if (impl_->open) ++destroyed; impl_->open = false; impl_->close = false; }
bool Window::isOpen() const { return impl_->open; }
bool Window::shouldClose() const { return !impl_->open || impl_->close; }
void Window::setShouldClose(bool value) { impl_->close = value; }
void Window::pollEvents() {
    ++polls;
    impl_->seconds += 1.0 / 60.0;
    if (loseAtPoll) impl_->open = false;
}
void Window::swapBuffers() { CHECK(impl_->open); ++swaps; }
double Window::time() const { return impl_->seconds; }
#if !defined(__EMSCRIPTEN__)
gl::DeviceInfo gl::queryDeviceInfo() { gl::DeviceInfo info; info.renderer = "test"; return info; }
#endif
} // namespace fuhgl

#if defined(__EMSCRIPTEN__)
long emscripten_request_animation_frame(FakeAnimationCallback callback, void* user) {
    if (failSchedule) { failSchedule = false; return 0; }
    pending.emplace(nextId, Scheduled{callback,user});
    return nextId++;
}
void emscripten_cancel_animation_frame(long id) { pending.erase(id); }
#endif

void testFrameTiming() {
    web::detail::FrameTiming pacing;
    CHECK(pacing.advance(1.0/60,30,.02f).value() == .02f);
    CHECK(!pacing.advance(1.0/60,30,0));
    CHECK(std::abs(pacing.advance(1.0/60,30,0).value()-1.f/30) < 1e-5f);
    CHECK(pacing.advance(90,0,0).value() == .25f);
    pacing.reset();
    CHECK(pacing.advance(std::numeric_limits<double>::quiet_NaN(),0,
          std::numeric_limits<float>::quiet_NaN()).value() > 0);
    CHECK(pacing.advance(.01,0,1).value() == .25f);
    pacing.reset();
    CHECK(pacing.advance(.01,1,0).has_value());
    for (int i=0;i<3;++i) CHECK(!pacing.advance(.25,1,0));
    CHECK(pacing.advance(.25,1,0).value() == .25f);
}
void testStartupAndCleanup() {
    resetWindowFixture();
    App app;
    CHECK(app.run() == 1 && created == 0);
    int init = 0, shutdown = 0;
    AppStopReason reason = AppStopReason::Requested;
    app.onInit([&](Window& window) {
        ++init;
        CHECK(window.isOpen() && app.running());
        CHECK(app.run() == 1); // reject recursive start
        return false;
    }).onRender([](Window&, float){ CHECK(false); })
      .onShutdown([&](Window& window, AppStopReason why) {
        ++shutdown; reason = why;
        CHECK(window.isOpen() && app.running());
        CHECK(app.run() == 1);
        app.requestStop(); // must not recurse into shutdown
    });
    failCreate = true;
    CHECK(app.run() == 1 && init == 0 && shutdown == 0);
    failCreate = false;
    CHECK(app.run() == 1 && init == 1 && shutdown == 1 &&
          reason == AppStopReason::InitializationFailed && !app.running() && !app.window().isOpen());
    app.onInit([&](Window&) { ++init; app.requestStop(); return true; });
    CHECK(app.run() == 0 && init == 2 && shutdown == 2 &&
          reason == AppStopReason::Requested && !app.running());
    app.requestStop(); CHECK(shutdown == 2);
}

#if defined(__EMSCRIPTEN__)
void testBrowserRun() {
    resetWindowFixture();
    App app;
    int updates = 0, renders = 0, shutdown = 0;
    AppStopReason reason = AppStopReason::Requested;
    app.setFixedDeltaTime(.02f).setMaxFps(30)
       .onUpdate([&](float dt){ CHECK(dt == .02f); ++updates; })
       .onRender([&](Window& window,float dt){CHECK(window.isOpen() && dt == .02f);++renders;})
       .onShutdown([&](Window& window, AppStopReason why){
           ++shutdown; reason = why;
           CHECK(pending.empty());
           CHECK(window.isOpen() == (why != AppStopReason::ContextLost));
       });
    CHECK(app.run() == 0 && app.running() && pending.size() == 1);
    CHECK(app.run() == 1 && updates == 0 && renders == 0);
    CHECK(app.platformProfile().kind == PlatformKind::Web && observedHints.api == GlApi::Gles &&
          observedHints.glMinor == 0);
    tick(0); tick(1000.0/60); tick(2000.0/60);
    CHECK(polls == 3 && updates == 2 && renders == 2 && swaps == 2);
    app.requestStop();
    CHECK(shutdown == 1 && !app.running() && !app.window().isOpen() && pending.empty());
    app.onUpdate([&](float){ ++updates; app.requestStop(); });
    CHECK(app.run() == 0);
    tick(50);
    CHECK(shutdown == 2 && reason == AppStopReason::Requested &&
          updates == 3 && renders == 2 && swaps == 2 && pending.empty());
    app.onUpdate({}).onRender([&](Window& window,float){++renders;window.setShouldClose(true);});
    CHECK(app.run() == 0);
    tick(80);
    CHECK(shutdown == 3 && renders == 3 && swaps == 2 && pending.empty());
    CHECK(app.run() == 0);
    loseAtPoll = true;
    tick(100);
    CHECK(shutdown == 4 && reason == AppStopReason::ContextLost && renders == 3 && pending.empty());
    loseAtPoll = false;

    failSchedule = true;
    CHECK(app.run() == 1 && shutdown == 5 && reason == AppStopReason::SchedulerFailed &&
          !app.running() && pending.empty());
    app.onRender([&](Window&,float){++renders;});
    CHECK(app.run() == 0);
    failSchedule = true;
    tick(120);
    CHECK(shutdown == 6 && reason == AppStopReason::SchedulerFailed && !app.running());

    int destructorCallback = 0;
    {
        App temporary;
        temporary.onRender([](Window&,float){CHECK(false);}).onShutdown(
            [&](Window&,AppStopReason){++destructorCallback;});
        CHECK(temporary.run() == 0 && pending.size() == 1);
    }
    CHECK(destructorCallback == 0 && pending.empty());
}
#else
void testNativeRun() {
    resetWindowFixture();
    App app;
    int updates=0, renders=0, shutdown=0;
    app.setPlatformProfile(profileFor(PlatformKind::Headless))
       .onInit([](Window& window){return window.isOpen();})
       .onUpdate([&](float dt){CHECK(dt>0);++updates;})
       .onRender([&](Window&,float){++renders;if(renders==2)app.requestStop();})
       .onShutdown([&](Window& window,AppStopReason reason){
           CHECK(window.isOpen() && reason==AppStopReason::Requested); ++shutdown;
       });
    CHECK(app.run()==0 && updates==2 && renders==2 && swaps==1 && shutdown==1 && !app.running());
    CHECK(app.window().isOpen() && app.platformProfile().kind==PlatformKind::Headless && !observedHints.vsync);
    app.onUpdate([&](float){app.requestStop();});
    CHECK(app.run()==0 && renders==2 && shutdown==2);
}
#endif
int main() {
    testFrameTiming();
    testStartupAndCleanup();
#if defined(__EMSCRIPTEN__)
    testBrowserRun();
    std::cout << "Browser App lifecycle, pacing, stop/restart, context loss and scheduling failure passed\n";
#else
    testNativeRun();
    std::cout << "Native App blocking lifecycle and profile compatibility passed\n";
#endif
}
