#pragma once

// Minimal deterministic substitute only for the rAF boundary in the native
// unit test. The browser CI compiles and exercises real Emscripten separately.
using EM_BOOL = int;
constexpr EM_BOOL EM_FALSE = 0;
using FakeAnimationCallback = EM_BOOL (*)(double, void*);
long emscripten_request_animation_frame(FakeAnimationCallback callback, void* user);
void emscripten_cancel_animation_frame(long id);
