// Zino Engine - math library (vectors, quaternions, matrices, bounds). Column-major, right-handed, Y up.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace zino {

constexpr float PI = 3.14159265358979f;
inline float radians(float d) { return d * (PI / 180.f); }
inline float degrees(float r) { return r * (180.f / PI); }
template <class T> T clamp(T v, T lo, T hi) { return v < lo ? lo : v > hi ? hi : v; }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float saturate(float v) { return clamp(v, 0.f, 1.f); }
inline float smoothstep(float a, float b, float x) { float t = saturate((x - a) / (b - a)); return t * t * (3 - 2 * t); }
/// Frame-rate independent smoothing factor: `speed` is roughly "how many times per second".
inline float sq(float x) { return x * x; }
inline float damp(float speed, float dt) { return 1.f - std::exp(-speed * dt); }

struct Vec2 {
  float x = 0, y = 0;
  Vec2 operator+(Vec2 b) const { return {x + b.x, y + b.y}; }
  Vec2 operator-(Vec2 b) const { return {x - b.x, y - b.y}; }
  Vec2 operator*(float s) const { return {x * s, y * s}; }
  Vec2& operator+=(Vec2 b) { x += b.x; y += b.y; return *this; }
};
inline float length(Vec2 v) { return std::sqrt(v.x * v.x + v.y * v.y); }

struct Vec3 {
  float x = 0, y = 0, z = 0;
  Vec3() = default;
  constexpr Vec3(float x, float y, float z) : x(x), y(y), z(z) {}
  explicit constexpr Vec3(float s) : x(s), y(s), z(s) {}
  float& operator[](int i) { return (&x)[i]; }
  float operator[](int i) const { return (&x)[i]; }
  Vec3 operator+(Vec3 b) const { return {x + b.x, y + b.y, z + b.z}; }
  Vec3 operator-(Vec3 b) const { return {x - b.x, y - b.y, z - b.z}; }
  Vec3 operator*(Vec3 b) const { return {x * b.x, y * b.y, z * b.z}; }
  Vec3 operator/(Vec3 b) const { return {x / b.x, y / b.y, z / b.z}; }
  Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
  Vec3 operator/(float s) const { return {x / s, y / s, z / s}; }
  Vec3 operator-() const { return {-x, -y, -z}; }
  Vec3& operator+=(Vec3 b) { x += b.x; y += b.y; z += b.z; return *this; }
  Vec3& operator-=(Vec3 b) { x -= b.x; y -= b.y; z -= b.z; return *this; }
  Vec3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }
  bool operator==(const Vec3& b) const { return x == b.x && y == b.y && z == b.z; }
  bool operator!=(const Vec3& b) const { return !(*this == b); }
};
inline Vec3 operator*(float s, Vec3 v) { return v * s; }
inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(Vec3 v) { return std::sqrt(dot(v, v)); }
inline Vec3 normalize(Vec3 v) { float l = length(v); return l > 1e-12f ? v / l : Vec3(0, 0, 0); }
inline Vec3 lerp(Vec3 a, Vec3 b, float t) { return a + (b - a) * t; }
inline Vec3 vmin(Vec3 a, Vec3 b) { return {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)}; }
inline Vec3 vmax(Vec3 a, Vec3 b) { return {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)}; }
inline Vec3 vabs(Vec3 a) { return {std::fabs(a.x), std::fabs(a.y), std::fabs(a.z)}; }
inline float maxComp(Vec3 a) { return std::max(a.x, std::max(a.y, a.z)); }
inline bool finite(Vec3 v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

struct Vec4 {
  float x = 0, y = 0, z = 0, w = 0;
  Vec4() = default;
  constexpr Vec4(float x, float y, float z, float w) : x(x), y(y), z(z), w(w) {}
  constexpr Vec4(Vec3 v, float w) : x(v.x), y(v.y), z(v.z), w(w) {}
  float& operator[](int i) { return (&x)[i]; }
  float operator[](int i) const { return (&x)[i]; }
  Vec4 operator+(Vec4 b) const { return {x + b.x, y + b.y, z + b.z, w + b.w}; }
  Vec4 operator-(Vec4 b) const { return {x - b.x, y - b.y, z - b.z, w - b.w}; }
  Vec4 operator*(float s) const { return {x * s, y * s, z * s, w * s}; }
  Vec3 xyz() const { return {x, y, z}; }
};
inline float dot(Vec4 a, Vec4 b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }

struct Quat {
  float x = 0, y = 0, z = 0, w = 1;
  static Quat axisAngle(Vec3 axis, float rad) {
    Vec3 a = normalize(axis) * std::sin(rad * 0.5f);
    return {a.x, a.y, a.z, std::cos(rad * 0.5f)};
  }
  /// Euler angles in degrees, applied Z, then X, then Y (yaw last), the usual order for game objects.
  static Quat euler(Vec3 deg);
  Quat operator*(Quat b) const {
    return {w * b.x + x * b.w + y * b.z - z * b.y, w * b.y - x * b.z + y * b.w + z * b.x,
            w * b.z + x * b.y - y * b.x + z * b.w, w * b.w - x * b.x - y * b.y - z * b.z};
  }
  Vec3 operator*(Vec3 v) const {
    Vec3 q{x, y, z}, t = cross(q, v) * 2.f;
    return v + t * w + cross(q, t);
  }
  Quat conj() const { return {-x, -y, -z, w}; }
};
inline Quat normalize(Quat q) {
  float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
  return l > 1e-12f ? Quat{q.x / l, q.y / l, q.z / l, q.w / l} : Quat{};
}
inline Quat Quat::euler(Vec3 d) {
  return axisAngle({0, 1, 0}, radians(d.y)) * axisAngle({1, 0, 0}, radians(d.x)) * axisAngle({0, 0, 1}, radians(d.z));
}
inline Quat slerp(Quat a, Quat b, float t) {
  float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
  if (d < 0) { b = {-b.x, -b.y, -b.z, -b.w}; d = -d; }
  float s0 = 1 - t, s1 = t;
  if (d < 0.9995f) {
    float th = std::acos(d), s = std::sin(th);
    s0 = std::sin((1 - t) * th) / s;
    s1 = std::sin(t * th) / s;
  }
  return normalize(Quat{a.x * s0 + b.x * s1, a.y * s0 + b.y * s1, a.z * s0 + b.z * s1, a.w * s0 + b.w * s1});
}
/// Inverse of Quat::euler, in degrees.
inline Vec3 toEuler(Quat q) {
  float sx = 2 * (q.w * q.x - q.y * q.z);
  Vec3 e;
  if (std::fabs(sx) > 0.9999f) {
    e.x = std::copysign(PI / 2, sx);
    e.y = std::atan2(-2 * (q.x * q.z - q.w * q.y), 1 - 2 * (q.y * q.y + q.z * q.z));
    e.z = 0;
  } else {
    e.x = std::asin(sx);
    e.y = std::atan2(2 * (q.x * q.z + q.w * q.y), 1 - 2 * (q.x * q.x + q.y * q.y));
    e.z = std::atan2(2 * (q.x * q.y + q.w * q.z), 1 - 2 * (q.x * q.x + q.z * q.z));
  }
  return {degrees(e.x), degrees(e.y), degrees(e.z)};
}
/// Rotation whose local -Z axis looks along `dir`.
inline Quat lookRotation(Vec3 dir, Vec3 up = {0, 1, 0});

struct Mat4 {
  float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  float& at(int r, int c) { return m[c * 4 + r]; }
  float at(int r, int c) const { return m[c * 4 + r]; }
  Mat4 operator*(const Mat4& b) const {
    Mat4 o;
    for (int c = 0; c < 4; c++)
      for (int r = 0; r < 4; r++)
        o.m[c * 4 + r] = m[r] * b.m[c * 4] + m[4 + r] * b.m[c * 4 + 1] + m[8 + r] * b.m[c * 4 + 2] + m[12 + r] * b.m[c * 4 + 3];
    return o;
  }
  Vec4 operator*(Vec4 v) const {
    return {m[0] * v.x + m[4] * v.y + m[8] * v.z + m[12] * v.w, m[1] * v.x + m[5] * v.y + m[9] * v.z + m[13] * v.w,
            m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14] * v.w, m[3] * v.x + m[7] * v.y + m[11] * v.z + m[15] * v.w};
  }
  Vec3 point(Vec3 p) const { return (*this * Vec4(p, 1)).xyz(); }
  Vec3 dir(Vec3 p) const { return (*this * Vec4(p, 0)).xyz(); }
  Vec3 col(int c) const { return {m[c * 4], m[c * 4 + 1], m[c * 4 + 2]}; }

  static Mat4 translate(Vec3 t) { Mat4 o; o.m[12] = t.x; o.m[13] = t.y; o.m[14] = t.z; return o; }
  static Mat4 scale(Vec3 s) { Mat4 o; o.m[0] = s.x; o.m[5] = s.y; o.m[10] = s.z; return o; }
  static Mat4 rotate(Quat q) {
    Mat4 o;
    Vec3 x = q * Vec3(1, 0, 0), y = q * Vec3(0, 1, 0), z = q * Vec3(0, 0, 1);
    o.m[0] = x.x; o.m[1] = x.y; o.m[2] = x.z;
    o.m[4] = y.x; o.m[5] = y.y; o.m[6] = y.z;
    o.m[8] = z.x; o.m[9] = z.y; o.m[10] = z.z;
    return o;
  }
  static Mat4 trs(Vec3 t, Quat r, Vec3 s) {
    Mat4 o = rotate(r);
    for (int i = 0; i < 3; i++) { o.m[i] *= s.x; o.m[4 + i] *= s.y; o.m[8 + i] *= s.z; }
    o.m[12] = t.x; o.m[13] = t.y; o.m[14] = t.z;
    return o;
  }
  static Mat4 perspective(float fovy, float aspect, float n, float f) {
    Mat4 o;
    float t = 1.f / std::tan(fovy * 0.5f);
    o.m[0] = t / aspect; o.m[5] = t; o.m[10] = (f + n) / (n - f); o.m[11] = -1; o.m[14] = 2 * f * n / (n - f); o.m[15] = 0;
    return o;
  }
  static Mat4 ortho(float l, float r, float b, float t, float n, float f) {
    Mat4 o;
    o.m[0] = 2 / (r - l); o.m[5] = 2 / (t - b); o.m[10] = -2 / (f - n);
    o.m[12] = -(r + l) / (r - l); o.m[13] = -(t + b) / (t - b); o.m[14] = -(f + n) / (f - n);
    return o;
  }
  static Mat4 lookAt(Vec3 eye, Vec3 target, Vec3 up) {
    Vec3 f = normalize(target - eye);
    if (std::fabs(dot(f, up)) > 0.999f) up = std::fabs(f.y) > 0.9f ? Vec3(0, 0, 1) : Vec3(0, 1, 0);
    Vec3 s = normalize(cross(f, up)), u = cross(s, f);
    Mat4 o;
    o.m[0] = s.x; o.m[4] = s.y; o.m[8] = s.z;
    o.m[1] = u.x; o.m[5] = u.y; o.m[9] = u.z;
    o.m[2] = -f.x; o.m[6] = -f.y; o.m[10] = -f.z;
    o.m[12] = -dot(s, eye); o.m[13] = -dot(u, eye); o.m[14] = dot(f, eye);
    return o;
  }
};

inline Quat quatFromMat(const Mat4& m) {  // expects orthonormal rotation columns
  float t = m.at(0, 0) + m.at(1, 1) + m.at(2, 2);
  Quat q;
  if (t > 0) {
    float s = std::sqrt(t + 1) * 2;
    q = {(m.at(2, 1) - m.at(1, 2)) / s, (m.at(0, 2) - m.at(2, 0)) / s, (m.at(1, 0) - m.at(0, 1)) / s, s / 4};
  } else if (m.at(0, 0) > m.at(1, 1) && m.at(0, 0) > m.at(2, 2)) {
    float s = std::sqrt(1 + m.at(0, 0) - m.at(1, 1) - m.at(2, 2)) * 2;
    q = {s / 4, (m.at(0, 1) + m.at(1, 0)) / s, (m.at(0, 2) + m.at(2, 0)) / s, (m.at(2, 1) - m.at(1, 2)) / s};
  } else if (m.at(1, 1) > m.at(2, 2)) {
    float s = std::sqrt(1 + m.at(1, 1) - m.at(0, 0) - m.at(2, 2)) * 2;
    q = {(m.at(0, 1) + m.at(1, 0)) / s, s / 4, (m.at(1, 2) + m.at(2, 1)) / s, (m.at(0, 2) - m.at(2, 0)) / s};
  } else {
    float s = std::sqrt(1 + m.at(2, 2) - m.at(0, 0) - m.at(1, 1)) * 2;
    q = {(m.at(0, 2) + m.at(2, 0)) / s, (m.at(1, 2) + m.at(2, 1)) / s, s / 4, (m.at(1, 0) - m.at(0, 1)) / s};
  }
  return normalize(q);
}
inline Quat lookRotation(Vec3 dir, Vec3 up) {
  Mat4 v = Mat4::lookAt({0, 0, 0}, dir, up), t;  // the camera rotation is the transpose of the view rotation
  for (int r = 0; r < 3; r++)
    for (int c = 0; c < 3; c++) t.at(r, c) = v.at(c, r);
  return quatFromMat(t);
}
inline void decompose(const Mat4& m, Vec3& t, Quat& r, Vec3& s) {
  t = m.col(3);
  s = {length(m.col(0)), length(m.col(1)), length(m.col(2))};
  if (dot(cross(m.col(0), m.col(1)), m.col(2)) < 0) s.x = -s.x;
  Mat4 q;
  for (int c = 0; c < 3; c++)
    for (int i = 0; i < 3; i++) q.m[c * 4 + i] = s[c] != 0 ? m.m[c * 4 + i] / s[c] : (c == i ? 1.f : 0.f);
  r = quatFromMat(q);
}

inline Mat4 inverse(const Mat4& a) {
  const float* m = a.m;
  float s0 = m[0] * m[5] - m[4] * m[1], s1 = m[0] * m[6] - m[4] * m[2], s2 = m[0] * m[7] - m[4] * m[3];
  float s3 = m[1] * m[6] - m[5] * m[2], s4 = m[1] * m[7] - m[5] * m[3], s5 = m[2] * m[7] - m[6] * m[3];
  float c5 = m[10] * m[15] - m[14] * m[11], c4 = m[9] * m[15] - m[13] * m[11], c3 = m[9] * m[14] - m[13] * m[10];
  float c2 = m[8] * m[15] - m[12] * m[11], c1 = m[8] * m[14] - m[12] * m[10], c0 = m[8] * m[13] - m[12] * m[9];
  float det = s0 * c5 - s1 * c4 + s2 * c3 + s3 * c2 - s4 * c1 + s5 * c0;
  float d = det != 0 ? 1.f / det : 0.f;
  Mat4 o;
  o.m[0] = (m[5] * c5 - m[6] * c4 + m[7] * c3) * d;
  o.m[1] = (-m[1] * c5 + m[2] * c4 - m[3] * c3) * d;
  o.m[2] = (m[13] * s5 - m[14] * s4 + m[15] * s3) * d;
  o.m[3] = (-m[9] * s5 + m[10] * s4 - m[11] * s3) * d;
  o.m[4] = (-m[4] * c5 + m[6] * c2 - m[7] * c1) * d;
  o.m[5] = (m[0] * c5 - m[2] * c2 + m[3] * c1) * d;
  o.m[6] = (-m[12] * s5 + m[14] * s2 - m[15] * s1) * d;
  o.m[7] = (m[8] * s5 - m[10] * s2 + m[11] * s1) * d;
  o.m[8] = (m[4] * c4 - m[5] * c2 + m[7] * c0) * d;
  o.m[9] = (-m[0] * c4 + m[1] * c2 - m[3] * c0) * d;
  o.m[10] = (m[12] * s4 - m[13] * s2 + m[15] * s0) * d;
  o.m[11] = (-m[8] * s4 + m[9] * s2 - m[11] * s0) * d;
  o.m[12] = (-m[4] * c3 + m[5] * c1 - m[6] * c0) * d;
  o.m[13] = (m[0] * c3 - m[1] * c1 + m[2] * c0) * d;
  o.m[14] = (-m[12] * s3 + m[13] * s1 - m[14] * s0) * d;
  o.m[15] = (m[8] * s3 - m[9] * s1 + m[10] * s0) * d;
  return o;
}

struct Ray { Vec3 o, d; };

struct AABB {
  Vec3 lo{1e30f, 1e30f, 1e30f}, hi{-1e30f, -1e30f, -1e30f};
  void add(Vec3 p) { lo = vmin(lo, p); hi = vmax(hi, p); }
  void add(const AABB& b) { lo = vmin(lo, b.lo); hi = vmax(hi, b.hi); }
  bool valid() const { return lo.x <= hi.x; }
  Vec3 center() const { return (lo + hi) * 0.5f; }
  Vec3 extent() const { return (hi - lo) * 0.5f; }
  AABB transformed(const Mat4& m) const {
    Vec3 c = m.point(center()), e = extent(), r;
    for (int i = 0; i < 3; i++) r[i] = std::fabs(m.at(i, 0)) * e.x + std::fabs(m.at(i, 1)) * e.y + std::fabs(m.at(i, 2)) * e.z;
    AABB o;
    o.lo = c - r;
    o.hi = c + r;
    return o;
  }
  bool hit(const Ray& r, float& t) const {
    float t0 = 0, t1 = 1e30f;
    for (int i = 0; i < 3; i++) {
      float inv = 1.f / (std::fabs(r.d[i]) < 1e-9f ? 1e-9f : r.d[i]);
      float a = (lo[i] - r.o[i]) * inv, b = (hi[i] - r.o[i]) * inv;
      if (a > b) std::swap(a, b);
      t0 = std::max(t0, a);
      t1 = std::min(t1, b);
      if (t0 > t1) return false;
    }
    t = t0;
    return true;
  }
};

struct Frustum {
  Vec4 p[6];
  explicit Frustum(const Mat4& vp) {
    for (int i = 0; i < 6; i++) {
      float s = i & 1 ? -1.f : 1.f;
      int a = i / 2;
      p[i] = {vp.at(3, 0) + s * vp.at(a, 0), vp.at(3, 1) + s * vp.at(a, 1), vp.at(3, 2) + s * vp.at(a, 2), vp.at(3, 3) + s * vp.at(a, 3)};
      float l = length(p[i].xyz());
      p[i] = p[i] * (1.f / (l > 0 ? l : 1));
    }
  }
  /// `skipNear` keeps objects behind the near plane (shadow casters behind the light's view).
  bool visible(const AABB& b, bool skipNear = false) const {
    Vec3 c = b.center(), e = b.extent();
    for (int i = 0; i < 6; i++) {
      if (skipNear && i == 4) continue;
      Vec3 n = p[i].xyz();
      if (dot(n, c) + p[i].w + dot(vabs(n), e) < 0) return false;
    }
    return true;
  }
};

/// Small fast random generator (xorshift*), deterministic per seed.
struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed = 1) : s(seed * 0x9E3779B97F4A7C15ull + 0x2545F4914F6CDD1Dull) { if (!s) s = 1; }
  uint32_t next() { s ^= s >> 12; s ^= s << 25; s ^= s >> 27; return uint32_t((s * 0x2545F4914F6CDD1Dull) >> 32); }
  float f() { return float(next() >> 8) / 16777216.f; }
  float range(float a, float b) { return a + (b - a) * f(); }
  Vec3 unit() { float z = range(-1, 1), a = range(0, 2 * PI), r = std::sqrt(std::max(0.f, 1 - z * z)); return {r * std::cos(a), r * std::sin(a), z}; }
};

float noise2(float x, float y, uint32_t seed = 0);         ///< gradient noise, about -1..1
float fbm2(float x, float y, int octaves, uint32_t seed);  ///< fractal noise
float ridge2(float x, float y, int octaves, uint32_t seed);///< mountain-ridge noise, 0..1
float noise3(Vec3 p, uint32_t seed = 0);

inline Vec3 srgbToLinear(Vec3 c) { return {std::pow(std::max(c.x, 0.f), 2.2f), std::pow(std::max(c.y, 0.f), 2.2f), std::pow(std::max(c.z, 0.f), 2.2f)}; }

}  // namespace zino
