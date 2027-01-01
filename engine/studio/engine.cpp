#include "studio/engine.h"
#include <glad/gl.h>
#include <GLFW/glfw3.h>
#include <chrono>
#include <cstring>
#include "core/log.h"
#include "runtime/app.h"
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#endif
#include "miniaudio.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace zino::studio {

static double seconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

/// The hidden picture and the way out of the graphics card. Two buffers, so a slow card can draw while the last picture travels.
struct Engine::Gpu {
  GLuint fbo = 0, color = 0, pbo[2] = {0, 0};
  int w = 0, h = 0, k = 0, count = 0;
  bool have = false, behind = false;
  double cost = 0;
  std::vector<uint8_t> copy[2];
  void size(int nw, int nh) {
    if (nw == w && nh == h) return;
    w = nw; h = nh; have = false;
    if (!fbo) { glGenFramebuffers(1, &fbo); glGenTextures(1, &color); glGenBuffers(2, pbo); }
    glBindTexture(GL_TEXTURE_2D, color);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    for (GLuint b : pbo) { glBindBuffer(GL_PIXEL_PACK_BUFFER, b); glBufferData(GL_PIXEL_PACK_BUFFER, GLsizeiptr(w) * h * 4, nullptr, GL_STREAM_READ); }
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    gfx::setBackbuffer(fbo);
  }
  void grab(uint8_t* out, bool now) {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, pbo[k]);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadPixels(0, 0, w, h, GL_BGRA, GL_UNSIGNED_BYTE, nullptr);
    if (!now && behind && have) { glFlush(); glBindBuffer(GL_PIXEL_PACK_BUFFER, pbo[1 - k]); }
    if (void* p = glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, GLsizeiptr(w) * h * 4, GL_MAP_READ_BIT)) {
      memcpy(out, p, size_t(w) * size_t(h) * 4);
      glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
    }
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    k = 1 - k;
    have = true;
  }
};

Engine::Engine() = default;
Engine::~Engine() {
  { std::lock_guard g(m_); quit_ = true; }
  todo_.notify_all();
  if (thread_.joinable()) thread_.join();
}

std::string Engine::start(int quality) {
  if (!glfwInit()) return "The graphics system could not start";
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
  glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
  window_ = glfwCreateWindow(64, 64, "Zino engine", nullptr, nullptr);
  glfwDefaultWindowHints();
  if (!window_) return "The engine needs a graphics card with OpenGL 4.1 or newer";
  std::string problem;
  thread_ = std::thread([this, quality, &problem] { run(quality, problem); });
  std::unique_lock g(m_);
  done_.wait(g, [&] { return ready_ || quit_; });
  return problem;
}

void Engine::run(int quality, std::string& problem) {
  auto fail = [&](const std::string& why) { problem = why; { std::lock_guard g(m_); quit_ = true; } done_.notify_all(); };
  glfwMakeContextCurrent(window_);
  glfwSwapInterval(0);
  if (!gfx::loadGL(reinterpret_cast<void* (*)(const char*)>(glfwGetProcAddress))) return fail("The graphics driver could not be used");
  try {
    renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    app_ = std::make_unique<App>();
    gpu_ = std::make_unique<Gpu>();
    gpu_->size(64, 64);
    app_->init(quality);
    app_->resize(64, 64, 1);
  } catch (std::exception& e) { return fail(std::string("The graphics driver could not start the engine: ") + e.what()); }
  { std::lock_guard g(m_); ready_ = true; }
  done_.notify_all();
  for (;;) {
    Job* j;
    {
      std::unique_lock g(m_);
      todo_.wait(g, [&] { return quit_ || !jobs_.empty(); });
      if (quit_) break;
      j = jobs_.front();
      jobs_.pop_front();
    }
    try { j->out = (*j->f)(); }
    catch (std::exception& e) { logError("%s", e.what()); j->error = e.what(); }
    { std::lock_guard g(m_); j->done = true; }
    done_.notify_all();
  }
  if (device_) { ma_device_uninit(static_cast<ma_device*>(device_)); delete static_cast<ma_device*>(device_); }
  app_.reset();
  glfwMakeContextCurrent(nullptr);
}

void Engine::sound(bool on) {
  if (!device_ && on) {
    auto* d = new ma_device;
    ma_device_config c = ma_device_config_init(ma_device_type_playback);
    c.playback.format = ma_format_f32;
    c.playback.channels = 2;
    c.sampleRate = 48000;
    c.pUserData = app_.get();
    c.dataCallback = [](ma_device* dev, void* out, const void*, ma_uint32 n) { static_cast<App*>(dev->pUserData)->audio.mix(static_cast<float*>(out), int(n)); };
    if (ma_device_init(nullptr, &c, d) != MA_SUCCESS) { delete d; return; }  // no sound card: play on in silence
    device_ = d;
  }
  if (!device_ || on == sounding_) return;
  sounding_ = on;
  if (on) ma_device_start(static_cast<ma_device*>(device_));
  else ma_device_stop(static_cast<ma_device*>(device_));
}

/// One thing that happened in the page since its last message.
void Engine::input(const Json& i) {
  const std::string& t = i.at(0).str();
  auto n = [&](size_t k) { return i.at(k).num(); };
  if (t == "c") app_->command(i.at(1).dump());
  else if (t == "p") app_->pointer(App::Pointer(i.at(1).integer()), i.at(2).integer(), n(3), n(4), i.at(5).integer(), n(6) != 0, n(7) != 0);
  else if (t == "l") app_->look(n(1), n(2));
  else if (t == "w") app_->wheel(n(1), n(2), n(3) != 0);
  else if (t == "k") app_->key(i.at(1).str(), n(2) != 0);
  else if (t == "g") app_->gamepad(n(1), n(2), n(3), n(4));
  else if (t == "b") app_->blur();
  else if (t == "r") { gpu_->size(std::clamp(i.at(1).integer(), 16, 8192), std::clamp(i.at(2).integer(), 16, 8192)); app_->resize(gpu_->w, gpu_->h, n(3)); }
  else if (t == "q") app_->setQuality(i.at(1).integer());
  else if (t == "play") app_->play();
  else if (t == "stop") app_->stop();
  else if (t == "a") sound(n(1) != 0);
}

/// Draws one picture. The answer says where it is: in the shared memory (s is 0 or 1) or behind the answer (s is -1).
std::string Engine::frame(const Json& head, bool now, bool useShared) {
  const double t0 = seconds();
  app_->frame(head["dt"].num(1 / 60.f));
  Gpu& g = *gpu_;
  const size_t bytes = size_t(g.w) * size_t(g.h) * 4;
  uint8_t* memory = useShared && bytes <= shared.each ? shared.data.load() : nullptr;
  const int slot = g.count & 1;
  if (!memory) g.copy[slot].resize(bytes);
  // a fast card's picture goes out at once; a slow one works on the next while the last one is on its way
  const bool sync = now || g.count % 300 < 4;
  g.grab(memory ? memory + size_t(slot) * shared.each : g.copy[slot].data(), sync || !g.behind);
  if (sync || !g.behind) {
    g.cost = g.count ? g.cost * 0.8 + (seconds() - t0) * 0.2 : 0;
    g.behind = g.cost > 0.011;
  }
  g.count++;
  std::string e = app_->takeEvents();
  return "{\"s\":" + std::string(memory ? std::to_string(slot) : "-1") + ",\"w\":" + std::to_string(g.w) + ",\"h\":" + std::to_string(g.h) + ",\"m\":" + (app_->wantsMouse() ? "1" : "0") + ",\"e\":" + (e.empty() ? "[]" : e) + "}";
}

Reply Engine::work(Request& q) {
  size_t cut = q.body.find('\n');
  const Json head = Json::parse(std::string_view(q.body).substr(0, cut));
  const std::string_view rest = cut == std::string::npos ? "" : std::string_view(q.body).substr(cut + 1);
  const std::string& op = head["op"].str();
  const long n = long(head["n"].num());
  Reply r;
  int slot = -1;
  const std::function<std::string()> f = [&]() -> std::string {
    for (auto& i : head["i"].items()) try { input(i); } catch (std::exception& e) { logError("%s", e.what()); }
    if (op == "frame") {
      std::string s = frame(head, head["now"].boolean(), head["shared"].boolean());
      if (s.rfind("{\"s\":-1", 0) == 0) slot = (gpu_->count - 1) & 1;
      return s;
    }
    if (op == "command") return app_->command(std::string(rest));
    if (op == "load") { app_->load(std::string(rest)); return ""; }
    if (op == "events") return app_->takeEvents();
    if (op == "api") return app_->world.api().json();
    if (op == "header") return app_->world.api().header();
    if (op == "asset") { app_->world.assets.add(head["id"].str(), head["type"].str(), reinterpret_cast<const uint8_t*>(rest.data()), rest.size()); app_->view.forgetAsset(head["id"].str()); return ""; }
    if (op == "sample") { std::vector<float> v(rest.size() / 4); memcpy(v.data(), rest.data(), v.size() * 4); app_->audio.addSample(head["id"].str(), std::move(v), int(head["rate"].num())); return ""; }
    if (op == "hello") { if (app_->playing()) app_->stop(); app_->blur(); app_->hud = true; app_->command("{\"cmd\":\"photo\",\"on\":false}"); app_->takeEvents(); return ""; }
    return "";
  };
  {  // a message that overtook an earlier one on another connection waits for it
    std::unique_lock g(order_);
    if (op == "hello") next_ = n;
    else turn_.wait_for(g, std::chrono::milliseconds(400), [&] { return next_ >= n; });
    next_ = std::max(next_, n + 1);
    Job j{&f, {}, {}};
    {
      std::lock_guard k(m_);
      if (quit_) { r.status = 500; return r; }
      jobs_.push_back(&j);
    }
    g.unlock();
    turn_.notify_all();
    todo_.notify_one();
    std::unique_lock k(m_);
    done_.wait(k, [&] { return j.done || quit_; });
    r.data = std::move(j.out);
  }
  if (slot >= 0) {
    r.data += "\n";
    r.type = "application/octet-stream";
    r.more = reinterpret_cast<const char*>(gpu_->copy[slot].data());
    r.moreSize = gpu_->copy[slot].size();
  } else r.type = "application/json;charset=utf-8";
  return r;
}
}  // namespace zino::studio
