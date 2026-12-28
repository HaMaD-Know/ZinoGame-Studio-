#include "scene/props.h"
#include <algorithm>
#include <functional>
#include <map>

namespace zino::props {

void Builder::paint(Vec3 c, float rough, float metal, float glow) {
  auto b = [](float v) { return uint32_t(clamp(std::sqrt(v), 0.f, 1.f) * 255 + 0.5f); };  // square root: dark colours keep their steps
  color_ = b(c.x) | b(c.y) << 8 | b(c.z) << 16 | 0xff000000u;
  uv_ = {std::floor(saturate(metal) * 15 + 0.5f) + clamp(rough, 0.03f, 0.98f), glow};
}
void Builder::quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, bool flip) {
  if (flip) std::swap(b, d);
  Vec3 n = normalize(cross(c - a, d - b));
  uint32_t k = m_.add(a, n, uv_, color_);
  m_.add(b, n, uv_, color_); m_.add(c, n, uv_, color_); m_.add(d, n, uv_, color_);
  m_.quad(k, k + 1, k + 2, k + 3);
}
void Builder::tri(Vec3 a, Vec3 b, Vec3 c, bool flip) {
  if (flip) std::swap(b, c);
  Vec3 n = normalize(cross(b - a, c - a));
  uint32_t k = m_.add(a, n, uv_, color_);
  m_.add(b, n, uv_, color_); m_.add(c, n, uv_, color_);
  m_.tri(k, k + 1, k + 2);
}
void Builder::box(Vec3 o, Vec3 x, Vec3 y, Vec3 z) {
  if (dot(cross(x, y), z) < 0) z = -z;
  auto face = [&](Vec3 n, Vec3 u, Vec3 v) { quad(o + n - u - v, o + n + u - v, o + n + u + v, o + n - u + v); };
  face(x, -z, y); face(-x, z, y); face(y, x, -z); face(-y, x, z); face(z, x, y); face(-z, -x, y);
}
void Builder::tube(Vec3 a, Vec3 b, float ra, float rb, int seg, bool caps) {
  Vec3 d = normalize(b - a), u = normalize(cross(d, std::fabs(d.y) > 0.9f ? Vec3(1, 0, 0) : Vec3(0, 1, 0))), v = cross(d, u);
  float slope = (ra - rb) / std::max(1e-4f, length(b - a));
  uint32_t k = uint32_t(m_.v.size());
  for (int i = 0; i <= seg; i++) {
    float t = 2 * PI * float(i) / float(seg);
    Vec3 r = u * std::cos(t) + v * std::sin(t), n = normalize(r + d * slope);
    m_.add(a + r * ra, n, uv_, color_);
    m_.add(b + r * rb, n, uv_, color_);
  }
  for (uint32_t i = 0; i < uint32_t(seg); i++) m_.quad(k + i * 2, k + i * 2 + 2, k + i * 2 + 3, k + i * 2 + 1);
  if (caps)
    for (int e = 0; e < 2; e++) {
      float r = e ? rb : ra;
      if (r < 1e-3f) continue;
      Vec3 c = e ? b : a, n = e ? d : -d;
      uint32_t q = m_.add(c, n, uv_, color_);
      for (int i = 0; i <= seg; i++) { float t = 2 * PI * float(i) / float(seg); m_.add(c + (u * std::cos(t) + v * std::sin(t)) * r, n, uv_, color_); }
      for (uint32_t i = 1; i <= uint32_t(seg); i++) { if (e) m_.tri(q, q + i, q + i + 1); else m_.tri(q, q + i + 1, q + i); }
    }
}
void Builder::lathe(Vec3 o, const std::vector<Vec2>& p, int seg, float squash) {
  uint32_t k = uint32_t(m_.v.size()), w = uint32_t(p.size());
  for (int i = 0; i <= seg; i++) {
    float t = 2 * PI * float(i) / float(seg), c = std::cos(t), s = std::sin(t);
    for (size_t j = 0; j < p.size(); j++) {
      Vec2 a = p[j ? j - 1 : 0], b = p[std::min(j + 1, p.size() - 1)];
      Vec2 n{b.y - a.y, a.x - b.x};
      m_.add(o + Vec3(c * p[j].x, p[j].y, s * p[j].x * squash), normalize(Vec3(c * n.x, n.y, s * n.x)), uv_, color_);
    }
  }
  for (uint32_t i = 0; i < uint32_t(seg); i++)
    for (uint32_t j = 0; j + 1 < w; j++) { uint32_t a = k + i * w + j, b = a + w; m_.quad(a, a + 1, b + 1, b); }
}
void Builder::ball(Vec3 at, Vec3 r, int seg, int rings) {
  uint32_t k = uint32_t(m_.v.size());
  for (int j = 0; j <= rings; j++)
    for (int i = 0; i <= seg; i++) {
      float a = PI * float(j) / float(rings), t = 2 * PI * float(i) / float(seg);
      Vec3 n{std::sin(a) * std::cos(t), std::cos(a), std::sin(a) * std::sin(t)};
      m_.add(at + n * r, normalize(n / r), uv_, color_);
    }
  uint32_t w = uint32_t(seg) + 1;
  for (uint32_t j = 0; j < uint32_t(rings); j++) for (uint32_t i = 0; i < uint32_t(seg); i++) { uint32_t a = k + j * w + i; m_.quad(a, a + 1, a + w + 1, a + w); }
}

// ---------------------------------------------------------------- the catalogue
namespace {
Vec3 hex(const char* s) { unsigned r, g, b; sscanf(s, "%2x%2x%2x", &r, &g, &b); return srgbToLinear(Vec3(float(r), float(g), float(b)) / 255.f); }
const Vec3 kSteel{0.32f, 0.33f, 0.35f}, kDark{0.02f, 0.02f, 0.024f}, kWhite{0.72f, 0.70f, 0.66f}, kBlack{0.012f, 0.012f, 0.014f}, kWood{0.20f, 0.11f, 0.05f};
const Vec3 kSand{0.62f, 0.40f, 0.20f}, kSandDark{0.42f, 0.24f, 0.11f};
using B = Builder;

void wheel(B& b, Vec3 at, float r, float w) {
  b.paint(kBlack, 0.85f);
  b.tube(at - Vec3(w / 2, 0, 0), at + Vec3(w / 2, 0, 0), r, r, 16);
  b.paint(kSteel, 0.4f, 0.7f);
  b.tube(at - Vec3(w / 2 + 0.02f, 0, 0), at + Vec3(w / 2 + 0.02f, 0, 0), r * 0.55f, r * 0.55f, 12);
}
/// A window in a wall that looks along `n`. lit: 0..1 chance decided by the caller.
void window(B& b, Vec3 mid, Vec3 u, float w, float h, Vec3 n, Vec3 frame, float glow, Vec3 glass = {0.03f, 0.05f, 0.06f}) {
  Vec3 y{0, 1, 0};
  b.paint(frame, 0.7f);
  b.box(mid + n * 0.03f, u * (w / 2 + 0.09f), y * (h / 2 + 0.09f), n * 0.05f);
  if (glow != 0) b.paint({1.f, 0.62f, 0.26f}, 0.3f, 0, glow); else b.paint(glass, 0.12f, 0.2f);
  b.quad(mid + n * 0.095f - u * (w / 2) - y * (h / 2), mid + n * 0.095f + u * (w / 2) - y * (h / 2), mid + n * 0.095f + u * (w / 2) + y * (h / 2), mid + n * 0.095f - u * (w / 2) + y * (h / 2), dot(cross(u, y), n) < 0);
}
void dome(B& b, Vec3 at, float r, int seg = 18) {
  std::vector<Vec2> p;
  for (int i = 0; i <= 9; i++) { float a = PI * 0.5f * float(i) / 9; p.push_back({r * (std::cos(a) + 0.10f * std::sin(a * 2)), r * 1.05f * std::sin(a)}); }
  p.push_back({r * 0.05f, r * 1.12f}); p.push_back({r * 0.09f, r * 1.22f}); p.push_back({r * 0.02f, r * 1.42f}); p.push_back({0, r * 1.5f});
  b.lathe(at, p, seg);
}
void chhatri(B& b, Vec3 at, float r, float h, Vec3 stone, Vec3 top) {
  b.paint(stone, 0.85f);
  b.lathe(at, {{r * 1.12f, 0}, {r * 1.12f, h * 0.10f}, {0, h * 0.10f}}, 8);
  for (int i = 0; i < 8; i++) { float a = 2 * PI * (float(i) + 0.5f) / 8; Vec3 c = at + Vec3(std::cos(a) * r * 0.9f, h * 0.1f, std::sin(a) * r * 0.9f); b.tube(c, c + Vec3(0, h * 0.72f, 0), r * 0.075f, r * 0.06f, 6, false); }
  b.lathe(at, {{r * 0.94f, h * 0.70f}, {r * 0.98f, h * 0.82f}, {r * 1.34f, h * 0.80f}, {r * 1.30f, h * 0.86f}, {r * 0.95f, h * 0.90f}, {r * 0.9f, h * 0.92f}}, 16);
  b.paint(top, 0.7f);
  dome(b, at + Vec3(0, h * 0.90f, 0), r * 0.9f, 16);
}
void crenels(B& b, Vec3 a, Vec3 d, Vec3 n, float len, float w) {  // pointed battlements along a wall top
  int k = std::max(1, int(len / (w * 1.5f)));
  Vec3 y{0, 1, 0};
  for (int i = 0; i < k; i++) {
    Vec3 c = a + d * (len * (float(i) + 0.5f) / float(k)), u = d * (w / 2), f = n * 0.22f;
    b.box(c + y * (w * 0.4f), u, y * (w * 0.4f), f);
    Vec3 t = c + y * (w * 1.25f), s = c + y * (w * 0.8f);
    b.tri(s - u + f, s + u + f, t + f, dot(cross(u, y), n) < 0); b.tri(s - u - f, s + u - f, t - f, dot(cross(u, y), n) > 0);
    b.quad(s - u - f, s - u + f, t + f, t - f, dot(cross(f, y), -d) > 0); b.quad(s + u - f, s + u + f, t + f, t - f, dot(cross(f, y), d) > 0);
  }
}

void streetlight(B& b, int v) {
  Vec3 pole = v == 2 ? Vec3(0.05f, 0.055f, 0.06f) : kSteel;
  b.paint(pole, 0.5f, 0.6f);
  b.tube({0, -0.3f, 0}, {0, 0.6f, 0}, 0.14f, 0.12f, 8);
  b.tube({0, 0.6f, 0}, {0, 7.2f, 0}, 0.085f, 0.06f, 8, false);
  Vec3 p{0, 7.2f, 0};
  for (int i = 1; i <= 5; i++) { float a = float(i) / 5 * PI / 2; Vec3 q{0, 7.2f + 0.8f * std::sin(a), -1.9f * (1 - std::cos(a))}; b.tube(p, q, 0.055f, 0.055f, 7, false); p = q; }
  b.box(p + Vec3(0, 0.02f, -0.35f), {0.15f, 0, 0}, {0, 0.06f, 0}, {0, 0, 0.42f});
  b.paint(v == 2 ? Vec3(0.75f, 0.88f, 1.f) : Vec3(1.f, 0.66f, 0.30f), 0.3f, 0, -26);
  b.box(p + Vec3(0, -0.05f, -0.38f), {0.11f, 0, 0}, {0, 0.02f, 0}, {0, 0, 0.32f});
}
void milestone(B& b, int) {
  b.paint(kWhite, 0.8f);
  b.box(-0.24f, -0.2f, -0.11f, 0.24f, 0.52f, 0.11f);
  b.paint({0.80f, 0.46f, 0.02f}, 0.7f);
  std::vector<Vec3> arc;
  for (int i = 0; i <= 10; i++) { float a = PI * float(i) / 10; arc.push_back({std::cos(a) * 0.24f, 0.52f + std::sin(a) * 0.24f, 0}); }
  for (int i = 0; i < 10; i++) {
    Vec3 f{0, 0, 0.11f}, c{0, 0.52f, 0};
    b.tri(c + f, arc[size_t(i)] + f, arc[size_t(i) + 1] + f); b.tri(c - f, arc[size_t(i) + 1] - f, arc[size_t(i)] - f);
    b.quad(arc[size_t(i)] + f, arc[size_t(i)] - f, arc[size_t(i) + 1] - f, arc[size_t(i) + 1] + f);
  }
  b.paint(kBlack, 0.6f);
  for (float s : {-1.f, 1.f}) { b.box({0, 0.34f, s * 0.112f}, {0.15f, 0, 0}, {0, 0.05f, 0}, {0, 0, 0.004f}); b.box({-0.03f, 0.18f, s * 0.112f}, {0.08f, 0, 0}, {0, 0.045f, 0}, {0, 0, 0.004f}); }
}
void chevron(B& b, int v) {  // 1: turn left, 2: turn right, seen from the front (-Z)
  float d = v == 2 ? -1.f : 1.f;
  b.paint(kSteel, 0.5f, 0.6f);
  for (float x : {-0.62f, 0.62f}) b.tube({x, -0.3f, 0.06f}, {x, 1.75f, 0.06f}, 0.04f, 0.04f, 7);
  b.paint({0.85f, 0.50f, 0.01f}, 0.5f, 0, -0.5f);
  b.box(-0.95f, 0.85f, -0.03f, 0.95f, 1.75f, 0.03f);
  b.paint(kBlack, 0.5f);
  for (int i = 0; i < 2; i++) {
    float x = (-0.42f + 0.62f * float(i)) * d;
    for (float s : {-1.f, 1.f}) b.quad({x - 0.16f * d, 1.3f + s * 0.38f, -0.035f}, {x + 0.10f * d, 1.3f + s * 0.38f, -0.035f}, {x + 0.36f * d, 1.3f, -0.035f}, {x + 0.10f * d, 1.3f, -0.035f}, s * d < 0);
  }
}
void tank(B& b, Vec3 at) { b.paint(kDark, 0.55f); b.lathe(at, {{0.62f, 0}, {0.64f, 0.2f}, {0.60f, 0.24f}, {0.64f, 0.5f}, {0.60f, 0.54f}, {0.64f, 0.8f}, {0.5f, 1.02f}, {0.22f, 1.1f}, {0.2f, 1.2f}, {0, 1.2f}}, 14); }
void house(B& b, int v) {
  static const char* walls[] = {"e9b44c", "5fa8a0", "e07a7a", "7d9fd3", "f1e3c6", "b8d08a"};
  Rng r(uint64_t(v) * 31 + 7);
  Vec3 wall = hex(walls[(v - 1) % 6]), trim = hex(v % 2 ? "f6efe0" : "8c4a2f");
  float w = r.range(3.2f, 4.6f), d = r.range(2.8f, 3.6f), h = 3.0f;
  int floors = 1 + v % 2 + (v % 5 == 3);
  b.paint(hex("6b6258"), 0.9f);
  b.box(-w - 0.2f, -1.2f, -d - 0.2f, w + 0.2f, 0.25f, d + 0.2f);
  for (int f = 0; f < floors; f++) {
    float y = 0.25f + h * float(f), k = f == 2 ? 0.6f : 1;
    b.paint(wall * (f % 2 ? 0.88f : 1.f), 0.85f);
    b.box(-w, y, -d, -w + 2 * w * k, y + h, d);
    b.paint(trim, 0.8f);
    b.box(-w - 0.45f, y + h - 0.12f, -d - 0.75f, -w + 2 * w * k + 0.45f, y + h + 0.06f, d + 0.45f);  // sun shade
    float x1 = -w + 2 * w * k;
    int n = std::max(2, int((x1 + w) / 2.1f));
    for (int i = 0; i < n; i++) {
      float x = lerp(-w, x1, (float(i) + 0.5f) / float(n));
      if (f == 0 && i == n / 2) {  // door with steps
        b.paint(hex("7a4a24"), 0.6f); b.box(x - 0.55f, y, -d - 0.05f, x + 0.55f, y + 2.15f, -d + 0.05f);
        b.paint(trim, 0.8f); b.box(x - 0.7f, y, -d - 0.03f, x - 0.55f, y + 2.3f, -d); b.box(x + 0.55f, y, -d - 0.03f, x + 0.7f, y + 2.3f, -d); b.box(x - 0.7f, y + 2.15f, -d - 0.03f, x + 0.7f, y + 2.3f, -d);
        b.paint(hex("9a8f80"), 0.9f); b.box(x - 0.9f, -0.6f, -d - 0.9f, x + 0.9f, 0.1f, -d - 0.2f);
      } else window(b, {x, y + 1.6f, -d}, {1, 0, 0}, 0.95f, 1.15f, {0, 0, -1}, trim, r.f() < 0.6f ? -5.f : 0.f);
    }
    for (float s : {-1.f, 1.f}) { if (s > 0 && k < 1) continue; for (float z : {-d * 0.5f, d * 0.5f}) window(b, {s < 0 ? -w : x1, y + 1.6f, z}, {0, 0, 1}, 0.9f, 1.1f, {s, 0, 0}, trim, r.f() < 0.4f ? -5.f : 0.f); }
  }
  float top = 0.25f + h * float(floors), xe = floors == 3 ? -w + 1.2f * w : w;
  b.paint(wall * 0.8f, 0.85f);
  for (auto [x0, z0, x1, z1] : std::initializer_list<std::array<float, 4>>{{-w, -d, xe, -d + 0.15f}, {-w, d - 0.15f, xe, d}, {-w, -d, -w + 0.15f, d}, {xe - 0.15f, -d, xe, d}}) b.box(x0, top + 0.05f, z0, x1, top + 0.75f, z1);
  tank(b, {-w + 1.1f, top + 0.05f, d - 1.1f});
  if (v % 2) { b.paint(kSteel, 0.5f, 0.6f); b.tube({w * 0.4f, top, 0.5f}, {w * 0.4f, top + 2.4f, 0.5f}, 0.03f, 0.03f, 5); for (int i = 0; i < 4; i++) b.box({w * 0.4f, top + 2.3f, 0.2f + 0.2f * float(i)}, {0.35f - 0.05f * float(i), 0, 0}, {0, 0.01f, 0}, {0, 0, 0.012f}); }
  if (v % 3 == 0) {  // washing on a line
    static const char* cloth[] = {"d9483b", "f2c230", "3a78c9", "e8e4da", "c24c93"};
    for (int i = 0; i < 5; i++) { b.paint(hex(cloth[i]), 0.95f); float x = -w * 0.3f + 0.62f * float(i); b.box({x, top + 1.25f, -d + 0.9f}, {0.24f, 0, 0}, {0, 0.36f, 0}, {0, 0, 0.012f}); }
    b.paint(kSteel, 0.6f); b.tube({-w * 0.3f - 0.5f, top, -d + 0.9f}, {-w * 0.3f - 0.5f, top + 1.65f, -d + 0.9f}, 0.025f, 0.025f, 5); b.tube({-w * 0.3f + 3, top, -d + 0.9f}, {-w * 0.3f + 3, top + 1.65f, -d + 0.9f}, 0.025f, 0.025f, 5);
  }
}
void bulbs(B& b, Vec3 a, Vec3 c, int n, float sag) {
  static const char* col[] = {"ffcf5a", "ff5a4a", "57d26a", "4aa8ff", "ff7ad0"};
  Vec3 last = a;
  for (int i = 1; i <= n; i++) {
    float t = float(i) / float(n);
    Vec3 p = lerp(a, c, t) - Vec3(0, sag * 4 * t * (1 - t), 0);
    b.paint(kBlack, 0.8f); b.tube(last, p, 0.012f, 0.012f, 3, false);
    if (i < n) { b.paint(hex(col[i % 5]), 0.4f, 0, 5); b.ball(p - Vec3(0, 0.07f, 0), Vec3(0.055f), 6, 4); }
    last = p;
  }
}
void shop(B& b, int v) {  // roadside stall
  static const char* walls[] = {"2f8f83", "d2562f", "3568a8", "c79a2b"}; static const char* cloth[][2] = {{"d6362e", "f3ead8"}, {"2c7fb8", "f3ead8"}, {"e9a21d", "8c2b1f"}, {"2e9e55", "f3ead8"}};
  Vec3 w = hex(walls[(v - 1) % 4]);
  b.paint(hex("8a8073"), 0.9f); b.box(-2.9f, -1.f, -2.6f, 2.9f, 0.12f, 1.8f);
  b.paint(w, 0.75f);
  b.box(-2.5f, 0.12f, 1.4f, 2.5f, 2.9f, 1.6f); b.box(-2.5f, 0.12f, -0.6f, -2.35f, 2.9f, 1.6f); b.box(2.35f, 0.12f, -0.6f, 2.5f, 2.9f, 1.6f);
  b.box(-2.6f, 2.85f, -0.8f, 2.6f, 3.0f, 1.7f);
  b.paint(hex("7b4f2a"), 0.7f); b.box(-2.0f, 0.12f, -0.75f, 1.0f, 1.02f, -0.2f);
  b.paint(hex("c9b08a"), 0.5f); b.box(-2.1f, 1.02f, -0.85f, 1.1f, 1.09f, -0.1f);
  for (int i = 0; i < 10; i++) {  // striped cloth in front
    b.paint(hex(cloth[(v - 1) % 4][i % 2]), 0.95f);
    float x = -2.6f + 0.52f * float(i);
    b.quad({x, 2.95f, -0.75f}, {x + 0.52f, 2.95f, -0.75f}, {x + 0.52f, 2.35f, -2.3f}, {x, 2.35f, -2.3f}, true);
    b.quad({x, 2.93f, -0.75f}, {x + 0.52f, 2.93f, -0.75f}, {x + 0.52f, 2.33f, -2.3f}, {x, 2.33f, -2.3f});
    b.quad({x, 2.35f, -2.3f}, {x + 0.52f, 2.35f, -2.3f}, {x + 0.52f, 2.12f, -2.33f}, {x, 2.12f, -2.33f}, true);
    b.quad({x, 2.35f, -2.3f}, {x + 0.52f, 2.35f, -2.3f}, {x + 0.52f, 2.12f, -2.33f}, {x, 2.12f, -2.33f});
  }
  b.paint(hex("6d4a2e"), 0.8f); for (float x : {-2.5f, 2.5f}) b.tube({x, 0, -2.25f}, {x, 2.4f, -2.25f}, 0.045f, 0.04f, 6);
  b.paint(hex(v % 2 ? "fbe9b0" : "7ee0d2"), 0.4f, 0, -2.2f); b.box(-1.9f, 3.05f, -0.9f, 1.9f, 3.8f, -0.8f);
  b.paint(hex("7d1f1a"), 0.5f);
  for (int i = 0; i < 7; i++) b.box({-1.45f + 0.48f * float(i), 3.42f, -0.915f}, {i % 3 == 1 ? 0.06f : 0.16f, 0, 0}, {0, 0.2f - 0.03f * float(i % 2), 0}, {0, 0, 0.02f});
  b.paint(kSteel, 0.3f, 0.9f);  // kettles and jars
  for (int i = 0; i < 3; i++) b.lathe({-1.7f + 0.55f * float(i), 1.09f, -0.5f}, {{0.16f, 0}, {0.19f, 0.12f}, {0.13f, 0.24f}, {0.05f, 0.27f}, {0, 0.32f}}, 10);
  for (int i = 0; i < 5; i++) { static const char* jar[] = {"e2a33a", "a33f1d", "5d8c3a", "d8c49a", "b5461f"}; b.paint(hex(jar[i]), 0.3f); b.tube({-2.0f + 0.42f * float(i), 1.9f, 1.25f}, {-2.0f + 0.42f * float(i), 2.2f, 1.25f}, 0.12f, 0.12f, 8); }
  b.paint(hex("5d3b20"), 0.8f); b.box(-2.3f, 1.84f, 1.05f, 2.3f, 1.9f, 1.42f);
  b.paint(hex(v % 2 ? "c23b2c" : "2b6fb5"), 0.6f);  // benches
  b.box(1.4f, 0.45f, -2.1f, 2.4f, 0.52f, -1.75f); for (float x : {1.5f, 2.3f}) b.box(x - 0.03f, 0.1f, -2.05f, x + 0.03f, 0.45f, -1.8f);
  b.paint({1, 0.72f, 0.36f}, 0.4f, 0, -16); b.ball({-0.8f, 2.35f, -0.4f}, Vec3(0.07f), 8, 5); b.ball({1.4f, 2.35f, -0.4f}, Vec3(0.07f), 8, 5);
  bulbs(b, {-2.6f, 2.5f, -2.3f}, {2.6f, 2.5f, -2.3f}, 11, 0.28f);
}
void truck(B& b, int v) {  // a hand-painted lorry
  static const char* cab[] = {"d9571e", "e0a418", "2c7a4b", "b3261e"}; static const char* body[] = {"8f1d1a", "2a4f8f", "c9541f", "1f6b5c"};
  Vec3 c = hex(cab[(v - 1) % 4]), g = hex(body[(v - 1) % 4]), y = hex("f0b429");
  for (float x : {-1.0f, 1.0f}) { wheel(b, {x, 0.52f, -2.6f}, 0.52f, 0.3f); wheel(b, {x, 0.52f, 1.5f}, 0.52f, 0.42f); wheel(b, {x, 0.52f, 2.7f}, 0.52f, 0.42f); }
  b.paint(kDark, 0.7f); b.box(-1.0f, 0.65f, -3.6f, 1.0f, 0.95f, 3.7f);
  b.paint(c, 0.45f); b.box(-1.2f, 0.75f, -3.7f, 1.2f, 1.65f, -1.75f);
  b.box(-1.15f, 1.65f, -3.35f, 1.15f, 2.75f, -1.75f);
  b.paint(y, 0.5f); b.box(-1.28f, 2.75f, -3.75f, 1.28f, 3.25f, -1.7f); b.box(-1.24f, 1.55f, -3.74f, 1.24f, 1.67f, -1.74f);
  b.paint({0.02f, 0.03f, 0.04f}, 0.08f, 0.2f); b.quad({1.02f, 1.75f, -3.36f}, {-1.02f, 1.75f, -3.36f}, {-1.02f, 2.62f, -3.36f}, {1.02f, 2.62f, -3.36f});
  for (float s : {-1.f, 1.f}) b.quad({s * 1.16f, 1.78f, -3.1f}, {s * 1.16f, 1.78f, -2.2f}, {s * 1.16f, 2.55f, -2.2f}, {s * 1.16f, 2.55f, -3.1f}, s > 0);
  b.paint(kSteel, 0.3f, 0.9f); b.box(-1.25f, 0.5f, -3.85f, 1.25f, 0.8f, -3.7f); b.box(-0.6f, 0.95f, -3.74f, 0.6f, 1.45f, -3.7f);
  b.paint({1, 0.9f, 0.7f}, 0.2f, 0, -14); for (float x : {-0.92f, 0.92f}) b.tube({x, 1.18f, -3.7f}, {x, 1.18f, -3.77f}, 0.16f, 0.16f, 12);
  b.paint(g, 0.6f); b.box(-1.3f, 0.98f, -1.55f, 1.3f, 2.9f, 3.8f);
  for (int i = 0; i < 6; i++)  // painted panels
    for (float s : {-1.f, 1.f}) {
      static const char* pan[] = {"f0b429", "2f9e8f", "e8e0c8", "d9482b", "3f74c4", "e98fb0"};
      float z = -1.1f + 0.86f * float(i);
      b.paint(hex(pan[(i + v) % 6]), 0.6f); b.box({s * 1.31f, 1.95f, z}, {0.012f, 0, 0}, {0, 0.62f, 0}, {0, 0, 0.34f});
      b.paint(hex(pan[(i + v + 2) % 6]), 0.6f); b.box({s * 1.32f, 1.95f, z}, {0.012f, 0, 0}, normalize(Vec3(0, 1, 1)) * 0.24f, normalize(Vec3(0, -1, 1)) * 0.24f);
    }
  b.paint(y, 0.5f); b.box(-1.34f, 2.85f, -1.6f, 1.34f, 2.98f, 3.85f); b.box(-1.34f, 0.95f, -1.6f, 1.34f, 1.07f, 3.85f);
  b.paint(hex("c8a067"), 0.95f); b.ball({0, 2.95f, 1.1f}, {1.15f, 0.55f, 2.5f}, 14, 8);
  b.paint(hex("f0b429"), 0.5f); b.box({0, 1.95f, 3.82f}, {1.0f, 0, 0}, {0, 0.6f, 0}, {0, 0, 0.012f});
  b.paint(hex("8f1d1a"), 0.5f); for (int i = 0; i < 6; i++) b.box({-0.75f + 0.3f * float(i), 2.1f, 3.84f}, {i % 2 ? 0.05f : 0.1f, 0, 0}, {0, 0.13f, 0}, {0, 0, 0.012f}); b.box({0, 1.68f, 3.84f}, {0.7f, 0, 0}, {0, 0.05f, 0}, {0, 0, 0.012f});
  b.paint({0.8f, 0.01f, 0.01f}, 0.3f, 0, -5); for (float x : {-1.05f, 1.05f}) b.box({x, 0.85f, 3.82f}, {0.12f, 0, 0}, {0, 0.07f, 0}, {0, 0, 0.02f});
}
void rickshaw(B& b, int v) {
  Vec3 y = hex("f2b705"), g = hex(v == 2 ? "1c1c1c" : "1f8a3b");
  wheel(b, {0, 0.24f, -1.05f}, 0.24f, 0.11f); for (float x : {-0.55f, 0.55f}) wheel(b, {x, 0.24f, 0.85f}, 0.24f, 0.12f);
  b.paint(g, 0.45f); b.box(-0.66f, 0.30f, -0.35f, 0.66f, 0.42f, 1.25f); b.box(-0.68f, 0.40f, 0.15f, 0.68f, 0.95f, 1.28f);
  b.quad({-0.30f, 0.30f, -1.25f}, {0.30f, 0.30f, -1.25f}, {0.42f, 1.0f, -1.0f}, {-0.42f, 1.0f, -1.0f}, true);
  b.quad({-0.30f, 0.30f, -1.25f}, {-0.42f, 1.0f, -1.0f}, {-0.66f, 0.95f, -0.35f}, {-0.66f, 0.30f, -0.35f}, true); b.quad({0.30f, 0.30f, -1.25f}, {0.42f, 1.0f, -1.0f}, {0.66f, 0.95f, -0.35f}, {0.66f, 0.30f, -0.35f});
  b.paint({0.03f, 0.05f, 0.06f}, 0.08f, 0.2f); b.quad({-0.44f, 1.02f, -1.0f}, {0.44f, 1.02f, -1.0f}, {0.50f, 1.62f, -0.72f}, {-0.50f, 1.62f, -0.72f}, true);
  b.paint(y, 0.6f);
  b.quad({-0.62f, 1.62f, -0.78f}, {0.62f, 1.62f, -0.78f}, {0.68f, 1.78f, 0.2f}, {-0.68f, 1.78f, 0.2f}, true); b.quad({-0.68f, 1.78f, 0.2f}, {0.68f, 1.78f, 0.2f}, {0.66f, 1.62f, 1.25f}, {-0.66f, 1.62f, 1.25f}, true);
  b.quad({-0.66f, 1.62f, 1.25f}, {0.66f, 1.62f, 1.25f}, {0.66f, 0.95f, 1.28f}, {-0.66f, 0.95f, 1.28f}, true);
  for (float s : {-1.f, 1.f}) { b.quad({s * 0.68f, 1.76f, 0.35f}, {s * 0.66f, 1.62f, 1.25f}, {s * 0.68f, 0.95f, 1.27f}, {s * 0.68f, 0.95f, 0.45f}, s < 0); b.tube({s * 0.62f, 0.95f, -0.38f}, {s * 0.60f, 1.66f, -0.70f}, 0.025f, 0.025f, 5); b.quad({s * 0.62f, 1.62f, -0.78f}, {s * 0.68f, 1.78f, 0.2f}, {s * 0.68f, 1.62f, 0.2f}, {s * 0.62f, 1.5f, -0.78f}, s < 0); }
  b.paint(kBlack, 0.8f); b.quad({-0.60f, 1.61f, -0.76f}, {0.60f, 1.61f, -0.76f}, {0.64f, 1.74f, 0.2f}, {-0.64f, 1.74f, 0.2f}); b.quad({-0.64f, 1.74f, 0.2f}, {0.64f, 1.74f, 0.2f}, {0.62f, 1.6f, 1.22f}, {-0.62f, 1.6f, 1.22f}); b.box(-0.58f, 0.95f, 0.5f, 0.58f, 1.35f, 1.15f); b.box(-0.2f, 0.42f, -0.35f, 0.2f, 0.85f, 0.05f);
  b.paint({1, 0.9f, 0.7f}, 0.2f, 0, -10); b.tube({0, 0.78f, -1.12f}, {0, 0.76f, -1.2f}, 0.11f, 0.11f, 10);
  b.paint({0.8f, 0.01f, 0.01f}, 0.3f, 0, -4); for (float x : {-0.55f, 0.55f}) b.box({x, 0.72f, 1.29f}, {0.05f, 0, 0}, {0, 0.06f, 0}, {0, 0, 0.01f});
}
void temple(B& b, int v) {
  Vec3 w = hex(v == 2 ? "c97b4a" : "f3ead9"), a = hex("e2682a"), gold = hex("e0a82e");
  b.paint(hex("9a8a76"), 0.9f); for (int i = 0; i < 4; i++) b.box(-5.f + 0.4f * float(i), -1.5f + 0.35f * float(i), -6.f + 0.4f * float(i), 5.f - 0.4f * float(i), 0.35f * float(i + 1), 5.f - 0.4f * float(i));
  b.paint(w, 0.8f); b.box(-2.6f, 1.4f, -0.6f, 2.6f, 5.2f, 3.4f);
  b.paint(a, 0.7f); b.box(-2.85f, 5.2f, -0.85f, 2.85f, 5.5f, 3.65f); b.box(-2.72f, 1.4f, -0.72f, 2.72f, 1.75f, 3.52f);
  std::vector<Vec2> tower;  // the curved spire
  for (int i = 0; i <= 14; i++) { float t = float(i) / 14; tower.push_back({2.75f * std::pow(1 - t * 0.93f, 0.62f) * (i % 2 ? 0.93f : 1.f), 5.5f + 7.2f * t}); }
  b.paint(w * 0.96f, 0.8f); b.lathe({0, 0, 1.4f}, tower, 8);
  for (int k = 0; k < 4; k++) { float an = PI / 2 * float(k) + PI / 4; std::vector<Vec2> s; for (int i = 0; i <= 8; i++) { float t = float(i) / 8; s.push_back({0.85f * std::pow(1 - t * 0.95f, 0.6f), 5.5f + 3.6f * t}); } b.lathe(Vec3(std::cos(an) * 2.3f, 0, 1.4f + std::sin(an) * 1.8f), s, 8); }
  b.paint(gold, 0.25f, 1); b.lathe({0, 12.5f, 1.4f}, {{0.7f, 0}, {0.95f, 0.18f}, {0.7f, 0.4f}, {0.3f, 0.5f}, {0.46f, 0.8f}, {0.34f, 1.1f}, {0.1f, 1.25f}, {0, 1.7f}}, 14);
  b.paint(w, 0.8f); for (float x : {-2.2f, -0.8f, 0.8f, 2.2f}) for (float z : {-4.2f, -1.6f}) b.tube({x, 1.4f, z}, {x, 4.2f, z}, 0.2f, 0.17f, 10);
  b.box(-2.7f, 4.2f, -4.7f, 2.7f, 4.55f, -0.6f); b.paint(a, 0.7f); b.box(-2.85f, 4.55f, -4.85f, 2.85f, 4.75f, -0.6f); b.lathe({0, 4.7f, -2.7f}, {{2.2f, 0}, {1.9f, 0.5f}, {1.2f, 1.1f}, {0.4f, 1.6f}, {0, 1.9f}}, 8);
  b.paint(hex("5b2b14"), 0.6f); b.box(-0.7f, 1.4f, -0.66f, 0.7f, 3.9f, -0.58f); b.paint({1, 0.6f, 0.22f}, 0.5f, 0, -6); b.box(-0.45f, 1.5f, -0.7f, 0.45f, 3.5f, -0.65f);
  b.paint(kSteel, 0.4f, 0.8f); b.tube({0, 13.8f, 1.4f}, {0, 16.6f, 1.4f}, 0.04f, 0.03f, 6);
  b.paint(hex("ff6a13"), 0.8f); b.tri({0, 16.5f, 1.4f}, {0, 15.6f, 1.4f}, {1.5f, 16.0f, 1.55f}); b.tri({0, 16.5f, 1.4f}, {1.5f, 16.0f, 1.55f}, {0, 15.6f, 1.4f});
}
void fort(B& b, int v) {  // 1: wall 16 m wide, 2: round tower, 3: gate
  auto bands = [&](float x0, float x1, float z) { b.paint(kSandDark, 0.92f); for (float y : {2.2f, 6.4f}) b.box(x0, y, z - 0.12f, x1, y + 0.28f, z); };
  if (v == 1) {
    b.paint(kSand, 0.92f);
    b.quad({-8, -3, -1.6f}, {8, -3, -1.6f}, {8, 9, -0.9f}, {-8, 9, -0.9f}, true); b.quad({-8, -3, 1.4f}, {8, -3, 1.4f}, {8, 9, 0.9f}, {-8, 9, 0.9f}); b.quad({-8, 9, -0.9f}, {8, 9, -0.9f}, {8, 9, 0.9f}, {-8, 9, 0.9f}, true);
    b.quad({-8, -3, 1.4f}, {-8, -3, -1.6f}, {-8, 9, -0.9f}, {-8, 9, 0.9f}, true); b.quad({8, -3, 1.4f}, {8, -3, -1.6f}, {8, 9, -0.9f}, {8, 9, 0.9f});
    bands(-8, 8, -1.1f);
    b.paint(kSand * 1.08f, 0.92f); crenels(b, {-8, 9, -0.65f}, {1, 0, 0}, {0, 0, -1}, 16, 0.85f);
    b.paint({0.05f, 0.03f, 0.02f}, 1); for (int i = 0; i < 5; i++) b.box({-6.4f + 3.2f * float(i), 7.6f, -1.02f}, {0.13f, 0, 0}, {0, 0.5f, 0}, {0, 0, 0.1f});
  } else if (v == 2) {
    b.paint(kSand, 0.92f);
    b.lathe({0, -3, 0}, {{5.0f, 0}, {4.5f, 5}, {4.2f, 13.5f}, {4.9f, 14.6f}, {4.9f, 15.4f}, {0, 15.4f}}, 24);
    b.paint(kSandDark, 0.92f); b.lathe({0, 0, 0}, {{4.45f, 3.0f}, {4.72f, 3.1f}, {4.72f, 3.4f}, {4.4f, 3.5f}}, 24); b.lathe({0, 0, 0}, {{4.3f, 8.0f}, {4.55f, 8.1f}, {4.55f, 8.4f}, {4.28f, 8.5f}}, 24);
    b.paint(kSand * 1.08f, 0.92f);
    for (int i = 0; i < 16; i++) { float a = 2 * PI * float(i) / 16; Vec3 n{std::cos(a), 0, std::sin(a)}, t{-n.z, 0, n.x}; crenels(b, n * 4.6f + Vec3(0, 12.4f, 0) - t * 0.7f, t, n, 1.4f, 0.95f); }
    chhatri(b, {0, 12.4f, 0}, 2.4f, 4.2f, kSand * 1.05f, hex("d9b48a"));
    for (int k = 0; k < 8; k++) { float a = 2 * PI * float(k) / 8; b.paint({0.05f, 0.03f, 0.02f}, 1); b.box(Vec3(std::cos(a) * 4.35f, 10.2f, std::sin(a) * 4.35f), Vec3(-std::sin(a), 0, std::cos(a)) * 0.35f, {0, 0.7f, 0}, Vec3(std::cos(a), 0, std::sin(a)) * 0.1f); }
  } else {  // the gate spans a road along Z, 17 m clear
    for (float s : {-1.f, 1.f}) {
      b.paint(kSand, 0.92f); b.box({s * 11.6f, 5.5f, 0}, {2.9f, 0, 0}, {0, 8.5f, 0}, {0, 0, 2.6f});
      b.paint(kSandDark, 0.92f); for (float y : {3.f, 8.f, 12.6f}) b.box({s * 11.6f, y, 0}, {3.05f, 0, 0}, {0, 0.18f, 0}, {0, 0, 2.75f});
      for (float z : {-2.62f, 2.62f}) { b.paint({0.09f, 0.05f, 0.03f}, 0.95f); b.box({s * 11.6f, 5.6f, z}, {0.9f, 0, 0}, {0, 1.5f, 0}, {0, 0, 0.06f}); b.paint({1, 0.55f, 0.2f}, 0.5f, 0, -5); b.box({s * 11.6f, 10.2f, z}, {0.45f, 0, 0}, {0, 0.8f, 0}, {0, 0, 0.06f}); }
      chhatri(b, {s * 11.6f, 14, 0}, 2.1f, 4.4f, kSand * 1.05f, hex("e6cda6"));
    }
    const int n = 14;  // a scalloped arch between the towers
    auto at = [&](int i) { float t = float(i) / n, a = PI * t; return Vec3(-std::cos(a) * 8.75f, 5.2f + 3.6f * std::pow(std::sin(a), 0.7f) + (i % 2 ? 0.22f : 0.f), 0); };
    for (int i = 0; i < n; i++) {
      Vec3 p = at(i), q = at(i + 1), z{0, 0, 1.7f}, tp{p.x, 12.4f, 0}, tq{q.x, 12.4f, 0};
      b.paint(kSand * 1.04f, 0.92f); b.quad(p - z, tp - z, tq - z, q - z); b.quad(p + z, q + z, tq + z, tp + z); b.quad(p - z, q - z, q + z, p + z); b.quad(tp - z, tp + z, tq + z, tq - z);
      b.paint(hex("b5402a"), 0.8f); Vec3 u{0, 0.5f, 0}; b.quad(p - z * 1.02f, p + u - z * 1.02f, q + u - z * 1.02f, q - z * 1.02f); b.quad(p + z * 1.02f, q + z * 1.02f, q + u + z * 1.02f, p + u + z * 1.02f);
    }
    b.paint(kSandDark, 0.92f); b.box(-8.8f, 11.2f, -1.9f, 8.8f, 11.6f, 1.9f);
    b.paint(kSand * 1.08f, 0.92f); crenels(b, {-8.7f, 12.4f, -1.4f}, {1, 0, 0}, {0, 0, -1}, 17.4f, 1.0f); crenels(b, {-8.7f, 12.4f, 1.4f}, {1, 0, 0}, {0, 0, 1}, 17.4f, 1.0f);
    for (float x : {-4.2f, 0.f, 4.2f}) chhatri(b, {x, 12.4f, 0}, 1.0f, 2.3f, kSand * 1.05f, hex("e6cda6"));
  }
}
void palace(B& b, int v) {
  Vec3 w = hex(v == 2 ? "e8a07a" : "e9c48f"), l = hex("f7e7cf");
  Rng r(uint64_t(v) * 13 + 5);
  b.paint(w * 0.8f, 0.9f); b.box(-14, -3, -7, 14, 1.2f, 7);
  for (int f = 0; f < 3; f++) {
    float hx = 13.f - 2.6f * float(f), hz = 6.2f - 1.0f * float(f), y = 1.2f + 4.4f * float(f);
    b.paint(w * (f % 2 ? 0.94f : 1.f), 0.9f); b.box(-hx, y, -hz, hx, y + 4.4f, hz);
    b.paint(l, 0.85f); b.box(-hx - 0.35f, y + 4.0f, -hz - 0.6f, hx + 0.35f, y + 4.22f, hz + 0.6f);
    int n = int(hx * 2 / 2.2f);
    for (int i = 0; i < n; i++) for (float s : {-1.f, 1.f}) {
      float x = -hx + (float(i) + 0.5f) * hx * 2 / float(n);
      b.paint(l, 0.85f); b.box({x, y + 1.9f, s * (hz + 0.05f)}, {0.78f, 0, 0}, {0, 1.45f, 0}, {0, 0, 0.09f});
      bool lit = r.f() < 0.55f;
      b.paint(lit ? Vec3(1, 0.58f, 0.22f) : Vec3(0.10f, 0.055f, 0.03f), 0.8f, 0, lit ? -4.5f : 0.f); b.box({x, y + 1.7f, s * (hz + 0.12f)}, {0.5f, 0, 0}, {0, 1.0f, 0}, {0, 0, 0.05f});
      b.lathe({x, y + 2.7f, s * (hz + 0.12f)}, {{0.5f, 0}, {0.36f, 0.3f}, {0, 0.55f}}, 8, 0.1f);
    }
    for (float x : {-1.f, 1.f}) for (float z : {-1.f, 1.f}) chhatri(b, {x * (hx - 1.1f), y + 4.4f, z * (hz - 1.1f)}, 0.95f, 2.4f, l, hex("e07b45"));
  }
  b.paint(l, 0.6f); b.lathe({0, 14.4f, 0}, {{3.1f, 0}, {3.1f, 1.2f}, {3.4f, 1.3f}, {3.2f, 1.6f}}, 20); b.paint(hex("e07b45"), 0.6f); dome(b, {0, 16, 0}, 3.1f, 22);
}
void tower(B& b, int v) {  // city blocks that light up at night
  Rng r(uint64_t(v) * 97 + 11);
  static const char* wall[] = {"6d7480", "8b7a6b", "4f5b6b", "a08a78", "5d6470", "7a6a78"};
  Vec3 w = hex(wall[(v - 1) % 6]) * 0.75f;
  float hx = r.range(6, 9), hz = r.range(6, 8.5f), fh = 3.4f;
  int floors = 6 + int(r.next() % 7) + (v % 3 == 0 ? 8 : 0);
  float y0 = 4.2f, top = y0 + fh * float(floors);
  b.paint(w, 0.8f); b.box(-hx, -2, -hz, hx, top, hz);
  for (int f = 0; f <= floors; f += v % 2 ? 1 : 3) { b.paint(w * 1.25f, 0.8f); b.box(-hx - 0.18f, y0 + fh * float(f) - 0.25f, -hz - 0.18f, hx + 0.18f, y0 + fh * float(f) + 0.1f, hz + 0.18f); }
  static const char* lit[] = {"ffc27a", "ffe2b0", "bfe3ff", "ffb35c", "fff0d0"};
  for (int side = 0; side < 4; side++) {
    Vec3 n = side == 0 ? Vec3(0, 0, -1) : side == 1 ? Vec3(0, 0, 1) : side == 2 ? Vec3(-1, 0, 0) : Vec3(1, 0, 0), u = side < 2 ? Vec3(1, 0, 0) : Vec3(0, 0, 1);
    float half = side < 2 ? hx : hz, deep = side < 2 ? hz : hx;
    int k = int(half * 2 / 2.3f);
    for (int f = 0; f < floors; f++) {
      bool whole = r.f() < 0.12f;
      for (int i = 0; i < k; i++) {
        Vec3 c = n * (deep + 0.03f) + u * (-half + (float(i) + 0.5f) * half * 2 / float(k)) + Vec3(0, y0 + fh * float(f) + 1.75f, 0);
        bool on = whole || r.f() < 0.42f;
        b.paint(on ? hex(lit[r.next() % 5]) : Vec3(0.02f, 0.03f, 0.045f), on ? 0.5f : 0.08f, on ? 0 : 0.3f, on ? -r.range(1.2f, 4.5f) : 0);
        Vec3 a = u * 0.78f, q{0, 0.95f, 0};
        b.quad(c - a - q, c + a - q, c + a + q, c - a + q, dot(cross(a, q), n) < 0);
      }
    }
    // shops at street level, each with its own colour
    static const char* neon[] = {"ff2e88", "27e0ff", "ffd21f", "7dff5a", "ff6a2b", "a06bff"};
    for (int i = 0; i < 3; i++) {
      Vec3 c = n * (deep + 0.06f) + u * (-half + (float(i) + 0.5f) * half * 2 / 3), a = u * (half / 3 - 0.35f);
      b.paint(hex("ffdca8"), 0.4f, 0, -2.4f); b.quad(c - a + Vec3(0, 0.3f, 0), c + a + Vec3(0, 0.3f, 0), c + a + Vec3(0, 2.6f, 0), c - a + Vec3(0, 2.6f, 0), dot(cross(a, Vec3(0, 1, 0)), n) < 0);
      b.paint(hex(neon[(i + side + v) % 6]), 0.4f, 0, -7); b.box(c + n * 0.15f + Vec3(0, 3.3f, 0), a, {0, 0.38f, 0}, n * 0.12f);
      b.paint(kDark, 0.6f); b.box(c + n * 0.12f + Vec3(0, 3.3f, 0), a * 1.04f, {0, 0.47f, 0}, n * 0.1f);
    }
  }
  b.paint(w * 0.9f, 0.85f); b.box(-hx * 0.4f, top, -hz * 0.4f, hx * 0.3f, top + 3, hz * 0.4f);
  tank(b, {hx * 0.6f, top, hz * 0.5f}); tank(b, {hx * 0.6f, top, -hz * 0.4f});
  b.paint(kSteel, 0.5f, 0.7f); b.tube({-hx * 0.2f, top + 3, 0}, {-hx * 0.2f, top + 9, 0}, 0.09f, 0.04f, 6); b.paint({1, 0.03f, 0.02f}, 0.4f, 0, 12); b.ball({-hx * 0.2f, top + 9.1f, 0}, Vec3(0.18f), 8, 5);
  if (v % 2 == 0) { b.paint(hex(v % 4 ? "ff2e88" : "27e0ff"), 0.4f, 0, -9); for (float s : {-1.f, 1.f}) b.box({s * (hx + 0.12f), (top + y0) / 2, -hz - 0.12f}, {0.07f, 0, 0}, {0, (top - y0) / 2, 0}, {0, 0, 0.07f}); }
}
void billboard(B& b, int v) {
  static const char* bg[] = {"f4c21a", "d6322e", "1f6fc2", "1c9a63", "e86f1c", "7a3fb0"}; static const char* fg[] = {"b3201c", "fff1c9", "ffe04a", "fff6e0", "fff0d0", "ffd84a"};
  b.paint(kSteel, 0.5f, 0.6f); for (float x : {-2.6f, 2.6f}) { b.tube({x, -1.5f, 0.3f}, {x, 3.4f, 0.3f}, 0.13f, 0.12f, 8); b.tube({x, 0, 1.8f}, {x, 4.6f, 0.4f}, 0.06f, 0.06f, 6); }
  b.paint(kDark, 0.7f); b.box(-4.2f, 3.1f, 0.02f, 4.2f, 6.9f, 0.25f);
  b.paint(hex(bg[(v - 1) % 6]), 0.6f, 0, -0.9f); b.quad({4.05f, 3.25f, 0}, {-4.05f, 3.25f, 0}, {-4.05f, 6.75f, 0}, {4.05f, 6.75f, 0});
  b.paint(hex(fg[(v - 1) % 6]), 0.6f, 0, -0.9f); b.quad({3.7f, 3.45f, -0.01f}, {-3.7f, 3.45f, -0.01f}, {-3.7f, 3.75f, -0.01f}, {3.7f, 3.75f, -0.01f});
  b.paint(kSteel, 0.5f, 0.7f); for (float x : {-2.8f, 0.f, 2.8f}) { b.tube({x, 6.9f, 0}, {x, 7.2f, -1.0f}, 0.03f, 0.03f, 5); b.paint({1, 0.85f, 0.6f}, 0.3f, 0, -14); b.box({x, 7.15f, -1.05f}, {0.22f, 0, 0}, {0, 0.05f, 0}, {0, 0, 0.1f}); b.paint(kSteel, 0.5f, 0.7f); }
}
void cone(B& b, int) {
  b.paint(kBlack, 0.8f); b.box(-0.24f, 0, -0.24f, 0.24f, 0.05f, 0.24f);
  b.paint(hex("ff5a14"), 0.55f); b.tube({0, 0.05f, 0}, {0, 0.36f, 0}, 0.17f, 0.105f, 14, false); b.tube({0, 0.52f, 0}, {0, 0.74f, 0}, 0.068f, 0.025f, 14);
  b.paint({0.85f, 0.85f, 0.82f}, 0.4f); b.tube({0, 0.36f, 0}, {0, 0.52f, 0}, 0.105f, 0.068f, 14, false);
}
void barrel(B& b, int v) {
  Vec3 c = hex(v == 2 ? "2a64a8" : v == 3 ? "d8a020" : "c8321f");
  b.paint(c, 0.45f, 0.2f); b.lathe({0, 0, 0}, {{0, 0}, {0.29f, 0}, {0.30f, 0.29f}, {0.32f, 0.31f}, {0.30f, 0.33f}, {0.30f, 0.57f}, {0.32f, 0.59f}, {0.30f, 0.61f}, {0.29f, 0.90f}, {0.26f, 0.90f}, {0.25f, 0.87f}, {0, 0.87f}}, 18);
  b.paint(kWhite, 0.6f); b.lathe({0, 0, 0}, {{0.303f, 0.36f}, {0.303f, 0.54f}}, 18);
}
void hay(B& b, int) {
  b.paint(hex("d9ac4c"), 0.98f); b.box(-0.6f, 0, -0.35f, 0.6f, 0.62f, 0.35f);
  b.paint(hex("9c6a2a"), 0.95f); for (float x : {-0.28f, 0.28f}) b.box(x - 0.02f, -0.005f, -0.36f, x + 0.02f, 0.63f, 0.36f);
}
void tyres(B& b, int v) {
  for (int i = 0; i < 4; i++) { b.paint(i % 2 == v % 2 ? Vec3(0.55f, 0.03f, 0.03f) : i % 2 ? Vec3(0.6f, 0.58f, 0.54f) : kBlack, 0.85f); b.lathe({0, 0.22f * float(i), 0}, {{0.18f, 0.02f}, {0.30f, 0}, {0.36f, 0.05f}, {0.37f, 0.11f}, {0.36f, 0.17f}, {0.30f, 0.22f}, {0.18f, 0.20f}}, 16); }
}
void flags(B& b, int v) {
  static const char* c[] = {"ff7a18", "f4efe2", "1b8f3a", "e3262b", "ffd021", "1f7ae0"};
  b.paint(kSteel, 0.4f, 0.7f); b.tube({0, -0.4f, 0}, {0, 6.2f, 0}, 0.05f, 0.035f, 7);
  for (int i = 0; i < 6; i++) {  // a tall feather flag, bent by the wind
    float y0 = 2.2f + 0.66f * float(i), y1 = y0 + 0.66f, w0 = 0.95f - 0.02f * float(i), w1 = i == 5 ? 0.35f : w0;
    b.paint(hex(c[(size_t(5 - i) / 2 + size_t(v - 1) * 3) % 6]), 0.9f);
    Vec3 p0{0.05f, y0, 0}, p1{0.05f, y1, 0}, m0{0.05f + w0 * 0.5f, y0, 0.12f}, m1{0.05f + w1 * 0.5f, y1, 0.12f}, e0{0.05f + w0, y0, -0.05f}, e1{0.05f + w1, y1, -0.05f};
    for (bool f : {false, true}) { b.quad(p0, m0, m1, p1, f); b.quad(m0, e0, e1, m1, f); }
  }
}
void bunting(B& b, int) {  // two poles 18 m apart with little flags across the road (along X)
  static const char* c[] = {"ff7a18", "f8f2e4", "1b8f3a", "ffd021", "e3262b", "1f7ae0"};
  b.paint(hex("6b4a2c"), 0.85f); for (float x : {-9.6f, 9.6f}) b.tube({x, -1, 0}, {x, 7.4f, 0}, 0.09f, 0.07f, 7);
  Vec3 last{-9.6f, 7.2f, 0};
  for (int i = 1; i <= 26; i++) {
    float t = float(i) / 26; Vec3 p{lerp(-9.6f, 9.6f, t), 7.2f - 1.0f * 4 * t * (1 - t), 0};
    b.paint(kDark, 0.8f); b.tube(last, p, 0.012f, 0.012f, 3, false);
    b.paint(hex(c[i % 6]), 0.9f); Vec3 m = (last + p) * 0.5f + Vec3(0, -0.62f, 0.05f); b.tri(last, m, p); b.tri(last, p, m);
    last = p;
  }
}
void pole(B& b, int) {  // electricity
  b.paint(hex("8a8378"), 0.9f); b.tube({0, -0.5f, 0}, {0, 8.6f, 0}, 0.17f, 0.11f, 8);
  b.paint(kSteel, 0.6f, 0.5f); for (float y : {7.5f, 8.2f}) { b.box({0, y, 0}, {1.0f, 0, 0}, {0, 0.05f, 0}, {0, 0, 0.05f}); b.paint(hex("6b3a22"), 0.3f); for (float x : {-0.9f, -0.45f, 0.45f, 0.9f}) b.tube({x, y + 0.05f, 0}, {x, y + 0.25f, 0}, 0.05f, 0.035f, 7); b.paint(kSteel, 0.6f, 0.5f); }
  b.paint(hex("7d8790"), 0.6f, 0.3f); b.tube({0.32f, 5.6f, 0}, {0.32f, 6.5f, 0}, 0.24f, 0.24f, 12);
}
void teabush(B& b, int v) {
  Rng r(uint64_t(v) * 7 + 1);
  for (int i = 0; i < 9; i++) { b.paint(Vec3(0.055f, 0.16f, 0.028f) * r.range(0.8f, 1.35f), 0.75f); b.ball({-3.f + 0.75f * float(i) + r.range(-0.1f, 0.1f), 0.38f, r.range(-0.1f, 0.1f)}, {r.range(0.5f, 0.62f), r.range(0.44f, 0.56f), r.range(0.5f, 0.62f)}, 9, 6); }
}
void camel(B& b, int) {
  Vec3 c = hex("c08a4e"); b.paint(c, 0.95f);
  b.ball({0, 1.55f, 0.1f}, {0.42f, 0.46f, 0.85f}, 14, 9); b.ball({0, 2.0f, 0.1f}, {0.26f, 0.34f, 0.38f}, 12, 7);
  for (float x : {-0.24f, 0.24f}) for (float z : {-0.5f, 0.68f}) { b.tube({x, 1.4f, z}, {x, 0.72f, z + 0.04f}, 0.14f, 0.075f, 8, false); b.tube({x, 0.74f, z + 0.04f}, {x, 0.05f, z}, 0.07f, 0.055f, 7, false); b.ball({x, 0.05f, z - 0.03f}, {0.09f, 0.05f, 0.12f}, 8, 4); }
  Vec3 p{0, 1.6f, -0.65f}; for (Vec3 q : {Vec3(0, 1.5f, -1.05f), Vec3(0, 1.75f, -1.35f), Vec3(0, 2.2f, -1.48f)}) { b.tube(p, q, 0.17f, 0.14f, 9, false); b.ball(q, Vec3(0.14f), 8, 5); p = q; }
  b.ball({0, 2.32f, -1.66f}, {0.12f, 0.13f, 0.27f}, 10, 6); b.tube({0, 1.6f, 0.92f}, {0, 0.95f, 1.02f}, 0.03f, 0.025f, 5);
  b.paint(hex("b3241f"), 0.9f); b.box({0, 2.02f, 0.1f}, {0.45f, 0, 0}, {0, 0.22f, 0}, {0, 0, 0.36f}); b.paint(hex("f0b429"), 0.9f); b.box({0, 1.82f, 0.1f}, {0.47f, 0, 0}, {0, 0.05f, 0}, {0, 0, 0.38f});
}
void cow(B& b, int v) {
  b.paint(hex(v == 2 ? "7a5236" : "ece4d6"), 0.9f);
  b.ball({0, 0.98f, 0.05f}, {0.34f, 0.36f, 0.78f}, 14, 9); b.ball({0, 1.30f, -0.42f}, {0.18f, 0.20f, 0.24f}, 10, 6);
  for (float x : {-0.2f, 0.2f}) for (float z : {-0.5f, 0.6f}) b.tube({x, 0.85f, z}, {x, 0, z}, 0.09f, 0.055f, 7, false);
  b.tube({0, 1.12f, -0.6f}, {0, 1.38f, -1.0f}, 0.19f, 0.13f, 9, false); b.ball({0, 1.36f, -1.15f}, {0.13f, 0.14f, 0.26f}, 10, 6);
  for (float s : {-1.f, 1.f}) { b.ball({s * 0.2f, 1.42f, -0.98f}, {0.12f, 0.04f, 0.05f}, 7, 4); b.paint(hex("3a332c"), 0.5f); b.tube({s * 0.08f, 1.48f, -1.02f}, {s * 0.2f, 1.74f, -1.0f}, 0.03f, 0.008f, 6); b.paint(hex(v == 2 ? "7a5236" : "ece4d6"), 0.9f); }
  b.tube({0, 1.15f, 0.8f}, {0.05f, 0.5f, 0.88f}, 0.025f, 0.02f, 5); b.paint(hex("ff8a1f"), 0.9f); b.lathe({0, 1.12f, -0.66f}, {{0.22f, 0}, {0.25f, 0.05f}, {0.22f, 0.1f}}, 12);
}
void person(B& b, Vec3 at, int k, float arms) {
  static const char* top[] = {"e4572e", "f3a712", "2e86ab", "a23b72", "3bb273", "f0e6d2", "d1345b", "5c6bc0", "ffcf33", "e07a5f"}; static const char* low[] = {"2b2d42", "f0e6d2", "3d405b", "6d4c41"}; static const char* skin[] = {"8d5a35", "a56b43", "6f4427", "b97a50"};
  b.paint(hex(low[k % 4]), 0.9f); b.tube(at + Vec3(-0.09f, 0, 0), at + Vec3(-0.09f, 0.82f, 0), 0.075f, 0.09f, 5, false); b.tube(at + Vec3(0.09f, 0, 0), at + Vec3(0.09f, 0.82f, 0), 0.075f, 0.09f, 5, false);
  b.paint(hex(top[k % 10]), 0.9f); b.tube(at + Vec3(0, 0.78f, 0), at + Vec3(0, 1.38f, 0), 0.17f, 0.2f, 7);
  for (float s : {-1.f, 1.f}) b.tube(at + Vec3(s * 0.2f, 1.33f, 0), at + Vec3(s * (0.24f + 0.22f * arms), 1.33f + (arms > 0.4f ? 0.5f : -0.5f), -0.12f), 0.05f, 0.045f, 5, false);
  b.paint(hex(skin[(k / 3) % 4]), 0.8f); b.ball(at + Vec3(0, 1.56f, 0), {0.105f, 0.13f, 0.115f}, 8, 6);
  b.paint(kBlack, 0.9f); b.ball(at + Vec3(0, 1.62f, 0.025f), {0.11f, 0.10f, 0.11f}, 7, 4);
}
void crowd(B& b, int v) { Rng r(uint64_t(v) * 51 + 3); for (int i = 0; i < 9; i++) person(b, {-3.2f + 0.8f * float(i) + r.range(-0.15f, 0.15f), 0, r.range(-0.5f, 0.5f)}, int(r.next() % 97), r.f()); }
void stand(B& b, int v) {  // seats full of people
  Rng r(uint64_t(v) * 19 + 1);
  for (int s = 0; s < 6; s++) {
    b.paint(hex(s % 2 ? "9aa2ab" : "828a94"), 0.85f); float z = 1.2f * float(s), y = 0.75f + 0.62f * float(s); b.box(-9, -1, z, 9, y, z + 1.2f);
    for (int i = 0; i < 20; i++) if (r.f() < 0.82f) person(b, {-8.5f + 0.89f * float(i) + r.range(-0.1f, 0.1f), y, z + 0.5f}, int(r.next() % 97), r.f());
  }
  b.paint(hex("5b6570"), 0.5f, 0.5f); for (float x : {-9.f, -3.f, 3.f, 9.f}) { b.tube({x, 0, 7.4f}, {x, 8.2f, 7.4f}, 0.12f, 0.12f, 7); b.tube({x, 8.2f, 7.4f}, {x, 7.4f, -0.6f}, 0.09f, 0.09f, 6); }
  for (int i = 0; i < 12; i++) { static const char* c[] = {"ff7a18", "f6f0e2", "1b8f3a"}; b.paint(hex(c[i % 3]), 0.7f); float x = -9.3f + 1.55f * float(i); for (bool f : {false, true}) b.quad({x, 8.3f, 7.6f}, {x + 1.55f, 8.3f, 7.6f}, {x + 1.55f, 7.4f, -1.2f}, {x, 7.4f, -1.2f}, f); }
}
void chai(B& b, int) {  // a glass of tea: the nitro of the road
  b.paint({0.75f, 0.80f, 0.80f}, 0.08f, 0.3f); b.lathe({0, -0.5f, 0}, {{0, 0}, {0.27f, 0}, {0.29f, 0.05f}, {0.28f, 0.10f}, {0.30f, 0.5f}, {0.37f, 1.0f}, {0.33f, 1.0f}, {0.31f, 0.82f}}, 20);
  b.paint({0.52f, 0.20f, 0.05f}, 0.25f, 0, 0.8f); b.lathe({0, -0.5f, 0}, {{0.285f, 0.10f}, {0.305f, 0.5f}, {0.335f, 0.80f}, {0, 0.80f}}, 20);
  b.paint({0.72f, 0.42f, 0.18f}, 0.6f, 0, 0.5f); b.lathe({0, -0.5f, 0}, {{0.33f, 0.805f}, {0.26f, 0.83f}, {0.22f, 0.805f}}, 20);
}
void gantry(B& b, int) {  // start and finish: 19 m wide, across X
  for (float s : {-1.f, 1.f}) for (float z : {-0.5f, 0.5f}) for (float d : {-0.5f, 0.5f}) { b.paint({0.55f, 0.56f, 0.58f}, 0.35f, 0.8f); b.tube({s * 9.6f + d, -0.5f, z}, {s * 9.6f + d, 7.8f, z}, 0.07f, 0.07f, 6); }
  for (float s : {-1.f, 1.f}) for (int i = 0; i < 8; i++) { float y = float(i), k = i % 2 ? 1.f : -1.f; for (float z : {-0.5f, 0.5f}) b.tube({s * 9.6f - 0.5f * k, y, z}, {s * 9.6f + 0.5f * k, y + 1, z}, 0.04f, 0.04f, 5, false); }
  b.paint(hex("1b1d24"), 0.5f); b.box(-10.2f, 6.0f, -0.55f, 10.2f, 8.0f, 0.55f);
  for (int i = 0; i < 34; i++) for (int j = 0; j < 2; j++) for (float s : {-1.f, 1.f}) {
    b.paint((i + j) % 2 ? Vec3(0.85f, 0.85f, 0.82f) : kBlack, 0.5f, 0, (i + j) % 2 ? -0.5f : 0.f);
    b.box({-9.9f + 0.6f * float(i), 6.15f + 0.3f * float(j), s * 0.56f}, {0.3f, 0, 0}, {0, 0.15f, 0}, {0, 0, 0.01f});
  }
  for (int i = 0; i < 7; i++) { b.paint({1, 0.9f, 0.75f}, 0.3f, 0, -18); b.box({-8.4f + 2.8f * float(i), 5.95f, 0}, {0.35f, 0, 0}, {0, 0.05f, 0}, {0, 0, 0.18f}); }
}
void pad(B& b, int) {  // boost arrows on the road, pointing along -Z
  b.paint({0.02f, 0.03f, 0.05f}, 0.4f); b.box(-1.6f, 0, -2.2f, 1.6f, 0.03f, 2.2f);
  for (int i = 0; i < 3; i++) { float z = 1.3f - 1.35f * float(i); b.paint(lerp(Vec3(1, 0.35f, 0.02f), Vec3(1, 0.8f, 0.1f), float(i) / 2), 0.4f, 0, 5.5f); for (float s : {-1.f, 1.f}) b.quad({0, 0.045f, z - 0.75f}, {s * 1.35f, 0.045f, z + 0.25f}, {s * 1.35f, 0.045f, z + 0.75f}, {0, 0.045f, z - 0.25f}, s < 0); }
}
void ramp(B& b, int) {  // 5 m wide, climbs along -Z
  b.paint(hex("8a6a44"), 0.85f); b.quad({-2.5f, 0, 3}, {2.5f, 0, 3}, {2.5f, 1.15f, -3}, {-2.5f, 1.15f, -3}); b.quad({-2.5f, 0, -3}, {2.5f, 0, -3}, {2.5f, 1.15f, -3}, {-2.5f, 1.15f, -3}, true);
  for (float s : {-1.f, 1.f}) b.tri({s * 2.5f, 0, 3}, {s * 2.5f, 0, -3}, {s * 2.5f, 1.15f, -3}, s < 0);
  for (int i = 0; i < 4; i++) { b.paint(i % 2 ? hex("f3c01f") : kBlack, 0.6f); float z = -1.0f - 0.45f * float(i), y = 1.15f * (3 - z) / 6 + 0.012f, y1 = 1.15f * (3 - z + 0.45f) / 6 + 0.012f; b.quad({-2.5f, y, z}, {2.5f, y, z}, {2.5f, y1, z - 0.45f}, {-2.5f, y1, z - 0.45f}); }
}
void rockwall(B& b, int v) {  // a cut hillside, 12 m wide
  Rng r(uint64_t(v) * 23 + 9);
  const int nx = 12, ny = 6; std::vector<Vec3> p;
  for (int j = 0; j <= ny; j++) for (int i = 0; i <= nx; i++) { float x = -6.f + float(i), y = -1.5f + 1.6f * float(j); p.push_back({x + r.range(-0.3f, 0.3f), y + r.range(-0.3f, 0.3f), 0.25f * y + r.range(-0.7f, 0.5f) + (i == 0 || i == nx ? 1.4f : 0.f) + (j == ny ? 1.5f : 0.f)}); }
  for (int j = 0; j < ny; j++) for (int i = 0; i < nx; i++) { size_t a = size_t(j * (nx + 1) + i), d = a + size_t(nx) + 1; Vec3 c = Vec3(0.24f, 0.18f, 0.125f) * r.range(0.7f, 1.25f); b.paint(c, 0.95f); b.tri(p[a + 1], p[a], p[d]); b.paint(c * r.range(0.85f, 1.1f), 0.95f); b.tri(p[a + 1], p[d], p[d + 1]); }
}
struct Entry { const char* name; void (*make)(B&, int); int kinds; };
const Entry kProps[] = {{"streetlight", streetlight, 2}, {"milestone", milestone, 1}, {"chevron", chevron, 2}, {"house", house, 6}, {"shop", shop, 4}, {"truck", truck, 4}, {"rickshaw", rickshaw, 2}, {"temple", temple, 2}, {"fort", fort, 3}, {"palace", palace, 2}, {"tower", tower, 6},
    {"billboard", billboard, 6}, {"trafficcone", cone, 1}, {"barrel", barrel, 3}, {"hay", hay, 1}, {"tyres", tyres, 2}, {"flags", flags, 2}, {"bunting", bunting, 1}, {"pole", pole, 1}, {"teabush", teabush, 3}, {"camel", camel, 1}, {"cow", cow, 2}, {"crowd", crowd, 4}, {"stand", stand, 2}, {"chai", chai, 1},
    {"gantry", gantry, 1}, {"pad", pad, 1}, {"ramp", ramp, 1}, {"cliff", rockwall, 3}};
}  // namespace

const std::vector<std::string>& names() {
  static const std::vector<std::string> v = [] { std::vector<std::string> r; for (auto& e : kProps) { if (e.kinds == 1) r.push_back(e.name); else for (int i = 1; i <= e.kinds; i++) r.push_back(e.name + std::to_string(i)); } return r; }();
  return v;
}
MeshData make(const std::string& name) {
  MeshData m;
  size_t end = name.size();
  while (end > 0 && isdigit((unsigned char)name[end - 1])) end--;
  std::string base = name.substr(0, end);
  int kind = end < name.size() ? std::max(1, atoi(name.c_str() + end)) : 1;
  for (auto& e : kProps) if (base == e.name) { B b(m); e.make(b, kind); m.computeBox(); break; }
  return m;
}
}  // namespace zino::props
