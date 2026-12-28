// Zino Engine - animation clips made in the Studio: keyframes for objects, their parts and the limbs of figures.
#pragma once
#include <string>
#include <vector>
#include "core/json.h"

namespace zino {

struct Clip {
  enum Prop { Pos, Rot, Scale, Color, Glow, Opacity, Light, Event };
  enum Ease { Smooth, Linear, Hold, In, Out, Bounce, Spring, Flow };
  struct Key { float t = 0; Vec3 v; Ease ease = Smooth; std::string text; };
  struct Track {
    std::string to, bone;  ///< name of a child ("" = the object itself) and of a limb or model bone
    Prop prop = Pos;
    std::vector<Key> keys; ///< in order of time
    Vec3 at(float t, bool loop) const;
  };
  std::string name;
  float length = 1;
  bool loop = false;
  std::vector<Track> tracks;
  void read(const Json& j);
};
}  // namespace zino
