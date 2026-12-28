// WebAssembly entry points. The page owns the canvas, the clock and the audio node.
#include <emscripten/emscripten.h>
#include <emscripten/html5.h>
#include "core/log.h"
#include "runtime/app.h"

using namespace zino;
static App* app;
static std::string result;
static const char* give(std::string s) { result = std::move(s); return result.c_str(); }
template <class F> static const char* guard(F f) {
  try { return f(); }
  catch (std::exception& e) { logError("%s", e.what()); return ""; }
}
#define API extern "C" EMSCRIPTEN_KEEPALIVE

API int zino_init(const char* canvas, int quality) {
  EmscriptenWebGLContextAttributes a;
  emscripten_webgl_init_context_attributes(&a);
  a.majorVersion = 2;
  a.alpha = a.antialias = a.depth = a.stencil = false;
  a.powerPreference = EM_WEBGL_POWER_PREFERENCE_HIGH_PERFORMANCE;
  auto ctx = emscripten_webgl_create_context(canvas, &a);
  if (ctx <= 0 || emscripten_webgl_make_context_current(ctx) != EMSCRIPTEN_RESULT_SUCCESS) return 1;
  if (!emscripten_webgl_enable_extension(ctx, "EXT_color_buffer_float")) return 2;
  emscripten_webgl_enable_extension(ctx, "OES_texture_float_linear");
  emscripten_webgl_enable_extension(ctx, "EXT_texture_filter_anisotropic");
  if (!app) app = new App();
  try { app->init(quality); }
  catch (std::exception& e) { logError("%s", e.what()); return 3; }
  return 0;
}
/// Scripts and docs only, for pages without WebGL.
API void zino_create() { if (!app) app = new App(); }
// A page may report its size or a key press before the engine is running.
API void zino_resize(int w, int h, float dpr) { if (app) app->resize(w, h, dpr); }
API void zino_frame(float dt) { guard([&] { app->frame(dt); return ""; }); }
API void zino_load(const char* json) { guard([&] { app->load(json); return ""; }); }
API void zino_play() { guard([] { app->play(); return ""; }); }
API void zino_stop() { guard([] { app->stop(); return ""; }); }
API const char* zino_command(const char* json) { return guard([&] { return give(app->command(json)); }); }
API const char* zino_events() { return give(app->takeEvents()); }
API void zino_pointer(int type, int id, float x, float y, int button, int touch, int add) { guard([&] { app->pointer(App::Pointer(type), id, x, y, button, touch != 0, add != 0); return ""; }); }
API void zino_look(float dx, float dy) { if (app) app->look(dx, dy); }
API void zino_wheel(float dx, float dy, int zoom) { app->wheel(dx, dy, zoom != 0); }
API void zino_key(const char* name, int down) { if (app) app->key(name, down != 0); }
API void zino_gamepad(float lx, float ly, float rx, float ry) { app->gamepad(lx, ly, rx, ry); }
API void zino_blur() { if (app) app->blur(); }
API void zino_quality(int q) { app->setQuality(q); }
API int zino_wants_mouse() { return app->wantsMouse(); }
API void zino_asset(const char* id, const char* type, const uint8_t* data, int size) { guard([&] { app->world.assets.add(id, type, data, size_t(size)); app->view.forgetAsset(id); return ""; }); }
API void zino_sample(const char* id, const float* mono, int n, int rate) { app->audio.addSample(id, std::vector<float>(mono, mono + n), rate); }
API void zino_audio(float* out, int frames) { app->audio.mix(out, frames); }
API const char* zino_api() { return give(app->world.api().json()); }
API const char* zino_header() { return give(app->world.api().header()); }
int main() { return 0; }
