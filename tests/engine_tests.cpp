// Headless engine tests: language, runtime, physics, audio. No window or GPU needed.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iostream>
#include "platform/args.h"
#include "render/rays.h"
#include "runtime/app.h"
#include "scene/props.h"

using namespace zino;
static int failed = 0, checks = 0;
static const char* current = "";
#define CHECK(x) do { checks++; if (!(x)) { failed++; printf("  FAILED %s (%s:%d): %s\n", current, __FILE__, __LINE__, #x); } } while (0)
#define NEAR(a, b, e) do { checks++; float va = float(a), vb = float(b); if (!(std::fabs(va - vb) <= (e))) { failed++; printf("  FAILED %s (%s:%d): %s = %g, expected %g\n", current, __FILE__, __LINE__, #a, va, vb); } } while (0)

struct Game {
  Audio audio;
  World w{&audio};
  std::vector<std::string> out, errors;
  Game(const std::string& objects, const std::vector<std::string>& scripts = {}, const std::string& env = "{}") {
    w.onEvent = [this](const Json& j) { if (j["type"].str() == "log") (j["kind"].str() == "error" ? errors : out).push_back(j["text"].str() + (j.has("line") ? " @" + std::to_string(j["line"].integer()) : "")); };
    Json p = Json::object(), sc = Json::array();
    for (size_t i = 0; i < scripts.size(); i++) { Json s = Json::object(); s.set("id", "s" + std::to_string(i + 1)); s.set("name", "Script" + std::to_string(i + 1)); s.set("code", scripts[i]); sc.push(s); }
    p.set("scripts", sc);
    Json scene = Json::object(), scenes = Json::array();
    scene.set("id", "main");
    scene.set("env", Json::parse(env));
    scene.set("objects", Json::parse(objects));
    scenes.push(scene);
    p.set("scenes", scenes);
    w.loadProject(p);
    w.play();
  }
  void run(float seconds) { for (int i = 0; i < int(seconds * 60 + 0.5f); i++) w.update(kStep + 1e-6f); }
  Vec3 pos(const char* n) { Obj* o = w.find(n); return o ? w.worldTrs(*o).p : Vec3(-999); }
  bool said(const std::string& s) { for (auto& l : out) if (l == s) return true; return false; }
};
static const char* kFloor = R"({"id":1,"name":"Floor","shape":"cube","pos":[0,-0.5,0],"scale":[60,1,60],"body":{"type":"static"}})";
static std::string scene(const std::string& more) { return "[" + std::string(kFloor) + (more.empty() ? "" : "," + more) + "]"; }

static std::vector<std::string> compileErrors(const std::string& code) {
  static script::Api api;
  if (api.all().empty()) World::buildApi(api);
  std::vector<script::Diagnostic> e;
  script::compile(code, api, e);
  std::vector<std::string> r;
  for (auto& d : e) r.push_back(std::to_string(d.line) + ": " + d.message);
  return r;
}
static bool complains(const std::string& code, const std::string& part) {
  auto e = compileErrors(code);
  for (auto& s : e) if (s.find(part) != std::string::npos) return true;
  printf("  expected a message with \"%s\", got: %s\n", part.c_str(), e.empty() ? "(none)" : e[0].c_str());
  return false;
}

static void testMath() {
  Rng r(3);
  for (int i = 0; i < 200; i++) {
    Vec3 e{r.range(-88, 88), r.range(-179, 179), r.range(-179, 179)};
    Quat q = Quat::euler(e), p = Quat::euler(toEuler(q));
    NEAR(std::fabs(q.x * p.x + q.y * p.y + q.z * p.z + q.w * p.w), 1, 1e-3f);
    Mat4 m = Mat4::trs(r.unit() * 5.f, q, {r.range(.2f, 3), r.range(.2f, 3), r.range(.2f, 3)}), id = m * inverse(m);
    for (int k = 0; k < 16; k++) NEAR(id.m[k], k % 5 == 0, 1e-3f);
  }
  Vec3 d = normalize(Vec3(1, .3f, -2));
  NEAR(length(lookRotation(d) * Vec3(0, 0, -1) - d), 0, 1e-4f);
}
static void testJson() {
  Json j = Json::parse(R"({"a":[1,-2.5e1,true,null,"q\"\u00e9\n"],"b":{"c":{}}})");
  CHECK(j["a"].at(1).num() == -25 && j["a"].at(4).str() == "q\"\xc3\xa9\n");
  CHECK(Json::parse(j.dump()).dump() == j.dump());
  for (const char* bad : {"{", "[1,]", "{\"a\" 1}", "nul", "\"abc", "[1] x", ""}) { bool threw = false; try { Json::parse(bad); } catch (std::exception&) { threw = true; } CHECK(threw); }
  std::vector<uint8_t> b;
  for (int n = 0; n < 40; n++) { CHECK(base64Decode(base64Encode(b.data(), b.size())) == b); b.push_back(uint8_t(n * 37)); }
}
static void testMessages() {
  CHECK(complains("void start() { int x = 5 }", ";"));
  CHECK(complains("void start() { scor(3); }", "score"));
  CHECK(complains("void start() { int x = \"a\"; }", "int"));
  CHECK(complains("void update() { }", "float dt"));
  CHECK(complains("void start() { print(y); }", "y"));
  CHECK(complains("void start() { wait(1, 2); }", "wait"));
  CHECK(complains("void start() {", "}"));
  CHECK(complains("int f() { return; }", ""));
  CHECK(complains("struct A { int x; }; void start() { A a; a.y = 3; }", "y"));
  CHECK(complains("auto x = 5;", "auto"));
  CHECK(complains("void start() { string s = \"Score: \" + 5; }", "str("));
  CHECK(compileErrors("void start() { cout << \"hi\" << endl; std::string s = \"a\"; std::vector<int> v; }").empty());
  // garbage must never crash the compiler
  Rng r(11);
  std::string base = readFile("tests/scripts/language.cpp");
  CHECK(!base.empty());
  for (int i = 0; i < 400; i++) {
    std::string s = base;
    for (int k = 0; k < 4; k++) { size_t p = r.next() % s.size(); if (r.next() % 2) s.erase(p, r.next() % 30); else s.insert(p, 1, "{}();,.<>=+-*/&|!\"'x1#\n"[r.next() % 24]); }
    compileErrors(s);
  }
}
static void testScripts() {
  Game g(scene(R"({"id":2,"name":"A","shape":"cube","pos":[0,5,0],"scripts":["s1"]},{"id":3,"name":"B","shape":"cube","pos":[3,5,0],"scripts":["s2"],"tag":"foe"})"),
         {R"(#include "zino.h"
int n = 0;
void start() { print("one"); wait(0.5); print("two"); glideTo(vec3(0, 9, 0), 1); print("there", position().y); for (int i = 0; i < 3; i++) { wait(0.1); n++; } print("n", n); find("B").send("hello"); }
void start_2() { wait(0.25); print("between"); }
void onMessage(string m) { print("A got " + m); }
)",
          R"(void onMessage(string m) { print("B got " + m, name(), tag()); broadcast("all"); setValue("hp", 7); changeValue("hp", -2); print("hp", value("hp"), self.hasTag("foe"), findTag("foe").exists(), countTag("foe")); destroy(); print("never"); })"});
  g.run(3);
  CHECK((std::vector<std::string>(g.out.begin(), g.out.begin() + 3) == std::vector<std::string>{"one", "between", "two"}));
  CHECK(g.said("there 9") && g.said("n 3") && g.said("B got hello B foe") && g.said("A got all") && g.said("hp 5 true false 1"));
  CHECK(!g.said("never") && !g.w.find("B") && g.errors.empty());

  Game e(scene(R"({"id":2,"name":"A","shape":"cube","scripts":["s1"]})"), {"void start() {\n  while (true) { }\n}\nvoid start_2() {\n  vector<int> v;\n  print(v[3]);\n}\nint bad(int n) { return bad(n + 1); }\nvoid start_3() { bad(1); }\nvoid start_4() { int z = 0; print(5 / z); }\nvoid update(float dt) { }"});
  e.run(0.2f);
  CHECK(e.errors.size() == 4);
  auto has = [&](const char* s) { for (auto& m : e.errors) if (m.find(s) != std::string::npos) return true; return false; };
  CHECK(has("too long") && has("@6") && has("outside the vector") && has("keeps calling itself") && has("divide by zero"));
}
static void testPhysics() {
  Game g(scene(R"({"id":2,"name":"Box","shape":"cube","pos":[0,5,0],"body":{"type":"dynamic"},"scripts":["s1"]},
    {"id":3,"name":"Zone","shape":"cube","pos":[0,2.5,0],"scale":[3,0.5,3],"body":{"type":"static","sensor":true},"scripts":["s1"]},
    {"id":4,"name":"Lift","shape":"cube","pos":[10,0.25,0],"scale":[3,0.5,3],"body":{"type":"static"},"scripts":["s2"]},
    {"id":5,"name":"Rider","shape":"sphere","pos":[10,1.2,0],"body":{"type":"dynamic"}},
    {"id":6,"name":"Ball","shape":"sphere","pos":[-6,4,0],"body":{"type":"dynamic","bounce":0.8}},
    {"id":7,"name":"Rock","shape":"rock2","pos":[-12,3,0],"body":{"type":"dynamic"}},
    {"id":8,"name":"Donut","shape":"torus","pos":[-15,3,0],"body":{"type":"dynamic"}},
    {"id":9,"name":"Pool","pos":[20,2,20],"scale":[8,1,8],"water":{}},
    {"id":10,"name":"Boat","shape":"cube","pos":[20,4,20],"body":{"type":"dynamic","mass":300}},
    {"id":11,"name":"Anvil","shape":"cube","pos":[18,4,18],"body":{"type":"dynamic","mass":5000}})"),
         {"void onCollision(Object o) { print(name(), \"hit\", o.name()); }\nvoid onTrigger(Object o) { print(name(), \"trigger\", o.name()); }\nvoid onTriggerEnd(Object o) { print(name(), \"left\", o.name()); }",
          "void start() { wait(0.5); glideTo(position() + vec3(0, 4, 0), 2); }"});
  g.run(0.8f);
  float peak = 0;
  for (int i = 0; i < 60; i++) { g.run(1 / 60.f); peak = std::max(peak, g.pos("Ball").y); }
  g.run(3);
  NEAR(g.pos("Box").y, 0.5f, 0.03f);
  CHECK(g.said("Box hit Floor") && g.said("Box trigger Zone") && g.said("Zone trigger Box") && g.said("Zone left Box"));
  NEAR(g.pos("Lift").y, 4.25f, 0.01f);
  NEAR(g.pos("Rider").y, 5.0f, 0.06f);
  CHECK(peak > 1.8f);
  CHECK(g.pos("Rock").y > 0.1f && g.pos("Rock").y < 1 && g.pos("Donut").y > 0.05f && g.pos("Donut").y < 1);
  CHECK(g.pos("Boat").y > 1.4f && g.pos("Boat").y < 2.6f);   // floats
  CHECK(g.pos("Anvil").y < 0.7f);                              // sinks
  RayHit h;
  CHECK(g.w.physics().raycast({0, 10, 0}, {0, -1, 0}, 50, h) && h.entity == 2);
  NEAR(h.pos.y, 1.0f, 0.05f);
  NEAR(h.normal.y, 1, 0.01f);
  float before = g.pos("Box").x;
  g.w.explode({-1.5f, 0.3f, 0}, 6, 14);
  g.run(0.5f);
  CHECK(g.pos("Box").x > before + 1);
}
static void testPlayer() {
  Game g(scene(R"({"id":2,"name":"Hero","shape":"bot","pos":[0,0.2,0],"player":{"view":"third","jump":1.6}},
    {"id":3,"name":"Step","shape":"cube","pos":[0,0.15,-6],"scale":[6,0.3,2],"body":{"type":"static"}},
    {"id":4,"name":"Wall","shape":"cube","pos":[0,2,-14],"scale":[10,4,1],"body":{"type":"static"}},
    {"id":5,"name":"Coin","shape":"sphere","pos":[0,1,-3],"body":{"type":"static","sensor":true},"scripts":["s1"]})"),
         {"void onTrigger(Object o) { if (o == player()) { addScore(5); playSound(\"coin\"); destroy(); } }"});
  g.run(0.5f);
  NEAR(g.pos("Hero").y, 0, 0.05f);
  g.w.input.down.insert("w");
  g.run(1);
  CHECK(g.pos("Hero").z < -4 && g.pos("Hero").z > -5.5f);
  CHECK(g.w.score == 5 && !g.w.find("Coin"));
  g.run(0.35f);
  NEAR(g.pos("Hero").y, 0.3f, 0.05f);  // walked up the step
  g.run(3);
  CHECK(g.pos("Hero").z > -13.5f);       // stopped by the wall
  g.w.input.down.clear();
  g.run(0.5f);
  float ground = g.pos("Hero").y, top = 0;
  g.w.input.pressed.insert("space");
  g.w.input.down.insert("space");
  for (int i = 0; i < 60; i++) { g.run(1 / 60.f); top = std::max(top, g.pos("Hero").y - ground); }
  NEAR(top, 1.6f, 0.2f);
  g.w.setWorldPos(*g.w.find("Hero"), {100, 5, 0});
  g.run(6);
  CHECK(g.pos("Hero").y > -5 && std::fabs(g.pos("Hero").x) < 1);  // fell off and came back
  CHECK(finite(g.w.camera.pos));
}
static void testCar() {
  Game g(R"([{"id":1,"name":"Floor","shape":"cube","pos":[0,-0.5,0],"scale":[600,1,600],"body":{"type":"static"}},{"id":2,"name":"Car","shape":"car","pos":[0,1,0],"car":{}}])");
  g.run(1);
  float rest = g.pos("Car").y;
  CHECK(rest > 0.4f && rest < 1.1f);
  g.w.input.down.insert("w");
  g.run(4);
  CHECK(g.pos("Car").z < -25);
  g.w.input.down.insert("d");
  g.run(1.5f);
  CHECK(g.pos("Car").x > 1.5f);  // steers right
  g.w.input.down.clear();
  g.w.input.down.insert("s");
  g.run(5);
  Obj* c = g.w.find("Car");
  Vec3 v = g.w.physics().velocity(c->body);
  CHECK(dot(v, c->e.rot * Vec3(0, 0, -1)) < -1);  // braked, then reversed
}
static void testWorld() {
  Game g(R"([{"id":1,"name":"Land","terrain":{"style":"hills","size":80,"height":8,"seed":4}},{"id":2,"name":"Ball","shape":"sphere","pos":[5,20,5],"body":{"type":"dynamic","friction":2,"drag":0.6}},
    {"id":3,"name":"Coin","shape":"gem","pos":[0,-50,0],"visible":false,"scripts":["s1"]},{"id":4,"name":"Boss","scripts":["s2"]},{"id":5,"name":"Woods","scatter":{"kind":"trees","count":40,"radius":30}},
    {"id":6,"name":"Parent","shape":"cube","pos":[0,30,0],"rot":[0,90,0]},{"id":7,"name":"Child","parent":6,"shape":"cube","pos":[0,0,-2]}])",
         {"void start() { setTag(\"copy\"); }", "void start() { for (int i = 0; i < 5; i++) spawn(\"Coin\", vec3(i, 30, 0)); nextFrame(); nextFrame(); print(countTag(\"copy\"), groundHeight(0, 0) != 0); Object p = find(\"Parent\"); p.turn(90); print(find(\"Child\").position()); Object c = create(\"cube\", vec3(1, 2, 3), \"red\"); print(c.position()); c.attachTo(p); p.move(0, 1, 0); print(c.position()); save(\"best\", 12); print(load(\"best\"), load(\"none\", 3)); }"});
  g.run(0.2f);
  CHECK(g.said("5 true") && g.said("(0, 30, 2)") && g.said("(1, 2, 3)") && g.said("(1, 3, 3)") && g.said("12 3"));
  g.run(5);
  Vec3 b = g.pos("Ball");
  NEAR(b.y, g.w.groundHeight(b.x, b.z) + 0.5f, 0.35f);
  size_t trees = 0;
  for (auto& s : g.w.find("Woods")->scattered) trees += s.at.size();
  CHECK(trees > 20);
  // sculpting survives a round trip
  Obj* land = g.w.find("Land");
  float h0 = land->terrain->height(3, 3);
  land->terrain->brush(3, 3, 6, 2, 0, 0);
  TerrainDesc d = land->terrain->desc;
  d.sculpt = land->terrain->encodeSculpt();
  NEAR(g.w.assets.terrain(d)->height(3, 3), land->terrain->height(3, 3), 0.01f);
  CHECK(land->terrain->height(3, 3) > h0 + 1);
  // picking
  CHECK(g.w.pick({{0, 60, 0}, {0, -1, 0}}) == 6);
  // restart gives a clean game
  g.w.score = 9;
  g.w.restart();
  g.run(0.1f);
  CHECK(g.w.score == 0 && g.w.playing && g.w.find("Ball") && g.pos("Ball").y > 15);
}
static void testAnimation() {
  const std::string door = R"({"id":2,"name":"Door","shape":"cube","pos":[3,1,0],"rot":[0,90,0],"scale":[1,2,1],"scripts":["s1"],"clips":[
    {"name":"Open","length":1,"tracks":[{"prop":"pos","keys":[{"t":0,"v":[0,0,0]},{"t":1,"v":[0,2,-1]}]},{"prop":"rot","keys":[{"t":0,"v":[0,0,0]},{"t":1,"v":[0,360,0]}]},
      {"to":"Knob","prop":"scale","keys":[{"t":0,"v":[1,1,1]},{"t":0.5,"v":[3,3,3],"ease":"hold"},{"t":1,"v":[3,3,3]}]},{"prop":"color","keys":[{"t":0,"v":"#ff0000"}]},{"prop":"event","keys":[{"t":0.5,"v":"half"}]}]},
    {"name":"Bob","length":0.5,"loop":true,"tracks":[{"prop":"pos","keys":[{"t":0,"v":[0,0,0]},{"t":0.25,"v":[0,1,0]},{"t":0.5,"v":[0,0,0]}]},{"prop":"event","keys":[{"t":0.25,"v":"top"}]}]}]},
    {"id":3,"parent":2,"name":"Knob","shape":"sphere","pos":[0.4,0,0],"scale":[0.1,0.1,0.1]})";
  {
    Game g(scene(door), {R"(#include "zino.h"
int tops = 0;
void start() { wait(0.5); self().playAndWait("Open"); print("opened"); print(self().isPlaying()); wait(0.2); self().play(""); wait(0.5); print("shut"); self().play("Bob"); }
void onMessage(string m) { if (m == "half") print("half"); if (m == "top") { tops++; if (tops == 3) print("bobbed"); } }
)"});
    g.run(1.1f);
    CHECK(g.said("half") && !g.said("opened"));
    NEAR(g.pos("Door").y, 2.2f, 0.25);
    g.run(0.5f);
    CHECK(g.said("opened") && g.said("false"));
    // forward is -z of the door, which was turned by 90 degrees: that is -x
    NEAR(g.pos("Door").x, 2, 0.01); NEAR(g.pos("Door").y, 3, 0.01); NEAR(g.pos("Door").z, 0, 0.01);
    NEAR(g.w.find("Knob")->e.scale.x, 0.3f, 0.001f);
    NEAR(g.w.find("Door")->e.mat.color.y, 0, 0.001f);
    g.run(0.5f);
    NEAR(g.pos("Door").x, 3, 0.01); NEAR(g.pos("Door").y, 1, 0.01);
    NEAR(g.w.find("Knob")->e.scale.x, 0.1f, 0.001f);
    g.run(2.f);
    CHECK(g.said("bobbed"));
    CHECK(g.errors.empty());
  }
  {  // a spawned copy animates where it stands, and scripts can keep moving it
    Game k("[" + std::string(kFloor) + "," + door + R"(,{"id":9,"name":"Runner","scripts":["s2"]}])", {"void start() {}", R"(#include "zino.h"
void start() { Object d = spawn("Door", vec3(-5, 1, 4)); d.play("Bob"); for (int i = 0; i < 60; i++) { d.move(0.1, 0, 0); nextFrame(); } d.play(""); wait(0.4); print(round(d.position().x * 10), round(d.position().y * 10)); }
)"});
    k.run(2);
    CHECK(k.said("10 10"));
  }
  {  // limbs of a figure, and the preview used while editing
    World w;
    Json p = Json::parse(R"({"scenes":[{"id":"main","objects":[{"id":1,"name":"Bot","shape":"bot","pos":[1,0,0]}]}]})");
    w.loadProject(p);
    Json c = Json::parse(R"({"name":"Hi","length":1,"tracks":[{"prop":"pos","keys":[{"t":0,"v":[0,0,0]},{"t":1,"v":[0,4,0]}]},{"bone":"Head","prop":"rot","keys":[{"t":0,"v":[0,0,0],"ease":"linear"},{"t":1,"v":[0,80,0]}]}]})");
    w.preview(1, &c, 1);
    Obj* o = w.get(1);
    NEAR(o->e.pos.y, 4, 1e-4f);
    CHECK(o->act.bone("Head") && std::fabs(o->act.bone("Head")->r.y - 80) < 0.01f && o->act.bone("Head")->w == 1);
    w.preview(1, nullptr, 0.5f);
    NEAR(o->e.pos.y, 2, 1e-4f);
    NEAR(o->act.bone("Head")->r.y, 40, 0.01f);
    o->e.pos = {1, 3, 1};
    Trs rel; Vec3 rot;
    CHECK(w.previewOffset(*o, rel, rot));
    NEAR(rel.p.y, 3, 1e-4f); NEAR(rel.p.z, 1, 1e-4f); NEAR(rel.p.x, 0, 1e-4f);
    w.preview(0, nullptr, 0);
    NEAR(o->e.pos.y, 0, 1e-5f);
    CHECK(o->act.bones.empty());
  }
}
static void testRays() {  // the search trees must find what a check of every triangle finds
  std::vector<MeshData> meshes = {shapes::box(), shapes::sphere(), shapes::torus(), shapes::rock(3)};
  MeshData leaves, bent = shapes::cylinder(12);
  for (auto& v : bent.v) bent.skin.push_back(v.pos.y > 0 ? gfx::SkinVertex{{1, 0, 0, 0}, {255, 0, 0, 0}} : gfx::SkinVertex{{0, 0, 0, 0}, {255, 0, 0, 0}});
  meshes.push_back(bent);
  FrameInput in;
  in.joints = {Mat4(), Mat4::translate({0.8f, 0.5f, 0})};
  uint32_t seed = 7;
  auto rnd = [&] { seed = seed * 1664525u + 1013904223u; return float(seed >> 8) / 16777216.f; };
  auto spot = [&](float s) { return Vec3(rnd() - 0.5f, rnd() - 0.5f, rnd() - 0.5f) * s; };
  for (int i = 0; i < 90; i++) {
    DrawItem d;
    d.mesh = i % 5;
    d.model = d.prev = Mat4::trs(spot(16), Quat::euler(spot(360)), Vec3(0.6f) + Vec3(rnd(), rnd(), rnd()) * 2.f);
    if (d.mesh == 4) d.joints = 0;
    d.box = AABB();
    d.box.add(Vec3(-2.f));
    d.box.add(Vec3(2.f));
    d.box = d.box.transformed(d.model);
    in.draws.push_back(d);
  }
  RayScene rs;
  auto get = [&](int id) -> const MeshData* { return id >= 0 && id < int(meshes.size()) ? &meshes[size_t(id)] : nullptr; };
  MeshData posed = bent;
  for (size_t i = 0; i < posed.v.size(); i++) posed.v[i].pos = in.joints[posed.skin[i].joints[0]].point(posed.v[i].pos);
  for (auto& m : meshes) m.computeBox();
  posed.computeBox();
  for (int round = 0; round < 2; round++) {  // the second time with one mesh gone and back, as when a level changes
    if (round) { rs.forget(2); in.draws.erase(in.draws.begin(), in.draws.begin() + 30); }
    CHECK(rs.build(in, get) == int(in.draws.size()));
    int hits = 0, wrong = 0;
    for (int i = 0; i < 1500; i++) {
      Vec3 o = spot(30), d = normalize(spot(16) - o);
      float best = 1e30f;
      for (auto& it : in.draws) {
        Mat4 inv = inverse(it.model);
        float t = best;
        const MeshData& m = it.mesh == 4 ? posed : meshes[size_t(it.mesh)];
        if (m.raycast({inv.point(o), inv.dir(d)}, t)) best = std::min(best, t);
      }
      RayHitCpu h = rs.trace(o, d);
      bool any = best < 1e29f;
      hits += any;
      wrong += any != (h.draw >= 0) || (any && std::fabs(h.t - best) > 1e-3f * std::max(1.f, best));
    }
    CHECK(hits > 300);
    if (wrong > 2) printf("  %d of %d rays differ\n", wrong, hits);
    CHECK(wrong <= 2);  // rays that graze an edge may go either way
  }
}

static void testAudio() {
  Audio a(48000);
  std::vector<float> buf(4800 * 2);
  for (auto& n : Audio::effectNames()) {
    int h = a.play(n);
    CHECK(h != 0);
    a.mix(buf.data(), 4800);
    float peak = 0;
    bool ok = true;
    for (float v : buf) { ok &= std::isfinite(v); peak = std::max(peak, std::fabs(v)); }
    CHECK(ok && peak > 0.005f && peak <= 1);
    a.stopAll();
    a.mix(buf.data(), 4800);
  }
  CHECK(a.play("no such sound") == 0);
  // motor and tyre loops must not click where they start again
  for (const char* n : {"motor", "motorload", "squeal", "jet", "cheer"}) {
    Audio one(48000);
    one.play(n, 1, 1, true);
    std::vector<float> all(size_t(48000 * 13));
    one.mix(all.data(), 48000 * 13 / 2);
    float usual = 0, most = 0;
    for (size_t i = 9602; i < all.size(); i += 2) { float d = std::fabs(all[i] - all[i - 2]); if (i < 80000) usual = std::max(usual, d); most = std::max(most, d); }
    if (most > usual * 1.6f) printf("  %s clicks: %.3f, usually %.3f\n", n, most, usual);
    CHECK(usual > 0 && most <= usual * 1.6f);
  }
  for (auto& n : Audio::musicNames()) {
    a.music(n);
    double sum = 0;
    float peak = 0;
    for (int i = 0; i < 40; i++) { a.mix(buf.data(), 4800); for (float v : buf) { sum += double(v) * v; peak = std::max(peak, std::fabs(v)); } }
    CHECK(sum > 1 && peak <= 1);
    a.stopAll();
  }
}
static void testShapes() {
  for (auto& n : shapes::names()) {
    MeshData m = shapes::byName(n);
    CHECK(!m.v.empty() && m.i.size() % 3 == 0);
    for (uint32_t i : m.i) if (i >= m.v.size()) { CHECK(false); break; }
    for (auto& v : m.v) if (!finite(v.pos) || std::fabs(length(v.nrm) - 1) > 0.02f) { printf("  %s\n", n.c_str()); CHECK(false); break; }
  }
  std::string err;
  const uint8_t junk[] = "glTFxxxxxxxxxxxxxxxxxxxxxxxxxxx";
  CHECK(!loadModel(junk, sizeof junk, &err) && !err.empty());
  CHECK(!decodeImage(junk, sizeof junk));
}
static void testRoads() {
  Game g(R"([{"id":1,"name":"Land","terrain":{"style":"hills","size":400,"height":20,"seed":3,"res":129}},
    {"id":2,"name":"Road","road":{"width":12,"start":40,"blend":20,"points":[{"p":[-120,6,80]},{"p":[60,6,90]},{"p":[130,9,0],"kind":"bridge"},{"p":[60,12,-90],"kind":"tunnel"},{"p":[-90,9,-80],"kind":"ground"},{"p":[-140,7,0]}]}},
    {"id":3,"name":"Trees","scatter":{"kind":"house","road":true,"near":6,"far":20,"count":30}},
    {"id":4,"name":"Cone","shape":"trafficcone","onRoad":{"distance":100,"side":3}},
    {"id":5,"name":"Car","shape":"cube","scale":[1.5,1.2,3.4],"car":{"style":"arcade","topSpeed":150},"onRoad":{"distance":30,"side":0,"height":0.8}},
    {"id":6,"name":"Script","scripts":["s1"]}])", {R"(void start() {
      print("same", abs(roadDistance(roadPoint(120, 3)) - 120) < 0.6 && abs(roadSide(roadPoint(120, 3)) - 3) < 0.1);
      print("start", roadStart(), roadLength() > 500);
      Object car = find("Car"); car.holdCar(); wait(1); print("held", car.carSpeed() < 3); car.holdCar(false); car.autoDrive(1); wait(6); print("drives", car.carSpeed() > 50);
      car.putOnRoad(200, 2); wait(0.1); print("put", abs(car.roadDistance() - 200) < 12); car.setNitro(1); print("nitro", car.nitro() > 0.9); car.boost(0.4, 1); wait(0.1); print("boost", car.isBoosting()); }
      void update(float dt) { drawText("Hi", 10, 40); drawBox(0, 0, 10, 10, "#ff000080"); drawRing(50, 50, 20, 4, "red", 0, 90); drawRoad(100, 100, 200, 200); })"});
  g.run(9);
  for (const char* s : {"same true", "start 40 true", "held true", "drives true", "put true", "nitro true", "boost true"}) { if (!g.said(s)) printf("  missing: %s\n", s); CHECK(g.said(s)); }
  CHECK(g.errors.empty() && g.w.scriptErrors.empty());
  Road* r = g.w.road();
  CHECK(r && r->cfg.closed);
  if (!r) return;
  Terrain* t = nullptr;
  for (auto& o : g.w.objects()) if (o->terrain) t = o->terrain.get();
  CHECK(t);
  int above = 0;
  for (float s = 0; s < r->length; s += 5) { auto a = r->sample(s); CHECK(std::fabs(length(a.dir) - 1) < 0.01f); for (float k : {-0.9f, 0.f, 0.9f}) { Vec3 p = r->point(s, a.half * k); if (t && t->height(p.x, p.z) > p.y) above++; } }
  CHECK(above == 0);  // no grass on the asphalt
  CHECK(g.w.drawing.size() > 20);
  Vec4 c;
  CHECK(parseInk("#ff000080", c) && c.x > 0.99f && c.w > 0.49f && c.w < 0.51f && !parseInk("nonsense", c));
  for (auto& n : props::names()) { auto m = g.w.assets.shape(n); CHECK(m && !m->data.v.empty() && m->baked); }
  // letters: every closed outline has as much front as back, and an 8 keeps its two holes
  for (const char* n : {"letters:8", "letters:RUSH 08", "italic:%&@"}) {
    MeshData m = props::letters(n);
    float front = 0, back = 0;
    for (size_t i = 0; i + 2 < m.i.size(); i += 3) { Vec3 a = m.v[m.i[i]].pos, k = cross(m.v[m.i[i + 1]].pos - a, m.v[m.i[i + 2]].pos - a); (k.z > 0 ? front : back) += std::fabs(k.z) / 2; }
    CHECK(front > 0.1f && std::fabs(front - back) < 0.01f * front);
    CHECK(front < 0.75f * (m.box.hi.x - m.box.lo.x) * (m.box.hi.y - m.box.lo.y));
  }
}
static void testScreens() {  // menus made in the UI tab
  Json project = Json::parse(R"({"startScene":"a","scenes":[
    {"id":"a","name":"One","env":{},"objects":[{"id":1,"name":"Boss","shape":"cube","pos":[0,1,0],"scripts":["s"]}]},
    {"id":"b","name":"Two","env":{},"objects":[{"id":1,"name":"Boss","shape":"cube","pos":[0,1,0],"scripts":["s"]}]}],
    "scripts":[{"id":"s","name":"S","mode":"cpp","code":"int n = 0; void start() { setShared(\"started\", 1); } void update(float dt) { changeShared(\"ticks\", 1); } void onButton(string name) { if (name == \"Boom\") { n++; setUiText(\"Boom\", n); lose(\"Ouch\"); } if (name == \"Fire\") changeShared(\"shots\", 1); } void onChange(string name, float v) { setShared(\"heard\", v); } void onScreen(string name) { if (name == \"Pause\") { wait(0.05); changeShared(\"pauses\", 1); } } void onKey(string k) { if (k == \"f\") changeShared(\"keys\", 1); }"}],
    "screens":[
     {"id":"m","name":"Menu","when":"open","pause":true,"items":[
        {"id":"m1","name":"Play","type":"button","x":0,"y":-60,"w":300,"h":90,"pin":"c","do":"close"},
        {"id":"m2","name":"Settings","type":"button","x":0,"y":60,"w":300,"h":90,"pin":"c","do":"show","to":"o"}]},
     {"id":"o","name":"Options","pause":true,"items":[
        {"id":"o1","name":"Volume","type":"slider","x":0,"y":-60,"w":400,"h":60,"from":"volume"},
        {"id":"o2","name":"Hard","type":"switch","x":0,"y":60,"w":400,"h":60,"from":"hard","keep":true}]},
     {"id":"h","name":"Display","when":"start","items":[
        {"id":"h1","name":"Points","type":"text","text":"Points {score}, {time}, {hard}, {none:2}","x":20,"y":20,"w":300,"h":50,"pin":"tl"},
        {"id":"h2","name":"Boom","type":"button","x":-20,"y":20,"w":100,"h":80,"pin":"tr"},
        {"id":"h3","name":"Fire","type":"button","x":-20,"y":-20,"w":100,"h":80,"pin":"br","do":"key","to":"f"},
        {"id":"h4","name":"Strip","type":"panel","x":10,"y":-5,"w":1,"h":40,"pin":"b","fillW":true,"fill":"#000000"}]},
     {"id":"p","name":"Pause","key":"escape","pause":true,"items":[{"id":"p1","name":"Back","type":"button","x":0,"y":0,"w":300,"h":90,"do":"close"},{"id":"p2","name":"Home","type":"button","x":0,"y":120,"w":300,"h":90,"do":"begin"},{"id":"p3","name":"Next","type":"button","x":0,"y":240,"w":300,"h":90,"do":"scene","to":"b"}]},
     {"id":"l","name":"Lost","when":"lose","items":[{"id":"l1","name":"Again","type":"button","x":0,"y":0,"w":300,"h":90,"do":"restart"},{"id":"l2","name":"Why","type":"text","text":"{title}!","x":0,"y":200,"w":300,"h":90}]}]})");
  World w;
  std::map<std::string, float> told;
  int problems = 0;
  w.onEvent = [&](const Json& j) { if (j["type"].str() == "save") told[j["key"].str()] = float(j["value"].num()); else if (j["type"].str() == "log") { problems++; printf("    %s\n", j["text"].str().c_str()); } };
  w.loadProject(project);
  CHECK(w.scriptErrors.empty());
  w.screen = {1600, 900};
  w.play();
  Controls c;
  auto frames = [&](int n) { for (int i = 0; i < n; i++) { c.layout(w, 1600, 900, 1, 1 / 60.f); w.update(1 / 60.f); } };
  auto middle = [&](const char* n) { auto b = w.ui.box(*w.ui.item(n), 1600, 900); return Vec2{b.x + b.w / 2, b.y + b.h / 2}; };
  auto tap = [&](const char* n) { Vec2 p = middle(n); c.down(w, 5, p.x, p.y, true, 1, 1600, 900); frames(1); c.up(w, 5, p.x, p.y, 1); frames(1); };
  // the first menu holds the game; scripts begin when it closes
  frames(20);
  CHECK(w.ui.isOpen("Menu") && w.ui.isOpen("Display") && w.ui.holding() && w.time == 0 && !w.shared.count("started"));
  // places: 720 units on the shorter side, pinned to corners, the notch left free
  auto b = w.ui.box(*w.ui.item("Points"), 1600, 900);
  CHECK(std::fabs(b.x - 25) < 0.01f && std::fabs(b.y - 25) < 0.01f && std::fabs(b.w - 375) < 0.01f);
  b = w.ui.box(*w.ui.item("Boom"), 1600, 900);
  CHECK(std::fabs(b.x + b.w - 1575) < 0.01f);
  w.ui.safe[2] = 80;
  CHECK(std::fabs(w.ui.box(*w.ui.item("Boom"), 1600, 900).x + b.w - 1495) < 0.01f);
  w.ui.safe[2] = 0;
  b = w.ui.box(*w.ui.item("Strip"), 900, 1600);
  CHECK(std::fabs(b.x - 12.5f) < 0.01f && std::fabs(b.w - 875) < 0.01f && std::fabs(b.y + b.h - 1593.75f) < 0.01f);
  // what lies under a menu can't be used
  tap("Boom");
  CHECK(!w.ended);
  tap("Settings");
  CHECK(w.ui.isOpen("Options") && w.ui.isOpen("Menu"));
  tap("Hard");
  CHECK(w.shared["hard"] == 1 && told["hard"] == 1);
  Vec2 v = middle("Volume");
  c.down(w, 5, v.x, v.y, true, 1, 1600, 900);
  frames(1);
  CHECK(std::fabs(told["ui.volume"] - 0.5f) < 0.01f);
  c.move(w, 5, v.x - 900, v.y, 1);
  c.up(w, 5, v.x - 900, v.y, 1);
  frames(1);
  CHECK(told["ui.volume"] == 0);
  CHECK(w.ui.key(w, "escape", true) && !w.ui.isOpen("Options") && w.ui.isOpen("Menu"));
  CHECK(w.ui.key(w, "escape", true) && w.ui.isOpen("Menu"));  // the first menu stays
  tap("Play");
  frames(75);
  CHECK(!w.ui.holding() && w.shared["started"] == 1 && w.time > 1.1f && w.shared["heard"] == 0 && w.shared.count("heard"));
  w.score = 7;
  CHECK(w.ui.words(w, "{score}|{time}|{hard}|{none:2}|{score:time}") == "7|0:01|1|0.00|0:07" && w.ui.uses("score") && !w.ui.uses("coins"));
  // a button that is a key, held and let go; a tap beside it reaches the game
  Vec2 f = middle("Fire");
  c.down(w, 7, f.x, f.y, true, 1, 1600, 900);
  frames(3);
  CHECK(w.input.down.count("f") && w.shared["keys"] == 1);
  c.up(w, 7, f.x, f.y, 1);
  frames(2);
  CHECK(!w.input.down.count("f") && w.shared["shots"] == 1);
  c.down(w, 7, 800, 300, false, 1, 1600, 900);
  CHECK(w.input.down.count("mouse"));
  c.up(w, 7, 800, 300, 1);
  // pause with a key, choose with keys
  float was = w.time;
  CHECK(w.ui.key(w, "escape", true) && w.ui.isOpen("Pause"));
  frames(10);
  CHECK(w.time == was && w.shared["pauses"] == 1);
  w.ui.key(w, "down", true);
  CHECK(w.ui.focus == 0);
  w.ui.key(w, "down", true);
  w.ui.key(w, "down", true);
  CHECK(w.ui.focus == 2);
  w.ui.key(w, "enter", true);
  frames(3);
  CHECK(w.sceneId() == "b" && !w.ui.isOpen("Pause") && !w.ui.isOpen("Menu") && w.ui.isOpen("Display") && w.time > 0);
  // losing opens its own screen
  tap("Boom");
  frames(1);
  CHECK(w.ended && w.ui.isOpen("Lost") && w.ui.words(w, w.ui.item("Why")->text) == "Ouch!" && w.ui.item("Boom")->text == "1");
  c.down(w, 5, 30, 800, true, 1, 1600, 900);
  c.up(w, 5, 30, 800, 1);
  frames(2);
  CHECK(w.ended);  // a tap beside the button doesn't restart
  tap("Again");
  frames(2);
  CHECK(!w.ended && !w.ui.isOpen("Lost") && w.sceneId() == "b" && w.ui.item("Boom")->text.empty());
  w.ui.key(w, "escape", true);
  tap("Home");
  frames(2);
  CHECK(w.sceneId() == "a" && w.ui.isOpen("Menu") && w.ui.holding());
  CHECK(problems == 0);
}
static void testTouch() {  // thumbs on a phone: 844 x 390 points, two pixels each
  Json project = Json::parse(readFile("games/rush.zino"));
  World w;
  std::map<std::string, float> told;
  w.onEvent = [&](const Json& j) { if (j["type"].str() == "save") told[j["key"].str()] = float(j["value"].num()); };
  w.loadProject(project);
  w.openScene("fort");
  w.play();
  Controls c;
  const int W = 1688, H = 780;
  const float s = 2;
  c.touch = w.input.touch = true;
  auto frames = [&](int n) { for (int i = 0; i < n; i++) { c.layout(w, W, H, s, 1 / 60.f); if (!c.editing) w.update(1 / 60.f); } };
  auto at = [&](const std::string& key) { for (auto& b : c.buttons) if (b.key == key) return b; Controls::Button none; none.r = -1; return none; };
  auto tapCell = [&](const std::string& action) { frames(1); for (auto k : std::vector<Controls::Cell>(c.cells)) if (k.action == action) { c.down(w, 90, k.x + k.w / 2, k.y + k.h / 2, true, s, W, H); c.up(w, 90, k.x, k.y, s); frames(1); return true; } return false; };
  auto check = [&] {  // everything on the screen, nothing on top of something else
    for (auto& a : c.buttons) {
      CHECK(a.x - a.r >= 0 && a.x + a.r <= W && a.y - a.r >= 0 && a.y + a.r <= H);
      for (auto& b : c.buttons) if (&a != &b) CHECK(std::max(std::fabs(a.x - b.x), std::fabs(a.y - b.y)) > (a.r + b.r) * 0.72f);
    }
  };
  frames(2);
  for (const char* k : {"left", "right", "down", "space", "n"}) CHECK(at(k).r > 30 * s);
  CHECK(!c.hasStick && !c.gear);  // this game has its own menu for the settings
  check();
  // the car drives by itself; an arrow steers softly at first, also when the thumb lands beside it
  auto l = at("left"), r = at("right");
  c.down(w, 1, l.x, l.y - l.r * 1.25f, true, s, W, H);
  frames(3);
  float first = w.input.stick.x;
  frames(20);
  CHECK(first < 0 && first > -0.6f && w.input.stick.x == -1 && w.input.stick.y == 1);
  c.move(w, 1, r.x, r.y, s);  // slides over to the other arrow
  frames(20);
  CHECK(w.input.stick.x == 1);
  // a second thumb drifts and a third brakes at the same time
  auto d = at("space"), b = at("down");
  c.down(w, 2, d.x, d.y, true, s, W, H);
  c.down(w, 3, b.x, b.y, true, s, W, H);
  frames(1);
  CHECK(w.input.down.count("space") && w.input.stick.y == -1 && w.input.stick.x == 1);
  c.up(w, 3, b.x, b.y, s);
  w.frozen = true;  // paused with thumbs still down: nothing sticks
  frames(2);
  CHECK(c.buttons.empty() && !w.input.down.count("space") && w.input.stick.x == 0);
  w.frozen = false;
  frames(2);
  c.up(w, 1, r.x, r.y, s);
  c.up(w, 2, d.x, d.y, s);
  CHECK(!w.input.down.count("space"));
  w.input.tapped = false;
  // arranging: move, size, pedals, joystick, swap, reset
  c.open(w);
  frames(1);
  d = at("space");
  c.down(w, 4, d.x + 5, d.y, true, s, W, H);
  c.move(w, 4, d.x - 195, d.y - 100, s);
  frames(1);
  c.up(w, 4, d.x - 195, d.y - 100, s);
  frames(1);
  CHECK(std::fabs(at("space").x - (d.x - 200)) < 1 && std::fabs(at("space").y - (d.y - 100)) < 1 && told.count("touch.space.x") && told["touch.space.x"] < 0);
  CHECK(tapCell("size 1") && at("space").r > d.r * 1.05f);
  CHECK(tapCell("swap") && std::fabs(at("space").x - (W - d.x + 200)) < 1 && at("left").x > W / 2);
  CHECK(tapCell("reset") && std::fabs(at("space").x - d.x) < 1 && std::fabs(at("space").r - d.r) < 0.01f && told["touch.space.x"] == 0);
  CHECK(tapCell("gas 2") && at("up").r > 0);
  check();
  CHECK(tapCell("done") && !c.editing);
  frames(2);
  CHECK(w.input.stick.y == 0);  // with pedals it waits for the foot
  auto g = at("up");
  c.down(w, 5, g.x, g.y, true, s, W, H);
  frames(1);
  CHECK(w.input.stick.y == 1);
  c.up(w, 5, g.x, g.y, s);
  c.open(w);
  CHECK(tapCell("steer 2") && c.hasStick && at("left").r < 0);
  c.close(w);
  frames(1);
  c.down(w, 6, 220, 560, true, s, W, H);
  c.move(w, 6, 320, 560, s);
  frames(1);
  CHECK(c.stickFinger == 6 && w.input.stick.x > 0.6f);
  c.up(w, 6, 320, 560, s);
  // every kind of screen, with and without pedals: a small phone, a tall phone, a tablet
  w.saved.clear();
  for (Vec2 screen : {Vec2(1334, 750), Vec2(1864, 860), Vec2(780, 1688), Vec2(2048, 1536)}) for (float gas : {1.f, 2.f}) {
    w.saved["touch.gas"] = gas;
    c.layout(w, int(screen.x), int(screen.y), s, 1 / 60.f);
    CHECK(c.buttons.size() >= 5);
    for (auto& a : c.buttons) {
      CHECK(a.x - a.r >= 0 && a.x + a.r <= screen.x && a.y + a.r <= screen.y);
      for (auto& o : c.buttons) if (&a != &o) CHECK(std::max(std::fabs(a.x - o.x), std::fabs(a.y - o.y)) > (a.r + o.r) * 0.72f);
    }
  }
}
/// Drives an arcade car over an empty plain and notes how it answers the wheel.
struct Feel { float quick = 0, turned = 0, rate = 0, slip = 0, after = 0, angle = 0, speed = 0; };
static Feel feel(float speed, bool drift, float in = 1, float seconds = 1.2f) {
  Game g(R"([{"id":1,"name":"Floor","shape":"cube","pos":[0,-0.5,0],"scale":[1500,1,1500],"body":{"type":"static"}},
    {"id":2,"name":"Car","shape":"cube","pos":[0,0.8,600],"scale":[1.5,1.2,3.4],"car":{"style":"arcade","topSpeed":158,"accel":11.5}}])");
  World& w = g.w;
  Obj* o = w.find("Car");
  for (int i = 0; i < 900 && (i < 30 || o->ride->speed < speed); i++) { w.input.down.insert("w"); w.update(kStep + 1e-6f); }
  auto nose = [&] { Vec3 f = o->e.rot * Vec3(0, 0, -1); return degrees(std::atan2(f.x, -f.z)); };
  auto way = [&] { Vec3 v = w.physics().velocity(o->body); return degrees(std::atan2(v.x, -v.z)); };
  Feel r;
  float last = nose(), total = 0;
  auto tick = [&] { w.update(kStep + 1e-6f); float d = std::remainder(nose() - last, 360.f); last = nose(); total += d; r.rate = std::max(r.rate, std::fabs(d) / kStep); };
  w.input.down.insert("d");
  if (drift) w.input.down.insert("space");
  for (int i = 0; i < int(seconds / kStep); i++) {
    if (i == int(0.2f / kStep)) r.quick = total;
    if (in < 1 && i == int(0.25f / kStep)) { w.input.down.erase("d"); if (in < 0) w.input.down.insert("a"); }
    tick();
    r.slip = std::max(r.slip, std::fabs(std::remainder(nose() - way(), 360.f)));
  }
  r.turned = total;
  r.speed = o->ride->speed;
  float from = way(), at = total;
  w.input.down.clear();
  w.input.down.insert("w");
  for (int i = 0; i < int(0.7f / kStep); i++) tick();
  r.after = std::remainder(way() - from, 360.f);
  r.angle = total - at;
  return r;
}
static void testFeel() {  // slides must build up, turn no wilder than the wheel asks for, and end where the car is going
  for (float v : {11.f, 20.f, 32.f}) {
    Feel steer = feel(v, false), in = feel(v, true), straight = feel(v, true, 0), out = feel(v, true, -1);
    if (std::getenv("FEEL")) for (auto& [n, f] : {std::pair{"steer", steer}, {"drift in", in}, {"drift", straight}, {"drift out", out}})
      printf("%4.0f km/h %-9s 0.2 s %5.1f  1.2 s %6.1f  fastest %4.0f/s  slide %4.1f  let go: way %6.1f nose %6.1f  speed %.0f\n", v * 3.6f, n, f.quick, f.turned, f.rate, f.slip, f.after, f.angle, f.speed * 3.6f);
    CHECK(in.quick < 12 && in.rate < 170 && in.slip < 33 && in.slip > 18);
    CHECK(in.turned > steer.turned * 1.3f && straight.turned > out.turned + 12 && in.turned > straight.turned + 12);  // it can still be steered
    CHECK(std::fabs(in.after) < 24 && std::fabs(straight.after) < 14 && straight.angle < 0);
  }
}
/// A person at the wheel: the keys must move whatever car they chose.
static void testRushKeys() {
  Json project = Json::parse(readFile("games/rush.zino"));
  for (float kind : {0.f, 1.f}) {
    World w;
    w.loadProject(project);
    w.openScene("ghat");
    w.saved["car"] = kind;
    w.play();
    Obj* me = w.get(w.playerId);
    CHECK(me && me->ride);
    if (!me || !me->ride) return;
    float from = -1;
    for (int i = 0; i < 60 * 25; i++) {
      w.input.down.insert("w");
      w.update(kStep + 1e-6f);
      if (from < 0 && !me->ride->held) from = me->ride->s;
    }
    CHECK(me->e.shape == (kind > 0 ? "model:alto" : "model:maruti"));
    CHECK(me->ride->speed > 5);
  }
}
/// A drive that is recorded, turned into text and played again has to look the same.
static void testRecording() {
  Json project = Json::parse(readFile("games/rush.zino"));
  std::vector<Vec3> way;
  std::string text;
  for (int pass = 0; pass < 2; pass++) {
    World w;
    w.loadProject(project);
    w.openScene("fort");
    std::vector<uint32_t> others;
    for (auto& o : w.objects()) if (!o->e.scripts.empty() || (o->e.car && o->e.name != "Player")) others.push_back(o->e.id);
    for (uint32_t id : others) w.remove(id);
    w.play();
    Obj* me = w.get(w.playerId);
    CHECK(me && me->ride);
    if (!me || !me->ride) return;
    for (int i = 0; i < 30; i++) w.step();
    if (!pass) { me->ride->pilot = 1; w.tape(*me).on = true; }
    else { CHECK(w.tape(*me).play.read(text)); w.playTape(*me, 0, 1); }
    float worst = 0, slides = 0;
    for (int i = 0; i < 60 * 40; i++) {
      w.step();
      if (!pass) way.push_back(me->e.pos);
      else { if (i < 60 * 39) worst = std::max(worst, length(me->e.pos - way[size_t(i)])); slides += me->ride->drift != 0; }
    }
    if (!pass) text = w.tape(*me).rec.text();
    else {
      printf("  %zu letters for 40 s, at most %.2f m off, %.1f s of slides\n", text.size(), worst, slides / 60);
      CHECK(worst < 0.6f);
      CHECK(slides > 0 && text.size() < 12000);
      w.playTape(*me, 10, 0);  // seeking, and standing still there
      for (int i = 0; i < 60; i++) w.step();
      CHECK(length(me->e.pos - way[600]) < 1.2f);
    }
  }
  Recording bad;
  CHECK(!bad.read("hello") && !bad.read("z1:AAAA") && bad.seconds() == 0);
  // the online service: what a script asks reaches the host, and answers can be read by path
  World w;
  std::vector<Json> out;
  w.onEvent = [&](const Json& j) { out.push_back(j); };
  w.asking.set("day", 2);
  w.ask("begin");
  CHECK(out.size() == 1 && out[0]["do"].str() == "begin" && out[0]["day"].integer() == 2 && out[0]["type"].str() == "online");
  w.answer(Json::parse(R"({"rows":[{"name":"A"},{"name":"B","score":12}],"left":9})"));
  w.answer(Json::parse(R"({"left":8})"));
  CHECK(w.answered("rows.1.name").str() == "B" && w.answered("rows.1.score").num() == 12 && w.answered("left").num() == 8 && w.answered("rows.7.name").isNull() && w.answered("rows.x").isNull() && w.answered("").isNull());
}
/// The three-day challenge from the game's side: the race is recorded, sent, and can be watched again.
static void testChallenge() {
  Json project = Json::parse(readFile("games/rush.zino"));
  std::string run, laps;
  float time = 0;
  for (int pass = 0; pass < 2; pass++) {  // the second race has the first one as a ghost
    World w;
    std::vector<Json> asks;
    std::string errors;
    w.onEvent = [&](const Json& j) { if (j["type"].str() == "online") asks.push_back(j); else if (j["kind"].str() == "error" || j["type"].str() == "scriptError") errors += j["text"].str() + "\n"; };
    w.loadProject(project);
    w.openScene("neon");
    w.saved["mode"] = 3;
    w.saved["car"] = 1;
    w.play();
    w.update(kStep + 1e-6f);
    CHECK(asks.size() == 1 && asks[0]["do"].str() == "begin" && asks[0]["level"].str() == "neon" && asks[0]["car"].str() == "Maruti Alto");
    Json a = Json::object(), ghosts = Json::array(), g = Json::object();
    a.set("answer", "begin"); a.set("attempt", "abc-def"); a.set("problem", "");
    if (pass) { g.set("name", "Asha"); g.set("car", "Maruti 800"); g.set("color", "#ff0000"); g.set("run", run); ghosts.push(g); }
    a.set("ghosts", ghosts);
    for (int i = 0; i < 60; i++) w.update(kStep + 1e-6f);
    w.answer(a);
    asks.clear();
    Obj* me = w.get(w.playerId);
    if (!me || !me->ride) { CHECK(false); return; }
    float seen = 0;
    for (int i = 0; i < 60 * 260 && asks.empty(); i++) {
      if (!me->ride->held) me->ride->pilot = pass ? 0.8f : 1;
      w.update(kStep + 1e-6f);
      for (auto& o : w.objects()) if (o->e.name.rfind("Ghost", 0) == 0 && o->e.visible) seen++;
    }
    if (!errors.empty()) printf("%s", errors.c_str());
    CHECK(errors.empty());
    CHECK(!asks.empty());
    if (asks.empty()) return;
    const Json& f = asks[0];
    CHECK(f["do"].str() == "finish" && f["attempt"].str() == "abc-def" && f["gaveUp"].isNull());
    time = f["time"].num();
    Recording rec;
    CHECK(rec.read(f["run"].str()) && std::fabs(rec.seconds() - time) < 0.5f);
    CHECK(f["drift"].num() >= 0 && f["hits"].num() < 30 && f["off"].num() < time && time > 120 && time < 220);
    CHECK(pass ? seen > 60 * 60 : seen == 0);
    printf("  time %.2f, slides %.1f s, tricks %.0f, knocks %.0f, off %.1f s, laps %s, %zu letters\n", time, f["drift"].num(), f["tricks"].num(), f["hits"].num(), f["off"].num(), f["laps"].str().c_str(), f["run"].str().size());
    if (!pass) { run = f["run"].str(); laps = f["laps"].str(); if (const char* to = std::getenv("RUN_OUT")) { Json all = f; std::ofstream(to) << all.dump(); } }
  }
  // the admin watches the first race
  World w;
  std::string asked;
  w.onEvent = [&](const Json& j) { if (j["type"].str() == "online") asked += j["do"].str() + " "; };
  w.loadProject(project);
  w.openScene("menu");
  w.play();
  for (int i = 0; i < 30; i++) w.update(kStep + 1e-6f);
  Json watch = Json::object(), data = Json::object();
  watch.set("run", run); watch.set("level", "neon"); watch.set("name", "Asha"); watch.set("car", "Maruti Alto"); watch.set("laps", laps); watch.set("score", 12000);
  data.set("watch", watch);
  w.answer(data);
  for (int i = 0; i < 60 * 12; i++) w.update(kStep + 1e-6f);
  CHECK(w.sceneId() == "neon");
  Obj* me = w.get(w.playerId);
  CHECK(me && me->ride && me->tape && me->tape->playing && me->tape->at > 5 && me->ride->speed > 15);
  bool named = false;
  for (auto& d : w.drawing) named = named || d.text == "Asha";
  CHECK(named);
  w.input.pressed.insert("escape");
  for (int i = 0; i < 120; i++) w.update(kStep + 1e-6f);
  CHECK(asked.find("watched") != std::string::npos);
}
static void testRush() {  // a whole race of the racing game with the computer at the wheel, then back to the garage
  std::string text = readFile("games/rush.zino");
  CHECK(!text.empty());
  if (text.empty()) return;
  Json project = Json::parse(text);
  for (std::string track : {"ghat", "fort", "neon"}) {
    std::vector<std::string> errors;
    World w;
    float cash = 0, lap = 0;
    w.onEvent = [&](const Json& j) { if (j["type"].str() == "log" && j["kind"].str() != "info") errors.push_back(j["text"].str()); if (j["key"].str() == "cash") cash = float(j["value"].num()); if (j["key"].str() == "lap_" + track) lap = float(j["value"].num()); };
    w.loadProject(project);
    for (auto& [id, d] : w.scriptErrors) errors.push_back(id + ":" + std::to_string(d.line) + " " + d.message);
    w.openScene(track);
    w.play();
    Obj* me = w.get(w.playerId);
    CHECK(me && me->ride);
    if (!me || !me->ride) return;
    for (int i = 0; i < 60 * 230 && cash <= 0; i++) {
      if (!me->ride->held && me->ride->pilot <= 0) me->ride->pilot = 0.95f;
      w.update(kStep + 1e-6f);
    }
    if (std::getenv("LAPS") || cash <= 500 || lap <= 40 || lap >= 75) printf("  %s: cash %.0f, best lap %.1f, at %.0f m, side %.1f, %.0f km/h, time %.0f\n", track.c_str(), cash, lap, me->ride->s, me->ride->side, me->ride->speed * 3.6f, w.time);
    CHECK(cash > 500 && lap > 40 && lap < 75);
    int cars = 0;
    for (auto& o : w.objects()) if (o->ride) { cars++; CHECK(finite(o->e.pos) && o->ride->s >= 0); }
    CHECK(cars == 8);
    for (auto& e : errors) printf("  %s: %s\n", track.c_str(), e.c_str());
    CHECK(errors.empty());
  }
}

static void testSamples() {  // every sample game must load and run without errors
  for (std::string name : {"island", "racer", "playground", "obby", "rush"}) {
    std::string text = readFile("games/" + name + ".zino");
    if (text.empty()) continue;
    std::vector<std::string> errors;
    Audio audio;
    World w(&audio);
    w.onEvent = [&](const Json& j) { if (j["type"].str() == "log" && j["kind"].str() != "info") errors.push_back(j["text"].str()); };
    w.loadProject(Json::parse(text));
    for (auto& [id, d] : w.scriptErrors) errors.push_back(id + ":" + std::to_string(d.line) + " " + d.message);
    w.play();
    Rng r(5);
    const char* keys[] = {"w", "a", "s", "d", "space", "e", "f"};
    for (int i = 0; i < 60 * 25; i++) {
      if (i % 20 == 0) { w.input.down.clear(); w.input.down.insert("w"); std::string k = keys[r.next() % 7]; w.input.down.insert(k); w.input.pressed.insert(k); }
      w.update(kStep + 1e-6f);
    }
    for (auto& e : errors) printf("  %s: %s\n", name.c_str(), e.c_str());
    CHECK(errors.empty());
    CHECK(w.objects().size() > 5 && finite(w.camera.pos));
  }
}

/// Prints what tests/scripts/language.cpp prints, from the interpreter or from the natively compiled version.
static int language(const std::string& file) {
  Game g(R"([{"id":1,"name":"T","scripts":["s1"]}])", {readFile(file)});
  g.run(0.1f);
  for (auto& s : g.out) puts(s.c_str());
  for (auto& s : g.errors) puts(("ERROR " + s).c_str());
  for (auto& [id, d] : g.w.scriptErrors) printf("ERROR %d %s\n", d.line, d.message.c_str());
  return 0;
}

int main(int argc, char** argv) {
  Args a(argc, argv);
  if (a.has("--language")) return language(a.get("--language", ""));
  if (a.has("--emit-header") || a.has("--emit-native")) {  // used by the build to test the native script path
    script::Api api;
    World::buildApi(api);
    if (a.has("--emit-header")) { std::cout << api.header(); return 0; }
    Json p = Json::object(), list = Json::array(), sc = Json::object();
    sc.set("id", "s1");
    sc.set("name", "language");
    sc.set("code", readFile(a.get("--emit-native", "")));
    list.push(sc);
    p.set("scripts", list);
    std::vector<std::string> problems;
    std::cout << nativeSource(p, api, problems);
    for (auto& e : problems) std::cerr << e << "\n";
    return problems.empty() ? 0 : 1;
  }
  std::string only = a.get("--only", "");
  struct { const char* name; void (*fn)(); } tests[] = {{"math", testMath}, {"json", testJson}, {"shapes", testShapes}, {"messages", testMessages}, {"scripts", testScripts}, {"physics", testPhysics}, {"player", testPlayer}, {"car", testCar}, {"world", testWorld}, {"animation", testAnimation}, {"rays", testRays}, {"audio", testAudio}, {"samples", testSamples}, {"roads", testRoads}, {"rush", testRush}, {"feel", testFeel}, {"recording", testRecording}, {"challenge", testChallenge}, {"rush_keys", testRushKeys}, {"touch", testTouch}, {"screens", testScreens}};
  for (auto& t : tests) {
    if (!only.empty() && only != t.name) continue;
    current = t.name;
    int before = failed;
    t.fn();
    printf("%s %s\n", failed == before ? "ok    " : "FAILED", t.name);
    fflush(stdout);
  }
  printf("%d checks, %d failed\n", checks, failed);
  return failed ? 1 : 0;
}
