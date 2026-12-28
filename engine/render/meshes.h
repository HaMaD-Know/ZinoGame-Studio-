// Zino Engine - mesh data and procedural shape builders.
#pragma once
#include <string>
#include <vector>
#include "gfx/device.h"

namespace zino {
using gfx::Vertex;

struct MeshData {
  std::vector<Vertex> v;
  std::vector<uint32_t> i;
  std::vector<gfx::SkinVertex> skin;
  AABB box;
  /// Simpler versions for when the thing is small on screen: other triangles over the same vertices. `error` is in mesh units.
  struct Lod { std::vector<uint32_t> i; float error; };
  std::vector<Lod> lods;
  bool simplify = true;  ///< make them automatically
  void buildLods();      ///< lod.cpp
  void computeBox() { box = AABB(); for (auto& p : v) box.add(p.pos); }
  void computeNormals();
  uint32_t add(Vec3 p, Vec3 n, Vec2 uv = {}, uint32_t c = 0xffffffffu) { v.push_back({p, n, uv, c}); return uint32_t(v.size() - 1); }
  void tri(uint32_t a, uint32_t b, uint32_t c) { i.insert(i.end(), {a, b, c}); }
  void quad(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { tri(a, b, c); tri(a, c, d); }
  void append(const MeshData& o, const Mat4& m);
  bool raycast(const Ray& local, float& t, Vec3* n = nullptr) const;
};

namespace shapes {
/// All basic shapes fit a 1 x 1 x 1 box centred on the origin.
MeshData box(float bevel = 0);
MeshData sphere(int seg = 48, int rings = 28);
MeshData cylinder(int seg = 48, float topScale = 1, float bevel = 0.02f);
MeshData capsule(int seg = 32, int rings = 10);
MeshData torus(float tube = 0.17f, int seg = 56, int sides = 24);
MeshData plane(int cells = 1);
MeshData wedge();
MeshData pyramid();
MeshData gem();
MeshData star(float depth = 0.28f);
MeshData heart();
MeshData arch(int seg = 24);
MeshData stairs(int steps = 6);
MeshData rock(uint32_t seed);
/// Trees come as trunk (rigid) and leaves (sway + leaf cut-outs) parts.
void tree(uint32_t seed, int kind, MeshData& trunk, MeshData& leaves);
MeshData polarGrid(float radius, int rings, int seg);
/// By name: "cube", "sphere", "rock3"... Empty when unknown.
MeshData byName(const std::string& name);
const std::vector<std::string>& names();
}  // namespace shapes
}  // namespace zino
