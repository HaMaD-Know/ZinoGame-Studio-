// Desktop player and tool:  zino_player game.zino [--quality 0-3] [--scene NAME] [--screenshot out.png] [--frames N]
//   for pictures and tests: [--after SECONDS] plays that long before drawing, [--keys "w space"] holds keys,
//                           [--camera "x y z  atx aty atz"] fixes the camera, [--no-hud] leaves out text and buttons
//                           zino_player --header        prints zino.h
//                           zino_player --api           prints the script API as JSON
//                           zino_player --native game.zino   prints the scripts as C++ for a native build
//                           zino_player --ground game.zino   reads "x z" lines and prints the ground height at each
#include <map>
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
#include "platform/standalone.h"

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
  // an exported game carries its project inside this program
  std::string file = a.file.empty() ? "game.zino" : a.file, text = a.file.empty() ? standalone::ownGame() : "";
  const bool own = !text.empty();
  if (!own) text = readFile(file);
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

  if (!glfwInit()) { standalone::fail("No display available"); return 1; }
  std::string shot = a.get("--screenshot", "");
  glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
  glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
  glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
  glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
  if (!shot.empty()) glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
  int W = atoi(a.get("--width", "1280").c_str()), H = atoi(a.get("--height", "720").c_str());
  Json project;
  try { project = Json::parse(text); }
  catch (std::exception& e) { standalone::fail((own ? "The game" : file) + " isn't a valid project: " + e.what()); return 1; }
  if (own && shot.empty()) glfwWindowHint(GLFW_MAXIMIZED, GLFW_TRUE);
  GLFWwindow* win = glfwCreateWindow(W, H, project["name"].str("Zino game").c_str(), nullptr, nullptr);
  if (!win) { standalone::fail("This game needs a graphics card with OpenGL 4.1 or newer. Updating the graphics driver often helps."); return 1; }
  glfwMakeContextCurrent(win);
  glfwSwapInterval(shot.empty() ? 1 : 0);
  gfx::loadGL(reinterpret_cast<void* (*)(const char*)>(glfwGetProcAddress));

  static App app;
  const std::filesystem::path saveFile = own ? standalone::saveFile(project["name"].str("Zino game")) : std::filesystem::path(file + ".save");
  Json saves = Json::object();
  if (std::string s = standalone::read(saveFile); !s.empty()) try { saves = Json::parse(s); } catch (std::exception&) {}
  int errors = 0;
  standalone::Link link;
  const std::string service = project["settings"]["online"].str();
  auto online = [&](const Json& e) {
    const std::string& what = e["do"].str();
    if (what == "watched" || (service.empty() && !shot.empty())) return;  // pictures get made-up answers from --play
    if (service.empty()) {
      Json r = Json::object();
      r.set("state", "offline"); r.set("problem", "This copy of the game has no challenge server"); r.set("answer", what);
      app.world.answer(r);
      return;
    }
    if (saves["zino.player"].str().size() != 32) { saves.set("zino.player", standalone::secret()); std::ofstream(saveFile) << saves.dump(); }
    Json ask = Json::object();
    for (auto& [k, v] : e.fields()) if (k != "type") ask.set(k, v);
    ask.set("who", saves["zino.player"]);
    ask.set("from", standalone::kSystem);
    link.send(service, what, ask.dump());
  };
  auto drain = [&] {
    std::string ev = app.takeEvents();
    if (ev.empty()) return;
    Json list = Json::parse(ev);
    for (auto& e : list.items()) {
      const std::string& t = e["type"].str();
      if (t == "save") { saves.set(e["key"].str(), e["value"]); std::ofstream(saveFile) << saves.dump(); }
      else if (t == "online") online(e);
      else if (t == "log") { (e["kind"].str() == "error" ? std::cerr : std::cout) << e["text"].str() << std::endl; errors += e["kind"].str() == "error"; }
      else if (t == "scriptError" || (t == "shader" && !e["error"].str().empty())) { std::cerr << t << " " << e["script"].str() << ":" << e["line"].integer() << " " << e["text"].str() << e["error"].str() << std::endl; errors++; }
    }
  };
  app.init(atoi(a.get("--quality", "2").c_str()));
  if (!shot.empty()) app.autoScale = false;
  app.world.drawTyping = true;
  for (auto& [k, v] : saves.fields()) if (v.isNumber()) app.world.saved[k] = v.num();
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
  if (const Json& set = project["settings"]; !set["music"].str().empty()) {
    Json m = Json::object();
    m.set("cmd", "music"); m.set("name", set["music"]); m.set("volume", set["musicVolume"].num(0.5));
    app.command(m.dump());
  }

  if (a.has("--no-hud")) app.hud = false;
  if (a.has("--rays")) app.world.env.rays = float(atof(a.get("--rays", "1").c_str()));
  std::istringstream keys(a.get("--keys", "")), cam(a.get("--camera", ""));
  for (std::string k; keys >> k;) app.key(k, true);
  // --play "1 press enter; 2 tap 640 300; 2.5 touch 640 300; 3 drive 0.9; 4 online {...}": what to do and when, for tests
  std::multimap<float, std::string> acts;
  for (std::string rest = a.get("--play", ""); !rest.empty();) {
    size_t e = rest.find(';');
    std::istringstream one(rest.substr(0, e));
    float at;
    std::string what;
    if (one >> at && std::getline(one, what)) acts.emplace(at, what);
    rest = e == std::string::npos ? "" : rest.substr(e + 1);
  }
  auto act = [&](const std::string& what) {
    std::istringstream in(what);
    std::string verb, key;
    float x = 0, y = 0;
    in >> verb;
    if (verb == "press") { in >> key; app.key(key, true); app.world.update(1 / 60.f); app.key(key, false); }
    else if (verb == "hold" || verb == "release") { in >> key; app.key(key, verb == "hold"); }
    else if (verb == "tap" || verb == "touch") {
      in >> x >> y;
      float k = float(app.renderer.height()) / 720;
      app.controls.pointer = {x * k, y * k};
      app.controls.touch = app.world.input.touch = verb == "touch";
      app.world.input.at = {x, y};
      app.world.input.tapped = true;
    } else if (verb == "online") app.world.answer(Json::parse(what.substr(what.find('{'))));  // a made-up answer of the online service
    else if (verb == "drive") { in >> x; if (Obj* p = app.world.get(app.world.playerId)) if (p->ride) p->ride->pilot = x; }
  };
  app.world.screen = {float(app.renderer.width()), float(app.renderer.height())};
  app.world.measure = [](const std::string& t, float px) { return app.renderer.font().measure(t, px); };
  for (int i = 0, n = int(atof(a.get("--after", "0").c_str()) * 60); i < n; i++) {
    while (!acts.empty() && acts.begin()->first * 60 <= float(i)) { act(acts.begin()->second); acts.erase(acts.begin()); }
    app.world.update(1 / 60.f);
    if (!app.world.nextScene.empty()) { app.world.openScene(app.world.nextScene); app.world.nextScene.clear(); app.world.play(); }
  }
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

  // positions on the window in pixels; only some systems count them differently
  static auto pixel = [](GLFWwindow* w, double x, double y) {
    int ww, wh, fw, fh;
    glfwGetWindowSize(w, &ww, &wh);
    glfwGetFramebufferSize(w, &fw, &fh);
    return Vec2{float(x * fw / std::max(1, ww)), float(y * fh / std::max(1, wh))};
  };
  static bool locked = false, alone = own;
  static double lastX = 0, lastY = 0;
  glfwSetKeyCallback(win, [](GLFWwindow* w, int k, int, int act, int) {
    if (app.world.typing.on) {
      std::string s = app.world.typing.text;
      if (act == GLFW_RELEASE) return;
      if (k == GLFW_KEY_BACKSPACE && !s.empty()) {  // one letter can be several bytes
        while (s.size() > 1 && (s.back() & 0xC0) == 0x80) s.pop_back();
        s.pop_back();
        app.world.typed(s, false);
      }
      if (k == GLFW_KEY_ENTER || k == GLFW_KEY_KP_ENTER) app.world.typed(s, true);
      if (k == GLFW_KEY_ESCAPE) app.world.typed("", true);
      return;
    }
    if (act == GLFW_REPEAT) return;
    if (k == GLFW_KEY_F11 && act == GLFW_PRESS) {  // the whole screen and back
      static int x, y, ww, wh;
      if (glfwGetWindowMonitor(w)) glfwSetWindowMonitor(w, nullptr, x, y, ww, wh, 0);
      else {
        glfwGetWindowPos(w, &x, &y);
        glfwGetWindowSize(w, &ww, &wh);
        GLFWmonitor* m = glfwGetPrimaryMonitor();
        if (const GLFWvidmode* v = m ? glfwGetVideoMode(m) : nullptr) glfwSetWindowMonitor(w, m, 0, 0, v->width, v->height, v->refreshRate);
      }
      return;
    }
    if (k == GLFW_KEY_ESCAPE && act == GLFW_PRESS && alone && locked) { locked = false; glfwSetInputMode(w, GLFW_CURSOR, GLFW_CURSOR_NORMAL); }
    if (k == GLFW_KEY_ESCAPE && act == GLFW_PRESS && !alone) { if (locked) { locked = false; glfwSetInputMode(w, GLFW_CURSOR, GLFW_CURSOR_NORMAL); } else glfwSetWindowShouldClose(w, 1); return; }
    std::string n = keyName(k);
    if (!n.empty()) app.key(n, act == GLFW_PRESS);
  });
  glfwSetCharCallback(win, [](GLFWwindow*, unsigned c) {
    auto& t = app.world.typing;
    if (!t.on || c < 32) return;
    std::string s = t.text, one;
    if (c < 0x80) one += char(c);
    else if (c < 0x800) { one += char(0xC0 | c >> 6); one += char(0x80 | (c & 63)); }
    else if (c < 0x10000) { one += char(0xE0 | c >> 12); one += char(0x80 | (c >> 6 & 63)); one += char(0x80 | (c & 63)); }
    else return;
    if (std::count_if(s.begin(), s.end(), [](char x) { return (x & 0xC0) != 0x80; }) < t.most) app.world.typed(s + one, false);
  });
  glfwSetMouseButtonCallback(win, [](GLFWwindow* w, int b, int act, int mods) {
    double x, y;
    glfwGetCursorPos(w, &x, &y);
    Vec2 p = pixel(w, x, y);
    if (act == GLFW_PRESS && app.wantsMouse() && !locked) { locked = true; glfwSetInputMode(w, GLFW_CURSOR, GLFW_CURSOR_DISABLED); glfwGetCursorPos(w, &lastX, &lastY); return; }
    app.pointer(act == GLFW_PRESS ? App::Down : App::Up, 0, p.x, p.y, b == GLFW_MOUSE_BUTTON_RIGHT ? 2 : b == GLFW_MOUSE_BUTTON_MIDDLE ? 1 : 0, false, mods & GLFW_MOD_SHIFT);
  });
  glfwSetCursorPosCallback(win, [](GLFWwindow* w, double x, double y) {
    Vec2 p = pixel(w, x, y);
    if (locked) { app.look(float(x - lastX), float(y - lastY)); lastX = x; lastY = y; }
    else app.pointer(App::Move, 0, p.x, p.y, 0, false, false);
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
      static const char* names[] = {"space", "e", "f", "shift", "c", "n", "escape", "up", "right", "down", "left"};
      static bool was[11];
      auto on = [&](int b) { return pad.buttons[b] == GLFW_PRESS; };
      const bool now[11] = {on(0), on(1), on(2), on(3), on(4), on(5), on(GLFW_GAMEPAD_BUTTON_START), on(GLFW_GAMEPAD_BUTTON_DPAD_UP) || pad.axes[GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER] > -0.4f, on(GLFW_GAMEPAD_BUTTON_DPAD_RIGHT),
                            on(GLFW_GAMEPAD_BUTTON_DPAD_DOWN) || pad.axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER] > -0.4f, on(GLFW_GAMEPAD_BUTTON_DPAD_LEFT)};
      for (int i = 0; i < 11; i++) { if (now[i] != was[i]) app.key(names[i], now[i]); was[i] = now[i]; }
    }
    double now = glfwGetTime();
    app.frame(shot.empty() ? float(now - last) : 1 / 60.f);
    last = now;
    drain();
    for (standalone::Link::Reply r; link.take(r);) {
      Json j = Json::object();
      try { j = Json::parse(r.text); } catch (std::exception&) {}
      if (!j.isObject() || r.status != 200) {
        std::string why = j.isObject() ? j["problem"].str() : "";
        j = Json::object();
        j.set("state", "offline"); j.set("attempt", ""); j.set("problem", !why.empty() ? why : "No connection to the challenge");
      }
      j.set("answer", r.what);
      app.world.answer(j);
    }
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
