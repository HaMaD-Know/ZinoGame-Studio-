// Zino Engine - physics world. A small wrapper that keeps Jolt out of the rest of the engine.
#pragma once
#include <memory>
#include <vector>
#include "core/math.h"

namespace zino {

struct BodyDesc {
  enum Motion { Static, Dynamic, Kinematic } motion = Static;
  enum Shape { Box, Sphere, Capsule, Cylinder, Convex, Mesh, HeightField } shape = Box;
  Vec3 half{0.5f, 0.5f, 0.5f};  ///< box half size; x = radius, y = half height for round shapes
  std::vector<Vec3> points;     ///< convex hull / mesh vertices, in body space
  std::vector<uint32_t> tris;
  const float* heights = nullptr;  ///< heightField: samples * samples values
  int samples = 0;
  Vec3 fieldSize;
  Vec3 offset;                  ///< shape centre relative to the entity's origin
  Vec3 pos;
  Quat rot;
  float mass = 0;               ///< 0 = from volume
  float friction = 0.6f, bounce = 0.1f, gravity = 1, damping = 0.05f, spinDamping = 0.1f;
  bool sensor = false, lockRotation = false, flat = false, fast = false;  // flat: moves in the XY plane only
  uint32_t entity = 0;
};
struct VehicleDesc {
  int body = -1;
  Vec3 half{0.9f, 0.35f, 2.0f};
  float wheelRadius = 0.36f, wheelWidth = 0.26f, power = 500, topRpm = 7000, steer = 32, grip = 1.4f;
};
struct ContactEvent { uint32_t a, b; bool begin, sensor; Vec3 pos; float speed; };
struct RayHit { uint32_t entity = 0; Vec3 pos, normal; float dist = 0; };

class Physics {
 public:
  Physics();
  ~Physics();
  void setGravity(Vec3 g);
  void step(float dt);
  std::vector<ContactEvent> takeEvents();

  int addBody(const BodyDesc& d);  ///< -1 when the shape is invalid
  void removeBody(int h);
  void transform(int h, Vec3& pos, Quat& rot) const;
  void setTransform(int h, Vec3 pos, Quat rot);
  void moveTo(int h, Vec3 pos, Quat rot, float dt);  ///< kinematic: pushes things out of the way
  Vec3 velocity(int h) const;
  Vec3 spin(int h) const;
  void setVelocity(int h, Vec3 v);
  void setSpin(int h, Vec3 v);
  void impulse(int h, Vec3 v);
  void force(int h, Vec3 v);
  float mass(int h) const;
  void setGravityScale(int h, float g);
  bool sleeping(int h) const;
  /// Floats bodies inside the box; `level` is the water surface height.
  void buoyancy(const AABB& area, float level, float dt);
  void explode(Vec3 at, float radius, float strength);

  int addCharacter(Vec3 pos, float height, float radius, uint32_t entity);
  void removeCharacter(int c);
  void moveCharacter(int c, Vec3 velocity, float dt, bool stick = true);
  Vec3 characterPos(int c) const;
  Vec3 characterVelocity(int c) const;
  void setCharacterPos(int c, Vec3 p);
  bool onGround(int c, Vec3* groundVelocity = nullptr, Vec3* normal = nullptr) const;

  int addVehicle(const VehicleDesc& d);
  void removeVehicle(int v);
  void drive(int v, float gas, float steer, float brake, float handbrake);
  void wheel(int v, int i, Vec3& pos, Quat& rot, bool& contact, float& slip) const;
  float rpm(int v) const;

  bool raycast(Vec3 from, Vec3 dir, float maxDist, RayHit& hit, uint32_t ignore = 0, bool sensors = false) const;
  std::vector<uint32_t> overlap(Vec3 at, float radius) const;
  int bodyCount() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> d;
};
}  // namespace zino
