// Playing together: what is sent between the host and the others, and how both sides use it.
#include "runtime/net.h"
#include <chrono>
#include <random>
#include <utility>
#include "runtime/world.h"

namespace zino {
namespace {
constexpr uint32_t kVersion = 1;
enum : uint8_t { mPlaces = 1, mInput, mHello, mWelcome, mRefuse, mNotes };
const Vec3 kColors[] = {{0.90f, 0.16f, 0.12f}, {0.10f, 0.42f, 0.95f}, {0.14f, 0.68f, 0.22f}, {0.98f, 0.62f, 0.05f}, {0.55f, 0.20f, 0.85f}, {0.05f, 0.70f, 0.72f}, {0.95f, 0.32f, 0.60f}, {0.45f, 0.30f, 0.16f}};

struct Hash {
  uint64_t h = 1469598103934665603ull;
  void bits(uint64_t v) { h = (h ^ v) * 1099511628211ull; h ^= h >> 29; }
  void f(float v) { uint32_t k; std::memcpy(&k, &v, 4); bits(k); }
  void v(Vec3 a) { f(a.x); f(a.y); f(a.z); }
  void s(const std::string& t) { bits(t.empty() ? 0 : std::hash<std::string>()(t)); }
};
float tidy(float v) { return std::isfinite(v) ? std::round(v * 1000) / 1000 : 0; }
Json tidy(Vec3 v) { return Json(Vec3(tidy(v.x), tidy(v.y), tidy(v.z))); }
Json tidy(Quat q) { Json a = Json::array(); for (float f : {q.x, q.y, q.z, q.w}) a.push(std::round(f * 1e5f) / 1e5f); return a; }
float real(const Json& j, float d = 0) { float v = j.num(d); return std::isfinite(v) ? v : d; }
Vec3 vec(const Json& j, Vec3 d = {}) { Vec3 v = j.vec3(d); return finite(v) ? v : d; }
Quat quat(const Json& j) {
  if (j.size() != 4) return {};
  Quat q{real(j.at(0)), real(j.at(1)), real(j.at(2)), real(j.at(3))};
  float l = q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w;
  return l > 1e-6f ? normalize(q) : Quat();
}
bool same(Quat a, Quat b) { return std::fabs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w) > 0.99999f; }
bool same(Vec3 a, Vec3 b, float e = 0.002f) { Vec3 d = a - b; return std::fabs(d.x) < e && std::fabs(d.y) < e && std::fabs(d.z) < e; }
int8_t small(float v, float scale) { return int8_t(std::lround(clamp(v * scale, -127.f, 127.f))); }
float yawOf(Quat q) { Vec3 f = q * Vec3(0, 0, -1); return degrees(std::atan2(-f.x, -f.z)); }
std::string cleanName(const std::string& s) {
  std::string o;
  for (char c : s) if ((unsigned char)c >= 32 && c != 127) o += c;
  if (o.size() > 24) { size_t k = 24; while (k && (o[k] & 0xC0) == 0x80) k--; o.resize(k); }
  return o;
}
bool visualTrack(const Obj& o) { for (auto& p : o.act.parts) if (p.visual) return true; return false; }
}  // namespace

// ---------------------------------------------------------------- start and end
void Net::start(Role r, const std::string& name, int mtu, int budget, int rate, int most) {
  stop();
  role = r;
  name_ = cleanName(name);
  mtu_ = clamp(mtu, 300, 60000);
  budget_ = std::max(1, budget);
  rate_ = clamp(rate, 2, 60);
  most_ = clamp(most, 2, 32);
  std::random_device rd;
  token_ = rd() | 1u;
  Hash h;
  h.bits(kVersion);
  h.bits(w_.api().all().size());
  h.s(w_.project()["scenes"].dump());
  h.s(w_.project()["scripts"].dump());
  project_ = uint32_t(h.h ^ h.h >> 32);
  if (host()) {
    auto p = std::make_unique<Player>();
    p->num = num = 1;
    p->token = token_;
    p->name = name_.empty() ? "Player 1" : name_;
    p->started = true;
    players.push_back(std::move(p));
  }
}
void Net::stop() {
  role = Off;
  num = 0;
  players.clear();
  everyone = Hud();
  everyoneRig = Rig();
  out_.clear();
  rep_.clear();
  tracks_.clear();
  notes_.clear();
  presses_.clear();
  goneOriginals_.clear();
  leaving_.clear();
  part_.clear();
  notice.clear();
  noticeUntil = 0;
  first_ = 1;
  epoch_ = noteEpoch_ = seq_ = seen_ = press_ = movesDone_ = heardNote_ = fell = 0;
  sentWorld_.clear();
  sentPlayers_.clear();
  acc_ = stateWait_ = silence = nudgeFor_ = 0;
  dayTo_ = -1;
}
const Entity* Net::original(uint32_t id) const {
  if (id) for (auto& e : w_.originals_) if (e.id == id) return &e;
  return nullptr;
}
bool Net::proxy(const Obj& o) const { if (!client()) return false; Player* p = me(); return !p || o.e.id != p->obj; }
Net::Player* Net::character(uint32_t id) const { if (id) for (auto& p : players) if (p->obj == id) return p.get(); return nullptr; }
Net::Player* Net::playerOf(uint32_t id) const {
  if (players.empty()) return nullptr;
  for (int depth = 0; id && depth < 32; depth++) {
    if (Player* p = character(id)) return p;
    Obj* o = w_.get(id);
    id = o ? o->e.parent : 0;
  }
  return nullptr;
}
void Net::tell(const std::string& text) { notice = text; noticeUntil = w_.clock + 3.5; }

// ---------------------------------------------------------------- messages come in
void Net::receive(int peer, const uint8_t* data, size_t size) {
  Reader r(data, size);
  uint32_t kind = r.u8();
  if (host()) {
    Player* p = nullptr;
    for (auto& q : players) if (q->peer == peer && peer > 0) p = q.get();
    if (kind == mHello) {
      uint32_t token = r.u32(), version = r.u8(), project = r.u32();
      std::string name = cleanName(r.str(200));
      if (r.bad || peer <= 0) return;
      std::string no = version != kVersion || project != project_ ? "The host plays a different version of this game." : !p && int(players.size()) >= most_ ? "This game is full." : "";
      if (!no.empty()) { Writer w; w.u8(mRefuse); w.str(no); send(peer, w); return; }
      if (p && p->token == token) { p->quiet = 0; welcome(*p); return; }
      if (p) left(peer);  // the same connection, but the page was opened again
      join(peer, token, name);
    } else if (kind == mInput && p) { p->quiet = 0; readInput(*p, r); }
    return;
  }
  if (!client()) return;
  if (kind == mWelcome) {
    uint32_t token = r.u32();
    int n = int(r.u8());
    uint32_t base = r.u32(), epoch = r.u32();
    int rate = int(r.u8());
    if (r.bad || token != token_ || n < 1 || rate < 1) return;
    silence = 0;
    if (num == n) return;
    num = n;
    heardNote_ = base;
    noteEpoch_ = epoch;
    part_.clear();
    delay_ = 1.7f / float(rate) + 0.035f;
  } else if (kind == mRefuse && !num) {
    std::string why = r.str(300);
    if (r.bad) return;
    if (w_.onEvent) { Json j = Json::object(); j.set("type", "net"); j.set("what", "refused"); j.set("text", why); w_.onEvent(j); }
    stop();
  } else if (num && kind == mPlaces) { silence = 0; readState(r); }
  else if (num && kind == mNotes) { silence = 0; readNotes(r); }
}
void Net::join(int peer, uint32_t token, const std::string& name) {
  bool first = players.size() < 2;
  auto p = std::make_unique<Player>();
  p->peer = peer;
  p->token = token;
  p->num = 2;
  while (number(p->num)) p->num++;
  p->name = name.empty() ? "Player " + std::to_string(p->num) : name;
  p->hud = everyone;
  p->rig = everyoneRig;
  if (first) {  // nobody listened until now
    first_ += uint32_t(notes_.size());
    notes_.clear();
    sentWorld_.clear();
    for (auto& o : w_.objs_) if (!o->dead) {
      auto [it, fresh] = rep_.try_emplace(o->e.id);
      Rep& r = it->second;
      r.look = lookHash(*o, false);
      if (fresh) { r.spawned = r.touched = true; r.look0 = r.look; r.p0 = o->e.pos; r.r0 = o->e.rot; r.s0 = Vec3(1e9f); }
      r.p = o->e.pos; r.r = o->e.rot; r.s = o->e.scale;
      r.again = 0;
    }
  }
  p->ack = first_ + uint32_t(notes_.size()) - 1;
  Player& q = *p;
  players.push_back(std::move(p));
  welcome(q);
  sentPlayers_.clear();
  if (w_.playing) {
    giveCharacter(q);
    catchUp(q);
    w_.joined_.push_back(q.obj);
  }
  tell(q.name + " joined");
  Json e = Json::object();
  e.set("k", "say");
  e.set("t", notice);
  for (auto& o : players) if (o->peer && o.get() != &q) event(e, o.get());
  if (w_.onEvent) { Json j = Json::object(); j.set("type", "net"); j.set("what", "joined"); j.set("name", q.name); j.set("players", int(players.size())); w_.onEvent(j); }
}
void Net::welcome(const Player& p) {
  Writer w;
  w.u8(mWelcome);
  w.u32(p.token);
  w.u8(uint32_t(p.num));
  w.u32(p.ack);
  w.u32(epoch_);
  w.u8(uint32_t(rate_));
  send(p.peer, w);
}
void Net::left(int peer) {
  if (!host()) return;
  for (size_t i = 0; i < players.size(); i++) {
    if (players[i]->peer != peer || !peer) continue;
    Player p = std::move(*players[i]);
    if (w_.playing && w_.get(p.obj)) {  // the character stays for one more step, so that scripts can look at it
      for (size_t k = 0; k < w_.objs_.size(); k++) if (!w_.objs_[k]->dead) w_.fire(*w_.objs_[k], "onPlayerLeave", {script::Value::Int(int(p.obj))});
      leaving_.push_back(p.obj);
    }
    players.erase(players.begin() + long(i));
    sentPlayers_.clear();
    tell(p.name + " left");
    Json e = Json::object();
    e.set("k", "say");
    e.set("t", notice);
    event(e);
    if (w_.onEvent) { Json j = Json::object(); j.set("type", "net"); j.set("what", "left"); j.set("name", p.name); j.set("players", int(players.size())); w_.onEvent(j); }
    return;
  }
}

// ---------------------------------------------------------------- characters
void Net::sceneStarted() {
  rep_.clear();
  tracks_.clear();
  leaving_.clear();
  goneOriginals_.clear();
  everyone = Hud();
  everyoneRig = Rig();
  nudgeFor_ = 0;
  for (auto& o : w_.objs_) {
    Rep r;
    r.look = r.look0 = lookHash(*o, false);
    r.p = r.p0 = o->e.pos;
    r.r = r.r0 = o->e.rot;
    r.s = r.s0 = o->e.scale;
    r.refresh = w_.rng.range(1, 4);
    rep_[o->e.id] = r;
  }
  if (client()) { presses_.clear(); return; }
  epoch_++;
  notes_.clear();  // about objects that are gone now; nobody is told to skip them, so the numbers go on
  first_ = 1;
  for (auto& p : players) {
    p->hud = Hud();
    p->rig = Rig();
    p->rig.yaw = w_.rig.yaw;
    p->points = 0;
    p->ack = 0;
    p->sent.clear();
    p->taps.clear();
    p->input = Input();
  }
  sentWorld_.clear();
  sentPlayers_.clear();
  for (auto& p : players) if (!p->peer) p->obj = w_.playerId;
  if (!many()) return;
  Json e = Json::object();
  e.set("k", "scene");
  e.set("e", int(epoch_));
  e.set("s", w_.scene_);
  e.set("t", w_.time);
  note(0, e.dump());
  for (auto& p : players) if (p->peer) { giveCharacter(*p); w_.joined_.push_back(p->obj); }
}
void Net::giveCharacter(Player& p) {
  p.obj = 0;
  p.heard = p.put = p.pushed = p.turned = false;
  p.moves = p.movesSeen = 0;
  const Entity* s = original(w_.playerSource_);
  if (!s) return;
  bool car = s->car && !s->player;
  Vec3 start = w_.playerStart_, at = start;
  RayHit h;
  if (w_.phys_->raycast(start + Vec3(0, 1, 0), {0, -1, 0}, 30, h, w_.playerId)) {
    float floor = h.pos.y;
    for (int k = 0; k < 14; k++) {
      float a = float(p.num - 2 + k) * 1.05f, r = (car ? 4.5f : 1.6f) * (k < 6 ? 1.f : 1.8f);
      Vec3 c = start + Vec3(std::cos(a) * r, 0, std::sin(a) * r);
      if (!w_.phys_->raycast(c + Vec3(0, 2.2f, 0), {0, -1, 0}, 6, h) || std::fabs(h.pos.y - floor) > 0.9f) continue;
      if (Obj* on = w_.get(h.entity); on && (on->character >= 0 || on->vehicle >= 0)) continue;
      at = {c.x, start.y + h.pos.y - floor, c.z};
      break;
    }
  }
  Obj* o = nullptr;
  if (!w_.insertCopy(w_.originals_, s->id, 0, &at, &o) || !o) return;
  o->e.mat.color = o->e.mat.emissive = kColors[size_t(p.num - 1) % std::size(kColors)];
  if (o->e.camera) o->e.camera.reset();
  p.obj = o->e.id;
  p.pos = at;
  p.rot = o->e.rot;
  p.facing = p.rig.yaw = o->facing;
}
void Net::catchUp(Player& p) {
  Json e = Json::object();
  e.set("k", "scene");
  e.set("e", int(epoch_));
  e.set("s", w_.scene_);
  e.set("t", w_.time);
  note(p.num, e.dump());
  if (!goneOriginals_.empty()) {
    Json g = Json::object(), ids = Json::array();
    for (uint32_t id : goneOriginals_) ids.push(int(id));
    g.set("k", "-");
    g.set("i", ids);
    note(p.num, g.dump());
  }
  for (auto& op : w_.objs_) {
    Obj& o = *op;
    if (o.dead) continue;
    auto it = rep_.find(o.e.id);
    if (it == rep_.end()) continue;  // new since the last message: everybody hears about it in a moment
    Rep& r = it->second;
    if (r.spawned || lookHash(o, false) != r.look0 || !same(o.e.pos, r.p0) || !same(o.e.rot, r.r0) || !same(o.e.scale, r.s0)) note(p.num, lookOf(o, true).dump());
  }
  Json w = worldState();
  note(p.num, w.dump());
}
void Net::gone(uint32_t id) {
  if (!host()) return;
  auto it = rep_.find(id);
  if (it == rep_.end()) return;
  bool spawned = it->second.spawned;
  rep_.erase(it);
  if (!spawned) goneOriginals_.push_back(id);
  if (!many()) return;
  Json g = Json::object(), ids = Json::array();
  ids.push(int(id));
  g.set("k", "-");
  g.set("i", ids);
  note(0, g.dump());
}

// ---------------------------------------------------------------- scripts move players
void Net::beforeScripts() {
  for (auto& p : players) if (Obj* o = p->peer ? w_.get(p->obj) : nullptr) {
    p->was = o->e.pos;
    p->wasRot = o->e.rot;
    p->wasSpawn = o->spawn;
    p->wasVel = o->character >= 0 ? o->vel + Vec3(0, o->vy, 0) : w_.phys_->velocity(o->body);
  }
}
void Net::afterScripts() {
  for (auto& p : players) if (Obj* o = p->peer ? w_.get(p->obj) : nullptr) {
    Vec3 v = o->character >= 0 ? o->vel + Vec3(0, o->vy, 0) : w_.phys_->velocity(o->body);
    p->put |= o->gliding || length(o->e.pos - p->was) > 1e-4f || length(o->spawn - p->wasSpawn) > 1e-4f;
    p->turned |= !same(o->e.rot, p->wasRot);
    p->pushed |= length(v - p->wasVel) > 1e-3f;
  }
  for (uint32_t id : std::exchange(leaving_, {})) w_.remove(id);
}
bool Net::drive(Obj& o, float h) {
  if (!host()) return false;
  Player* p = character(o.e.id);
  if (!p || !p->peer || !p->heard || p->put || p->pushed || p->turned || p->movesSeen != p->moves || w_.ended) return false;
  p->age += h;
  Vec3 vel = p->age < 0.35f ? p->vel : Vec3();
  float vy = p->age < 0.35f ? p->vy : 0;
  if (o.character >= 0) {
    Vec3 low = o.e.pos - w_.phys_->characterPos(o.character);  // from the feet to the object's middle
    Vec3 err = p->pos - o.e.pos;
    p->off = length(err) > 0.9f ? p->off + h : 0;
    Vec3 before = o.e.pos, now;
    if (length(err) > 4 || p->off > 0.4f) {
      w_.phys_->setCharacterPos(o.character, p->pos - low);
      now = p->pos;
      o.prev.p = now;
      p->off = 0;
    } else {
      Vec3 v = vel + Vec3(0, vy, 0) + err * 9.f;
      if (p->ground && err.y < 0.3f) v.y = std::min(v.y, 0.f);
      w_.phys_->moveCharacter(o.character, v, h, p->ground);
      now = w_.phys_->characterPos(o.character) + low;
    }
    o.vel = vel;
    o.vy = vy;
    o.swimming = p->swim;
    o.e.pos = now;
    o.facing += (std::fmod(p->facing - o.facing + 540, 360.f) - 180) * damp(16, h);
    o.e.rot = Quat::euler({0, o.facing, 0});
    o.sync.p = o.e.pos;
    o.sync.r = o.e.rot;
    bool was = o.grounded;
    o.grounded = p->ground;
    o.air = p->ground ? 0 : o.air + h;
    if (p->ground && !was) o.land = 0.5f;
    w_.gait(o, (now - before) / h, h);
    return true;
  }
  if (o.vehicle < 0) return false;
  // a car: pushed softly to where its driver says, so that it still bumps into things
  Vec3 at = p->pos + vel * std::min(p->age, 0.2f), err = at - o.e.pos;
  Quat turn = p->rot * o.e.rot.conj();
  if (turn.w < 0) turn = Quat{-turn.x, -turn.y, -turn.z, -turn.w};
  p->off = length(err) > 1.5f ? p->off + h : 0;
  if (length(err) > 7 || p->off > 0.6f) {
    w_.phys_->setTransform(o.body, p->pos, p->rot);
    w_.phys_->setVelocity(o.body, vel);
    w_.phys_->setSpin(o.body, {});
    p->off = 0;
  } else {
    w_.phys_->setVelocity(o.body, vel + err * 6.f);
    w_.phys_->setSpin(o.body, Vec3(turn.x, turn.y, turn.z) * 14.f);
  }
  o.gas = p->gas;
  o.steer = lerp(o.steer, p->steer, damp(12, h));
  o.gait = length(vel);
  w_.phys_->drive(o.vehicle, p->gas, o.steer, 0, 0);
  return true;
}

// ---------------------------------------------------------------- how something looks
uint32_t Net::extraOf(const Obj& o) const {
  if (o.vehicle >= 0) return 1u | uint32_t(uint8_t(small(o.steer, 100))) << 8 | uint32_t(uint8_t(small(o.gas, 100))) << 16;
  if (o.character >= 0) return (o.grounded ? 1u : 0u) | (o.swimming ? 2u : 0u) | uint32_t(uint8_t(small(o.vy > 0 || !o.grounded ? std::round(o.vy) : 0, 4))) << 8;
  return 0;
}
uint64_t Net::lookHash(const Obj& o, bool acted) const {
  Hash h;
  const Entity& e = o.e;
  h.bits(e.parent);
  h.bits(e.visible);
  h.s(e.shape);
  if (!acted) {
    h.v(e.mat.color); h.v(e.mat.emissive); h.f(e.mat.glow); h.f(e.mat.opacity);
    if (e.light) { h.f(e.light->intensity); h.v(e.light->color); }
    if (e.text) h.v(e.text->color);
  }
  h.f(e.mat.metallic); h.f(e.mat.roughness); h.bits(uint64_t(e.mat.pattern));
  h.f(e.mat.user.x); h.f(e.mat.user.y); h.f(e.mat.user.z); h.f(e.mat.user.w);
  if (e.text) h.s(e.text->text);
  if (e.particles && e.particles->on) h.s(e.particles->preset);
  h.bits(e.body ? 1 + e.body->sensor * 2 + e.body->type.size() * 4 : 0);
  h.s(o.say); h.f(o.say.empty() ? 0 : o.sayUntil);
  h.s(o.emote); h.bits(uint64_t(o.plays)); h.bits(o.act.on); h.f(o.act.speed);
  return h.h;
}
Json Net::lookOf(const Obj& o, bool place) const {
  static const Entity blank;
  const Entity* s = original(o.src);
  const Entity &b = s ? *s : blank, &e = o.e;
  Json j = Json::object();
  j.set("k", "o");
  j.set("i", int(e.id));
  if (o.src != e.id) j.set("s", int(o.src));
  if (place) { j.set("x", tidy(e.pos)); j.set("q", tidy(e.rot)); j.set("z", tidy(e.scale)); }
  if (e.parent) j.set("p", int(e.parent));
  if (!e.visible) j.set("v", 0);
  if (e.shape != b.shape) j.set("sh", e.shape);
  const Material &m = e.mat, &n = b.mat;
  if (!same(m.color, n.color)) j.set("c", tidy(m.color));
  if (!same(m.emissive, n.emissive)) j.set("e", tidy(m.emissive));
  if (m.glow != n.glow) j.set("g", tidy(m.glow));
  if (m.opacity != n.opacity) j.set("o", tidy(m.opacity));
  if (m.metallic != n.metallic) j.set("m", tidy(m.metallic));
  if (m.roughness != n.roughness) j.set("r", tidy(m.roughness));
  if (m.pattern != n.pattern) j.set("pt", m.pattern);
  if (!same(m.user.xyz(), n.user.xyz()) || m.user.w != n.user.w) { Json a = Json::array(); for (float f : {m.user.x, m.user.y, m.user.z, m.user.w}) a.push(tidy(f)); j.set("u", a); }
  if (e.text) {
    if (!b.text || e.text->text != b.text->text) j.set("tx", e.text->text);
    if (!b.text || !same(e.text->color, b.text->color)) j.set("tc", tidy(e.text->color));
  }
  if (e.light && b.light) {
    if (e.light->intensity != b.light->intensity) j.set("li", tidy(e.light->intensity));
    if (!same(e.light->color, b.light->color)) j.set("lc", tidy(e.light->color));
  }
  std::string fx = e.particles && e.particles->on ? e.particles->preset : "", fb = b.particles && b.particles->on ? b.particles->preset : "";
  if (fx != fb) j.set("fx", fx);
  auto solid = [](const Entity& k) -> std::string { return !k.body ? "none" : k.body->sensor ? "trigger" : k.body->type; };
  if (solid(e) != solid(b)) j.set("so", solid(e));
  if (!o.say.empty() && o.sayUntil > w_.time) { j.set("t", o.say); j.set("tu", o.sayUntil); }
  if (o.plays) j.set("n", o.plays);
  if (o.act.clip) { j.set("a", o.act.clip->name); if (!o.act.on) j.set("ax", 1); }
  else if (!o.emote.empty()) j.set("a", o.emote);
  if (o.act.clip && o.act.on) j.set("at", w_.time - o.act.t / std::max(0.01f, o.act.speed));
  if (o.act.speed != 1) j.set("as", tidy(o.act.speed));
  return j;
}
bool Net::dress(Entity& e, const Json& j, const Entity& b) const {
  bool again = false;
  e.parent = uint32_t(std::max(0, j["p"].integer()));
  std::string sh = j["sh"].str(b.shape.c_str());
  if (sh != e.shape) { e.shape = sh; again = true; }
  Material &m = e.mat;
  const Material& n = b.mat;
  m.color = vec(j["c"], n.color);
  m.emissive = vec(j["e"], n.emissive);
  m.glow = real(j["g"], n.glow);
  m.opacity = real(j["o"], n.opacity);
  m.metallic = real(j["m"], n.metallic);
  m.roughness = real(j["r"], n.roughness);
  m.pattern = clamp(j["pt"].integer(n.pattern), 0, int(kPatternNames.size()) - 1);
  m.user = n.user;
  if (j["u"].size() == 4) m.user = {real(j["u"].at(0)), real(j["u"].at(1)), real(j["u"].at(2)), real(j["u"].at(3))};
  if (b.text || j.has("tx")) {
    if (!e.text) e.text = b.text ? *b.text : TextCfg();
    e.text->text = j["tx"].str(b.text ? b.text->text.c_str() : "");
    e.text->color = vec(j["tc"], b.text ? b.text->color : Vec3(1, 1, 1));
  }
  if (e.light && b.light) { e.light->intensity = real(j["li"], b.light->intensity); e.light->color = vec(j["lc"], b.light->color); }
  std::string fx = j["fx"].str(b.particles && b.particles->on ? b.particles->preset.c_str() : "");
  if (fx.empty()) e.particles.reset();
  else { if (!e.particles) e.particles = b.particles ? *b.particles : ParticleCfg(); e.particles->preset = fx; e.particles->on = true; }
  std::string now = !e.body ? "none" : e.body->sensor ? "trigger" : e.body->type;
  std::string so = j["so"].str((!b.body ? "none" : b.body->sensor ? "trigger" : b.body->type).c_str());
  if (so != now) {
    again = true;
    if (so == "none") e.body.reset();
    else { if (!e.body) e.body = b.body ? *b.body : BodyCfg(); e.body->sensor = so == "trigger"; e.body->type = so == "trigger" ? "static" : so; }
  }
  return again;
}
void Net::act(Obj& o, const Json& j) {
  o.say = j["t"].str("");
  o.sayUntil = real(j["tu"]);
  float speed = clamp(real(j["as"], 1), 0.f, 20.f);
  o.e.animSpeed = speed;
  int n = j["n"].integer();
  std::string a = j["a"].str("");
  if (n != o.plays) {
    w_.animate(o, a);
    if (o.act.clip) {
      o.act.on = !j.has("ax");
      float t = std::max(0.f, (w_.time - real(j["at"], w_.time)) * speed), l = o.act.clip->length;
      o.act.t = !o.act.on ? l : o.act.clip->loop && l > 0 ? std::fmod(t, l) : std::min(t, l);
    }
  }
  else if (a != o.emote && !o.act.clip && !j.has("ax")) { o.emote = a; o.emoteT = 0; }
  o.plays = n;
  o.act.speed = speed;
}

// ---------------------------------------------------------------- the host tells
Json Net::playerList() const {
  Json j = Json::object(), a = Json::array();
  j.set("k", "p");
  for (auto& p : players) { Json o = Json::object(); o.set("n", p->num); o.set("o", int(p->obj)); o.set("m", p->name); if (p->points) o.set("s", p->points); a.push(o); }
  j.set("l", a);
  return j;
}
Json Net::worldState() const {
  Json j = Json::object();
  j.set("k", "w");
  j.set("sc", w_.score);
  if (w_.ended) j.set("en", 1);
  j.set("t", tidy(w_.env.time));
  j.set("cl", tidy(w_.env.clouds));
  j.set("fo", std::round(w_.env.fog * 1e5f) / 1e5f);
  j.set("wi", tidy(w_.env.wind));
  j.set("gr", tidy(w_.gravity.y));
  j.set("ts", tidy(w_.paused ? 0 : w_.timeScale));
  j.set("mu", w_.music);
  return j;
}
void Net::applyWorld(const Json& j) {
  w_.score = j["sc"].integer();
  bool end = j["en"].boolean();
  if (end && !w_.ended) for (auto& p : w_.input.down) presses_.push_back({++press_, "-" + p, 0});
  w_.ended = end;
  float day = real(j["t"], w_.env.time);
  if (dayTo_ < 0 || std::fabs(day - w_.env.time) > 1) w_.env.time = day;
  dayTo_ = day;
  w_.env.clouds = real(j["cl"]);
  w_.env.fog = real(j["fo"]);
  w_.env.wind = real(j["wi"]);
  Vec3 g{0, clamp(real(j["gr"], -20), -200.f, 200.f), 0};
  if (g.y != w_.gravity.y) { w_.gravity = g; w_.phys_->setGravity(g); }
  w_.timeScale = clamp(real(j["ts"], 1), 0.f, 4.f);
  if (std::string m = j["mu"].str(""); m != w_.music) { w_.music = m; if (w_.audio) w_.audio->music(m, w_.project()["settings"]["musicVolume"].num(0.5f)); }
}
Json Net::screenOf(const Hud& h, const Rig& r) const {
  Json j = Json::object();
  j.set("k", "h");
  if (h.showScore) j.set("s", 1);
  if (h.messageUntil > w_.time) { j.set("m", h.message); j.set("mu", h.messageUntil); }
  if (!h.title.empty()) { j.set("ti", h.title); j.set("su", h.subtitle); }
  Json l = Json::array(), b = Json::array(), k = Json::array();
  for (auto& [n, v] : h.labels) { Json o = Json::array(); o.push(n); o.push(v); l.push(o); }
  for (auto& [n, v] : h.bars) { Json o = Json::array(); o.push(n); o.push(tidy(v.first)); o.push(tidy(v.second)); b.push(o); }
  for (auto& v : h.buttons) { Json o = Json::array(); o.push(v.label); o.push(v.key); k.push(o); }
  if (l.size()) j.set("l", l);
  if (b.size()) j.set("b", b);
  if (k.size()) j.set("bu", k);
  Json c = Json::object();
  if (r.target) c.set("t", int(r.target));
  if (!r.view.empty()) c.set("v", r.view);
  if (r.distance) c.set("d", tidy(r.distance));
  if (r.height) c.set("h", tidy(r.height));
  if (r.fov) c.set("f", tidy(r.fov));
  if (r.fixed) { c.set("p", tidy(r.fixedPos)); c.set("a", tidy(r.fixedAt)); }
  if (r.shakes) { c.set("s", r.shakes); c.set("sp", tidy(r.shake)); c.set("st", tidy(r.shakeTime)); }
  if (r.turns) { c.set("y", r.turns); c.set("yw", tidy(r.yaw)); }
  if (r.cuts) c.set("c", r.cuts);
  if (c.size()) j.set("c", c);
  return j;
}
void Net::applyScreen(const Json& j) {
  Hud& h = w_.hud;
  h = Hud();
  h.showScore = j["s"].boolean();
  h.message = j["m"].str("");
  h.messageUntil = real(j["mu"]);
  h.title = j["ti"].str("");
  h.subtitle = j["su"].str("");
  for (auto& l : j["l"].items()) if (h.labels.size() < 12) h.labels.push_back({l.at(0).str(""), l.at(1).str("")});
  for (auto& b : j["b"].items()) if (h.bars.size() < 12) h.bars[b.at(0).str("")] = {saturate(real(b.at(1))), vec(b.at(2))};
  for (auto& b : j["bu"].items()) if (h.buttons.size() < 7) h.buttons.push_back({b.at(0).str(""), b.at(1).str("")});
  const Json& c = j["c"];
  Rig& r = w_.rig;
  r.target = uint32_t(std::max(0, c["t"].integer()));
  std::string v = c["v"].str("");
  bool fixed = c.has("p");
  if (v != r.view || fixed != r.fixed || c["c"].integer() != r.cuts) r.cut = true;
  r.view = v;
  r.cuts = c["c"].integer();
  r.distance = real(c["d"]);
  r.height = real(c["h"]);
  r.fov = real(c["f"]);
  r.fixed = fixed;
  if (fixed) { r.fixedPos = vec(c["p"]); r.fixedAt = vec(c["a"]); }
  if (c["s"].integer() != r.shakes) { r.shakes = c["s"].integer(); r.shake = clamp(real(c["sp"]), 0.f, 10.f); r.shakeTime = clamp(real(c["st"]), 0.f, 20.f); }
  if (c["y"].integer() != r.turns) { r.turns = c["y"].integer(); r.yaw = real(c["yw"]); }
}
void Net::note(int to, std::string t) {
  size_t part = size_t(mtu_) - 40;
  for (size_t i = 0; i == 0 || i < t.size(); i += part) notes_.push_back({to, i + part < t.size(), t.substr(i, part), -1});
}
void Net::event(const Json& e, const Player* p) {
  if (!host() || !many() || (p && !p->peer)) return;
  note(p ? p->num : 0, e.dump());
}
void Net::sendNotes(int& budget) {
  uint32_t low = first_ + uint32_t(notes_.size());
  bool any = false;
  for (auto& p : players) if (p->peer) { low = std::min(low, p->ack + 1); any = true; }
  while (!notes_.empty() && (!any || first_ < low)) { notes_.pop_front(); first_++; }
  for (size_t i = 0; i < notes_.size() && budget > 0;) {
    if (notes_[i].sent >= 0 && clock_ - notes_[i].sent < 0.35) { i++; continue; }
    Writer w, body;
    int n = 0;
    uint32_t from = first_ + uint32_t(i);
    while (i < notes_.size() && n < 250 && !(notes_[i].sent >= 0 && clock_ - notes_[i].sent < 0.35) && (!n || body.b.size() + notes_[i].text.size() + 16 < size_t(mtu_))) {
      body.u8(uint32_t(notes_[i].to));
      body.u8(notes_[i].more);
      body.str(notes_[i].text);
      notes_[i++].sent = clock_;
      n++;
    }
    w.u8(mNotes);
    w.u32(epoch_);
    w.u32(from);
    w.u8(uint32_t(n));
    w.b += body.b;
    send(0, w);
    budget--;
  }
}
void Net::sendPlaces(int& budget, float dt) {
  auto& objs = w_.objs_;
  size_t n = objs.size(), k = 0;
  if (!n) return;
  cursor_ %= n;
  Writer w;
  auto head = [&] { w.u8(mPlaces); w.u8(epoch_ & 255); w.u32(++seq_); w.f32(w_.time); };
  head();
  size_t empty = w.b.size();
  for (; k < n; k++) {
    Obj& o = *objs[(cursor_ + k) % n];
    if (o.dead) continue;
    auto it = rep_.find(o.e.id);
    if (it == rep_.end()) continue;
    Rep& r = it->second;
    uint32_t x = extraOf(o);
    r.refresh -= dt;
    if (!same(o.e.pos, r.p) || !same(o.e.rot, r.r) || !same(o.e.scale, r.s) || x != r.extra) { r.again = 3; r.touched = true; }
    else if (r.again > 0) r.again--;
    else if (!r.touched || r.refresh > 0) continue;
    if (w.b.size() + 40 > size_t(mtu_)) {
      if (--budget <= 0) break;
      send(0, w);
      w = Writer();
      head();
    }
    r.refresh = w_.rng.range(2.5f, 4);
    r.p = o.e.pos;
    r.r = o.e.rot;
    r.s = o.e.scale;
    r.extra = x;
    bool turned = !same(r.r, r.r0), scaled = !same(r.s, r.s0);
    w.var(o.e.id);
    w.u8(1u | (turned || r.spawned ? 2u : 0u) | (scaled ? 4u : 0u) | (x ? 8u : 0u));
    w.pos(o.e.pos);
    if (turned || r.spawned) w.rot(o.e.rot);
    if (scaled) w.vec(o.e.scale);
    if (x) { w.u8(x); w.u8(x >> 8); w.u8(x >> 16); }
  }
  cursor_ = (cursor_ + k) % n;
  if (w.b.size() > empty || budget > 0) send(0, w);  // an empty one keeps the clocks together
}
void Net::hostTick(float dt) {
  for (size_t i = 0; i < players.size(); i++) if (players[i]->peer && players[i]->quiet > 12) { left(players[i]->peer); i = 0; }
  if (!many() || !w_.playing) return;
  std::unordered_set<uint32_t> acted;  // colours a clip changes: the others play the same clip
  for (auto& o : w_.objs_) if (!o->dead && o->act.on && visualTrack(*o)) for (auto& p : o->act.parts) if (p.visual) acted.insert(p.id);
  for (auto& op : w_.objs_) {
    Obj& o = *op;
    if (o.dead) continue;
    auto [it, fresh] = rep_.try_emplace(o.e.id);
    Rep& r = it->second;
    r.wait -= dt;
    uint64_t k = lookHash(o, acted.count(o.e.id));
    if (fresh) {
      r.spawned = r.touched = true;
      r.p = r.p0 = o.e.pos;
      r.r = r.r0 = o.e.rot;
      r.s = o.e.scale;
      r.s0 = Vec3(1e9f);  // its size is always sent
      r.look0 = k;
    } else if (k == r.look || r.wait > 0) continue;
    note(0, lookOf(o, fresh).dump());
    r.look = k;
    r.wait = 0.12f;
  }
  for (auto& p : players) {
    if (!p->peer) continue;
    if (Obj* o = w_.get(p->obj); o && (p->put || p->pushed || p->turned)) {
      Json m = Json::object();
      m.set("k", "mv");
      m.set("n", int(++p->moves));
      if (p->put) { m.set("x", tidy(o->e.pos)); m.set("sp", tidy(o->spawn)); }
      if (p->turned) m.set("q", tidy(o->e.rot));
      if (p->pushed) m.set("v", tidy(o->character >= 0 ? o->vel + Vec3(0, o->vy, 0) : w_.phys_->velocity(o->body)));
      p->put = p->pushed = p->turned = false;
      note(p->num, m.dump());
    }
    if (std::string s = screenOf(p->hud, p->rig).dump(); s != p->sent) { p->sent = s; note(p->num, std::move(s)); }
  }
  stateWait_ -= dt;
  if (std::string s = worldState().dump(); s != sentWorld_ && (stateWait_ <= 0 || w_.ended)) { sentWorld_ = s; stateWait_ = 0.2f; note(0, std::move(s)); }
  if (std::string s = playerList().dump(); s != sentPlayers_) { sentPlayers_ = s; note(0, std::move(s)); }
  int budget = budget_;
  int most = std::max(1, budget_ * 2 / 3), left = most;
  sendNotes(left);
  budget -= most - left;
  sendPlaces(budget, dt);
}
void Net::readInput(Player& p, Reader& r) {
  uint32_t epoch = r.u8(), seq = r.u32();
  Player q;  // read everything first: a broken message changes nothing
  q.ack = r.u32();
  q.movesSeen = r.u32();
  q.fell = r.u32();
  uint32_t f = r.u8();
  q.input.stick.x = clamp(float(int8_t(r.u8())) / 100, -1.f, 1.f);
  q.input.stick.y = clamp(float(int8_t(r.u8())) / 100, -1.f, 1.f);
  for (uint32_t n = std::min(r.u8(), 24u); n; n--) q.input.down.insert(r.str(16));
  q.input.pointerDown = f & 4;
  q.camPos = r.vec();
  q.camDir = r.vec();
  q.input.pointer.o = r.vec();
  q.input.pointer.d = r.vec();
  q.rig.yaw = r.f32();
  if (f & 8) {
    q.pos = r.pos();
    q.rot = r.rot();
    q.vel = r.vec();
    q.vy = r.f32();
    q.facing = r.f32();
    q.gas = float(int8_t(r.u8())) / 100;
    q.steer = float(int8_t(r.u8())) / 100;
  }
  std::vector<Press> list;
  for (uint32_t n = r.u8(); n && !r.bad; n--) { Press k; k.seq = r.u32(); k.key = r.str(18); k.obj = r.u32(); list.push_back(k); }
  if (r.bad) return;
  if (epoch != (epoch_ & 255)) return;
  if (q.ack > p.ack && q.ack < first_ + notes_.size()) p.ack = q.ack;
  if (seq <= p.seq) return;
  p.seq = seq;
  for (auto& k : list) {
    if (k.seq <= p.press) continue;
    p.press = k.seq;
    if (k.key == "\n") { if (w_.ended) w_.restart(); }
    else if (k.obj) p.taps.push_back(k.obj);
    else p.input.pressed.insert(k.key);
  }
  std::set<std::string> pressed = std::move(p.input.pressed);
  p.input = q.input;
  p.input.pressed = std::move(pressed);
  p.camPos = q.camPos;
  p.camDir = normalize(q.camDir);
  p.rig.yaw = q.rig.yaw;
  p.movesSeen = q.movesSeen;
  if (q.fell != p.fell) { p.fell = q.fell; if (Obj* o = w_.get(p.obj)) w_.send(*o, "fell"); }
  if (!(f & 8)) return;
  float most = 120;
  if (length(q.vel) > most) q.vel = normalize(q.vel) * most;
  p.pos = q.pos; p.rot = q.rot; p.vel = q.vel; p.vy = clamp(q.vy, -most, most); p.facing = q.facing;
  p.gas = clamp(q.gas, -1.f, 1.f); p.steer = clamp(q.steer, -1.f, 1.f);
  p.ground = f & 1;
  p.swim = f & 2;
  p.age = 0;
  p.heard = true;
}

// ---------------------------------------------------------------- the others show it
void Net::readState(Reader& r) {
  uint32_t epoch = r.u8(), seq = r.u32();
  float t = r.f32();
  if (r.bad || epoch != (epoch_ & 255) || !w_.playing) return;
  if (seq > seen_) {
    seen_ = seq;
    float d = t - w_.time;  // both clocks run at the same speed, so only correct them gently
    w_.time = std::fabs(d) > 0.6f ? t : w_.time + d * 0.06f;
  }
  while (r.more()) {
    uint32_t id = r.var(), f = r.u8();
    Vec3 p = r.pos();
    Quat q;
    if (f & 2) q = r.rot();
    Vec3 s;
    if (f & 4) s = r.vec();
    uint32_t x = f & 8 ? r.u8() : 0;
    int8_t a = 0, b = 0;
    if (f & 8) { a = int8_t(r.u8()); b = int8_t(r.u8()); }
    if (r.bad) return;
    Obj* o = w_.get(id);
    if (!o || !proxy(*o)) continue;
    if (!(f & 2)) { const Entity* e = original(o->src); q = e ? e->rot : Quat(); if (auto it = rep_.find(id); it != rep_.end()) q = it->second.r0; }
    Track& k = tracks_[id];
    if (!k.at.empty() && t <= k.at.back().t) continue;
    if (k.at.empty()) k.at.push_back({t - 1.f / float(rate_), o->e.pos, o->e.rot});
    else if (t - k.at.back().t > 2.6f / float(rate_)) { Sample hold = k.at.back(); hold.t = t - 1.f / float(rate_); k.at.push_back(hold); }  // it stood still until now
    k.at.push_back({t, p, q});
    while (k.at.size() > 40) k.at.pop_front();
    if (f & 4) { k.s = s; k.scaled = true; }
    else if (k.scaled) { auto it = rep_.find(id); if (it != rep_.end()) k.s = it->second.s0; }
    k.flags = uint8_t(x);
    k.a = a;
    k.b = b;
  }
}
void Net::readNotes(Reader& r) {
  uint32_t epoch = r.u32(), from = r.u32(), n = r.u8();
  if (r.bad || epoch < noteEpoch_) return;
  if (epoch > noteEpoch_) { noteEpoch_ = epoch; heardNote_ = 0; part_.clear(); }  // a new scene counts from 1 again
  for (uint32_t i = 0; i < n; i++) {
    int to = int(r.u8());
    bool more = r.u8();
    std::string s = r.str();
    if (r.bad) return;
    if (from + i != heardNote_ + 1) continue;  // known already, or an earlier one is missing and comes again
    heardNote_ = from + i;
    if (to && to != num) continue;
    part_ += s;
    if (more) { if (part_.size() > 4000000) part_.clear(); continue; }
    std::string whole = std::exchange(part_, {});
    try { handle(Json::parse(whole)); }
    catch (std::exception&) {}
    if (!client()) return;
  }
}
void Net::handle(const Json& e) {
  const std::string& k = e["k"].str();
  if (k == "scene") {
    epoch_ = uint32_t(e["e"].integer());
    seen_ = 0;
    if (!w_.openScene(e["s"].str())) return;
    w_.play();
    w_.time = std::max(0.f, real(e["t"]));
    dayTo_ = -1;
    for (auto& o : w_.objs_) if (Acting& a = o->act; a.clip && a.on) {  // they have been running for a while there
      float t = w_.time * a.speed, l = a.clip->length;
      if (a.clip->loop && l > 0) a.t = std::fmod(t, l);
      else if (t >= l) { a.t = l; a.on = false; }
      else a.t = t;
    }
    sentPlayers_.clear();
    if (w_.onEvent) { Json j = Json::object(); j.set("type", "net"); j.set("what", "started"); w_.onEvent(j); }
    return;
  }
  if (!w_.playing) return;
  if (k == "o") {
    uint32_t id = uint32_t(e["i"].integer());
    if (!id) return;
    Obj* o = w_.get(id);
    uint32_t src = e.has("s") ? uint32_t(e["s"].integer()) : id;
    static const Entity blank;
    const Entity* s = original(src);
    const Entity& base = s ? *s : blank;
    if (!o) {
      if (w_.objs_.size() > 6000 || !e.has("x")) return;
      Entity n = base;
      n.id = id;
      n.scripts.clear();
      if (!s) n.name = "Object";
      dress(n, e, base);
      n.pos = vec(e["x"]);
      n.rot = quat(e["q"]);
      n.scale = vec(e["z"], {1, 1, 1});
      n.visible = !e.has("v");
      o = w_.add(std::move(n));
      o->src = src;
      w_.build(*o);
      act(*o, e);
      return;
    }
    uint32_t parent = o->e.parent;
    if (dress(o->e, e, base)) w_.makeBody(*o);
    if (o->e.parent != parent) tracks_.erase(id);
    w_.setVisible(*o, !e.has("v"));
    act(*o, e);
    if (e.has("x") && proxy(*o)) {
      tracks_.erase(id);
      o->e.pos = vec(e["x"]);
      o->e.rot = quat(e["q"]);
      o->e.scale = vec(e["z"], {1, 1, 1});
      o->prev = {o->e.pos, o->e.scale, o->e.rot};
    }
  } else if (k == "-") { for (auto& i : e["i"].items()) { tracks_.erase(uint32_t(i.integer())); w_.remove(uint32_t(i.integer())); } }
  else if (k == "p") {
    std::vector<std::unique_ptr<Player>> list;
    for (auto& j : e["l"].items()) {
      if (list.size() >= 32) break;
      auto p = std::make_unique<Player>();
      p->num = j["n"].integer();
      p->obj = uint32_t(std::max(0, j["o"].integer()));
      p->name = cleanName(j["m"].str(""));
      p->points = j["s"].integer();
      list.push_back(std::move(p));
    }
    players = std::move(list);
    adopt();
    if (w_.onEvent) { Json j = Json::object(); j.set("type", "net"); j.set("what", "players"); j.set("players", int(players.size())); w_.onEvent(j); }
  } else if (k == "w") applyWorld(e);
  else if (k == "h") applyScreen(e);
  else if (k == "mv") {
    movesDone_ = uint32_t(e["n"].integer());
    Player* p = me();
    Obj* o = p ? w_.get(p->obj) : nullptr;
    if (!o) return;
    if (e.has("sp")) o->spawn = vec(e["sp"]);
    if (e.has("x")) {
      Vec3 d = vec(e["x"], o->e.pos) - o->e.pos;
      if (length(d) > 1.8f) { o->e.pos += d; o->prev.p = o->e.pos; nudgeFor_ = 0; w_.rig.cut |= length(d) > 12; }
      else { nudge_ = d * float(rate_); nudgeFor_ = 1.f / float(rate_); }
    }
    if (e.has("q")) { o->e.rot = quat(e["q"]); if (o->character >= 0) { o->facing = yawOf(o->e.rot); w_.rig.yaw = o->facing; } }
    if (e.has("v")) {
      Vec3 v = vec(e["v"]);
      if (o->character >= 0) { o->vel = {v.x, 0, v.z}; o->vy = v.y; if (v.y > 0) { o->air = 1; o->grounded = false; } }
      else if (o->bodyDynamic) w_.phys_->setVelocity(o->body, v);
    }
  } else if (k == "snd") { if (w_.audio) w_.audio->play(e["n"].str(), real(e["v"], 1), real(e["p"], 1)); }
  else if (k == "sat") { if (w_.audio) w_.audio->playAt(e["n"].str(), vec(e["x"]), real(e["r"], 30), real(e["v"], 1), real(e["p"], 1)); }
  else if (k == "not") { if (w_.audio) w_.audio->note(e["n"].integer(60), clamp(real(e["s"], 0.4f), 0.f, 20.f), e["i"].str()); }
  else if (k == "fx") w_.burst(e["n"].str(), vec(e["x"]), clamp(real(e["a"], 1), 0.f, 20.f));
  else if (k == "boom") w_.explosion(vec(e["x"]), clamp(real(e["r"], 6), 0.1f, 200.f));
  else if (k == "say") tell(e["t"].str("").substr(0, 80));
}
/// The own character has arrived: from now on this computer moves it.
void Net::adopt() {
  Player* p = me();
  Obj* o = p ? w_.get(p->obj) : nullptr;
  if (!o || w_.playerId == p->obj) return;
  w_.playerId = p->obj;
  tracks_.erase(p->obj);
  w_.makeBody(*o);
  o->spawn = w_.worldTrs(*o).p;
  o->facing = yawOf(o->e.rot);
  w_.rig.yaw = o->facing;
  w_.rig.cut = true;
}
void Net::before(float h) {
  adopt();
  if (dayTo_ >= 0) w_.env.time = lerp(w_.env.time, dayTo_, damp(6, h));
  float t = w_.time - delay_;
  for (auto& [id, k] : tracks_) {
    Obj* o = w_.get(id);
    if (!o || k.at.empty() || !proxy(*o)) continue;
    while (k.at.size() > 2 && k.at[1].t <= t) k.at.pop_front();
    const Sample &a = k.at.front(), &b = k.at.size() > 1 ? k.at[1] : k.at.front();
    float u = b.t > a.t ? saturate((t - a.t) / (b.t - a.t)) : 1;
    bool jump = length(b.p - a.p) > 9;
    if (jump && u < 1) u = 0;
    o->e.pos = lerp(a.p, b.p, u);
    o->e.rot = slerp(a.r, b.r, u);
    if (k.scaled) o->e.scale = length(o->e.scale - k.s) < 1e-3f ? k.s : lerp(o->e.scale, k.s, damp(18, h));
    o->grounded = k.flags & 1;
    o->swimming = k.flags & 2;
    if (o->e.car) { o->steer = lerp(o->steer, float(k.a) / 100, damp(12, h)); o->gas = float(k.b) / 100; }
    else o->vy = float(k.a) / 4;
  }
  if (Obj* o = nudgeFor_ > 0 && me() ? w_.get(me()->obj) : nullptr) { float s = std::min(h, nudgeFor_); o->e.pos += nudge_ * s; nudgeFor_ -= h; }
}
void Net::capture() {
  for (auto& k : w_.input.pressed) if (presses_.size() < 60) presses_.push_back({++press_, k.substr(0, 16), 0});
  if (w_.input.tapped) if (uint32_t id = w_.pick(w_.input.pointer)) presses_.push_back({++press_, "", id});
}
void Net::clientTick() {
  if (!num) {
    Writer w;
    w.u8(mHello);
    w.u32(token_);
    w.u8(kVersion);
    w.u32(project_);
    w.str(name_);
    send(0, w);
    return;
  }
  const Input& in = w_.input;
  Player* p = me();
  Obj* o = p ? w_.get(p->obj) : nullptr;
  bool body = o && w_.playing && w_.playerId == p->obj && (o->character >= 0 || o->vehicle >= 0);
  Writer w;
  w.u8(mInput);
  w.u8(epoch_ & 255);
  w.u32(++seq_);
  w.u32(heardNote_);
  w.u32(movesDone_);
  w.u32(fell);
  w.u8((o && o->grounded ? 1u : 0u) | (o && o->swimming ? 2u : 0u) | (in.pointerDown ? 4u : 0u) | (body ? 8u : 0u));
  w.u8(uint8_t(small(in.stick.x, 100)));
  w.u8(uint8_t(small(in.stick.y, 100)));
  w.u8(uint32_t(std::min<size_t>(in.down.size(), 24)));
  size_t n = 0;
  for (auto& k : in.down) if (n++ < 24) w.str(k.substr(0, 16));
  w.vec(w_.camera.pos);
  w.vec(w_.camera.forward());
  w.vec(in.pointer.o);
  w.vec(in.pointer.d);
  w.f32(w_.rig.yaw);
  if (body) {
    Trs t = w_.worldTrs(*o);
    bool car = o->vehicle >= 0;
    w.pos(t.p);
    w.rot(t.r);
    w.vec(car ? w_.phys_->velocity(o->body) : o->vel);
    w.f32(car ? 0 : o->vy);
    w.f32(o->facing);
    w.u8(uint8_t(small(o->gas, 100)));
    w.u8(uint8_t(small(o->steer, 100)));
  }
  while (presses_.size() > 40) presses_.pop_front();
  w.u8(uint32_t(presses_.size()));
  for (auto& k : presses_) { w.u32(k.seq); w.str(k.key); w.u32(k.obj); }
  while (!presses_.empty() && press_ - presses_.front().seq >= 6) presses_.pop_front();  // sent a few times, then forgotten
  send(0, w);
}
void Net::tick(float dt) {
  if (!on()) return;
  clock_ += dt;
  for (auto& p : players) p->quiet += dt;
  if (client()) silence += dt;
  acc_ += dt;
  float every = client() && !num ? 0.4f : 1.f / float(rate_);
  if (acc_ < every) return;
  float past = acc_;
  acc_ = std::min(acc_ - every, every);
  if (host()) hostTick(past); else clientTick();
}
}  // namespace zino
