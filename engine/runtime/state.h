// Zino Engine - what belongs to one person playing: their keys, their screen texts and their camera.
#pragma once
#include <map>
#include <set>
#include <string>
#include <vector>
#include "core/math.h"

namespace zino {

struct Input {
  std::set<std::string> down, pressed;   // normalised names: "a", "space", "left", "enter"...
  Vec2 stick;                            // virtual joystick, -1..1
  Vec2 look;                             // camera drag since the last frame, in degrees
  float zoom = 0;
  bool pointerDown = false;
  Ray pointer;                           // through the cursor / last touch
  bool tapped = false;
  bool key(const std::string& k) const { return down.count(k) || pressed.count(k); }
};

struct Hud {
  bool showScore = false;
  std::string message, title, subtitle;  // title: big end screen
  float messageUntil = 0;
  std::vector<std::pair<std::string, std::string>> labels;
  struct Button { std::string label, key; };
  std::vector<Button> buttons;
  std::map<std::string, std::pair<float, Vec3>> bars;
};

struct Rig {
  uint32_t target = 0;
  std::string view;         // empty = from the target
  float yaw = 0, pitch = -14, distance = 0, height = 0, fov = 0, zoom = 1, shake = 0, shakeTime = 0;
  bool fixed = false, cut = true;
  Vec3 pos, focus;
  Vec3 fixedPos, fixedAt;
  float idle = 0;
  int shakes = 0, turns = 0, cuts = 0;  // counted so that another computer notices each one
};
}  // namespace zino
