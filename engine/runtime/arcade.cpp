// Arcade cars: easy to drive fast. They hold the road, slide through corners on demand, and turn good slides into speed.
#include "runtime/world.h"

namespace zino {

static constexpr size_t kMaxMarks = 2600;
// how much of the tyres' hold a slide turns with: when steering straight, and how much steering in or out changes that
static constexpr float kSlideTurn = 0.72f, kSlideSteer = 0.38f, kTurnLimit = 1.9f;
static float approach(float v, float to, float by) { return v < to ? std::min(to, v + by) : std::max(to, v - by); }
static Vec3 spinAround(Vec3 v, Vec3 axis, float a) { return Quat::axisAngle(axis, a) * v; }

void World::makeRide(Obj& o) {
  auto r = std::make_unique<Ride>();
  r->pilot = o.e.car->pilot;
  r->lane = o.e.car->lane;
  Trs w = worldTrs(o);
  Vec3 s = vabs(w.s);
  auto md = o.e.shape.rfind("model:", 0) == 0 ? assets.model(o.e.shape.substr(6)) : nullptr;
  if (md && md->wheels.ok()) {
    r->size = md->size * s;
    r->radius = md->wheels.radius * s.y;
    for (int i = 0; i < 4; i++) r->wheelAt[i] = md->wheels.at[i] * s;
  } else {
    bool car = o.e.shape == "car";
    AABB b = localBounds(o);
    r->size = car ? kCarHalf * 2 * s : b.extent() * 2 * s;
    r->radius = car ? 0.37f * s.y : r->size.y * 0.2f;
    float y = car ? -0.36f * s.y : -r->size.y / 2 + r->radius;
    for (int i = 0; i < 4; i++) r->wheelAt[i] = {(i & 1 ? 1.f : -1.f) * (car ? 0.875f * s.x : r->size.x * 0.42f), y, (i < 2 ? -1.f : 1.f) * (car ? 1.31f * s.z : r->size.z * 0.32f)};
  }
  float ground = r->wheelAt[0].y - r->radius, top = r->size.y / 2, low = ground + 0.24f * r->size.y;
  BodyDesc d;
  d.entity = o.e.id;
  d.pos = w.p;
  d.rot = w.r;
  d.motion = BodyDesc::Dynamic;
  d.half = {r->size.x * 0.47f, std::max(0.1f, (top - low) / 2), r->size.z * 0.485f};
  d.offset = {0, (top + low) / 2, 0};
  d.mass = o.e.body && o.e.body->mass > 0 ? o.e.body->mass : 900;
  d.friction = 0.08f;
  d.bounce = 0.35f;
  d.damping = d.spinDamping = 0;
  d.fast = true;
  o.body = phys_->addBody(d);
  o.bodyDynamic = true;
  o.ride = std::move(r);
}

void World::rescue(Obj& o) {
  Road* rd = road();
  if (!o.ride || o.body < 0) return;
  Ride& r = *o.ride;
  float up = r.radius - r.wheelAt[0].y + 0.35f;
  Vec3 p = o.spawn;
  Quat q = o.spawnRot;
  if (rd && !rd->at.empty()) {
    if (r.s < 0) r.s = rd->find(o.e.pos).s;
    Road::At a = rd->sample(r.s);
    p = a.p + a.right * clamp(r.side, -a.half * 0.5f, a.half * 0.5f) + a.up * up;
    q = lookRotation(a.dir);
  }
  phys_->setTransform(o.body, p, q);
  phys_->setVelocity(o.body, {});
  phys_->setSpin(o.body, {});
  o.e.pos = p;
  o.e.rot = q;
  o.sync = o.prev = {p, o.e.scale, q};
  r.speed = r.boost = r.lost = r.stuck = r.air = r.yaw = 0;
  r.drift = 0;
  r.safe = 1.6f;
  if (o.e.id == playerId) rig.cut = true;
}

void World::mark(Obj& o, int k, Vec3 at, Vec3 side, float dark) {
  Ride& r = *o.ride;
  Vec3 from = r.track[k], to = at;
  float gap = length(to - from);
  if (!r.marking[k] || gap > 3) { r.marking[k] = true; r.track[k] = at; r.trackSide[k] = side; return; }
  if (gap < 0.35f) return;
  Mark m{from - r.trackSide[k], from + r.trackSide[k], to + side, to - side, dark, time};
  if (marks.size() < kMaxMarks) marks.push_back(m); else marks[markAt] = m;
  markAt = (markAt + 1) % kMaxMarks;
  markVersion++;
  r.track[k] = at;
  r.trackSide[k] = side;
}

void World::boostRide(Obj& o, float power, float seconds) {
  if (!o.ride) return;
  Ride& r = *o.ride;
  r.boost = std::max(r.boost, seconds);
  r.boostPower = std::max(r.boost > 0 ? r.boostPower : 0.f, clamp(power, 0.f, 1.5f));
  if (audio && length(o.e.pos - camera.pos) < 90) audio->playAt("nitro", o.e.pos, 60, o.e.id == playerId ? 0.7f : 0.3f, 1.1f);
  if (o.e.id == playerId) { rig.shake = 0.10f; rig.shakeTime = 0.4f; }
}

/// The driver of cars without one: follows the best line, brakes for corners, slides through tight ones, overtakes.
void World::steerRide(Obj& o, float h) {
  Ride& r = *o.ride;
  Road* rd = road();
  r.steerIn = r.gas = 0;
  if (!rd || rd->at.empty() || r.s < 0) return;
  float skill = clamp(r.pilot, 0.2f, 1.3f), v = std::max(4.f, r.speed);
  float ahead = 7 + v * 0.42f;
  Road::At here = rd->sample(r.s), there = rd->sample(r.s + ahead), next = rd->sample(r.s + ahead * 0.55f);
  // others in the way
  float room = there.half - r.size.x * 0.7f, want = clamp(there.line + r.lane * room * 0.32f, -room, room), dodge = 0;
  for (auto& k : objs_) {
    if (!k->ride || k.get() == &o || k->dead) continue;
    Ride& q = *k->ride;
    float gap = rd->wrap(q.s - r.s);
    if (gap > rd->length / 2) gap -= rd->length;
    float close = r.speed - q.speed, reach = 9 + std::max(0.f, close) * 1.6f, apart = q.side - r.side;
    if (gap > -3 && gap < reach && std::fabs(q.side - (want + r.dodge)) < 2.3f) {
      float dir = q.side > 0.6f ? -1.f : q.side < -0.6f ? 1.f : apart > 0 ? -1.f : 1.f, to = clamp(q.side + dir * 2.5f, -room, room) - want;
      if (std::fabs(to) > std::fabs(dodge)) dodge = to;
    }
  }
  r.dodge = lerp(r.dodge, dodge, damp(dodge == 0 ? 0.9f : 2.6f, h));
  want = clamp(want + r.dodge, -room, room);
  Vec3 to = there.p + there.right * want - o.e.pos, vel = phys_->velocity(o.body), n = r.normal;
  Vec3 dir = o.e.rot * Vec3(0, 0, -1);
  if (length(vel) > 4) dir = normalize(lerp(dir, normalize(vel), r.drift ? 1.f : 0.4f));
  to = to - n * dot(to, n);
  float err = std::atan2(dot(cross(dir, normalize(to)), n), dot(dir, normalize(to)));  // above 0: to the left
  // the turn rate that leads there, against what the tyres can do
  float need = -2 * std::sin(clamp(err, -1.4f, 1.4f)) * v / std::max(4.f, length(to)), can = std::min(kTurnLimit, 24 * o.e.car->grip / 1.6f / v) * saturate(v / 5.5f);
  float bend = there.curve, sharp = std::fabs(next.curve);
  float top = std::min({here.speed, next.speed, there.speed}) * (0.80f + 0.36f * skill), limit = o.e.car->topSpeed / 3.6f * 1.4f;
  top = std::min(top, limit);
  if (r.drift) {
    float d = float(r.drift), turn = need * d / std::min(kTurnLimit, 24 * o.e.car->grip / 1.6f / v);
    r.steerIn = d * clamp((turn - kSlideTurn) / kSlideSteer, -1.f, 1.f);
    bool enough = r.level >= (skill > 0.8f ? 2 : 1) && std::fabs(there.curve) < 0.014f;
    r.hand = !(turn < 0.22f || enough || there.curve * d < -0.004f);
    r.gas = v > top * 1.25f + 3 ? -0.4f : 1;
  } else {
    r.steerIn = clamp(need / std::max(0.2f, can), -1.f, 1.f);
    r.hand = skill > 0.55f && sharp > 0.019f && std::fabs(bend) > 0.017f && bend * r.steerIn > 0.002f && std::fabs(r.steerIn) > 0.45f && v > 13 && !r.offRoad && std::fabs(err) < 0.7f;
    r.gas = v < top ? 1.f : v > top + 1.5f ? -clamp((v - top) / 6, 0.25f, 1.f) : 0.f;
  }
  // boost on straights
  float straight = std::fabs(there.curve) + std::fabs(rd->sample(r.s + ahead * 2.2f).curve);
  r.nitroKey = !r.drift && straight < 0.007f && (r.nitroOn ? r.nitro > 0.02f : r.nitro > 0.55f) && skill > 0.5f && v > 12;
  r.crawl = r.speed < 5 && !r.held ? r.crawl + h : 0;
  if (r.crawl > 4) { r.crawl = 0; rescue(o); return; }
  // wedged between others: every second car lets the rest go first
  if (r.speed < 8 && r.gas > 0.5f && !r.held) r.jam += h; else if (r.jam < 1.5f || r.speed > 12) r.jam = 0;
  if (r.jam > 1.5f) {
    r.jam += h;
    bool first = true;
    for (auto& k : objs_) if (k->ride && k.get() != &o && !k->dead && length(k->e.pos - o.e.pos) < 5 && (k->ride->pilot <= 0 || k->ride->s > r.s)) first = false;
    if (!first) { r.gas = r.speed > 1 ? -0.8f : 0; r.steerIn = 0; r.hand = false; }
    if (r.jam > 3.5f) r.jam = 0;
  }
  if (r.held) { r.gas = 0; r.steerIn = 0; r.hand = r.nitroKey = false; }
}

void World::stepRide(Obj& o, float h) {
  Ride& r = *o.ride;
  const CarCfg& c = *o.e.car;
  if (o.body < 0) return;
  bool mine = o.e.id == playerId && !ended && c.drivable && !o.scriptDriven && r.pilot <= 0, near = length(o.e.pos - camera.pos) < 90;
  const bool taped = o.tape && o.tape->playing;
  Moment now = taped ? o.tape->play.at(o.tape->at) : Moment();
  if (taped) {
    r.gas = now.braking ? -0.8f : now.speed > 0.5f ? 1.f : 0.f;
    r.steerIn = now.steer;
    r.hand = now.drift != 0;
    r.nitroKey = now.nitroOn;
  } else if (r.pilot > 0) steerRide(o, h);
  else if (mine) {
    Vec2 v = input.stick;
    auto key = [&](const char* a, const char* b) { return input.key(a) || input.key(b) ? 1.f : 0.f; };
    v.x += key("d", "right") - key("a", "left");
    v.y += key("w", "up") - key("s", "down");
    r.gas = clamp(v.y, -1.f, 1.f);
    r.steerIn = clamp(v.x, -1.f, 1.f);
    r.hand = input.key("space");
    r.nitroKey = input.key("shift") || input.key("n");
  } else if (o.scriptDriven) { r.gas = o.gas; r.steerIn = o.vel.x; }
  else if (ended && o.e.id == playerId) { r.gas = r.speed > 1 ? -0.5f : 0; r.steerIn = 0; r.hand = r.nitroKey = false; }

  Vec3 p, v = phys_->velocity(o.body), w = phys_->spin(o.body);
  Quat q;
  phys_->transform(o.body, p, q);
  Vec3 U = q * Vec3(0, 1, 0), F = q * Vec3(0, 0, -1);

  // ---- feel for the ground with the four wheels
  const float up = 0.45f, down = 0.42f;
  float ride = 0;
  int touch = 0;
  Vec3 hits[4], normals;
  bool on[4];
  for (int i = 0; i < 4; i++) {
    Vec3 from = p + q * r.wheelAt[i] + U * up;
    RayHit hit;
    on[i] = phys_->raycast(from, -U, up + r.radius + down, hit, o.e.id) && hit.normal.y > 0.35f;
    float gap = on[i] ? hit.dist - up - r.radius : down;
    hits[i] = on[i] ? hit.pos : from - U * (up + r.radius + down);
    r.travel[i] = lerp(r.travel[i], clamp(gap, -0.10f, 0.16f), damp(28, h));
    if (on[i]) { ride += gap; normals += hit.normal; touch++; }
  }
  if (touch) ride /= float(touch);
  bool was = r.grounded;
  r.grounded = touch >= 2 && ride < 0.2f;
  Vec3 n{0, 1, 0};
  if (touch >= 3) {
    Vec3 f = (hits[0] + hits[1] - hits[2] - hits[3]), s = (hits[1] + hits[3] - hits[0] - hits[2]);
    n = normalize(cross(s, f));
    if (n.y < 0.2f) n = normalize(normals);
  } else if (touch) n = normalize(normals);
  r.normal = r.grounded ? normalize(lerp(r.normal, n, damp(22, h))) : normalize(lerp(r.normal, Vec3(0, 1, 0), damp(1.6f, h)));
  n = r.normal;
  o.grounded = r.grounded;

  // ---- where on the road
  Road* rd = road();
  Road::Spot spot;
  float inside = 0;
  r.offRoad = false;
  if (rd && !rd->at.empty()) {
    spot = rd->find(p, r.s);
    r.s = spot.s;
    r.side = spot.side;
    r.offRoad = std::fabs(spot.side) > spot.at.half + 0.9f && rd->cfg.surface != "dirt" && rd->cfg.surface != "sand";
    inside = spot.at.half;
  }

  // ---- speed
  Vec3 f = normalize(F - n * dot(F, n)), rt = normalize(cross(f, n));
  float vn = dot(v, n), sp = dot(v, f), side = dot(v, rt);
  Vec3 flat = v - n * vn;
  r.boost = std::max(0.f, r.boost - h);
  bool wantNitro = r.nitroKey && r.gas > -0.1f && !r.held;
  if (wantNitro && !r.nitroOn && r.nitro > 0.06f) {
    r.nitroOn = true;
    if (audio && near) audio->playAt("nitro", p, 60, mine ? 0.8f : 0.35f);
    if (mine) { rig.shake = 0.10f; rig.shakeTime = 0.5f; }
  }
  if (r.nitroOn) { r.nitro -= h * 0.30f; if (!wantNitro || r.nitro <= 0) { r.nitroOn = false; r.nitro = std::max(0.f, r.nitro); } }
  float push = r.nitroOn ? 0.34f : 0;
  if (r.boost > 0) push = std::max(push, r.boostPower) + (r.nitroOn ? 0.08f : 0);
  // the hole in the air behind another car
  float draft = 0;
  if (sp > 14)
    for (auto& k : objs_) {
      if (!k->ride || k.get() == &o || k->dead) continue;
      Vec3 d = k->e.pos - p;
      float ahead = dot(d, f), aside = std::fabs(dot(d, rt));
      if (ahead > 2.5f && ahead < 16 && aside < 1.5f + ahead * 0.06f && dot(k->e.rot * Vec3(0, 0, -1), f) > 0.8f) draft = std::max(draft, 1 - ahead / 18);
    }
  r.draft = lerp(r.draft, draft, damp(draft > r.draft ? 1.6f : 2.5f, h));
  float top = c.topSpeed / 3.6f * r.limit * (1 + push + 0.10f * r.draft) * (r.offRoad && push < 0.1f ? 0.52f : r.offRoad ? 0.8f : 1.f);
  float pull = c.accel * (1 + push * 3.2f + 0.3f * r.draft);
  float gas = r.held ? 0 : r.gas;
  if (r.grounded) {
    if (push > 0 && gas >= 0) gas = 1;
    if (gas > 0) { if (sp < top) sp = std::min(top, sp + pull * gas * (1.08f - std::pow(clamp(sp / top, 0.f, 1.f), 1.7f)) * h); else sp += (top - sp) * damp(r.offRoad ? 2.2f : 0.9f, h); }
    else if (gas < 0) sp = sp > 0.5f ? sp + gas * 27 * h : std::max(-9.f, sp + gas * 9 * h);
    else sp = approach(sp, 0, (1.6f + 0.05f * std::fabs(sp)) * h);
    if (r.offRoad && sp > top) sp += (top - sp) * damp(1.6f, h);
    if (r.held) sp = approach(sp, 0, 60 * h);
  }
  r.braking = gas < -0.05f && sp > 0.5f;

  // ---- steering and drifting
  bool pressed = r.hand && !r.handWas;
  r.handWas = r.hand;
  r.steer = lerp(r.steer, r.steerIn, damp((r.drift ? 5.f : std::fabs(r.steerIn) > std::fabs(r.steer) ? 7.5f - 2.f * saturate(std::fabs(sp) / 40) : 11.f) * c.steering, h));
  float fast = std::fabs(sp), keen = 1 + (c.steering - 1) * 0.4f, hold = 24 * c.grip / 1.6f * (r.offRoad ? 0.72f : 1.f) * (1 + push * 0.4f);
  float most = std::min(kTurnLimit * keen, hold / std::max(fast, 1.f)), turn = most * saturate(fast / 5.5f);
  if (pressed && r.grounded && fast > 9 && std::fabs(r.steerIn) > 0.2f && !r.drift && !r.held) {
    r.drift = r.steerIn > 0 ? 1 : -1;
    r.charge = 0;
    r.level = 0;
    r.slide = 0;
    r.settle = 0;
    vn += 1.0f;
    r.bobV += 0.8f;
  }
  float yaw = 0;
  if (r.drift) {
    float d = float(r.drift), in = r.steer * d;  // in: 1 = steering into the bend
    bool done = !r.hand || fast < 7.5f || r.held || (r.air > 0.7f);
    if (done) {
      if (r.level > 0 && !r.held && fast >= 7.5f) {
        static const float power[] = {0, 0.20f, 0.29f, 0.40f}, secs[] = {0, 0.75f, 1.25f, 1.9f};
        r.boost = secs[r.level];
        r.boostPower = power[r.level];
        r.nitro = std::min(1.f, r.nitro + 0.07f * float(r.level));
        if (audio && near) audio->playAt("nitro", p, 60, (mine ? 0.45f : 0.2f) + 0.12f * float(r.level), 0.95f + 0.15f * float(r.level));
        if (mine) { rig.shake = 0.05f * float(r.level); rig.shakeTime = 0.35f; send(o, "boost" + std::to_string(r.level)); }
      }
      r.drift = 0;
      r.level = 0;
      r.charge = 0;
      r.settle = r.slide;
    } else {
      // the slide builds up, so the car leans into it instead of snapping round
      r.slide = lerp(r.slide, 1, damp(3.4f * c.steering, h));
      float w0 = most * (kSlideTurn + kSlideSteer * in) * (0.6f + 0.4f * r.slide), nose = (0.34f + 0.14f * in) * keen;
      // the car goes one way while its nose points further into the bend
      Vec3 dir = length(flat) > 0.5f ? normalize(flat) : f;
      float along = std::max(length(flat), 0.f) * (dot(flat, f) < 0 ? -1.f : 1.f);
      sp = r.grounded ? sp / std::max(0.75f, dot(dir, f)) : along;
      sp = std::min(sp, std::max(top, along));
      sp -= sp * 0.045f * h;
      dir = spinAround(dir, n, -d * w0 * h);
      flat = dir * sp;
      float beta = std::atan2(dot(cross(dir, f), n), dot(dir, f));
      yaw = -d * w0 + (-d * nose * r.slide - beta) * 4.5f;
      if (r.grounded) r.charge += h * (0.62f + 0.55f * saturate(in)) * c.drift;
      int lv = r.charge > 2.6f ? 3 : r.charge > 1.45f ? 2 : r.charge > 0.62f ? 1 : 0;
      if (lv > r.level) { r.level = lv; if (audio && mine) audio->play("charge", 0.35f, 0.8f + 0.25f * float(lv)); }
    }
  }
  if (!r.drift) {
    r.slide = lerp(r.slide, 0, damp(5, h));
    yaw = -r.steer * turn * (sp < -0.3f ? -1.f : 1.f);
    if (r.grounded) {  // the tyres pull the car the way it points; what they take sideways comes back as speed
      float was2 = std::sqrt(sp * sp + side * side), grip = (r.offRoad ? 4.5f : 8.5f) * c.grip / 1.6f;
      if (r.settle > 0.01f) {  // coming out of a slide the nose swings back to where the car is going, not the other way round
        yaw -= std::atan2(side, std::max(sp, 1.f)) * 5.5f * r.settle * (sp > 4 ? 1.f : 0.f);
        grip *= 1 - 0.85f * r.settle;
        r.settle = approach(r.settle, 0, h / 0.6f);
      }
      side *= std::exp(-grip * h);
      if (sp > 4 && gas >= 0) sp = std::max(sp, std::sqrt(std::max(0.f, was2 * was2 - side * side)) * 0.995f);
      flat = f * sp + rt * side;
    }
  }
  if (!r.grounded) yaw *= 0.35f;
  r.yaw = lerp(r.yaw, yaw, damp(!r.grounded ? 3.f : r.drift || r.settle > 0.01f ? 10.f : 14.f, h));

  // ---- staying on the ground
  if (r.grounded) {
    float want = -ride * 13;
    float dv = (want - vn) * damp(ride < 0 ? 30.f : 20.f, h);
    vn += std::max(dv, -46 * h);  // sticks to the road, but lets go over sharp crests
    if (!was && r.air > 0.3f) {
      float hard = saturate(r.air / 1.2f);
      r.bobV -= 1.6f + 2.4f * hard;
      if (near) { for (int i = 2; i < 4; i++) burst(r.offRoad ? "dust" : "tyresmoke", hits[i], 0.5f + hard); if (audio) audio->playAt("thud", p, 60, 0.35f + 0.4f * hard, 0.8f); }
      if (mine) { rig.shake = 0.12f + 0.2f * hard; rig.shakeTime = 0.35f; }
    }
    r.air = 0;
  } else {
    r.air += h;
    vn = dot(v, n);
    flat = v - n * vn;
    v.y -= 5 * h;
  }
  v = r.grounded || r.drift ? flat + n * vn : v;
  Vec3 lean = cross(U, n), level = lean * (r.grounded ? 15.f : 3.f);
  Vec3 ws = level + n * r.yaw;
  w = lerp(w, ws, damp(r.grounded ? 24.f : 7.f, h));

  // ---- walls
  r.wall = std::max(0.f, r.wall - h);
  if (taped) r.lost = r.stuck = 0;
  else if (rd && !rd->at.empty()) {
    float sd = spot.side < 0 ? -1.f : 1.f, reach = std::fabs(dot(f, spot.at.right)) * r.size.z * 0.5f + std::fabs(dot(f, spot.at.dir)) * r.size.x * 0.5f, lim = rd->railAt(spot.at) - 0.22f - reach;
    bool rail = spot.at.flags & (sd < 0 ? Road::RailLeft : Road::RailRight) || spot.at.flags & (Road::Bridge | Road::Tunnel);
    if (rail && std::fabs(spot.side) > lim && spot.height > -2 && spot.height < 3.5f) {
      Vec3 out = spot.at.right * sd;
      float into = dot(v, out);
      p -= out * std::min(0.35f, std::fabs(spot.side) - lim);
      phys_->setTransform(o.body, p, q);
      o.sync.p = p;
      if (into > 0) {
        v -= out * (into * 1.22f);
        float along = dot(v, spot.at.dir), keep = 1 - clamp(into / 34, 0.f, 0.55f);
        v += spot.at.dir * (along * (keep - 1));
        float to = std::atan2(dot(cross(f, spot.at.dir * (along < 0 ? -1.f : 1.f)), n), dot(f, spot.at.dir * (along < 0 ? -1.f : 1.f)));
        if (std::fabs(to) < 1.2f) w += n * (to * 3.2f);
        if (into > 5 && r.drift) { r.drift = 0; r.level = 0; r.charge = 0; }
        if (near && (into > 2.5f || r.wall <= 0)) {
          Vec3 at = p + out * reach + f * (r.size.z * 0.3f);
          burst("scrape", at, clamp(into / 9, 0.12f, 1.f));
          if (into > 2.5f && r.wall <= 0) {
            r.crashes++;
            if (audio) audio->playAt("thud", at, 70, saturate(into / 13), rng.range(0.9f, 1.15f));
            if (mine) { rig.shake = clamp(into / 30, 0.05f, 0.4f); rig.shakeTime = 0.3f; send(o, "wall"); }
          }
          r.wall = 0.12f;
        }
      }
    }
    // lost: far beside the road, or under it
    bool gone = std::fabs(spot.side) > inside + (rail ? 6.f : 30.f) || spot.height < -7;
    r.lost = gone ? r.lost + h : 0;
    if (r.lost > 0.9f) { rescue(o); return; }
  } else if (p.y < -60) { rescue(o); return; }
  r.stuck = std::fabs(r.gas) > 0.4f && !r.held && !taped && length(v) < 1.2f ? r.stuck + h : 0;
  if (r.stuck > 2.6f) { rescue(o); return; }
  r.safe = std::max(0.f, r.safe - h);
  if (r.held) { v.x *= 0.7f; v.z *= 0.7f; w = w * 0.6f; }

  if (taped) {  // the recording decides where the car is; everything above only made the sounds, smoke and wheels right
    float go = o.tape->speed * h;
    Moment next = o.tape->play.at(o.tape->at + go);
    v = (next.pos - now.pos) / h;
    w = {};
    if (length(v) > 200) v = {};
    phys_->setTransform(o.body, now.pos, now.rot);
    o.e.pos = o.sync.p = now.pos;
    o.e.rot = o.sync.r = now.rot;
    r.drift = now.drift;
    r.level = now.level;
    r.nitro = now.nitro;
    r.nitroOn = now.nitroOn;
    r.boost = now.boost ? std::max(r.boost, 0.1f) : 0;
    r.held = false;
    sp = now.speed * std::min(1.f, std::fabs(o.tape->speed));
  }
  phys_->setVelocity(o.body, v);
  phys_->setSpin(o.body, w);
  r.speed = sp;
  o.gait = std::fabs(sp);
  o.gas = r.gas;

  // ---- engine
  static const float gears[] = {0, 0.24f, 0.43f, 0.63f, 0.83f, 1.6f};
  float k = std::fabs(sp) / std::max(5.f, c.topSpeed / 3.6f);
  int g = r.gear;
  while (g < 5 && k > gears[g]) g++;
  while (g > 1 && k < gears[g - 1] * 0.88f) g--;
  if (g != r.gear) { r.shift = g > r.gear ? 0.16f : 0.08f; r.gear = g; }
  r.shift = std::max(0.f, r.shift - h);
  float lo = g == 1 ? 0.f : gears[g - 1], hi = g == 5 ? 1.05f : gears[g], in = saturate((k - lo) / (hi - lo));
  float rpm = r.held ? 1000 + 4800 * std::max(0.f, r.gas) : (g == 1 ? 1100.f : 3100.f) + (g == 1 ? 4900.f : 2900.f) * in;
  if (!r.grounded && r.gas > 0) rpm = 6300;
  if (r.nitroOn || r.boost > 0) rpm += 500;
  if (r.shift > 0) rpm *= 0.8f;
  r.rpm = lerp(r.rpm, rpm, damp(r.held ? 6.f : 11.f, h));

  // ---- looks: lean, dip, wheels, smoke and tyre marks
  float latG = clamp(r.yaw * sp * 0.045f, -1.f, 1.f);
  r.roll = lerp(r.roll, -latG * 3.6f + (r.drift ? float(r.drift) * -1.6f : 0.f), damp(7, h));
  r.pitch = lerp(r.pitch, !r.grounded ? 0.f : r.braking ? -2.2f : gas > 0 ? 1.1f * (1 - k) + push * 5 : 0.f, damp(5, h));
  r.bobV += (-r.bob * 190 - r.bobV * 13) * h + (r.offRoad && r.grounded ? rng.range(-1, 1) * std::min(fast, 20.f) * 0.035f : 0);
  r.bob = clamp(r.bob + r.bobV * h, -0.12f, 0.14f);
  for (int i = 0; i < 4; i++) {
    float s = sp;
    if (i >= 2 && r.held) s = r.gas > 0.5f ? 9.f : 0.f;
    if (r.braking && fast > 18 && i < 2) s *= 0.4f;
    r.spin[i] = std::fmod(r.spin[i] - s / std::max(0.05f, r.radius) * h, 2 * PI);
  }
  bool slides = r.grounded && (r.drift || (r.braking && fast > 12) || (std::fabs(side) > 3.5f && fast > 7)), burn = r.grounded && r.held && r.gas > 0.5f;
  r.smoke += h * (slides ? 34.f : burn ? 22.f : 0.f);
  for (int i = 0; i < 2; i++) {
    Vec3 at = hits[2 + i];
    if (slides && on[2 + i]) {
      if (!r.offRoad) mark(o, i, at + n * 0.02f, rt * (0.085f + 0.02f * r.slide), r.drift ? 0.75f : 0.5f); else r.marking[i] = false;
    } else r.marking[i] = false;
    if (near && r.smoke > 1 && on[2 + i]) {
      Vec3 q0 = at + Vec3(0, 0.12f, 0);
      size_t before = particles.size();
      if (r.offRoad) burst("dust", q0, 0.07f); else burst("tyresmoke", q0, 0.10f);
      for (size_t j = before; j < particles.size(); j++) particles[j].vel += v * 0.28f;
      if (r.drift && r.level > 0) {
        static const Vec3 tint[] = {{}, {0.25f, 0.65f, 1.f}, {1.f, 0.48f, 0.08f}, {1.f, 0.18f, 0.75f}};
        before = particles.size();
        burst("driftsparks", at + Vec3(0, 0.05f, 0), 0.16f, tint[r.level]);
        for (size_t j = before; j < particles.size(); j++) particles[j].vel += v * 0.55f;
      }
    }
  }
  if (r.smoke > 1) r.smoke -= std::floor(r.smoke);
  if (near && r.offRoad && r.grounded && fast > 6 && rng.f() < 0.35f) burst("dust", hits[2 + int(rng.next() % 2)] + Vec3(0, 0.1f, 0), 0.08f);
  if (near && (r.nitroOn || r.boost > 0)) {
    size_t before = particles.size();
    Vec3 pipe = p + q * Vec3(r.size.x * 0.26f, r.wheelAt[2].y, r.size.z * 0.5f);
    burst("jet", pipe, r.nitroOn ? 0.16f : 0.09f, r.nitroOn ? Vec3(0.2f, 0.55f, 1.f) : Vec3(1.f, 0.45f, 0.1f));
    for (size_t j = before; j < particles.size(); j++) particles[j].vel += v * 0.9f - f * 5;
  }
  rideSound(o, h);
}

void World::quiet(Obj& o) {
  if (!o.ride || !audio) return;
  Ride& r = *o.ride;
  for (int* s : {&r.motor[0], &r.motor[1], &r.squeal, &r.wind, &r.jet}) if (*s) { audio->stop(*s); *s = 0; }
}
void World::rideSound(Obj& o, float) {
  if (!audio) return;
  Ride& r = *o.ride;
  bool mine = o.e.id == playerId;
  float d = length(o.e.pos - camera.pos), far = 75;
  Vec3 p = o.e.pos;
  if (!mine && d > far) { quiet(o); return; }
  auto loop = [&](int& id, const char* name, float vol, float pitch, bool always = false) {
    if (!id && (always || vol > 0.004f)) id = audio->playAt(name, p, mine ? 400.f : far, 0, pitch, true);
    if (id) { audio->update(id, vol, pitch, mine ? camera.pos + camera.forward() * 0.3f + (p - camera.pos) * 0.02f : p); if (vol <= 0.0005f && !always) { audio->stop(id); id = 0; } }
  };
  float rev = r.rpm / 3000, load = saturate(r.gas * 0.8f + (r.nitroOn || r.boost > 0 ? 0.5f : 0.f)), v = mine ? 0.30f : 0.42f;
  if (r.shift > 0) load *= 0.2f;
  loop(r.motor[0], "motor", v * (0.75f - 0.35f * load), rev, true);
  loop(r.motor[1], "motorload", v * (0.08f + 0.80f * load) * (0.55f + 0.45f * saturate(r.rpm / 6000)), rev, true);
  float slip = r.grounded && !r.offRoad ? std::max(r.drift ? 0.75f * r.slide : 0.f, r.braking && r.speed > 12 ? 0.6f : 0.f) : 0;
  if (r.held && r.gas > 0.5f) slip = 0.4f;
  loop(r.squeal, "squeal", slip * (mine ? 0.20f : 0.24f), 0.85f + 0.2f * saturate(std::fabs(r.speed) / 40) + 0.05f * float(r.level));
  if (mine) loop(r.wind, "wind", 0.34f * sq(saturate(std::fabs(r.speed) / 55)), 0.9f + std::fabs(r.speed) / 60);
  loop(r.jet, "jet", (r.nitroOn ? 0.42f : r.boost > 0 ? 0.24f : 0.f) * (mine ? 1.f : 0.5f), r.nitroOn ? 1.1f : 0.9f);
}

// ---------------------------------------------------------------- camera
bool World::rideCamera(Obj& o, float dt) {
  Ride& r = *o.ride;
  std::string view = rig.view.empty() ? "third" : rig.view;
  if (view == "top" || view == "side") return false;
  Mat4 m = renderMatrix(o);
  Vec3 base = m.col(3), U = normalize(m.col(1)), F = -normalize(m.col(2)), R = normalize(m.col(0));
  float k = saturate(std::fabs(r.speed) / 45), hot = r.nitroOn ? 1.f : r.boost > 0 ? 0.7f : 0.f;
  bool back = input.key("c") || input.key("b");
  float base_fov = rig.fov > 0 ? rig.fov : 58, fov = base_fov + 17 * k * k + 9 * hot;
  rig.yaw = clamp(rig.yaw - input.look.x, -10000.f, 10000.f);
  if (view == "first" || view == "bonnet") {
    Vec3 at = view == "first" ? base + U * (r.size.y * 0.20f) - R * (r.size.x * 0.21f) + F * (r.size.z * 0.02f) : base + U * (r.size.y * 0.36f) + F * (r.size.z * 0.16f);
    camera.pos = at + U * r.bob;
    camera.rot = lookRotation(back ? -F : F, U);
    camera.fov = lerp(camera.fov, fov + 8, rig.cut ? 1.f : damp(5, dt));
    rig.rush = lerp(rig.rush, saturate(sq(k) * 0.35f + hot * 0.65f), damp(4, dt));
    rig.cut = false;
    return true;
  }
  float dist = (rig.distance > 0 ? rig.distance : o.e.car->distance) * (view == "far" ? 1.45f : 1.f) * rig.zoom, high = (rig.height > 0 ? rig.height : 1.5f) * (view == "far" ? 1.35f : 1.f);
  Vec3 vel = phys_->velocity(o.body), go = length(vel) > 5 && r.speed > 2 ? normalize(vel) : F;
  Vec3 aim = normalize(lerp(F, go, 0.25f + 0.45f * r.slide));
  aim.y *= 0.65f;
  float yaw = degrees(std::atan2(-aim.x, -aim.z)), pitch = degrees(std::asin(clamp(aim.y, -0.9f, 0.9f)));
  auto wrap = [](float a) { a = std::fmod(a + 180, 360.f); return (a < 0 ? a + 360 : a) - 180; };
  if (rig.cut) { rig.slip = yaw; rig.back = pitch; }
  rig.slip += wrap(yaw - rig.slip) * damp(5.5f + 3 * k, dt);
  rig.back = lerp(rig.back, pitch, damp(4, dt));
  Quat q = Quat::euler({rig.back - 9.5f, rig.slip + (back ? 180.f : 0.f), 0});
  Vec3 focus = base + Vec3(0, high * 0.62f, 0);
  if (rig.cut) rig.focus = focus;
  rig.focus = Vec3(focus.x, lerp(rig.focus.y, focus.y, damp(16, dt)), focus.z);
  float d = dist * (1 + 0.10f * hot - 0.10f * k);
  Vec3 off = q * Vec3(0, 0, d) + Vec3(0, high * 0.42f, 0);
  RayHit hit;
  float len = length(off);
  if (phys_->raycast(rig.focus, off / len, len + 0.3f, hit, o.e.id) && !get(hit.entity)->ride) off = off * (std::max(1.2f, hit.dist - 0.3f) / len);
  rig.rush = lerp(rig.rush, saturate(sq(saturate(k)) * 0.35f + hot * 0.65f), damp(4, dt));
  float now = length(rig.pos);
  rig.pos = off * (rig.cut || now < 0.1f ? 1.f : lerp(now, length(off), damp(length(off) < now ? 14.f : 5.f, dt)) / length(off));
  camera.pos = rig.focus + rig.pos;
  for (auto& t : objs_) if (t->terrain) { camera.pos.y = std::max(camera.pos.y, groundHeight(camera.pos.x, camera.pos.z) + 0.35f); break; }
  Vec3 look = rig.focus + (Quat::euler({rig.back, rig.slip, 0}) * Vec3(0, 0, -6)) * (back ? -1.f : 1.f) + Vec3(0, high * 0.12f, 0);
  camera.rot = lookRotation(look - camera.pos) * Quat::euler({0, 0, clamp(-r.yaw * k * 2.4f, -4.f, 4.f)});
  camera.fov = lerp(camera.fov, fov, rig.cut ? 1.f : damp(4.5f, dt));
  if (k > 0.72f || hot > 0) {  // a little rumble at speed
    float a = 0.012f * (saturate((k - 0.7f) * 3) + hot), t = float(clock) * 31;
    camera.pos += camera.rot * Vec3(noise2(t, 0, 11), noise2(t, 0, 12), 0) * a;
  }
  rig.cut = false;
  return true;
}
}  // namespace zino
