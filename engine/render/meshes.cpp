#include "render/meshes.h"
#include <array>
#include <map>

namespace zino {

void MeshData::computeNormals() {
  for (auto& p : v) p.nrm = Vec3();
  for (size_t k = 0; k + 2 < i.size(); k += 3) {
    Vec3 n = cross(v[i[k + 1]].pos - v[i[k]].pos, v[i[k + 2]].pos - v[i[k]].pos);
    for (int j = 0; j < 3; j++) v[i[k + j]].nrm += n;
  }
  for (auto& p : v) { p.nrm = normalize(p.nrm); if (p.nrm == Vec3()) p.nrm = {0, 1, 0}; }
}
void MeshData::append(const MeshData& o, const Mat4& m) {
  uint32_t base = uint32_t(v.size());
  Vec3 c0 = m.col(0), c1 = m.col(1), c2 = m.col(2);
  float flip = dot(cross(c0, c1), c2) < 0 ? -1.f : 1.f;
  for (auto p : o.v) {
    p.pos = m.point(p.pos);
    p.nrm = normalize(cross(c1, c2) * p.nrm.x + cross(c2, c0) * p.nrm.y + cross(c0, c1) * p.nrm.z) * flip;
    v.push_back(p);
  }
  for (size_t k = 0; k + 2 < o.i.size(); k += 3) {
    uint32_t a = base + o.i[k], b = base + o.i[k + 1], c = base + o.i[k + 2];
    if (flip < 0) std::swap(b, c);
    tri(a, b, c);
  }
}
bool MeshData::raycast(const Ray& r, float& best, Vec3* n) const {
  float t;
  if (!box.hit(r, t) || t > best) return false;
  bool hit = false;
  for (size_t k = 0; k + 2 < i.size(); k += 3) {
    Vec3 a = v[i[k]].pos, e1 = v[i[k + 1]].pos - a, e2 = v[i[k + 2]].pos - a, p = cross(r.d, e2);
    float det = dot(e1, p);
    if (std::fabs(det) < 1e-10f) continue;
    float inv = 1 / det;
    Vec3 s = r.o - a;
    float u = dot(s, p) * inv;
    if (u < 0 || u > 1) continue;
    Vec3 q = cross(s, e1);
    float w = dot(r.d, q) * inv;
    if (w < 0 || u + w > 1) continue;
    float d = dot(e2, q) * inv;
    if (d > 1e-4f && d < best) { best = d; hit = true; if (n) *n = normalize(cross(e1, e2)); }
  }
  return hit;
}

namespace shapes {
static uint32_t rgba(float r, float g, float b, float a) {
  auto c = [](float v) { return uint32_t(saturate(v) * 255 + 0.5f); };
  return c(r) | c(g) << 8 | c(b) << 16 | c(a) << 24;
}
// Surface of revolution from a (radius, y) profile with matching normals
static MeshData revolve(const std::vector<Vec2>& prof, const std::vector<Vec2>& nrm, int seg) {
  MeshData m;
  int n = int(prof.size());
  for (int s = 0; s <= seg; s++) {
    float a = 2 * PI * s / seg, c = std::cos(a), z = std::sin(a);
    for (int k = 0; k < n; k++) m.add({prof[k].x * c, prof[k].y, prof[k].x * z}, normalize(Vec3(nrm[k].x * c, nrm[k].y, nrm[k].x * z)), {float(s) / seg, float(k) / (n - 1)});
  }
  for (int s = 0; s < seg; s++)
    for (int k = 0; k + 1 < n; k++) {
      uint32_t a = s * n + k, b = a + n;
      if (prof[k].x > 1e-6f) m.tri(a, a + 1, b);
      if (prof[k + 1].x > 1e-6f) m.tri(b, a + 1, b + 1);
    }
  m.computeBox();
  return m;
}
MeshData box(float bevel) {
  MeshData m;
  const int N = bevel > 0 ? 4 : 1;  // subdivisions per rounded edge
  static const Vec3 ax[6][3] = {{{1, 0, 0}, {0, 0, -1}, {0, 1, 0}}, {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}}, {{0, 1, 0}, {1, 0, 0}, {0, 0, -1}},
                                {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}}, {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}}, {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}}};
  std::vector<float> g;
  if (bevel > 0) {
    for (int k = 0; k <= N; k++) g.push_back(-0.5f + bevel * k / N);
    for (int k = N; k >= 0; k--) g.push_back(-g[k]);
  } else g = {-0.5f, 0.5f};
  int n = int(g.size());
  float in = 0.5f - bevel;
  for (auto& f : ax) {
    uint32_t base = uint32_t(m.v.size());
    for (int y = 0; y < n; y++)
      for (int x = 0; x < n; x++) {
        Vec3 p = f[0] * 0.5f + f[1] * g[x] + f[2] * g[y], nn = f[0];
        if (bevel > 0) {
          Vec3 c{clamp(p.x, -in, in), clamp(p.y, -in, in), clamp(p.z, -in, in)};
          nn = normalize(p - c);
          p = c + nn * bevel;
        }
        m.add(p, nn, {g[x] + 0.5f, g[y] + 0.5f});
      }
    for (int y = 0; y + 1 < n; y++)
      for (int x = 0; x + 1 < n; x++) { uint32_t a = base + y * n + x; m.quad(a, a + 1, a + n + 1, a + n); }
  }
  m.computeBox();
  return m;
}
MeshData sphere(int seg, int rings) {
  std::vector<Vec2> p, n;
  for (int k = 0; k <= rings; k++) {
    float a = -PI / 2 + PI * k / rings;
    float c = k == 0 || k == rings ? 0 : std::cos(a);
    p.push_back({c * 0.5f, std::sin(a) * 0.5f});
    n.push_back({c, std::sin(a)});
  }
  return revolve(p, n, seg);
}
MeshData cylinder(int seg, float top, float b) {
  std::vector<Vec2> p, n;
  float r0 = 0.5f, r1 = 0.5f * top, sl = r0 - r1, l = std::sqrt(1 + sl * sl);
  Vec2 side{1 / l, sl / l};
  auto put = [&](float r, float y, Vec2 nn) { p.push_back({r, y}); n.push_back(nn); };
  put(0, -0.5f, {0, -1});
  put(r0 - b, -0.5f, {0, -1});
  for (int k = 0; k <= 3; k++) { float a = -PI / 2 + PI / 2 * k / 3; put(r0 - b + b * std::cos(a), -0.5f + b + b * std::sin(a), k == 3 ? side : Vec2{std::cos(a), std::sin(a)}); }
  if (top > 0.05f) {
    for (int k = 0; k <= 3; k++) { float a = PI / 2 * k / 3; put(r1 - b + b * std::cos(a), 0.5f - b + b * std::sin(a), k == 0 ? side : Vec2{std::cos(a), std::sin(a)}); }
    put(r1 - b, 0.5f, {0, 1});
    put(0, 0.5f, {0, 1});
  } else put(0, 0.5f, side);
  return revolve(p, n, seg);
}
static MeshData coin() {  // standing on its edge, with a raised rim and a stud on each face
  std::vector<Vec2> p, n;
  auto line = [&](Vec2 a, Vec2 b) { Vec2 d{b.x - a.x, b.y - a.y}; float l = std::sqrt(d.x * d.x + d.y * d.y); Vec2 nn{d.y / l, -d.x / l}; p.push_back(a); p.push_back(b); n.push_back(nn); n.push_back(nn); };
  const Vec2 half[] = {{0, -0.075f}, {0.17f, -0.075f}, {0.20f, -0.045f}, {0.37f, -0.045f}, {0.40f, -0.08f}, {0.475f, -0.08f}, {0.5f, -0.055f}, {0.5f, 0}};
  for (int i = 0; i + 1 < 8; i++) line(half[i], half[i + 1]);
  for (int i = 7; i > 0; i--) line({half[i].x, -half[i].y}, {half[i - 1].x, -half[i - 1].y});
  MeshData m = revolve(p, n, 40);
  for (auto& v : m.v) { v.pos = {v.pos.x, -v.pos.z, v.pos.y}; v.nrm = {v.nrm.x, -v.nrm.z, v.nrm.y}; }
  m.computeBox();
  return m;
}
MeshData capsule(int seg, int rings) {  // 1 tall, 0.5 wide
  std::vector<Vec2> p, n;
  for (int h = 0; h < 2; h++)
    for (int k = 0; k <= rings; k++) {
      float a = (h ? 0.f : -PI / 2) + PI / 2 * k / rings, c = std::cos(a), s = std::sin(a);
      if ((!h && !k) || (h && k == rings)) c = 0;
      p.push_back({c * 0.25f, (h ? 0.25f : -0.25f) + s * 0.25f});
      n.push_back({c, s});
    }
  return revolve(p, n, seg);
}
MeshData torus(float tube, int seg, int sides) {
  MeshData m;
  float R = 0.5f - tube;
  for (int s = 0; s <= seg; s++)
    for (int k = 0; k <= sides; k++) {
      float a = 2 * PI * s / seg, b = 2 * PI * k / sides;
      Vec3 n{std::cos(b) * std::cos(a), std::sin(b), std::cos(b) * std::sin(a)};
      m.add(Vec3(std::cos(a), 0, std::sin(a)) * R + n * tube, n, {float(s) / seg, float(k) / sides});
    }
  for (int s = 0; s < seg; s++)
    for (int k = 0; k < sides; k++) { uint32_t a = s * (sides + 1) + k, b = a + sides + 1; m.quad(a, a + 1, b + 1, b); }
  m.computeBox();
  return m;
}
MeshData plane(int c) {
  MeshData m;
  for (int z = 0; z <= c; z++)
    for (int x = 0; x <= c; x++) m.add({float(x) / c - 0.5f, 0, float(z) / c - 0.5f}, {0, 1, 0}, {float(x) / c, float(z) / c});
  for (int z = 0; z < c; z++)
    for (int x = 0; x < c; x++) { uint32_t a = z * (c + 1) + x; m.quad(a, a + c + 1, a + c + 2, a + 1); }
  m.computeBox();
  return m;
}
// Flat-shaded polygon soup helper: each face gets its own vertices
static void face(MeshData& m, std::initializer_list<Vec3> pts) {
  std::vector<Vec3> p(pts);
  Vec3 n = normalize(cross(p[1] - p[0], p[2] - p[0]));
  uint32_t b = uint32_t(m.v.size());
  Vec3 u = normalize(std::fabs(n.y) > 0.9f ? Vec3(1, 0, 0) : cross({0, 1, 0}, n)), w = cross(n, u);
  for (auto& q : p) m.add(q, n, {dot(q, u) + 0.5f, dot(q, w) + 0.5f});
  for (uint32_t k = 1; k + 1 < p.size(); k++) m.tri(b, b + k, b + k + 1);
}
MeshData wedge() {
  MeshData m;
  float h = 0.5f;
  Vec3 a{-h, -h, h}, b{h, -h, h}, c{h, -h, -h}, d{-h, -h, -h}, e{h, h, -h}, f{-h, h, -h};
  face(m, {a, b, e, f});
  face(m, {d, c, b, a});
  face(m, {c, d, f, e});
  face(m, {b, c, e});
  face(m, {d, a, f});
  m.computeBox();
  return m;
}
MeshData pyramid() {
  MeshData m;
  float h = 0.5f;
  Vec3 a{-h, -h, h}, b{h, -h, h}, c{h, -h, -h}, d{-h, -h, -h}, t{0, h, 0};
  face(m, {a, b, t});
  face(m, {b, c, t});
  face(m, {c, d, t});
  face(m, {d, a, t});
  face(m, {d, c, b, a});
  m.computeBox();
  return m;
}
MeshData gem() {
  MeshData m;
  const int n = 8;
  auto ring = [&](int k, float r, float y, float off) { float a = 2 * PI * (k + off) / n; return Vec3(std::cos(a) * r, y, std::sin(a) * r); };
  for (int k = 0; k < n; k++) {
    Vec3 g0 = ring(k, 0.5f, 0.12f, 0), g1 = ring(k + 1, 0.5f, 0.12f, 0), t0 = ring(k, 0.29f, 0.36f, 0.5f), t1 = ring(k + 1, 0.29f, 0.36f, 0.5f);
    face(m, {g1, g0, Vec3(0, -0.5f, 0)});
    face(m, {g0, g1, t0});
    face(m, {g1, t1, t0});
    face(m, {t0, t1, Vec3(0, 0.36f, 0)});
  }
  m.computeBox();
  return m;
}
// Puffy extrusion of a 2D outline (counter-clockwise) around z = 0
static MeshData puff(const std::vector<Vec2>& o, float depth) {
  MeshData m;
  int n = int(o.size());
  const int R = 5;
  for (int sd = 0; sd < 2; sd++) {
    float s = sd ? -1.f : 1.f;
    uint32_t base = uint32_t(m.v.size());
    m.add({0, 0, s * depth * 0.5f}, {0, 0, s}, {0.5f, 0.5f});
    for (int r = 1; r <= R; r++)
      for (int k = 0; k < n; k++) {
        float t = float(r) / R;
        Vec2 p = o[k] * t;
        m.add({p.x, p.y, s * depth * 0.5f * std::sqrt(std::max(0.f, 1 - t * t * t))}, {0, 0, s}, {p.x + 0.5f, p.y + 0.5f});
      }
    for (int k = 0; k < n; k++) {
      uint32_t a = base + 1 + k, b = base + 1 + (k + 1) % n;
      if (sd) m.tri(base, b, a); else m.tri(base, a, b);
      for (int r = 1; r < R; r++) {
        uint32_t c = a + (r - 1) * n, d = b + (r - 1) * n;
        if (sd) m.quad(c, d, d + n, c + n); else m.quad(c, c + n, d + n, d);
      }
    }
  }
  m.computeNormals();
  m.computeBox();
  return m;
}
MeshData star(float depth) {
  std::vector<Vec2> o;
  for (int k = 0; k < 10; k++) {
    float a = PI / 2 + PI * k / 5, r = k & 1 ? 0.24f : 0.52f;
    Vec2 p{std::cos(a) * r, std::sin(a) * r};
    float b = PI / 2 + PI * (k + 1) / 5, r2 = k & 1 ? 0.52f : 0.24f;
    Vec2 q{std::cos(b) * r2, std::sin(b) * r2};
    for (int j = 0; j < 4; j++) o.push_back(p + (q - p) * (j / 4.f));
  }
  return puff(o, depth);
}
MeshData heart() {
  std::vector<Vec2> o;
  for (int k = 0; k < 48; k++) {
    float t = 2 * PI * k / 48, s = std::sin(t);
    o.push_back({-16 * s * s * s / 33.f, (13 * std::cos(t) - 5 * std::cos(2 * t) - 2 * std::cos(3 * t) - std::cos(4 * t) + 2.5f) / 32.f});
  }
  return puff(o, 0.42f);
}
MeshData arch(int seg) {
  MeshData m;
  const float R = 0.5f, r = 0.32f, z = 0.5f, h = 0.0f;
  auto P = [&](float rad, float a, float zz) { return Vec3(std::cos(a) * rad, h + std::sin(a) * rad, zz); };
  for (int k = 0; k < seg; k++) {
    float a = PI * k / seg, b = PI * (k + 1) / seg;
    face(m, {P(R, a, z), P(R, a, -z), P(R, b, -z), P(R, b, z)});
    face(m, {P(r, a, -z), P(r, a, z), P(r, b, z), P(r, b, -z)});
    face(m, {P(r, a, z), P(R, a, z), P(R, b, z), P(r, b, z)});
    face(m, {P(R, a, -z), P(r, a, -z), P(r, b, -z), P(R, b, -z)});
  }
  for (int sd = 0; sd < 2; sd++) {
    MeshData leg = box();
    m.append(leg, Mat4::trs({sd ? 0.41f : -0.41f, -0.25f, 0}, {}, {0.18f, 0.5f, 1}));
  }
  m.computeBox();
  return m;
}
MeshData stairs(int n) {
  MeshData m, b = box();
  for (int k = 0; k < n; k++) {
    float h = float(k + 1) / n;
    m.append(b, Mat4::trs({0, -0.5f + h / 2, 0.5f - (k + 0.5f) / n}, {}, {1, h, 1.f / n}));
  }
  m.computeBox();
  return m;
}
MeshData rock(uint32_t seed) {
  MeshData m = sphere(28, 18);
  Rng rng(seed + 11);
  Vec3 off = rng.unit() * 20.f;
  std::vector<Vec4> cuts;
  for (int k = 0; k < 9; k++) cuts.push_back({rng.unit(), rng.range(0.27f, 0.42f)});
  for (auto& p : m.v) {
    Vec3 d = normalize(p.pos);
    float r = 0.44f + 0.09f * noise3(d * 2.1f + off, seed) + 0.03f * noise3(d * 5.f + off, seed + 1);
    for (auto& c : cuts) { float k = dot(d, c.xyz()); if (k > 0.01f) r = std::min(r, c.w / k); }  // flat facets
    p.pos = d * r;
    p.pos.y *= 0.82f;
  }
  // average normals across the seam by position
  std::map<std::array<int, 3>, Vec3> acc;
  auto key = [](Vec3 p) { return std::array<int, 3>{int(std::lround(p.x * 4096)), int(std::lround(p.y * 4096)), int(std::lround(p.z * 4096))}; };
  for (size_t k = 0; k + 2 < m.i.size(); k += 3) {
    Vec3 a = m.v[m.i[k]].pos, b = m.v[m.i[k + 1]].pos, c = m.v[m.i[k + 2]].pos, n = cross(b - a, c - a);
    for (Vec3 q : {a, b, c}) acc[key(q)] += n;
  }
  for (auto& p : m.v) p.nrm = normalize(acc[key(p.pos)]);
  m.computeBox();
  return m;
}

static void limb(MeshData& m, Vec3 a, Vec3 b, float ra, float rb, int seg, float swayA, float swayB) {
  Vec3 d = normalize(b - a), u = normalize(std::fabs(d.y) < 0.9f ? cross(d, {0, 1, 0}) : cross(d, {1, 0, 0})), w = cross(d, u);
  uint32_t base = uint32_t(m.v.size());
  for (int k = 0; k <= seg; k++) {
    float t = 2 * PI * k / seg;
    Vec3 n = u * std::cos(t) + w * std::sin(t);
    m.add(a + n * ra, n, {float(k) / seg, 0}, rgba(1, 1, 1, 1 - swayA));
    m.add(b + n * rb, n, {float(k) / seg, 1}, rgba(1, 1, 1, 1 - swayB));
  }
  for (int k = 0; k < seg; k++) { uint32_t q = base + k * 2; m.quad(q, q + 2, q + 3, q + 1); }
}
static void leafCluster(MeshData& m, Rng& r, Vec3 c, Vec3 treeC, float rad, int cards, float size, float sway) {
  for (int k = 0; k < cards; k++) {
    Vec3 d = r.unit(), p = c + d * rad * std::cbrt(r.range(0.25f, 1.f));
    Vec3 n = normalize(d + Vec3(0, 0.5f, 0) + r.unit() * 0.7f), u = normalize(cross(n, r.unit())), v = cross(n, u);
    float s = size * r.range(0.7f, 1.3f);
    Vec3 round = normalize((p - treeC) * 1.0f + Vec3(0, 0.25f, 0));  // smooth "ball" normals make soft foliage shading
    float shade = r.range(0.55f, 1.0f), warm = r.range(0.85f, 1.12f);
    uint32_t col = rgba(shade * warm, shade, shade * 0.9f, 1 - sway), b = uint32_t(m.v.size());
    m.add(p - u * s - v * s, round, {0, 0}, col);
    m.add(p + u * s - v * s, round, {1, 0}, col);
    m.add(p + u * s + v * s, round, {1, 1}, col);
    m.add(p - u * s + v * s, round, {0, 1}, col);
    m.quad(b, b + 1, b + 2, b + 3);
  }
}
void tree(uint32_t seed, int kind, MeshData& trunk, MeshData& leaves) {
  Rng r(seed * 7 + kind * 131 + 3);
  if (kind == 1) {  // pine
    float h = r.range(6.5f, 8.5f);
    limb(trunk, {0, -0.4f, 0}, {0, h, 0}, 0.20f, 0.03f, 10, 0, 0.25f);
    int layers = 13;
    for (int k = 0; k < layers; k++) {
      float t = float(k) / layers, y = lerp(1.0f, h * 0.98f, t), len = lerp(1.9f, 0.25f, std::pow(t, 0.8f));
      int n = std::max(4, int(lerp(9, 4, t)));
      for (int j = 0; j < n; j++) {
        float a = 2 * PI * (j + r.f() * 0.6f) / n + k * 0.7f;
        Vec3 d{std::cos(a), -0.28f, std::sin(a)};
        for (int s = 1; s <= 3; s++) leafCluster(leaves, r, Vec3(0, y, 0) + d * (len * s / 3.2f), {0, y - 1.0f, 0}, 0.16f, 3, 0.30f * lerp(1.05f, 0.6f, t), 0.15f + 0.35f * t);
      }
    }
  } else if (kind == 2) {  // palm
    float h = r.range(4.5f, 6.f), lean = r.range(0.4f, 1.1f), a0 = r.range(0, 6.28f);
    Vec3 prev{0, -0.3f, 0};
    for (int k = 1; k <= 8; k++) {
      float t = k / 8.f;
      Vec3 p{std::cos(a0) * lean * t * t, h * t, std::sin(a0) * lean * t * t};
      limb(trunk, prev, p, lerp(0.19f, 0.12f, (k - 1) / 8.f) * 1.08f, lerp(0.19f, 0.12f, t), 10, 0.2f * (k - 1) / 8, 0.2f * t);
      prev = p;
    }
    for (int j = 0; j < 11; j++) {
      float a = 2 * PI * j / 11 + r.f() * 0.4f, up = r.range(0.25f, 0.9f);
      Vec3 p = prev, d = normalize(Vec3(std::cos(a), up, std::sin(a)));
      for (int s = 0; s < 6; s++) {
        Vec3 q = p + d * 0.42f, side = normalize(cross(d, {0, 1, 0})), n = normalize(cross(side, d));
        float w0 = 0.34f * std::sin(PI * (s + 0.4f) / 6.6f), w1 = 0.34f * std::sin(PI * (s + 1.4f) / 6.6f), sw = 0.2f + 0.09f * s;
        uint32_t c0 = rgba(0.95f, 1, 0.75f, 1 - sw), b = uint32_t(leaves.v.size());
        // uv stays near the middle so the leaf cut-out keeps the whole frond
        leaves.add(p - side * w0 - n * w0 * 0.4f, n, {0.5f, 0.5f}, c0); leaves.add(p, n, {0.5f, 0.5f}, c0); leaves.add(p + side * w0 - n * w0 * 0.4f, n, {0.5f, 0.5f}, c0);
        leaves.add(q - side * w1 - n * w1 * 0.4f, n, {0.5f, 0.5f}, c0); leaves.add(q, n, {0.5f, 0.5f}, c0); leaves.add(q + side * w1 - n * w1 * 0.4f, n, {0.5f, 0.5f}, c0);
        leaves.quad(b, b + 1, b + 4, b + 3);
        leaves.quad(b + 1, b + 2, b + 5, b + 4);
        p = q;
        d = normalize(d + Vec3(0, -0.24f, 0));
      }
    }
  } else if (kind == 3) {  // bush
    for (int k = 0; k < 5; k++) {
      float a = r.range(0, 6.28f), d = r.range(0, 0.45f);
      leafCluster(leaves, r, {std::cos(a) * d, r.range(0.3f, 0.65f), std::sin(a) * d}, {0, 0.1f, 0}, 0.45f, 26, 0.15f, 0.12f);
    }
    limb(trunk, {0, -0.1f, 0}, {0, 0.4f, 0}, 0.05f, 0.03f, 6, 0, 0.05f);
  } else {  // broadleaf
    float h = r.range(2.2f, 3.0f);
    Vec3 top{r.range(-0.25f, 0.25f), h, r.range(-0.25f, 0.25f)};
    limb(trunk, {0, -0.4f, 0}, top * 0.5f, 0.30f, 0.21f, 12, 0, 0.02f);
    limb(trunk, top * 0.5f, top, 0.21f, 0.16f, 12, 0.02f, 0.05f);
    Vec3 crown = top + Vec3(0, 1.35f, 0);
    int n = 7;
    for (int k = 0; k < n; k++) {
      float a = 2 * PI * k / n + r.f(), el = r.range(0.35f, 1.1f);
      Vec3 d{std::cos(a) * std::cos(el), std::sin(el), std::sin(a) * std::cos(el)}, from = top * r.range(0.75f, 1.f), e = from + d * r.range(1.2f, 1.8f);
      limb(trunk, from, e, 0.09f, 0.03f, 7, 0.05f, 0.18f);
      leafCluster(leaves, r, e, crown, 0.85f, 62, 0.21f, 0.25f);
    }
    leafCluster(leaves, r, crown + Vec3(0, 0.75f, 0), crown, 1.0f, 75, 0.21f, 0.3f);
    leafCluster(leaves, r, crown, crown + Vec3(0, -0.5f, 0), 1.15f, 60, 0.21f, 0.25f);
  }
  trunk.computeBox();
  leaves.computeBox();
  leaves.simplify = false;
  if (kind == 2) return;
  // from afar: fewer, larger leaves
  size_t n = leaves.v.size() / 4;
  static const struct { size_t every; float grow, error; } kFar[] = {{2, 1.36f, 0.035f}, {5, 2.05f, 0.09f}, {12, 3.0f, 0.22f}, {30, 4.4f, 0.6f}};
  if (leaves.i.size() == n * 6)
    for (auto& f : kFar) {
      MeshData::Lod l;
      l.error = f.error;
      for (size_t k = f.every / 2; k < n; k += f.every) {
        uint32_t b = uint32_t(leaves.v.size());
        Vec3 mid;
        for (size_t c = 0; c < 4; c++) mid += leaves.v[k * 4 + c].pos * 0.25f;
        for (size_t c = 0; c < 4; c++) { Vertex p = leaves.v[k * 4 + c]; p.pos = mid + (p.pos - mid) * f.grow; leaves.v.push_back(p); }
        for (size_t c = 0; c < 6; c++) l.i.push_back(leaves.i[k * 6 + c] - uint32_t(k * 4) + b);
      }
      leaves.lods.push_back(std::move(l));
    }
}
MeshData polarGrid(float radius, int rings, int seg) {
  MeshData m;
  m.add({0, 0, 0}, {0, 1, 0});
  for (int r = 1; r <= rings; r++) {
    float t = float(r) / rings, d = radius * (0.035f * t + 0.965f * std::pow(t, 4.f));
    for (int s = 0; s < seg; s++) { float a = 2 * PI * (s + (r & 1) * 0.5f) / seg; m.add({std::cos(a) * d, 0, std::sin(a) * d}, {0, 1, 0}); }
  }
  for (int s = 0; s < seg; s++) m.tri(0, 1 + (s + 1) % seg, 1 + s);
  for (int r = 1; r < rings; r++)
    for (int s = 0; s < seg; s++) {
      uint32_t a = 1 + (r - 1) * seg + s, b = 1 + (r - 1) * seg + (s + 1) % seg;
      m.quad(a, b, b + seg, a + seg);
    }
  m.computeBox();
  return m;
}
const std::vector<std::string>& names() {
  static const std::vector<std::string> n = {"cube", "rounded", "sphere", "cylinder", "capsule", "cone", "torus", "ring", "coin", "plane", "wedge", "pyramid", "gem", "star", "heart", "arch", "stairs", "rock1", "rock2", "rock3", "crystal", "mushroom", "flower1"};
  return n;
}
// ---- composed shapes
static MeshData tinted(MeshData m, Vec3 c, float sway = 1) { for (auto& v : m.v) v.color = rgba(c.x, c.y, c.z, sway); return m; }
struct Section { float z, w, lo, hi, pw; };  // half width, bottom, top, squareness
static MeshData loft(const std::vector<Section>& s) {
  MeshData m;
  const int n = 32;
  for (size_t k = 0; k < s.size(); k++)
    for (int i = 0; i <= n; i++) {
      float a = float(i) / n * 2 * PI, c = std::cos(a), d = std::sin(a), e = 2 / s[k].pw;
      float x = std::copysign(std::pow(std::fabs(c), e), c) * s[k].w, y = std::copysign(std::pow(std::fabs(d), e), d);
      m.add({x, lerp(s[k].lo, s[k].hi, y * 0.5f + 0.5f), s[k].z}, {}, {float(i) / n, float(k) / float(s.size() - 1)});
    }
  for (size_t k = 0; k + 1 < s.size(); k++)
    for (uint32_t i = 0; i < uint32_t(n); i++) { uint32_t a = uint32_t(k) * (n + 1) + i, b = a + n + 1; m.quad(a, a + 1, b + 1, b); }
  for (int end = 0; end < 2; end++) {
    size_t k = end ? s.size() - 1 : 0;
    uint32_t base = uint32_t(k) * (n + 1), c = m.add({0, (s[k].lo + s[k].hi) / 2, s[k].z}, {});
    for (uint32_t i = 0; i < uint32_t(n); i++) { if (end) m.tri(c, base + i, base + i + 1); else m.tri(c, base + i + 1, base + i); }
  }
  m.computeNormals();
  for (size_t k = 0; k < s.size(); k++) {  // close the seam smoothly
    Vertex &a = m.v[k * (n + 1)], &b = m.v[k * (n + 1) + n];
    a.nrm = b.nrm = normalize(a.nrm + b.nrm);
  }
  return m;
}
static MeshData carBody() {
  MeshData m = loft({{-2.10f, .62f, -.16f, .10f, 3}, {-2.04f, .80f, -.24f, .20f, 3.5f}, {-1.80f, .90f, -.28f, .27f, 4}, {-1.20f, .95f, -.28f, .33f, 4.5f}, {-.60f, .95f, -.28f, .38f, 4.5f}, {.30f, .95f, -.28f, .41f, 4.5f},
                     {1.10f, .95f, -.28f, .42f, 4.5f}, {1.70f, .92f, -.26f, .42f, 4}, {2.00f, .84f, -.20f, .38f, 3.5f}, {2.08f, .66f, -.10f, .30f, 3}});
  return m;
}
static MeshData carCabin() {
  return loft({{-.95f, .62f, .30f, .36f, 3}, {-.62f, .74f, .30f, .62f, 3.4f}, {-.25f, .74f, .30f, .84f, 3.6f}, {.25f, .74f, .30f, .90f, 3.8f}, {.75f, .73f, .30f, .84f, 3.6f}, {1.15f, .70f, .30f, .62f, 3.4f}, {1.45f, .62f, .30f, .40f, 3}});
}
static MeshData flower(uint32_t seed) {
  static const Vec3 petals[] = {{1.f, .28f, .38f}, {1.f, .82f, .16f}, {.62f, .45f, 1.f}, {1.f, 1.f, .96f}};
  MeshData m;
  Rng r(seed * 13 + 3);
  for (int k = 0; k < 4; k++) {  // a small clump
    Vec3 at{r.range(-.4f, .4f), 0, r.range(-.4f, .4f)};
    float h = r.range(.45f, .85f), lean = r.range(-10, 10);
    Mat4 base = Mat4::translate(at) * Mat4::rotate(Quat::euler({lean, r.range(0, 360), 0}));
    m.append(tinted(cylinder(6, .7f, 0), {.16f, .38f, .08f}), base * Mat4::translate({0, h / 2, 0}) * Mat4::scale({.035f, h, .035f}));
    MeshData petal = tinted(sphere(8, 5), petals[(seed + uint32_t(k / 2)) % 4]);
    for (int i = 0; i < 6; i++) m.append(petal, base * Mat4::translate({0, h, 0}) * Mat4::rotate(Quat::euler({18, float(i) * 60, 0})) * Mat4::translate({0, 0, .12f}) * Mat4::scale({.13f, .03f, .20f}));
    m.append(tinted(sphere(8, 6), {.95f, .62f, .08f}), base * Mat4::translate({0, h + .02f, 0}) * Mat4::scale({.12f, .08f, .12f}));
    m.append(tinted(sphere(8, 5), {.14f, .36f, .08f}), base * Mat4::translate({.09f, h * .35f, 0}) * Mat4::rotate(Quat::euler({0, 0, 35})) * Mat4::scale({.24f, .03f, .09f}));
  }
  for (auto& v : m.v) { v.color = (v.color & 0xffffffu) | uint32_t(saturate(1 - v.pos.y) * 255) << 24; }  // stems stay put, tops sway
  m.computeBox();
  return m;
}
static MeshData mushroom() {
  MeshData m;
  m.append(tinted(cylinder(14, .75f, 0.05f), {.93f, .88f, .76f}), Mat4::translate({0, .25f, 0}) * Mat4::scale({.26f, .5f, .26f}));
  MeshData cap = sphere(24, 14);
  for (auto& v : cap.v) if (v.pos.y < 0) v.pos.y *= .18f;
  cap.computeNormals();
  m.append(tinted(cap, {.85f, .09f, .06f}), Mat4::translate({0, .46f, 0}) * Mat4::scale({.85f, .8f, .85f}));
  for (int i = 0; i < 9; i++) {
    Vec3 d = Quat::euler({0, float(i) * 137.5f, 0}) * normalize(Vec3(0, 1.f - float(i) * .085f, float(i) * .13f + .05f));
    m.append(tinted(sphere(8, 5), {.98f, .96f, .9f}), Mat4::translate(Vec3(0, .46f, 0) + d * Vec3(.415f, .39f, .415f)) * Mat4::scale(Vec3(.11f)));
  }
  m.computeBox();
  return m;
}
static MeshData crystal() {
  MeshData m;
  Rng r(9);
  for (int i = 0; i < 7; i++) {
    float h = i ? r.range(.35f, .75f) : 1.f, w = i ? r.range(.13f, .2f) : .26f;
    Mat4 b = Mat4::rotate(Quat::euler({i ? r.range(14, 34) : 0, float(i) * 60 + r.range(-15, 15), 0}));
    MeshData c;
    const int n = 6;
    for (int k = 0; k < n; k++) {
      float a0 = float(k) / n * 2 * PI, a1 = float(k + 1) / n * 2 * PI;
      Vec3 p0{std::cos(a0) * w, 0, std::sin(a0) * w}, p1{std::cos(a1) * w, 0, std::sin(a1) * w}, up{0, h * .72f, 0}, tip{0, h, 0};
      auto face = [&](Vec3 a, Vec3 q, Vec3 d) { Vec3 nn = normalize(cross(q - a, d - a)); uint32_t i0 = c.add(a, nn), i1 = c.add(q, nn), i2 = c.add(d, nn); c.tri(i0, i1, i2); };
      face(p0, p0 + up, p1 + up);
      face(p0, p1 + up, p1);
      face(p0 + up, tip, p1 + up);
    }
    m.append(c, b);
  }
  m.computeBox();
  return m;
}

MeshData byName(const std::string& s) {
  if (s == "cube") return box(0.012f);
  if (s == "rounded") return box(0.12f);
  if (s == "sphere") return sphere();
  if (s == "cylinder") return cylinder();
  if (s == "capsule") return capsule();
  if (s == "cone") return cylinder(48, 0.0f, 0.02f);
  if (s == "torus") return torus();
  if (s == "ring") return torus(0.06f);
  if (s == "coin") return coin();
  if (s == "plane") return plane();
  if (s == "wedge") return wedge();
  if (s == "pyramid") return pyramid();
  if (s == "gem") return gem();
  if (s == "star") return star();
  if (s == "heart") return heart();
  if (s == "arch") return arch();
  if (s == "stairs") return stairs();
  if (s == "carbody") return carBody();
  if (s == "carcabin") return carCabin();
  if (s == "mushroom") return mushroom();
  if (s == "crystal") return crystal();
  if (s.rfind("flower", 0) == 0) return flower(uint32_t(atoi(s.c_str() + 6)));
  if (s.rfind("rock", 0) == 0) return rock(uint32_t(atoi(s.c_str() + 4)));
  return {};
}
}  // namespace shapes
}  // namespace zino
