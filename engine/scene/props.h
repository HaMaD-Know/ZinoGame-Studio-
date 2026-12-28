// Zino Engine - ready-made scenery: street lights, houses, lorries, forts and more. Each prop is one mesh in one draw.
#pragma once
#include <string>
#include <vector>
#include <functional>
#include "render/meshes.h"

namespace zino::props {

/// Puts painted pieces into a mesh. Colour, roughness, metal and glow live in the vertices (Material::baked).
class Builder {
 public:
  explicit Builder(MeshData& m) : m_(m) {}
  /// glow: brightness of its own light; below 0 = only at night.
  void paint(Vec3 linear, float roughness = 0.8f, float metal = 0, float glow = 0);
  void quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, bool flip = false);
  void tri(Vec3 a, Vec3 b, Vec3 c, bool flip = false);
  void box(Vec3 mid, Vec3 x, Vec3 y, Vec3 z);                  ///< half axes
  void box(float x0, float y0, float z0, float x1, float y1, float z1) { box({(x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2}, {std::fabs(x1 - x0) / 2, 0, 0}, {0, std::fabs(y1 - y0) / 2, 0}, {0, 0, std::fabs(z1 - z0) / 2}); }
  void tube(Vec3 a, Vec3 b, float ra, float rb, int seg = 10, bool caps = true);
  /// Turned on a lathe around +Y: pairs of radius and height, from the bottom up.
  void lathe(Vec3 base, const std::vector<Vec2>& profile, int seg = 16, float squash = 1);
  void ball(Vec3 at, Vec3 r, int seg = 12, int rings = 8);
  MeshData& mesh() { return m_; }

 private:
  MeshData& m_;
  uint32_t color_ = 0xffffffffu;
  Vec2 uv_{0.8f, 0};
};

/// Empty when the name is unknown. Names may end in a number for a variation: "house2".
MeshData make(const std::string& name);
/// Solid letters: "HELLO", one unit tall, centred.
MeshData letters(const std::string& text);
const std::vector<std::string>& names();
}  // namespace zino::props
