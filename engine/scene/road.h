// Zino Engine - roads: a smooth line through a few points becomes a drivable, detailed road.
#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "render/meshes.h"

namespace zino {

struct RoadPoint {
  Vec3 p;
  float width = 0;   ///< 0 = the road's own width
  float bank = 0;    ///< degrees; positive leans to the right
  std::string rail;  ///< from here on: "both", "left", "right" or "none"
  std::string kind;  ///< from here on: "ground", "bridge" or "tunnel"
  bool operator==(const RoadPoint&) const = default;
};
struct RoadCfg {
  std::vector<RoadPoint> points;
  bool closed = true, kerbs = true, lines = true;
  bool follow = false;             ///< heights come from the ground, the points only add to them
  float width = 12, blend = 16;    ///< metres; blend: how far the ground bends to meet the road
  float lean = 0;                  ///< automatic banking in curves, degrees at the tightest
  float start = 0;                 ///< where the start line is, in metres along the road; below 0 = none
  std::string surface = "asphalt"; ///< asphalt, wet, concrete, dirt, sand
  std::string rail = "metal";      ///< metal, stone, concrete, neon
  Vec3 lineColor{0.75f, 0.75f, 0.72f}, kerbA{0.62f, 0.03f, 0.03f}, kerbB{0.75f, 0.75f, 0.72f};
  bool operator==(const RoadCfg&) const = default;
};

/// The finished road, in world space.
struct Road {
  enum : uint8_t { RailLeft = 1, RailRight = 2, Bridge = 4, Tunnel = 8 };
  struct At {
    Vec3 p, dir, right, up;
    float half = 6, curve = 0;  ///< curve: 1 / radius, positive to the right
    float line = 0, speed = 60; ///< best place to drive (metres from the middle) and how fast (m/s) that can be taken
    uint8_t flags = 0;
  };
  struct Spot { float s = 0, side = 0, height = 0; At at; };  ///< distance along, distance to the right, height above the surface
  struct Piece { std::shared_ptr<struct MeshAsset> surface, rails; };

  RoadCfg cfg;
  Vec3 origin;
  std::vector<At> at;     ///< every `step` metres
  float length = 0, step = 2;
  std::vector<Piece> pieces;
  std::vector<Vec3> solid; std::vector<uint32_t> solidTris;  ///< for physics: surface and rails
  std::vector<Vec3> lamps;                                   ///< lights in tunnels
  int version = 0;

  static constexpr float kEdge = 2.2f;  ///< flat strip beside the road
  /// `ground` gives the height of the land before the road was there.
  static std::shared_ptr<Road> make(const RoadCfg& cfg, Vec3 origin, const std::function<float(float, float)>& ground);
  float wrap(float s) const;
  At sample(float s) const;
  /// Nearest place on the road. `hint`: where it was a moment ago, or below 0 to search everywhere.
  Spot find(Vec3 p, float hint = -1) const;
  Vec3 point(float s, float side, float height = 0) const { At a = sample(s); return a.p + a.right * side + a.up * height; }
  float railAt(const At& a) const { return a.half + kEdge - 0.35f; }

 private:
  void layOut(Vec3 at0, const std::function<float(float, float)>& ground);
  void racingLine();
  void build(const std::function<float(float, float)>& ground);
};
}  // namespace zino
