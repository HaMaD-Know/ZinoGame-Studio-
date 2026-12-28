#include "runtime/app.h"
#include "core/log.h"

namespace zino {

App::App() : world(&audio), view(world, renderer), editor(world, view, renderer) {
  world.onEvent = [this](const Json& j) { push(j); };
  logSink() = [this](LogLevel l, const std::string& m) {
    Json j = Json::object();
    j.set("type", "log");
    j.set("kind", l == LogLevel::Error ? "error" : l == LogLevel::Warn ? "warn" : "info");
    j.set("text", m);
    push(j);
  };
  view.onShader = [this](const std::string& id, const std::string& err) {
    Json j = Json::object();
    j.set("type", "shader");
    j.set("id", id);
    j.set("error", err);
    push(j);
  };
}
void App::push(const Json& j) {
  std::string s = j.dump();
  const std::string& t = j["type"].str();
  if (t == "transform" && !j["final"].boolean()) for (auto& e : events_) if (e.rfind("{\"type\":\"transform\",\"final\":false", 0) == 0) { e = s; return; }  // only the latest matters
  if (events_.size() < 500) events_.push_back(std::move(s));
}
std::string App::takeEvents() {
  if (events_.empty()) return "";
  std::string o = "[";
  for (auto& e : events_) o += (o.size() > 1 ? "," : "") + e;
  events_.clear();
  return o + "]";
}

void App::init(int quality) { setQuality(quality); renderer.init(); }
void App::setQuality(int level) {
  Quality q = Quality::preset(clamp(level, 0, 3));
  baseScale_ = q.scale;
  scaleCap_ = 2;
  renderer.setQuality(q);
}
void App::resize(int w, int h, float dpr) { dpr_ = std::max(0.5f, dpr); renderer.resize(w, h); }

void App::load(const std::string& text) {
  photo(false);
  world.loadProject(Json::parse(text));
  view.forgetShaders();
  for (auto& [id, d] : world.scriptErrors) {
    Json j = Json::object();
    j.set("type", "scriptError");
    j.set("script", id);
    j.set("line", d.line);
    j.set("col", d.col);
    j.set("text", d.message);
    push(j);
  }
}
void App::photo(bool on, int samples) {
  if (on == photo()) { if (on) photoMax_ = std::max(1, samples); return; }
  photoMax_ = on ? std::max(1, samples) : 0;
  photoDraw_ = true;
  photoTime_ = clamp(pace_ * 2, 0.045f, 1.f);
  float most = std::sqrt(3.2e6f / std::max(1.f, float(renderer.width()) * float(renderer.height())));
  if (on) { photoScale_ = renderer.quality().scale; renderer.setScale(std::min(1.f, most)); }
  else renderer.setScale(photoScale_);
  renderer.setPhoto(on);
}
void App::play() {
  photo(false);
  editor.cancel();
  controls.close(world);
  world.play();
}
void App::stop() {
  photo(false);
  controls.close(world);
  std::string s = world.sceneId();
  world.stop();
  world.openScene(s);
}

void App::frame(float dt) {
  float took = std::max(dt, 0.0005f);
  dt = clamp(dt, 0.0005f, 0.25f);
  fps = lerp(fps, 1 / dt, 0.05f);
  if (!photoMax_) pace_ = lerp(pace_, took, 0.3f);
  if (photoMax_) {
    if (!world.playing) editor.update(dt);
    const Camera& c = world.camera;
    if (length(c.pos - photoPos_) > 1e-4f || length(c.rot * Vec3(0.3f, 0.5f, 1) - photoRot_ * Vec3(0.3f, 0.5f, 1)) > 1e-4f) { photoPos_ = c.pos; photoRot_ = c.rot; photoDraw_ = true; renderer.restartPhoto(); }
    if (photoDone() && !photoDraw_) return;
    photoDraw_ = false;
    renderer.pacePhoto(photoTime_ / took);
    view.build(0, false);
    view.in.dt = 0.1f;  // only the exposure still moves
    view.in.cam.pos = photoPos_;
    view.in.cam.rot = photoRot_;
    view.in.selected.clear();
    view.in.lines.clear();
    view.in.tris.clear();
    view.in.ui.clear();
    view.in.pictures.clear();
    view.in.gridStep = 0;
    renderer.render(view.in);
    return;
  }
  if (autoScale) {  // trade a little sharpness for smooth motion on slower devices
    float s = renderer.quality().scale;
    slow_ = dt > 1 / 43.f ? slow_ + dt : std::max(0.f, slow_ - dt * 2);
    fast_ = dt < 1 / 54.f ? fast_ + dt : 0;
    if (slow_ > 1.2f && s > baseScale_ * 0.55f) { scaleCap_ = s * 0.93f; renderer.setScale(std::max(baseScale_ * 0.55f, s * 0.85f)); slow_ = 0; }
    else if (fast_ > 6 && s < baseScale_ * 0.99f && s * 1.12f < scaleCap_) { renderer.setScale(std::min(baseScale_, s * 1.12f)); fast_ = 0; }
  }
  bool cut = world.rig.cut;
  world.screen = {float(renderer.width()), float(renderer.height())};
  if (!world.measure) world.measure = [this](const std::string& t, float px) { return renderer.font().measure(t, px); };
  world.controlsOpen = controls.editing;
  for (int i = 0; i < 4; i++) world.ui.safe[i] = world.playing ? controls.safe[i] : 0;
  if (world.playing) {
    world.input.touch = controls.touch;
    world.input.at = controls.pointer * (720.f / std::max(1.f, world.screen.y));
    if (world.hud.openTouch) { world.hud.openTouch = false; controls.open(world); }
    controls.layout(world, renderer.width(), renderer.height(), dpr_, dt);
    world.input.pointer = view.ray(wantsMouse() && !controls.touch ? float(renderer.width()) / 2 : controls.pointer.x, wantsMouse() && !controls.touch ? float(renderer.height()) / 2 : controls.pointer.y);
    if (!controls.editing) world.update(dt);
  } else {
    world.update(dt);
    editor.update(dt);
  }
  audio.setListener(world.camera.pos, world.camera.rot * Vec3(1, 0, 0));
  bool edit = !world.playing && !clean_;
  view.build(dt, edit);
  view.in.cameraCut = cut && world.playing;
  if (edit) editor.overlay(dpr_);
  if (hud) view.hud(controls, dpr_, dt);
  if (hud && wantsMouse() && !controls.touch && !world.ended) uiBox(view.in.ui, float(renderer.width()) / 2 - 2.5f * dpr_, float(renderer.height()) / 2 - 2.5f * dpr_, 5 * dpr_, 5 * dpr_, 2.5f * dpr_, {1, 1, 1, 0.85f}, renderer.width(), renderer.height());
  if (edit) view.in.selected = editor.selected; else view.in.selected.clear();
  renderer.render(view.in);
}

bool App::wantsMouse() const { return !world.ended && !world.ui.modal() && world.firstPerson(); }
void App::pointer(Pointer t, int id, float x, float y, int button, bool touch, bool add) {
  if (photoMax_ && world.playing) return;
  if (world.playing) {
    if (t == Down) controls.down(world, id, x, y, touch, dpr_, renderer.width(), renderer.height());
    else if (t == Move) controls.move(world, id, x, y, dpr_);
    else controls.up(world, id, x, y, dpr_);
  } else {
    if (t == Down) editor.down(id, x, y, button, touch, add);
    else if (t == Move) editor.move(id, x, y);
    else if (t == Up) editor.up(id, x, y);
    else editor.cancel();
  }
}
void App::look(float dx, float dy) { if (world.playing) world.input.look += {dx * 0.13f, dy * 0.13f}; }
void App::wheel(float dx, float dy, bool zoom) { if (world.playing) world.input.zoom += dy * 0.01f; else editor.wheel(dx, dy, zoom); }
void App::key(const std::string& n, bool down) {
  if (world.playing) {
    if (world.typing.on && down) return;
    if (controls.editing) { if (down && (n == "escape" || n == "enter")) controls.close(world); return; }
    if (down) controls.touch = false;
    if (world.ui.key(world, n, down)) return;
    if (down) { if (!world.input.down.count(n)) world.input.pressed.insert(n); world.input.down.insert(n); if (world.ended && !world.ui.endsGame(world) && (n == "enter" || n == "space")) world.restart(); }
    else world.input.down.erase(n);
  } else if (down) editor.keys.insert(n); else editor.keys.erase(n);
}
void App::gamepad(float lx, float ly, float rx, float ry) {
  if (!world.playing) return;
  auto dead = [](float v) { return std::fabs(v) < 0.18f ? 0.f : (v - std::copysign(0.18f, v)) / 0.82f; };
  Vec2 l{dead(lx), -dead(ly)};
  if (length(l) > 0 && !controls.editing) controls.touch = false;
  if (world.ui.modal() && !controls.editing) {  // the stick chooses in menus
    bool on = std::max(std::fabs(l.x), std::fabs(l.y)) > (padStep_ ? 0.3f : 0.55f);
    if (on && !padStep_) key(std::fabs(l.x) > std::fabs(l.y) ? (l.x > 0 ? "right" : "left") : l.y > 0 ? "up" : "down", true);
    padStep_ = on;
    world.input.stick = {};
    return;
  }
  padStep_ = false;
  if (!controls.touch && (length(l) > 0 || pad_)) world.input.stick = l;
  pad_ = length(l) > 0;
  world.input.look += {dead(rx) * 2.6f, dead(ry) * 1.9f};
}
void App::blur() { controls.cancel(world); editor.cancel(); }

std::vector<uint32_t> App::ids(const Json& j) const { std::vector<uint32_t> r; for (auto& i : j.items()) r.push_back(uint32_t(i.num())); return r; }
std::string App::command(const std::string& text) {
  Json j = Json::parse(text);
  const std::string& c = j["cmd"].str();
  if (photoMax_ && (c == "objects" || c == "remove" || c == "env" || c == "scene" || c == "preview" || c == "shader")) { renderer.restartPhoto(); photoDraw_ = true; }
  if (c == "photo") { if (j.has("on")) photo(j["on"].boolean(), int(j["samples"].num(256))); photoDraw_ = true; }  // without "on": draw it again, to save it
  else if (c == "screens") {  // the UI tab: what it shows, and "replay" for the opening animation
    if (j.has("screens")) world.ui.load(j["screens"]);
    world.ui.preview = j["show"].str("");
    world.ui.previewAt = j["replay"].boolean() ? world.clock : -1e9;
  } else if (c == "clean") clean_ = j["on"].boolean();  // the editor's lines stay out of thumbnails and icons
  else if (c == "objects") { world.holdPreview(); for (auto& o : j["items"].items()) world.applyJson(o); world.showPreview(); }
  else if (c == "remove") { world.holdPreview(); for (uint32_t id : ids(j["ids"])) world.remove(id); world.showPreview(); }
  else if (c == "preview") {  // one moment of an animation clip; no id ends it
    uint32_t id = uint32_t(j["id"].num());
    world.preview(id, j.has("clip") ? &j["clip"] : nullptr, j["time"].num());
    view.posing = id && j["limbs"].boolean() ? id : 0;
    editor.bone = j["bone"].str("");
  } else if (c == "sample") {  // what a track says at a moment, or white/1/0 when it has no keys
    Clip k;
    Json one = Json::object(), list = Json::array(), r = Json::object();
    list.push(j["track"]);
    one.set("tracks", list);
    k.read(one);
    Vec3 v = k.tracks.empty() ? Vec3(j["track"]["prop"].str() == "scale" ? 1.f : 0.f) : k.tracks[0].at(j["time"].num(), j["loop"].boolean());
    r.set("v", v);
    return r.dump();
  } else if (c == "object") {  // where something is right now
    Obj* o = world.get(uint32_t(j["id"].num()));
    if (!o) return "null";
    Json r = Json::object();
    Trs t = world.worldTrs(*o);
    r.set("pos", t.p);
    r.set("rot", toEuler(t.r));
    return r.dump();
  } else if (c == "bones") {
    Json a = Json::array();
    if (Obj* o = world.get(uint32_t(j["id"].num()))) {
      auto m = o->e.shape.rfind("model:", 0) == 0 ? world.assets.model(o->e.shape.substr(6)) : nullptr;
      for (auto& n : o->e.shape == "bot" ? View::botBones() : m ? m->bones() : std::vector<std::string>()) a.push(n);
    }
    return a.dump();
  }
  else if (c == "env") { readEnvironment(j["env"], world.env); world.sceneEnv = world.env; }
  else if (c == "scene") { world.openScene(j["id"].str()); }
  else if (c == "select") editor.selected = ids(j["ids"]);
  else if (c == "tool") editor.tool = j["tool"].str();
  else if (c == "options") {
    if (j.has("snap")) editor.snapping = j["snap"].boolean();
    if (j.has("step")) editor.snap = j["step"].num(0.5f);
    if (j.has("grid")) editor.grid = j["grid"].boolean();
    if (j.has("brush")) editor.brushMode = j["brush"].integer();
    if (j.has("brushSize")) editor.brushSize = j["brushSize"].num(8);
    if (j.has("brushPower")) editor.brushPower = j["brushPower"].num(0.5f);
    if (j.has("volume")) audio.setMaster(j["volume"].num(0.8f));
    if (j.has("touch")) controls.touch = j["touch"].boolean();  // show the joystick before the first tap
    if (j.has("safe")) for (int i = 0; i < 4; i++) controls.safe[i] = j["safe"].at(i).num() * dpr_;
    if (j.has("autoScale")) autoScale = j["autoScale"].boolean();
  } else if (c == "focus") editor.focus(ids(j["ids"]));
  else if (c == "view") editor.view(j["side"].str());
  else if (c == "place") {
    Json r = Json::object();
    r.set("pos", editor.placeAt(j["x"].num() * dpr_, j["y"].num() * dpr_, j["lift"].num(0)));
    return r.dump();
  } else if (c == "check") {  // live error checking while typing
    std::vector<script::Diagnostic> errs;
    script::compile(j["code"].str(), world.api(), errs);
    Json a = Json::array();
    for (auto& e : errs) { Json d = Json::object(); d.set("line", e.line); d.set("col", e.col); d.set("text", e.message); a.push(d); }
    return a.dump();
  } else if (c == "shader") {
    std::string err;
    int id = renderer.customShader(j["code"].str(), &err);
    Json r = Json::object();
    r.set("ok", id >= 0);
    r.set("error", err);
    if (id >= 0) view.forgetShaders();
    return r.dump();
  } else if (c == "sound") audio.play(j["name"].str(), j["volume"].num(1), j["pitch"].num(1));
  else if (c == "music") audio.music(j["name"].str(), j["volume"].num(0.5f));
  else if (c == "pause") world.paused = j["on"].boolean();
  else if (c == "saved") { for (auto& [k, v] : j["values"].fields()) world.saved[k] = v.num(); }
  else if (c == "online") world.answer(j["data"]);
  else if (c == "typed") world.typed(j["text"].str(), j["done"].boolean());
  else if (c == "drawn") {  // the texts scripts draw right now, for tests
    Json r = Json::array();
    for (auto& d : world.drawing) if (d.kind == Draw::Text) r.push(d.text);
    return r.dump();
  } else if (c == "forget") { world.assets.remove(j["id"].str()); view.forgetAsset(j["id"].str()); }
  else if (c == "key") key(j["key"].str(), j["down"].boolean());
  else if (c == "model") {
    Json r = Json::object();
    if (auto m = world.assets.model(j["id"].str())) {
      r.set("size", m->size);
      Json a = Json::array();
      for (auto& k : m->anims) a.push(k.name);
      r.set("anims", a);
    }
    return r.dump();
  } else if (c == "state") {
    Json r = Json::object();
    r.set("playing", world.playing);
    r.set("fps", fps);
    r.set("scale", renderer.quality().scale);
    r.set("objects", int(world.objects().size()));
    r.set("score", world.score);
    r.set("time", world.time);
    r.set("ended", world.ended);
    auto s = renderer.stats();
    r.set("draws", s.draws);
    r.set("instances", s.instances);
    r.set("triangles", s.triangles);
    r.set("lights", s.lights);
    r.set("rays", s.rayTriangles);
    r.set("photo", renderer.photoSamples());
    r.set("photoOf", photoMax_);
    Json open = Json::array();
    for (int i : world.ui.stack) open.push(world.ui.all[size_t(i)].name);
    r.set("screens", open);
    r.set("menu", world.ui.modal());
    r.set("scene", world.sceneId());
    r.set("camera", world.camera.pos);
    if (Obj* p = world.get(world.playerId)) r.set("player", world.worldTrs(*p).p);
    return r.dump();
  } else if (c == "names") {
    Json r = Json::object();
    auto list = [&](const char* k, const std::vector<std::string>& v) { Json a = Json::array(); for (auto& s : v) a.push(s); r.set(k, a); };
    list("shapes", shapes::names());
    list("patterns", kPatternNames);
    list("particles", World::particleNames());
    list("sounds", Audio::effectNames());
    list("music", Audio::musicNames());
    list("instruments", Audio::instrumentNames());
    return r.dump();
  } else logWarn("Unknown command: %s", c.c_str());
  return "";
}
}  // namespace zino
