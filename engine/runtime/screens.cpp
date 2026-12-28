#include "runtime/screens.h"
#include <algorithm>
#include <cmath>
#include <utility>
#include "runtime/view.h"

namespace zino {
using script::Value;

// ---------------------------------------------------------------- reading
static Vec4 inkOf(const Json& j, Vec4 otherwise) { Vec4 c = otherwise; if (j.isString()) { if (j.str().empty()) c = {0, 0, 0, 0}; else parseInk(j.str(), c); } return c; }
static void readItem(const Json& j, UIItem& i) {
  static const char* types[] = {"text", "button", "image", "bar", "dial", "panel", "switch", "slider"};
  for (int t = 0; t < 8; t++) if (j["type"].str() == types[t]) i.type = UIItem::Type(t);
  i.id = j["id"].str();
  i.name = j["name"].str();
  i.text = j["text"].str("");
  i.image = j["image"].str("");
  i.icon = j["icon"].str("");
  i.from = j["from"].str("");
  i.action = j["do"].str("");
  i.to = j["to"].str("");
  i.sound = j["sound"].str("click");
  i.anim = j["anim"].str("");
  i.idle = j["idle"].str("");
  i.fit = j["fit"].str("fit");
  i.x = j["x"].num(0);
  i.y = j["y"].num(0);
  i.w = std::max(1.f, float(j["w"].num(100)));
  i.h = std::max(1.f, float(j["h"].num(60)));
  const std::string pin = j["pin"].str("c");
  i.ax = pin.find('l') != std::string::npos ? 0 : pin.find('r') != std::string::npos ? 1 : 0.5f;
  i.ay = pin.find('t') != std::string::npos ? 0 : pin.find('b') != std::string::npos ? 1 : 0.5f;
  i.fillW = j["fillW"].boolean();
  i.fillH = j["fillH"].boolean();
  i.size = j["size"].num(32);
  i.bold = j["bold"].num(0.4f);
  i.radius = j["radius"].num(0);
  i.slant = j["slant"].num(0);
  i.shadow = j["shadow"].num(0);
  i.glow = j["glow"].num(0);
  i.outline = j["outline"].num(0);
  i.raise = j["raise"].num(0);
  i.edge = j["edge"].num(0);
  i.opacity = j["opacity"].num(1);
  i.turn = j["turn"].num(0);
  i.delay = j["delay"].num(0);
  i.value = j["value"].num(i.type == UIItem::Bar || i.type == UIItem::Dial || i.type == UIItem::Slider ? 0.7f : 0);
  i.lo = j["min"].num(0);
  i.hi = j["max"].num(1);
  i.step = j["step"].num(0);
  i.thick = j["thick"].num(14);
  i.sweep = clamp(float(j["sweep"].num(1)), 0.05f, 1.f);
  i.parts = clamp(int(j["parts"].num(1)), 1, 40);
  const std::string al = j["align"].str("center");
  i.align = al == "left" ? 0 : al == "right" ? 2 : 1;
  i.color = inkOf(j["color"], {1, 1, 1, 1});
  i.fill = inkOf(j["fill"], {0, 0, 0, 0});
  i.fill2 = inkOf(j["fill2"], {0, 0, 0, 0});
  i.blend = j["fill2"].isString() && !j["fill2"].str().empty();
  i.line = inkOf(j["line"], {1, 1, 1, 1});
  i.keep = j["keep"].boolean();
  i.hidden = j["hidden"].boolean();
  i.off = j["off"].boolean();
}
/// The names between { and } in a text.
template <class F> static std::string filled(const std::string& s, F f) {
  std::string out;
  for (size_t i = 0; i < s.size();) {
    size_t e = s[i] == '{' ? s.find('}', i) : std::string::npos;
    if (e == std::string::npos) { out += s[i++]; continue; }
    std::string n = s.substr(i + 1, e - i - 1), how;
    if (size_t c = n.rfind(':'); c != std::string::npos) { how = n.substr(c + 1); n.resize(c); }
    out += f(n, how);
    i = e + 1;
  }
  return out;
}
void Screens::load(const Json& list) {
  source_.clear();
  uses_.clear();
  for (auto& j : list.items()) {
    UIScreen s;
    s.id = j["id"].str();
    s.name = j["name"].str();
    const std::string w = j["when"].str("never");
    s.when = w == "open" ? UIScreen::First : w == "start" ? UIScreen::Start : w == "win" ? UIScreen::Win : w == "lose" ? UIScreen::Lose : UIScreen::Never;
    s.key = j["key"].str("");
    s.scene = j["scene"].str("");
    s.anim = j["anim"].str("");
    s.pause = j["pause"].boolean();
    s.stagger = j["stagger"].num(0);
    s.back = inkOf(j["back"], {0, 0, 0, 0});
    for (auto& k : j["items"].items()) {
      UIItem i;
      readItem(k, i);
      if (!i.from.empty()) uses_.push_back(i.from);
      filled(i.text, [&](const std::string& n, const std::string&) { uses_.push_back(n); return std::string(); });
      s.items.push_back(std::move(i));
    }
    source_.push_back(std::move(s));
  }
  reset();
}
void Screens::reset() {
  all = source_;
  stack.clear();
  events_.clear();
  cancel();
  focus = focusOn = -1;
  finished = false;
}

// ---------------------------------------------------------------- open and closed
int Screens::index(const std::string& n) const {
  for (size_t i = 0; i < all.size(); i++) if (all[i].id == n || all[i].name == n) return int(i);
  return -1;
}
bool Screens::here(const World& w, const UIScreen& s) const { return s.scene.empty() || s.scene == w.sceneId(); }
void Screens::begin(World& w, bool first) {
  reset();
  first_.clear();
  for (auto& s : source_)  // game values begin as their bars, dials and switches show them
    for (auto& i : s.items) {
      float v = 0;
      if (i.from.empty() || number(w, i.from, v)) continue;
      w.shared[i.from] = first_[i.from] = i.value;
    }
  for (auto when : {UIScreen::Start, UIScreen::First})
    if (when == UIScreen::Start || first) for (auto& s : source_) if (s.when == when && here(w, s)) open(w, s.id);
}
void Screens::finish(World& w, bool won) {
  finished = true;
  if (!endsGame(w)) return;
  while (modal()) close(w, "");
  for (auto& s : source_) if (s.when == (won ? UIScreen::Win : UIScreen::Lose) && here(w, s)) open(w, s.id);
}
bool Screens::endsGame(const World& w) const {
  for (auto& s : source_) if (s.when == (w.hud.won ? UIScreen::Win : UIScreen::Lose) && here(w, s)) return true;
  return false;
}
bool Screens::open(World& w, const std::string& n) {
  int i = index(n);
  if (i < 0) return false;
  UIScreen& s = all[size_t(i)];
  auto old = std::find(stack.begin(), stack.end(), i);
  if (old != stack.end() && old + 1 == stack.end()) return true;
  if (old != stack.end()) stack.erase(old); else { s.at = w.clock; events_.push_back({s.name, "onScreen", 0, "", "", ""}); }
  s.open = true;
  stack.push_back(i);
  if (s.modal()) for (auto& [f, held] : fingers) held = {-1, -1};  // thumbs that were on something below
  focus = focusOn = -1;
  return true;
}
void Screens::close(World& w, const std::string& n) {
  if (stack.empty()) return;
  int i = stack.back();
  if (n.empty()) { for (size_t k = stack.size(); k--;) if (all[size_t(stack[k])].modal()) { i = stack[k]; break; } } else i = index(n);
  auto it = std::find(stack.begin(), stack.end(), i);
  if (it == stack.end()) return;
  stack.erase(it);
  all[size_t(i)].open = false;
  all[size_t(i)].closedAt = w.clock;
  focus = focusOn = -1;
}
bool Screens::isOpen(const std::string& n) const { int i = index(n); return i >= 0 && all[size_t(i)].open; }
bool Screens::holding() const { for (int i : stack) if (all[size_t(i)].pause) return true; return false; }
bool Screens::modal() const { for (int i : stack) if (all[size_t(i)].modal()) return true; return false; }
bool Screens::uses(const std::string& v) const { return std::find(uses_.begin(), uses_.end(), v) != uses_.end(); }
UIItem* Screens::item(const std::string& n) {
  size_t cut = n.find('/');
  int only = cut == std::string::npos ? -1 : index(n.substr(0, cut));
  const std::string name = only < 0 ? n : n.substr(cut + 1);
  UIItem* found = nullptr;
  for (size_t i = 0; i < all.size(); i++) {
    if (only >= 0 && int(i) != only) continue;
    for (auto& k : all[i].items) if ((k.name == name || k.id == name) && (!found || all[i].open)) { found = &k; if (all[i].open) return found; }
  }
  return found;
}

// ---------------------------------------------------------------- values
bool Screens::number(const World& w, const std::string& n, float& v) const {
  Obj* p = w.get(w.playerId);
  if (n == "score") return v = float(w.score), true;
  if (n == "time") return v = w.time, true;
  if (n == "speed") {
    if (!p) return v = 0, true;
    return v = 3.6f * (p->ride ? std::fabs(p->ride->speed) : p->character >= 0 ? length(p->vel + Vec3(0, p->vy, 0)) : w.speedOf(*p)), true;
  }
  if (n == "nitro") return v = p && p->ride ? p->ride->nitro : 0, true;
  if (n == "volume" || n == "music") { auto it = w.saved.find("ui." + n); return v = it == w.saved.end() ? 1 : it->second, true; }
  if (p) if (auto it = p->values.find(n); it != p->values.end()) return v = it->second, true;
  if (auto it = w.hud.bars.find(n); it != w.hud.bars.end()) return v = it->second.first, true;
  if (auto it = w.shared.find(n); it != w.shared.end()) {
    auto f = first_.find(n);  // what an item began with counts less than what the game remembers
    if (f == first_.end() || f->second != it->second || !w.saved.count(n)) return v = it->second, true;
  }
  if (auto it = w.saved.find(n); it != w.saved.end()) return v = it->second, true;
  return false;
}
static std::string written(float v, const std::string& how) {
  char b[48];
  if (how == "time") {
    int s = int(std::max(0.f, v));
    snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60);
  } else if (how == "lap") {
    int c = int(std::max(0.f, v) * 100 + 0.5f);
    snprintf(b, sizeof b, "%d:%02d.%02d", c / 6000, c / 100 % 60, c % 100);
  } else if (how == "%") snprintf(b, sizeof b, "%d%%", int(std::lround(v * 100)));
  else snprintf(b, sizeof b, "%.*f", how.size() == 1 && how[0] >= '0' && how[0] <= '4' ? how[0] - '0' : std::fabs(v - std::round(v)) < 0.005f ? 0 : 1, double(v) + 0.0);
  return b;
}
std::string Screens::words(const World& w, const std::string& text) const {
  if (text.find('{') == std::string::npos) return text;
  return filled(text, [&](const std::string& n, const std::string& how) {
    if (n == "title") return w.hud.title.empty() ? std::string(w.playing ? "" : "Title") : w.hud.title;
    float v = 0;
    if (number(w, n, v)) return written(v, how.empty() && n == "time" ? "time" : how.empty() && n == "speed" ? "0" : how);
    for (auto& [k, t] : w.hud.labels) if (k == n) return t;
    for (auto& s : w.project()["scenes"].items()) if (n == "scene" && s["id"].str() == w.sceneId()) return s["name"].str();
    return written(0, how);
  });
}
float Screens::value(const World& w, const UIItem& i) const { float v = i.value; if (!i.from.empty()) number(w, i.from, v); return v; }
void Screens::setValue(World& w, UIItem& i, float v, bool tell) {
  if (i.type == UIItem::Slider) { if (i.step > 0) v = i.lo + std::round((v - i.lo) / i.step) * i.step; v = clamp(v, std::min(i.lo, i.hi), std::max(i.lo, i.hi)); }
  bool changed = v != value(w, i);
  i.value = v;
  if (i.from == "volume" || i.from == "music") { w.keep("ui." + i.from, v); w.applyVolume(); }
  else if (!i.from.empty() && i.from != "score" && i.from != "time" && i.from != "speed" && i.from != "nitro") { w.shared[i.from] = v; if (i.keep && changed) w.keep(i.from, v); }
  if (tell && changed) {
    for (auto& e : events_) if (e.what == "onChange" && e.name == i.name) { e.value = v; return; }
    events_.push_back({i.name, "onChange", v, "", "", ""});
  }
}

// ---------------------------------------------------------------- places
Screens::Box Screens::box(const UIItem& i, float W, float H) const {
  float u = unit(W, H), w = i.fillW ? W - 2 * i.x * u : std::min(i.w * u, W), h = i.fillH ? H - 2 * i.y * u : std::min(i.h * u, H);
  float left = safe[0] + (W - safe[0] - safe[2]) * i.ax, top = safe[1] + (H - safe[1] - safe[3]) * i.ay;
  if (i.ax == 0.5f) left = W / 2;  // the middle stays the middle
  if (i.ay == 0.5f) top = H / 2;
  return {i.fillW ? i.x * u : left + i.x * u - w * i.ax, i.fillH ? i.y * u : top + i.y * u - h * i.ay, w, h};
}
std::pair<int, int> Screens::under(World& w, float x, float y) const {
  float u = unit(w.screen.x, w.screen.y);
  for (size_t k = stack.size(); k--;) {
    const UIScreen& s = all[size_t(stack[k])];
    for (float room : {0.f, 10.f * u})  // first exactly, then with some room for thumbs
      for (size_t n = s.items.size(); n--;) {
        const UIItem& i = s.items[n];
        if (i.hidden || i.type == UIItem::Text || i.type == UIItem::Image || i.type == UIItem::Bar || i.type == UIItem::Dial) continue;
        if (!i.usable() && (room > 0 || (i.type == UIItem::Panel && i.fill.w < 0.05f))) continue;
        Box b = box(i, w.screen.x, w.screen.y);
        float c = std::cos(radians(-i.turn)), q = std::sin(radians(-i.turn)), mx = b.x + b.w / 2, my = b.y + b.h / 2, dx = x - mx, dy = y - my;
        float lx = dx * c - dy * q, ly = dx * q + dy * c;
        if (std::fabs(lx) <= b.w / 2 + room && std::fabs(ly) <= b.h / 2 + room) return {stack[k], i.usable() ? int(n) : -1};
      }
    if (s.modal()) return {stack[k], -1};
  }
  return {-1, -1};
}

// ---------------------------------------------------------------- taps and keys
void Screens::hold(World& w, const std::string& key, bool on) {
  if (on) { if (!w.input.down.count(key)) w.input.pressed.insert(key); w.input.down.insert(key); } else w.input.down.erase(key);
}
void Screens::slide(World& w, UIItem& i, float x, float) {
  Box b = box(i, w.screen.x, w.screen.y);
  float left = b.x + (i.text.empty() ? 0 : b.w * 0.42f), wide = b.w - (left - b.x), knob = std::min(b.h, wide) * 0.5f;
  setValue(w, i, i.lo + (i.hi - i.lo) * saturate((x - left - knob) / std::max(1.f, wide - 2 * knob)), true);
}
void Screens::use(World& w, int s, int n) {
  UIItem& i = all[size_t(s)].items[size_t(n)];
  if (w.audio && !i.sound.empty() && i.sound != "none") w.audio->play(i.sound, 0.7f);
  if (i.type == UIItem::Switch) setValue(w, i, value(w, i) > 0.5f ? 0.f : 1.f, true);
  if (i.type == UIItem::Button) events_.push_back({i.name, "onButton", 0, i.action, i.to, all[size_t(s)].id});
}
bool Screens::down(World& w, int id, float x, float y) {
  focusOn = -1;
  auto at = under(w, x, y);
  if (at.first < 0) return false;
  fingers[id] = at;
  if (at.second >= 0) {
    UIItem& i = all[size_t(at.first)].items[size_t(at.second)];
    if (i.type == UIItem::Slider) slide(w, i, x, y);
    if (i.type == UIItem::Button && i.action == "key") hold(w, i.to, true);
  }
  return true;
}
bool Screens::move(World& w, int id, float x, float y, bool touch) {
  auto f = fingers.find(id);
  if (f == fingers.end()) { hover_ = touch || stack.empty() ? std::pair<int, int>{-1, -1} : under(w, x, y); return modal(); }
  auto [s, n] = f->second;
  if (n >= 0) if (UIItem& i = all[size_t(s)].items[size_t(n)]; i.type == UIItem::Slider) slide(w, i, x, y);
  return true;
}
bool Screens::up(World& w, int id, float x, float y) {
  auto f = fingers.find(id);
  if (f == fingers.end()) return false;
  auto held = f->second;
  fingers.erase(f);
  if (held.second < 0) return true;
  UIItem& i = all[size_t(held.first)].items[size_t(held.second)];
  if (i.type == UIItem::Button && i.action == "key") {
    hold(w, i.to, false);
    if (all[size_t(held.first)].open) events_.push_back({i.name, "onButton", 0, "", "", ""});
  } else if (all[size_t(held.first)].open && under(w, x, y) == held && i.type != UIItem::Slider) use(w, held.first, held.second);
  return true;
}
/// Chooses the next item in a direction, for players with keys or a gamepad.
void Screens::step(World& w, int dx, int dy) {
  int top = -1;
  for (size_t k = stack.size(); k-- && top < 0;) if (all[size_t(stack[k])].modal()) top = stack[k];
  if (top < 0) return;
  UIScreen& s = all[size_t(top)];
  float W = w.screen.x, H = w.screen.y;
  if (focusOn == top && focus >= 0 && dx) if (UIItem& i = s.items[size_t(focus)]; i.type == UIItem::Slider) { setValue(w, i, value(w, i) + float(dx) * (i.step > 0 ? i.step : (i.hi - i.lo) / 20), true); return; }
  bool fresh = focusOn != top || focus < 0;
  Box from = fresh ? Box{W / 2, -1, 0, 0} : box(s.items[size_t(focus)], W, H);
  float fx = from.x + from.w / 2, fy = from.y + from.h / 2, best = 1e9f;
  int found = fresh ? -1 : focus;
  for (size_t n = 0; n < s.items.size(); n++) {
    if (!s.items[n].usable() || (!fresh && int(n) == focus)) continue;
    Box b = box(s.items[n], W, H);
    float x = b.x + b.w / 2 - fx, y = b.y + b.h / 2 - fy, along = fresh ? y : x * float(dx) + y * float(dy), across = fresh ? x : x * float(dy) - y * float(dx);
    if (along <= 1) continue;
    float cost = along + std::fabs(across) * 2.2f;
    if (cost < best) { best = cost; found = int(n); }
  }
  if (found >= 0) { if (found != focus && w.audio && !fresh) w.audio->play("pop", 0.25f, 1.3f); focus = found; focusOn = top; }
}
bool Screens::key(World& w, const std::string& n, bool isDown) {
  if (!isDown || w.controlsOpen) return false;
  bool blocked = modal();
  // the topmost screen that takes everything, or any screen with this key
  if (blocked) {
    int top = -1;
    for (size_t k = stack.size(); k-- && top < 0;) if (all[size_t(stack[k])].modal()) top = stack[k];
    const UIScreen& s = all[size_t(top)];
    if (s.when == UIScreen::Never && (n == "escape" || (!s.key.empty() && n == s.key))) { close(w, s.id); return true; }
    if (n == "up" || n == "w") step(w, 0, -1);
    else if (n == "down" || n == "s") step(w, 0, 1);
    else if (n == "left" || n == "a") step(w, -1, 0);
    else if (n == "right" || n == "d") step(w, 1, 0);
    else if (n == "enter" || n == "space") { if (focusOn == top && focus >= 0) use(w, top, focus); else step(w, 0, 1); }
    return true;
  }
  for (size_t i = 0; i < all.size(); i++)
    if (!all[i].key.empty() && all[i].key == n && here(w, all[i])) {
      if (all[i].open) close(w, all[i].id); else if (!w.ended) open(w, all[i].id); else continue;
      return true;
    }
  return false;
}
void Screens::update(World& w, float dt) {
  for (int round = 0; round < 4 && !events_.empty(); round++) {
    auto list = std::exchange(events_, {});
    for (auto& e : list) {
      if (!w.nextScene.empty()) break;  // this game is already over
      std::vector<Value> args{Value::Str(e.name)};
      if (e.what == "onChange") args.push_back(Value::Float(e.value));
      for (size_t i = 0, n = w.objects().size(); i < n; i++) if (Obj& o = *w.objects()[i]; !o.scripts.empty() && !o.dead) w.fire(o, e.what, args);
      if (e.action == "show") open(w, e.to);
      else if (e.action == "swap") { close(w, e.screen); open(w, e.to); }
      else if (e.action == "close") close(w, e.screen);
      else if (e.action == "restart") w.restart();
      else if (e.action == "scene") w.nextScene = e.to;
      else if (e.action == "begin") w.toStart();
      else if (e.action == "touch") w.hud.openTouch = true;
    }
  }
  for (size_t i = 0, n = w.objects().size(); i < n; i++) { Obj& o = *w.objects()[i]; for (size_t k = 0; k < o.scripts.size() && !o.dead; k++) o.scripts[k]->step(w.menuTime(), true); }
  for (int k : stack)
    for (size_t n = 0; n < all[size_t(k)].items.size(); n++) {
      UIItem& i = all[size_t(k)].items[n];
      bool held = false;
      for (auto& [f, at] : fingers) held |= at == std::pair<int, int>{k, int(n)};
      auto ease = [&](float& v, bool on, float speed) { v = clamp(v + (on ? 1.f : -1.f) * dt * speed, 0.f, 1.f); };
      ease(i.press, held, 14);
      ease(i.hover, i.usable() && hover_ == std::pair<int, int>{k, int(n)}, 9);
    }
}

// ---------------------------------------------------------------- drawing
static int iconOf(const std::string& n, int& turn) {
  static const std::map<std::string, int> all = {{"right", 0}, {"flame", 1}, {"play", 4}, {"pause", 5}, {"home", 6}, {"restart", 7}, {"gear", 8}, {"close", 9}, {"star", 10}, {"heart", 11}, {"coin", 12}, {"sound", 13}, {"music", 14}, {"trophy", 15}, {"lock", 16}, {"check", 17}, {"plus", 18}, {"minus", 19}, {"menu", 20}, {"bolt", 21}, {"gem", 22}, {"clock", 23}, {"person", 24}};
  turn = n == "left" ? 2 : n == "up" ? 3 : n == "down" ? 1 : 0;
  if (n == "left" || n == "up" || n == "down") return 0;
  auto it = all.find(n);
  return it == all.end() ? -1 : it->second;
}
static Vec4 dim(Vec4 c, float a) { c.w *= a; return c; }
static Vec4 mixed(Vec4 a, Vec3 b, float k) { return {a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, a.z + (b.z - a.z) * k, a.w}; }

void View::blended(float x, float y, float w, float h, float r, Vec4 a, Vec4 b) {
  size_t at = in.ui.size();
  uiBox(in.ui, x, y, w, h, r, a, r_.width(), r_.height());
  static const int corner[6] = {0, 1, 2, 0, 2, 3};
  for (size_t i = 0; at + i < in.ui.size(); i++) if (corner[i % 6] >= 2) in.ui[at + i].color = b;
}
void View::paragraph(const std::string& s, float x, float y, float w, float h, float px, Vec4 c, float bold, int align, float outline) {
  if (s.empty() || w <= 1) return;
  Font& f = r_.font();
  std::vector<std::string> lines;
  for (int i = 0; i < 24; i++, px *= 0.93f) {  // smaller until it fits
    lines = wrapped(s, px, w);
    float widest = 0;
    for (auto& l : lines) widest = std::max(widest, f.measure(l, px));
    if (widest <= w * 1.002f && float(lines.size()) * px * 1.16f <= h * (lines.size() > 1 ? 0.98f : 1.12f)) break;
  }
  float ty = y + h / 2 - float(lines.size() - 1) * px * 0.58f + px * 0.35f, tx = align == 0 ? x : align == 2 ? x + w : x + w / 2;
  for (size_t i = 0; i < lines.size(); i++) label(lines[i], tx, ty + float(i) * px * 1.16f, px, c, bold, align == 1 ? 1 : align == 2 ? 2 : 0, outline);
}
/// One item at rest, in its box.
void View::item(UIItem& i, Screens::Box b, float u, float dt) {
  int W = r_.width(), H = r_.height();
  auto& ui = in.ui;
  Screens& all = w_.ui;
  float r = std::min(i.radius * u, std::min(b.w, b.h) / 2), px = i.size * u;
  std::string text = all.words(w_, i.text);
  auto surface = [&](float x, float y, float w, float h, Vec4 a, Vec4 z, float lift) {  // shadow, glow, body, light and edge of buttons and panels
    if (i.shadow > 0) uiSoft(ui, x, y + (6 + lift) * u, w, h, r, (8 + 14 * i.shadow) * u, {0, 0, 0, 0.55f * i.shadow * a.w}, W, H);
    if (i.glow > 0) uiSoft(ui, x, y, w, h, r, 34 * i.glow * u, dim(i.edge > 0 || a.w < 0.3f ? i.line : a, 0.8f), W, H);
    if (a.w > 0 || z.w > 0) blended(x, y, w, h, r, a, z);
    if (i.raise > 0 && a.w > 0.5f) blended(x + 3 * u, y + 3 * u, w - 6 * u, h * 0.46f, std::max(0.f, r - 3 * u), {1, 1, 1, 0.30f}, {1, 1, 1, 0.05f});
    if (i.edge > 0) uiFrame(ui, x, y, w, h, r, i.edge * u, i.line, W, H);
  };
  auto picture = [&](Screens::Box p, float round) {
    auto img = i.image.empty() ? nullptr : w_.assets.image(i.image);
    if (!img || img->w < 1) return false;
    if (!img->tex.id) img->tex = gfx::texture2D(img->w, img->h, gfx::Fmt::SRGBA8, gfx::Repeat | gfx::Mips | gfx::Aniso, img->rgba.data());
    float want = float(img->w) / float(img->h), have = p.w / p.h;
    Vec2 a{0, 0}, z{1, 1};
    if (i.fit == "fit") { if (want > have) { float h = p.w / want; p.y += (p.h - h) / 2; p.h = h; } else { float w = p.h * want; p.x += (p.w - w) / 2; p.w = w; } }
    else if (i.fit == "fill") { if (want > have) { float k = have / want; a.x = (1 - k) / 2; z.x = 1 - a.x; } else { float k = want / have; a.y = (1 - k) / 2; z.y = 1 - a.y; } }
    in.pictures.push_back({ui.size(), &img->tex});
    uiPicture(ui, p.x, p.y, p.w, p.h, round, a, z, i.type == UIItem::Image ? i.color : Vec4(1, 1, 1, 1), W, H);
    return true;
  };
  int turn = 0, icon = iconOf(i.icon, turn);
  float v = all.value(w_, i), part = i.hi != i.lo ? saturate((v - i.lo) / (i.hi - i.lo)) : 0;
  if (i.shown < -1e8f || !w_.playing) i.shown = part;
  i.shown += (part - i.shown) * std::min(1.f, dt * 12);
  auto level = [&](float x, float y, float w, float h, float at) {  // a filled track, for bars and sliders
    float rr = std::min(r, std::min(w, h) / 2);
    Vec4 a = i.fill, z = i.blend ? i.fill2 : i.fill;
    if (h > w) { float k = h * at; if (k > 1) blended(x, y + h - k, w, k, rr, a, z); }
    else if (w * at > 1) blended(x, y, std::max(w * at, std::min(w, rr * 2)), h, rr, a, z);
  };
  const Vec4 track{0, 0, 0, 0.42f};
  switch (i.type) {
    case UIItem::Text: {
      if (i.fill.w > 0 || i.edge > 0) surface(b.x, b.y, b.w, b.h, i.fill, i.blend ? i.fill2 : i.fill, 0);
      float pad = i.fill.w > 0 || i.edge > 0 ? 14 * u : 0, x = b.x + pad, w = b.w - 2 * pad;
      if (icon >= 0) {
        float d = std::min(px * 1.05f, b.h), have = std::min(w - d * 1.25f, r_.font().measure(text, px)), at = i.align == 0 ? x : i.align == 2 ? x + w - have - d * 1.25f : x + (w - have - d * 1.25f) / 2;
        if (text.empty()) at = i.align == 0 ? x : i.align == 2 ? x + w - d : x + (w - d) / 2;
        if (i.outline > 0) uiIcon(ui, at + d / 2, b.y + b.h / 2 + px * 0.04f, d / 2, icon, {0, 0, 0, i.outline}, W, H, turn);
        uiIcon(ui, at + d / 2, b.y + b.h / 2, d / 2, icon, i.line, W, H, turn);
        paragraph(text, at + d * 1.25f, b.y, std::max(1.f, x + w - at - d * 1.25f), b.h, px, i.color, i.bold, 0, i.outline);
      } else paragraph(text, x, b.y, w, b.h, px, i.color, i.bold, i.align, i.outline);
      break;
    }
    case UIItem::Panel:
      surface(b.x, b.y, b.w, b.h, i.fill, i.blend ? i.fill2 : i.fill, 0);
      picture(b, r);
      paragraph(text, b.x + 16 * u, b.y, b.w - 32 * u, b.h, px, i.color, i.bold, i.align, i.outline);
      break;
    case UIItem::Image:
      if (i.shadow > 0 && (i.fit == "fill" || i.fill.w > 0)) uiSoft(ui, b.x, b.y + 6 * u, b.w, b.h, r, 18 * u, {0, 0, 0, 0.5f * i.shadow}, W, H);
      if (i.fill.w > 0) blended(b.x, b.y, b.w, b.h, r, i.fill, i.blend ? i.fill2 : i.fill);
      if (!picture(b, r)) {
        if (icon >= 0) uiIcon(ui, b.x + b.w / 2, b.y + b.h / 2, std::min(b.w, b.h) * 0.45f, icon, i.color, W, H, turn);
        else if (!w_.playing) { uiFrame(ui, b.x, b.y, b.w, b.h, r, 2 * u, {1, 1, 1, 0.6f}, W, H); uiLine(ui, {b.x, b.y}, {b.x + b.w, b.y + b.h}, 2 * u, {1, 1, 1, 0.35f}, W, H); uiLine(ui, {b.x + b.w, b.y}, {b.x, b.y + b.h}, 2 * u, {1, 1, 1, 0.35f}, W, H); }
      }
      if (i.edge > 0) uiFrame(ui, b.x, b.y, b.w, b.h, r, i.edge * u, i.line, W, H);
      break;
    case UIItem::Button: {
      float lip = i.raise * u, sink = lip * 0.75f * i.press, h = b.h - lip, y = b.y + sink;
      Vec4 a = mixed(i.fill, {1, 1, 1}, 0.14f * i.hover), z = mixed(i.blend ? i.fill2 : i.fill, {1, 1, 1}, 0.14f * i.hover);
      if (lip <= 0) { a = mixed(a, {0, 0, 0}, 0.2f * i.press); z = mixed(z, {0, 0, 0}, 0.2f * i.press); }
      if (lip > 0) uiBox(ui, b.x, b.y + lip, b.w, h, r, mixed(z, {0, 0, 0}, 0.42f), W, H);
      surface(b.x, y, b.w, h, a, z, i.raise);
      picture({b.x, y, b.w, h}, r);
      if (icon >= 0 && text.empty()) uiIcon(ui, b.x + b.w / 2, y + h / 2, std::min({b.w, h, px * 2}) * 0.36f, icon, i.color, W, H, turn);
      else if (icon >= 0) {
        float d = std::min(px * 0.95f, h * 0.7f), room = b.w - 24 * u - d * 1.35f, have = std::min(room, r_.font().measure(text, px)), at = i.align == 0 ? b.x + 20 * u : b.x + (b.w - have - d * 1.35f) / 2;
        uiIcon(ui, at + d / 2, y + h / 2, d / 2, icon, i.color, W, H, turn);
        paragraph(text, at + d * 1.35f, y, std::max(1.f, b.x + b.w - 10 * u - at - d * 1.35f), h, px, i.color, i.bold, 0, i.outline);
      } else paragraph(text, b.x + (i.align == 1 ? 10 : 20) * u, y, b.w - (i.align == 1 ? 20 : 40) * u, h, px, i.color, i.bold, i.align, i.outline);
      break;
    }
    case UIItem::Bar: {
      if (i.parts > 1) {  // hearts, or a bar in pieces
        bool tall = b.h > b.w;
        float gap = icon >= 0 ? 0 : 5 * u, n = float(i.parts), one = ((tall ? b.h : b.w) - gap * (n - 1)) / n;
        for (int k = 0; k < i.parts; k++) {
          float at = saturate(i.shown * n - float(k)), x = tall ? b.x : b.x + float(k) * (one + gap), y = tall ? b.y + b.h - one - float(k) * (one + gap) : b.y, w = tall ? b.w : one, h = tall ? one : b.h;
          if (icon >= 0) { float s = std::min(w, h) * 0.46f; uiIcon(ui, x + w / 2, y + h / 2, s, icon, {0, 0, 0, 0.45f}, W, H, turn); if (at > 0.02f) uiIcon(ui, x + w / 2, y + h / 2, s * (0.55f + 0.45f * at), icon, i.fill, W, H, turn); }
          else { uiBox(ui, x, y, w, h, r, track, W, H); level(x, y, w, h, at); }
        }
      } else {
        surface(b.x, b.y, b.w, b.h, track, track, 0);
        float e = std::max(i.edge, 3.f) * u;
        r = std::max(0.f, r - e);
        level(b.x + e, b.y + e, b.w - 2 * e, b.h - 2 * e, i.shown);
      }
      paragraph(text, b.x + 12 * u, b.y, b.w - 24 * u, b.h, px, i.color, i.bold, i.align, i.outline);
      break;
    }
    case UIItem::Dial: {
      float th = i.thick * u, d = std::min(b.w, b.h) / 2 - th / 2, cx = b.x + b.w / 2, cy = b.y + b.h / 2, from = i.sweep >= 1 ? 0 : 0.5f + (1 - i.sweep) / 2;
      if (i.edge > 0) uiBox(ui, cx - d, cy - d, d * 2, d * 2, d, dim(i.line, 0.35f), W, H);
      uiRing(ui, cx, cy, d, th, track, W, H, from, from + i.sweep);
      if (i.shown > 0.004f) uiRing(ui, cx, cy, d, th, i.blend ? mixed(i.fill, i.fill2.xyz(), i.shown) : i.fill, W, H, from, from + i.sweep * i.shown);
      if (icon >= 0 && text.empty()) uiIcon(ui, cx, cy, d * 0.5f, icon, i.color, W, H, turn);
      paragraph(text, cx - d * 0.8f, cy - d * 0.6f, d * 1.6f, d * 1.2f, px, i.color, i.bold, 1, i.outline);
      break;
    }
    case UIItem::Switch: {
      float h = std::min(b.h, b.w / 1.8f), w = h * 1.8f, x = b.x + b.w - w, y = b.y + (b.h - h) / 2, e = h * 0.12f;
      if (text.empty()) x = b.x + (b.w - w) / 2;
      float at = v > 0.5f ? 1.f : 0.f;
      uiBox(ui, x, y, w, h, h / 2, track, W, H);
      if (at > 0) blended(x, y, w, h, h / 2, i.fill, i.blend ? i.fill2 : i.fill);
      if (i.edge > 0) uiFrame(ui, x, y, w, h, h / 2, i.edge * u, i.line, W, H);
      uiBox(ui, x + e + (w - h) * at, y + e, h - 2 * e, h - 2 * e, h, {1, 1, 1, 1}, W, H);
      paragraph(text, b.x, b.y, x - b.x - 12 * u, b.h, px, i.color, i.bold, 0, i.outline);
      break;
    }
    case UIItem::Slider: {
      float x = b.x + (text.empty() ? 0 : b.w * 0.42f), w = b.x + b.w - x, k = std::min(b.h, w), t = k * 0.36f, y = b.y + b.h / 2, at = i.press > 0 ? part : i.shown;
      uiBox(ui, x + k * 0.2f, y - t / 2, w - k * 0.4f, t, t / 2, track, W, H);
      r = t / 2;
      level(x + k * 0.2f, y - t / 2, w - k * 0.4f, t, (k * 0.3f + (w - k) * at) / (w - k * 0.4f));
      float d = k * (0.36f + 0.05f * std::max(i.hover, i.press)), kx = x + k / 2 + (w - k) * at;
      uiSoft(ui, kx - d, y - d + 3 * u, d * 2, d * 2, d, 6 * u, {0, 0, 0, 0.4f}, W, H);
      uiBox(ui, kx - d, y - d, d * 2, d * 2, d, {1, 1, 1, 1}, W, H);
      uiBox(ui, kx - d * 0.45f, y - d * 0.45f, d * 0.9f, d * 0.9f, d, i.fill, W, H);
      paragraph(text, b.x, b.y, b.w * 0.42f - 12 * u, b.h, px, i.color, i.bold, 0, i.outline);
      break;
    }
  }
}
void View::screens(float dt) {
  Screens& all = w_.ui;
  int W = r_.width(), H = r_.height();
  float fw = float(W), fh = float(H), u = all.unit(fw, fh);
  if (fw < 2 || fh < 2) return;
  double now = w_.clock;
  auto draw = [&](UIScreen& s, int index, float gone, bool still) {  // gone: 0..1 while closing
    if (s.back.w > 0) uiBox(in.ui, 0, 0, fw, fh, 0, dim(s.back, (still ? 1.f : saturate(float(now - s.at) * 6)) * (1 - gone)), W, H);
    for (size_t n = 0; n < s.items.size(); n++) {
      UIItem& i = s.items[n];
      if (i.hidden && w_.playing) continue;
      size_t first = in.ui.size();
      Screens::Box b = all.box(i, fw, fh);
      item(i, b, u, dt);
      // how it comes in, moves and goes
      const std::string& how = i.anim.empty() ? s.anim : i.anim;
      float t = still ? 1 : saturate((float(now - s.at) - i.delay - s.stagger * float(n)) / (how == "pop" ? 0.38f : 0.32f)), a = i.opacity * (i.hidden ? 0.3f : 1.f) * (i.off ? 0.4f : 1.f);
      float scale = 1 + 0.03f * i.hover * (i.type == UIItem::Button ? 1.f : 0.f) - 0.03f * i.press * (i.type == UIItem::Button && i.raise <= 0 ? 1.f : 0.f), dx = 0, dy = 0, turn = i.turn;
      if (how.empty() || how == "none") t = 1;
      float k = 1 - t, soft = 1 - k * k * k;
      if (how == "pop") { float q = t - 1; soft = 1 + 2.4f * q * q * q + 1.4f * q * q; scale *= 0.55f + 0.45f * soft; a *= saturate(t * 3); }
      else if (t < 1) { a *= soft; float d = 260 * u * (1 - soft); if (how == "left") dx = -d; else if (how == "right") dx = d; else if (how == "up") dy = -d; else if (how == "down") dy = d; }
      a *= 1 - gone;
      if (gone > 0) scale *= 1 - 0.05f * gone;
      float beat = float(std::fmod(now, 600.0));
      if (i.idle == "pulse") scale *= 1 + 0.035f * std::sin(beat * 4.5f);
      else if (i.idle == "float") dy += 7 * u * std::sin(beat * 2.2f + b.x);
      else if (i.idle == "swing") turn += 3.5f * std::sin(beat * 2.6f);
      else if (i.idle == "spin") turn += std::fmod(beat * 90, 360.f);
      else if (i.idle == "blink") a *= 0.55f + 0.45f * std::sin(beat * 5);
      if (float q = float(now - i.nudgeAt) / 0.45f; i.nudgeAt >= 0 && q < 1) {
        float w = std::sin(q * PI) * (1 - q);
        if (i.nudge == "shake") dx += std::sin(q * 38) * 14 * u * (1 - q); else if (i.nudge == "flash") a *= 0.5f + 0.5f * std::cos(q * 25); else if (i.nudge == "jump") dy -= 60 * u * w; else scale *= 1 + 0.5f * w;
      }
      if (index == all.focusOn && int(n) == all.focus) { float e = 7 * u; uiFrame(in.ui, b.x - e, b.y - e, b.w + 2 * e, b.h + 2 * e, std::min(i.radius * u, std::min(b.w, b.h) / 2) + e, 4 * u, {1, 1, 1, 0.65f + 0.35f * std::sin(beat * 6)}, W, H); }
      if (scale == 1 && dx == 0 && dy == 0 && turn == 0 && a == 1 && i.slant == 0) continue;
      float mx = b.x + b.w / 2, my = b.y + b.h / 2, c = std::cos(radians(turn)) * scale, q = std::sin(radians(turn)) * scale;
      for (size_t v = first; v < in.ui.size(); v++) {
        auto& p = in.ui[v];
        float x = (p.pos.x + 1) / 2 * fw - mx, y = (1 - p.pos.y) / 2 * fh - my;
        x -= y * i.slant;
        p.pos.x = (mx + x * c - y * q + dx) / fw * 2 - 1;
        p.pos.y = 1 - (my + x * q + y * c + dy) / fh * 2;
        p.color.w *= a;
      }
    }
  };
  if (!w_.playing) {
    if (!all.preview.empty()) for (size_t i = 0; i < all.all.size(); i++) if (all.all[i].id == all.preview) { all.all[i].at = all.previewAt; draw(all.all[i], -2, 0, now - all.previewAt > 6); }
    return;
  }
  for (size_t i = 0; i < all.all.size(); i++) if (UIScreen& s = all.all[i]; !s.open && s.closedAt >= 0 && now - s.closedAt < 0.14) draw(s, -2, float(now - s.closedAt) / 0.14f, true);
  for (int i : all.stack) draw(all.all[size_t(i)], i, 0, false);
}
}  // namespace zino
