// Zino Engine - playing together. One computer (the host) runs the scripts and the physics. The others show what it
// reports, a moment behind so it looks smooth, and move their own player themselves so it reacts at once.
// Messages may get lost or arrive late: places are repeated, everything else is numbered and sent until it is confirmed.
#pragma once
#include <deque>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include "core/bytes.h"
#include "core/json.h"
#include "runtime/state.h"

namespace zino {
class World;
struct Obj;
struct Entity;

class Net {
 public:
  enum Role { Off, Host, Client };
  struct Player {
    int num = 0, peer = 0;        ///< peer 0 is this computer
    uint32_t token = 0, obj = 0;
    std::string name;
    int points = 0;
    Input input;
    Vec3 camPos, camDir{0, 0, -1};
    Hud hud;
    Rig rig;
    // --- where the player on another computer says to be
    Vec3 pos, vel;
    Quat rot;
    float facing = 0, vy = 0, gas = 0, steer = 0, age = 0, quiet = 0, off = 0;
    bool heard = false, ground = false, swim = false;
    std::vector<uint32_t> taps;
    uint32_t seq = 0, press = 0, fell = 0, ack = 0;
    uint32_t moves = 0, movesSeen = 0;  ///< how often the host put this player somewhere, and what they know of it
    // --- before the scripts ran, to notice when they move or push this player
    Vec3 was, wasVel, wasSpawn;
    Quat wasRot;
    bool put = false, pushed = false, turned = false, started = false;
    std::string sent;                   ///< their screen texts and camera, as last told
  };
  struct Packet { int to; std::string data; };  ///< to: a peer, or 0 for everybody

  explicit Net(World& w) : w_(w) {}
  /// mtu: most bytes in one message. budget: most messages at a time. rate: how often per second. most: players
  void start(Role r, const std::string& name, int mtu = 1100, int budget = 6, int rate = 20, int most = 8);
  void stop();
  bool on() const { return role != Off; }
  bool host() const { return role == Host; }
  bool client() const { return role == Client; }
  bool many() const { return players.size() > 1; }
  void receive(int peer, const uint8_t* data, size_t size);
  void left(int peer);
  std::vector<Packet> takePackets() { return std::exchange(out_, {}); }

  // ---- used by the world
  void sceneStarted();                   ///< at the end of play(): gives everybody a character
  void beforeScripts();
  void afterScripts();
  void before(float h);                  ///< client: moves everything to where the host says
  void capture();                        ///< client: remembers key presses and taps of this step
  void tick(float dt);                   ///< sends what is due
  bool drive(Obj& o, float h);           ///< moves a player of another computer; false when the engine should do it
  bool proxy(const Obj& o) const;        ///< client: shown here, simulated by the host
  Player* character(uint32_t obj) const; ///< the player with this character
  Player* playerOf(uint32_t obj) const;  ///< the same, also for things attached to a character
  Player* number(int n) const { for (auto& p : players) if (p->num == n) return p.get(); return nullptr; }
  Player* me() const { return number(num); }
  /// Something short that happens on the other screens too. player: only on this one's
  void event(const Json& e, const Player* player = nullptr);
  void gone(uint32_t obj);
  void askRestart() { presses_.push_back({++press_, "\n", 0}); }

  Role role = Off;
  int num = 0;                           ///< the player of this computer; 0 until the host has answered
  std::vector<std::unique_ptr<Player>> players;
  Hud everyone;                          ///< host: texts and camera for people who join later
  Rig everyoneRig;
  float silence = 0;                     ///< client: seconds since the host was last heard
  std::string notice;                    ///< "Mia joined"
  double noticeUntil = 0;
  uint32_t fell = 0;                     ///< client: how often the own player fell off the world

 private:
  struct Rep {  // host: what the others know about an object
    Vec3 p, s, p0, s0;
    Quat r, r0;
    uint64_t look = 0, look0 = 0;
    bool spawned = false, touched = false;
    int again = 0;
    float wait = 0, refresh = 0;
    uint32_t extra = 0;
  };
  struct Sample { float t; Vec3 p; Quat r; };
  struct Track { std::deque<Sample> at; Vec3 s{1, 1, 1}; bool scaled = false; uint8_t flags = 1; int8_t a = 0, b = 0; };
  struct Note { int to; bool more; std::string text; double sent; };
  struct Press { uint32_t seq; std::string key; uint32_t obj; };
  void hostTick(float dt);
  void clientTick();
  void readState(Reader& r);
  void readInput(Player& p, Reader& r);
  void readNotes(Reader& r);
  void join(int peer, uint32_t token, const std::string& name);
  void welcome(const Player& p);
  void giveCharacter(Player& p);
  void catchUp(Player& p);
  void handle(const Json& e);
  void note(int to, std::string text);
  void sendNotes(int& budget);
  void sendPlaces(int& budget, float dt);
  void adopt();
  const Entity* original(uint32_t id) const;
  Json lookOf(const Obj& o, bool place) const;
  uint64_t lookHash(const Obj& o, bool acted) const;
  bool dress(Entity& e, const Json& j, const Entity& base) const;  ///< true when the body has to be made again
  void act(Obj& o, const Json& j);
  uint32_t extraOf(const Obj& o) const;
  Json screenOf(const Hud& h, const Rig& r) const;
  void applyScreen(const Json& j);
  Json playerList() const;
  Json worldState() const;
  void applyWorld(const Json& j);
  void send(int to, Writer& w) { out_.push_back({to, std::move(w.b)}); }
  void tell(const std::string& text);

  World& w_;
  std::string name_;
  int mtu_ = 1100, budget_ = 6, rate_ = 15, most_ = 8;
  uint32_t epoch_ = 0, noteEpoch_ = 0, seq_ = 0, seen_ = 0, token_ = 0, press_ = 0, movesDone_ = 0, project_ = 0;
  double clock_ = 0;
  float acc_ = 0, stateWait_ = 0, delay_ = 0.12f, dayTo_ = -1;
  std::vector<Packet> out_;
  std::unordered_map<uint32_t, Rep> rep_;
  std::unordered_map<uint32_t, Track> tracks_;
  std::vector<uint32_t> goneOriginals_;
  std::deque<Note> notes_;               // host: not confirmed by everybody yet
  uint32_t first_ = 1;                   // number of the first of them
  uint32_t heardNote_ = 0;               // client: number of the last one handled
  std::string part_;                     // client: a long note still arriving
  std::deque<Press> presses_;
  std::vector<uint32_t> leaving_;
  std::string sentWorld_, sentPlayers_;
  size_t cursor_ = 0;
  Vec3 nudge_;
  float nudgeFor_ = 0;
};
}  // namespace zino
