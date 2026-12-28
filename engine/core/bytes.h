// Zino Engine - compact binary messages for playing over a network.
#pragma once
#include <cstring>
#include <string>
#include "core/math.h"

namespace zino {

struct Writer {
  std::string b;
  void u8(uint32_t v) { b.push_back(char(v)); }
  void u16(uint32_t v) { u8(v); u8(v >> 8); }
  void u32(uint32_t v) { u16(v); u16(v >> 16); }
  void var(uint32_t v) { while (v > 127) { u8(v | 128); v >>= 7; } u8(v); }
  void f32(float v) { uint32_t k; std::memcpy(&k, &v, 4); u32(k); }
  void str(const std::string& s) { var(uint32_t(s.size())); b += s; }
  void vec(Vec3 v) { f32(v.x); f32(v.y); f32(v.z); }
  /// 24 bits per axis: steps of 2 mm within 16 km
  void pos(Vec3 v) { for (int i = 0; i < 3; i++) { uint32_t k = uint32_t(int32_t(std::lround(clamp(v[i], -16000.f, 16000.f) * 512))); u16(k); u8(k >> 16); } }
  /// The three smaller parts in 15 bits each
  void rot(Quat q) {
    float a[4] = {q.x, q.y, q.z, q.w};
    int big = 0;
    for (int i = 1; i < 4; i++) if (std::fabs(a[i]) > std::fabs(a[big])) big = i;
    float s = a[big] < 0 ? -1.f : 1.f;
    uint64_t k = uint64_t(big);
    for (int i = 0, n = 2; i < 4; i++) if (i != big) { k |= uint64_t(uint32_t(std::lround(saturate(a[i] * s * 0.70710678f + 0.5f) * 32767))) << n; n += 15; }
    for (int i = 0; i < 6; i++) u8(uint32_t(k >> (8 * i)) & 255);
  }
};

/// Reading past the end gives zeros and sets `bad`: messages come from other people's computers.
struct Reader {
  const uint8_t* p;
  const uint8_t* end;
  bool bad = false;
  Reader(const uint8_t* d, size_t n) : p(d), end(d + n) {}
  bool more() const { return !bad && p < end; }
  uint32_t u8() { if (p >= end) { bad = true; return 0; } return *p++; }
  uint32_t u16() { uint32_t a = u8(); return a | u8() << 8; }
  uint32_t u32() { uint32_t a = u16(); return a | u16() << 16; }
  uint32_t var() { uint32_t v = 0; for (int s = 0; s < 35; s += 7) { uint32_t k = u8(); v |= (k & 127) << s; if (!(k & 128)) return v; } bad = true; return 0; }
  float f32() { uint32_t k = u32(); float v; std::memcpy(&v, &k, 4); if (!std::isfinite(v)) { bad = true; return 0; } return v; }
  std::string str(size_t most = 60000) { size_t n = var(); if (n > most || n > size_t(end - p)) { bad = true; return {}; } std::string s(reinterpret_cast<const char*>(p), n); p += n; return s; }
  Vec3 vec() { Vec3 v; v.x = f32(); v.y = f32(); v.z = f32(); return v; }
  Vec3 pos() { Vec3 v; for (int i = 0; i < 3; i++) { uint32_t k = u16(); k |= u8() << 16; v[i] = float(int32_t(k << 8) >> 8) / 512; } return v; }
  Quat rot() {
    uint64_t k = 0;
    for (int i = 0; i < 6; i++) k |= uint64_t(u8()) << (8 * i);
    int big = int(k & 3);
    float a[4]{}, sum = 0;
    for (int i = 0, n = 2; i < 4; i++) if (i != big) { a[i] = (float((k >> n) & 32767) / 32767 - 0.5f) * 1.41421356f; sum += a[i] * a[i]; n += 15; }
    a[big] = std::sqrt(std::max(0.f, 1 - sum));
    return normalize(Quat{a[0], a[1], a[2], a[3]});
  }
};
}  // namespace zino
