// Solid 3D text from the outlines of the built-in font.
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#ifdef __clang__
#pragma clang diagnostic ignored "-Wunused-function"
#else
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "stb_truetype.h"
#include "core/log.h"
#include "scene/props.h"


namespace zino::props {
namespace {
using Loop = std::vector<Vec2>;
float area(const Loop& l) { float a = 0; for (size_t i = 0; i < l.size(); i++) { Vec2 p = l[i], q = l[(i + 1) % l.size()]; a += p.x * q.y - q.x * p.y; } return a / 2; }
float cross2(Vec2 a, Vec2 b, Vec2 c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); }
bool inside(const Loop& l, Vec2 p) { bool in = false; for (size_t i = 0, j = l.size() - 1; i < l.size(); j = i++) if ((l[i].y > p.y) != (l[j].y > p.y) && p.x < (l[j].x - l[i].x) * (p.y - l[i].y) / (l[j].y - l[i].y) + l[i].x) in = !in; return in; }
/// Moves every edge outwards to make the letters heavier.
Loop fatter(const Loop& l, float d) {
  Loop o;
  size_t n = l.size();
  for (size_t i = 0; i < n; i++) {
    Vec2 a = l[(i + n - 1) % n], b = l[i], c = l[(i + 1) % n], u = b - a, v = c - b;
    float lu = std::max(1e-5f, length(u)), lv = std::max(1e-5f, length(v));
    Vec2 nu{u.y / lu, -u.x / lu}, nv{v.y / lv, -v.x / lv}, m = nu + nv;
    float k = 2 / std::max(0.7f, m.x * m.x + m.y * m.y);
    o.push_back(b + m * (d * k));
  }
  return o;
}
/// Cuts a simple outline into triangles by clipping ears.
void triangulate(const Loop& p, const std::function<void(Vec2, Vec2, Vec2)>& out) {
  std::vector<size_t> id(p.size());
  for (size_t i = 0; i < id.size(); i++) id[i] = i;
  size_t guard = p.size() * p.size() + 10, i = 0;
  while (id.size() > 3 && guard--) {
    size_t n = id.size();
    i %= n;
    Vec2 a = p[id[(i + n - 1) % n]], b = p[id[i]], c = p[id[(i + 1) % n]];
    bool ear = cross2(a, b, c) > 1e-9f;
    for (size_t k = 0; ear && k < n; k++) {
      Vec2 q = p[id[k]];
      auto same = [](Vec2 s, Vec2 t) { return std::fabs(s.x - t.x) + std::fabs(s.y - t.y) < 1e-7f; };
      if (same(q, a) || same(q, b) || same(q, c)) continue;
      if (cross2(a, b, q) >= 0 && cross2(b, c, q) >= 0 && cross2(c, a, q) >= 0) ear = false;
    }
    if (ear) { out(a, b, c); id.erase(id.begin() + long(i)); }
    else if (std::fabs(cross2(a, b, c)) <= 1e-9f) id.erase(id.begin() + long(i));
    else i++;
  }
  if (id.size() == 3) out(p[id[0]], p[id[1]], p[id[2]]);
}
}  // namespace

MeshData letters(const std::string& name) {
  MeshData m;
  bool italic = name.rfind("italic:", 0) == 0;
  std::string text = name.substr(name.find(':') + 1);
  size_t size;
  const unsigned char* ttf = zinoEmbedded("Rubik.ttf", &size);
  stbtt_fontinfo f;
  if (!ttf || !stbtt_InitFont(&f, ttf, stbtt_GetFontOffsetForIndex(ttf, 0))) return m;
  float sc = stbtt_ScaleForMappingEmToPixels(&f, 1) * 1.4f, x = 0;  // capitals are about one unit tall
  const float half = 0.13f, bold = 0.032f;
  int before = 0;
  for (size_t i = 0; i < text.size() && i < 60;) {
    unsigned char ch = (unsigned char)text[i++];
    int cp = ch;
    if (ch >= 0xC0) { int n = ch >= 0xF0 ? 3 : ch >= 0xE0 ? 2 : 1; cp = ch & (0x3F >> n); while (n-- && i < text.size()) cp = cp << 6 | (text[i++] & 0x3F); }
    if (before) x += float(stbtt_GetCodepointKernAdvance(&f, before, cp)) * sc;
    before = cp;
    stbtt_vertex* v = nullptr;
    int n = stbtt_GetCodepointShape(&f, cp, &v), adv, lsb;
    std::vector<Loop> loops;
    Vec2 pen;
    for (int k = 0; k < n; k++) {
      Vec2 to{float(v[k].x) * sc, float(v[k].y) * sc}, c{float(v[k].cx) * sc, float(v[k].cy) * sc};
      if (v[k].type == STBTT_vmove) loops.emplace_back();
      else if (v[k].type == STBTT_vcurve) { for (int s = 1; s < 5; s++) { float t = float(s) / 5; loops.back().push_back(pen * ((1 - t) * (1 - t)) + c * (2 * t * (1 - t)) + to * (t * t)); } }
      if (!loops.empty()) loops.back().push_back(to);
      pen = to;
    }
    stbtt_FreeShape(&f, v);
    std::vector<Loop> outer, holes;
    for (auto& l : loops) {
      Loop c;
      for (auto& p : l) if (c.empty() || length(p - c.back()) > 1e-4f) c.push_back(p);
      while (c.size() > 1 && length(c.front() - c.back()) < 1e-4f) c.pop_back();
      if (c.size() < 3) continue;
      std::reverse(c.begin(), c.end());  // TrueType outlines run clockwise; here solid is counter-clockwise
      c = fatter(c, bold);
      (area(c) > 0 ? outer : holes).push_back(c);
    }
    auto P = [&](Vec2 p, float z) { return Vec3(x + p.x + (italic ? p.y * 0.22f : 0), p.y, z); };
    for (auto* set : {&outer, &holes})
      for (auto& l : *set)
        for (size_t k = 0; k < l.size(); k++) {
          Vec3 a = P(l[k], half), b = P(l[(k + 1) % l.size()], half), c = b - Vec3(0, 0, half * 2), d = a - Vec3(0, 0, half * 2), nr = normalize(cross(d - a, b - a));
          uint32_t q = m.add(a, nr); m.add(d, nr); m.add(c, nr); m.add(b, nr);
          m.quad(q, q + 1, q + 2, q + 3);
        }
    for (auto& o : outer) {  // join each hole to its outline with a cut, rightmost first
      std::vector<Loop> mine;
      for (auto& h : holes) if (inside(o, h[0])) mine.push_back(h);
      auto right = [](const Loop& l) { float r = -1e9f; for (auto& p : l) r = std::max(r, p.x); return r; };
      std::sort(mine.begin(), mine.end(), [&](auto& a, auto& b) { return right(a) > right(b); });
      Loop l = o;
      for (auto& h : mine) {
        size_t a = 0, b = 0;
        for (size_t k = 0; k < h.size(); k++) if (h[k].x > h[a].x) a = k;
        float best = 1e9f;
        for (size_t k = 0; k < l.size(); k++) {
          if (l[k].x < h[a].x) continue;
          float d = length(l[k] - h[a]);
          if (d >= best) continue;
          bool clear = true;  // nothing may cross the cut
          for (size_t e = 0; clear && e < l.size(); e++) { size_t g = (e + 1) % l.size(); if (e == k || g == k) continue; if (cross2(h[a], l[k], l[e]) * cross2(h[a], l[k], l[g]) < 0 && cross2(l[e], l[g], h[a]) * cross2(l[e], l[g], l[k]) < 0) clear = false; }
          if (clear) { best = d; b = k; }
        }
        Loop j(l.begin(), l.begin() + long(b) + 1);
        for (size_t k = 0; k <= h.size(); k++) j.push_back(h[(a + k) % h.size()]);
        j.insert(j.end(), l.begin() + long(b), l.end());
        l.swap(j);
      }
      triangulate(l, [&](Vec2 a, Vec2 b, Vec2 c) {
        uint32_t q = m.add(P(a, half), {0, 0, 1}); m.add(P(b, half), {0, 0, 1}); m.add(P(c, half), {0, 0, 1}); m.tri(q, q + 1, q + 2);
        q = m.add(P(a, -half), {0, 0, -1}); m.add(P(b, -half), {0, 0, -1}); m.add(P(c, -half), {0, 0, -1}); m.tri(q, q + 2, q + 1);
      });
    }
    stbtt_GetCodepointHMetrics(&f, cp, &adv, &lsb);
    x += float(adv) * sc + bold * 1.6f;
  }
  if (m.v.empty()) return m;
  m.computeBox();
  Vec3 c = m.box.center();
  for (auto& v : m.v) { v.pos.x -= c.x; v.pos.y -= 0.5f; }
  m.computeBox();
  return m;
}
}  // namespace zino::props
