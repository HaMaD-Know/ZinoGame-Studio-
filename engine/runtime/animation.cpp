// Playing animation clips: every track is an offset from where the object is, so clips work wherever a copy stands
// and scripts or physics can keep moving the object at the same time.
#include "runtime/world.h"

namespace zino {

static constexpr float kFade = 0.15f;

static Obj* partOf(World& w, Obj& o, const std::string& name) {
  if (name.empty() || name == o.e.name) return &o;
  for (auto* c : w.children(o.e.id)) if (Obj* f = partOf(w, *c, name)) return f;
  return nullptr;
}
static Acting::Part& part(Acting& a, uint32_t id, bool visual) {
  for (auto& p : a.parts) if (p.id == id) return p;
  Acting::Part p;
  p.id = id;
  p.visual = visual;
  a.parts.push_back(p);
  return a.parts.back();
}
static Acting::Bone& bone(Acting& a, const std::string& n) {
  for (auto& b : a.bones) if (b.name == n) return b;
  a.bones.push_back({n});
  return a.bones.back();
}

void World::animate(Obj& o, const std::string& name) {
  o.plays++;
  if (const Clip* c = o.e.clip(name)) { startClip(o, c, 0); return; }
  if (o.act.clip) startClip(o, nullptr, 0);
  if (o.emote != name) o.emoteT = 0;
  o.emote = o.e.anim = name;
}
float World::animationLength(const Obj& o, const std::string& name) const {
  if (const Clip* c = o.e.clip(name)) return c->length;
  if (o.e.shape.rfind("model:", 0) == 0)
    if (auto m = assets.model(o.e.shape.substr(6))) { int a = m->findAnim(name); if (a >= 0) return m->anims[size_t(a)].length; }
  return name.empty() || o.e.shape != "bot" ? 0.f : 1.5f;
}

void World::startClip(Obj& o, const Clip* c, float fade) {
  Acting& a = o.act;
  for (auto& p : a.parts) { p.p0 = p.p; p.r0 = p.r; p.s0 = p.s; }
  for (auto& b : a.bones) { b.p0 = b.p; b.r0 = b.r; b.w0 = b.w; }
  a.keep = c ? o.e.clips : nullptr;
  a.clip = c;
  a.t = 0;
  a.fade = fade;
  a.on = c != nullptr;
  a.speed = o.e.animSpeed;
  a.ids.clear();
  if (c) for (auto& t : c->tracks) { Obj* k = partOf(*this, o, t.to); a.ids.push_back(k ? k->e.id : 0); }
}

void World::pose(Obj& o, float t) {
  Acting& a = o.act;
  for (auto& p : a.parts) p.hit = false;
  for (auto& b : a.bones) b.hit = false;
  struct Goal { Vec3 p, r, s{1, 1, 1}; };
  std::map<uint32_t, Goal> goals;
  std::map<std::string, Goal> limbs;
  if (a.clip)
    for (size_t i = 0; i < a.clip->tracks.size() && i < a.ids.size(); i++) {
      const Clip::Track& k = a.clip->tracks[i];
      Obj* w = a.ids[i] ? get(a.ids[i]) : nullptr;
      if (!w || k.prop == Clip::Event) continue;
      Vec3 v = k.at(t, a.clip->loop);
      if (!k.bone.empty()) {
        bone(a, k.bone).hit = true;
        (k.prop == Clip::Pos ? limbs[k.bone].p : limbs[k.bone].r) = v;
        continue;
      }
      switch (k.prop) {
        case Clip::Color: w->e.mat.color = w->e.mat.emissive = v; if (w->e.light) w->e.light->color = v; if (w->e.text) w->e.text->color = v; break;
        case Clip::Glow: w->e.mat.glow = std::max(0.f, v.x); break;
        case Clip::Opacity: w->e.mat.opacity = saturate(v.x); break;
        case Clip::Light: if (w->e.light) w->e.light->intensity = std::max(0.f, v.x); break;
        default: {
          // physics decides where characters, cars and falling things are; clips then only change how they look
          part(a, w->e.id, w->character >= 0 || w->bodyDynamic).hit = true;
          Goal& g = goals[w->e.id];
          (k.prop == Clip::Pos ? g.p : k.prop == Clip::Rot ? g.r : g.s) = v;
        }
      }
    }
  float f = a.fade * a.fade * (3 - 2 * a.fade);
  for (size_t i = 0; i < a.parts.size();) {
    Acting::Part& p = a.parts[i];
    const Goal g = p.hit ? goals[p.id] : Goal();
    Vec3 np = lerp(p.p0, g.p, f), nr = lerp(p.r0, g.r, f), ns = lerp(p.s0, g.s, f);
    for (int n = 0; n < 3; n++) if (std::fabs(ns[n]) < 1e-3f) ns[n] = 1e-3f;
    Obj* w = get(p.id);
    if (w && !p.visual) {  // take the old offset away, then put the new one on
      Quat q = normalize(w->e.rot * Quat::euler(p.r).conj());
      Vec3 at = w->e.pos - q * p.p;
      w->e.scale = w->e.scale / p.s * ns;
      w->e.rot = normalize(q * Quat::euler(nr));
      w->e.pos = at + q * np;
    }
    p.p = np;
    p.r = nr;
    p.s = ns;
    if (!w || (!p.hit && a.fade >= 1)) a.parts.erase(a.parts.begin() + long(i)); else i++;
  }
  for (size_t i = 0; i < a.bones.size();) {
    Acting::Bone& b = a.bones[i];
    const Goal g = b.hit ? limbs[b.name] : Goal();
    if (b.w0 <= 0) { b.p0 = g.p; b.r0 = g.r; }  // nothing to come from: only the weight fades
    b.p = lerp(b.p0, b.hit ? g.p : b.p0, f);
    b.r = lerp(b.r0, b.hit ? g.r : b.r0, f);
    b.w = lerp(b.w0, b.hit ? 1.f : 0.f, f);
    if (!b.hit && a.fade >= 1) a.bones.erase(a.bones.begin() + long(i)); else i++;
  }
}

void World::stepClip(Obj& o, float h) {
  Acting& a = o.act;
  a.fade = std::min(1.f, a.fade + h / kFade);
  if (a.on) {
    float from = a.t, to = a.t + h * a.speed, len = a.clip->length;
    const Clip* c = a.clip;
    bool wrap = to >= len;
    a.t = !wrap ? to : c->loop ? std::fmod(to, len) : len;
    if (wrap && !c->loop) a.on = false;
    auto keep = a.keep;  // a script may start another clip while hearing about this one
    for (size_t i = 0; i < c->tracks.size(); i++) {
      if (c->tracks[i].prop != Clip::Event) continue;
      for (auto& k : c->tracks[i].keys)
        if (!k.text.empty() && ((k.t >= from && (k.t < to || (wrap && !c->loop && k.t <= len))) || (wrap && c->loop && k.t < a.t && from > a.t))) {
          Obj* w = i < a.ids.size() ? get(a.ids[i]) : nullptr;
          if (w) send(*w, k.text);
          if (o.dead || a.clip != c) return;
        }
    }
  }
  pose(o, a.t);
}

// ---------------------------------------------------------------- while editing
void World::holdPreview() {
  if (!preview_.id) return;
  for (auto& [id, r] : preview_.rest)
    if (Obj* o = get(id)) {
      o->e.pos = r.p;
      o->e.rot = r.r;
      o->e.scale = r.s;
      o->e.mat = r.mat;
      if (o->e.light) { o->e.light->intensity = r.light; o->e.light->color = r.lightColor; }
      if (o->e.text) o->e.text->color = r.textColor;
      o->prev = {o->e.pos, o->e.scale, o->e.rot};
    }
  preview_.rest.clear();
  if (Obj* o = get(preview_.id)) o->act = Acting();
}
void World::showPreview() {
  Obj* o = preview_.id ? get(preview_.id) : nullptr;
  if (!o || !preview_.clip || playing) return;
  o->act = Acting();
  startClip(*o, &preview_.clip->front(), 1);
  o->act.keep = preview_.clip;
  o->act.on = false;
  std::vector<Obj*> all{o};  // the object and everything on it, so moving any of it can become a key
  for (size_t i = 0; i < all.size(); i++) for (auto* c : children(all[i]->e.id)) all.push_back(c);
  for (Obj* k : all)
    if (!preview_.rest.count(k->e.id))
      preview_.rest[k->e.id] = {k->e.pos, k->e.scale, k->e.rot, k->e.mat, k->e.light ? k->e.light->intensity : 0, k->e.light ? k->e.light->color : Vec3(), k->e.text ? k->e.text->color : Vec3()};
  pose(*o, preview_.t);
  for (auto& [id, r] : preview_.rest) if (Obj* k = get(id)) k->prev = {k->e.pos, k->e.scale, k->e.rot};
}
void World::preview(uint32_t id, const Json* clip, float t) {
  holdPreview();
  if (id != preview_.id) preview_ = {};
  preview_.id = id;
  preview_.t = t;
  if (clip) { preview_.clip = std::make_shared<std::vector<Clip>>(1); preview_.clip->front().read(*clip); }
  showPreview();
}
bool World::previewOffset(const Obj& o, Trs& rel, Vec3& rot) const {
  auto it = preview_.rest.find(o.e.id);
  if (it == preview_.rest.end()) return false;
  const Rest& r = it->second;
  rel.p = r.r.conj() * (o.e.pos - r.p);
  rel.r = normalize(r.r.conj() * o.e.rot);
  rel.s = o.e.scale / r.s;
  rot = toEuler(rel.r);
  return true;
}
}  // namespace zino
