// Everything scripts can do. Declarations and docs here also produce zino.h, the reference and editor completion.
#include <cmath>
#include "runtime/world.h"

namespace zino {
using script::Call;
using script::Value;
#define W (*static_cast<World*>(c.user))
#define FN [](Call& c)
#define OBJ Obj* o = W.get(c.o(0)); if (!o) return

static Value obj(Obj* o) { return Value::Int(o ? int(o->e.id) : 0); }
static Value flag(bool b) { return Value::Int(b); }
static Value num(float f) { return Value::Float(std::isfinite(f) ? f : 0); }
static std::string low(std::string s) { for (auto& c : s) c = char(tolower((unsigned char)c)); return s; }
static float yawOf(Quat q) { Vec3 f = q * Vec3(0, 0, -1); return degrees(std::atan2(-f.x, -f.z)); }
static void setRot(World& w, Obj& o, Quat q) {
  o.e.rot = normalize(q);
  if (o.character >= 0) { o.facing = yawOf(o.e.rot); if (o.e.id == w.playerId) w.rig.yaw = o.facing; }
}

bool parseInk(const std::string& in, Vec4& out) {
  Vec3 c;
  float alpha = 1;
  std::string s = in;
  if (s.size() == 9 && s[0] == '#') { alpha = float(strtol(s.substr(7).c_str(), nullptr, 16)) / 255; s.resize(7); }
  if (!parseColor(s, c)) return false;
  for (int i = 0; i < 3; i++) c[i] = std::pow(std::max(c[i], 0.f), 1 / 2.2f);
  out = Vec4(c, alpha);
  return true;
}
static Vec4 ink(World& w, const std::string& s) { Vec4 c{1, 1, 1, 1}; parseInk(s, c); c.w *= w.pen.opacity; return c; }
static Draw& paint(World& w, Draw::Kind kind, float x, float y, const std::string& color) {
  static Draw none;
  if (w.drawing.size() >= 3000) return none = {};
  Draw d;
  d.kind = kind;
  d.x = x;
  d.y = y;
  d.a = d.b = ink(w, color);
  d.slant = w.pen.slant;
  d.shadow = w.pen.shadow;
  d.bold = w.pen.bold;
  w.drawing.push_back(std::move(d));
  return w.drawing.back();
}
Vec3 World::onScreen(Vec3 p) const {
  Vec4 c = Mat4::perspective(zino::radians(camera.fov), screen.x / std::max(1.f, screen.y), camera.near, camera.far) * (camera.view() * Vec4(p, 1));
  if (c.w < 0.05f) return {0, 0, -1};
  return {(c.x / c.w * 0.5f + 0.5f) * wide(), (0.5f - c.y / c.w * 0.5f) * 720, c.w};
}
static Road::Spot spotOf(World& w, Vec3 p) { Road* r = w.road(); return r ? r->find(p) : Road::Spot(); }
#define RIDE Obj* o = W.get(c.o(0)); if (!o || !o->ride) return; Ride& r = *o->ride; (void)r

void World::buildApi(script::Api& a) {
  // ------------------------------------------------ C++ basics (already part of C++ in native builds, marked *)
  a.add("*Text", "string str(any value)", "Turns any value into text", FN { c.ret = c.a[0]; });
  a.add("Text", "void print(any... values)", "Writes values to the console, separated by spaces", FN { std::string s; for (int i = 0; i < c.n; i++) s += (i ? " " : "") + c.s(i); W.log("info", s); });
  a.add("Text", "string to_string(any value)", "Turns a number or anything else into text", FN { c.ret = Value::Str(c.s(0)); });
  a.add("Text", "float toNumber(string text)", "Reads a number from text. Gives 0 if there is none", FN { c.ret = num(strtof(c.s(0).c_str(), nullptr)); });
  a.add("Text", "int toInt(string text)", "Reads a whole number from text", FN { c.ret = Value::Int(atoi(c.s(0).c_str())); });
#define M1(name, doc, expr) a.add("*Math", "float " name "(float x)", doc, FN { float x = c.f(0); c.ret = Value::Float(expr); })
  M1("sin", "Sine. The angle is in radians", std::sin(x));
  M1("cos", "Cosine. The angle is in radians", std::cos(x));
  M1("tan", "Tangent. The angle is in radians", std::tan(x));
  M1("asin", "Inverse sine, in radians", std::asin(x));
  M1("acos", "Inverse cosine, in radians", std::acos(x));
  M1("atan", "Inverse tangent, in radians", std::atan(x));
  M1("sqrt", "Square root", std::sqrt(x));
  M1("exp", "e to the power of x", std::exp(x));
  M1("log", "Natural logarithm", std::log(x));
  M1("floor", "Rounds down", std::floor(x));
  M1("ceil", "Rounds up", std::ceil(x));
  M1("round", "Rounds to the nearest whole number", std::round(x));
  a.add("*Math", "float atan2(float y, float x)", "Angle of the point (x, y), in radians", FN { c.ret = Value::Float(std::atan2(c.f(0), c.f(1))); });
  a.add("*Math", "float pow(float base, float exponent)", "Raises a number to a power", FN { c.ret = Value::Float(std::pow(c.f(0), c.f(1))); });
  a.add("*Math", "int abs(int x)", "Removes the minus sign", FN { c.ret = Value::Int(c.i(0) < 0 ? int(0u - uint32_t(c.i(0))) : c.i(0)); });
  a.add("*Math", "float abs(float x)", "Removes the minus sign", FN { c.ret = Value::Float(std::fabs(c.f(0))); });
  a.add("*Math", "int min(int a, int b)", "The smaller number", FN { c.ret = Value::Int(std::min(c.i(0), c.i(1))); });
  a.add("*Math", "float min(float a, float b)", "The smaller number", FN { c.ret = Value::Float(std::min(c.f(0), c.f(1))); });
  a.add("*Math", "int max(int a, int b)", "The bigger number", FN { c.ret = Value::Int(std::max(c.i(0), c.i(1))); });
  a.add("*Math", "float max(float a, float b)", "The bigger number", FN { c.ret = Value::Float(std::max(c.f(0), c.f(1))); });
  a.add("*Math", "int clamp(int value, int low, int high)", "Keeps a number between two limits", FN { c.ret = Value::Int(std::min(std::max(c.i(0), c.i(1)), c.i(2))); });
  a.add("*Math", "float clamp(float value, float low, float high)", "Keeps a number between two limits", FN { c.ret = Value::Float(std::min(std::max(c.f(0), c.f(1)), c.f(2))); });
  a.add("*Math", "float lerp(float a, float b, float t)", "Blends from a (t = 0) to b (t = 1)", FN { c.ret = Value::Float(zino::lerp(c.f(0), c.f(1), c.f(2))); });
  a.add("*Math", "vec3 lerp(vec3 a, vec3 b, float t)", "Blends between two points", FN { c.ret = Value::V3(zino::lerp(c.v(0), c.v(1), c.f(2))); });
  a.add("*Math", "float length(vec3 v)", "Length of a direction", FN { c.ret = Value::Float(zino::length(c.v(0))); });
  a.add("*Math", "vec3 normalize(vec3 v)", "The same direction with length 1", FN { c.ret = Value::V3(zino::normalize(c.v(0))); });
  a.add("*Math", "float dot(vec3 a, vec3 b)", "How much two directions agree", FN { c.ret = Value::Float(zino::dot(c.v(0), c.v(1))); });
  a.add("*Math", "vec3 cross(vec3 a, vec3 b)", "Direction at right angles to both", FN { c.ret = Value::V3(zino::cross(c.v(0), c.v(1))); });
  a.add("*Math", "float radians(float degrees)", "Degrees to radians", FN { c.ret = Value::Float(zino::radians(c.f(0))); });
  a.add("*Math", "float degrees(float radians)", "Radians to degrees", FN { c.ret = Value::Float(zino::degrees(c.f(0))); });
  a.add("Math", "float distance(vec3 a, vec3 b)", "Distance between two points", FN { c.ret = Value::Float(zino::length(c.v(0) - c.v(1))); });
  a.add("Math", "float mod(float a, float b)", "Remainder after dividing; always positive for positive b", FN { float b = c.f(1); c.ret = num(b != 0 ? c.f(0) - b * std::floor(c.f(0) / b) : 0); });
  a.add("Math", "int randomInt(int low, int high)", "Random whole number, both ends included", FN { int l = c.i(0), h = c.i(1); if (h < l) std::swap(l, h); c.ret = Value::Int(l + int(W.rng.next() % (uint32_t(h - l) + 1u ? uint32_t(h - l) + 1u : 1u))); });
  a.add("Math", "float random(float low = 0, float high = 1)", "Random number between two values", FN { c.ret = Value::Float(W.rng.range(c.f(0), c.f(1))); });
  a.add("Math", "bool chance(float percent)", "True that often, for example chance(25)", FN { c.ret = flag(W.rng.f() * 100 < c.f(0)); });
  a.add("Math", "float noise(float x, float y = 0)", "Smooth random values from -1 to 1", FN { c.ret = Value::Float(noise2(c.f(0), c.f(1), 1)); });

  // ------------------------------------------------ flow
  a.add("Flow", "void wait(float seconds = 1)", "Pauses this handler. Everything else keeps running", FN { c.sleep = std::max(0.f, c.f(0)); });
  a.add("Flow", "void nextFrame()", "Pauses until the next frame", FN { c.sleep = 0; });
  a.add("Flow", "float time()", "Seconds since the game started", FN { c.ret = Value::Float(W.time); });
  a.add("Flow", "void broadcast(string message)", "Sends a message to every object (see onMessage)", FN { W.broadcast(std::string(c.s(0))); });
  a.add("Flow", "void Object.send(string message)", "Sends a message to one object", FN { OBJ; W.send(*o, std::string(c.s(1))); });
  a.add("Flow", "void setShared(string name, float value)", "Stores a number every script can read", FN { W.shared[c.s(0)] = c.f(1); });
  a.add("Flow", "float shared(string name)", "Reads a number stored with setShared", FN { auto it = W.shared.find(c.s(0)); c.ret = Value::Float(it == W.shared.end() ? 0 : it->second); });
  a.add("Flow", "void changeShared(string name, float amount = 1)", "Adds to a shared number", FN { W.shared[c.s(0)] += c.f(1); });
  a.add("Flow", "void Object.setValue(string name, float value)", "Stores a number on an object, like its health", FN { OBJ; o->values[c.s(1)] = c.f(2); });
  a.add("Flow", "float Object.value(string name)", "Reads a number stored on an object", FN { OBJ; auto it = o->values.find(c.s(1)); c.ret = Value::Float(it == o->values.end() ? 0 : it->second); });
  a.add("Flow", "void Object.changeValue(string name, float amount = 1)", "Adds to a number stored on an object", FN { OBJ; o->values[c.s(1)] += c.f(2); });
  a.add("Flow", "void save(string name, float value)", "Remembers a number after the game closes", FN { W.keep(c.s(0), c.f(1)); });
  a.add("Flow", "float load(string name, float otherwise = 0)", "Reads a number stored with save", FN { auto it = W.saved.find(c.s(0)); c.ret = Value::Float(it == W.saved.end() ? c.f(1) : it->second); });

  // ------------------------------------------------ objects
  a.add("Objects", "Object self()", "The object this script belongs to", FN { c.ret = Value::Int(int(c.self)); });
  a.add("Objects", "Object player()", "The player's character or car", FN { c.ret = obj(W.get(W.playerId)); });
  a.add("Objects", "Object find(string name)", "Finds an object by name", FN { c.ret = obj(W.find(c.s(0))); });
  a.add("Objects", "Object findTag(string tag)", "Nearest object with a tag", FN {
    Obj* me = W.get(c.self);
    Vec3 p = me ? W.worldTrs(*me).p : Vec3();
    float best = 1e30f;
    for (auto& o : W.objects()) if (!o->dead && o->e.visible && o->e.tag == c.s(0) && o.get() != me) { float d = zino::length(W.worldTrs(*o).p - p); if (d < best) { best = d; c.ret = obj(o.get()); } }
  });
  a.add("Objects", "int countTag(string tag)", "How many visible objects have a tag", FN { int n = 0; for (auto& o : W.objects()) n += !o->dead && o->e.visible && o->e.tag == c.s(0); c.ret = Value::Int(n); });
  a.add("Objects", "Object tagged(string tag, int index)", "One of the objects with a tag, counting from 0", FN { int n = c.i(1); for (auto& o : W.objects()) if (!o->dead && o->e.visible && o->e.tag == c.s(0) && n-- == 0) { c.ret = obj(o.get()); return; } });
  a.add("Objects", "Object spawn(string name, vec3 position)", "Makes a copy of an object at a place", FN { c.ret = obj(W.spawn(std::string(c.s(0)), c.v(1))); });
  a.add("Objects", "Object create(string shape, vec3 position, string color = \"white\")", "Makes a new object from a shape such as \"cube\" or \"sphere\"", FN {
    Entity e;
    e.shape = c.s(0);
    e.name = c.s(0);
    e.pos = c.v(1);
    parseColor(c.s(2), e.mat.color);
    e.mat.emissive = e.mat.color;
    if (W.objects().size() > 6000) return;
    Obj* o = W.add(std::move(e));
    W.refresh(*o);
    c.ret = obj(o);
  });
  a.add("Objects", "Object Object.clone()", "Makes a copy of an object in the same place", FN { OBJ; c.ret = obj(W.clone(*o)); });
  a.add("Objects", "void Object.destroy()", "Removes an object from the game", FN { W.remove(c.o(0)); });
  a.add("Objects", "bool Object.exists()", "False once an object has been destroyed", FN { c.ret = flag(W.get(c.o(0))); });
  a.add("Objects", "string Object.name()", "The object's name", FN { c.ret = Value::Str(""); OBJ; c.ret = Value::Str(o->e.name); });
  a.add("Objects", "string Object.tag()", "The object's tag", FN { c.ret = Value::Str(""); OBJ; c.ret = Value::Str(o->e.tag); });
  a.add("Objects", "bool Object.hasTag(string tag)", "Checks an object's tag", FN { OBJ; c.ret = flag(o->e.tag == c.s(1)); });
  a.add("Objects", "void Object.setTag(string tag)", "Changes an object's tag", FN { OBJ; o->e.tag = c.s(1); });
  a.add("Objects", "void Object.attachTo(Object parent)", "Makes an object move together with another one. Use nullptr to let go", FN {
    OBJ;
    Obj* p = W.get(c.o(1));
    for (Obj* k = p; k; k = W.get(k->e.parent)) if (k == o) return;
    Trs w = W.worldTrs(*o);
    if (p && o->bodyDynamic) { o->e.body->type = "kinematic"; W.refresh(*o); }
    o->e.parent = p ? p->e.id : 0;
    if (!p) { o->e.scale = w.s; o->e.pos = w.p; o->e.rot = w.r; }
    else decompose(inverse(W.world(*p)) * w.mat(), o->e.pos, o->e.rot, o->e.scale);
    o->prev = {o->e.pos, o->e.scale, o->e.rot};
  });

  // ------------------------------------------------ motion
  a.add("Motion", "vec3 Object.position()", "Where an object is", FN { OBJ; c.ret = Value::V3(W.worldTrs(*o).p); });
  a.add("Motion", "void Object.setPosition(vec3 position)", "Puts an object somewhere", FN { OBJ; W.setWorldPos(*o, c.v(1)); });
  a.add("Motion", "void Object.setPosition(float x, float y, float z)", "Puts an object somewhere", FN { OBJ; W.setWorldPos(*o, {c.f(1), c.f(2), c.f(3)}); });
  a.add("Motion", "void Object.move(vec3 amount)", "Moves an object by an amount", FN { OBJ; W.setWorldPos(*o, W.worldTrs(*o).p + c.v(1)); });
  a.add("Motion", "void Object.move(float x, float y, float z)", "Moves an object by an amount", FN { OBJ; W.setWorldPos(*o, W.worldTrs(*o).p + Vec3(c.f(1), c.f(2), c.f(3))); });
  a.add("Motion", "void Object.moveForward(float distance)", "Moves an object the way it faces", FN { OBJ; Trs w = W.worldTrs(*o); W.setWorldPos(*o, w.p + w.r * Vec3(0, 0, -c.f(1))); });
  a.add("Motion", "void Object.moveToward(vec3 target, float distance)", "Moves an object toward a point without overshooting", FN { OBJ; Vec3 p = W.worldTrs(*o).p, d = c.v(1) - p; float l = zino::length(d); W.setWorldPos(*o, l <= c.f(2) ? c.v(1) : p + d * (c.f(2) / l)); });
  a.add("Motion", "void Object.glideTo(vec3 position, float seconds = 1)", "Slides smoothly to a point and waits until it gets there", FN { OBJ; o->gliding = true; o->from = W.worldTrs(*o).p; o->to = c.v(1); o->glideT = 0; o->glideLen = std::max(0.f, c.f(2)); c.sleep = o->glideLen; });
  a.add("Motion", "void Object.turn(float degrees)", "Turns an object left (or right with a minus)", FN { OBJ; setRot(W, *o, Quat::axisAngle({0, 1, 0}, zino::radians(c.f(1))) * o->e.rot); });
  a.add("Motion", "void Object.rotate(vec3 degrees)", "Rotates an object around its x, y and z axes", FN { OBJ; setRot(W, *o, o->e.rot * Quat::euler(c.v(1))); });
  a.add("Motion", "vec3 Object.rotation()", "Rotation of an object in degrees", FN { OBJ; c.ret = Value::V3(toEuler(o->e.rot)); });
  a.add("Motion", "void Object.setRotation(vec3 degrees)", "Sets the rotation in degrees", FN { OBJ; setRot(W, *o, Quat::euler(c.v(1))); });
  a.add("Motion", "void Object.lookAt(vec3 point)", "Turns an object to face a point, staying upright", FN { OBJ; Vec3 d = c.v(1) - W.worldTrs(*o).p; if (std::fabs(d.x) + std::fabs(d.z) > 1e-4f) setRot(W, *o, Quat::euler({0, zino::degrees(std::atan2(-d.x, -d.z)), 0})); });
  a.add("Motion", "void Object.aimAt(vec3 point)", "Points an object straight at a point, tilting up or down", FN { OBJ; Vec3 d = c.v(1) - W.worldTrs(*o).p; if (zino::length(d) > 1e-4f) setRot(W, *o, lookRotation(d)); });
  a.add("Motion", "vec3 Object.forward()", "The direction an object faces", FN { OBJ; c.ret = Value::V3(W.worldTrs(*o).r * Vec3(0, 0, -1)); });
  a.add("Motion", "vec3 Object.right()", "The direction to an object's right", FN { OBJ; c.ret = Value::V3(W.worldTrs(*o).r * Vec3(1, 0, 0)); });
  a.add("Motion", "vec3 Object.up()", "The direction out of an object's top", FN { OBJ; c.ret = Value::V3(W.worldTrs(*o).r * Vec3(0, 1, 0)); });
  a.add("Motion", "float Object.distanceTo(Object other)", "Distance to another object", FN { OBJ; Obj* b = W.get(c.o(1)); c.ret = Value::Float(b ? zino::length(W.worldTrs(*o).p - W.worldTrs(*b).p) : 1e9f); });
  a.add("Motion", "vec3 Object.size()", "How big an object is, relative to its shape", FN { OBJ; c.ret = Value::V3(o->e.scale); });
  a.add("Motion", "void Object.setSize(float size)", "Makes an object bigger or smaller", FN { OBJ; o->e.scale = Vec3(std::max(0.01f, c.f(1))); });
  a.add("Motion", "void Object.setSize(vec3 size)", "Sets width, height and depth", FN { OBJ; o->e.scale = vmax(c.v(1), Vec3(0.01f)); });

  // ------------------------------------------------ physics
  a.add("Physics", "vec3 Object.velocity()", "Speed and direction of an object", FN { OBJ; c.ret = Value::V3(o->character >= 0 ? o->vel + Vec3(0, o->vy, 0) : W.phys_->velocity(o->body)); });
  a.add("Physics", "void Object.setVelocity(vec3 velocity)", "Sets the speed and direction", FN { OBJ; Vec3 v = c.v(1); if (o->character >= 0) { o->vel = {v.x, 0, v.z}; o->vy = v.y; } else W.phys_->setVelocity(o->body, v); });
  a.add("Physics", "float Object.speed()", "How fast an object moves, in metres per second", FN { OBJ; c.ret = Value::Float(zino::length(o->character >= 0 ? o->vel + Vec3(0, o->vy, 0) : W.phys_->velocity(o->body))); });
  a.add("Physics", "void Object.push(vec3 velocity)", "Kicks an object: changes its velocity at once, whatever it weighs", FN { OBJ; Vec3 v = c.v(1); if (o->character >= 0) { o->vel += Vec3(v.x, 0, v.z); if (v.y != 0) { o->vy = std::max(0.f, o->vy) + v.y; o->air = 1; } } else W.phys_->setVelocity(o->body, W.phys_->velocity(o->body) + v); });
  a.add("Physics", "void Object.addForce(vec3 force)", "Pushes steadily while called every frame, in newtons", FN { OBJ; if (o->character >= 0) o->vel += c.v(1) * (kStep / 70); else W.phys_->force(o->body, c.v(1)); });
  a.add("Physics", "void Object.spin(vec3 degreesPerSecond)", "Makes a physics object spin", FN { OBJ; Vec3 v = c.v(1); W.phys_->setSpin(o->body, {zino::radians(v.x), zino::radians(v.y), zino::radians(v.z)}); });
  a.add("Physics", "void Object.jump(float height = 1.5)", "Makes a character or physics object jump", FN { OBJ; W.jump(*o, c.f(1)); });
  a.add("Physics", "bool Object.onGround()", "Is something right below it?", FN {
    OBJ;
    if (o->character >= 0) { c.ret = flag(o->grounded); return; }
    AABB b = W.bounds(*o);
    RayHit h;
    c.ret = flag(W.phys_->raycast(b.center(), {0, -1, 0}, b.extent().y + 0.12f, h, o->e.id));
  });
  a.add("Physics", "bool Object.isTouching(Object other)", "Are two objects touching?", FN { OBJ; c.ret = flag(o->touching.count(c.o(1)) > 0); });
  a.add("Physics", "void Object.setPhysics(string type)", "\"static\", \"dynamic\", \"kinematic\", \"trigger\" or \"none\"", FN {
    OBJ;
    std::string t = low(c.s(1));
    if (t == "none") o->e.body.reset();
    else {
      if (!o->e.body) o->e.body.emplace();
      o->e.body->sensor = t == "trigger";
      o->e.body->type = t == "trigger" ? "static" : t;
    }
    W.makeBody(*o);
  });
  a.add("Physics", "void Object.setBounce(float bounce)", "0 = no bounce, 1 = very bouncy", FN { OBJ; if (!o->e.body || !W.playing) return; o->e.body->bounce = c.f(1); Vec3 v = W.phys_->velocity(o->body), s = W.phys_->spin(o->body); W.makeBody(*o); W.phys_->setVelocity(o->body, v); W.phys_->setSpin(o->body, s); });
  a.add("Physics", "void Object.setGravityScale(float scale)", "0 = floats, 1 = normal, negative = falls up", FN { OBJ; if (o->e.body) o->e.body->gravity = c.f(1); W.phys_->setGravityScale(o->body, c.f(1)); });
  a.add("Physics", "void explode(vec3 position, float radius = 6, float power = 12)", "Explosion that throws things around", FN { W.explode(c.v(0), std::max(0.1f, c.f(1)), c.f(2)); });
  a.add("Physics", "Object raycast(vec3 from, vec3 direction, float distance = 100)", "First object hit by a straight line. See hitPoint and hitNormal", FN { RayHit h; if (W.phys_->raycast(c.v(0), c.v(1), std::max(0.01f, c.f(2)), h, c.self)) { c.ret = Value::Int(int(h.entity)); W.rayPoint = h.pos; W.rayNormal = h.normal; } });
  a.add("Physics", "vec3 hitPoint()", "Where the last raycast hit", FN { c.ret = Value::V3(W.rayPoint); });
  a.add("Physics", "vec3 hitNormal()", "Which way the surface hit by the last raycast faces", FN { c.ret = Value::V3(W.rayNormal); });
  a.add("Physics", "void Object.drive(float gas, float steer)", "Drives a car: gas and steer go from -1 to 1", FN { OBJ; o->scriptDriven = true; o->gas = clamp(c.f(1), -1.f, 1.f); o->vel.x = clamp(c.f(2), -1.f, 1.f); });
  a.add("Physics", "void Object.walk(vec3 direction)", "Walks a character with a player part: direction and speed in one", FN { OBJ; Vec3 v = c.v(1); if (o->character < 0) { W.setWorldPos(*o, W.worldTrs(*o).p + v * kStep); o->gait = zino::length(v); o->stride += o->gait * kStep * 3.2f; if (zino::length(v) > 0.05f) setRot(W, *o, slerp(o->e.rot, Quat::euler({0, zino::degrees(std::atan2(-v.x, -v.z)), 0}), 0.15f)); return; } o->vel = zino::lerp(o->vel, Vec3(v.x, 0, v.z), 0.4f); o->facing = zino::degrees(std::atan2(-v.x, -v.z)); });

  // ------------------------------------------------ looks
  a.add("Looks", "void Object.setColor(string color)", "A name like \"red\" or a code like \"#ff8800\"", FN { OBJ; Vec3 k; if (!parseColor(c.s(1), k)) { W.log("warn", "\"" + c.s(1) + "\" is not a colour I know"); return; } o->e.mat.color = o->e.mat.emissive = k; if (o->e.text) o->e.text->color = k; if (o->e.light) o->e.light->color = k; });
  a.add("Looks", "void Object.setColor(float red, float green, float blue)", "Mixes a colour, each part from 0 to 1", FN { OBJ; Vec3 k = srgbToLinear({c.f(1), c.f(2), c.f(3)}); o->e.mat.color = o->e.mat.emissive = k; if (o->e.light) o->e.light->color = k; });
  a.add("Looks", "void Object.setGlow(float strength)", "Makes an object shine. 0 turns it off", FN { OBJ; o->e.mat.glow = std::max(0.f, c.f(1)); });
  a.add("Looks", "void Object.setOpacity(float opacity)", "0 = invisible, 1 = solid", FN { OBJ; o->e.mat.opacity = saturate(c.f(1)); });
  a.add("Looks", "void Object.setPattern(string pattern)", "Surface such as \"wood\", \"bricks\" or \"none\"", FN { OBJ; for (size_t i = 0; i < kPatternNames.size(); i++) if (kPatternNames[i] == c.s(1)) o->e.mat.pattern = int(i); });
  a.add("Looks", "void Object.setShape(string shape)", "Changes the shape, for example to \"sphere\"", FN { OBJ; o->e.shape = c.s(1); W.makeBody(*o); });
  a.add("Looks", "void Object.setMetal(float metal, float roughness = 0.3)", "0 = plastic, 1 = metal", FN { OBJ; o->e.mat.metallic = saturate(c.f(1)); o->e.mat.roughness = saturate(c.f(2)); });
  a.add("Looks", "void Object.setShaderValue(int index, float value)", "Sets one of the four values of a custom shader", FN { OBJ; if (c.i(1) >= 0 && c.i(1) < 4) o->e.mat.user[c.i(1)] = c.f(2); });
  a.add("Looks", "void Object.show()", "Makes an object visible and solid again", FN { OBJ; W.setVisible(*o, true); });
  a.add("Looks", "void Object.hide()", "Hides an object. Nothing can bump into it while hidden", FN { OBJ; W.setVisible(*o, false); });
  a.add("Looks", "bool Object.isVisible()", "Is the object shown?", FN { OBJ; c.ret = flag(o->e.visible); });
  a.add("Looks", "void Object.say(any text, float seconds = 3)", "Shows a speech bubble", FN { OBJ; o->say = c.s(1); o->sayUntil = W.time + c.f(2); });
  a.add("Looks", "void Object.setText(any text)", "Changes the words of a text object", FN { OBJ; if (!o->e.text) o->e.text.emplace(); o->e.text->text = c.s(1); });
  a.add("Looks", "void Object.play(string animation)", "Plays an animation you made, one from a 3D model, or \"wave\", \"dance\", \"cheer\", \"sit\" on a bot. \"\" stops", FN { OBJ; W.animate(*o, std::string(c.s(1))); });
  a.add("Looks", "void Object.playAndWait(string animation)", "Plays an animation and waits until it has finished once", FN { OBJ; std::string n = c.s(1); W.animate(*o, n); c.sleep = W.animationLength(*o, n) / std::max(0.05f, o->act.speed); });
  a.add("Looks", "bool Object.isPlaying(string animation = \"\")", "Is one of your animations running? Leave out the name for any of them", FN { OBJ; c.ret = flag(o->act.on && o->act.clip && (c.s(1).empty() || o->act.clip->name == c.s(1))); });
  a.add("Looks", "void Object.setAnimationSpeed(float speed)", "1 = normal, 2 = twice as fast, 0 = stands still", FN { OBJ; o->act.speed = o->e.animSpeed = clamp(c.f(1), 0.f, 20.f); });
  a.add("Looks", "void Object.setLight(float brightness)", "Brightness of a light. 0 turns it off", FN { OBJ; if (o->e.light) o->e.light->intensity = std::max(0.f, c.f(1)); });
  a.add("Looks", "void burst(string effect, vec3 position, float amount = 1)", "One puff of particles: \"explosion\", \"confetti\", \"sparkle\", \"splash\"...", FN { W.burst(std::string(c.s(0)), c.v(1), clamp(c.f(2), 0.f, 20.f)); });
  a.add("Looks", "void Object.setParticles(string effect)", "Steady particles like \"fire\" or \"smoke\". \"\" turns them off", FN { OBJ; if (c.s(1).empty()) { o->e.particles.reset(); return; } if (!o->e.particles) o->e.particles.emplace(); o->e.particles->preset = c.s(1); o->e.particles->on = true; });

  // ------------------------------------------------ input
  a.add("Input", "bool keyDown(string key)", "Is a key held? Names: \"space\", \"left\", \"a\", \"enter\", \"mouse\"...", FN { c.ret = flag(W.input.key(low(c.s(0)))); });
  a.add("Input", "bool keyPressed(string key)", "Was a key pressed just now?", FN { c.ret = flag(W.input.pressed.count(low(c.s(0))) > 0); });
  a.add("Input", "float axisX()", "Left/right from keys or joystick, -1 to 1", FN { c.ret = Value::Float(clamp(W.input.stick.x + (W.input.key("d") || W.input.key("right") ? 1.f : 0.f) - (W.input.key("a") || W.input.key("left") ? 1.f : 0.f), -1.f, 1.f)); });
  a.add("Input", "float axisY()", "Down/up from keys or joystick, -1 to 1", FN { c.ret = Value::Float(clamp(W.input.stick.y + (W.input.key("w") || W.input.key("up") ? 1.f : 0.f) - (W.input.key("s") || W.input.key("down") ? 1.f : 0.f), -1.f, 1.f)); });
  a.add("Input", "float pointerX()", "Where the mouse or finger is, in drawing units from the left", FN { (void)c; c.ret = num(W.input.at.x); });
  a.add("Input", "float pointerY()", "Where the mouse or finger is, in drawing units from the top", FN { (void)c; c.ret = num(W.input.at.y); });
  a.add("Input", "bool pointerDown()", "Is the screen touched or the mouse pressed?", FN { c.ret = flag(W.input.pointerDown); });
  a.add("Input", "vec3 pointer()", "The place in the world under the finger or mouse", FN { RayHit h; Ray r = W.input.pointer; c.ret = Value::V3(W.phys_->raycast(r.o, r.d, 500, h, c.self) ? h.pos : r.o + zino::normalize(r.d) * 20.f); });
  a.add("Input", "Object pointerObject()", "The object under the finger or mouse", FN { RayHit h; Ray r = W.input.pointer; if (W.phys_->raycast(r.o, r.d, 500, h, c.self)) c.ret = Value::Int(int(h.entity)); });
  a.add("Input", "void addButton(string label, string key)", "Adds a touch button that works like a key", FN { for (auto& b : W.hud.buttons) if (b.key == low(c.s(1))) { b.label = c.s(0); return; } W.hud.buttons.push_back({c.s(0), low(c.s(1))}); });
  a.add("Input", "void openTouchSettings()", "Lets the player move, size and choose the touch controls. The game waits meanwhile", FN { (void)c; W.hud.openTouch = true; });
  a.add("Input", "void showTouchSettings(bool show)", "Shows or hides the small button for the touch settings. Hide it when your own menu has one", FN { W.hud.touchSettings = c.b(0); });

  // ------------------------------------------------ game
  a.add("Game", "int score()", "The score", FN { c.ret = Value::Int(W.score); });
  a.add("Game", "void setScore(int score)", "Sets the score and shows it", FN { W.score = c.i(0); W.hud.showScore = true; });
  a.add("Game", "void addScore(int points = 1)", "Adds to the score and shows it", FN { W.score += c.i(0); W.hud.showScore = true; });
  a.add("Game", "void showMessage(any text, float seconds = 2)", "Big text in the middle of the screen", FN { W.hud.message = c.s(0); W.hud.messageUntil = W.time + c.f(1); });
  a.add("Game", "void setLabel(string name, any value)", "Shows a named value in the corner, like Lives: 3. \"\" removes it", FN {
    auto& l = W.hud.labels;
    for (size_t i = 0; i < l.size(); i++) if (l[i].first == c.s(0)) { if (c.s(1).empty()) l.erase(l.begin() + long(i)); else l[i].second = c.s(1); return; }
    if (!c.s(1).empty() && l.size() < 12) l.push_back({c.s(0), c.s(1)});
  });
  a.add("Game", "void setBar(string name, float fraction, string color = \"green\")", "Shows a bar from 0 to 1, for health or fuel. A negative number removes it", FN { if (c.f(1) < 0) { W.hud.bars.erase(c.s(0)); return; } Vec3 k(0.1f, 0.8f, 0.3f); parseColor(c.s(2), k); W.hud.bars[c.s(0)] = {saturate(c.f(1)), k}; });
  a.add("Game", "void win(string text = \"You win!\")", "Ends the game happily", FN { if (W.ended) return; W.ended = W.hud.won = true; W.hud.title = c.s(0); W.hud.subtitle = "Tap to play again"; if (W.audio) W.audio->play("win"); if (Obj* p = W.get(W.playerId)) { W.burst("confetti", W.worldTrs(*p).p + Vec3(0, 2, 0), 1.5f); p->emote = "cheer"; p->emoteT = 0; } });
  a.add("Game", "void lose(string text = \"Game over\")", "Ends the game", FN { if (W.ended) return; W.ended = true; W.hud.title = c.s(0); W.hud.subtitle = "Tap to try again"; if (W.audio) W.audio->play("lose"); });
  a.add("Game", "bool isOver()", "Has win or lose been called?", FN { c.ret = flag(W.ended); });
  a.add("Game", "void restart()", "Starts the scene again", FN { W.nextScene = W.scene_; });
  a.add("Game", "void loadScene(string name)", "Goes to another scene", FN { W.nextScene = c.s(0); });

  a.add("Game", "void freeze(bool on = true)", "Stops everything except scripts, for menus and pauses", FN { W.frozen = c.b(0); });

  a.add("Game", "void goToStart()", "Back to the very beginning: the first scene, with the screens that open there", FN { W.toStart(); });

  // ------------------------------------------------ screens made in the UI tab. Items are meant by name: "Play", or "Menu/Play" if two have the same
#define ITEM UIItem* i = W.ui.item(c.s(0)); if (!i) { W.log("warn", "No screen has an item called \"" + c.s(0) + "\""); return; }
  a.add("Screens", "void showScreen(string name)", "Opens a screen from the UI tab, on top of the others", FN { if (!W.ui.open(W, c.s(0))) W.log("warn", "There is no screen called \"" + c.s(0) + "\""); });
  a.add("Screens", "void hideScreen(string name = \"\")", "Closes a screen. Without a name: the one on top", FN { W.ui.close(W, c.s(0)); });
  a.add("Screens", "bool screenOpen(string name)", "Is this screen open?", FN { c.ret = flag(W.ui.isOpen(c.s(0))); });
  a.add("Screens", "void setUiText(string item, any text)", "Changes the words of an item", FN { ITEM i->text = c.s(1); });
  a.add("Screens", "void setUiValue(string item, float value)", "Moves a bar, dial, slider or switch", FN { ITEM W.ui.setValue(W, *i, c.f(1), false); });
  a.add("Screens", "float uiValue(string item)", "What a slider or switch is set to. Switches are 0 or 1", FN { UIItem* i = W.ui.item(c.s(0)); c.ret = num(i ? W.ui.value(W, *i) : 0); });
  a.add("Screens", "void setUiColor(string item, string color)", "Colours an item: words and pictures themselves, everything else its surface", FN { ITEM Vec4 k; if (!parseInk(c.s(1), k)) return; if (i->type == UIItem::Text || i->type == UIItem::Image) i->color = k; else { i->fill = k; i->blend = false; } });
  a.add("Screens", "void setUiPicture(string item, string picture)", "Shows another picture from the project", FN { ITEM i->image = c.s(1); for (auto& s : W.project_["assets"].items()) if (s["name"].str() == c.s(1)) i->image = s["id"].str(); });
  a.add("Screens", "void showUi(string item, bool on = true)", "Shows or hides an item", FN { ITEM i->hidden = !c.b(1); });
  a.add("Screens", "void enableUi(string item, bool on = true)", "Lets a button, switch or slider be used, or greys it out", FN { ITEM i->off = !c.b(1); });
  a.add("Screens", "void moveUi(string item, float x, float y)", "Puts an item somewhere else, measured from where it is pinned", FN { ITEM i->x = c.f(1); i->y = c.f(2); });
  a.add("Screens", "void animateUi(string item, string how = \"pop\")", "Draws attention to an item: \"pop\", \"shake\", \"jump\" or \"flash\"", FN { ITEM i->nudge = c.s(1); i->nudgeAt = W.clock; });

  // ------------------------------------------------ drawing. The screen is 720 high; x grows to the right and y down
  a.add("Drawing", "float screenWidth()", "Width of the screen in drawing units. The height is always 720", FN { c.ret = num(W.wide()); });
  a.add("Drawing", "void drawText(any text, float x, float y, float size = 32, string color = \"white\", string align = \"left\")", "Writes on the screen; x and y are where the line of text stands. Draw in update, every frame anew. align: \"left\", \"center\" or \"right\"", FN {
    Draw& d = paint(W, Draw::Text, c.f(1), c.f(2), c.s(4));
    d.text = c.s(0);
    d.size = clamp(c.f(3), 1.f, 700.f);
    const std::string al = low(c.s(5));
    d.w = al == "center" ? 1.f : al == "right" ? 2.f : 0.f;
  });
  a.add("Drawing", "float textWidth(any text, float size = 32)", "How wide a line of text is", FN { c.ret = num(W.measure ? W.measure(c.s(0), c.f(1)) : float(c.s(0).size()) * c.f(1) * 0.55f); });
  a.add("Drawing", "void drawBox(float x, float y, float width, float height, string color = \"white\", float radius = 0)", "A filled box. x and y are its top left corner. Colours can be see-through: \"#00000080\"", FN { Draw& d = paint(W, Draw::Box, c.f(0), c.f(1), c.s(4)); d.w = std::max(0.f, c.f(2)); d.h = std::max(0.f, c.f(3)); d.size = std::max(0.f, c.f(5)); });
  a.add("Drawing", "void drawFade(float x, float y, float width, float height, string from, string to, bool down = false, float radius = 0)", "A box that changes from one colour to another, to the right or down", FN { Draw& d = paint(W, Draw::Box, c.f(0), c.f(1), c.s(4)); d.b = ink(W, c.s(5)); d.w = std::max(0.f, c.f(2)); d.h = std::max(0.f, c.f(3)); d.down = c.b(6); d.size = std::max(0.f, c.f(7)); });
  a.add("Drawing", "void drawRing(float x, float y, float radius, float thickness, string color = \"white\", float from = 0, float to = 360)", "A ring around a point, or a part of it. Degrees, clockwise from the top", FN { Draw& d = paint(W, Draw::Ring, c.f(0), c.f(1), c.s(4)); d.w = std::max(0.f, c.f(2)); d.h = std::max(0.f, c.f(3)); d.from = c.f(5) / 360; d.to = std::max(d.from, c.f(6) / 360); });
  a.add("Drawing", "void drawLine(float x1, float y1, float x2, float y2, float thickness = 3, string color = \"white\")", "A straight line with round ends", FN { Draw& d = paint(W, Draw::Line, c.f(0), c.f(1), c.s(5)); d.w = c.f(2); d.h = c.f(3); d.size = std::max(0.f, c.f(4)); });
  a.add("Drawing", "void drawStyle(float slant = 0, float shadow = 0, float bold = 0.4)", "How the next things are drawn: leaning, with a shadow, with thicker letters. Goes back to normal every frame", FN { W.pen.slant = clamp(c.f(0), -2.f, 2.f); W.pen.shadow = saturate(c.f(1)); W.pen.bold = clamp(c.f(2), 0.f, 1.f); });
  a.add("Drawing", "void drawOpacity(float opacity = 1)", "Makes the next things see-through: 0 = invisible, 1 = solid", FN { W.pen.opacity = saturate(c.f(0)); });
  a.add("Drawing", "bool tapped(float x, float y, float width, float height)", "Was this part of the screen clicked or tapped just now?", FN { Vec2 p = W.input.at; c.ret = flag(W.input.tapped && p.x >= c.f(0) && p.y >= c.f(1) && p.x < c.f(0) + c.f(2) && p.y < c.f(1) + c.f(3)); });
  a.add("Drawing", "bool usingTouch()", "Is the game played with fingers rather than keys?", FN { c.ret = flag(W.input.touch); });
  a.add("Drawing", "bool pointerIn(float x, float y, float width, float height)", "Is the mouse or finger over this part of the screen?", FN { Vec2 p = W.input.at; c.ret = flag(p.x >= c.f(0) && p.y >= c.f(1) && p.x < c.f(0) + c.f(2) && p.y < c.f(1) + c.f(3)); });
  a.add("Drawing", "vec3 onScreen(vec3 position)", "Where a place in the world is on the screen: x and y for drawing, z = how far away, below 0 when it is behind you", FN { c.ret = Value::V3(W.onScreen(c.v(0))); });
  a.add("Drawing", "void drawRoad(float x, float y, float width, float height, float thickness = 4, string color = \"white\")", "A map of the scene's road, fitted into a box", FN {
    Road* r = W.road();
    if (!r || r->at.empty()) return;
    AABB b;
    for (auto& k : r->at) b.add(k.p);
    Vec3 e = b.extent() * 2;
    float s = std::min(c.f(2) / std::max(1.f, e.x), c.f(3) / std::max(1.f, e.z));
    W.mapBox = {c.f(0) + c.f(2) / 2, c.f(1) + c.f(3) / 2, s, 0};
    W.mapMid = b.center();
    size_t n = r->at.size(), step = std::max<size_t>(1, n / 160), end = r->cfg.closed ? n : n - 1;
    auto at = [&](size_t i) { Vec3 q = (r->at[std::min(i, end) % n].p - W.mapMid) * s; return Vec2{W.mapBox.x + q.x, W.mapBox.y + q.z}; };
    for (size_t i = 0; i < end; i += step) { Vec2 p = at(i), q = at(i + step); Draw& d = paint(W, Draw::Line, p.x, p.y, c.s(5)); d.w = q.x; d.h = q.y; d.size = c.f(4); }
  });
  a.add("Drawing", "vec3 onRoadMap(vec3 position)", "Where a place is on the map made by drawRoad", FN { Vec3 q = (c.v(0) - W.mapMid) * W.mapBox.z; c.ret = Value::V3({W.mapBox.x + q.x, W.mapBox.y + q.z, 0}); });

  // ------------------------------------------------ roads
  a.add("Roads", "float roadLength()", "Length of the scene's road in metres", FN { Road* r = W.road(); c.ret = num(r ? r->length : 0); });
  a.add("Roads", "float roadStart()", "Where the start line is, in metres along the road", FN { Road* r = W.road(); c.ret = num(r ? std::max(0.f, r->cfg.start) : 0); });
  a.add("Roads", "vec3 roadPoint(float distance, float side = 0)", "A place on the road: metres along it, and metres to the right of its middle", FN { Road* r = W.road(); if (r) c.ret = Value::V3(r->point(c.f(0), c.f(1))); });
  a.add("Roads", "vec3 roadDirection(float distance)", "Which way the road goes", FN { Road* r = W.road(); if (r) c.ret = Value::V3(r->sample(c.f(0)).dir); });
  a.add("Roads", "float roadDistance(vec3 position)", "How far along the road a place is, in metres", FN { c.ret = num(spotOf(W, c.v(0)).s); });
  a.add("Roads", "float roadSide(vec3 position)", "How far to the right of the middle of the road a place is", FN { c.ret = num(spotOf(W, c.v(0)).side); });
  a.add("Roads", "float roadWidth(float distance)", "How wide the road is there", FN { Road* r = W.road(); c.ret = num(r ? r->sample(c.f(0)).half * 2 : 0); });
  a.add("Roads", "float roadCurve(float distance)", "How much the road bends: 0 = straight, 1 = a hairpin; to the right above 0, to the left below", FN { Road* r = W.road(); c.ret = num(r ? clamp(r->sample(c.f(0)).curve * 12, -1.f, 1.f) : 0); });
  a.add("Roads", "void Object.putOnRoad(float distance, float side = 0, float height = 0)", "Places an object on the road, facing along it", FN {
    OBJ;
    RoadSpot s;
    s.distance = c.f(1);
    s.side = c.f(2);
    s.height = c.f(3);
    s.tilt = true;
    if (o->ride) s.height += o->ride->radius - o->ride->wheelAt[0].y + 0.02f;
    W.putOnRoad(*o, s);
    if (o->body >= 0) { W.phys_->setTransform(o->body, o->e.pos, o->e.rot); if (o->bodyDynamic) { W.phys_->setVelocity(o->body, {}); W.phys_->setSpin(o->body, {}); } o->sync = W.worldTrs(*o); }
    if (o->ride) { Ride& r = *o->ride; r.s = c.f(1); r.side = c.f(2); r.speed = r.boost = 0; r.drift = 0; if (Road* q = W.road()) r.s = q->wrap(r.s); if (o->e.id == W.playerId) W.rig.cut = true; }
  });

  // ------------------------------------------------ arcade cars
  a.add("Cars", "float Object.carSpeed()", "Speed of an arcade car in km/h", FN { RIDE; c.ret = num(std::fabs(r.speed) * 3.6f); });
  a.add("Cars", "float Object.roadDistance()", "How far along the road a car is, in metres", FN { OBJ; c.ret = num(o->ride && o->ride->s >= 0 ? o->ride->s : spotOf(W, W.worldTrs(*o).p).s); });
  a.add("Cars", "float Object.roadSide()", "How far to the right of the middle of the road a car is", FN { OBJ; c.ret = num(o->ride && o->ride->s >= 0 ? o->ride->side : spotOf(W, W.worldTrs(*o).p).side); });
  a.add("Cars", "void Object.holdCar(bool on = true)", "Keeps a car at the start line. The engine still revs", FN { RIDE; r.held = c.b(1); });
  a.add("Cars", "void Object.autoDrive(float skill)", "The computer drives along the road: 0.5 = careful, 1 = very well. 0 gives the wheel back", FN { RIDE; r.pilot = clamp(c.f(1), 0.f, 1.5f); });
  a.add("Cars", "void Object.setLane(float lane)", "Where the computer likes to drive: -1 = left, 0 = the best line, 1 = right", FN { RIDE; r.lane = clamp(c.f(1), -1.f, 1.f); });
  a.add("Cars", "void Object.setCarLimit(float factor)", "Changes a car's top speed: 0.9 = a tenth slower, 1.1 = a tenth faster", FN { RIDE; r.limit = clamp(c.f(1), 0.1f, 3.f); });
  a.add("Cars", "void Object.setCar(float topSpeed, float acceleration = 11, float grip = 1.6)", "Sets up a car: top speed in km/h, how hard it pulls, how well it holds the road", FN { OBJ; if (o->e.car) { o->e.car->topSpeed = clamp(c.f(1), 10.f, 600.f); o->e.car->accel = clamp(c.f(2), 1.f, 60.f); o->e.car->grip = clamp(c.f(3), 0.3f, 5.f); } });
  a.add("Cars", "void Object.setCarStyle(string part, float value)", "Fine tuning, 1 = normal: \"drift\" = how fast slides charge the boost, \"steering\" = how quickly the car answers the wheel", FN { OBJ; if (!o->e.car) return; std::string k = low(c.s(1)); if (k == "drift") o->e.car->drift = clamp(c.f(2), 0.f, 5.f); else if (k == "steering") o->e.car->steering = clamp(c.f(2), 0.4f, 2.f); });
  a.add("Cars", "void Object.boost(float power = 0.35, float seconds = 1.2)", "A burst of speed: 0.35 = a third above the top speed", FN { OBJ; W.boostRide(*o, c.f(1), clamp(c.f(2), 0.f, 20.f)); });
  a.add("Cars", "bool Object.isBoosting()", "Is the car faster than normal right now?", FN { RIDE; c.ret = flag(r.boost > 0 || r.nitroOn); });
  a.add("Cars", "float Object.nitro()", "How full the nitro tank is, 0 to 1", FN { RIDE; c.ret = num(r.nitro); });
  a.add("Cars", "void Object.setNitro(float amount)", "Fills the nitro tank, 0 to 1", FN { RIDE; r.nitro = saturate(c.f(1)); });
  a.add("Cars", "bool Object.isDrifting()", "Is the car sliding through a corner?", FN { RIDE; c.ret = flag(r.drift != 0); });
  a.add("Cars", "int Object.driftLevel()", "How much boost the slide has earned: 0 to 3", FN { RIDE; c.ret = Value::Int(r.level); });
  a.add("Cars", "float Object.driftCharge()", "Seconds of good sliding so far", FN { RIDE; c.ret = num(r.drift ? r.charge : 0); });
  a.add("Cars", "float Object.slipstream()", "How well the car hides in the wind behind another one, 0 to 1", FN { RIDE; c.ret = num(r.draft); });
  a.add("Cars", "float Object.airTime()", "Seconds since the car left the ground", FN { RIDE; c.ret = num(r.grounded ? 0 : r.air); });
  a.add("Cars", "bool Object.isOffRoad()", "Is the car beside the road?", FN { RIDE; c.ret = flag(r.offRoad); });
  a.add("Cars", "float Object.engineSpeed()", "Turns per minute of the engine", FN { RIDE; c.ret = num(r.rpm); });
  a.add("Cars", "int Object.gear()", "The gear a car is in", FN { RIDE; c.ret = Value::Int(r.gear); });
  a.add("Cars", "void Object.resetCar()", "Puts a car back on the road", FN { OBJ; W.rescue(*o); });

  // ------------------------------------------------ sound
  a.add("Sound", "void playSound(string name, float volume = 1, float pitch = 1)", "Plays a sound effect such as \"coin\" or one of your own", FN { if (W.audio) W.audio->play(c.s(0), c.f(1), c.f(2)); });
  a.add("Sound", "void Object.playSoundHere(string name, float volume = 1)", "Plays a sound that comes from an object", FN { OBJ; if (W.audio) W.audio->playAt(c.s(1), W.worldTrs(*o).p, 35, c.f(2)); });
  a.add("Sound", "void playNote(int note, float seconds = 0.4, string instrument = \"piano\")", "Plays a note. 60 is middle C", FN { if (W.audio) W.audio->note(c.i(0), c.f(1), c.s(2)); });
  a.add("Sound", "void playMusic(string name, float volume = 0.6)", "Background music: \"adventure\", \"happy\", \"calm\", \"action\", \"spooky\", \"space\", \"bhangra\", \"desert\", \"neon\", \"garage\"", FN { if (W.audio) W.audio->music(c.s(0), clamp(c.f(1), 0.f, 2.f)); });
  a.add("Sound", "void stopMusic()", "Stops the music", FN { if (W.audio) W.audio->music(""); });

  // ------------------------------------------------ camera
  a.add("Camera", "void cameraFollow(Object target, float distance = 7, float height = 1.5)", "The camera follows an object", FN { W.rig.target = c.o(0); W.rig.distance = c.f(1); W.rig.height = c.f(2); W.rig.fixed = false; });
  a.add("Camera", "void cameraFrom(vec3 position, vec3 lookAt)", "Puts the camera at a fixed place", FN { W.rig.cut = !W.rig.fixed; W.rig.fixed = true; W.rig.fixedPos = c.v(0); W.rig.fixedAt = c.v(1); });
  a.add("Camera", "void cameraReset()", "Goes back to the normal camera", FN { float y = W.rig.yaw; W.rig = Rig(); W.rig.yaw = y; });
  a.add("Camera", "void cameraView(string view)", "\"third\", \"first\", \"top\" or \"side\"", FN { W.rig.view = low(c.s(0)); W.rig.fixed = false; W.rig.cut = true; });
  a.add("Camera", "void cameraShake(float strength = 0.5, float seconds = 0.4)", "Shakes the camera", FN { W.rig.shake = c.f(0); W.rig.shakeTime = c.f(1); });
  a.add("Camera", "void cameraZoom(float angle)", "Viewing angle in degrees. Smaller = closer", FN { W.rig.fov = clamp(c.f(0), 0.f, 130.f); });
  a.add("Camera", "vec3 cameraPosition()", "Where the camera is", FN { c.ret = Value::V3(W.camera.pos); });
  a.add("Camera", "vec3 cameraForward()", "Which way the camera looks", FN { c.ret = Value::V3(W.camera.forward()); });

  a.add("Camera", "void setPicture(string setting, float value)", "Changes the look of the picture: \"exposure\", \"contrast\", \"saturation\", \"warmth\", \"vignette\", \"bloom\", \"blur\" (of moving things), \"depth\" (0 = everything sharp) or \"focus\" (in metres)", FN {
    std::string k = low(c.s(0));
    float v = c.f(1);
    Environment& e = W.env;
    if (!std::isfinite(v)) return;
    if (k == "exposure") e.exposure = clamp(v, -6.f, 6.f);
    else if (k == "contrast") e.contrast = clamp(v, 0.f, 3.f);
    else if (k == "saturation") e.saturation = clamp(v, 0.f, 3.f);
    else if (k == "warmth") e.warmth = clamp(v, -2.f, 2.f);
    else if (k == "vignette") e.vignette = clamp(v, 0.f, 2.f);
    else if (k == "bloom") e.bloom = clamp(v, 0.f, 1.f);
    else if (k == "blur") e.motionBlur = clamp(v, 0.f, 2.f);
    else if (k == "depth") e.dof = clamp(v, 0.f, 4.f);
    else if (k == "focus") e.focus = std::max(0.1f, v);
    else W.log("warn", "There is no picture setting called \"" + k + "\"");
  });

  a.add("Cars", "int Object.crashes()", "How often a car has hit the side of the road hard", FN { RIDE; c.ret = Value::Int(r.crashes); });
  a.add("Cars", "void Object.record(bool on = true)", "Records how a car or any object moves, or stops recording. Starting again begins a new recording", FN { OBJ; Tape& t = W.tape(*o); if (c.b(1) && !t.on) { t.rec = {}; t.step = 0; } t.on = c.b(1); });
  a.add("Cars", "string Object.recording()", "What was recorded, as text that can be kept, sent and played", FN { c.ret = Value::Str(""); OBJ; if (o->tape) c.ret = Value::Str(o->tape->rec.text()); });
  a.add("Cars", "bool Object.loadRecording(string text)", "Gives an object a recording to play. False when the text is not a recording", FN { OBJ; c.ret = flag(W.tape(*o).play.read(c.s(1))); });
  a.add("Cars", "void Object.playRecording(float from = 0, float speed = 1)", "Moves an object the way it was recorded, starting at a second. Speed 0 stands still", FN { OBJ; W.playTape(*o, c.f(1), c.f(2)); });
  a.add("Cars", "float Object.recordingTime()", "The second of the recording that is playing", FN { OBJ; c.ret = num(o->tape ? o->tape->at : 0); });
  a.add("Cars", "float Object.recordingLength()", "How many seconds the loaded recording has", FN { OBJ; c.ret = num(o->tape ? o->tape->play.seconds() : 0); });

  // ------------------------------------------------ online
  a.add("Online", "void onlineAdd(string name, float value)", "Adds a number to the next message for the game's online service", FN { W.asking.set(c.s(0), c.f(1)); });
  a.add("Online", "void onlineAddText(string name, string text)", "Adds text to the next message for the game's online service", FN { W.asking.set(c.s(0), std::string(c.s(1))); });
  a.add("Online", "void online(string request)", "Sends a request with everything added. The answer arrives later, with the message \"online\"", FN { W.ask(c.s(0)); });
  a.add("Online", "float onlineNumber(string path, float otherwise = 0)", "A number from the service's answers, for example \"rows.0.score\"", FN { c.ret = num(W.answered(c.s(0)).num(c.f(1))); });
  a.add("Online", "string onlineText(string path, string otherwise = \"\")", "Text from the service's answers, for example \"rows.0.name\"", FN { const Json& j = W.answered(c.s(0)); c.ret = Value::Str(j.isString() ? j.str() : std::string(c.s(1))); });
  a.add("Online", "int onlineCount(string path)", "How many entries a list in the service's answers has", FN { const Json& j = W.answered(c.s(0)); c.ret = Value::Int(j.isArray() ? int(j.size()) : 0); });
  a.add("Online", "void askText(string title, string text = \"\", int longest = 16)", "Lets the player type something, like a name", FN {
    W.typing = {true, std::string(c.s(0)), std::string(c.s(1)), clamp(c.i(2), 1, 200)};
    W.input.down.clear();
    Json j = Json::object();
    j.set("type", "askText"); j.set("title", W.typing.title); j.set("text", W.typing.text); j.set("most", W.typing.most);
    if (W.onEvent) W.onEvent(j);
  });
  a.add("Online", "bool isTyping()", "Is the player still typing after askText?", FN { (void)c; c.ret = flag(W.typing.on); });
  a.add("Online", "bool drawTyping()", "True when the game itself has to show what is typed, as in the desktop app", FN { (void)c; c.ret = flag(W.drawTyping && W.typing.on); });
  a.add("Online", "string typedText()", "What the player typed", FN { c.ret = Value::Str(W.typing.text); });

  // ------------------------------------------------ world
  a.add("World", "void setTimeOfDay(float hour)", "Moves the sun: 0 to 24", FN { W.env.time = c.f(0) - 24 * std::floor(c.f(0) / 24); });
  a.add("World", "float timeOfDay()", "Hour of the day", FN { c.ret = Value::Float(W.env.time); });
  a.add("World", "void setClouds(float amount)", "0 = clear sky, 1 = overcast", FN { W.env.clouds = saturate(c.f(0)); });
  a.add("World", "void setFog(float amount)", "0 = none, 0.05 = thick", FN { W.env.fog = clamp(c.f(0), 0.f, 1.f); });
  a.add("World", "void setWind(float strength)", "Moves grass, leaves and clouds", FN { W.env.wind = clamp(c.f(0), 0.f, 3.f); });
  a.add("World", "void setGravity(float strength)", "20 is normal in games, 3 feels like the moon", FN { W.gravity = {0, -c.f(0), 0}; W.phys_->setGravity(W.gravity); });
  a.add("World", "void setSpeed(float speed)", "Speed of the whole game. 0.3 = slow motion", FN { W.timeScale = clamp(c.f(0), 0.f, 4.f); });
  a.add("World", "float groundHeight(float x, float z)", "Height of the terrain", FN { c.ret = Value::Float(W.groundHeight(c.f(0), c.f(1))); });
}
}  // namespace zino
