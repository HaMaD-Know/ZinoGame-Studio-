#include "runtime/editor.h"

namespace zino {

static const Vec4 kAxis[3] = {{0.95f, 0.22f, 0.27f, 1}, {0.38f, 0.82f, 0.25f, 1}, {0.24f, 0.52f, 0.98f, 1}};

static Quat turnOf(const Mat4& m) { Trs t; decompose(m, t.p, t.r, t.s); return t.r; }
const View::Joint* Editor::joint() const {
  if (!v_.posing || bone.empty() || tool != "rotate") return nullptr;
  for (auto& j : v_.joints) if (j.name == bone) return &j;
  return nullptr;
}
const View::Joint* Editor::jointAt(float x, float y) const {
  const View::Joint* best = nullptr;
  float near = (touch_ ? 26 : 14) * s_;
  if (v_.posing) for (auto& k : v_.joints) { Vec3 p = v_.project(k.frame.col(3)); float d = length(Vec2{p.x - x, p.y - y}); if (p.z > 0 && d < near) { near = d; best = &k; } }
  return best;
}
Vec3 Editor::pivot() const {
  if (auto* j = joint()) return j->frame.col(3);
  for (uint32_t id : selected) if (Obj* o = w_.get(id)) return w_.world(*o).col(3);
  return {};
}
Quat Editor::axes() const {
  if (active_ != None && active_ != Body) return axes0_;
  if (tool == "move") return {};
  if (auto* j = joint()) {
    Obj* o = w_.get(v_.posing);
    const Acting::Bone* b = o ? o->act.bone(bone) : nullptr;
    return turnOf(j->frame) * (b ? Quat::euler(b->r) : Quat());
  }
  for (uint32_t id : selected) if (Obj* o = w_.get(id)) return w_.worldTrs(*o).r;
  return {};
}
float Editor::handleSize() const {
  float z = std::max(0.3f, dot(pivot() - v_.in.cam.pos, v_.in.cam.forward()));
  return z * std::tan(radians(v_.in.cam.fov) / 2) * (touch_ ? 0.36f : 0.27f) * std::min(1.f, 700.f * s_ / float(std::max(1, r_.height())) + 0.35f);
}
float Editor::along(const Ray& r, Vec3 o, Vec3 a) const {  // closest point on the axis to the pointer ray
  Vec3 w = o - r.o;
  float b = dot(a, r.d), d = dot(a, w), e = dot(r.d, w), k = 1 - b * b;
  return std::fabs(k) < 1e-4f ? 0 : (b * e - d) / k;
}
static float segment(Vec2 p, Vec3 a, Vec3 b) {
  Vec2 u{b.x - a.x, b.y - a.y}, q{p.x - a.x, p.y - a.y};
  float t = clamp((q.x * u.x + q.y * u.y) / std::max(1e-3f, u.x * u.x + u.y * u.y), 0.f, 1.f);
  return length(Vec2{q.x - u.x * t, q.y - u.y * t});
}

Editor::Handle Editor::hit(float x, float y) const {
  if (selected.empty() || tool == "select" || tool == "sculpt") return None;
  Vec3 o = pivot(), so = v_.project(o);
  if (so.z < 0) return None;
  float k = handleSize(), best = (touch_ ? 24 : 12) * s_;
  Vec2 p{x, y};
  Handle h = None;
  if (tool == "rotate") {
    for (int i = 0; i < 3; i++) {
      Vec3 a = axis((i + 1) % 3), b = axis((i + 2) % 3);
      for (int n = 0; n < 48; n++) {
        float t0 = float(n) / 48 * 2 * PI, t1 = float(n + 1) / 48 * 2 * PI;
        Vec3 w0 = o + (a * std::cos(t0) + b * std::sin(t0)) * k, w1 = o + (a * std::cos(t1) + b * std::sin(t1)) * k;
        if (dot(w0 - o, v_.in.cam.pos - o) < -0.05f * k * k) continue;  // the back half isn't drawn
        Vec3 s0 = v_.project(w0), s1 = v_.project(w1);
        float d = segment(p, s0, s1);
        if (s0.z > 0 && d < best) { best = d; h = Handle(X + i); }
      }
    }
    return h;
  }
  if (length(Vec2{x - so.x, y - so.y}) < (touch_ ? 20 : 11) * s_ && tool == "scale") return All;
  for (int i = 0; i < 3; i++) {
    Vec3 e = v_.project(o + axis(i) * k * 1.12f), st = v_.project(o + axis(i) * k * 0.2f);
    if (e.z > 0 && length(Vec2{e.x - so.x, e.y - so.y}) > 10 * s_) { float d = segment(p, st, e); if (d < best) { best = d; h = Handle(X + i); } }
  }
  if (tool == "move" && h == None)
    for (int i = 0; i < 3; i++) {
      Vec3 a = axis((i + 1) % 3), b = axis((i + 2) % 3);
      if (std::fabs(dot(axis(i), normalize(v_.in.cam.pos - o))) < 0.2f) continue;
      Vec3 c = v_.project(o + (a + b) * k * 0.36f);
      if (c.z > 0 && length(Vec2{c.x - x, c.y - y}) < (touch_ ? 22 : 13) * s_) return Handle(YZ + i);
    }
  return h;
}

void Editor::down(int id, float x, float y, int button, bool touch, bool additive) {
  touch_ = touch;
  cursor_ = {x, y};
  if (fingers_.empty()) { moved_ = false; additive_ = additive; }
  fingers_.push_back({id, {x, y}, {x, y}});
  if (fingers_.size() == 2) {  // a second finger always means "move the camera"
    if (active_ != None && !changed_) active_ = None;
    if (sculpting_ && !changed_) sculpting_ = false;
    orbit_ = false;
    pan_ = active_ == None && !sculpting_;
    return;
  }
  if (fingers_.size() > 1) return;
  orbit_ = pan_ = sculpting_ = changed_ = false;
  active_ = None;
  if (button == 1 || (button == 0 && keys.count("space"))) { pan_ = true; return; }
  if (button == 2) { orbit_ = true; return; }
  if (tool == "sculpt") {
    for (auto& o : w_.objects())
      if (o->terrain) {
        float d;
        if (w_.pick(v_.ray(x, y), &d, nullptr, [&](const Obj& k) { return &k != o.get(); })) { sculpting_ = brushOn_ = true; Ray r = v_.ray(x, y); brushAt_ = r.o + r.d * d; flatten_ = brushAt_.y - o->e.pos.y; return; }
      }
    orbit_ = true;
    return;
  }
  Handle h = hit(x, y);
  start_.clear();
  for (uint32_t sid : selected) {
    Obj* o = w_.get(sid);
    if (!o) continue;
    bool nested = false;  // children move with a selected parent
    for (uint32_t p = o->e.parent; p;) { if (std::find(selected.begin(), selected.end(), p) != selected.end()) nested = true; Obj* k = w_.get(p); p = k ? k->e.parent : 0; }
    if (!nested && !o->e.locked) start_.push_back({sid, w_.worldTrs(*o)});
  }
  Ray r = v_.ray(x, y);
  pivot0_ = pivot();
  if (h != None && (!start_.empty() || joint())) {
    axes0_ = axes();
    if (auto* j = joint()) { frame0_ = turnOf(j->frame); bend0_ = normalize(frame0_.conj() * axes0_); start_.clear(); }
    active_ = h;
    if (h >= X && h <= Z && tool != "rotate") t0_ = along(r, pivot0_, axis(h - X));
    else if (h >= YZ && h <= XY) { Vec3 n = axis(h - YZ); float k = dot(r.d, n); hit0_ = r.o + r.d * (dot(pivot0_ - r.o, n) / (std::fabs(k) < 1e-4f ? 1e-4f : k)); }
    turned_ = 0;
    return;
  }
  uint32_t under = w_.pick(r, &t0_, nullptr, [](const Obj& o) { return o.e.locked; });
  if (under && tool == "move" && !start_.empty() && std::find(selected.begin(), selected.end(), under) != selected.end() && !(w_.get(under)->terrain) && !(w_.get(under)->e.water)) { active_ = Body; hit0_ = r.o + r.d * t0_; axes0_ = {}; return; }
  orbit_ = true;
}

void Editor::move(int id, float x, float y) {
  cursor_ = {x, y};
  Finger* f = nullptr;
  for (auto& k : fingers_) if (k.id == id) f = &k;
  if (!f) { hover_ = hit(x, y); return; }
  Vec2 old = f->p, d = Vec2{x, y} - old;
  if (length(Vec2{x, y} - f->start) > (touch_ ? 8 : 4) * s_) moved_ = true;
  if (fingers_.size() >= 2 && pan_) {
    Finger &a = fingers_[0], &b = fingers_[1];
    float before = length(a.p - b.p);
    f->p = {x, y};
    float after = length(a.p - b.p);
    if (before > 8 && after > 8) distT_ = clamp(distT_ * before / after, 0.5f, 900.f);
    d = d * 0.5f;
  } else f->p = {x, y};
  if (!moved_) return;
  if (active_ != None) { drag(x, y); return; }
  if (sculpting_) return;
  if (pan_ && (fingers_.size() < 2 || f == &fingers_[0] || f == &fingers_[1])) {
    float k = dist * std::tan(radians(60) / 2) * 2 / float(std::max(1, r_.height()));
    Quat q = Quat::euler({pitch, yaw, 0});
    targetT_ += q * Vec3(-d.x * k, d.y * k, 0);
  } else if (orbit_) {
    yawT_ -= d.x * 0.32f / s_;
    pitchT_ = clamp(pitchT_ - d.y * 0.32f / s_, -89.f, 89.f);
  }
}

void Editor::up(int id, float x, float y) {
  bool last = fingers_.size() == 1;
  fingers_.erase(std::remove_if(fingers_.begin(), fingers_.end(), [&](auto& f) { return f.id == id; }), fingers_.end());
  if (!last) return;
  if (sculpting_) {
    for (auto& o : w_.objects())
      if (o->terrain && changed_) {
        o->e.terrain->desc.sculpt = o->terrain->desc.sculpt = o->terrain->encodeSculpt();
        Json j = Json::object();
        j.set("type", "sculpt");
        j.set("id", int(o->e.id));
        j.set("data", o->e.terrain->desc.sculpt);
        if (w_.onEvent) w_.onEvent(j);
        for (auto& k : w_.objects()) if (k->e.scatter) w_.refresh(*k);
        break;
      }
  } else if (active_ != None && changed_) commit(true);
  else if (const View::Joint* k = moved_ || pan_ ? nullptr : jointAt(x, y)) {  // tap a joint to animate it
    Json j = Json::object();
    j.set("type", "limb");
    j.set("bone", k->name);
    if (w_.onEvent) w_.onEvent(j);
  } else if (!moved_ && !pan_) {
    uint32_t p = w_.pick(v_.ray(x, y), nullptr, nullptr, [](const Obj& o) { return o.e.locked; });
    Json j = Json::object();
    j.set("type", "select");
    j.set("id", int(p));
    j.set("add", additive_);
    if (w_.onEvent) w_.onEvent(j);
  }
  active_ = None;
  sculpting_ = orbit_ = pan_ = changed_ = false;
  if (touch_) brushOn_ = false;
}
void Editor::cancel() { fingers_.clear(); active_ = None; sculpting_ = orbit_ = pan_ = changed_ = brushOn_ = false; keys.clear(); }

void Editor::drag(float x, float y) {
  Ray r = v_.ray(x, y);
  auto snapTo = [&](float v, float s) { return snapping && s > 0 ? std::round(v / s) * s : v; };
  if (tool == "move") {
    Vec3 delta;
    if (active_ == Body) {  // slide over whatever is underneath and rest on it
      float t;
      Vec3 n;
      Obj* first = w_.get(start_[0].id);
      auto skip = [&](const Obj& o) {
        if (o.e.water) return true;
        for (const Obj* k = &o; k; k = w_.get(k->e.parent)) if (std::find(selected.begin(), selected.end(), k->e.id) != selected.end()) return true;
        return false;
      };
      Vec3 p;
      AABB b = w_.bounds(*first);
      float feet = start_[0].t.p.y - (b.lo.y - w_.world(*first).col(3).y + start_[0].t.p.y);
      if (w_.pick(r, &t, &n, skip)) { p = r.o + r.d * t; Vec3 e = b.extent(); if (n.y < 0.5f) { p += Vec3(n.x * e.x, 0, n.z * e.z); p.y = start_[0].t.p.y; } else p.y += feet; }
      else { float k = r.d.y; if (std::fabs(k) < 1e-3f) return; t = (start_[0].t.p.y - r.o.y) / k; if (t < 0 || t > 2000) return; p = r.o + r.d * t; }
      if (snapping) { p.x = snapTo(p.x, snap); p.z = snapTo(p.z, snap); }
      delta = p - start_[0].t.p;
    } else if (active_ <= Z) {
      Vec3 a = axis(active_ - X);
      float m = along(r, pivot0_, a) - t0_;
      if (snapping) { float at = dot(pivot0_, a); m = snapTo(at + m, snap) - at; }
      delta = a * m;
    } else {
      Vec3 n = axis(active_ - YZ);
      float k = dot(r.d, n);
      if (std::fabs(k) < 1e-3f) return;
      delta = r.o + r.d * (dot(pivot0_ - r.o, n) / k) - hit0_;
      if (snapping) { Vec3 q = pivot0_ + delta; for (int i = 0; i < 3; i++) if (std::fabs(n[i]) < 0.5f) q[i] = snapTo(q[i], snap); delta = q - pivot0_; }
    }
    if (length(delta) > 5000) return;
    for (auto& st : start_) if (Obj* o = w_.get(st.id)) w_.setWorld(*o, st.t.p + delta, st.t.r);
  } else if (tool == "rotate") {
    Vec3 a = axis(active_ - X), sp = v_.project(pivot0_);
    // turning with the finger around the centre feels right from any angle
    Vec2 now{x - sp.x, y - sp.y}, was{fingers_[0].start.x - sp.x, fingers_[0].start.y - sp.y};
    float facing = dot(a, normalize(v_.in.cam.pos - pivot0_)), ang;
    if (std::fabs(facing) > 0.25f) {
      ang = degrees(std::atan2(was.x * now.y - was.y * now.x, was.x * now.x + was.y * now.y)) * (facing > 0 ? -1.f : 1.f);
      float d = ang - turned_;
      ang = turned_ + std::remainder(d, 360.f);
    } else {
      Vec3 e = v_.project(pivot0_ + a * handleSize());
      Vec2 dir{-(e.y - sp.y), e.x - sp.x};
      float l = std::max(1.f, length(dir));
      ang = ((x - fingers_[0].start.x) * dir.x + (y - fingers_[0].start.y) * dir.y) / l * 0.5f / s_;
    }
    turned_ = ang;
    Quat q = Quat::axisAngle(a, radians(snapTo(ang, snapAngle)));
    if (joint()) {  // turn one limb: the Studio writes the key and sends the new pose back
      Quat turned = normalize(frame0_.conj() * q * frame0_ * bend0_);
      Obj* o = w_.get(v_.posing);
      if (!o) return;
      Vec3 e = toEuler(turned);
      Acting::Bone* b = nullptr;
      for (auto& k : o->act.bones) if (k.name == bone) b = &k;
      if (!b) { o->act.bones.push_back({bone}); b = &o->act.bones.back(); }
      b->r = e;
      b->w = 1;
    }
    for (auto& st : start_) if (Obj* o = w_.get(st.id)) w_.setWorld(*o, pivot0_ + q * (st.t.p - pivot0_), q * st.t.r);
  } else if (tool == "scale") {
    float k;
    if (active_ == All) k = std::exp(((x - fingers_[0].start.x) - (y - fingers_[0].start.y)) / s_ * 0.006f);
    else k = 1 + (along(r, pivot0_, axis(active_ - X)) - t0_) / handleSize();
    k = std::max(0.02f, k);
    for (auto& st : start_) {
      Obj* o = w_.get(st.id);
      if (!o) continue;
      Vec3 sc = st.t.s;
      auto apply = [&](int i) { sc[i] = std::copysign(std::max(0.02f, snapping ? std::max(snap * 0.5f, snapTo(std::fabs(st.t.s[i]) * k, snap * 0.5f)) : std::fabs(st.t.s[i]) * k), st.t.s[i]); };
      if (active_ == All) { for (int i = 0; i < 3; i++) sc[i] = st.t.s[i] * k; w_.setWorldPos(*o, pivot0_ + (st.t.p - pivot0_) * k); }
      else apply(active_ - X);
      Obj* par = o->e.parent ? w_.get(o->e.parent) : nullptr;
      o->e.scale = par ? sc / w_.worldTrs(*par).s : sc;
    }
  }
  changed_ = true;
  commit(false);
}

void Editor::commit(bool final) {
  Json j = Json::object(), items = Json::array();
  if (joint()) {
    Obj* o = w_.get(v_.posing);
    const Acting::Bone* b = o ? o->act.bone(bone) : nullptr;
    if (!b || !w_.onEvent) return;
    j.set("type", "bend");
    j.set("final", final);
    j.set("bone", bone);
    j.set("rot", b->r);
    w_.onEvent(j);
    return;
  }
  j.set("type", "transform");
  j.set("final", final);
  for (auto& st : start_) {
    Obj* o = w_.get(st.id);
    if (!o) continue;
    o->prev = {o->e.pos, o->e.scale, o->e.rot};
    if (o->e.scatter) w_.refresh(*o);
    auto tidy = [](Vec3 v, float k) { for (int i = 0; i < 3; i++) v[i] = std::round(v[i] * k) / k + 0.f; return v; };
    Json e = Json::object();
    Vec3 er;
    e.set("id", int(st.id));
    e.set("pos", tidy(o->e.pos, 1000));
    e.set("rot", tidy(toEuler(o->e.rot), 100));
    e.set("scale", tidy(o->e.scale, 1000));
    if (Trs rel; w_.previewOffset(*o, rel, er)) { e.set("offPos", tidy(rel.p, 1000)); e.set("offRot", tidy(er, 100)); e.set("offScale", tidy(rel.s, 1000)); }
    items.push(e);
  }
  j.set("items", items);
  if (w_.onEvent) w_.onEvent(j);
}

void Editor::wheel(float dx, float dy, bool zoom) {
  if (zoom) distT_ = clamp(distT_ * std::exp(dy * 0.0016f), 0.5f, 900.f);
  else { float k = dist * 0.0014f; targetT_ += Quat::euler({pitch, yaw, 0}) * Vec3(dx * k, -dy * k, 0); }
}
void Editor::focus(const std::vector<uint32_t>& ids) {
  AABB b;
  for (uint32_t id : ids) if (Obj* o = w_.get(id)) b.add(w_.bounds(*o));
  if (!b.valid()) return;
  targetT_ = b.center();
  distT_ = clamp(length(b.extent()) * 2.4f + 1.5f, 1.5f, 400.f);
}
void Editor::view(const std::string& side) {
  yawT_ = side == "right" ? 90.f : side == "home" ? 35.f : 0.f;
  pitchT_ = side == "top" ? -89.f : side == "home" ? -26.f : 0.f;
  if (side == "home") {  // look at the player, or at the middle of the scene
    Obj* hero = nullptr;
    for (auto& o : w_.objects()) if (!hero && (o->e.player || (o->e.car && o->e.car->drivable))) hero = o.get();
    targetT_ = hero ? w_.worldTrs(*hero).p + Vec3(0, 1, 0) : Vec3(0, 1, 0);
    distT_ = 15;
  }
  while (yawT_ - yaw > 180) yaw += 360;
  while (yaw - yawT_ > 180) yaw -= 360;
}
Vec3 Editor::placeAt(float x, float y, float lift) const {
  Ray r = v_.ray(x, y);
  float t;
  Vec3 n{0, 1, 0}, p;
  if (w_.pick(r, &t, &n) && t < 400) p = r.o + r.d * t;
  else {
    t = std::fabs(r.d.y) > 1e-3f ? -r.o.y / r.d.y : -1;
    p = t > 0 && t < 300 ? r.o + r.d * t : r.o + r.d * std::max(4.f, dist);
  }
  if (n.y > 0.4f) p.y += lift;
  if (snapping && snap > 0) { p.x = std::round(p.x / snap) * snap; p.z = std::round(p.z / snap) * snap; }
  return p;
}

void Editor::sculpt(float dt) {
  if (tool != "sculpt") { brushOn_ = false; return; }
  for (auto& o : w_.objects()) {
    if (!o->terrain) continue;
    float d;
    Ray r = v_.ray(cursor_.x, cursor_.y);
    if (!touch_ || sculpting_) brushOn_ = w_.pick(r, &d, nullptr, [&](const Obj& k) { return &k != o.get(); }) != 0;
    if (!brushOn_) return;
    brushAt_ = r.o + r.d * d;
    if (sculpting_ && fingers_.size() == 1) {
      changed_ = true;
      Vec3 l = brushAt_ - o->e.pos;
      o->terrain->brush(l.x, l.z, brushSize, dt * brushPower * (brushMode < 2 ? 14.f : 10.f), brushMode, flatten_);
      o->e.terrain->desc.sculpt = o->terrain->desc.sculpt;
    }
    return;
  }
}

void Editor::update(float dt) {
  s_ = std::max(0.5f, s_);
  if (!keys.empty()) {  // fly with the keyboard
    auto k = [&](const char* a) { return keys.count(a) ? 1.f : 0.f; };
    Vec3 v{k("d") - k("a"), k("e") - k("q"), k("s") - k("w")};
    if (length(v) > 0) targetT_ += Quat::euler({pitch * 0.4f, yaw, 0}) * v * (dt * (keys.count("shift") ? 2.6f : 1.f) * clamp(dist * 0.9f, 3.f, 40.f));
  }
  float k = damp(18, dt);
  yaw += (yawT_ - yaw) * k;
  pitch += (pitchT_ - pitch) * k;
  dist += (distT_ - dist) * k;
  target += (targetT_ - target) * k;
  if (std::fabs(yawT_ - yaw) + std::fabs(pitchT_ - pitch) + std::fabs(distT_ - dist) < 0.001f && length(targetT_ - target) < 0.001f) { yaw = yawT_; pitch = pitchT_; dist = distT_; target = targetT_; }
  Quat q = Quat::euler({pitch, yaw, 0});
  w_.camera.rot = q;
  w_.camera.pos = target + q * Vec3(0, 0, dist);
  w_.camera.fov = 60;
  w_.camera.near = clamp(dist * 0.02f, 0.05f, 0.5f);
  sculpt(dt);
}

void Editor::overlay(float s) {
  s_ = s;
  auto& in = v_.in;
  in.selected = selected;
  in.gridStep = grid ? std::max(0.25f, snapping ? snap : 1.f) : 0;
  auto line = [&](Vec3 a, Vec3 b, Vec4 c, float w, bool top) { in.lines.push_back({a, b, c, w * s, top}); };
  auto circle = [&](Vec3 o, Vec3 a, Vec3 b, float r, Vec4 c, float w, bool top, bool front = false) {
    for (int i = 0; i < 64; i++) {
      float t0 = float(i) / 64 * 2 * PI, t1 = float(i + 1) / 64 * 2 * PI;
      Vec3 p = o + (a * std::cos(t0) + b * std::sin(t0)) * r, q = o + (a * std::cos(t1) + b * std::sin(t1)) * r;
      if (front && dot(p - o, in.cam.pos - o) < -0.05f * r * r) continue;
      line(p, q, c, w, top);
    }
  };
  if (icons)
    for (auto& op : w_.objects()) {  // things without a mesh get a small badge
      Obj& o = *op;
      if (o.dead) continue;
      bool bare = o.e.shape.empty() && !o.terrain && !o.e.water && !o.e.scatter && !o.e.text, sel = std::find(selected.begin(), selected.end(), o.e.id) != selected.end();
      Mat4 m = w_.world(o);
      Vec3 p = v_.project(m.col(3));
      if (bare && p.z > 0 && p.z < 150) {
        const char* t = o.e.light ? "light" : o.e.camera ? "cam" : o.e.sound ? "sound" : o.e.particles ? "fx" : "empty";
        float px = 11 * s, w = r_.font().measure(t, px) + 14 * s;
        uiBox(in.ui, p.x - w / 2, p.y - 10 * s, w, 20 * s, 10 * s, sel ? Vec4(1, 0.55f, 0.1f, 0.95f) : Vec4(0.05f, 0.07f, 0.12f, 0.75f), r_.width(), r_.height());
        v_.label(t, p.x, p.y + px * 0.36f, px, {1, 1, 1, 1}, 0.1f, 1);
      }
      if (!sel) continue;
      Trs t = w_.worldTrs(o);
      if (o.e.light) {
        Vec4 c{1, 0.8f, 0.3f, 0.7f};
        if (o.e.light->type == "spot") {
          float r = o.e.light->range, a = std::tan(radians(o.e.light->outer)) * r;
          Vec3 d = t.r * Vec3(0, -1, 0), u = t.r * Vec3(1, 0, 0), w = t.r * Vec3(0, 0, 1), e = t.p + d * r;
          circle(e, u, w, a, c, 1.5f, false);
          for (int i = 0; i < 4; i++) { float q = float(i) * PI / 2; line(t.p, e + (u * std::cos(q) + w * std::sin(q)) * a, c, 1.5f, false); }
        } else { circle(t.p, {1, 0, 0}, {0, 0, 1}, o.e.light->range, c, 1.5f, false); circle(t.p, {1, 0, 0}, {0, 1, 0}, o.e.light->range, c, 1.5f, false); }
      }
      if (o.e.scatter) { circle(t.p + Vec3(0, 0.1f, 0), {1, 0, 0}, {0, 0, 1}, o.e.scatter->radius, {0.4f, 1, 0.4f, 0.8f}, 2, true); if (o.e.scatter->clear > 0) circle(t.p + Vec3(0, 0.1f, 0), {1, 0, 0}, {0, 0, 1}, o.e.scatter->clear, {1, 0.5f, 0.3f, 0.8f}, 2, true); }
      if (o.e.camera) {
        float d = 2, h = std::tan(radians(o.e.camera->fov) / 2) * d, w = h * 1.6f;
        Vec3 c[4] = {{-w, -h, -d}, {w, -h, -d}, {w, h, -d}, {-w, h, -d}};
        for (int i = 0; i < 4; i++) { Vec3 a = t.p + t.r * c[i], b = t.p + t.r * c[(i + 1) % 4]; line(t.p, a, {0.4f, 0.8f, 1, 0.9f}, 1.5f, false); line(a, b, {0.4f, 0.8f, 1, 0.9f}, 1.5f, false); }
      }
      if (o.e.body && o.e.body->sensor && o.e.shape != "sphere") {
        AABB b = w_.localBounds(o);
        static const int e[12][2] = {{0, 1}, {1, 3}, {3, 2}, {2, 0}, {4, 5}, {5, 7}, {7, 6}, {6, 4}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
        auto c = [&](int i) { return m.point({i & 1 ? b.hi.x : b.lo.x, i & 2 ? b.hi.y : b.lo.y, i & 4 ? b.hi.z : b.lo.z}); };
        for (auto& k : e) line(c(k[0]), c(k[1]), {0.3f, 1, 0.7f, 0.9f}, 1.5f, false);
      }
    }
  if (brushOn_ && tool == "sculpt") {
    Vec4 c = brushMode == 0 ? Vec4(0.4f, 1, 0.5f, 1) : brushMode == 1 ? Vec4(1, 0.45f, 0.35f, 1) : Vec4(0.4f, 0.75f, 1, 1);
    Vec3 last;
    for (int i = 0; i <= 64; i++) {
      float a = float(i) / 64 * 2 * PI, x = brushAt_.x + std::cos(a) * brushSize, z = brushAt_.z + std::sin(a) * brushSize;
      Vec3 p{x, w_.groundHeight(x, z) + 0.12f, z};
      if (i) line(last, p, c, 2.5f, true);
      last = p;
    }
  }
  if (v_.posing)
    for (auto& k : v_.joints) {  // dots to tap
      Vec3 p = v_.project(k.frame.col(3));
      if (p.z <= 0) continue;
      float r = (k.name == bone ? 7 : 5) * s;
      uiBox(in.ui, p.x - r - 1.5f * s, p.y - r - 1.5f * s, 2 * r + 3 * s, 2 * r + 3 * s, r + 1.5f * s, {0.05f, 0.05f, 0.08f, 0.8f}, r_.width(), r_.height());
      uiBox(in.ui, p.x - r, p.y - r, 2 * r, 2 * r, r, k.name == bone ? Vec4(1, 0.55f, 0.1f, 1) : Vec4(1, 1, 1, 0.9f), r_.width(), r_.height());
    }
  if (selected.empty() || tool == "select" || tool == "sculpt" || !w_.get(selected[0])) return;
  Vec3 o = pivot(), eye = normalize(in.cam.pos - o);
  float k = handleSize();
  auto color = [&](Handle h, Vec4 c) { Handle on = active_ != None ? active_ : touch_ ? None : hover_; return on == h ? Vec4(1, 0.85f, 0.2f, 1) : active_ != None && active_ != Body ? Vec4(c.x, c.y, c.z, 0.25f) : c; };
  auto cone = [&](Vec3 base, Vec3 dir, float r, float h, Vec4 c, bool cube) {
    Vec3 a = normalize(cross(dir, std::fabs(dir.y) > 0.9f ? Vec3(1, 0, 0) : Vec3(0, 1, 0))), b = cross(dir, a);
    if (cube) {
      Vec3 q[8];
      for (int i = 0; i < 8; i++) q[i] = base + a * (i & 1 ? r : -r) + b * (i & 2 ? r : -r) + dir * (i & 4 ? 2 * r : 0);
      static const int f[6][4] = {{0, 1, 3, 2}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 3, 7, 6}, {0, 2, 6, 4}, {1, 3, 7, 5}};
      static const float sh[6] = {0.7f, 1, 0.8f, 0.9f, 0.75f, 0.95f};
      for (int i = 0; i < 6; i++) { Vec4 m{c.x * sh[i], c.y * sh[i], c.z * sh[i], c.w}; in.tris.push_back({{q[f[i][0]], q[f[i][1]], q[f[i][2]]}, m}); in.tris.push_back({{q[f[i][0]], q[f[i][2]], q[f[i][3]]}, m}); }
      return;
    }
    for (int i = 0; i < 16; i++) {
      float t0 = float(i) / 16 * 2 * PI, t1 = float(i + 1) / 16 * 2 * PI, sh = 0.75f + 0.25f * std::sin(t0);
      Vec3 p = base + (a * std::cos(t0) + b * std::sin(t0)) * r, q = base + (a * std::cos(t1) + b * std::sin(t1)) * r;
      in.tris.push_back({{p, q, base + dir * h}, {c.x * sh, c.y * sh, c.z * sh, c.w}});
      in.tris.push_back({{q, p, base}, {c.x * 0.6f, c.y * 0.6f, c.z * 0.6f, c.w}});
    }
  };
  if (tool == "rotate") {
    circle(o, in.cam.rot * Vec3(1, 0, 0), in.cam.rot * Vec3(0, 1, 0), k * 1.02f, {1, 1, 1, 0.25f}, 1.5f, true);
    for (int i = 0; i < 3; i++) circle(o, axis((i + 1) % 3), axis((i + 2) % 3), k, color(Handle(X + i), kAxis[i]), active_ == X + i ? 5.f : 3.5f, true, active_ != X + i);
    return;
  }
  for (int i = 0; i < 3; i++) {
    Vec3 a = axis(i);
    Vec4 c = color(Handle(X + i), kAxis[i]);
    if (std::fabs(dot(a, eye)) > 0.985f) continue;
    line(o + a * (k * 0.12f), o + a * k, c, 3.5f, true);
    cone(o + a * k * 0.96f, a, tool == "scale" ? k * 0.05f : k * 0.065f, k * 0.2f, c, tool == "scale");
    if (tool == "move" && std::fabs(dot(a, eye)) > 0.2f) {
      Vec3 u = axis((i + 1) % 3), w = axis((i + 2) % 3), p = o + (u + w) * k * 0.26f, x = u * k * 0.2f, y = w * k * 0.2f;
      Vec4 f = color(Handle(YZ + i), kAxis[i]);
      f.w *= active_ == YZ + i || hover_ == YZ + i ? 0.75f : 0.45f;
      in.tris.push_back({{p, p + x, p + x + y}, f});
      in.tris.push_back({{p, p + x + y, p + y}, f});
    }
  }
  if (tool == "scale") cone(o - Vec3(0, k * 0.07f, 0), {0, 1, 0}, k * 0.07f, 0, color(All, {0.92f, 0.94f, 1, 1}), true);
}
}  // namespace zino
