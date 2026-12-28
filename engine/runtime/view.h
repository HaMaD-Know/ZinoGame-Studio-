// Zino Engine - turns the world into what the renderer draws: figures, models, lights, labels and the game's HUD.
#pragma once
#include "runtime/world.h"

namespace zino {

/// Fingers and the mouse while playing. Players can move and size everything; see touch.cpp.
struct Controls {
  struct Button { std::string label, key; float x = 0, y = 0, r = 0; bool square = false, on = false; };
  struct Cell { std::string text, action; float x, y, w, h; bool on; };  ///< part of the settings; without an action it is only text
  enum Kind { None, Foot, Real, Arcade };
  static constexpr float kTop = 60;  ///< buttons stay below this strip, where games have their menu button
  std::vector<Button> buttons;
  std::vector<Cell> cells;
  std::map<int, std::string> fingers;  ///< which finger holds which button
  bool touch = false;               ///< the last input came from a finger
  bool hasStick = false, gear = false, editing = false;
  float safe[4]{};                  ///< pixels lost to notches: left, top, right, bottom
  float unit = 1, stickR = 56, box[4]{};
  int stickFinger = -1, lookFinger = -1;
  Vec2 stickAt, stickNow, rest, lookLast, pointer, downAt;
  std::string selected;             ///< while arranging
  float moved = 0;
  double downTime = 0;
  void layout(World& w, int W, int H, float s, float dt);
  void down(World& w, int id, float x, float y, bool isTouch, float s, int W, int H);
  void move(World& w, int id, float x, float y, float s);
  void up(World& w, int id, float x, float y, float s);
  void cancel(World& w);
  void open(World& w);              ///< shows the settings; the game waits
  void close(World& w);
  Vec2 gearAt() const { return {W_ - safe[2] - 32 * unit, safe[1] + 32 * unit}; }
  float solid(const World& w) const;
  bool held(const std::string& key) const;
  Kind kind(const World& w) const;
  bool arrows(const World& w) const;
  bool autoGas(const World& w) const;

 private:
  void press(World& w, const std::string& key);
  void release(World& w, const std::string& key);
  const Button* under(float x, float y) const;
  void panel(World& w);
  void choose(World& w, const std::string& action);
  float W_ = 1, H_ = 1, steer_ = 0;
  Vec2 stick_, grab;
  int dragFinger = -1;
  bool driving_ = false, dragged = false;
};

class View {
 public:
  View(World& w, Renderer& r) : w_(w), r_(r) {}
  FrameInput in;
  /// Fills `in` from the world. `editing` also shows hidden objects and icons.
  void build(float dt, bool editing);
  void touchPad(const Controls& c);
  void hud(const Controls& c, float s, float dt);  ///< s: pixels per point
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
  void screens(float dt);                  ///< menus and displays (screens.cpp)

 private:
  std::vector<std::string> wrapped(const std::string& s, float px, float width) const;
  void blended(float x, float y, float w, float h, float r, Vec4 top, Vec4 bottom);
  void paragraph(const std::string& s, float x, float y, float w, float h, float px, Vec4 c, float bold, int align, float outline);
  void item(UIItem& i, Screens::Box b, float u, float dt);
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
