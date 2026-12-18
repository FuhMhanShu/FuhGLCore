// Direct (statically linked) WebGL entry point for the indirect-call measurement in main.cpp.
// Kept in its own translation unit so the GLES headers do not meet FuhGLCore's own GL types.
#include <GLES3/gl3.h>

void webEffectsDirectUniform1f(int location, float value) { glUniform1f(location, value); }
