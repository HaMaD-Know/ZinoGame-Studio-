// Desktop player and tool:  zino_player game.zino [--quality 0-3] [--scene NAME] [--screenshot out.png] [--frames N]
//   for pictures and tests: [--after SECONDS] plays that long before drawing, [--keys "w space"] holds keys,
//                           [--camera "x y z  atx aty atz"] fixes the camera, [--no-hud] leaves out text and buttons
//                           zino_player --header        prints zino.h
//                           zino_player --api           prints the script API as JSON
//                           zino_player --native game.zino   prints the scripts as C++ for a native build
//                           zino_player --ground game.zino   reads "x z" lines and prints the ground height at each
#include <glad/gl.h>
#include <GLFW/glfw3.h>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include "runtime/app.h"
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#endif
#define MINIAUDIO_IMPLEMENTATION
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#include "miniaudio.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#include "platform/args.h"

using namespace zino;

static std::string keyName(int k) {
  if (k >= GLFW_KEY_A && k <= GLFW_KEY_Z) return std::string(1, char('a' + k - GLFW_KEY_A));
  if (k >= GLFW_KEY_0 && k <= GLFW_KEY_9) return std::string(1, char('0' + k - GLFW_KEY_0));
  switch (k) {
    case GLFW_KEY_SPACE: return "space";
    case GLFW_KEY_ENTER: return "enter";
    case GLFW_KEY_ESCAPE: return "escape";
    case GLFW_KEY_TAB: return "tab";
    case GLFW_KEY_LEFT: return "left";
    case GLFW_KEY_RIGHT: return "right";
    case GLFW_KEY_UP: return "up";
    case GLFW_KEY_DOWN: return "down";
    case GLFW_KEY_LEFT_SHIFT: case GLFW_KEY_RIGHT_SHIFT: return "shift";
    case GLFW_KEY_LEFT_CONTROL: case GLFW_KEY_RIGHT_CONTROL: return "ctrl";
    case GLFW_KEY_LEFT_ALT: case GLFW_KEY_RIGHT_ALT: return "alt";
  }
  return "";
}

int main(int argc, char** argv) {
  Args a(argc, argv);
  if (a.has("--header") || a.has("--api")) {
    script::Api api;
    World::buildApi(api);
    std::cout << (a.has("--header") ? api.header() : api.json());
    return 0;
  }
  std::string file = a.file.empty() ? "game.zino" : a.file, text = readFile(file);
  if (text.empty()) { std::cerr << "Can't open " << file << "\nUsage: zino_player game.zino [--quality 0-3] [--scene NAME] [--screenshot out.png] [--frames N]\n"; return 1; }
  if (a.has("--native")) {
    script::Api api;
    World::buildApi(api);
    std::vector<std::string> problems;
    std::string src = nativeSource(Json::parse(text), api, problems);
    for (auto& p : problems) std::cerr << p << "\n";
    std::cout << src;
    return problems.empty() ? 0 : 1;
  }
  if (a.has("--ground")) {
    World w;
    w.loadProject(Json::parse(text));
    for (float x, z; std::cin >> x >> z;) std::cout << w.groundHeight(x, z) << "\n";
    return 0;
  }

  if (!glfwInit()) { std::cerr << "No display available\n"; return 1; }
  std::string shot = a.get("--screenshot", "");
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
  if (!shot.empty()) glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
  int W = atoi(a.get("--width", "1280").c_str()), H = atoi(a.get("--height", "720").c_str());
  Json project;
  try { project = Json::parse(text); }
  catch (std::exception& e) { std::cerr << file << " isn't a valid project: " << e.what() << "\n"; return 1; }
  GLFWwindow* win = glfwCreateWindow(W, H, project["name"].str("Zino game").c_str(), nullptr, nullptr);
  if (!win) { std::cerr << "This computer needs OpenGL 4.1 or newer\n"; return 1; }
  glfwMakeContextCurrent(win);
  glfwSwapInterval(shot.empty() ? 1 : 0);
  gfx::loadGL(reinterpret_cast<void* (*)(const char*)>(glfwGetProcAddress));

  static App app;
  std::string saveFile = file + ".save";
  Json saves = Json::object();
  if (std::string s = readFile(saveFile); !s.empty()) try { saves = Json::parse(s); } catch (std::exception&) {}
  int errors = 0;
  auto drain = [&] {
    std::string ev = app.takeEvents();
    if (ev.empty()) return;
    Json list = Json::parse(ev);
    for (auto& e : list.items()) {
      const std::string& t = e["type"].str();
      if (t == "save") { saves.set(e["key"].str(), e["value"]); std::ofstream(saveFile) << saves.dump(); }
      else if (t == "log") { (e["kind"].str() == "error" ? std::cerr : std::cout) << e["text"].str() << std::endl; errors += e["kind"].str() == "error"; }
      else if (t == "scriptError" || (t == "shader" && !e["error"].str().empty())) { std::cerr << t << " " << e["script"].str() << ":" << e["line"].integer() << " " << e["text"].str() << e["error"].str() << std::endl; errors++; }
    }
  };
  app.init(atoi(a.get("--quality", "2").c_str()));
  if (!shot.empty()) app.autoScale = false;
  for (auto& [k, v] : saves.fields()) app.world.saved[k] = v.num();
  // project sounds are decoded here; the engine only sees samples
  for (auto& s : project["assets"].items())
    if (s["type"].str() == "sound") {
      const std::string& d = s["data"].str();
      size_t c = d.rfind(',', 200);
      auto bytes = base64Decode(std::string_view(d).substr(c == std::string::npos ? 0 : c + 1));
      ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 1, 48000);
      ma_uint64 n = 0;
      void* pcm = nullptr;
      if (ma_decode_memory(bytes.data(), bytes.size(), &cfg, &n, &pcm) == MA_SUCCESS) {
        app.audio.addSample(s["name"].str(), std::vector<float>(static_cast<float*>(pcm), static_cast<float*>(pcm) + n), 48000);
        ma_free(pcm, nullptr);
      }
    }
  app.load(text);
  if (a.has("--scene")) app.world.openScene(a.get("--scene", ""));
  if (!a.has("--edit")) app.play();

  if (a.has("--no-hud")) app.hud = false;
  if (a.has("--rays")) app.world.env.rays = float(atof(a.get("--rays", "1").c_str()));
  std::istringstream keys(a.get("--keys", "")), cam(a.get("--camera", ""));
  for (std::string k; keys >> k;) app.key(k, true);
  for (int i = int(atof(a.get("--after", "0").c_str()) * 60); i > 0; i--) app.world.update(1 / 60.f);
  if (Vec3 p, t; cam >> p.x >> p.y >> p.z >> t.x >> t.y >> t.z) {
    auto& r = app.world.rig;
    r.fixed = r.cut = true;
    r.fixedPos = p;
    r.fixedAt = t;
  }

  ma_device dev;
  bool sound = false;
  if (shot.empty()) {
    ma_device_config cfg = ma_device_config_init(ma_device_type_playback);
    cfg.playback.format = ma_format_f32;
    cfg.playback.channels = 2;
    cfg.sampleRate = 48000;
    cfg.pUserData = &app;
    cfg.dataCallback = [](ma_device* d, void* out, const void*, ma_uint32 n) { static_cast<App*>(d->pUserData)->audio.mix(static_cast<float*>(out), int(n)); };
    sound = ma_device_init(nullptr, &cfg, &dev) == MA_SUCCESS && ma_device_start(&dev) == MA_SUCCESS;
  }

  static bool locked = false;
  static double lastX = 0, lastY = 0;
  glfwSetKeyCallback(win, [](GLFWwindow* w, int k, int, int act, int) {
    if (act == GLFW_REPEAT) return;
    if (k == GLFW_KEY_ESCAPE && act == GLFW_PRESS) { if (locked) { locked = false; glfwSetInputMode(w, GLFW_CURSOR, GLFW_CURSOR_NORMAL); } else glfwSetWindowShouldClose(w, 1); return; }
    std::string n = keyName(k);
    if (!n.empty()) app.key(n, act == GLFW_PRESS);
  });
  glfwSetMouseButtonCallback(win, [](GLFWwindow* w, int b, int act, int mods) {
    double x, y;
    glfwGetCursorPos(w, &x, &y);
    float sx, sy;
    glfwGetWindowContentScale(w, &sx, &sy);
    if (act == GLFW_PRESS && app.wantsMouse() && !locked) { locked = true; glfwSetInputMode(w, GLFW_CURSOR, GLFW_CURSOR_DISABLED); glfwGetCursorPos(w, &lastX, &lastY); return; }
    app.pointer(act == GLFW_PRESS ? App::Down : App::Up, 0, float(x * sx), float(y * sy), b == GLFW_MOUSE_BUTTON_RIGHT ? 2 : b == GLFW_MOUSE_BUTTON_MIDDLE ? 1 : 0, false, mods & GLFW_MOD_SHIFT);
  });
  glfwSetCursorPosCallback(win, [](GLFWwindow* w, double x, double y) {
    float sx, sy;
    glfwGetWindowContentScale(w, &sx, &sy);
    if (locked) { app.look(float(x - lastX), float(y - lastY)); lastX = x; lastY = y; }
    else app.pointer(App::Move, 0, float(x * sx), float(y * sy), 0, false, false);
  });
  glfwSetScrollCallback(win, [](GLFWwindow*, double, double y) { app.wheel(0, float(-y) * 60, true); });
  glfwSetWindowFocusCallback(win, [](GLFWwindow*, int on) { if (!on) app.blur(); });

  if (a.has("--photo")) app.photo(true, atoi(a.get("--photo", "64").c_str()));
  int frames = atoi(a.get("--frames", shot.empty() ? "0" : "30").c_str()), rendered = 0;
  double last = glfwGetTime();
  while (!glfwWindowShouldClose(win)) {
    glfwPollEvents();
    int w, h;
    float sx, sy;
    glfwGetFramebufferSize(win, &w, &h);
    glfwGetWindowContentScale(win, &sx, &sy);
    app.resize(w, h, shot.empty() ? sx : 1);
    if (locked && !app.wantsMouse()) { locked = false; glfwSetInputMode(win, GLFW_CURSOR, GLFW_CURSOR_NORMAL); }
    GLFWgamepadstate pad;
    if (glfwJoystickIsGamepad(GLFW_JOYSTICK_1) && glfwGetGamepadState(GLFW_JOYSTICK_1, &pad)) {
      app.gamepad(pad.axes[0], pad.axes[1], pad.axes[2], pad.axes[3]);
      static bool was[4];
      static const char* names[4] = {"space", "e", "f", "shift"};
      for (int i = 0; i < 4; i++) { bool d = pad.buttons[i] == GLFW_PRESS; if (d != was[i]) app.key(names[i], d); was[i] = d; }
    }
    double now = glfwGetTime();
    app.frame(shot.empty() ? float(now - last) : 1 / 60.f);
    last = now;
    drain();
    rendered++;
    if (!shot.empty() && app.photo() ? app.photoDone() : frames && rendered >= frames) break;
    glfwSwapBuffers(win);
  }
  if (!shot.empty()) {
    int w = app.renderer.width(), h = app.renderer.height();
    std::vector<uint8_t> px(size_t(w) * size_t(h) * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    stbi_flip_vertically_on_write(1);
    stbi_write_png(shot.c_str(), w, h, 3, px.data(), w * 3);
  }
  if (sound) ma_device_uninit(&dev);
  glfwDestroyWindow(win);
  glfwTerminate();
  return errors ? 2 : 0;
}
