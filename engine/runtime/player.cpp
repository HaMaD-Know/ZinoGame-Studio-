// Characters, cars and the game camera.
#include "runtime/world.h"

namespace zino {

static float wrapDeg(float a) { a = std::fmod(a + 180, 360.f); return (a < 0 ? a + 360 : a) - 180; }
static float turnTo(float a, float b, float k) { return a + wrapDeg(b - a) * k; }

static Vec2 moveInput(const Input& in) {
  Vec2 v = in.stick;
  auto k = [&](const char* a, const char* b) { return in.key(a) || in.key(b) ? 1.f : 0.f; };
  v.x += k("d", "right") - k("a", "left");
  v.y += k("w", "up") - k("s", "down");
  float l = length(v);
  return l > 1 ? v * (1 / l) : v;
}

void World::jump(Obj& o, float height) {
  float v = std::sqrt(2 * std::max(1.f, -gravity.y) * std::max(0.f, height));
  if (o.character >= 0) { o.vy = v; o.grounded = false; o.air = 1; }
  else if (o.bodyDynamic) { Vec3 c = phys_->velocity(o.body); phys_->setVelocity(o.body, {c.x, v, c.z}); }
}

void World::stepPlayer(Obj& o, float h) {
  const PlayerCfg& p = *o.e.player;
  Net::Player* who = net.host() ? net.character(o.e.id) : nullptr;  // their keys decide, wherever they sit
  const Input& input = who && who->peer ? who->input : this->input;
  const Rig& rig = who && who->peer ? who->rig : this->rig;
  bool mine = (o.e.id == playerId || who) && !ended, bot = o.e.shape == "bot";
  if (who && who->peer && net.drive(o, h)) return;
  Vec3 scale = vabs(worldTrs(o).s);
  float tall = bot ? kBotHeight * scale.y : scale.y * localBounds(o).extent().y * 2, g = std::max(0.1f, -gravity.y);
  Vec2 in = mine ? moveInput(input) : Vec2();
  std::string view = rig.view.empty() ? p.view : rig.view;
  float yaw = radians(view == "none" ? 0.f : rig.yaw);
  Vec3 f{-std::sin(yaw), 0, -std::cos(yaw)}, r{std::cos(yaw), 0, -std::sin(yaw)};
  if (view == "top") { f = {0, 0, -1}; r = {1, 0, 0}; }
  if (view == "side") { f = {}; r = {1, 0, 0}; }
  bool fast = input.key("shift") || length(input.stick) > 0.94f;
  Vec3 want = (r * in.x + f * in.y) * (fast ? p.run : p.speed);

  Vec3 gv, gn, pos = phys_->characterPos(o.character);
  bool was = o.grounded;
  bool ground = phys_->onGround(o.character, &gv, &gn) && o.vy <= 0.5f;
  // water
  float level = waterLevel(pos), deep = level - pos.y;
  bool swim = deep > tall * 0.55f;
  if (swim && !o.swimming && o.vy < -2) { burst("splash", {pos.x, level, pos.z}, 1); if (audio) audio->playAt("splash", pos, 30, 0.7f); }
  o.swimming = swim;
  if (swim) want = want * 0.65f;

  float grip = ground ? 14.f : swim ? 5.f : 4.5f;
  o.vel = lerp(o.vel, want, damp(grip, h));
  o.vel.y = 0;

  if (mine && input.pressed.count("space")) o.jumpWanted = 0.13f;
  o.jumpWanted -= h;
  if (ground) { o.air = 0; o.jumpsLeft = p.jumps; } else o.air += h;
  if (swim) {
    float target = mine && input.key("space") ? 3.2f : clamp((deep - tall * 0.68f) * 3, -1.5f, 2.f);
    o.vy = lerp(o.vy, target, damp(5, h));
    if (o.jumpWanted > 0 && deep < tall * 0.85f) { o.jumpWanted = 0; o.vy = std::sqrt(2 * g * p.jump) * 0.9f; o.air = 1; }
  } else if (o.jumpWanted > 0 && p.jump > 0 && (o.air < 0.12f || o.jumpsLeft > 0)) {
    bool first = o.air < 0.12f;
    o.jumpsLeft = first ? p.jumps - 1 : o.jumpsLeft - 1;
    o.jumpWanted = 0;
    o.air = 1;
    o.vy = std::sqrt(2 * g * p.jump);
    ground = false;
    if (audio) audio->playAt("jump", pos, 30, 0.35f, first ? 1.f : 1.2f);
    if (!first) burst("puff", pos, 0.6f);
  } else if (ground) o.vy = 0;
  else {
    float k = o.vy < 0 ? 1.35f : mine && !input.key("space") && o.jumpsLeft < p.jumps ? 1.9f : 1.f;  // short tap = short hop
    o.vy = std::max(o.vy - g * k * h, -45.f);
  }

  Vec3 v = o.vel + Vec3(0, o.vy, 0) + (ground ? gv : Vec3());
  phys_->moveCharacter(o.character, v, h, o.vy <= 0 && was && !swim);
  Vec3 now = phys_->characterPos(o.character), got = (now - pos) / h;
  if (o.vy > 0 && got.y < o.vy * 0.3f) o.vy = 0;  // bumped its head
  o.grounded = ground;
  if (ground && !was) {
    o.land = saturate(-got.y / 14 + 0.35f);
    if (o.air == 0 && time > 0.3f && audio) audio->playAt("step", now, 20, 0.5f, 0.8f);
    if (o.land > 0.75f) burst("puff", now, 1);
  }
  setWorldPos(o, now + Vec3(0, bot ? 0 : tall / 2, 0));
  o.sync.p = worldTrs(o).p;

  // facing and gait
  if (view == "first") o.facing = rig.yaw;
  else if (length(want) > 0.2f) o.facing = turnTo(o.facing, degrees(std::atan2(-want.x, -want.z)), damp(p.turn, h));
  if (mine || length(want) > 0.2f) o.e.rot = Quat::euler({0, o.facing, 0});
  o.sync.r = worldTrs(o).r;
  gait(o, got - gv, h);
}
void World::gait(Obj& o, Vec3 v, float h) {
  float speed = length(Vec3(v.x, 0, v.z)), size = std::fabs(o.e.scale.y);
  o.land = std::max(0.f, o.land - h * 4);
  o.gait = lerp(o.gait, std::min(speed, 14.f), damp(12, h));
  float before = o.stride;
  o.stride += o.gait * h / (0.55f + 0.11f * o.gait) / std::max(0.3f, size) * PI;
  if (o.grounded && o.gait > 0.6f && std::floor(before / PI) != std::floor(o.stride / PI) && audio) audio->playAt("step", o.e.pos, 18, 0.10f + 0.02f * o.gait, rng.range(0.9f, 1.15f));
}

void World::stepCar(Obj& o, float h) {
  Net::Player* who = net.host() ? net.character(o.e.id) : nullptr;
  const Input& input = who && who->peer ? who->input : this->input;
  bool here = o.e.id == playerId, mine = (here || who) && !ended && o.e.car->drivable && !o.scriptDriven;
  if (who && who->peer && net.drive(o, h)) return;
  Vec2 in = mine ? moveInput(input) : Vec2();
  float gas = o.scriptDriven ? o.gas : in.y, st = o.scriptDriven ? o.vel.x : in.x, brake = mine && input.key("space") ? 1.f : 0.f;
  o.steer = lerp(o.steer, st, damp(7, h));
  if (!o.scriptDriven) o.gas = gas;
  phys_->drive(o.vehicle, gas, o.steer, ended && mine ? 1.f : 0.f, brake);
  Vec3 v = phys_->velocity(o.body), up = o.e.rot * Vec3(0, 1, 0);
  o.gait = length(v);
  // on its roof: put it back on its wheels
  o.air = up.y < 0.25f && o.gait < 1.5f ? o.air + h : 0;
  if (o.air > 1.6f) {
    o.air = 0;
    phys_->setTransform(o.body, o.e.pos + Vec3(0, 1.2f, 0), Quat::euler({0, toEuler(o.e.rot).y, 0}));
    phys_->setSpin(o.body, {});
  }
  bool skid = false;
  for (int i = 0; i < 4; i++) {
    Vec3 p;
    Quat r;
    bool c = false;
    float slip = 0;
    phys_->wheel(o.vehicle, i, p, r, c, slip);
    if (c && slip > 0.45f && o.gait > 4) {
      skid = true;
      if (rng.f() < 0.45f) burst("dust", p - Vec3(0, 0.3f, 0), 0.12f);
    }
  }
  if (audio) {
    float rev = saturate(phys_->rpm(o.vehicle) / 7000);
    if (!o.soundId && mine && here) o.soundId = audio->playAt("engine", o.e.pos, 40, 0.25f, 1, true);
    if (o.soundId && !o.e.sound) audio->update(o.soundId, 0.16f + 0.2f * std::fabs(gas) * (0.4f + rev), 0.55f + 1.35f * rev, o.e.pos);
    o.stepAcc -= h;
    if (skid && o.stepAcc <= 0) { o.stepAcc = 0.22f; audio->playAt("skid", o.e.pos, 40, 0.18f, rng.range(0.9f, 1.1f)); }
  }
}

bool World::firstPerson() const {
  if (!playing || rig.fixed) return false;
  if (!rig.view.empty()) return rig.view == "first";
  Obj* p = get(playerId);
  return p && p->e.player && p->e.player->view == "first";
}
void World::updateCamera(float dt) {
  Obj* t = get(rig.target ? rig.target : playerId);
  auto shake = [&] {
    if (rig.shakeTime <= 0) return;
    rig.shakeTime -= dt;
    float a = rig.shake * std::min(1.f, rig.shakeTime * 3), k = float(clock) * 27;
    camera.pos += camera.rot * Vec3(noise2(k, 0, 1), noise2(k, 0, 2), 0) * (a * 0.5f);
    camera.rot = camera.rot * Quat::euler({noise2(k, 5, 3) * a * 3, noise2(k, 5, 4) * a * 3, 0});
    if (rig.shakeTime <= 0) rig.shake = 0;
  };
  if (rig.fixed) {
    camera.pos = rig.cut ? rig.fixedPos : lerp(camera.pos, rig.fixedPos, damp(5, dt));
    camera.rot = lookRotation(rig.fixedAt - rig.fixedPos);
    if (rig.fov > 0) camera.fov = rig.fov;
    shake();
    return;
  }
  if (!t || t == get(0)) {  // a scene without a player uses its camera object
    for (auto& o : objs_)
      if (o->e.camera && !o->dead) {
        Trs w;
        decompose(renderMatrix(*o), w.p, w.r, w.s);
        camera.pos = w.p;
        camera.rot = w.r;
        camera.fov = rig.fov > 0 ? rig.fov : o->e.camera->fov;
        if (Obj* k = o->e.camera->target.empty() ? nullptr : find(o->e.camera->target)) camera.rot = lookRotation(renderMatrix(*k).col(3) - w.p);
        break;
      }
    shake();
    return;
  }
  Mat4 m = renderMatrix(*t);
  Vec3 base = m.col(3);
  bool car = t->vehicle >= 0;
  std::string view = !rig.view.empty() ? rig.view : t->e.player ? t->e.player->view : "third";
  float dist = rig.distance > 0 ? rig.distance : t->e.player ? t->e.player->distance : t->e.car ? t->e.car->distance : 7;
  float high = rig.height > 0 ? rig.height : t->e.player ? t->e.player->height : t->e.car ? 1.5f : 1.2f;
  float fov = rig.fov > 0 ? rig.fov : 62;
  rig.zoom = clamp(rig.zoom * std::exp(input.zoom * 0.12f), 0.4f, 2.5f);
  dist *= rig.zoom;
  rig.yaw -= input.look.x;
  rig.pitch = clamp(rig.pitch - input.look.y, view == "first" ? -85.f : -78.f, view == "first" ? 85.f : 35.f);
  rig.idle = length(input.look) > 0.01f ? 0 : rig.idle + dt;

  if (view == "first") {
    float eye = t->e.shape == "bot" ? kBotHeight * 0.9f * t->e.scale.y : bounds(*t).extent().y * 0.8f;
    float bob = t->grounded ? std::fabs(std::sin(t->stride)) * 0.05f * saturate(t->gait / 4) : 0;
    camera.pos = base + Vec3(0, eye + bob - t->land * 0.12f, 0);
    camera.rot = Quat::euler({rig.pitch, rig.yaw, 0});
    camera.fov = rig.fov > 0 ? rig.fov : 72 + saturate((t->gait - 5) / 5) * 6;
    rig.cut = false;
    shake();
    return;
  }
  Vec3 focus = base + Vec3(0, high, 0);
  if (rig.cut) rig.focus = focus;
  rig.focus.x = focus.x;
  rig.focus.z = focus.z;
  rig.focus.y = lerp(rig.focus.y, focus.y, damp(std::fabs(focus.y - rig.focus.y) > 1.5f ? 20.f : 9.f, dt));
  Vec3 off;
  if (view == "top") off = Vec3(0, dist * 1.9f, dist * 1.1f);
  else if (view == "side") off = Vec3(0, dist * 0.18f, dist * 1.4f);
  else {
    if (car) {
      float want = toEuler(quatFromMat(Mat4::rotate(t->e.rot))).y;
      if (rig.idle > 0.8f && t->gait > 1) rig.yaw = turnTo(rig.yaw, want, damp(3.2f, dt));
      fov += saturate(t->gait / 40) * 14;
    } else if (rig.idle > 1.2f && t->gait > 1.5f) {  // swing gently behind the character
      float d = wrapDeg(t->facing - rig.yaw);
      if (std::fabs(d) < 130) rig.yaw += d * damp(0.9f, dt);
    }
    off = Quat::euler({rig.pitch, rig.yaw, 0}) * Vec3(0, 0, dist);
    RayHit hit;
    Vec3 dir = normalize(off);
    if (phys_->raycast(rig.focus, dir, dist + 0.35f, hit, t->e.id)) off = dir * std::max(0.6f, hit.dist - 0.35f);
  }
  Vec3 want = rig.focus + off;
  // move in quickly when something is in the way, ease back out
  float k = rig.cut ? 1 : length(off) < length(rig.pos) ? damp(30, dt) : damp(6, dt);
  rig.pos = normalize(off) * lerp(rig.cut ? length(off) : length(rig.pos), length(off), k);
  camera.pos = rig.focus + (length(rig.pos) > 0 ? rig.pos : off);
  float floor = groundHeight(camera.pos.x, camera.pos.z);
  for (auto& o : objs_) if (o->terrain) { camera.pos.y = std::max(camera.pos.y, floor + 0.4f); break; }
  camera.rot = lookRotation(rig.focus - camera.pos);
  camera.fov = lerp(camera.fov, fov, rig.cut ? 1.f : damp(4, dt));
  (void)want;
  rig.cut = false;
  shake();
}
}  // namespace zino
