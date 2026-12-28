#ifndef __EMSCRIPTEN__
#define GLAD_GL_IMPLEMENTATION
#endif
#include "gfx/device.h"

namespace zino::gfx {
bool loadGL(void* (*getProc)(const char*)) {
#ifdef __EMSCRIPTEN__
  return true;
#else
  return gladLoadGL(reinterpret_cast<GLADloadfunc>(getProc)) != 0;
#endif
}
}  // namespace zino::gfx
