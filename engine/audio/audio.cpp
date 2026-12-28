#include "audio/audio.h"
#include <algorithm>
#include <cstring>

namespace zino {
namespace {
struct Noise { uint32_t s = 0x1234567; float operator()() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return float(int32_t(s)) / 2147483648.f; } };
float saw(float p) { return 2 * (p - std::floor(p)) - 1; }
float tri(float p) { return 4 * std::fabs(p - std::floor(p + 0.5f)) - 1; }
float sine(float p) { return std::sin(p * 2 * PI); }
float env(float t, float a, float d) { return t < a ? t / a : std::exp(-(t - a) / d); }
float hz(float n) { return 440 * std::pow(2.f, (n - 69) / 12); }

/// Renders `len` seconds of a sound described by f(t, dt).
template <class F> std::vector<float> render(int rate, float len, F f) {
  std::vector<float> o(size_t(len * float(rate)));
  float dt = 1.f / float(rate), peak = 1e-4f;
  for (size_t i = 0; i < o.size(); i++) { o[i] = f(float(i) * dt, dt); peak = std::max(peak, std::fabs(o[i])); }
  size_t fade = std::min(o.size(), size_t(rate / 200));
  for (size_t i = 0; i < fade; i++) o[o.size() - 1 - i] *= float(i) / float(fade);
  for (auto& v : o) v *= 0.8f / peak;
  return o;
}
/// Makes a noise loop seamless by cross-fading its end into its start.
void seamless(std::vector<float>& v, size_t n) {
  n = std::min(n, v.size() / 2);
  for (size_t i = 0; i < n; i++) { float k = float(i) / float(n); v[i] = v[i] * std::sqrt(k) + v[v.size() - n + i] * std::sqrt(1 - k); }
  v.resize(v.size() - n);
}
struct Filter {  // two-pole state variable filter
  float l = 0, b = 0;
  float low(float x, float f, float dt, float q = 0.8f) { float w = 2 * std::sin(PI * std::min(f, 9000.f) * dt); for (int i = 0; i < 2; i++) { l += w * 0.5f * b; float h = x - l - q * b; b += w * 0.5f * h; } return l; }
  float band(float x, float f, float dt, float q = 0.3f) { low(x, f, dt, q); return b; }
};

std::vector<float> effect(const std::string& n, int r, bool& ok) {
  Noise z;
  Filter f, g;
  float p = 0, q = 0;
  ok = true;
  if (n == "coin") return render(r, .45f, [&](float t, float dt) { float k = t < .07f ? hz(83) : hz(88); p += k * dt; return (sine(p) + .35f * sine(p * 2) + .15f * tri(p * 3)) * env(t, .002f, t < .07f ? .2f : .12f); });
  if (n == "jump") return render(r, .28f, [&](float t, float dt) { p += (260 + 900 * t + 1200 * t * t) * dt; return (tri(p) + .3f * sine(p * 2)) * env(t, .005f, .09f); });
  if (n == "laser") return render(r, .3f, [&](float t, float dt) { p += (1700 * std::exp(-t * 13) + 130) * dt; return (saw(p) * .6f + sine(p * .5f)) * env(t, .002f, .08f); });
  if (n == "explosion") return render(r, 1.8f, [&](float t, float dt) { p += (75 * std::exp(-t * 5) + 26) * dt; float x = f.low(z(), 3500 * std::exp(-t * 4) + 120, dt, 1); return std::tanh((x * 2.6f * env(t, .003f, .4f) + sine(p) * 1.4f * env(t, .004f, .35f)) * 1.8f); });
  if (n == "hit") return render(r, .22f, [&](float t, float dt) { p += (210 * std::exp(-t * 18) + 60) * dt; return sine(p) * env(t, .001f, .06f) + f.low(z(), 2600, dt) * env(t, .001f, .02f) * .8f; });
  if (n == "thud") return render(r, .3f, [&](float t, float dt) { p += (120 * std::exp(-t * 16) + 48) * dt; return sine(p) * env(t, .002f, .07f) + f.low(z(), 700, dt) * env(t, .001f, .03f) * .9f; });
  if (n == "step") return render(r, .13f, [&](float t, float dt) { return f.low(z(), 900 - 2500 * t, dt, 1) * env(t, .004f, .03f) + g.band(z(), 2600, dt) * env(t, .012f, .018f) * .3f; });
  if (n == "powerup") return render(r, .75f, [&](float t, float dt) { static const float s[] = {60, 64, 67, 72, 76, 79, 84}; int i = std::min(6, int(t / .075f)); p += hz(s[i] + 7) * dt; return (tri(p) * .7f + .4f * sine(p * 2)) * env(std::fmod(t, .075f) + (i == 6 ? t - .45f : 0), .003f, i == 6 ? .16f : .1f); });
  if (n == "win") return render(r, 1.7f, [&](float t, float dt) { static const float s[] = {67, 72, 76, 79, 76, 79, 84}; static const float at[] = {0, .13f, .26f, .39f, .60f, .73f, .86f}; float o = 0; for (int i = 0; i < 7; i++) if (t > at[i]) { float u = t - at[i], w = hz(s[i]) * u; o += (tri(w) * .6f + .4f * sine(w * 2) + .2f * saw(w * .5f)) * env(u, .004f, i == 6 ? .35f : .12f); } return o; });
  if (n == "lose") return render(r, 1.3f, [&](float t, float dt) { static const float s[] = {67, 65, 63, 58}; float o = 0; for (int i = 0; i < 4; i++) if (t > float(i) * .2f) { float u = t - float(i) * .2f; o += (tri(hz(s[i] - 5) * u + .02f * sine(5 * u)) + .3f * saw(hz(s[i] - 17) * u)) * env(u, .006f, i == 3 ? .3f : .12f); } return o; });
  if (n == "click") return render(r, .05f, [&](float t, float dt) { p += 1900 * dt; return sine(p) * env(t, .0005f, .007f) + z() * env(t, .0003f, .002f) * .5f; });
  if (n == "pop") return render(r, .12f, [&](float t, float dt) { p += (420 + 5200 * t) * dt; return sine(p) * env(t, .002f, .025f); });
  if (n == "whoosh") return render(r, .5f, [&](float t, float dt) { float b = std::sin(t / .5f * PI); return f.band(z(), 380 + 1900 * b, dt, .5f) * b * b; });
  if (n == "splash") return render(r, .9f, [&](float t, float dt) { return f.low(z(), 5200 * std::exp(-t * 3) + 300, dt, .9f) * env(t, .012f, .17f) + g.band(z(), 700 + 500 * std::sin(t * 40), dt, .15f) * env(t, .06f, .2f) * .4f; });
  if (n == "door") return render(r, .8f, [&](float t, float dt) { p += (95 + 30 * std::sin(t * 9)) * dt; return f.band(saw(p) + .4f * z(), 480 + 260 * std::sin(t * 7), dt, .25f) * std::sin(std::min(1.f, t / .7f) * PI) * .8f + (t > .62f ? sine(70 * t) * env(t - .62f, .002f, .05f) * 1.6f : 0); });
  if (n == "magic") return render(r, 1.1f, [&](float t, float dt) { float o = 0; for (int i = 0; i < 9; i++) { float at = float(i) * .055f; if (t > at) { float u = t - at; o += sine(hz(76 + float(i * 7 % 24)) * u) * env(u, .003f, .16f); } } return o; });
  if (n == "hurt") return render(r, .3f, [&](float t, float dt) { p += (480 * std::exp(-t * 6) + 90) * dt; return std::tanh((saw(p) + .3f * z()) * 1.4f) * env(t, .003f, .08f); });
  if (n == "bell") return render(r, 1.8f, [&](float t, float) { return sine(880 * t) * env(t, .002f, .5f) + .5f * sine(2427 * t) * env(t, .001f, .25f) + .3f * sine(4750 * t) * env(t, .001f, .1f); });
  if (n == "skid") return render(r, .45f, [&](float t, float dt) { p += (820 + 60 * std::sin(t * 60) + 40 * z()) * dt; return (f.band(z(), 1400, dt, .2f) + .35f * tri(p)) * std::sin(std::min(1.f, t / .45f) * PI); });
  if (n == "alarm") return render(r, 1, [&](float t, float dt) { p += (std::fmod(t, .5f) < .25f ? 880.f : 660.f) * dt; return tri(p) * .8f + .2f * saw(p); });
  if (n == "engine") {  // loop: whole number of cycles
    float len = 0.5f;
    return render(r, len, [&](float t, float) { float o = 0; for (int h = 1; h < 14; h++) o += sine(float(h) * 44 * t + float(h * h) * .13f) / std::pow(float(h), .8f) * (h % 2 ? 1.f : .7f); return std::tanh(o * .9f) * (0.85f + .15f * sine(22 * t)); });
  }
  auto loopNoise = [&](float len, auto fn) { auto v = render(r, len, fn); seamless(v, size_t(r / 2)); return v; };
  if (n == "wind") return loopNoise(7, [&](float t, float dt) { float a = .55f + .3f * std::sin(t * 1.3f) + .15f * std::sin(t * 3.1f + 1); return f.band(z(), 260 + 380 * a, dt, .35f) * a + .3f * g.low(z(), 200, dt); });
  if (n == "rain") return loopNoise(4, [&](float t, float dt) { q *= std::exp(-dt * 260); if (z() > 0.9988f) q = 1; return (z() - f.low(z(), 900, dt)) * .3f + g.band(z() * q, 2400, dt, .3f) * 1.4f; });
  if (n == "ocean") return loopNoise(8, [&](float t, float dt) { float a = .35f + .65f * std::pow(.5f + .5f * std::sin(t * 2 * PI / 7.5f), 2.f); return f.low(z(), 350 + 1700 * a, dt, 1) * a; });
  if (n == "fire") return loopNoise(4, [&](float t, float dt) { q *= std::exp(-dt * 420); if (z() > 0.9994f) q = 1; return f.low(z(), 320, dt, 1) * (.7f + .2f * std::sin(t * 5)) + z() * q * .9f; });
  if (n == "birds") return loopNoise(6, [&](float t, float dt) { float o = 0; for (int i = 0; i < 7; i++) { float at = .3f + float(i) * .78f + .2f * float(i % 3), u = t - at; if (u > 0 && u < .32f) { float w = 2600 + 420 * float(i * 5 % 4) + 700 * std::sin(u * 48 + float(i)); p += w * dt; o += sine(p) * std::sin(u / .32f * PI) * (.5f + .5f * std::sin(u * 90)); } } return o; });
  if (n == "crickets") return loopNoise(4, [&](float t, float) { float a = std::fmod(t, .5f); return a < .26f ? sine(4300 * t) * std::pow(std::fabs(std::sin(t * 2 * PI * 27)), 3.f) * std::sin(a / .26f * PI) : 0; });
  if (n == "hum") return render(r, 1, [&](float t, float) { return sine(60 * t) + .5f * sine(120 * t) + .25f * sine(181 * t + .1f * sine(3 * t)); });
  ok = false;
  return {};
}
enum Inst { Piano, Bell, Bass, Pluck, Strings, Flute, Drum, Chip };
const std::vector<std::string> kInst = {"piano", "bell", "bass", "pluck", "strings", "flute", "drum", "chip"};
struct Song { const char* name; float bpm; int root; bool minor; int chords[4]; int lead, pad, bass; float drums, density; int range; };
// chords are scale degrees
const Song kSongs[] = {
    {"adventure", 112, 62, false, {0, 4, 5, 3}, Pluck, Strings, Bass, .8f, .62f, 10},
    {"happy", 126, 60, false, {0, 3, 4, 3}, Chip, Piano, Bass, 1, .72f, 9},
    {"calm", 72, 57, false, {0, 5, 3, 4}, Piano, Strings, Bass, 0, .42f, 9},
    {"action", 146, 57, true, {0, 5, 6, 4}, Chip, Strings, Bass, 1.2f, .8f, 11},
    {"spooky", 82, 52, true, {0, 5, 0, 1}, Bell, Strings, Bass, .15f, .32f, 12},
    {"space", 90, 54, true, {0, 6, 5, 6}, Bell, Strings, Bass, .4f, .45f, 14},
};
uint32_t hash(uint32_t x) { x ^= x >> 16; x *= 0x45d9f3bu; x ^= x >> 16; x *= 0x45d9f3bu; return x ^ x >> 16; }
}  // namespace

const std::vector<std::string>& Audio::effectNames() {
  static const std::vector<std::string> v = {"coin", "jump", "laser", "explosion", "hit", "thud", "step", "powerup", "win", "lose", "click", "pop", "whoosh", "splash", "door", "magic", "hurt", "bell", "skid", "alarm", "engine", "hum", "wind", "rain", "ocean", "fire", "birds", "crickets"};
  return v;
}
const std::vector<std::string>& Audio::musicNames() { static const std::vector<std::string> v = [] { std::vector<std::string> r; for (auto& s : kSongs) r.push_back(s.name); return r; }(); return v; }
const std::vector<std::string>& Audio::instrumentNames() { return kInst; }

Audio::Audio(int rate) : rate_(rate) {
  static const int c[4] = {1557, 1617, 1491, 1422}, a[2] = {225, 556};
  for (int i = 0; i < 4; i++) comb_[i].assign(size_t(c[i] * rate / 44100), 0.f);
  for (int i = 0; i < 2; i++) all_[i].assign(size_t(a[i] * rate / 44100), 0.f);
}
const Audio::Sound* Audio::get(const std::string& n) {
  auto it = cache_.find(n);
  if (it != cache_.end()) return it->second.data.empty() ? nullptr : &it->second;
  bool ok;
  auto v = effect(n, rate_, ok);
  auto& s = cache_[n];
  s = {std::move(v), rate_};
  return ok ? &s : nullptr;
}
int Audio::start(Voice v, const std::string& name) {
  std::lock_guard<std::mutex> l(m_);
  v.s = get(name);
  if (!v.s) return 0;
  if (voices_.size() >= 48) voices_.erase(std::find_if(voices_.begin(), voices_.end(), [](auto& k) { return !k.loop; }) == voices_.end() ? voices_.begin() : std::find_if(voices_.begin(), voices_.end(), [](auto& k) { return !k.loop; }));
  v.id = nextId_++;
  v.vol = clamp(v.vol, 0.f, 4.f);
  v.pitch = clamp(v.pitch, 0.05f, 8.f);
  voices_.push_back(v);
  return v.id;
}
int Audio::play(const std::string& n, float vol, float pitch, bool loop) { Voice v; v.vol = vol; v.pitch = pitch; v.loop = loop; return start(v, n); }
int Audio::playAt(const std::string& n, Vec3 p, float range, float vol, float pitch, bool loop) { Voice v; v.vol = vol; v.pitch = pitch; v.loop = loop; v.at = p; v.range = std::max(0.1f, range); return start(v, n); }
void Audio::update(int h, float vol, float pitch, Vec3 p) { std::lock_guard<std::mutex> l(m_); for (auto& v : voices_) if (v.id == h) { v.vol = clamp(vol, 0.f, 4.f); v.pitch = clamp(pitch, 0.05f, 8.f); v.at = p; } }
void Audio::stop(int h) { std::lock_guard<std::mutex> l(m_); for (auto& v : voices_) if (v.id == h) v.stopping = true; }
void Audio::stopAll() { std::lock_guard<std::mutex> l(m_); for (auto& v : voices_) v.stopping = true; tones_.clear(); song_.clear(); }
void Audio::setMaster(float v) { std::lock_guard<std::mutex> l(m_); master_ = saturate(v); }
void Audio::setListener(Vec3 p, Vec3 r) { std::lock_guard<std::mutex> l(m_); ear_ = p; right_ = r; }
void Audio::addSample(const std::string& n, std::vector<float> d, int r) {
  std::lock_guard<std::mutex> l(m_);
  voices_.erase(std::remove_if(voices_.begin(), voices_.end(), [&](auto& v) { auto it = cache_.find(n); return it != cache_.end() && v.s == &it->second; }), voices_.end());
  cache_[n] = {std::move(d), std::max(1000, r)};
}
void Audio::note(int n, float sec, const std::string& inst, float vol) {
  std::lock_guard<std::mutex> l(m_);
  int k = Piano;
  for (size_t i = 0; i < kInst.size(); i++) if (kInst[i] == inst) k = int(i);
  if (tones_.size() < 64) tones_.push_back({hz(float(clamp(n, 0, 127))), 0, 0, 0, clamp(sec, 0.03f, 10.f), vol * 0.35f, 0, k});
}
void Audio::music(const std::string& n, float vol) {
  std::lock_guard<std::mutex> l(m_);
  songVol_ = vol;
  if (n == song_) return;
  song_ = n;
  step_ = 0;
  untilStep_ = 0;
}

void Audio::sequence(int frames) {
  const Song* s = nullptr;
  for (auto& k : kSongs) if (song_ == k.name) s = &k;
  if (!s) return;
  untilStep_ -= frames;
  if (untilStep_ > 0) return;
  untilStep_ += double(rate_) * 60 / s->bpm / 4;  // sixteenth notes
  static const int major[] = {0, 2, 4, 5, 7, 9, 11}, minor[] = {0, 2, 3, 5, 7, 8, 10};
  auto deg = [&](int d) { int o = int(std::floor(float(d) / 7)); return float(s->root + 12 * o + (s->minor ? minor : major)[d - o * 7]); };
  int st = step_++, bar = st / 16, beat = st % 16, chord = s->chords[bar % 4], section = bar / 8;
  float q = 60 / s->bpm;
  auto add = [&](float n, float len, float v, float pan, int inst) { if (tones_.size() < 64) tones_.push_back({hz(n), 0, 0, 0, len, v * songVol_, pan, inst}); };
  if (beat == 0) for (int i = 0; i < 3; i++) add(deg(chord + i * 2), q * 4.1f, .055f, float(i - 1) * .5f, s->pad);
  if (s->pad == Piano && beat == 8) for (int i = 0; i < 3; i++) add(deg(chord + i * 2), q * 2, .05f, float(i - 1) * .4f, s->pad);
  if (beat % 8 == 0 || (s->drums > .5f && beat % 4 == 2 && hash(uint32_t(bar * 16 + beat)) % 3)) add(deg(chord) - 24, q * (s->drums > .5f ? .45f : 1.8f), .16f, 0, s->bass);
  // melody: a two-bar motif that repeats with small changes, mostly on chord tones
  if (section % 4 != 0 || bar % 8 >= 2) {
    uint32_t h = hash(uint32_t((bar % 2) * 16 + beat) * 31 + uint32_t(section % 3) * 977 + uint32_t(s->root) * 7919);
    float want = s->density * (beat % 4 == 0 ? 1.f : beat % 2 == 0 ? .6f : .16f);
    if (float(h % 1000) / 1000 < want) {
      int d = chord + int(h >> 10) % s->range - 2;
      if (beat % 4 == 0) d = chord + (int(h >> 10) % 4) * 2;
      add(deg(d) + 12, q * (beat % 4 == 0 ? .9f : .45f), .085f, .18f, s->lead);
    }
  }
  if (s->drums > 0) {
    float v = s->drums;
    if (beat % 8 == 0 || (v > 1 && beat % 4 == 0)) add(24, .22f, .30f * std::min(1.f, v), 0, Drum);   // kick
    if (beat % 8 == 4 && v > .3f) add(60, .16f, .17f * v, .05f, Drum);                                  // snare
    if (beat % 2 == 0 && v > .3f) add(100, .05f, .045f * v * (beat % 4 ? 1 : .6f), -.25f, Drum);        // hat
  }
}

float Audio::tone(Tone& t) {
  float dt = 1.f / float(rate_), f = t.freq, x = 0, rel = saturate((t.len - t.t) / 0.05f);
  t.t += dt;
  t.phase += f * dt;
  t.phase2 += f * 1.005f * dt;
  if (t.phase > 64) t.phase -= 64;
  if (t.phase2 > 64) t.phase2 -= 64;
  float p = t.phase, u = t.t;
  switch (t.inst) {
    case Piano: x = (sine(p) + .5f * sine(p * 2) * std::exp(-u * 3) + .28f * sine(p * 3) * std::exp(-u * 5) + .12f * sine(p * 5) * std::exp(-u * 9)) * env(u, .003f, .55f + 60 / f); break;
    case Bell: x = (sine(p) + .6f * sine(p * 2.756f) * std::exp(-u * 4) + .3f * sine(p * 5.4f) * std::exp(-u * 8)) * env(u, .002f, .8f); break;
    case Bass: t.lp += (saw(p) * .7f + sine(p) - t.lp) * std::min(1.f, (500 + 1600 * std::exp(-u * 9)) * 6.28f * dt); x = t.lp * env(u, .004f, .6f); break;
    case Pluck: t.lp += (saw(p) + .5f * saw(t.phase2) - t.lp) * std::min(1.f, (900 + 6000 * std::exp(-u * 10)) * 6.28f * dt); x = t.lp * env(u, .003f, .22f); break;
    case Strings: t.lp += ((saw(p) + saw(t.phase2) + .5f * saw(p * .5f)) * .5f - t.lp) * std::min(1.f, 1500 * 6.28f * dt); x = t.lp * std::min(1.f, u / .35f) * saturate((t.len - u) / .4f); break;
    case Flute: x = (sine(p + .006f * sine(5 * u)) + .18f * sine(p * 2)) * std::min(1.f, u / .06f); break;
    case Chip: x = (t.phase - std::floor(t.phase) < .25f ? 1.f : -.33f) * .55f * env(u, .003f, .35f); break;
    case Drum: {
      t.noise ^= t.noise << 13; t.noise ^= t.noise >> 17; t.noise ^= t.noise << 5;
      float n = float(int32_t(t.noise)) / 2147483648.f;
      if (f < 60) x = sine((48 * u + 9 * (1 - std::exp(-u * 26)))) * env(u, .001f, .09f) * 1.6f + n * env(u, .0005f, .004f) * .4f;
      else if (f < 400) x = n * env(u, .001f, .055f) + sine(190 * u) * env(u, .001f, .04f);
      else { x = (n - t.lp) * env(u, .0005f, .018f); t.lp = n; }
      break;
    }
  }
  return x * t.vol * rel;
}

void Audio::mix(float* out, int frames) {
  std::lock_guard<std::mutex> lock(m_);
  std::memset(out, 0, size_t(frames) * 2 * sizeof(float));
  for (int done = 0; done < frames;) {
    int n = std::min(128, frames - done);
    float* o = out + done * 2;
    sequence(n);
    for (auto& v : voices_) {
      float vol = v.vol * 0.55f, pan = 0;
      if (v.range > 0) {
        Vec3 d = v.at - ear_;
        float dist = length(d), k = saturate(1 - dist / v.range);
        vol *= k * k * (1.f / (1 + dist * 0.06f));
        pan = dist > 0.3f ? clamp(dot(d, right_) / dist, -1.f, 1.f) * 0.75f : 0;
      }
      if (v.stopping) vol = 0;
      float tl = vol * std::sqrt(0.5f * (1 - pan)) * 1.414f, tr = vol * std::sqrt(0.5f * (1 + pan)) * 1.414f, l0 = v.l, r0 = v.r;
      if (v.pos == 0 && !v.loop) { l0 = tl; r0 = tr; }  // crisp attack
      double inc = double(v.pitch) * v.s->rate / rate_;
      const auto& s = v.s->data;
      for (int i = 0; i < n; i++) {
        size_t a = size_t(v.pos);
        if (a >= s.size()) { if (!v.loop) { v.stopping = true; v.l = v.r = tl = tr = 0; break; } v.pos = std::fmod(v.pos, double(s.size())); a = size_t(v.pos); }
        size_t b = a + 1 < s.size() ? a + 1 : v.loop ? 0 : a;
        float fr = float(v.pos - double(a)), x = s[a] + (s[b] - s[a]) * fr, k = float(i) / float(n);
        o[i * 2] += x * lerp(l0, tl, k);
        o[i * 2 + 1] += x * lerp(r0, tr, k);
        v.pos += inc;
      }
      v.l = tl;
      v.r = tr;
    }
    voices_.erase(std::remove_if(voices_.begin(), voices_.end(), [](auto& v) { return v.stopping && v.l == 0 && v.r == 0; }), voices_.end());
    for (auto& t : tones_)
      for (int i = 0; i < n && t.t < t.len; i++) { float x = tone(t); o[i * 2] += x * (1 - std::max(0.f, t.pan)); o[i * 2 + 1] += x * (1 + std::min(0.f, t.pan)); }
    tones_.erase(std::remove_if(tones_.begin(), tones_.end(), [](auto& t) { return t.t >= t.len; }), tones_.end());
    // a touch of room, then a soft limiter so loud moments never clip
    for (int i = 0; i < n; i++) {
      float in = (o[i * 2] + o[i * 2 + 1]) * 0.12f, wet = 0;
      for (int c = 0; c < 4; c++) {
        float& s = comb_[c][ci_[c]];
        wet += s;
        clp_[c] = s * 0.72f + clp_[c] * 0.28f;
        s = in + clp_[c] * 0.80f;
        if (++ci_[c] >= comb_[c].size()) ci_[c] = 0;
      }
      for (int c = 0; c < 2; c++) { float& s = all_[c][ai_[c]]; float y = s - wet * 0.5f; s = wet + y * 0.5f; wet = y; if (++ai_[c] >= all_[c].size()) ai_[c] = 0; }
      float l = (o[i * 2] + wet * 0.35f) * master_, r = (o[i * 2 + 1] - wet * 0.35f) * master_, peak = std::max(std::fabs(l), std::fabs(r));
      limit_ = std::min(limit_ + 1.f / float(rate_), 1.f);
      if (peak * limit_ > 0.95f) limit_ = 0.95f / peak;
      o[i * 2] = l * limit_;
      o[i * 2 + 1] = r * limit_;
    }
    done += n;
  }
}
}  // namespace zino
