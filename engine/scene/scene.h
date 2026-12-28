// Zino Engine - scene data: objects with optional components, read from the project's JSON.
#pragma once
#include <optional>
#include "physics/physics.h"
#include "render/renderer.h"
#include "scene/assets.h"
#include "scene/clip.h"
#include "scene/road.h"

namespace zino {

struct BodyCfg {
  std::string type = "static", shape = "auto";  // static, dynamic, kinematic
  float mass = 0, friction = 0.6f, bounce = 0.1f, gravity = 1, drag = 0.05f;
  bool sensor = false, lockRotation = false, flat = false, fast = false;
};
struct LightCfg { std::string type = "point"; Vec3 color{1, 1, 1}; float intensity = 20, range = 10, inner = 20, outer = 35; bool shadow = true; };
struct PlayerCfg {
  float speed = 5, run = 8, jump = 1.6f, distance = 6, height = 1.5f, turn = 12;
  std::string view = "third";  // third, first, top, side, none
  int jumps = 1;
};
struct CarCfg {
  float power = 650, grip = 1.6f, steer = 32, distance = 7;
  bool drivable = true;
  std::string style = "real";           // real: full wheel physics; arcade: drifts, boosts and always lands on its wheels
  float topSpeed = 150, accel = 11, drift = 1, steering = 1;  // arcade: km/h, metres per second per second, how fast a drift charges, how quickly it answers the wheel
  float pilot = 0, lane = 0;            // arcade: above 0 the computer drives along the road, 1 = very well; its favourite side, -1..1
};
/// Keeps an object at a place along the scene's road.
struct RoadSpot { float distance = 0, side = 0, edge = 0, height = 0, turn = 0; bool tilt = false; };
struct ParticleCfg { std::string preset = "fire"; float rate = 1, size = 1, spread = 1, speed = 1; std::optional<Vec3> color; bool on = true; };
struct WaterCfg { Vec3 color{0.1f, 0.42f, 0.5f}; float height = 0.3f, length = 14, speed = 1, clarity = 6; };
struct TerrainCfg {
  TerrainDesc desc;
  std::string low = "grass", slope = "rock", path = "sand", peak = "snow";
  float snow = 1000, shore = -1000, slopeLimit = 0.3f, scale = 0.25f;
  bool grass = true;
  Vec3 tint{1, 1, 1};
  float wet = 0;
  float grassHeight = 0.42f, grassDensity = 1;
  Vec3 grassA{0.13f, 0.225f, 0.045f}, grassB{0.33f, 0.42f, 0.12f};
};
struct ScatterCfg { std::string kind = "trees"; int count = 60, seed = 1; float radius = 40, size = 1, slope = 0.35f, minHeight = -1000, clear = 0; bool solid = true; Vec3 color{1, 1, 1};
  // along the road instead of around the object; near and far count from the edge of the road
  bool road = false, face = true;
  float near = 3, far = 30, every = 0, from = 0, to = 0, keep = 3;  // every: metres between them, 0 = at random; keep: distance to roads
  std::string side = "both";  // both, left, right
};
struct SoundCfg { std::string name = "coin"; float volume = 1, pitch = 1, range = 25; bool autoplay = true, loop = true; };
struct TextCfg { std::string text = "Hello!"; float size = 0.4f; Vec3 color{1, 1, 1}; bool fixed = false; };
struct CameraCfg { float fov = 60; std::string target; float distance = 0, height = 0; };

struct Entity {
  uint32_t id = 0, parent = 0;
  std::string name, tag, shape;  // shape: mesh name, "bot", "car", "tree:kind:seed", "model:<asset>" or empty
  Vec3 pos, scale{1, 1, 1};
  Quat rot;
  bool visible = true, shadow = true, locked = false;
  Material mat;
  std::string pattern, texture, shader, anim;
  float animSpeed = 1;
  std::optional<BodyCfg> body;
  std::optional<LightCfg> light;
  std::optional<PlayerCfg> player;
  std::optional<CarCfg> car;
  std::optional<ParticleCfg> particles;
  std::optional<WaterCfg> water;
  std::optional<TerrainCfg> terrain;
  std::optional<ScatterCfg> scatter;
  std::optional<RoadCfg> road;
  std::optional<RoadSpot> onRoad;
  std::optional<SoundCfg> sound;
  std::optional<TextCfg> text;
  std::optional<CameraCfg> camera;
  std::vector<std::string> scripts;
  std::shared_ptr<const std::vector<Clip>> clips;  ///< animations made in the Studio
  const Clip* clip(const std::string& name) const;

  void read(const Json& j);  ///< missing fields get their defaults
};
void readEnvironment(const Json& j, Environment& e);
/// "#rrggbb", a colour name, or [r,g,b] in sRGB. Returned in linear space.
bool parseColor(const std::string& s, Vec3& linear);
Vec3 colorOf(const Json& j, Vec3 linearDefault);

/// Triangles for picking or collision, in the entity's local space. Null for things without a mesh.
std::shared_ptr<MeshAsset> collisionMesh(const Entity& e, Assets& assets, bool leaves = false);
}  // namespace zino
