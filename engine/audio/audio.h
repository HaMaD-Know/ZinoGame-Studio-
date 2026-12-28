// Zino Engine - software synthesiser and mixer. Every sound is generated here unless the project brings its own.
#pragma once
#include <map>
#include <mutex>
#include <string>
#include <vector>
#include "core/math.h"

namespace zino {

class Audio {
 public:
  explicit Audio(int rate = 48000);
  /// Interleaved stereo. Called from the audio callback; safe to call from another thread.
  void mix(float* out, int frames);

  /// Plays a built-in effect or a project sound. Returns a handle for stop() and update().
  int play(const std::string& name, float volume = 1, float pitch = 1, bool loop = false);
  int playAt(const std::string& name, Vec3 pos, float range, float volume = 1, float pitch = 1, bool loop = false);
  void update(int handle, float volume, float pitch, Vec3 pos);
  void stop(int handle);
  /// note: MIDI number (60 = middle C). instrument: piano, bell, bass, pluck, strings, flute, drum, chip
  void note(int note, float seconds, const std::string& instrument, float volume = 1);
  void music(const std::string& name, float volume = 0.6f);  ///< "" stops
  void setMaster(float v);
  void setVolume(float all, float music);  ///< the player's own settings, 0 to 1
  void setListener(Vec3 pos, Vec3 right);
  void addSample(const std::string& name, std::vector<float> mono, int rate);
  void stopAll();
  static const std::vector<std::string>& effectNames();
  static const std::vector<std::string>& musicNames();
  static const std::vector<std::string>& instrumentNames();

 private:
  struct Sound { std::vector<float> data; int rate; };
  struct Voice {
    int id = 0;
    const Sound* s = nullptr;
    double pos = 0;
    float vol = 1, pitch = 1, range = 0, l = 0, r = 0;
    bool loop = false, stopping = false;
    Vec3 at;
  };
  struct Tone { float freq, phase = 0, phase2 = 0, t = 0, len, vol, pan; int inst; float lp = 0; uint32_t noise = 1; };
  const Sound* get(const std::string& name);
  int start(Voice v, const std::string& name);
  void sequence(int frames);
  float tone(Tone& t);

  std::mutex m_;
  int rate_, nextId_ = 1;
  std::map<std::string, Sound> cache_;
  std::vector<Voice> voices_;
  std::vector<Tone> tones_;
  Vec3 ear_, right_{1, 0, 0};
  float master_ = 0.8f, player_ = 1, musicV_ = 1;
  // music
  std::string song_;
  float songVol_ = 0.6f;
  int step_ = 0;
  double untilStep_ = 0;
  // reverb and limiter
  std::vector<float> comb_[4], all_[2];
  size_t ci_[4]{}, ai_[2]{};
  float clp_[4]{}, limit_ = 1;
};
}  // namespace zino
