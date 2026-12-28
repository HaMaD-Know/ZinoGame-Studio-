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
  if (o.character < 0) return;
  o.facing = yawOf(o.e.rot);
  if (o.e.id == w.playerId) w.rig.yaw = o.facing;
  else if (auto* p = w.net.character(o.e.id)) { p->rig.yaw = o.facing; p->rig.turns++; }
}
static float axis(const Input& in, bool across) {
  auto k = [&](const char* a, const char* b) { return in.key(a) || in.key(b) ? 1.f : 0.f; };
  return clamp(across ? in.stick.x + k("d", "right") - k("a", "left") : in.stick.y + k("w", "up") - k("s", "down"), -1.f, 1.f);
}
static Net::Player* seat(World& w, uint32_t id) { return w.net.many() ? w.net.playerOf(id) : nullptr; }

void World::buildApi(script::Api& a) {
  // ------------------------------------------------ C++ basics (already part of C++ in native builds, marked *)
  a.add("*Text", "string str(any value)", "Turns any value into text", FN { c.ret = c.a[0]; });
  a.add("Text", "void print(any... values)", "Writes values to the console, separated by spaces", FN { std::string s; for (int i = 0; i < c.n; i++) s += (i ? " " : "") + c.s(i); W.log("info", s); });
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
  a.add("Flow", "void save(string name, float value)", "Remembers a number after the game closes", FN { W.saved[c.s(0)] = c.f(1); if (W.onEvent) { Json j = Json::object(); j.set("type", "save"); j.set("key", c.s(0)); j.set("value", c.f(1)); W.onEvent(j); } });
  a.add("Flow", "float load(string name, float otherwise = 0)", "Reads a number stored with save", FN { auto it = W.saved.find(c.s(0)); c.ret = Value::Float(it == W.saved.end() ? c.f(1) : it->second); });

  // ------------------------------------------------ objects
  a.add("Objects", "Object self()", "The object this script belongs to", FN { c.ret = Value::Int(int(c.self)); });
  a.add("Objects", "Object player()", "The player's character or car. When several people play: the one this script belongs to, or else the nearest", FN { c.ret = obj(W.playerFor(c.self)); });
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
  a.add("Looks", "void burst(string effect, vec3 position, float amount = 1)", "One puff of particles: \"explosion\", \"confetti\", \"sparkle\", \"splash\"...", FN { W.effect(std::string(c.s(0)), c.v(1), clamp(c.f(2), 0.f, 20.f)); });
  a.add("Looks", "void Object.setParticles(string effect)", "Steady particles like \"fire\" or \"smoke\". \"\" turns them off", FN { OBJ; if (c.s(1).empty()) { o->e.particles.reset(); return; } if (!o->e.particles) o->e.particles.emplace(); o->e.particles->preset = c.s(1); o->e.particles->on = true; });

  // ------------------------------------------------ input
  a.add("Input", "bool keyDown(string key)", "Is a key held? Names: \"space\", \"left\", \"a\", \"enter\", \"mouse\"...", FN { std::string k = low(c.s(0)); c.ret = flag(W.anyInput(c.self, [&](const Input& in) { return in.key(k); })); });
  a.add("Input", "bool keyPressed(string key)", "Was a key pressed just now?", FN { std::string k = low(c.s(0)); c.ret = flag(W.anyInput(c.self, [&](const Input& in) { return in.pressed.count(k) > 0; })); });
  a.add("Input", "float axisX()", "Left/right from keys or joystick, -1 to 1", FN { float v = 0; W.anyInput(c.self, [&](const Input& in) { v = axis(in, true); return std::fabs(v) > 0.01f; }); c.ret = Value::Float(v); });
  a.add("Input", "float axisY()", "Down/up from keys or joystick, -1 to 1", FN { float v = 0; W.anyInput(c.self, [&](const Input& in) { v = axis(in, false); return std::fabs(v) > 0.01f; }); c.ret = Value::Float(v); });
  a.add("Input", "bool pointerDown()", "Is the screen touched or the mouse pressed?", FN { c.ret = flag(W.anyInput(c.self, [](const Input& in) { return in.pointerDown; })); });
  a.add("Input", "vec3 pointer()", "The place in the world under the finger or mouse", FN { RayHit h; auto* p = W.watcher(c.self); Ray r = p ? p->input.pointer : W.input.pointer; c.ret = Value::V3(W.phys_->raycast(r.o, r.d, 500, h, c.self) ? h.pos : r.o + zino::normalize(r.d) * 20.f); });
  a.add("Input", "Object pointerObject()", "The object under the finger or mouse", FN { RayHit h; auto* p = W.watcher(c.self); Ray r = p ? p->input.pointer : W.input.pointer; if (W.phys_->raycast(r.o, r.d, 500, h, c.self)) c.ret = Value::Int(int(h.entity)); });
  a.add("Input", "void addButton(string label, string key)", "Adds a touch button that works like a key", FN { std::string t = c.s(0), k = low(c.s(1)); W.screens(c.self, [&](Hud& h, Rig&) { for (auto& b : h.buttons) if (b.key == k) { b.label = t; return; } h.buttons.push_back({t, k}); }); });

  // ------------------------------------------------ game
  a.add("Game", "int score()", "The score", FN { c.ret = Value::Int(W.score); });
  a.add("Game", "void setScore(int score)", "Sets the score and shows it", FN { W.score = c.i(0); W.screens(0, [](Hud& h, Rig&) { h.showScore = true; }); });
  a.add("Game", "void addScore(int points = 1)", "Adds to the score and shows it", FN { W.score += c.i(0); W.screens(0, [](Hud& h, Rig&) { h.showScore = true; }); });
  a.add("Game", "void showMessage(any text, float seconds = 2)", "Big text in the middle of the screen", FN { std::string t = c.s(0); float until = W.time + c.f(1); W.screens(c.self, [&](Hud& h, Rig&) { h.message = t; h.messageUntil = until; }); });
  a.add("Game", "void setLabel(string name, any value)", "Shows a named value in the corner, like Lives: 3. \"\" removes it", FN {
    std::string n = c.s(0), v = c.s(1);
    W.screens(c.self, [&](Hud& h, Rig&) {
      auto& l = h.labels;
      for (size_t i = 0; i < l.size(); i++) if (l[i].first == n) { if (v.empty()) l.erase(l.begin() + long(i)); else l[i].second = v; return; }
      if (!v.empty() && l.size() < 12) l.push_back({n, v});
    });
  });
  a.add("Game", "void setBar(string name, float fraction, string color = \"green\")", "Shows a bar from 0 to 1, for health or fuel. A negative number removes it", FN { std::string n = c.s(0); float v = c.f(1); Vec3 k(0.1f, 0.8f, 0.3f); parseColor(c.s(2), k); W.screens(c.self, [&](Hud& h, Rig&) { if (v < 0) h.bars.erase(n); else h.bars[n] = {saturate(v), k}; }); });
  a.add("Game", "void win(string text = \"You win!\")", "Ends the game happily. When several people play, the others read who won", FN {
    if (W.ended) return;
    W.ended = true;
    Obj* o = W.playerFor(c.self);
    auto* who = o ? seat(W, o->e.id) : nullptr;
    W.screens(0, [](Hud& h, Rig&) { h.title = "Game over"; h.subtitle = "Tap to play again"; });
    if (who) W.screens(0, [&](Hud& h, Rig&) { h.title = who->name + " wins!"; });
    if (who) W.screens(who->obj, [&](Hud& h, Rig&) { h.title = c.s(0); });
    else W.hud.title = c.s(0);
    W.sound(0, "win", 1, 1);
    if (o) { W.effect("confetti", W.worldTrs(*o).p + Vec3(0, 2, 0), 1.5f); o->emote = "cheer"; o->emoteT = 0; }
  });
  a.add("Game", "void lose(string text = \"Game over\")", "Ends the game", FN {
    if (W.ended) return;
    W.ended = true;
    W.screens(0, [&](Hud& h, Rig&) { h.title = c.s(0); h.subtitle = "Tap to try again"; });
    W.sound(0, "lose", 1, 1);
  });
  a.add("Game", "bool isOver()", "Has win or lose been called?", FN { c.ret = flag(W.ended); });
  a.add("Game", "void restart()", "Starts the scene again", FN { W.nextScene = W.scene_; });
  a.add("Game", "void loadScene(string name)", "Goes to another scene", FN { W.nextScene = c.s(0); });

  // ------------------------------------------------ players
  a.add("Players", "int playerCount()", "How many people are playing", FN { c.ret = Value::Int(std::max(1, int(W.net.players.size()))); });
  a.add("Players", "Object playerAt(int index)", "One of the players' characters, counting from 0", FN {
    if (!W.net.many()) { if (c.i(0) == 0) c.ret = obj(W.get(W.playerId)); return; }
    if (c.i(0) >= 0 && c.i(0) < int(W.net.players.size())) c.ret = obj(W.get(W.net.players[size_t(c.i(0))]->obj));
  });
  a.add("Players", "bool Object.isPlayer()", "Is this somebody's character or car?", FN { OBJ; c.ret = flag(W.isPlayer(*o)); });
  a.add("Players", "string Object.playerName()", "The name of the person playing this character", FN { c.ret = Value::Str(""); OBJ; if (auto* p = W.net.playerOf(o->e.id)) c.ret = Value::Str(p->name); else if (o->e.id == W.playerId) c.ret = Value::Str("Player 1"); });
  a.add("Players", "int Object.playerNumber()", "1 for the first player, 2 for the second... 0 if it isn't a player", FN { OBJ; if (auto* p = W.net.playerOf(o->e.id)) c.ret = Value::Int(p->num); else c.ret = flag(o->e.id == W.playerId); });
  a.add("Players", "int Object.points()", "The points of one player", FN { OBJ; if (auto* p = seat(W, o->e.id)) c.ret = Value::Int(p->points); else c.ret = Value::Int(W.score); });
  a.add("Players", "void Object.addPoints(int points = 1)", "Gives points to one player. Everybody's points are listed on the screen. Playing alone, it is the score", FN { OBJ; if (auto* p = seat(W, o->e.id)) p->points += c.i(1); else { W.score += c.i(1); W.hud.showScore = true; } });
  a.add("Players", "void Object.setPoints(int points)", "Sets the points of one player", FN { OBJ; if (auto* p = seat(W, o->e.id)) p->points = c.i(1); else { W.score = c.i(1); W.hud.showScore = true; } });
  a.add("Players", "Object leader()", "The player with the most points", FN { if (!W.net.many()) { c.ret = obj(W.get(W.playerId)); return; } Net::Player* b = nullptr; for (auto& p : W.net.players) if (!b || p->points > b->points) b = p.get(); c.ret = obj(W.get(b->obj)); });
  a.add("Players", "void Object.tell(any text, float seconds = 2)", "Big text that only this player sees", FN { OBJ; std::string t = c.s(1); float until = W.time + c.f(2); W.screens(o->e.id, [&](Hud& h, Rig&) { h.message = t; h.messageUntil = until; }); });
  a.add("Players", "void Object.respawn()", "Puts something back where it started, standing still", FN { OBJ; W.respawn(*o); });
  a.add("Players", "void Object.setStart(vec3 position)", "Changes the place respawn goes to, for checkpoints", FN { OBJ; o->spawn = c.v(1); });

  // ------------------------------------------------ sound
  a.add("Sound", "void playSound(string name, float volume = 1, float pitch = 1)", "Plays a sound effect such as \"coin\" or one of your own", FN { W.sound(c.self, c.s(0), c.f(1), c.f(2)); });
  a.add("Sound", "void Object.playSoundHere(string name, float volume = 1)", "Plays a sound that comes from an object", FN { OBJ; W.soundAt(c.s(1), W.worldTrs(*o).p, 35, c.f(2)); });
  a.add("Sound", "void playNote(int note, float seconds = 0.4, string instrument = \"piano\")", "Plays a note. 60 is middle C", FN { if (W.audio) W.audio->note(c.i(0), c.f(1), c.s(2)); if (!W.net.many()) return; Json e = Json::object(); e.set("k", "not"); e.set("n", c.i(0)); e.set("s", c.f(1)); e.set("i", c.s(2)); W.net.event(e); });
  a.add("Sound", "void playMusic(string name)", "Background music: \"adventure\", \"happy\", \"calm\", \"action\", \"spooky\", \"space\"", FN { W.music = c.s(0); if (W.audio) W.audio->music(W.music); });
  a.add("Sound", "void stopMusic()", "Stops the music", FN { W.music.clear(); if (W.audio) W.audio->music(""); });

  // ------------------------------------------------ camera
  a.add("Camera", "void cameraFollow(Object target, float distance = 7, float height = 1.5)", "The camera follows an object", FN { W.screens(c.self, [&](Hud&, Rig& r) { r.target = c.o(0); r.distance = c.f(1); r.height = c.f(2); r.fixed = false; }); });
  a.add("Camera", "void cameraFrom(vec3 position, vec3 lookAt)", "Puts the camera at a fixed place", FN { W.screens(c.self, [&](Hud&, Rig& r) { r.cut = !r.fixed; r.fixed = true; r.fixedPos = c.v(0); r.fixedAt = c.v(1); }); });
  a.add("Camera", "void cameraReset()", "Goes back to the normal camera", FN { W.screens(c.self, [](Hud&, Rig& r) { Rig n; n.yaw = r.yaw; n.shakes = r.shakes; n.turns = r.turns; n.cuts = r.cuts + 1; r = n; }); });
  a.add("Camera", "void cameraView(string view)", "\"third\", \"first\", \"top\" or \"side\"", FN { std::string v = low(c.s(0)); W.screens(c.self, [&](Hud&, Rig& r) { r.view = v; r.fixed = false; r.cut = true; r.cuts++; }); });
  a.add("Camera", "void cameraShake(float strength = 0.5, float seconds = 0.4)", "Shakes the camera", FN { W.screens(c.self, [&](Hud&, Rig& r) { r.shake = c.f(0); r.shakeTime = c.f(1); r.shakes++; }); });
  a.add("Camera", "void cameraZoom(float angle)", "Viewing angle in degrees. Smaller = closer", FN { W.screens(c.self, [&](Hud&, Rig& r) { r.fov = clamp(c.f(0), 0.f, 130.f); }); });
  a.add("Camera", "vec3 cameraPosition()", "Where the camera is", FN { auto* p = W.watcher(c.self); c.ret = Value::V3(p ? p->camPos : W.camera.pos); });
  a.add("Camera", "vec3 cameraForward()", "Which way the camera looks", FN { auto* p = W.watcher(c.self); c.ret = Value::V3(p ? p->camDir : W.camera.forward()); });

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
