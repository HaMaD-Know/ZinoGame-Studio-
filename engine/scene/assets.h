// Zino Engine - assets: shapes, imported glTF models, images and generated terrain. CPU side only.
#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "core/json.h"
#include "render/meshes.h"

namespace zino {

struct MeshAsset {
  MeshData data;
  int gpu = -1;  ///< renderer handle, filled in on first use
  bool baked = false;  ///< a prop: its looks are in the vertices
};
struct ImageAsset {
  int w = 0, h = 0;
  std::vector<uint8_t> rgba;
  Vec3 average{1, 1, 1};  ///< mean colour, linear
  gfx::Texture tex, linear;  ///< colour and data variants, uploaded on first use
};
struct ModelAsset {
  struct Prim { std::shared_ptr<MeshAsset> mesh; int material = -1; bool skinned = false, colored = false; };
  enum Role { Plain, Paint, Headlight, BrakeLight };  // from the material's name; see roleOf
  struct Mat { Role role = Plain; bool coat = false; Vec3 color{1, 1, 1}, emissive{1, 1, 1}; float metallic = 0, roughness = 0.8f, opacity = 1, glow = 0; int base = -1, normal = -1, mr = -1, glowTex = -1; bool cutout = false, doubleSided = false; int textures = -1; };
  struct Node { std::string name; int parent = -1, skin = -1; Vec3 t, s{1, 1, 1}; Quat r; std::vector<Prim> prims; };
  struct Skin { std::vector<int> joints; std::vector<Mat4> bind; };
  struct Channel { int node, path; bool step; std::vector<float> times; std::vector<Vec4> values; };  // path: 0 move, 1 rotate, 2 scale
  struct Anim { std::string name; float length = 0; std::vector<Channel> channels; };
  std::vector<Node> nodes;  ///< parents come before children
  std::vector<Mat> materials;
  std::vector<std::shared_ptr<ImageAsset>> images;
  std::vector<Skin> skins;
  std::vector<Anim> anims;
  bool painted = false;  ///< has a material called "Paint": the object's colour changes only that
  Mat4 fit;          ///< scales and centres the model into a 1 x 1 x 1 box
  Vec3 size{1, 1, 1};///< proportions after fitting (largest side = 1)
  MeshData merged;   ///< rest pose, fitted: picking and collision
  /// World matrices of all nodes for a moment of an animation (anim < 0 = rest pose).
  /// `bend` turns and moves single nodes on top; `frames` receives each node's matrix before that.
  struct Bend { int node; Vec3 p; Quat r; };
  void pose(int anim, float t, std::vector<Mat4>& out, const std::vector<Bend>* bend = nullptr, std::vector<Mat4>* frames = nullptr) const;
  int findNode(const std::string& name) const { for (size_t i = 0; i < nodes.size(); i++) if (nodes[i].name == name) return int(i); return -1; }
  std::vector<std::string> bones() const;  ///< names of the parts an animation can turn
  int findAnim(const std::string& name) const;
  /// Cars: parts whose name starts with "Wheel", in the order front left, front right, rear left, rear right.
  /// Places and radius are in the fitted model's space, which faces -Z.
  struct Wheels { int node[4]{-1, -1, -1, -1}; Vec3 at[4]; float radius = 0; bool ok() const { return node[0] >= 0 && node[1] >= 0 && node[2] >= 0 && node[3] >= 0; } } wheels;
};

struct TerrainDesc {
  float size = 160, height = 14, detail = 1, waterLevel = 0;
  int seed = 1, res = 129;
  std::string style = "hills";  // flat, hills, mountains, island, canyon, dunes
  std::string sculpt;           // base64 int16 offsets, 2 mm per unit
  float flat = 0;               // radius of a level area in the middle
  bool operator==(const TerrainDesc&) const = default;
};
struct Terrain {
  TerrainDesc desc;
  std::vector<float> h;         ///< res * res heights
  std::vector<float> base;      ///< the land before roads were built
  std::vector<Vec2> bend;       ///< roads: how much each point follows one (0..1), and at what height. Empty without roads
  std::vector<uint8_t> path;    ///< bare ground beside roads, 0..255
  std::vector<int16_t> sculpt;
  std::shared_ptr<MeshAsset> mesh;
  int version = 0;              ///< goes up when the heights change
  float at(int x, int z) const { int n = desc.res - 1; return h[size_t(clamp(z, 0, n)) * size_t(desc.res) + size_t(clamp(x, 0, n))]; }
  float height(float x, float z) const;  ///< local space; clamped at the edges
  Vec3 normal(float x, float z) const;
  void rebuildMesh();
  /// A part of the mesh between two corners, with simpler versions for the distance and a skirt that hides the seams.
  MeshData chunk(int x0, int z0, int x1, int z1) const;
  /// Lets the land meet the roads. `origin` is where the terrain stands.
  void follow(const std::vector<std::shared_ptr<struct Road>>& roads, Vec3 origin);
  float natural(float x, float z) const { return heightIn(base, x, z); }
  float heightIn(const std::vector<float>& f, float x, float z) const;
  std::string encodeSculpt() const;
  /// mode: 0 raise, 1 lower, 2 smooth, 3 flatten
  void brush(float x, float z, float radius, float strength, int mode, float target);
};

class Assets {
 public:
  /// Shape by name ("cube", "tree:kind:seed:t", ...). Null when unknown.
  std::shared_ptr<MeshAsset> shape(const std::string& name);
  void add(const std::string& id, const std::string& type, const uint8_t* data, size_t size);
  void remove(const std::string& id);
  void clear() { models_.clear(); images_.clear(); sounds_.clear(); }
  std::shared_ptr<ModelAsset> model(const std::string& id) const { auto it = models_.find(id); return it == models_.end() ? nullptr : it->second; }
  std::shared_ptr<ImageAsset> image(const std::string& id) const { auto it = images_.find(id); return it == images_.end() ? nullptr : it->second; }
  std::shared_ptr<Terrain> terrain(const TerrainDesc& d);
  const std::map<std::string, std::vector<uint8_t>>& sounds() const { return sounds_; }

 private:
  std::map<std::string, std::shared_ptr<MeshAsset>> shapes_;
  std::map<std::string, std::shared_ptr<ModelAsset>> models_;
  std::map<std::string, std::shared_ptr<ImageAsset>> images_;
  std::map<std::string, std::vector<uint8_t>> sounds_;
};
std::shared_ptr<ImageAsset> decodeImage(const uint8_t* data, size_t size);
std::shared_ptr<ModelAsset> loadModel(const uint8_t* data, size_t size, std::string* error);
std::string base64Encode(const uint8_t* d, size_t n);
}  // namespace zino
