#include "core/math.h"

namespace zino {
static uint32_t hashi(int x, int y, int z, uint32_t seed) {
  uint32_t h = uint32_t(x) * 374761393u + uint32_t(y) * 668265263u + uint32_t(z) * 2147483647u + seed * 1274126177u;
  h = (h ^ (h >> 13)) * 1274126177u;
  return h ^ (h >> 16);
}
static float fade(float t) { return t * t * t * (t * (t * 6 - 15) + 10); }

float noise2(float x, float y, uint32_t seed) {
  int xi = int(std::floor(x)), yi = int(std::floor(y));
  float fx = x - xi, fy = y - yi;
  auto g = [&](int ox, int oy) {
    float a = float(hashi(xi + ox, yi + oy, 0, seed) & 0xffff) * (2 * PI / 65536.f);
    return std::cos(a) * (fx - ox) + std::sin(a) * (fy - oy);
  };
  float u = fade(fx), v = fade(fy);
  return 1.5f * lerp(lerp(g(0, 0), g(1, 0), u), lerp(g(0, 1), g(1, 1), u), v);
}
float fbm2(float x, float y, int oct, uint32_t seed) {
  float s = 0, a = 0.5f;
  for (int i = 0; i < oct; i++) {
    s += a * noise2(x, y, seed + i);
    float nx = 1.6f * x + 1.2f * y;
    y = -1.2f * x + 1.6f * y;
    x = nx;
    a *= 0.5f;
  }
  return s;
}
float ridge2(float x, float y, int oct, uint32_t seed) {
  float s = 0, a = 0.5f, prev = 1;
  for (int i = 0; i < oct; i++) {
    float n = 1 - std::fabs(noise2(x, y, seed + i));
    n *= n;
    s += n * a * prev;
    prev = n;
    float nx = 1.6f * x + 1.2f * y;
    y = -1.2f * x + 1.6f * y;
    x = nx;
    a *= 0.5f;
  }
  return s;
}
float noise3(Vec3 p, uint32_t seed) {
  int xi = int(std::floor(p.x)), yi = int(std::floor(p.y)), zi = int(std::floor(p.z));
  Vec3 f(p.x - xi, p.y - yi, p.z - zi);
  auto g = [&](int ox, int oy, int oz) {
    uint32_t h = hashi(xi + ox, yi + oy, zi + oz, seed) & 15;
    float x = f.x - ox, y = f.y - oy, z = f.z - oz, u = h < 8 ? x : y, v = h < 4 ? y : (h == 12 || h == 14 ? x : z);
    return (h & 1 ? -u : u) + (h & 2 ? -v : v);
  };
  float u = fade(f.x), v = fade(f.y), w = fade(f.z);
  return lerp(lerp(lerp(g(0, 0, 0), g(1, 0, 0), u), lerp(g(0, 1, 0), g(1, 1, 0), u), v),
              lerp(lerp(g(0, 0, 1), g(1, 0, 1), u), lerp(g(0, 1, 1), g(1, 1, 1), u), v), w);
}
}  // namespace zino
