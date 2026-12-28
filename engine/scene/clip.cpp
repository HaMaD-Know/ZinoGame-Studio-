#include "scene/clip.h"
#include <algorithm>
#include "scene/scene.h"

namespace zino {

static float ease(Clip::Ease e, float t) {
  switch (e) {
    case Clip::Linear: return t;
    case Clip::Hold: return 0;
    case Clip::In: return t * t * t;
    case Clip::Out: { float u = 1 - t; return 1 - u * u * u; }
    case Clip::Spring: return t >= 1 ? 1 : 1 - std::exp(-6 * t) * std::cos(t * 14);
    case Clip::Bounce: {
      const float n = 7.5625f, d = 2.75f;
      if (t < 1 / d) return n * t * t;
      if (t < 2 / d) { t -= 1.5f / d; return n * t * t + 0.75f; }
      if (t < 2.5f / d) { t -= 2.25f / d; return n * t * t + 0.9375f; }
      t -= 2.625f / d;
      return n * t * t + 0.984375f;
    }
    default: return t * t * (3 - 2 * t);
  }
}

Vec3 Clip::Track::at(float t, bool loop) const {
  if (keys.empty()) return prop == Scale ? Vec3(1) : Vec3();
  size_t n = keys.size(), k = 0;
  while (k < n && keys[k].t <= t) k++;
  if (!k) return keys[0].v;
  if (k == n) return keys[n - 1].v;
  const Key &a = keys[k - 1], &b = keys[k];
  float span = std::max(1e-5f, b.t - a.t), f = saturate((t - a.t) / span);
  if (a.ease != Flow) return a.v + (b.v - a.v) * ease(a.ease, f);
  // one smooth curve through all the keys; a loop that ends where it began also flows over the seam
  bool closed = loop && n > 2 && zino::length(keys[0].v - keys[n - 1].v) < 1e-3f;
  auto slope = [&](size_t i) {
    if (i > 0 && i < n - 1) return (keys[i + 1].v - keys[i - 1].v) / std::max(1e-5f, keys[i + 1].t - keys[i - 1].t);
    if (!closed) return Vec3();
    return (keys[1].v - keys[n - 2].v) / std::max(1e-5f, keys[1].t - keys[0].t + keys[n - 1].t - keys[n - 2].t);
  };
  float f2 = f * f, f3 = f2 * f;
  return a.v * (2 * f3 - 3 * f2 + 1) + slope(k - 1) * (span * (f3 - 2 * f2 + f)) + b.v * (3 * f2 - 2 * f3) + slope(k) * (span * (f3 - f2));
}

void Clip::read(const Json& j) {
  static const char* props[] = {"pos", "rot", "scale", "color", "glow", "opacity", "light", "event"};
  static const char* eases[] = {"smooth", "linear", "hold", "in", "out", "bounce", "spring", "flow"};
  *this = Clip();
  name = j["name"].str("");
  length = clamp(j["length"].num(1), 0.05f, 600.f);
  loop = j["loop"].boolean();
  for (auto& t : j["tracks"].items()) {
    Track k;
    k.to = t["to"].str("");
    k.bone = t["bone"].str("");
    int prop = -1;
    for (int i = 0; i < 8; i++) if (t["prop"].str() == props[i]) prop = i;
    if (prop < 0 || (!k.bone.empty() && prop > Rot)) continue;
    k.prop = Prop(prop);
    for (auto& q : t["keys"].items()) {
      Key e;
      e.t = q["t"].num(0);
      const Json& v = q["v"];
      if (k.prop == Event) e.text = v.str("");
      else if (k.prop == Color) e.v = colorOf(v, {1, 1, 1});
      else e.v = v.isArray() ? v.vec3() : Vec3(v.num(k.prop == Scale ? 1 : 0));
      if (!std::isfinite(e.t) || !finite(e.v)) continue;
      if (k.prop == Scale) for (int i = 0; i < 3; i++) if (std::fabs(e.v[i]) < 1e-3f) e.v[i] = 1e-3f;
      for (int i = 0; i < 8; i++) if (q["ease"].str("") == eases[i]) e.ease = Ease(i);
      k.keys.push_back(std::move(e));
    }
    std::stable_sort(k.keys.begin(), k.keys.end(), [](auto& a, auto& b) { return a.t < b.t; });
    if (!k.keys.empty()) tracks.push_back(std::move(k));
  }
}
}  // namespace zino
