// Zino Engine - turns the world into what the renderer draws: figures, models, lights, labels and the game's HUD.
#pragma once
#include "runtime/world.h"

namespace zino {

struct Controls {
  struct Button { std::string label, key; float x, y, r; int finger = -1; };
  std::vector<Button> buttons;
  bool touch = false;               ///< the last input came from a finger
  int stickFinger = -1, lookFinger = -1;
  Vec2 stickAt, stickNow, lookLast, pointer, downAt;
  float moved = 0;
  double downTime = 0;
  bool mouseLook = false;
  void layout(const World& w, int W, int H, float s);
  void down(World& w, int id, float x, float y, bool isTouch, float s, int W, int H);
  void move(World& w, int id, float x, float y, float s);
  void up(World& w, int id, float x, float y, float s);
  void cancel(World& w);
};

class View {
 public:
  View(World& w, Renderer& r) : w_(w), r_(r) {}
  FrameInput in;
  /// Fills `in` from the world. `editing` also shows hidden objects and icons.
  void build(float dt, bool editing);
  void hud(const Controls& c, float s);    ///< s: pixels per point
  Vec3 project(Vec3 p) const;              ///< pixels, z = distance (negative when behind the camera)
  Ray ray(float px, float py) const;
  void label(const std::string& text, float x, float y, float px, Vec4 color, float bold, int align = 0, float outline = 0);
  void forgetAsset(const std::string& id);
  void forgetShaders() { shaders_.clear(); }
  std::function<void(const std::string& id, const std::string& error)> onShader;
  /// While animating a figure, the editor sees its joints here: name and matrix before the clip turns them.
  struct Joint { std::string name; Mat4 frame; };
  uint32_t posing = 0;
  std::vector<Joint> joints;
  static const std::vector<std::string>& botBones();

  void drawings();

 private:
  void draw(Obj& o, float dt, bool editing);
  void bot(Obj& o, const Mat4& m, const Mat4& delta, float dt);
  void car(Obj& o, const Mat4& m, const Mat4& delta, float dt);
  void model(Obj& o, const Mat4& m, const Mat4& delta, float dt);
  void terrain(Obj& o, const Mat4& m);
  void road(Obj& o);
  void headlight(const Mat4& m, Vec3 at, float power, bool shadow);
  DrawItem& push(const std::shared_ptr<MeshAsset>& mesh, const Mat4& m, const Mat4& prev, const Material& mat, uint32_t id);
  int gpu(MeshAsset& m);
  void material(const Entity& e, Material& m);
  World& w_;
  Renderer& r_;
  std::map<std::string, int> textures_, shaders_;
  struct Chunk { int mesh = -1; uint64_t key = 0; AABB box; };
  struct TerrainGpu { std::weak_ptr<Terrain> t; int version = -1; std::vector<Chunk> chunks; gfx::Texture field; };
  struct RoadGpu { std::weak_ptr<Road> r; std::vector<int> meshes; };
  std::map<Road*, RoadGpu> roads_;
  std::map<Terrain*, TerrainGpu> terrains_;
  float t_ = 0;
  uint32_t marks_ = ~0u;
};
}  // namespace zino
