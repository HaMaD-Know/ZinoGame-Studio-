// What a car did, ten times a second: small enough to send, exact enough to watch again.
#pragma once
#include <string>
#include <vector>
#include "core/math.h"

namespace zino {

struct Moment {
  Vec3 pos;
  Quat rot;
  float speed = 0, steer = 0, nitro = 0;
  int drift = 0, level = 0;             // as in Ride
  bool nitroOn = false, boost = false, braking = false;
};

class Recording {
 public:
  static constexpr int kSteps = 6;      ///< engine steps between two moments
  static constexpr float kEvery = kSteps / 60.f;
  static constexpr size_t kMost = 9000; ///< 15 minutes

  void add(const Moment& m) { if (size() < kMost) pack(m); }
  size_t size() const { return data_.size() / kBytes; }
  float seconds() const { return size() < 2 ? 0 : float(size() - 1) * kEvery; }
  Moment at(float seconds) const;       ///< blends between moments
  std::string text() const;
  bool read(const std::string& text);   ///< false when the text is no recording

 private:
  static constexpr size_t kBytes = 17;
  void pack(const Moment& m);
  Moment get(size_t i) const;
  std::vector<uint8_t> data_;
};

/// What an object carries while it is recorded or plays a recording.
struct Tape {
  Recording rec, play;
  bool on = false, playing = false;     // on: recording
  int step = 0;
  float at = 0, speed = 1;              // where the playback is, in seconds, and how fast it runs
};
}  // namespace zino
