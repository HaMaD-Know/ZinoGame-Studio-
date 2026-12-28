#include "runtime/recording.h"
#include "core/json.h"
#include "runtime/world.h"

namespace zino {

void Recording::pack(const Moment& m) {
  auto put16 = [&](float v) { int i = int(clamp(std::round(v), -32767.f, 32767.f)); data_.push_back(uint8_t(i & 255)); data_.push_back(uint8_t((i >> 8) & 255)); };
  auto put8 = [&](float v) { data_.push_back(uint8_t(int8_t(clamp(std::round(v), -127.f, 127.f)))); };
  for (int i = 0; i < 3; i++) put16(m.pos[i] * 20);  // 5 cm, up to 1.6 km from the middle
  Quat q = normalize(m.rot);
  float s = q.w < 0 ? -32767.f : 32767.f;            // w is always positive, so three numbers are enough
  put16(q.x * s);
  put16(q.y * s);
  put16(q.z * s);
  put16(m.speed * 100);
  put8(m.steer * 127);
  put8(m.nitro * 127);
  data_.push_back(uint8_t((m.drift + 1) | (m.level & 3) << 2 | (m.nitroOn ? 16 : 0) | (m.boost ? 32 : 0) | (m.braking ? 64 : 0)));
}

Moment Recording::get(size_t i) const {
  const uint8_t* d = &data_[i * kBytes];
  auto get16 = [&](int k) { return float(int16_t(uint16_t(d[k] | d[k + 1] << 8))); };
  Moment m;
  m.pos = Vec3(get16(0), get16(2), get16(4)) / 20;
  Vec3 v = Vec3(get16(6), get16(8), get16(10)) / 32767;
  m.rot = normalize(Quat{v.x, v.y, v.z, std::sqrt(std::max(0.f, 1 - dot(v, v)))});
  m.speed = get16(12) / 100;
  m.steer = float(int8_t(d[14])) / 127;
  m.nitro = float(int8_t(d[15])) / 127;
  m.drift = clamp(int(d[16] & 3) - 1, -1, 1);
  m.level = d[16] >> 2 & 3;
  m.nitroOn = d[16] & 16;
  m.boost = d[16] & 32;
  m.braking = d[16] & 64;
  return m;
}

Moment Recording::at(float seconds) const {
  size_t n = size();
  if (!n) return {};
  float x = clamp(seconds / kEvery, 0.f, float(n - 1));
  size_t i = std::min(size_t(x), n - 1), j = std::min(i + 1, n - 1);
  float t = x - float(i);
  Moment a = get(i), b = get(j);
  if (j == i) return a;
  if (length(b.pos - a.pos) > 12) return t < 0.5f ? a : b;  // the car was put back on the road: no gliding through the scenery
  Vec3 before = i ? get(i - 1).pos : a.pos * 2 - b.pos, after = j + 1 < n ? get(j + 1).pos : b.pos * 2 - a.pos;
  if (length(before - a.pos) > 12) before = a.pos * 2 - b.pos;
  if (length(after - b.pos) > 12) after = b.pos * 2 - a.pos;
  Moment m = t < 0.5f ? a : b;
  float t2 = t * t, t3 = t2 * t;
  m.pos = (a.pos * 2 + (b.pos - before) * t + (before * 2 - a.pos * 5 + b.pos * 4 - after) * t2 + (a.pos * 3 - before - b.pos * 3 + after) * t3) * 0.5f;
  m.rot = slerp(a.rot, b.rot, t);
  m.speed = lerp(a.speed, b.speed, t);
  m.steer = lerp(a.steer, b.steer, t);
  m.nitro = lerp(a.nitro, b.nitro, t);
  return m;
}

std::string Recording::text() const { return data_.empty() ? "" : "z1:" + base64Encode(data_.data(), data_.size()); }
bool Recording::read(const std::string& text) {
  data_.clear();
  if (text.rfind("z1:", 0) != 0) return false;
  data_ = base64Decode(std::string_view(text).substr(3));
  data_.resize(std::min(data_.size() / kBytes, kMost) * kBytes);
  return size() > 1;
}

void World::stepTape(Obj& o, float h) {
  Tape& t = *o.tape;
  if (t.on && t.step++ % Recording::kSteps == 0) {
    Trs w = worldTrs(o);
    Moment m;
    m.pos = w.p;
    m.rot = w.r;
    if (Ride* r = o.ride.get()) {
      m.speed = r->speed;
      m.steer = r->steer;
      m.nitro = r->nitro;
      m.drift = r->drift;
      m.level = r->level;
      m.nitroOn = r->nitroOn;
      m.boost = r->boost > 0;
      m.braking = r->braking;
    }
    t.rec.add(m);
  }
  if (!t.playing) return;
  t.at = clamp(t.at + h * t.speed, 0.f, t.play.seconds());
  if (o.ride) return;
  Moment m = t.play.at(t.at);
  setWorld(o, m.pos, m.rot);
}
void World::playTape(Obj& o, float from, float speed) {
  Tape& t = tape(o);
  if (t.play.size() < 2) return;
  bool jump = !t.playing || std::fabs(from - t.at) > 0.5f;
  t.playing = true;
  t.speed = clamp(speed, 0.f, 8.f);
  t.at = clamp(from, 0.f, t.play.seconds());
  if (!jump) return;
  Moment m = t.play.at(t.at);
  setWorld(o, m.pos, m.rot);
  o.prev = {o.e.pos, o.e.scale, o.e.rot};
  if (o.ride) { o.ride->s = -1; o.ride->marking[0] = o.ride->marking[1] = false; }
  if (o.e.id == playerId) rig.cut = true;
}

// ---------------------------------------------------------------- the online service, and typing
void World::ask(const std::string& what) {
  asking.set("type", "online");
  asking.set("do", what);
  if (onEvent) onEvent(asking);
  asking = Json::object();
}
void World::answer(const Json& fields) {
  for (auto& [k, v] : fields.fields()) online.set(k, v);
  if (playing) broadcast("online");
}
const Json& World::answered(const std::string& path) const {
  const Json* at = &online;
  for (size_t i = 0; i <= path.size();) {
    size_t e = std::min(path.find('.', i), path.size());
    std::string_view key = std::string_view(path).substr(i, e - i);
    if (at->isArray()) at = &at->at(!key.empty() && key[0] >= '0' && key[0] <= '9' ? size_t(atoi(std::string(key).c_str())) : size_t(-1));
    else at = &(*at)[key];
    i = e + 1;
  }
  return *at;
}
void World::typed(const std::string& text, bool done) {
  if (!typing.on) return;
  typing.text = text;
  if (done) typing.on = false;
}
}  // namespace zino
