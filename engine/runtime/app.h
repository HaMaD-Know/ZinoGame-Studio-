// Zino Engine - ties world, renderer, editor and input together. Every platform talks to this class only.
#pragma once
#include "runtime/editor.h"

namespace zino {

class App {
 public:
  App();
  void init(int quality);               ///< needs a current GL context
  void resize(int w, int h, float dpr);
  void frame(float dt);

  void load(const std::string& projectJson);
  void play();
  void stop();
  bool playing() const { return world.playing; }

  enum Pointer { Down, Move, Up, Cancel };
  void pointer(Pointer type, int id, float x, float y, int button, bool touch, bool additive);
  void look(float dx, float dy);        ///< locked mouse movement
  void wheel(float dx, float dy, bool zoom);
  void key(const std::string& name, bool down);
  void gamepad(float lx, float ly, float rx, float ry);  ///< call every frame while one is connected
  void blur();
  void setQuality(int level);
  bool wantsMouse() const;              ///< first-person games capture the mouse
  std::string command(const std::string& json);  ///< editor commands from the host; returns JSON or ""
  std::string takeEvents();             ///< JSON array of messages for the host, "" when there are none

  Audio audio;
  World world;
  Renderer renderer;
  View view;
  Editor editor;
  Controls controls;
  float fps = 60;
  bool autoScale = true, hud = true;
  /// Photo mode: the world stands still while the renderer gathers light, up to `samples` per pixel.
  void photo(bool on, int samples = 256);
  bool photo() const { return photoMax_ > 0; }
  bool photoDone() const { return photoMax_ && renderer.photoSamples() >= photoMax_; }

 private:
  void push(const Json& j);
  std::vector<std::string> events_;
  bool pad_ = false, padStep_ = false, clean_ = false;
  int photoMax_ = 0;
  bool photoDraw_ = false;  ///< draw once more although all samples are there
  float photoScale_ = 1, photoTime_ = 0.045f, pace_ = 1 / 60.f;  ///< seconds one frame may take in photo mode, and took before
  Vec3 photoPos_;
  Quat photoRot_;
  float dpr_ = 1, slow_ = 0, fast_ = 0, baseScale_ = 1, scaleCap_ = 2;
  std::vector<uint32_t> ids(const Json& j) const;
};
std::string nativeSource(const Json& project, const script::Api& api, std::vector<std::string>& problems);
}  // namespace zino
