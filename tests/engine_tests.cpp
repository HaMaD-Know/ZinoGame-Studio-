// Headless engine tests: language, runtime, physics, audio. No window or GPU needed.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iostream>
#include "platform/args.h"
#include "runtime/app.h"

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
/// Several worlds in one program, connected by a line that is slow and loses messages.
struct Party {
  struct Seat { std::unique_ptr<Audio> audio; std::unique_ptr<World> w; std::vector<std::string> out, errors; bool there = true; };
  struct Mail { float at; int from, to; std::string data; };
  std::vector<std::unique_ptr<Seat>> seats;
  std::vector<Mail> mail;
  Json project;
  float now = 0, delay = 0.06f, loss = 0;
  Rng rng{9};
  size_t bytes = 0, messages = 0, biggest = 0;
  explicit Party(Json p) : project(std::move(p)) { add("Ann"); }
  static Json make(const std::string& objects, const std::vector<std::string>& scripts, const std::string& second = "") {
    Json p = Json::object(), sc = Json::array(), scenes = Json::array();
    for (size_t i = 0; i < scripts.size(); i++) { Json s = Json::object(); s.set("id", "s" + std::to_string(i + 1)); s.set("name", "Script" + std::to_string(i + 1)); s.set("code", scripts[i]); sc.push(s); }
    p.set("scripts", sc);
    for (auto& [id, list] : {std::pair<std::string, std::string>{"main", objects}, {"second", second}}) {
      if (list.empty()) continue;
      Json scene = Json::object();
      scene.set("id", id);
      scene.set("objects", Json::parse(list));
      scenes.push(scene);
    }
    p.set("scenes", scenes);
    return p;
  }
  Seat& add(const std::string& name) {
    bool host = seats.empty();
    seats.push_back(std::make_unique<Seat>());
    Seat& s = *seats.back();
    s.audio = std::make_unique<Audio>();
    s.w = std::make_unique<World>(s.audio.get());
    s.w->onEvent = [&s](const Json& j) { if (j["type"].str() == "log") (j["kind"].str() == "info" ? s.out : s.errors).push_back(j["text"].str()); };
    s.w->loadProject(project);
    for (auto& [id, d] : s.w->scriptErrors) s.errors.push_back(id + ":" + std::to_string(d.line) + " " + d.message);
    s.w->net.start(host ? Net::Host : Net::Client, name, 1100, 6, 20);
    if (host) s.w->play();
    return s;
  }
  World& operator[](size_t i) { return *seats[i]->w; }
  Obj* mine(size_t i) { return (*this)[i].get((*this)[i].playerId); }
  void run(float seconds, const std::function<void()>& each = {}) {
    for (int k = 0; k < int(seconds * 60 + 0.5f); k++) {
      now += kStep;
      for (size_t i = 0; i < mail.size();) {
        if (mail[i].at > now) { i++; continue; }
        Mail m = std::move(mail[i]);
        mail.erase(mail.begin() + long(i));
        if (seats[size_t(m.to)]->there) seats[size_t(m.to)]->w->net.receive(m.from ? m.from : 1, reinterpret_cast<const uint8_t*>(m.data.data()), m.data.size());
      }
      if (each) each();
      for (size_t i = 0; i < seats.size(); i++) {
        if (!seats[i]->there) continue;
        seats[i]->w->update(kStep + 1e-6f);
        for (auto& p : seats[i]->w->net.takePackets()) {
          bytes += p.data.size();
          messages++;
          biggest = std::max(biggest, p.data.size());
          for (size_t to = i ? 0 : 1; to < (i ? 1 : seats.size()); to++)
            if ((i || !p.to || p.to == int(to)) && rng.f() >= loss) mail.push_back({now + delay * rng.range(0.7f, 1.3f), int(i), int(to), p.data});
        }
      }
    }
  }
};
static void testTogether() {
  const std::string objects = scene(R"({"id":2,"name":"Hero","shape":"bot","pos":[0,0,0],"player":{},"scripts":["s1"]},
    {"id":3,"name":"Coin","shape":"sphere","pos":[0,1,-6],"scale":[2,2,2],"body":{"type":"static","sensor":true},"scripts":["s2"]},
    {"id":4,"name":"Crate","shape":"cube","pos":[6,0.5,0],"body":{"type":"dynamic","mass":20}},
    {"id":5,"name":"Boss","shape":"cube","pos":[-8,0.5,0],"body":{"type":"static"},"scripts":["s3"]},
    {"id":6,"name":"Lift","shape":"cube","pos":[-20,0.5,-20],"body":{"type":"kinematic"},"scripts":["s4"]})");
  const std::string hero = R"(int hp = 100;
void start() { setBar("Health", hp / 100.0); setLabel("Me", self().playerNumber()); }
void onKey(string key) {
  if (key == "e") { Object b = spawn("Crate", self().position() + vec3(0, 3, 0)); b.setColor("red"); }
  if (key == "t") self().setPosition(-10, 0, 10);
  if (key == "j") self().push(vec3(0, 9, 0));
  if (key == "h") { hp -= 25; setBar("Health", hp / 100.0); self().say("ouch"); }
  if (key == "c") cameraView("top");
  if (key == "x") self().tell("only you");
})";
  const std::string coin = R"(void onTrigger(Object other) {
  if (!other.isPlayer()) return;
  other.addPoints(5);
  addScore(1);
  playSound("coin");
  print(other.playerName(), "took it");
  self().destroy();
})";
  const std::string boss = R"(int seen = 0;
void onPlayerJoin(Object p) { seen++; print("join", p.playerName(), playerCount()); }
void onPlayerLeave(Object p) { print("leave", p.playerName(), playerCount()); }
void onClick() { self().setColor("blue"); self().setText("clicked"); setShared("clicks", shared("clicks") + 1); }
void onKey(string k) { if (k == "k") showMessage("K!"); if (k == "n") loadScene("second"); if (k == "v") player().win("Me!"); if (k == "w1") win("I won"); }
)";
  const std::string lift = "void update(float dt) { self().setPosition(-20, 2 + sin(time()) * 1.5, -20); }";
  std::string fixed = boss;
  fixed.replace(fixed.find(" if (k == \"v\") player().win(\"Me!\");"), 36, "");
  for (float loss : {0.f, 0.25f}) {
    Party g(Party::make(objects, {hero, coin, fixed, lift}, scene(R"({"id":9,"name":"Hero2","shape":"bot","pos":[3,0,3],"player":{}})")));
    g.loss = loss;
    g.run(1);
    CHECK(g.seats[0]->errors.empty());
    for (auto& e : g.seats[0]->errors) printf("  %s\n", e.c_str());
    g.add("Ben");
    g.run(loss > 0 ? 4 : 1.5f);
    CHECK(g[0].net.players.size() == 2 && g[1].net.players.size() == 2 && g[1].net.num == 2);
    CHECK(g.mine(1) && g.mine(1)->character >= 0 && g[1].playing);
    if (!g.mine(1)) return;
    CHECK(length(g.mine(1)->e.pos - g.mine(0)->e.pos) > 1);
    CHECK(g[0].hud.labels.size() == 1 && g[0].hud.labels[0].second == "1");
    CHECK(g[1].hud.labels.size() == 1 && g[1].hud.labels[0].second == "2");
    CHECK(length(g.mine(1)->e.mat.color - g.mine(0)->e.mat.color) > 0.1f);
    CHECK(std::count_if(g.seats[0]->out.begin(), g.seats[0]->out.end(), [](auto& s) { return s.rfind("join", 0) == 0; }) == 2);
    // the guest walks at once, and everybody sees it
    Vec3 from = g.mine(1)->e.pos;
    g[1].rig.yaw = 0;
    g[1].input.down = {"w"};
    g.run(0.3f);
    CHECK(from.z - g.mine(1)->e.pos.z > 0.5f);
    g.run(0.7f);
    g[1].input.down.clear();
    g.run(1);
    Obj *there = g[0].get(g[1].playerId), *here = g[1].get(g[0].playerId);
    CHECK(there && here);
    if (!there || !here) return;
    NEAR(length(there->e.pos - g.mine(1)->e.pos), 0, 0.08f);
    NEAR(length(here->e.pos - g.mine(0)->e.pos), 0, 0.08f);
    // and it takes the coin, for its own player
    bool took = false;
    g.run(6, [&] {
      Vec3 d = Vec3(0, 0, -6) - g.mine(1)->e.pos;
      g[1].rig.yaw = degrees(std::atan2(-d.x, -d.z));
      took |= !g[0].get(3);
      g[1].input.down.clear();
      if (!took) g[1].input.down.insert("w");
    });
    CHECK(took && !g[1].get(3));
    CHECK(g[0].net.number(2)->points == 5 && g[1].net.number(2)->points == 5 && g[1].net.number(1)->points == 0);
    CHECK(g[0].score == 1 && g[1].score == 1 && g[1].hud.showScore);
    CHECK(std::count(g.seats[0]->out.begin(), g.seats[0]->out.end(), "Ben took it") == 1);
    // keys of a guest reach its own character's script, and scripts make things everywhere
    auto press = [&](size_t who, const char* k) { g[who].input.pressed.insert(k); g.run(loss > 0 ? 2.5f : 0.6f); };
    size_t before = g[0].objects().size();
    press(1, "e");
    CHECK(g[0].objects().size() == before + 1 && g[1].objects().size() == before + 1);
    Obj *box = g[0].objects().back().get(), *copy = g[1].get(box->e.id);
    CHECK(copy && copy->e.shape == "cube" && length(copy->e.mat.color - box->e.mat.color) < 0.01f && copy->src == 4);
    g.run(2);
    CHECK(copy && length(copy->e.pos - box->e.pos) < 0.05f);
    press(1, "h");
    CHECK(g[1].hud.bars["Health"].first < 0.8f && g[0].hud.bars["Health"].first > 0.9f);
    CHECK(g[1].get(g[1].playerId)->say == "ouch" && g[0].get(g[1].playerId)->say == "ouch");
    press(1, "x");
    CHECK(g[1].hud.message == "only you" && g[0].hud.message.empty());
    press(1, "k");
    CHECK(g[1].hud.message == "K!" && g[0].hud.message == "K!");
    press(1, "c");
    CHECK(g[1].rig.view == "top" && g[0].rig.view.empty());
    press(1, "t");
    g.run(0.5f);
    NEAR(length(g.mine(1)->e.pos - Vec3(-10, 0, 10)), 0, 0.3f);
    NEAR(length(there->e.pos - Vec3(-10, 0, 10)), 0, 0.3f);
    float high = 0;
    g[1].input.pressed.insert("j");
    g.run(1.2f, [&] { high = std::max(high, g.mine(1)->e.pos.y); });
    CHECK(high > 1);
    // a tap is looked up on the guest's own screen
    g[1].input.pointer = {{-8, 5, 0}, {0, -1, 0}};
    g[1].input.tapped = true;
    g.run(loss > 0 ? 2.5f : 0.6f);
    NEAR(g[0].shared["clicks"], 1, 0);
    CHECK(g[1].get(5)->e.text && g[1].get(5)->e.text->text == "clicked" && g[1].get(5)->e.mat.color.z > 0.5f);
    // moving things look smooth: never a jump, never far from the host's
    float worst = 0, last = g[1].get(6)->e.pos.y;
    g.run(3, [&] { float y = g[1].get(6)->e.pos.y; worst = std::max(worst, std::fabs(y - last)); last = y; });
    CHECK(worst < (loss > 0 ? 0.2f : 0.05f));
    NEAR(last, g[0].get(6)->e.pos.y, 0.45f);
    // a guest pushes a crate that the host simulates
    g[1].input.pressed.insert("t");
    Vec3 crate = g[0].get(4)->e.pos;
    g.run(9, [&] {
      Vec3 t = g[1].get(4)->e.pos, d = t - g.mine(1)->e.pos;
      g[1].rig.view = "third";
      g[1].rig.yaw = degrees(std::atan2(-d.x, -d.z));
      g[1].input.down = {"w"};
    });
    g[1].input.down.clear();
    CHECK(length(g[0].get(4)->e.pos - crate) > 1);
    g.run(2.5f);
    NEAR(length(g[0].get(4)->e.pos - g[1].get(4)->e.pos), 0, 0.06f);
    // somebody who comes later sees all of it
    g.add("Cy");
    g.run(loss > 0 ? 5 : 1.5f);
    CHECK(g[2].net.num == 3 && g[2].net.players.size() == 3 && g[1].net.players.size() == 3);
    CHECK(!g[2].get(3) && g[2].get(box->e.id) && g[2].get(5)->e.text && g[2].objects().size() == g[0].objects().size());
    CHECK(length(g[2].get(4)->e.pos - g[0].get(4)->e.pos) < 0.06f && g[2].score == 1);
    CHECK(g[2].net.number(2) && g[2].net.number(2)->name == "Ben" && g[2].net.number(2)->points == 5);
    // the end, with a text for the winner and one for the others
    press(2, "w1");
    CHECK(g[0].ended && g[1].ended && g[2].ended);
    CHECK(!g[2].hud.title.empty());
    g[1].restart();
    g.run(loss > 0 ? 5 : 1.5f);
    CHECK(!g[0].ended && !g[1].ended && !g[2].ended && g[1].get(3) && g[2].get(3) && g[1].score == 0);
    CHECK(g.mine(1) && g.mine(2) && g[1].playerId != g[2].playerId && g[1].objects().size() == g[0].objects().size());
    press(1, "n");
    g.run(loss > 0 ? 4 : 1);
    CHECK(g[0].sceneId() == "second" && g[1].sceneId() == "second" && g[2].sceneId() == "second" && g[1].objects().size() == 4 && g.mine(2) && g.mine(2)->character >= 0);
    // leaving
    g.seats[2]->there = false;
    g.run(loss > 0 ? 16 : 13);
    CHECK(g[0].net.players.size() == 2 && g[1].net.players.size() == 2 && g[1].objects().size() == 3);
    g.seats[1]->there = false;
    g[0].net.left(1);
    g.run(0.5f);
    CHECK(g[0].net.players.size() == 1 && g[0].objects().size() == 2);
    CHECK(g.biggest <= 1100);
    for (auto& s : g.seats) { CHECK(s->errors.empty()); for (auto& e : s->errors) printf("  %s\n", e.c_str()); }
  }
  // cars, and a full game
  {
    Party g(Party::make(scene(R"({"id":2,"name":"Car","shape":"car","pos":[0,1,0],"car":{}})"), {}));
    g.add("Ben");
    g.run(1.5f);
    CHECK(g.mine(1) && g.mine(1)->vehicle >= 0 && g[1].get(g[0].playerId)->vehicle < 0);
    if (!g.mine(1)) return;
    Vec3 from = g.mine(1)->e.pos;
    g[1].input.down = {"w"};
    g.run(2);
    g[1].input.down = {"space"};
    g.run(3);
    Obj* there = g[0].get(g[1].playerId);
    CHECK(length(g.mine(1)->e.pos - from) > 5);
    NEAR(length(there->e.pos - g.mine(1)->e.pos), 0, 0.3f);
    g[0].net.start(Net::Host, "Ann", 1100, 6, 20, 2);
    g[0].play();
    g[1].net.start(Net::Client, "Ben");
    g.run(1);
    g.add("Cy");
    std::string why;
    g[2].onEvent = [&](const Json& j) { if (j["what"].str() == "refused") why = j["text"].str(); };
    g.run(1.5f);
    CHECK(g[1].net.num == 2 && why == "This game is full." && !g[2].net.on());
  }
  // broken messages must not do any harm
  {
    Party g(Party::make(objects, {hero, coin, fixed, lift}));
    g.add("Ben");
    g.run(1.5f);
    Rng r(77);
    std::vector<std::string> seen;
    for (int i = 0; i < 4000; i++) {
      std::string m;
      if (i % 2 && !g.mail.empty()) { m = g.mail[r.next() % g.mail.size()].data; for (int k = 0; k < 3 && !m.empty(); k++) m[r.next() % m.size()] = char(r.next()); if (r.f() < 0.3f) m.resize(r.next() % (m.size() + 1)); }
      else { m.push_back(char(1 + r.next() % 6)); for (uint32_t k = r.next() % 60; k; k--) m.push_back(char(r.next())); }
      g[i % 4 < 2 ? 0 : 1].net.receive(1, reinterpret_cast<const uint8_t*>(m.data()), m.size());
      if (i % 50 == 0) g.run(0.05f);
    }
    g.run(0.5f);
    for (size_t i = 0; i < 2; i++) for (auto& o : g[i].objects()) CHECK(finite(o->e.pos) && finite(o->e.scale));
  }
  // the sample games with three people who press everything
  for (auto& name : {"coin-island", "dune-racer", "crash-lab", "neon-climb"}) {
    std::string text = readFile("games/" + std::string(name) + ".zino");
    Party g(Json::parse(text));
    g.loss = 0.05f;
    g.add("Ben");
    g.add("Cy");
    Rng r(5);
    const char* keys[] = {"w", "a", "s", "d", "space", "e", "f"};
    size_t old = g.bytes;
    g.run(14, [&, i = 0]() mutable {
      if (i++ % 20) return;
      for (size_t k = 0; k < 3; k++) { auto& in = g[k].input; in.down = {"w"}; std::string key = keys[r.next() % 7]; in.down.insert(key); in.pressed.insert(key); }
    });
    CHECK(g[1].net.players.size() == 3 && g[2].net.players.size() == 3 && g[1].playing);
    CHECK(g[1].objects().size() + 3 > g[0].objects().size() && g[0].objects().size() + 3 > g[1].objects().size());
    printf("  %s: %.0f KB/s for three players\n", name, double(g.bytes - old) / 14 / 1024);
    for (auto& s : g.seats) { CHECK(s->errors.empty()); for (auto& e : s->errors) printf("  %s: %s\n", name, e.c_str()); }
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
static void testSamples() {  // every sample game must load and run without errors
  for (std::string name : {"island", "racer", "playground", "obby"}) {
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
  struct { const char* name; void (*fn)(); } tests[] = {{"math", testMath}, {"json", testJson}, {"shapes", testShapes}, {"messages", testMessages}, {"scripts", testScripts}, {"physics", testPhysics}, {"player", testPlayer}, {"car", testCar}, {"world", testWorld}, {"animation", testAnimation}, {"together", testTogether}, {"audio", testAudio}, {"samples", testSamples}};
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
