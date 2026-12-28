// Zino Engine - the scene as a search tree of boxes, so that shaders can ask "what does this ray hit?".
// Each mesh has its own tree, built once. A tree over all objects is built every frame.
#pragma once
#include <functional>
#include <unordered_map>
#include "render/renderer.h"

namespace zino {

/// Two children per node. ref >= 0: another node. ref < 0: a leaf, -(first * 4 + count - 1) - 1.
struct RayNode { AABB box[2]; int ref[2] = {-1, -1}; };
/// Sorts boxes into a tree. `order` receives the boxes in leaf order. At most `leaf` (1..4) per leaf.
void buildRayTree(const std::vector<AABB>& boxes, int leaf, std::vector<RayNode>& nodes, std::vector<int>& order);

struct RayHitCpu { float t = 1e30f; int draw = -1, tri = -1; float u = 0, v = 0; };

class RayScene {
 public:
  static constexpr int kWidth = 1024;
  using MeshOf = std::function<const MeshData*(int)>;

  /// Collects everything a ray may hit. Returns how many objects that are.
  int build(const FrameInput& in, const MeshOf& mesh);
  void forget(int mesh);  ///< the mesh was deleted or its number is used for another one
  void upload();          ///< to the graphics card
  void bind(gfx::Shader& s, int unit) const;  ///< takes three texture units
  void release();
  int triangles() const { return triangles_; }
  /// The same search the shaders do, for tests.
  RayHitCpu trace(Vec3 o, Vec3 d, float tmax = 1e30f) const;

 private:
  struct Part { int nodeRow = 0, nodeRows = 0, triRow = 0, triRows = 0; std::vector<RayNode> tree; std::vector<int> order; int tris = 0; };
  struct Pool {  // whole rows of a texture are handed out
    std::vector<Vec4> data;
    std::vector<uint8_t> used;
    int dirtyLo = 1 << 30, dirtyHi = -1;
    gfx::Texture tex;
    int take(int rows);
    void give(int row, int rows);
    void touch(int row, int rows) { dirtyLo = std::min(dirtyLo, row); dirtyHi = std::max(dirtyHi, row + rows); }
  };
  bool add(const MeshData& m, Part& p);
  void writeNodes(const Part& p);
  void writeTris(const MeshData& m, const Part& p, const std::vector<Vec3>* pos, const std::vector<Vec3>* nrm);
  void bend(const MeshData& m, const FrameInput& in, int first, Part& p);

  std::unordered_map<int, Part> parts_;
  struct Moving { int mesh; Part part; };
  std::vector<Moving> moving_;  // one copy per animated figure, reused from frame to frame
  Pool nodes_, tris_;
  std::vector<Vec4> top_;
  std::vector<int> drawOf_;
  std::vector<Mat4> inverse_;
  gfx::Texture topTex_[3];
  int ring_ = 0, topRows_ = 0, first_ = 0, count_ = 0, triangles_ = 0;
};
}  // namespace zino
