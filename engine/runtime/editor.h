// Zino Engine - in-viewport editing: camera, picking, gizmos and terrain brushes. The document itself lives in the host.
#pragma once
#include "runtime/view.h"

namespace zino {

class Editor {
 public:
  Editor(World& w, View& v, Renderer& r) : w_(w), v_(v), r_(r) {}
  std::string tool = "move";      // select, move, rotate, scale, sculpt
  float snap = 0.5f, snapAngle = 15;
  bool snapping = false, grid = true, icons = true;
  int brushMode = 0;              // raise, lower, smooth, flatten
  float brushSize = 8, brushPower = 0.5f;
  std::vector<uint32_t> selected;
  std::string bone;               ///< the limb being animated; its object is View::posing

  void update(float dt);
  void overlay(float s);          ///< adds gizmos, grid and icons to the frame
  void down(int id, float x, float y, int button, bool touch, bool additive);
  void move(int id, float x, float y);
  void up(int id, float x, float y);
  void wheel(float dx, float dy, bool zoom);
  void cancel();
  void focus(const std::vector<uint32_t>& ids);
  void view(const std::string& side);  ///< "front", "top", "right", "home"
  Vec3 placeAt(float x, float y, float lift) const;  ///< where a new object dropped at this pixel should go
  std::set<std::string> keys;
  Vec3 target{0, 1, 0};
  float yaw = 35, pitch = -24, dist = 14;

 private:
  enum Handle { None, X, Y, Z, YZ, XZ, XY, All, Body };
  struct Start { uint32_t id; Trs t; };
  const View::Joint* joint() const;  ///< the limb the handles belong to
  const View::Joint* jointAt(float x, float y) const;
  Vec3 pivot() const;
  Quat axes() const;
  Vec3 axis(int i) const { return axes() * Vec3(i == 0, i == 1, i == 2); }
  float handleSize() const;
  Handle hit(float x, float y) const;
  void drag(float x, float y);
  void commit(bool final);
  void sculpt(float dt);
  float along(const Ray& r, Vec3 o, Vec3 a) const;
  World& w_;
  View& v_;
  Renderer& r_;
  struct Finger { int id; Vec2 p, start; };
  std::vector<Finger> fingers_;
  Handle active_ = None, hover_ = None;
  bool touch_ = false, orbit_ = false, pan_ = false, moved_ = false, sculpting_ = false, additive_ = false, changed_ = false;
  std::vector<Start> start_;
  Vec3 pivot0_, hit0_, brushAt_;
  Quat axes0_, bend0_, frame0_;
  Vec2 cursor_;
  float t0_ = 0, turned_ = 0, s_ = 1, yawT_ = 35, pitchT_ = -24, distT_ = 14, flatten_ = 0;
  Vec3 targetT_{0, 1, 0};
  bool brushOn_ = false;
  friend class App;
};
}  // namespace zino
