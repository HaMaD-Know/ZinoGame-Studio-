// Fingers while playing: arrows or a joystick, pedals and buttons, and the screen where players arrange them.
//
// Everything a player changes is kept with the game's saved numbers, under names that start with "touch.".
// 0 always means "not changed", so resetting writes zeros. Places are kept in units from the nearest side
// (above 0: from the left, below: from the right) and from the bottom, so they fit any screen.
#include "runtime/view.h"

namespace zino {

static float kept(const World& w, const std::string& k, float otherwise = 0) {
  auto it = w.saved.find("touch." + k);
  return it == w.saved.end() || it->second == 0 || !std::isfinite(it->second) ? otherwise : it->second;
}
static void keep(World& w, const std::string& k, float v) {
  if (float& now = w.saved["touch." + k]; now == v) return;
  w.keep("touch." + k, v);
}
static bool steers(const std::string& id) { return id == "left" || id == "right"; }
static bool pedal(const std::string& id) { return id == "up" || id == "down"; }

Controls::Kind Controls::kind(const World& w) const {
  Obj* p = w.get(w.playerId);
  if (p && p->ride && p->e.car->drivable) return Arcade;
  if (p && p->vehicle >= 0 && p->e.car->drivable) return Real;
  if (p && p->e.player) return Foot;
  return editing ? Arcade : None;
}
bool Controls::arrows(const World& w) const { Kind k = kind(w); return (k == Arcade || k == Real) && kept(w, "steer", 1) < 1.5f; }
bool Controls::autoGas(const World& w) const { Kind k = kind(w); return (k == Arcade || k == Real) && kept(w, "gas", k == Arcade ? 1.f : 2.f) < 1.5f; }

void Controls::layout(World& w, int W, int H, float s, float dt) {
  W_ = float(W);
  H_ = float(H);
  Kind k = kind(w);
  bool car = k == Arcade || k == Real;
  unit = s * clamp(std::min(W_ / (car ? 560.f : 420.f), H_ / 375.f) / s, 0.7f, 1.35f);
  Obj* p = w.get(w.playerId);
  std::vector<Button> want;
  auto add = [&](const std::string& id, const std::string& label, float x, float y, float r, bool square = false) {
    Button b;
    b.key = id;
    b.label = label;
    b.square = square;
    b.r = r * kept(w, id + ".size", 1) * kept(w, "size", 1) * unit;
    x = kept(w, id + ".x", x) * unit;
    y = kept(w, id + ".y", y) * unit;
    b.x = clamp(x < 0 ? W_ - safe[2] + x : safe[0] + x, safe[0] + b.r, std::max(safe[0] + b.r, W_ - safe[2] - b.r));
    b.y = clamp(H_ - safe[3] - y, safe[1] + kTop * unit + b.r, std::max(safe[1] + kTop * unit + b.r, H_ - safe[3] - b.r));
    want.push_back(b);
  };
  bool driven = p && p->ride && (p->ride->pilot > 0 || (p->tape && p->tape->playing)), shown = editing || (touch && !w.frozen && !w.ui.modal() && !driven && !w.ended), pedals = car && !autoGas(w);
  auto& more = w.hud.buttons;
  if (shown && car) {
    if (arrows(w)) { add("left", "", 60, 72, 46, true); add("right", "", 162, 72, 46, true); }
    if (pedals) { add("up", "Gas", -66, 76, 46, true); add("down", "Brake", -164, 66, 38, true); }
    else add("down", "Brake", -66, 184, 34);
    if (k == Arcade) {
      if (pedals) { add("space", "Drift", -70, 182, 42); add("n", "Nitro", -164, 154, 36); }
      else { add("space", "Drift", -74, 80, 50); add("n", "Nitro", -184, 62, 40); }
    } else add("space", "Hand brake", pedals ? -66 : -74, pedals ? 172 : 80, pedals ? 36 : 46);
    for (size_t i = 0; i < more.size() && i < 3; i++) if (!steers(more[i].key) && !pedal(more[i].key) && more[i].key != "space") add(more[i].key, more[i].label, (pedals ? -246 : -172) - 80 * float(i), 154, 32);
  } else if (shown) {
    static const float ox[] = {-92, 0, -92, -178, -178, 0}, oy[] = {0, -96, -92, 0, -92, -186};
    if (k == Foot && p->e.player->jump > 0) add("space", "Jump", -64, 68, 42);
    size_t from = want.empty() && !more.empty() ? 1 : 0;
    if (from) add(more[0].key, more[0].label, -64, 68, 42);
    for (size_t i = from; i < more.size() && i - from < 6; i++) add(more[i].key, more[i].label, -64 + ox[i - from], 68 - oy[i - from], 36);
  }
  hasStick = shown && k != None && !arrows(w);
  if (hasStick) {
    add("stick", "", 92, 92, 56);
    rest = {want.back().x, want.back().y};
    stickR = want.back().r;
    if (!editing) want.pop_back();
  }
  buttons = std::move(want);
  gear = shown && !editing && k != None && w.hud.touchSettings;

  // fingers on buttons that are gone let go; the rest press them
  for (auto it = fingers.begin(); it != fingers.end();) {
    bool there = !editing && std::any_of(buttons.begin(), buttons.end(), [&](const Button& b) { return b.key == it->second; });
    if (there) { ++it; continue; }
    std::string gone = it->second;
    it = fingers.erase(it);
    release(w, gone);
  }
  if (stickFinger >= 0 && (!hasStick || editing)) { stickFinger = -1; stick_ = {}; }
  for (auto& b : buttons) b.on = held(b.key);

  // what the car hears
  if (car && shown && !editing) {
    float turn = kept(w, "turn", 1), x = 0;
    if (arrows(w)) {
      float to = (held("right") ? 1.f : 0.f) - (held("left") ? 1.f : 0.f), rate = (to == 0 || to * steer_ < 0 ? 14.f : 7.f) * turn * dt;
      steer_ += clamp(to - steer_, -rate, rate);
      x = steer_;
    } else x = std::copysign(std::pow(std::fabs(stick_.x), 1 / turn), stick_.x);
    w.input.stick = {x, held("down") ? -1.f : !pedals || held("up") ? 1.f : 0.f};
    driving_ = true;
  } else {
    steer_ = 0;
    if (driving_ || stickFinger >= 0) w.input.stick = editing ? Vec2() : stick_;
    driving_ = false;
  }
  cells.clear();
  if (editing) panel(w);
}

bool Controls::held(const std::string& key) const { return std::any_of(fingers.begin(), fingers.end(), [&](auto& f) { return f.second == key; }); }
void Controls::press(World& w, const std::string& key) { if (!steers(key) && !pedal(key)) { w.input.down.insert(key); w.input.pressed.insert(key); } }
void Controls::release(World& w, const std::string& key) { if (!held(key)) w.input.down.erase(key); }

/// The button nearest to a finger, also when the finger lands a little beside it.
const Controls::Button* Controls::under(float x, float y) const {
  const Button* best = nullptr;
  float least = 1e9f;
  for (auto& b : buttons) {
    float d = b.square ? std::max(std::fabs(x - b.x), std::fabs(y - b.y)) : length(Vec2{x - b.x, y - b.y});
    if (d < b.r * 1.3f + 10 * unit && d / b.r < least) { least = d / b.r; best = &b; }
  }
  return best;
}

void Controls::down(World& w, int id, float x, float y, bool isTouch, float, int W, int H) {
  touch = isTouch || editing;
  pointer = downAt = {x, y};
  downTime = w.clock;
  moved = 0;
  if (editing) {
    if (dragFinger >= 0) return;
    for (auto& c : cells) if (!c.action.empty() && x >= c.x && x <= c.x + c.w && y >= c.y && y <= c.y + c.h) { choose(w, c.action); return; }
    if (const Button* b = under(x, y)) { selected = b->key; dragFinger = id; grab = {b->x - x, b->y - y}; } else selected.clear();
    return;
  }
  if (w.ui.down(w, id, x, y) || w.ended) return;
  if (gear && length(Vec2{x - gearAt().x, y - gearAt().y}) < 30 * unit) { open(w); return; }
  if (const Button* b = under(x, y)) { fingers[id] = b->key; press(w, b->key); return; }
  if (isTouch && hasStick && stickFinger < 0 && std::fabs(x - rest.x) < std::max(float(W) * 0.26f, stickR * 1.6f) && y > std::min(float(H) * 0.35f, rest.y - stickR * 1.6f)) {
    stickFinger = id;  // the joystick comes to the thumb
    stickAt = stickNow = {x, y};
    return;
  }
  if (lookFinger < 0) { lookFinger = id; lookLast = {x, y}; }
  if (!isTouch) { w.input.down.insert("mouse"); w.input.pressed.insert("mouse"); }
  w.input.pointerDown = true;
}
void Controls::move(World& w, int id, float x, float y, float s) {
  if (editing) {
    if (id != dragFinger) return;
    // from the side it is nearer to, so it stays there on another screen
    float bx = x + grab.x, by = y + grab.y, r = 0;
    for (auto& b : buttons) if (b.key == selected) r = b.r;
    bx = clamp(bx, safe[0] + r, std::max(safe[0] + r, W_ - safe[2] - r));
    by = clamp(by, safe[1] + kTop * unit + r, std::max(safe[1] + kTop * unit + r, H_ - safe[3] - r));
    w.saved["touch." + selected + ".x"] = bx < W_ / 2 ? (bx - safe[0]) / unit : (bx - W_ + safe[2]) / unit;
    w.saved["touch." + selected + ".y"] = (H_ - safe[3] - by) / unit;
    dragged = true;
    return;
  }
  if (w.ui.move(w, id, x, y, touch)) { pointer = {x, y}; return; }
  if (id == stickFinger) {
    Vec2 d = Vec2{x, y} - stickAt;
    float l = length(d);
    if (l > stickR) d = d * (stickR / l);
    stickNow = stickAt + d;
    Vec2 v = d * (1 / stickR);
    if (length(v) < 0.12f) v = {};
    stick_ = {v.x, -v.y};
    if (!driving_) w.input.stick = stick_;
    return;
  }
  if (auto f = fingers.find(id); f != fingers.end()) {  // a thumb slides from one arrow to the other, and between the pedals
    bool a = steers(f->second), b = pedal(f->second);
    if (!a && !b) return;
    const Button* best = nullptr;
    float least = 1e9f;
    for (auto& k : buttons) if ((a && steers(k.key)) || (b && pedal(k.key))) { float d = length(Vec2{x - k.x, y - k.y}) / k.r; if (d < least) { least = d; best = &k; } }
    if (best) f->second = best->key;
    return;
  }
  pointer = {x, y};
  if (id == lookFinger) {
    Vec2 d = Vec2{x, y} - lookLast;
    lookLast = {x, y};
    moved += length(d);
    if (moved > 5 * s) w.input.look += d * (0.28f / s);
  }
}
void Controls::up(World& w, int id, float x, float y, float s) {
  if (editing) {
    if (id != dragFinger) return;
    dragFinger = -1;
    if (dragged) for (const char* a : {".x", ".y"}) { float v = w.saved["touch." + selected + a]; w.saved["touch." + selected + a] = 0; keep(w, selected + a, v); }
    dragged = false;
    return;
  }
  if (!touch) w.input.down.erase("mouse");
  if (w.ui.up(w, id, x, y)) return;
  if (id == stickFinger) {
    stickFinger = -1;
    stick_ = {};
    if (!driving_) w.input.stick = {};
    if (length(Vec2{x, y} - stickAt) < 9 * s && w.clock - downTime < 0.3) { pointer = {x, y}; w.input.tapped = true; }  // menus of scripts reach under the stick
    return;
  }
  if (auto f = fingers.find(id); f != fingers.end()) { std::string key = f->second; fingers.erase(f); release(w, key); return; }
  if (w.ended && !w.ui.endsGame(w)) { if (w.clock - downTime < 1) w.restart(); return; }
  if (id == lookFinger) lookFinger = -1;
  w.input.pointerDown = false;
  if (moved < 9 * s && w.clock - downTime < 0.6) { pointer = {x, y}; w.input.tapped = true; }
}
void Controls::cancel(World& w) {
  stickFinger = lookFinger = dragFinger = -1;
  fingers.clear();
  stick_ = {};
  steer_ = 0;
  w.ui.cancel();
  w.input = Input();
}

// ---------------------------------------------------------------- arranging them
void Controls::open(World& w) { cancel(w); editing = true; selected.clear(); }
void Controls::close(World& w) { cancel(w); editing = false; cells.clear(); }

static std::string percent(float v) { return std::to_string(int(std::round(v * 100))) + "%"; }
void Controls::panel(World& w) {
  float u = unit, pw = std::min(W_ - safe[0] - safe[2] - 12 * u, 474 * u), x0 = (W_ + safe[0] - safe[2] - pw) / 2, x = x0 + 8 * u, y = safe[1] + 32 * u, h = 38 * u;
  Kind k = kind(w);
  bool car = k == Arcade || k == Real;
  struct Part { std::string text, action; float w; bool on; };
  auto group = [&](std::vector<Part> g) {
    float all = 0;
    for (auto& p : g) all += (p.w + 4) * u;
    if (x > x0 + 9 * u && x + all > x0 + pw - 4 * u) { x = x0 + 8 * u; y += h + 5 * u; }
    for (auto& p : g) { cells.push_back({p.text, p.action, x, y, p.w * u, h, p.on}); x += (p.w + 4) * u; }
    x += 10 * u;
  };
  if (car) {
    group({{"Steering", "", 58, false}, {"Arrows", "steer 1", 66, arrows(w)}, {"Joystick", "steer 2", 72, !arrows(w)}});
    group({{"Gas", "", 30, false}, {"Automatic", "gas 1", 74, autoGas(w)}, {"Pedals", "gas 2", 66, !autoGas(w)}});
  }
  std::string name = "All sizes";
  for (auto& b : buttons) if (b.key == selected) name = b.key == "left" ? "Left arrow" : b.key == "right" ? "Right arrow" : b.key == "stick" ? "Joystick" : b.label;
  group({{name, "", 78, false}, {"-", "size -1", 38, false}, {percent(kept(w, selected.empty() ? "size" : selected + ".size", 1)), "", 42, false}, {"+", "size 1", 38, false}});
  group({{"See-through", "", 78, false}, {"-", "clear 1", 38, false}, {percent(1 - solid(w)), "", 42, false}, {"+", "clear -1", 38, false}});
  if (car) group({{"Turning", "", 78, false}, {"-", "turn -1", 38, false}, {percent(kept(w, "turn", 1)), "", 42, false}, {"+", "turn 1", 38, false}});
  group({{"Swap sides", "swap", 82, false}, {"Reset", "reset", 54, false}, {"Done", "done", 62, true}});
  box[0] = x0;
  box[1] = safe[1] + 4 * u;
  box[2] = pw;
  box[3] = y + h + 8 * u - box[1];
}
float Controls::solid(const World& w) const { return kept(w, "solid", 0.8f); }

void Controls::choose(World& w, const std::string& what) {
  size_t gap = what.find(' ');
  std::string verb = what.substr(0, gap);
  float v = gap == std::string::npos ? 0 : float(atof(what.c_str() + gap));
  auto step = [&](const std::string& k, float normal, float lo, float hi) { keep(w, k, clamp(std::round((kept(w, k, normal) + v * 0.1f) * 10) / 10, lo, hi)); };
  if (w.audio) w.audio->play("click", 0.5f, 1.2f);
  if (verb == "done") close(w);
  else if (verb == "steer" || verb == "gas") { keep(w, verb, v); selected.clear(); }
  else if (verb == "size") step(selected.empty() ? "size" : selected + ".size", 1, 0.5f, 2);
  else if (verb == "clear") step("solid", 0.8f, 0.1f, 1);
  else if (verb == "turn") step("turn", 1, 0.4f, 2);
  else if (verb == "swap") {
    for (auto& b : buttons) {
      float x = W_ - safe[2] + safe[0] - b.x;
      keep(w, b.key + ".x", x < W_ / 2 ? (x - safe[0]) / unit : (x - W_ + safe[2]) / unit);
      keep(w, b.key + ".y", (H_ - safe[3] - b.y) / unit);
    }
  } else if (verb == "reset") {
    std::vector<std::string> all;
    for (auto& [k, n] : w.saved) if (k.rfind("touch.", 0) == 0 && n != 0) all.push_back(k.substr(6));
    for (auto& k : all) keep(w, k, 0);
    selected.clear();
  }
}

// ---------------------------------------------------------------- how they look
void View::touchPad(const Controls& c) {
  int W = r_.width(), H = r_.height();
  float u = c.unit, a = c.solid(w_);
  Vec4 ink{0.07f, 0.04f, 0.11f, 1}, white{1, 1, 1, 1}, pink{1, 0.18f, 0.43f, 1};
  auto fade = [](Vec4 k, float o) { k.w *= o; return k; };
  if (c.editing) {
    uiBox(in.ui, 0, 0, float(W), float(H), 0, fade(ink, 0.86f), W, H);
    a = std::max(a, 0.25f);
    uiBox(in.ui, c.box[0], c.box[1], c.box[2], c.box[3], 14 * u, fade({0.13f, 0.08f, 0.19f, 1}, 0.98f), W, H);
    label("Drag the buttons to where your thumbs like them. Tap one to change its size.", c.box[0] + c.box[2] / 2, c.box[1] + 19 * u, std::min(12.5f * u, c.box[2] * 0.95f / std::max(1.f, r_.font().measure("Drag the buttons to where your thumbs like them. Tap one to change its size.", 1))), white, 0.1f, 1);
  }
  Obj* p = w_.get(w_.playerId);
  Ride* ride = p ? p->ride.get() : nullptr;
  const Vec4 cream{1, 0.95f, 0.86f, 1}, night{0.20f, 0.13f, 0.30f, 1};
  for (auto& b : c.buttons) {
    if (b.key == "stick") continue;
    bool nitro = b.key == "n" && ride, slide = b.key == "space" && ride, dir = b.key == "left" || b.key == "right";
    bool car = p && (p->ride || p->vehicle >= 0);
    int icon = dir ? 0 : b.key == "up" && b.square ? 0 : b.key == "n" ? 1 : b.label == "Drift" ? 2 : b.key == "down" || (b.key == "space" && car) ? 3 : -1;
    Vec4 k = dir ? night : b.key == "up" ? Vec4(0.16f, 0.66f, 0.33f, 1) : icon == 1 ? Vec4(0.06f, 0.60f, 0.93f, 1) : icon == 2 ? Vec4(1, 0.56f, 0.08f, 1) : icon == 3 ? Vec4(0.86f, 0.14f, 0.22f, 1) : b.key == "space" ? Vec4(0.08f, 0.66f, 0.62f, 1) : Vec4(0.42f, 0.28f, 0.80f, 1);
    if (nitro && ride->nitro < 0.06f && !c.editing) k = {0.30f, 0.34f, 0.42f, 1};  // empty
    float r = b.r * (b.on ? 0.93f : 1.f), o = b.on ? std::min(1.f, a * 1.3f) : a, clear = std::min(1.f, a * 1.5f);
    // rings around: how much nitro there is, how far the drift has charged
    if (nitro || slide) {
      static const Vec4 level[4] = {{1, 0.95f, 0.86f, 1}, {0.29f, 0.66f, 1, 1}, {1, 0.30f, 0.12f, 1}, {0.77f, 0.36f, 1, 1}};
      float ring = b.r * 1.10f, full = nitro ? saturate(ride->nitro) : ride->drift ? saturate(ride->charge / 2.6f) : 0;
      if (nitro || full > 0) uiRing(in.ui, b.x, b.y, ring, b.r * 0.11f, fade(ink, clear * 0.55f), W, H);
      Vec4 glow = nitro ? Vec4(0.35f, 0.95f, 1, 1) : level[clamp(ride->level, 0, 3)];
      if (nitro && ride->nitroOn) glow = {1, 1, 1, 1};
      if (full > 0.01f) uiRing(in.ui, b.x, b.y, ring, b.r * 0.11f, fade(glow, clear), W, H, 0, full);
    }
    uiKey(in.ui, b.x, b.y, r, b.square ? r * 0.45f : r, fade(k, o), b.on ? 1.f : 0.f, W, H);
    Vec4 pic = fade(cream, clear);
    if (dir) uiIcon(in.ui, b.x, b.y, r * 0.72f, 0, pic, W, H, b.key == "left" ? 2 : 0);
    else {
      float px = std::min(r * (icon < 0 ? 0.46f : 0.30f), r * (icon < 0 ? 1.55f : 1.25f) / std::max(1.f, r_.font().measure(b.label, 1)));
      if (icon >= 0) uiIcon(in.ui, b.x, b.y - r * 0.17f, r * (icon == 0 ? 0.50f : 0.52f), icon, pic, W, H, icon == 0 ? 3 : 0);
      label(b.label, b.x, b.y + (icon >= 0 ? r * 0.66f : px * 0.35f), px, pic, 0.5f, 1);
    }
    if (c.editing && b.key == c.selected) {
      if (b.square) { uiLine(in.ui, {b.x - b.r, b.y - b.r - 7 * u}, {b.x + b.r, b.y - b.r - 7 * u}, 4 * u, pink, W, H); uiLine(in.ui, {b.x - b.r, b.y + b.r + 7 * u}, {b.x + b.r, b.y + b.r + 7 * u}, 4 * u, pink, W, H); }
      else uiRing(in.ui, b.x, b.y, b.r * 1.2f + 3 * u, 4 * u, pink, W, H);
    }
  }
  if (c.hasStick) {
    Vec2 at = c.stickFinger >= 0 ? c.stickAt : c.rest, k = c.stickFinger >= 0 ? c.stickNow : at;
    float r = c.stickR;
    uiBox(in.ui, at.x - r, at.y - r, r * 2, r * 2, r, fade(ink, a * 0.5f), W, H);
    uiRing(in.ui, at.x, at.y, r, 2 * u, fade(white, a * 0.7f), W, H);
    uiKey(in.ui, k.x, k.y, r * 0.48f, r * 0.48f, fade({0.42f, 0.28f, 0.80f, 1}, std::min(1.f, a * 1.2f)), 0, W, H);
    if (c.editing && c.selected == "stick") uiRing(in.ui, at.x, at.y, r + 5 * u, 3 * u, pink, W, H);
  }
  if (c.gear) {  // three sliders
    Vec2 g = c.gearAt();
    uiBox(in.ui, g.x - 20 * u, g.y - 20 * u, 40 * u, 40 * u, 20 * u, fade(ink, 0.45f), W, H);
    for (int i = -1; i <= 1; i++) {
      float y = g.y + float(i) * 7 * u, k = g.x + (i == 0 ? -4.f : 4.f) * u;
      uiLine(in.ui, {g.x - 9 * u, y}, {g.x + 9 * u, y}, 2 * u, fade(white, 0.8f), W, H);
      uiBox(in.ui, k - 3 * u, y - 3 * u, 6 * u, 6 * u, 3 * u, white, W, H);
    }
  }
  for (auto& k : c.cells) {
    bool button = !k.action.empty();
    if (button) uiBox(in.ui, k.x, k.y, k.w, k.h, 9 * u, k.on ? pink : fade(white, 0.16f), W, H);
    bool sign = k.text == "+" || k.text == "-";
    float px = std::min((sign ? 22.f : 13.f) * u, (k.w - 4 * u) / std::max(0.1f, r_.font().measure(k.text, 1)));
    label(k.text, k.x + k.w / 2, k.y + k.h / 2 + px * 0.35f, px, white, button ? 0.35f : 0.1f, 1);
  }
}
}  // namespace zino
