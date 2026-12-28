// Zino Engine - the running game: objects, physics, players, scripts, particles and game state.
// Has no graphics dependency at run time, so the whole simulation can be unit tested.
#pragma once
#include <functional>
#include <set>
#include <unordered_map>
#include "audio/audio.h"
#include "runtime/net.h"
#include "runtime/runner.h"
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
  Vec3 vel, spawn, shownAt;
  Quat spawnRot;
  float facing = 0, vy = 0, air = 0, jumpWanted = 0, stride = 0, land = 0, gait = 0, stepAcc = 0;
  int jumpsLeft = 0;
  bool grounded = false, swimming = false;
  // --- car
  float wheelSpin[4]{}, steer = 0, gas = 0;
  bool scriptDriven = false;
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
  uint32_t src = 0;                 // the object of the scene this one is (a copy of); 0 = made by a script
  int plays = 0;                    // counts animations, so that other computers notice each start
  uint32_t stamp = 0;               // cache for world matrices
  Mat4 worldCache;
};

struct Particle { Vec3 pos, vel; float life, age, size, grow, rot, spin, shape, lit, seed, gravity, drag, stretch; Vec4 c0, c1; };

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
  void respawn(Obj& o);                          ///< back to where it started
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
  Rig rig;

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
  uint32_t playerId = 0;                          ///< the player of this computer
  std::string music;

  // ---- playing together (net.cpp)
  Net net{*this};
  /// The player a script means by "player": its own one, or else the nearest
  Obj* playerFor(uint32_t self) const;
  bool isPlayer(const Obj& o) const { return o.e.id == playerId || net.character(o.e.id); }
  /// Every screen a script's texts and camera changes go to: its own player's, or everybody's
  void screens(uint32_t self, const std::function<void(Hud&, Rig&)>& f);
  /// Whose keys, finger and camera a script asks about
  bool anyInput(uint32_t self, const std::function<bool(const Input&)>& f) const;
  const Net::Player* watcher(uint32_t self) const;  ///< null: this computer
  void sound(uint32_t self, const std::string& name, float volume, float pitch);
  void soundAt(const std::string& name, Vec3 at, float range, float volume, float pitch = 1);
  void effect(const std::string& preset, Vec3 at, float amount);  ///< burst() on every screen
  void explosion(Vec3 at, float radius);                          ///< only what one sees and hears
  std::string nextScene;                          ///< set by loadScene/restart; handled between steps
  std::function<void(const Json&)> onEvent;       ///< messages for the host (log, script errors, saves)
  void log(const std::string& kind, const std::string& text, const std::string& script = "", int line = 0);
  struct Impact { Vec3 at; float strength; };

 private:
  friend struct ApiImpl;
  friend class Net;
  void build(Obj& o);
  void removeBodies(Obj& o);
  void makeBody(Obj& o);
  void makeScatter(Obj& o);
  void attachScripts(Obj& o);
  void stepPlayer(Obj& o, float h);
  void stepCar(Obj& o, float h);
  void gait(Obj& o, Vec3 speed, float h);         ///< steps, their sound and landing, from how fast it really moves
  void stepShown(float h);                        ///< one step on a computer that only shows what the host does
  void stepWater(float h);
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
  uint32_t playerSource_ = 0;                     // the player object of the scene
  Vec3 playerStart_;
  std::vector<uint32_t> joined_;                  // players the scripts have not been told about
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
