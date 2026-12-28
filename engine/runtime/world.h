// Zino Engine - the running game: objects, physics, players, scripts, particles and game state.
// Has no graphics dependency at run time, so the whole simulation can be unit tested.
#pragma once
#include <functional>
#include <set>
#include <unordered_map>
#include "audio/audio.h"
#include "runtime/recording.h"
#include "runtime/runner.h"
#include "runtime/screens.h"
#include "scene/scene.h"

namespace zino {

struct Trs { Vec3 p, s{1, 1, 1}; Quat r; Mat4 mat() const { return Mat4::trs(p, r, s); } };

/// What an animation clip currently does to an object, its parts and its limbs.
struct Acting {
  std::shared_ptr<const std::vector<Clip>> keep;
  const Clip* clip = nullptr;
  float t = 0, speed = 1, fade = 1;  // fade: 0..1 from the pose before
  bool on = false;
  /// Offsets from the object's own place, size and direction. The `0` values are where the fade started.
  struct Part { uint32_t id = 0; bool visual = false, hit = false; Vec3 p, r, s{1, 1, 1}, p0, r0, s0{1, 1, 1}; };
  struct Bone { std::string name; bool hit = false; Vec3 p, r, p0, r0; float w = 0, w0 = 0; };
  std::vector<uint32_t> ids;         // the object each track moves
  std::vector<Part> parts;
  std::vector<Bone> bones;
  const Bone* bone(const std::string& n) const { for (auto& b : bones) if (b.name == n) return &b; return nullptr; }
};

/// An arcade car: what it is doing and how it feels right now (arcade.cpp).
struct Ride {
  Vec3 size, wheelAt[4];            // body size and wheel centres, from the object's middle
  float radius = 0.3f;
  // what the driver wants
  float gas = 0, steerIn = 0;
  bool hand = false, nitroKey = false, held = false;  // hand: the drift button; held: waits at the start line
  float limit = 1;                  // top speed factor, so that rivals can be faster or slower
  float pilot = 0, lane = 0, dodge = 0;  // pilot: above 0 the car drives itself, 1 = very well; lane: its favourite place, -1..1
  // motion
  bool grounded = false, offRoad = false, handWas = false, nitroOn = false;
  Vec3 normal{0, 1, 0};
  float speed = 0, air = 0, steer = 0, yaw = 0;
  int drift = 0, level = 0;         // drift: -1 left, 1 right; level: how charged the drift boost is
  float charge = 0, boost = 0, boostPower = 0, nitro = 0.4f, draft = 0, slide = 0, settle = 0;  // slide: how far the drift has built up; settle: how much of it is left after letting go
  float s = -1, side = 0, wall = 0, lost = 0, stuck = 0, safe = 0, jam = 0, crawl = 0;  // place along the road
  // engine
  float rpm = 900, shift = 0;
  int gear = 1, crashes = 0;        // crashes: hard knocks so far
  bool braking = false;
  // looks
  float travel[4]{}, spin[4]{}, roll = 0, pitch = 0, bob = 0, bobV = 0;
  Vec3 track[2], trackSide[2];      // last tyre marks
  bool marking[2]{};
  float smoke = 0;
  int motor[2]{}, squeal = 0, wind = 0, jet = 0;  // sounds
};

struct Obj {
  Entity e;
  // --- physics
  int body = -1, character = -1, vehicle = -1;
  std::vector<int> extraBodies;     // scatter colliders
  bool bodyDynamic = false, bodyStatic = false;
  Trs sync;                         // world transform the body was last matched to
  Trs prev;                         // local transform before the last step, for smooth rendering
  Mat4 lastDraw;                    // last rendered matrix (motion vectors)
  bool drawn = false;
  // --- character motion
  Vec3 vel, spawn;
  Quat spawnRot;
  float facing = 0, vy = 0, air = 0, jumpWanted = 0, stride = 0, land = 0, gait = 0, stepAcc = 0;
  int jumpsLeft = 0;
  bool grounded = false, swimming = false;
  // --- car
  float wheelSpin[4]{}, steer = 0, gas = 0;
  bool scriptDriven = false;
  std::unique_ptr<Ride> ride;
  std::unique_ptr<Tape> tape;       // recorded, or playing a recording
  std::shared_ptr<Road> road;
  // --- glide
  bool gliding = false;
  Vec3 from, to;
  float glideT = 0, glideLen = 0;
  // --- looks
  std::string say, emote;
  float sayUntil = 0, emoteT = 0, animTime = 0, blink = 0;
  Acting act;
  std::shared_ptr<Terrain> terrain;
  struct Scattered { std::shared_ptr<MeshAsset> mesh[2]; Material mat[2]; std::vector<Mat4> at; };
  std::vector<Scattered> scattered;
  // --- particles, sound, scripts
  float emit = 0;
  int soundId = 0;
  std::vector<std::unique_ptr<ScriptRunner>> scripts;
  std::map<std::string, float> values;
  std::set<uint32_t> touching;
  bool started = false, dead = false;
  uint32_t stamp = 0;               // cache for world matrices
  Mat4 worldCache;
};

struct Particle { Vec3 pos, vel; float life, age, size, grow, rot, spin, shape, lit, seed, gravity, drag, stretch; Vec4 c0, c1; };

struct Input {
  std::set<std::string> down, pressed;   // normalised names: "a", "space", "left", "enter"...
  Vec2 stick;                            // virtual joystick, -1..1
  Vec2 look;                             // camera drag since the last frame, in degrees
  float zoom = 0;
  bool pointerDown = false;
  Ray pointer;                           // through the cursor / last touch
  bool tapped = false;
  bool touch = false;                    // played with fingers
  Vec2 at{-1, -1};                       // cursor or last touch, in drawing units (see Draw)
  bool key(const std::string& k) const { return down.count(k) || pressed.count(k); }
};

struct Hud {
  bool showScore = false, won = false;
  std::string message, title, subtitle;  // title: big end screen
  float messageUntil = 0;
  std::vector<std::pair<std::string, std::string>> labels;
  struct Button { std::string label, key; };
  std::vector<Button> buttons;
  bool touchSettings = true, openTouch = false;  // the small button for arranging touch controls; openTouch: show them now
  std::map<std::string, std::pair<float, Vec3>> bars;
};

/// Something a script draws over the picture. The screen is always 720 units high; (0, 0) is the top left corner.
struct Draw {
  enum Kind : uint8_t { Text, Box, Ring, Line } kind = Box;
  float x = 0, y = 0, w = 0, h = 0, size = 0, from = 0, to = 0;  // text: size and alignment (w); ring: radius (w), thickness (h), turns; line: end (w, h)
  Vec4 a{1, 1, 1, 1}, b{1, 1, 1, 1};                             // colours as on screen; boxes blend from a to b
  bool down = false;                                             // blends from top to bottom
  float slant = 0, shadow = 0, bold = 0.4f;
  std::string text;
};
/// Reads a colour name or "#rrggbb", "#rrggbbaa" for drawing.
bool parseInk(const std::string& s, Vec4& out);

class World {
 public:
  explicit World(Audio* audio = nullptr);
  ~World();
  bool firstPerson() const;  ///< the camera looks through the player's eyes

  // ---- project
  void loadProject(const Json& project);         ///< compiles scripts; keeps assets that aren't inlined
  bool openScene(const std::string& idOrName);   ///< rebuilds all objects for editing
  void play();
  void stop() { playing = false; }
  void restart();
  void update(float dt);                         ///< advances the game (only while playing)
  void step();                                   ///< one fixed step, 1/60 s
  const Json& project() const { return project_; }
  std::string sceneId() const { return scene_; }

  // ---- objects
  Obj* get(uint32_t id) const { auto it = byId_.find(id); return it == byId_.end() || it->second->dead ? nullptr : it->second; }
  Obj* find(const std::string& name) const;
  Obj* add(Entity e);                            ///< gives it an id if it has none
  void applyJson(const Json& object);            ///< creates or replaces one object while editing
  void remove(uint32_t id);                      ///< with its children, at the end of the step
  Obj* clone(Obj& o, const Vec3* at = nullptr);
  Obj* spawn(const std::string& name, Vec3 at);
  void refresh(Obj& o);                          ///< rebuild body and generated content after a change
  void setVisible(Obj& o, bool v);
  const std::vector<std::unique_ptr<Obj>>& objects() const { return objs_; }
  std::vector<Obj*> children(uint32_t id) const;

  // ---- transforms
  Mat4 world(const Obj& o) const;
  Trs worldTrs(const Obj& o) const { Trs t; decompose(world(o), t.p, t.r, t.s); return t; }
  void setWorld(Obj& o, Vec3 p, Quat r);
  void setWorldPos(Obj& o, Vec3 p);
  Mat4 renderMatrix(Obj& o);                     ///< interpolated between fixed steps
  uint32_t frame = 1;                            ///< bump to invalidate the render-matrix cache
  float alpha = 1;

  // ---- animation clips (animation.cpp)
  void animate(Obj& o, const std::string& name);       ///< a clip of the object, or a figure's or model's own animation; "" stops
  float animationLength(const Obj& o, const std::string& name) const;
  void preview(uint32_t id, const Json* clip, float t);///< shows one moment of a clip while editing; id 0 ends it
  void holdPreview();                                  ///< puts everything back for a moment, until showPreview
  void showPreview();
  /// While previewing: how far a changed object is from its place in the scene.
  bool previewOffset(const Obj& o, Trs& rel, Vec3& rot) const;

  // ---- physics helpers
  Physics& physics() { return *phys_; }
  void jump(Obj& o, float height);
  void explode(Vec3 at, float radius, float power);
  float groundHeight(float x, float z) const;    ///< terrain height; 0 without terrain
  float waterLevel(Vec3 p) const;                ///< -1e9 when not above/in water
  /// Precise pick against what is drawn. Returns the object id or 0.
  uint32_t pick(const Ray& r, float* dist = nullptr, Vec3* normal = nullptr, const std::function<bool(const Obj&)>& skip = {});
  AABB bounds(const Obj& o) const;               ///< world space
  AABB localBounds(const Obj& o) const;
  Vec3 rayPoint, rayNormal;                      ///< last scripted raycast

  // ---- scripts
  void broadcast(const std::string& message);
  void send(Obj& o, const std::string& message);
  void fire(Obj& o, const std::string& event, std::vector<script::Value> args = {}, bool skipIfBusy = false);
  std::vector<std::pair<std::string, script::Diagnostic>> scriptErrors;  ///< script id -> problems
  const script::Api& api() const { return api_; }
  static void buildApi(script::Api& api);  ///< api.cpp

  // ---- particles
  void burst(const std::string& preset, Vec3 at, float amount = 1, std::optional<Vec3> color = {}, float size = 1);
  void updateParticles(float dt);
  std::vector<Particle> particles;
  static const std::vector<std::string>& particleNames();

  // ---- camera
  void updateCamera(float dt);
  Camera camera;
  struct Rig {
    uint32_t target = 0;
    std::string view;         // empty = from the target
    float yaw = 0, pitch = -14, distance = 0, height = 0, fov = 0, zoom = 1, shake = 0, shakeTime = 0;
    bool fixed = false, cut = true;
    float slip = 0, back = 0;  // arcade cars: swing in drifts, looking back
    float rush = 0;            // how fast it feels, 0..1: blurs the edges of the picture
    Vec3 pos, focus;
    Vec3 fixedPos, fixedAt;
    float idle = 0;
  } rig;

  // ---- game state
  Assets assets;
  Audio* audio;
  Environment env, sceneEnv;
  Input input;
  Hud hud;
  Rng rng{12345};
  bool playing = false, paused = false, ended = false;
  float time = 0, timeScale = 1;
  double clock = 0;                               ///< wall clock for animation, also while editing
  int score = 0;
  Vec3 gravity{0, -20, 0};
  std::map<std::string, float> shared, saved;
  uint32_t playerId = 0;
  std::string nextScene;                          ///< set by loadScene/restart; handled between steps
  std::function<void(const Json&)> onEvent;       ///< messages for the host (log, script errors, saves)
  void log(const std::string& kind, const std::string& text, const std::string& script = "", int line = 0);
  struct Impact { Vec3 at; float strength; };

  // ---- drawing over the picture; made anew in every step
  std::vector<Draw> drawing;
  struct Pen { float opacity = 1, slant = 0, shadow = 0, bold = 0.4f; } pen;
  Vec2 screen{1280, 720};                         ///< pixels
  float wide() const { return 720 * screen.x / std::max(1.f, screen.y); }
  std::function<float(const std::string&, float)> measure;
  Vec3 onScreen(Vec3 p) const;                    ///< drawing units; z = distance, below 0 behind the camera
  Vec4 mapBox;                                    ///< where drawRoad put the road: x, y, scale, unused
  Vec3 mapMid;
  bool frozen = false;                            ///< scripts run, everything else waits: for menus

  // ---- menus and displays from the Studio's UI tab
  Screens ui;
  float menuTime() const { return float(clock - opened); }  ///< runs on while the game stands still
  double opened = 0;
  bool fresh = true;                              ///< the game was just opened: its first screens are due
  bool controlsOpen = false;                      ///< the player arranges the touch controls
  void toStart();                                 ///< back to the very beginning, as if just opened
  void keep(const std::string& name, float v);    ///< remembers a number after the game closes
  void applyVolume();
  float speedOf(const Obj& o) const;              ///< metres per second

  // ---- the game's online service. The host sends what scripts ask, and its answers land here
  Json online = Json::object(), asking = Json::object();
  void ask(const std::string& what);              ///< sends `asking`
  void answer(const Json& fields);                ///< takes over the fields and tells every object "online"
  const Json& answered(const std::string& path) const;  ///< "rows.2.name"
  struct Typing { bool on = false; std::string title, text; int most = 16; } typing;
  bool drawTyping = false;                        ///< the host has no text field, so scripts show what is typed
  void typed(const std::string& text, bool done);

  // ---- recordings
  Tape& tape(Obj& o) { if (!o.tape) o.tape = std::make_unique<Tape>(); return *o.tape; }
  void playTape(Obj& o, float from, float speed);

  // ---- roads and arcade cars
  Road* road() const { for (auto& o : objs_) if (o->road && !o->dead) return o->road.get(); return nullptr; }
  void layRoads();                                ///< builds changed roads and lets the ground meet them
  void putOnRoad(Obj& o, const RoadSpot& at);
  void boostRide(Obj& o, float power, float seconds);
  void rescue(Obj& o);                            ///< back on the road, facing the right way
  struct Mark { Vec3 a, b, c, d; float dark, at; };
  std::vector<Mark> marks;                        ///< tyre marks, a ring buffer
  size_t markAt = 0;
  uint32_t markVersion = 0;

 private:
  friend struct ApiImpl;
  void build(Obj& o);
  void removeBodies(Obj& o);
  void makeBody(Obj& o);
  void makeScatter(Obj& o);
  void attachScripts(Obj& o);
  void stepPlayer(Obj& o, float h);
  void stepCar(Obj& o, float h);
  void makeRide(Obj& o);
  void stepRide(Obj& o, float h);
  void stepTape(Obj& o, float h);
  void steerRide(Obj& o, float h);
  void rideSound(Obj& o, float h);
  bool rideCamera(Obj& o, float dt);
  void mark(Obj& o, int wheel, Vec3 at, Vec3 side, float dark);
  void quiet(Obj& o);
  void syncBodies(float h);
  void readBodies();
  void contacts();
  void emitParticles(Obj& o, float dt);
  void stepClip(Obj& o, float h);
  void startClip(Obj& o, const Clip* c, float fade);
  void pose(Obj& o, float t);
  void sweep();
  bool insertCopy(const std::vector<Entity>& from, uint32_t src, uint32_t parent, const Vec3* at, Obj** out);

  Json project_;
  std::string scene_;
  std::vector<std::unique_ptr<Obj>> objs_;
  std::unordered_map<uint32_t, Obj*> byId_;
  std::vector<Entity> originals_;
  uint32_t nextId_ = 1;
  std::unique_ptr<Physics> phys_;
  float acc_ = 0;
  script::Api api_;
  std::unique_ptr<script::Vm> vm_;
  std::unordered_map<std::string, std::shared_ptr<script::Program>> programs_;
  std::unordered_map<std::string, std::string> scriptNames_;
  std::string printBuf_;
  std::map<std::pair<uint32_t, uint32_t>, float> lastHit_;
  struct Rest { Vec3 p, s; Quat r; Material mat; float light = 0; Vec3 lightColor, textColor; };
  struct { uint32_t id = 0; std::shared_ptr<std::vector<Clip>> clip; float t = 0; std::map<uint32_t, Rest> rest; } preview_;
};
constexpr float kStep = 1.f / 60;
/// Approximate size of the built-in figures at scale 1.
constexpr float kBotHeight = 1.8f;
constexpr Vec3 kCarHalf{0.95f, 0.36f, 2.05f};
}  // namespace zino
