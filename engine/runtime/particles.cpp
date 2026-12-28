// CPU particle simulation with ready-made effects.
#include "runtime/world.h"

namespace zino {
namespace {
struct Preset {
  const char* name;
  float rate;            // per second (continuous) or count (bursts)
  float life0, life1, size0, size1, grow;
  Vec3 dir;              // average velocity
  float spread;          // random velocity
  float area;            // spawn radius
  float gravity, drag, spin, stretch;
  int shape;             // see particle.glsl
  float lit;
  Vec4 c0, c1;           // linear colour; alpha
  bool rainbow, box;     // box: spawn all over the object's volume
};
const Preset kPresets[] = {
    {"fire", 55, .5f, 1.1f, .5f, .8f, -.35f, {0, 2.1f, 0}, .5f, .18f, -1.5f, .5f, 1.5f, 0, 0, 0, {1.0f, .30f, .05f, .45f}, {.5f, .05f, .01f, 0}, false, false},
    {"smoke", 14, 2.5f, 4.5f, .6f, 1.f, .9f, {0, 1.2f, 0}, .3f, .2f, -.2f, .3f, .4f, 0, 1, 1, {.20f, .20f, .22f, .55f}, {.35f, .35f, .37f, 0}, false, false},
    {"sparks", 45, .4f, 1.1f, .05f, .09f, 0, {0, 4, 0}, 3.2f, .05f, 11, .3f, 0, .05f, 2, 0, {9, 4.2f, 1.1f, 1}, {4, .7f, .1f, 0}, false, false},
    {"magic", 40, .9f, 1.8f, .10f, .24f, -.05f, {0, .8f, 0}, .7f, .5f, -.3f, .8f, 2, 0, 4, 0, {1.8f, .7f, 5.5f, 1}, {.3f, 1.8f, 5, 0}, false, false},
    {"steam", 16, 1.5f, 2.8f, .4f, .7f, .8f, {0, 1.8f, 0}, .35f, .12f, -.1f, .4f, .4f, 0, 1, 1, {.85f, .88f, .92f, .35f}, {.95f, .96f, 1, 0}, false, false},
    {"snow", 220, 5, 8, .05f, .10f, 0, {.3f, -1.5f, 0}, .5f, 14, 0, .05f, .6f, 0, 6, 1, {.95f, .97f, 1, .95f}, {.95f, .97f, 1, .2f}, false, true},
    {"rain", 700, .7f, .9f, .028f, .038f, 0, {1.2f, -17, 0}, .3f, 14, 0, 0, 0, .055f, 6, 1, {.55f, .65f, .8f, .55f}, {.55f, .65f, .8f, .4f}, false, true},
    {"leaves", 12, 4, 7, .10f, .18f, 0, {.8f, -.9f, .2f}, .7f, 8, 0, .2f, 3, 0, 3, 1, {.65f, .24f, .05f, 1}, {.5f, .12f, .03f, .6f}, false, true},
    {"fireflies", 14, 3, 6, .06f, .10f, 0, {0, .1f, 0}, .5f, 7, 0, .1f, 0, 0, 0, 0, {2.6f, 4.8f, .5f, 1}, {1.2f, 2.4f, .2f, 0}, false, true},
    {"bubbles", 18, 1.5f, 3, .10f, .26f, .05f, {0, 1.4f, 0}, .3f, .5f, -.6f, .6f, 0, 0, 5, 0, {.6f, 1.2f, 1.6f, .7f}, {.6f, 1.2f, 1.6f, 0}, false, false},
    {"hearts", 9, 1, 2, .2f, .32f, 0, {0, 1.3f, 0}, .5f, .4f, -.2f, .5f, 1, 0, 4, 0, {4, .4f, .9f, 1}, {3, .2f, .6f, 0}, false, false},
    // bursts
    {"explosion", 46, .35f, .9f, .9f, 1.9f, 1.2f, {0, 2, 0}, 7, .3f, -1, 3.4f, 1.5f, 0, 0, 0, {3.4f, 1.1f, .25f, .7f}, {.6f, .06f, .01f, 0}, false, false},
    {"explosion", 26, 1.3f, 2.8f, 1.0f, 1.8f, 1.1f, {0, 1.6f, 0}, 3, .5f, -.4f, 1.6f, .5f, 0, 1, 1, {.10f, .09f, .09f, .8f}, {.28f, .27f, .27f, 0}, false, false},
    {"explosion", 50, .5f, 1.4f, .07f, .13f, 0, {0, 5, 0}, 10, .2f, 14, .6f, 0, .045f, 2, 0, {14, 6, 1.6f, 1}, {5, .8f, .1f, 0}, false, false},
    {"confetti", 90, 1.8f, 3.2f, .10f, .17f, 0, {0, 7.5f, 0}, 3.8f, .3f, 7, 1.4f, 9, 0, 3, 1, {1, 1, 1, 1}, {1, 1, 1, .9f}, true, false},
    {"splash", 46, .5f, 1, .10f, .22f, .1f, {0, 4.2f, 0}, 2.2f, .35f, 13, .4f, 0, .03f, 6, 1, {.75f, .87f, .95f, .8f}, {.8f, .9f, 1, 0}, false, false},
    {"puff", 12, .4f, .8f, .22f, .40f, .7f, {0, .5f, 0}, 1.1f, .22f, -.1f, 2.5f, 1, 0, 1, 1, {.80f, .78f, .72f, .45f}, {.85f, .83f, .78f, 0}, false, false},
    {"dust", 16, .7f, 1.4f, .3f, .55f, 1, {0, .6f, 0}, .8f, .2f, -.1f, 1.5f, .6f, 0, 1, 1, {.72f, .66f, .55f, .35f}, {.8f, .75f, .66f, 0}, false, false},
    {"tyresmoke", 10, .5f, 1.15f, .35f, .6f, 2.1f, {0, .55f, 0}, .55f, .12f, -.25f, 1.6f, .9f, 0, 1, 1, {.80f, .80f, .82f, .26f}, {.88f, .88f, .9f, 0}, false, false},
    {"driftsparks", 14, .18f, .42f, .045f, .075f, 0, {0, 2.4f, 0}, 3.4f, .08f, 11, .8f, 0, .05f, 2, 0, {9, 9, 9, 1}, {4, 4, 4, 0}, false, false},
    {"scrape", 34, .2f, .6f, .035f, .065f, 0, {0, 2.2f, 0}, 5.5f, .15f, 13, .5f, 0, .05f, 2, 0, {13, 6.5f, 1.8f, 1}, {5, 1, .15f, 0}, false, false},
    {"jet", 8, .07f, .16f, .10f, .17f, -.3f, {0, 0, 0}, .5f, .03f, 0, 1, 0, .02f, 0, 0, {7, 7, 7, .8f}, {2, 2, 2, 0}, false, false},
    {"sparkle", 26, .4f, .9f, .10f, .22f, 0, {0, 1.4f, 0}, 2.4f, .2f, 1, 2, 3, 0, 4, 0, {6, 4.2f, 1.2f, 1}, {5, 2.4f, .4f, 0}, false, false},
    {"hit", 18, .2f, .45f, .07f, .13f, 0, {0, 1, 0}, 4.5f, .05f, 5, 2, 0, .05f, 2, 0, {9, 7, 4, 1}, {5, 1.6f, .3f, 0}, false, false},
    {"fireworks", 120, .9f, 1.8f, .10f, .17f, 0, {0, 0, 0}, 8.5f, .05f, 4, 1.3f, 0, .03f, 2, 0, {8, 8, 8, 1}, {5, 5, 5, 0}, true, false},
};
Particle make(const Preset& p, Rng& r, Vec3 at, const Vec3* color, float size, float speed, float spread) {
  Particle q{};
  q.life = r.range(p.life0, p.life1);
  q.size = r.range(p.size0, p.size1) * size;
  q.grow = p.grow * size;
  q.vel = p.dir * speed + r.unit() * (p.spread * speed * (std::string_view(p.name) == "fireworks" ? r.range(0.85f, 1) : r.f()));
  q.pos = at + r.unit() * (p.area * spread * std::cbrt(r.f()));
  q.rot = r.range(0, 2 * PI);
  q.spin = r.range(-p.spin, p.spin);
  q.shape = float(p.shape);
  q.lit = p.lit;
  q.seed = r.f();
  q.gravity = p.gravity;
  q.drag = p.drag;
  q.stretch = p.stretch;
  q.c0 = p.c0;
  q.c1 = p.c1;
  if (p.rainbow) {
    static const Vec3 c[] = {{.95f, .08f, .10f}, {1, .45f, .02f}, {1, .85f, .05f}, {.10f, .75f, .18f}, {.05f, .45f, 1}, {.55f, .15f, 1}, {1, .2f, .6f}};
    Vec3 k = c[r.next() % 7];
    float b = maxComp(p.c0.xyz());
    q.c0 = {k * b, p.c0.w};
    q.c1 = {k * maxComp(p.c1.xyz()), p.c1.w};
  }
  if (color) {
    float b0 = maxComp(p.c0.xyz()), b1 = maxComp(p.c1.xyz());
    q.c0 = {*color * b0, p.c0.w};
    q.c1 = {*color * b1, p.c1.w};
  }
  return q;
}
constexpr size_t kMaxParticles = 12000;
}  // namespace

const std::vector<std::string>& World::particleNames() {
  static const std::vector<std::string> v = [] { std::vector<std::string> r; for (auto& p : kPresets) if (r.empty() || r.back() != p.name) r.push_back(p.name); return r; }();
  return v;
}

void World::burst(const std::string& name, Vec3 at, float amount, std::optional<Vec3> color, float size) {
  bool found = false;
  for (auto& p : kPresets) {
    if (name != p.name) continue;
    found = true;
    float n = std::min(p.rate, 150.f) * amount;
    int c = int(n) + (rng.f() < n - std::floor(n) ? 1 : 0);
    for (int i = 0; i < c && particles.size() < kMaxParticles; i++) particles.push_back(make(p, rng, at, color ? &*color : nullptr, size, 1, p.box ? 0.1f : 1));
  }
  if (!found) log("warn", "There is no particle effect called \"" + name + "\"");
}

void World::emitParticles(Obj& o, float dt) {
  const ParticleCfg& c = *o.e.particles;
  Mat4 m = renderMatrix(o);
  Vec3 at = m.col(3), half = {length(m.col(0)) / 2, length(m.col(1)) / 2, length(m.col(2)) / 2};
  for (auto& p : kPresets) {
    if (c.preset != p.name) continue;
    o.emit += p.rate * c.rate * dt;
    int n = std::min(int(o.emit), 200);
    o.emit -= float(int(o.emit));
    for (int i = 0; i < n && particles.size() < kMaxParticles; i++) {
      Vec3 q = at;
      if (p.box) {  // weather follows the camera
        bool fall = p.dir.y < -1;
        q = camera.pos + camera.forward() * (fall ? 5.f : 4.f) + Vec3(rng.range(-1, 1), 0, rng.range(-1, 1)) * (p.area * c.spread);
        q.y = fall ? camera.pos.y + rng.range(2, 8) : camera.pos.y + rng.range(-2, 5);
        if (c.preset == "fireflies" || c.preset == "leaves") q = at + Vec3(rng.range(-1, 1) * std::max(half.x, 1.f), rng.range(-1, 1) * std::max(half.y, 1.f), rng.range(-1, 1) * std::max(half.z, 1.f)) * c.spread;
      }
      Particle k = make(p, rng, q, c.color ? &*c.color : nullptr, c.size, c.speed, p.box ? 0 : c.spread);
      if (!p.box) k.vel = Mat4::rotate(quatFromMat(Mat4::rotate(worldTrs(o).r))).dir(k.vel);
      particles.push_back(k);
    }
  }
}

void World::updateParticles(float dt) {
  for (size_t i = 0; i < objs_.size(); i++) if (objs_[i]->e.particles && objs_[i]->e.particles->on && objs_[i]->e.visible && !objs_[i]->dead) emitParticles(*objs_[i], dt);
  float a = radians(env.windDir);
  Vec3 wind = Vec3(std::cos(a), 0, std::sin(a)) * (env.wind * 1.6f);
  size_t k = 0;
  for (size_t i = 0; i < particles.size(); i++) {
    Particle& p = particles[i];
    p.age += dt;
    if (p.age >= p.life) continue;
    p.vel.y -= p.gravity * dt;
    p.vel *= std::exp(-p.drag * dt);
    p.pos += (p.vel + (p.lit > 0 && p.shape == 1 ? wind : Vec3())) * dt;
    p.size = std::max(0.f, p.size + p.grow * dt);
    p.rot += p.spin * dt;
    if (k != i) particles[k] = p;
    k++;
  }
  particles.resize(k);
}
}  // namespace zino
