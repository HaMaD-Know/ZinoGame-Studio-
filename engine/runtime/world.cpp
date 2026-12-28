#include "runtime/world.h"
#include <algorithm>
#include <utility>
#include "core/log.h"

namespace zino {
using script::Value;

World::World(Audio* a) : audio(a), phys_(std::make_unique<Physics>()) {
  buildApi(api_);
  vm_ = std::make_unique<script::Vm>(api_, this);
  vm_->onPrint = [this](const std::string& s) { log("info", s); };
  vm_->onError = [this](script::Instance& in, int line, const std::string& msg) {
    std::string id;
    for (auto& [k, p] : programs_) if (p == in.prog) id = k;
    Obj* o = get(in.entity);
    log("error", (o ? o->e.name + ": " : "") + msg, id, line);
  };
}
World::~World() { for (auto& o : objs_) o->scripts.clear(); }

void World::log(const std::string& kind, const std::string& text, const std::string& script, int line) {
  if (onEvent) {
    Json j = Json::object();
    j.set("type", "log");
    j.set("kind", kind);
    j.set("text", text);
    if (!script.empty()) { j.set("script", script); j.set("line", line); }
    onEvent(j);
  } else logSink()(kind == "error" ? LogLevel::Error : kind == "warn" ? LogLevel::Warn : LogLevel::Info, text);
}

// ---------------------------------------------------------------- project and scenes
void World::loadProject(const Json& p) {
  project_ = p;
  for (auto& a : p["assets"].items())
    if (a["data"].isString()) {
      const std::string& s = a["data"].str();
      size_t c = s.rfind(',', 200);
      auto bytes = base64Decode(std::string_view(s).substr(c == std::string::npos ? 0 : c + 1));
      assets.add(a["id"].str(), a["type"].str(), bytes.data(), bytes.size());
    }
  programs_.clear();
  scriptNames_.clear();
  scriptErrors.clear();
  for (auto& s : p["scripts"].items()) {
    std::vector<script::Diagnostic> errs;
    const std::string& id = s["id"].str();
    scriptNames_[id] = s["name"].str();
    auto prog = script::compile(s["code"].str(), api_, errs);
    for (auto& e : errs) scriptErrors.push_back({id, e});
    if (prog) programs_[id] = prog;
  }
  playing = false;
  if (!openScene(p["startScene"].str(""))) openScene(p["scenes"].at(0)["id"].str());
}

bool World::openScene(const std::string& key) {
  const Json* sc = nullptr;
  for (auto& s : project_["scenes"].items()) if (s["id"].str() == key || s["name"].str() == key) { sc = &s; break; }
  if (!sc) return false;
  scene_ = (*sc)["id"].str();
  if (audio) audio->stopAll();
  for (auto& o : objs_) for (auto& s : o->scripts) s->kill();
  objs_.clear();
  byId_.clear();
  preview_ = {};
  phys_ = std::make_unique<Physics>();
  particles.clear();
  lastHit_.clear();
  readEnvironment((*sc)["env"], env);
  sceneEnv = env;
  gravity = {0, -(*sc)["env"]["gravity"].num(20), 0};
  phys_->setGravity(gravity);
  playing = paused = ended = false;
  time = acc_ = 0;
  timeScale = alpha = 1;
  hud = Hud();
  rig = Rig();
  nextId_ = 1;
  playerId = 0;
  for (auto& j : (*sc)["objects"].items()) {
    Entity e;
    e.read(j);
    nextId_ = std::max(nextId_, e.id + 1);
    if (e.id && byId_.count(e.id)) e.id = 0;
    add(std::move(e));
  }
  for (auto& o : objs_) if (o->e.terrain) build(*o);
  for (auto& o : objs_) if (!o->e.terrain) build(*o);
  return true;
}

void World::play() {
  preview(0, nullptr, 0);
  originals_.clear();
  for (auto& o : objs_) originals_.push_back(o->e);
  if (audio) audio->stopAll();
  playing = true;
  paused = ended = false;
  playerId = playerSource_ = 0;
  joined_.clear();
  score = 0;
  shared.clear();
  hud = Hud();
  rig = Rig();
  env = sceneEnv;
  for (size_t i = 0; i < objs_.size(); i++) {
    Obj& o = *objs_[i];
    o.src = o.e.id;
    if (o.e.parent && ((o.e.body && o.e.body->type == "dynamic") || o.e.player || o.e.car)) {  // simulated things move on their own
      Trs w = worldTrs(o);
      o.e.parent = 0;
      o.e.pos = w.p;
      o.e.rot = w.r;
      o.e.scale = w.s;
    }
  }
  for (size_t i = 0; i < objs_.size(); i++) if (objs_[i]->e.terrain) build(*objs_[i]);
  for (size_t i = 0; i < objs_.size(); i++) if (!objs_[i]->e.terrain) build(*objs_[i]);
  for (auto& o : objs_) if (o->e.player && !playerId) playerId = o->e.id;
  for (auto& o : objs_) if (o->e.car && o->e.car->drivable && !playerId) playerId = o->e.id;
  if (Obj* p = get(playerId)) { rig.yaw = p->facing; playerSource_ = playerId; playerStart_ = p->spawn; joined_.push_back(playerId); }
  if (net.client()) { playerId = 0; joined_.clear(); }  // the host says which one is ours
  const Json& s = project_["settings"];
  music = s["music"].str("");
  if (audio) audio->music(music, s["musicVolume"].num(0.5f));
  for (size_t i = 0; i < objs_.size(); i++) { if (!net.client()) attachScripts(*objs_[i]); if (objs_[i]->e.clip(objs_[i]->e.anim)) animate(*objs_[i], objs_[i]->e.anim); }
  if (net.on()) net.sceneStarted();
}
void World::restart() { if (net.client()) net.askRestart(); else nextScene = scene_; }

// ---------------------------------------------------------------- objects
Obj* World::add(Entity e) {
  if (!e.id) e.id = nextId_;
  nextId_ = std::max(nextId_, e.id + 1);
  auto o = std::make_unique<Obj>();
  o->e = std::move(e);
  o->prev = {o->e.pos, o->e.scale, o->e.rot};
  Obj* p = o.get();
  byId_[p->e.id] = p;
  objs_.push_back(std::move(o));
  return p;
}
void World::applyJson(const Json& j) {
  Entity e;
  e.read(j);
  Obj* o = get(e.id);
  bool ground = e.terrain && !(o && o->terrain && o->terrain->desc == e.terrain->desc);
  if (!o) o = add(std::move(e));
  else {
    o->e = std::move(e);
    o->prev = {o->e.pos, o->e.scale, o->e.rot};
    if (!o->e.terrain) o->terrain.reset();
    if (!o->e.scatter) o->scattered.clear();
  }
  build(*o);
  if (ground) for (auto& k : objs_) if (k->e.scatter) makeScatter(*k);
}
Obj* World::find(const std::string& name) const {
  for (auto& o : objs_) if (!o->dead && o->e.name == name) return o.get();
  return nullptr;
}
std::vector<Obj*> World::children(uint32_t id) const {
  std::vector<Obj*> r;
  for (auto& o : objs_) if (!o->dead && o->e.parent == id) r.push_back(o.get());
  return r;
}
void World::remove(uint32_t id) {
  Obj* o = get(id);
  if (!o) return;
  if (playing) fire(*o, "onDestroy");
  net.gone(id);
  o->dead = true;
  for (auto& s : o->scripts) s->kill();
  if (o->soundId && audio) audio->stop(o->soundId);
  for (size_t i = 0; i < objs_.size(); i++) if (!objs_[i]->dead && objs_[i]->e.parent == id) remove(objs_[i]->e.id);
  if (!playing) sweep();
}
void World::sweep() {
  size_t k = 0;
  for (size_t i = 0; i < objs_.size(); i++) {
    if (objs_[i]->dead) {
      removeBodies(*objs_[i]);
      byId_.erase(objs_[i]->e.id);
      continue;
    }
    if (k != i) objs_[k] = std::move(objs_[i]);
    k++;
  }
  objs_.resize(k);
}
bool World::insertCopy(const std::vector<Entity>& from, uint32_t src, uint32_t parent, const Vec3* at, Obj** out) {
  if (objs_.size() > 6000) { log("warn", "Too many objects at once (6000). Destroy some before making more."); return false; }
  const Entity* s = nullptr;
  for (auto& e : from) if (e.id == src) s = &e;
  if (!s) return false;
  Entity e = *s;
  e.id = 0;
  e.parent = parent;
  if (at) { e.pos = *at; e.visible = true; }
  uint32_t origin = src;
  if (&from != &originals_) if (Obj* k = get(src)) origin = k->src;
  Obj* o = add(std::move(e));
  o->src = origin;
  build(*o);
  if (!net.client()) attachScripts(*o);
  if (out) *out = o;
  uint32_t me = o->e.id;
  for (auto& c : from) if (c.parent == src) insertCopy(from, c.id, me, nullptr, nullptr);
  if (Obj* self = playing ? get(me) : nullptr; self && self->e.clip(self->e.anim)) animate(*self, self->e.anim);
  return true;
}
Obj* World::clone(Obj& o, const Vec3* at) {
  std::vector<Entity> set;
  for (auto& k : objs_) if (!k->dead) set.push_back(k->e);
  Vec3 p = at ? *at : o.e.pos;
  Obj* r = nullptr;
  insertCopy(set, o.e.id, at ? 0 : o.e.parent, &p, &r);
  return r;
}
Obj* World::spawn(const std::string& name, Vec3 at) {
  for (auto& e : originals_) if (e.name == name) { Obj* r = nullptr; insertCopy(originals_, e.id, 0, &at, &r); return r; }
  if (Obj* o = find(name)) return clone(*o, &at);
  log("warn", "spawn: there is no object called \"" + name + "\"");
  return nullptr;
}
void World::refresh(Obj& o) { removeBodies(o); build(o); }
void World::setVisible(Obj& o, bool v) {
  if (o.e.visible == v) return;
  o.e.visible = v;
  if (!playing) return;
  if (v) makeBody(o); else removeBodies(o);
  for (auto* c : children(o.e.id)) setVisible(*c, v);
}

void World::attachScripts(Obj& o) {
  for (auto& id : o.e.scripts) {
    std::unique_ptr<ScriptRunner> r = nativeRunner(*this, id, o.e.id);
    if (!r) {
      auto it = programs_.find(id);
      if (it == programs_.end()) continue;
      r = std::make_unique<VmRunner>(*vm_, it->second, o.e.id);
    }
    r->id = id;
    o.scripts.push_back(std::move(r));
  }
}

// ---------------------------------------------------------------- transforms
Mat4 World::world(const Obj& o) const {
  Mat4 m = Mat4::trs(o.e.pos, o.e.rot, o.e.scale);
  uint32_t p = o.e.parent;
  for (int depth = 0; p && depth < 32; depth++) {
    auto it = byId_.find(p);
    if (it == byId_.end()) break;
    m = Mat4::trs(it->second->e.pos, it->second->e.rot, it->second->e.scale) * m;
    p = it->second->e.parent;
  }
  return m;
}
void World::setWorld(Obj& o, Vec3 p, Quat r) {
  if (!finite(p)) return;
  Obj* par = o.e.parent ? get(o.e.parent) : nullptr;
  if (!par) { o.e.pos = p; o.e.rot = normalize(r); return; }
  Mat4 inv = inverse(world(*par));
  o.e.pos = inv.point(p);
  o.e.rot = normalize(worldTrs(*par).r.conj() * r);
}
void World::setWorldPos(Obj& o, Vec3 p) {
  if (!finite(p)) return;
  Obj* par = o.e.parent ? get(o.e.parent) : nullptr;
  o.e.pos = par ? inverse(world(*par)).point(p) : p;
}
Mat4 World::renderMatrix(Obj& o) {
  if (o.stamp == frame) return o.worldCache;
  Trs t{o.e.pos, o.e.scale, o.e.rot};
  if (playing && length(o.e.pos - o.prev.p) < 2.5f) {
    t.p = lerp(o.prev.p, o.e.pos, alpha);
    t.r = slerp(o.prev.r, o.e.rot, alpha);
    t.s = lerp(o.prev.s, o.e.scale, alpha);
  }
  o.stamp = frame;
  o.worldCache = t.mat();
  if (Obj* p = o.e.parent ? get(o.e.parent) : nullptr; p && p != &o) o.worldCache = renderMatrix(*p) * o.worldCache;
  return o.worldCache;
}

// ---------------------------------------------------------------- building bodies
static float figureHeight(const Entity& e, Assets& a, Vec3 s) {
  if (e.shape == "bot") return kBotHeight * s.y;
  if (e.shape.rfind("model:", 0) == 0) if (auto m = a.model(e.shape.substr(6))) return m->size.y * s.y;
  return s.y;
}
void World::build(Obj& o) {
  if (o.e.terrain) {
    if (!o.terrain || !(o.terrain->desc == o.e.terrain->desc)) o.terrain = assets.terrain(o.e.terrain->desc);
    o.e.terrain->desc = o.terrain->desc;
  }
  if (o.e.scatter) makeScatter(o);
  if (playing) {
    Trs w = worldTrs(o);
    o.spawn = w.p;
    o.spawnRot = w.r;
    o.facing = toEuler(w.r).y;
    o.shownAt = w.p;
    makeBody(o);
    if (o.e.sound && o.e.sound->autoplay && audio && o.e.visible) o.soundId = audio->playAt(o.e.sound->name, w.p, o.e.sound->range, o.e.sound->volume, o.e.sound->pitch, o.e.sound->loop);
  }
}
void World::removeBodies(Obj& o) {
  if (o.vehicle >= 0) phys_->removeVehicle(o.vehicle);
  if (o.body >= 0) phys_->removeBody(o.body);
  if (o.character >= 0) phys_->removeCharacter(o.character);
  for (int b : o.extraBodies) phys_->removeBody(b);
  o.extraBodies.clear();
  o.body = o.character = o.vehicle = -1;
}
void World::makeBody(Obj& o) {
  removeBodies(o);
  Entity& e = o.e;
  if (!e.visible) return;
  Trs w = worldTrs(o);
  o.sync = w;
  Vec3 s = vabs(w.s);
  if (e.scatter && e.scatter->solid) {
    bool rocks = e.scatter->kind == "rocks" || e.scatter->kind == "crystals";
    for (auto& g : o.scattered)
      for (auto& m : g.at) {
        if (o.extraBodies.size() >= 3000 || e.scatter->kind == "flowers" || e.scatter->kind == "bushes" || e.scatter->kind == "mushrooms") break;
        Trs t;
        decompose(m, t.p, t.r, t.s);
        BodyDesc d;
        d.entity = e.id;
        d.pos = t.p;
        d.rot = t.r;
        if (rocks) { d.shape = BodyDesc::Convex; for (auto& v : g.mesh[0]->data.v) d.points.push_back(v.pos * t.s); }
        else { d.shape = BodyDesc::Cylinder; d.half = {0.17f * t.s.x, 1.5f * t.s.y, 0}; d.offset = {0, 1.5f * t.s.y, 0}; }
        o.extraBodies.push_back(phys_->addBody(d));
      }
    return;
  }
  if (e.player) {
    float h = figureHeight(e, assets, s), r = e.shape == "bot" ? 0.33f * std::max(s.x, s.z) : std::min(std::max(s.x, s.z) * 0.5f, h * 0.5f);
    bool feet = e.shape == "bot";
    o.character = phys_->addCharacter(w.p - Vec3(0, feet ? 0 : h / 2, 0), h, std::max(0.05f, r), e.id);
    return;
  }
  BodyDesc d;
  d.entity = e.id;
  d.pos = w.p;
  d.rot = w.r;
  bool shown = net.proxy(o);  // the host simulates it, here it only pushes our own player away
  if (e.car) {
    d.motion = shown ? BodyDesc::Kinematic : BodyDesc::Dynamic;
    d.half = kCarHalf * s + Vec3(0, 0.12f * s.y, 0);
    d.offset = {0, 0.18f * s.y, 0};
    d.mass = e.body && e.body->mass > 0 ? e.body->mass : 1300 * s.x * s.y * s.z;
    d.friction = 0.25f;
    d.damping = 0.03f;
    d.spinDamping = 0.35f;
    o.body = phys_->addBody(d);
    o.bodyDynamic = !shown;
    o.bodyStatic = false;
    if (shown) return;
    VehicleDesc v;
    v.body = o.body;
    v.half = kCarHalf * s;
    v.wheelRadius = 0.37f * s.y;
    v.power = e.car->power;
    v.grip = e.car->grip;
    v.steer = e.car->steer;
    o.vehicle = phys_->addVehicle(v);
    return;
  }
  if (o.terrain) {
    d.shape = BodyDesc::HeightField;
    d.heights = o.terrain->h.data();
    d.samples = o.terrain->desc.res;
    d.fieldSize = {o.terrain->desc.size, 1, o.terrain->desc.size};
    d.rot = Quat();
    d.friction = 0.9f;
    o.body = phys_->addBody(d);
    o.bodyDynamic = false;
    o.bodyStatic = true;
    return;
  }
  if (!e.body || e.water) return;
  const BodyCfg& b = *e.body;
  d.motion = b.type == "dynamic" ? shown ? BodyDesc::Kinematic : BodyDesc::Dynamic : b.type == "kinematic" ? BodyDesc::Kinematic : BodyDesc::Static;
  d.mass = b.mass;
  d.friction = b.friction;
  d.bounce = b.bounce;
  d.gravity = b.gravity;
  d.damping = b.drag;
  d.sensor = b.sensor;
  d.lockRotation = b.lockRotation;
  d.flat = b.flat;
  d.fast = b.fast;
  std::string k = b.shape;
  const std::string& sh = e.shape;
  float uni = std::max(s.x, std::max(s.y, s.z)), low = std::min(s.x, std::min(s.y, s.z));
  bool even = uni - low < uni * 0.03f, round = std::fabs(s.x - s.z) < 0.03f * uni;
  if (k == "auto") {
    if (sh == "sphere" && even) k = "sphere";
    else if (sh == "cylinder" && round) k = "cylinder";
    else if (sh == "capsule" && round) k = "capsule";
    else if (sh == "bot") k = "capsule";
    else if (sh.empty() || sh == "cube" || sh == "rounded" || sh == "plane" || sh == "car") k = "box";
    else if (sh == "torus" || sh == "ring" || sh == "arch" || sh == "stairs" || sh.rfind("tree:", 0) == 0 || sh.rfind("model:", 0) == 0) k = d.motion == BodyDesc::Dynamic || d.sensor ? "convex" : "mesh";
    else k = "convex";
  }
  if (k == "mesh" && d.motion == BodyDesc::Dynamic) k = "convex";
  AABB lb = localBounds(o);
  Vec3 half = lb.extent() * s;
  d.offset = lb.center() * w.s;
  d.half = half;
  if (k == "sphere") { d.shape = BodyDesc::Sphere; d.half = Vec3(maxComp(half)); }
  else if (k == "capsule") { d.shape = BodyDesc::Capsule; d.half = {std::min(std::max(half.x, half.z), half.y), half.y, 0}; if (sh == "bot") d.half.x = 0.33f * s.x; }
  else if (k == "cylinder") { d.shape = BodyDesc::Cylinder; d.half = {std::max(half.x, half.z), half.y, 0}; }
  else if (k == "convex" || k == "mesh") {
    auto m = collisionMesh(e, assets);
    if (m && !m->data.v.empty()) {
      d.shape = k == "mesh" ? BodyDesc::Mesh : BodyDesc::Convex;
      d.offset = {};
      size_t skip = k == "convex" ? std::max<size_t>(1, m->data.v.size() / 1500) : 1;
      for (size_t i = 0; i < m->data.v.size(); i += skip) d.points.push_back(m->data.v[i].pos * w.s);
      if (k == "mesh") { d.tris = m->data.i; if (w.s.x * w.s.y * w.s.z < 0) for (size_t i = 0; i + 2 < d.tris.size(); i += 3) std::swap(d.tris[i], d.tris[i + 1]); }
    }
  } else if (sh == "plane") { d.half = {s.x / 2, 0.05f, s.z / 2}; d.offset = {0, -0.05f, 0}; }
  o.body = phys_->addBody(d);
  if (o.body < 0) { d.shape = BodyDesc::Box; d.half = half; d.offset = lb.center() * w.s; o.body = phys_->addBody(d); }
  o.bodyDynamic = d.motion == BodyDesc::Dynamic;
  o.bodyStatic = d.motion == BodyDesc::Static && !d.sensor;
}

void World::makeScatter(Obj& o) {
  const ScatterCfg& s = *o.e.scatter;
  o.scattered.clear();
  struct Kind { const char* name; int tree; float size; };
  static const Kind kinds[] = {{"trees", 0, 1}, {"pines", 1, 1}, {"palms", 2, 1}, {"bushes", 3, 1}, {"rocks", -1, 1.2f}, {"flowers", -1, 0.5f}, {"mushrooms", -1, 0.6f}, {"crystals", -1, 1.4f}, {"forest", 0, 1}};
  const Kind* k = &kinds[0];
  for (auto& q : kinds) if (s.kind == q.name) k = &q;
  int variants = 3;
  for (int v = 0; v < variants; v++) {
    Obj::Scattered g;
    int tree = s.kind == "forest" ? (v == 1 ? 1 : 0) : k->tree;
    if (tree >= 0) {
      std::string base = "tree:" + std::to_string(tree) + ":" + std::to_string(v + 1 + s.seed % 3 * 3);
      g.mesh[0] = assets.shape(base + ":t");
      g.mesh[1] = assets.shape(base + ":l");
      Entity t;
      t.shape = base;
      g.mat[0].pattern = 20;
      g.mat[0].color = {1, 1, 1};
      g.mat[0].roughness = 0.9f;
      static const Vec3 leaf[] = {{0.13f, 0.25f, 0.05f}, {0.05f, 0.14f, 0.055f}, {0.15f, 0.30f, 0.06f}, {0.10f, 0.22f, 0.05f}};
      g.mat[1].color = leaf[tree] * s.color * (0.85f + 0.15f * float(v));
      g.mat[1].leaf = g.mat[1].vertexColor = true;
      g.mat[1].shading = Shading::Foliage;
      g.mat[1].sway = 0.4f;
      g.mat[1].roughness = 0.6f;
    } else {
      static const std::map<std::string, std::string> names = {{"rocks", "rock"}, {"flowers", "flower"}, {"mushrooms", "mushroom"}, {"crystals", "crystal"}};
      g.mesh[0] = assets.shape(names.at(s.kind) + (s.kind == "rocks" || s.kind == "flowers" ? std::to_string(v + 1) : ""));
      Material& m = g.mat[0];
      m.color = s.color;
      m.vertexColor = s.kind == "flowers" || s.kind == "mushrooms";
      if (s.kind == "rocks") { m.pattern = 7; m.worldUV = false; m.scale = 0.6f; }
      if (s.kind == "flowers") { m.sway = 0.25f; m.shading = Shading::Foliage; m.doubleSided = true; }
      if (s.kind == "crystals") { m.color = s.color * Vec3(0.35f, 0.75f, 1); m.roughness = 0.12f; m.emissive = m.color; m.glow = 1.4f; m.shading = Shading::Clearcoat; }
    }
    o.scattered.push_back(std::move(g));
  }
  Rng r(uint64_t(s.seed) * 77 + 5);
  Trs w = worldTrs(o);
  Obj* ground = nullptr;
  for (auto& t : objs_) if (t->terrain && !t->dead) ground = t.get();
  int placed = 0;
  for (int tries = 0; placed < s.count && tries < s.count * 6; tries++) {
    float a = r.range(0, 2 * PI), d = std::sqrt(r.f()) * s.radius, x = w.p.x + std::cos(a) * d, z = w.p.z + std::sin(a) * d, sc = r.range(0.75f, 1.3f) * s.size * k->size, yaw = r.range(0, 360);
    int v = int(r.next() % 3);
    if (d < s.clear) continue;
    float y = w.p.y;
    if (ground) {
      Vec3 gp = ground->e.pos;
      float half = ground->terrain->desc.size * 0.49f;
      if (std::fabs(x - gp.x) > half || std::fabs(z - gp.z) > half) continue;
      y = gp.y + ground->terrain->height(x - gp.x, z - gp.z);
      if (1 - ground->terrain->normal(x - gp.x, z - gp.z).y > s.slope || y < s.minHeight) continue;
      if (waterLevel({x, y, z}) > y + 0.1f && s.kind != "rocks") continue;
    }
    Quat q = Quat::euler({s.kind == "rocks" ? r.range(-20, 20) : r.range(-4, 4), yaw, s.kind == "rocks" ? r.range(-20, 20) : 0});
    Vec3 sv = s.kind == "rocks" ? Vec3(sc * r.range(0.8f, 1.3f), sc * r.range(0.6f, 1.f), sc) : Vec3(sc);
    o.scattered[size_t(v)].at.push_back(Mat4::trs({x, y + (s.kind == "rocks" ? sc * 0.18f : -0.04f * sc), z}, q, sv));
    placed++;
  }
}

// ---------------------------------------------------------------- queries
AABB World::localBounds(const Obj& o) const {
  AABB b;
  auto box = [&](Vec3 c, Vec3 h) { b.add(c - h); b.add(c + h); };
  if (o.terrain) return o.terrain->mesh->data.box;
  if (o.e.shape == "bot") box({0, kBotHeight / 2, 0}, {0.36f, kBotHeight / 2, 0.3f});
  else if (o.e.shape == "car") box({0, 0.2f, 0}, kCarHalf + Vec3(0.05f, 0.35f, 0.05f));
  else if (o.e.water) box({}, {0.5f, 0.02f, 0.5f});
  else if (auto m = collisionMesh(o.e, const_cast<Assets&>(assets)); m && m->data.box.valid()) {
    b = m->data.box;
    if (auto l = o.e.shape.rfind("tree:", 0) == 0 ? collisionMesh(o.e, const_cast<Assets&>(assets), true) : nullptr) b.add(l->data.box);
  } else box({}, Vec3(o.e.body ? 0.5f : 0.3f));
  return b;
}
AABB World::bounds(const Obj& o) const { return localBounds(o).transformed(world(o)); }

uint32_t World::pick(const Ray& r, float* dist, Vec3* normal, const std::function<bool(const Obj&)>& skip) {
  float best = 1e9f;
  uint32_t id = 0;
  for (auto& op : objs_) {
    Obj& o = *op;
    if (o.dead || (skip && skip(o)) || (playing && !o.e.visible)) continue;
    Mat4 m = world(o), inv = inverse(m);
    Ray l{inv.point(r.o), inv.dir(r.d)};  // not normalised: t stays in world units
    float t;
    if (!localBounds(o).hit(l, t) || t > best) continue;
    Vec3 n;
    auto test = [&](const MeshData& d) { if (d.raycast(l, best, &n)) { id = o.e.id; if (normal) { Mat4 it = inverse(m); *normal = normalize(Vec3(dot(it.col(0), n), dot(it.col(1), n), dot(it.col(2), n))); } } };
    if (o.terrain) test(o.terrain->mesh->data);
    else if (auto c = o.e.water ? nullptr : collisionMesh(o.e, assets)) {
      test(c->data);
      if (o.e.shape.rfind("tree:", 0) == 0) if (auto lv = collisionMesh(o.e, assets, true)) test(lv->data);
    } else if (t < best && t > 0) { best = t; id = o.e.id; if (normal) *normal = {0, 1, 0}; }
  }
  if (dist) *dist = best;
  return id;
}
float World::groundHeight(float x, float z) const {
  for (auto& o : objs_) if (o->terrain && !o->dead) return o->e.pos.y + o->terrain->height(x - o->e.pos.x, z - o->e.pos.z);
  return 0;
}
float World::waterLevel(Vec3 p) const {
  for (auto& o : objs_) {
    if (!o->e.water || o->dead || !o->e.visible) continue;
    Trs w = worldTrs(*o);
    Vec3 l = w.r.conj() * (p - w.p);
    if (std::fabs(l.x) < std::fabs(w.s.x) / 2 && std::fabs(l.z) < std::fabs(w.s.z) / 2 && p.y > w.p.y - 60) return w.p.y;
  }
  return -1e9f;
}

// ---------------------------------------------------------------- events
void World::fire(Obj& o, const std::string& ev, std::vector<Value> args, bool skip) {
  for (size_t i = 0; i < o.scripts.size(); i++) o.scripts[i]->fire(ev, args, skip);
}
void World::broadcast(const std::string& m) { for (size_t i = 0; i < objs_.size(); i++) if (!objs_[i]->dead) send(*objs_[i], m); }
void World::send(Obj& o, const std::string& m) { fire(o, "onMessage", {Value::Str(m)}); }

void World::contacts() {
  int sounds = 0;
  for (auto& c : phys_->takeEvents()) {
    Obj *a = get(c.a), *b = get(c.b);
    if (!a || !b) continue;
    auto sensor = [](Obj* o) { return o->e.body && o->e.body->sensor; };
    bool trig = c.sensor || sensor(a) || sensor(b);
    if (c.begin) { a->touching.insert(c.b); b->touching.insert(c.a); } else { a->touching.erase(c.b); b->touching.erase(c.a); }
    const char* ev = trig ? (c.begin ? "onTrigger" : "onTriggerEnd") : (c.begin ? "onCollision" : "onCollisionEnd");
    fire(*a, ev, {Value::Int(int(c.b))});
    if (!b->dead) fire(*b, ev, {Value::Int(int(c.a))});
    if (c.begin && !trig && c.speed > 2.2f && time > 0.5f && audio && sounds < 3 && (a->bodyDynamic || b->bodyDynamic) && a->character < 0 && b->character < 0) {
      float& last = lastHit_[{c.a, c.b}];
      if (time - last > 0.2f) { last = time; sounds++; soundAt("thud", c.pos, 30, saturate(c.speed / 14) * 0.6f, rng.range(0.85f, 1.15f)); }
    }
  }
}

// ---------------------------------------------------------------- stepping
void World::update(float dt) {
  clock += dt;
  dt = std::min(dt, 0.1f);
  if (!nextScene.empty()) {
    std::string n = std::exchange(nextScene, "");
    if (openScene(n)) play();
    else log("error", "There is no scene called \"" + n + "\"");
  }
  if (playing && !paused) {
    acc_ += dt * clamp(timeScale, 0.f, 4.f);
    int n = 0;
    while (acc_ >= kStep && n++ < 8 && nextScene.empty()) {
      acc_ -= kStep;
      step();
      input.pressed.clear();
      input.tapped = false;
    }
    if (n >= 8) acc_ = 0;  // the device can't keep up: slow down instead of spiralling
    alpha = acc_ / kStep;
    updateParticles(dt * clamp(timeScale, 0.f, 4.f));
  } else {
    alpha = 1;
    if (!playing) updateParticles(dt);
  }
  net.tick(dt);
  frame++;
  if (playing) updateCamera(dt);
  input.look = {};
  input.zoom = 0;
}

void World::step() {
  const float h = kStep;
  if (net.client()) { stepShown(h); return; }
  time += h;
  size_t n = objs_.size();
  for (size_t i = 0; i < n; i++) { Obj& o = *objs_[i]; o.prev = {o.e.pos, o.e.scale, o.e.rot}; }
  net.beforeScripts();
  if (input.tapped) { float d; if (uint32_t id = pick(input.pointer, &d)) if (Obj* o = get(id)) fire(*o, "onClick"); }
  auto keys = [&](const std::set<std::string>& pressed, const Net::Player* who) {  // a script on a character only hears its own player
    for (auto& k : std::set<std::string>(pressed))
      for (size_t i = 0; i < n; i++) {
        if (objs_[i]->scripts.empty() || objs_[i]->dead) continue;
        if (net.many()) if (auto* own = net.playerOf(objs_[i]->e.id); own && own != who) continue;
        fire(*objs_[i], "onKey", {Value::Str(k)});
      }
  };
  keys(input.pressed, net.me());
  for (auto& p : net.players) {
    if (!p->peer) continue;
    for (uint32_t id : std::exchange(p->taps, {})) if (Obj* o = get(id)) fire(*o, "onClick");
    keys(p->input.pressed, p.get());
  }
  for (size_t i = 0; i < n; i++) {
    Obj& o = *objs_[i];
    if (o.scripts.empty() || o.dead) continue;
    if (!o.started) { o.started = true; fire(o, "start"); }
    fire(o, "update", {Value::Float(h)}, true);
  }
  for (uint32_t id : std::exchange(joined_, {})) if (get(id)) for (size_t i = 0; i < n; i++) if (!objs_[i]->dead) fire(*objs_[i], "onPlayerJoin", {Value::Int(int(id))});
  for (size_t i = 0; i < n; i++) for (size_t k = 0; k < objs_[i]->scripts.size() && !objs_[i]->dead; k++) objs_[i]->scripts[k]->step(time);
  net.afterScripts();
  for (size_t i = 0; i < n; i++) {
    Obj& o = *objs_[i];
    if (o.dead) continue;
    if (o.gliding) {
      o.glideT += h;
      float t = o.glideLen > 0 ? saturate(o.glideT / o.glideLen) : 1;
      setWorldPos(o, lerp(o.from, o.to, t * t * (3 - 2 * t)));
      if (t >= 1) o.gliding = false;
    }
    if (o.act.clip || !o.act.parts.empty() || !o.act.bones.empty()) stepClip(o, h);
    if (o.dead) continue;
    if (o.character >= 0) stepPlayer(o, h);
    if (o.vehicle >= 0) stepCar(o, h);
    if (o.soundId && audio && o.e.sound) audio->update(o.soundId, o.e.sound->volume, o.e.sound->pitch, worldTrs(o).p);
  }
  for (auto& p : net.players) p->input.pressed.clear();
  syncBodies(h);
  stepWater(h);
  phys_->step(h);
  readBodies();
  contacts();
  sweep();
}
void World::stepShown(float h) {
  time += h;
  for (auto& o : objs_) o->prev = {o->e.pos, o->e.scale, o->e.rot};
  net.capture();
  for (size_t i = 0; i < objs_.size(); i++) { Obj& o = *objs_[i]; if (!o.dead && (o.act.clip || !o.act.parts.empty() || !o.act.bones.empty())) stepClip(o, h); }
  net.before(h);
  for (auto& op : objs_) {
    Obj& o = *op;
    if (o.dead) continue;
    if (net.proxy(o)) {
      if (o.e.shape == "bot" || o.character >= 0) {
        Vec3 now = worldTrs(o).p, d = (now - o.shownAt) / h;
        o.shownAt = now;
        gait(o, length(d) < 60 ? d : Vec3(), h);
        o.facing = toEuler(o.e.rot).y;
        o.air = o.grounded ? 0 : o.air + h;
      } else if (o.e.car) {
        o.gait = length(o.e.pos - o.prev.p) / h;
        o.stride += dot(o.e.pos - o.prev.p, o.e.rot * Vec3(0, 0, -1)) / 0.37f;
      }
    } else {
      if (o.character >= 0) stepPlayer(o, h);
      if (o.vehicle >= 0) stepCar(o, h);
    }
    if (o.soundId && audio && o.e.sound) audio->update(o.soundId, o.e.sound->volume, o.e.sound->pitch, worldTrs(o).p);
  }
  syncBodies(h);
  stepWater(h);
  phys_->step(h);
  readBodies();
  phys_->takeEvents();
  sweep();
}
void World::stepWater(float h) {
  for (auto& o : objs_)
    if (o->e.water && o->e.visible && !o->dead) {
      Trs w = worldTrs(*o);
      AABB a;
      Vec3 half{std::fabs(w.s.x) / 2, 30, std::fabs(w.s.z) / 2};
      a.add(w.p - half - Vec3(0, 30, 0));
      a.add(w.p + Vec3(half.x, 2, half.z));
      phys_->buoyancy(a, w.p.y, h);
    }
}

void World::syncBodies(float h) {
  for (auto& op : objs_) {
    Obj& o = *op;
    if (o.dead || (o.body < 0 && o.character < 0) || o.terrain) continue;
    Trs w = worldTrs(o);
    bool scaled = length(w.s - o.sync.s) > 1e-3f * maxComp(vabs(w.s)) + 1e-4f;
    bool moved = length(w.p - o.sync.p) > 1e-5f || std::fabs(w.r.x * o.sync.r.x + w.r.y * o.sync.r.y + w.r.z * o.sync.r.z + w.r.w * o.sync.r.w) < 0.9999999f;
    if (scaled) { Vec3 v = o.bodyDynamic ? phys_->velocity(o.body) : Vec3(), s = o.bodyDynamic ? phys_->spin(o.body) : Vec3(); makeBody(o); if (o.bodyDynamic) { phys_->setVelocity(o.body, v); phys_->setSpin(o.body, s); } continue; }
    if (o.character >= 0) {
      if (length(w.p - o.sync.p) > 1e-4f) phys_->setCharacterPos(o.character, w.p - Vec3(0, o.e.shape == "bot" ? 0 : figureHeight(o.e, assets, vabs(w.s)) / 2, 0));
      o.sync = w;
      continue;
    }
    if (o.bodyDynamic) { if (moved) { phys_->setTransform(o.body, w.p, w.r); o.sync = w; } continue; }
    if (o.bodyStatic) {
      if (!moved) continue;
      // first time a static object moves: turn it into a moving platform
      phys_->removeBody(o.body);
      Vec3 p = o.e.pos;
      Quat r = o.e.rot;
      std::string t = o.e.body->type;
      Trs old = o.sync;
      setWorld(o, old.p, old.r);
      o.e.body->type = "kinematic";
      o.body = -1;
      makeBody(o);
      o.e.body->type = t;
      o.e.pos = p;
      o.e.rot = r;
    }
    if (length(w.p - o.sync.p) > 3) phys_->setTransform(o.body, w.p, w.r);  // teleport: don't sweep things along
    phys_->moveTo(o.body, w.p, w.r, h);
    o.sync = w;
  }
}
void World::readBodies() {
  for (auto& op : objs_) {
    Obj& o = *op;
    if (o.dead) continue;
    if (o.bodyDynamic && o.body >= 0) {
      phys_->transform(o.body, o.e.pos, o.e.rot);
      o.sync.p = o.e.pos;
      o.sync.r = o.e.rot;
    }
    if (net.proxy(o)) continue;
    if (net.host()) if (auto* p = net.character(o.e.id); p && p->peer && p->heard) continue;  // that computer notices itself
    if ((o.bodyDynamic || o.character >= 0) && o.e.pos.y < std::min(o.spawn.y, 0.f) - 60) {
      if (o.character >= 0 || o.vehicle >= 0) {  // fell off the world: back to the start
        respawn(o);
        net.fell++;
        send(o, "fell");
      } else if (o.e.pos.y < -400) remove(o.e.id);
    }
  }
}
void World::respawn(Obj& o) {
  o.vel = {};
  o.vy = o.gas = o.steer = 0;
  o.gliding = false;
  setWorldPos(o, o.spawn);
  o.prev.p = o.e.pos;
  if (o.character < 0) { setWorld(o, o.spawn, o.spawnRot); o.prev.r = o.e.rot; }
  if (o.body >= 0 && o.bodyDynamic) { phys_->setTransform(o.body, o.spawn, o.spawnRot); phys_->setVelocity(o.body, {}); phys_->setSpin(o.body, {}); }
  if (o.character >= 0) phys_->setCharacterPos(o.character, o.spawn - Vec3(0, o.e.shape == "bot" ? 0 : figureHeight(o.e, assets, vabs(o.e.scale)) / 2, 0));
  o.sync.p = o.spawn;
  if (o.character < 0) o.sync.r = o.spawnRot;
}
void World::explode(Vec3 at, float radius, float power) {
  phys_->explode(at, radius, power);
  for (auto& o : objs_)
    if (o->character >= 0 && !o->dead) {
      Vec3 d = worldTrs(*o).p + Vec3(0, 0.8f, 0) - at;
      float k = saturate(1 - length(d) / radius);
      if (k > 0) { Vec3 v = normalize(d) * (power * k); o->vel += Vec3(v.x, 0, v.z); o->vy = std::max(o->vy, v.y + power * k * 0.4f); }
    }
  explosion(at, radius);
  if (net.many()) { Json e = Json::object(); e.set("k", "boom"); e.set("x", at); e.set("r", radius); net.event(e); }
}
void World::explosion(Vec3 at, float radius) {
  burst("explosion", at, std::max(0.6f, radius / 6), {}, std::max(0.5f, radius / 6));
  if (audio) audio->playAt("explosion", at, 80, 1, rng.range(0.85f, 1.1f));
  float k = saturate(1 - length(camera.pos - at) / (radius * 5 + 10));
  if (k > 0) { rig.shake = std::max(rig.shake, 0.5f * k); rig.shakeTime = std::max(rig.shakeTime, 0.5f); }
}

// ---------------------------------------------------------------- who a script talks to when several people play
Obj* World::playerFor(uint32_t self) const {
  if (!net.many()) return get(playerId);
  if (auto* p = net.playerOf(self)) if (Obj* o = get(p->obj)) return o;
  Obj *me = get(self), *best = nullptr;
  if (!me) return get(playerId);
  Vec3 at = worldTrs(*me).p;
  float near = 1e30f;
  for (auto& p : net.players) if (Obj* o = get(p->obj)) { float d = length(worldTrs(*o).p - at) + (o->e.visible ? 0.f : 1e6f); if (d < near) { near = d; best = o; } }
  return best;
}
void World::screens(uint32_t self, const std::function<void(Hud&, Rig&)>& f) {
  if (!net.host()) { f(hud, rig); return; }
  if (auto* p = net.playerOf(self)) { if (p->peer) f(p->hud, p->rig); else f(hud, rig); return; }
  f(net.everyone, net.everyoneRig);
  f(hud, rig);
  for (auto& p : net.players) if (p->peer) f(p->hud, p->rig);
}
const Net::Player* World::watcher(uint32_t self) const {
  auto* p = net.many() ? net.playerOf(self) : nullptr;
  return p && p->peer ? p : nullptr;
}
bool World::anyInput(uint32_t self, const std::function<bool(const Input&)>& f) const {
  if (!net.many()) return f(input);
  auto* own = net.playerOf(self);
  for (auto& p : net.players) if ((!own || own == p.get()) && f(p->peer ? p->input : input)) return true;
  return false;
}
void World::sound(uint32_t self, const std::string& name, float volume, float pitch) {
  auto* own = net.many() ? net.playerOf(self) : nullptr;
  if (audio && (!own || !own->peer)) audio->play(name, volume, pitch);
  if (!net.many() || (own && !own->peer)) return;
  Json e = Json::object();
  e.set("k", "snd");
  e.set("n", name);
  e.set("v", volume);
  e.set("p", pitch);
  net.event(e, own);
}
void World::soundAt(const std::string& name, Vec3 at, float range, float volume, float pitch) {
  if (audio) audio->playAt(name, at, range, volume, pitch);
  if (!net.many()) return;
  Json e = Json::object();
  e.set("k", "sat");
  e.set("n", name);
  e.set("x", at);
  e.set("r", range);
  e.set("v", volume);
  if (pitch != 1) e.set("p", pitch);
  net.event(e);
}
void World::effect(const std::string& preset, Vec3 at, float amount) {
  burst(preset, at, amount);
  if (!net.many()) return;
  Json e = Json::object();
  e.set("k", "fx");
  e.set("n", preset);
  e.set("x", at);
  e.set("a", amount);
  net.event(e);
}
}  // namespace zino
