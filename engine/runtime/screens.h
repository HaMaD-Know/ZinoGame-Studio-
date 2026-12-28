// Zino Engine - menus and displays made in the Studio's UI tab: which are open, taps and keys, and the values they show.
//
// Places and sizes are in units: the shorter side of the screen is always 720 of them, on every device. An item is
// pinned to a corner, a side or the middle of the screen and keeps its distance from there.
#pragma once
#include <map>
#include <string>
#include <vector>
#include "core/json.h"
#include "core/math.h"

namespace zino {
class World;

struct UIItem {
  enum Type : uint8_t { Text, Button, Image, Bar, Dial, Panel, Switch, Slider } type = Text;
  std::string id, name, text, image, icon, from, action, to, sound, anim, idle, fit;
  float x = 0, y = 0, w = 100, h = 60, ax = 0, ay = 0;  ///< ax, ay: 0, 0.5 or 1, the side it is pinned to
  bool fillW = false, fillH = false;                    ///< as wide or high as the screen; x and y are then the gap at both ends
  float size = 32, bold = 0.4f, radius = 0, slant = 0, shadow = 0, glow = 0, outline = 0, raise = 0, edge = 0, opacity = 1, turn = 0, delay = 0;
  float value = 0, lo = 0, hi = 1, step = 0, thick = 14, sweep = 1;
  int align = 1, parts = 1;
  Vec4 color{1, 1, 1, 1}, fill{0, 0, 0, 0}, fill2, line{1, 1, 1, 1};
  bool blend = false, keep = false, hidden = false, off = false;  ///< keep: remembered after closing the game; off: can't be used
  // while running
  float hover = 0, press = 0, shown = -1e9f;
  std::string nudge;
  double nudgeAt = -1;
  bool usable() const { return !hidden && !off && (type == Button || type == Switch || type == Slider); }
};
struct UIScreen {
  enum When : uint8_t { Never, First, Start, Win, Lose } when = Never;
  std::string id, name, key, scene, anim;
  bool pause = false;
  float stagger = 0;
  Vec4 back{0, 0, 0, 0};
  std::vector<UIItem> items;
  bool open = false;
  double at = 0, closedAt = -1;
  bool modal() const { return pause || when == Win || when == Lose; }  ///< nothing below it can be used
};

class Screens {
 public:
  std::vector<UIScreen> all;
  std::vector<int> stack;            ///< the open ones, lowest first
  float safe[4]{};                   ///< pixels under notches: left, top, right, bottom
  std::string preview;               ///< the screen the editor shows
  double previewAt = -1e9;           ///< when its opening animation began
  bool finished = false;             ///< won or lost, and the screen for it was due
  int focus = -1, focusOn = -1;      ///< item and screen chosen with keys
  std::map<int, std::pair<int, int>> fingers;  ///< which finger holds which item; -1: an empty place

  void load(const Json& list);
  void reset();                      ///< closes everything and forgets what scripts changed
  void begin(World& w, bool first);  ///< opens what belongs to the start of a scene
  void finish(World& w, bool won);
  bool open(World& w, const std::string& name);
  void close(World& w, const std::string& name);  ///< "" closes the one on top
  bool isOpen(const std::string& name) const;
  UIItem* item(const std::string& name);          ///< "Play" or "Menu/Play"
  bool holding() const;              ///< the game waits
  bool modal() const;                ///< all taps and keys belong to a screen
  bool endsGame(const World& w) const;  ///< there is a screen for this ending
  bool uses(const std::string& value) const;      ///< something shows this value, so the plain display needn't

  // ---- input, in pixels. True when a screen took it
  bool down(World& w, int id, float x, float y);
  bool move(World& w, int id, float x, float y, bool touch);
  bool up(World& w, int id, float x, float y);
  bool key(World& w, const std::string& n, bool isDown);
  void cancel() { fingers.clear(); hover_ = {-1, -1}; }
  void update(World& w, float dt);   ///< runs what was clicked; after the game's steps

  // ---- values
  bool number(const World& w, const std::string& name, float& v) const;
  std::string words(const World& w, const std::string& text) const;  ///< fills in {score}, {time}, {best:1}
  float value(const World& w, const UIItem& it) const;
  void setValue(World& w, UIItem& it, float v, bool tell);

  struct Box { float x, y, w, h; };
  float unit(float W, float H) const { return std::min(W, H) / 720; }
  Box box(const UIItem& it, float W, float H) const;

 private:
  int index(const std::string& name) const;
  std::pair<int, int> under(World& w, float x, float y) const;
  bool here(const World& w, const UIScreen& s) const;
  void use(World& w, int screen, int item);
  void slide(World& w, UIItem& it, float x, float y);
  void step(World& w, int dx, int dy);
  void hold(World& w, const std::string& key, bool on);
  struct Event { std::string name, what; float value; std::string action, to, screen; };
  std::vector<Event> events_;
  std::vector<UIScreen> source_;
  std::vector<std::string> uses_;
  std::map<std::string, float> first_;
  std::pair<int, int> hover_{-1, -1};
};
}  // namespace zino
