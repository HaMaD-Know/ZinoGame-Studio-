#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#ifdef __clang__
#pragma clang diagnostic ignored "-Wunused-function"
#else
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include <cstring>
#include "stb_truetype.h"
#include "render/renderer.h"

namespace zino {
static constexpr float kBase = 44;  // glyphs are rasterised at this pixel height

void Font::init(const unsigned char* ttf, size_t) {
  stbtt_fontinfo f;
  if (!stbtt_InitFont(&f, ttf, stbtt_GetFontOffsetForIndex(ttf, 0))) return;
  float sc = stbtt_ScaleForPixelHeight(&f, kBase);
  const int W = 1024, H = 1024, PAD = 8;
  std::vector<uint8_t> px(W * H, 0);
  index_.assign(0x2200, -1);
  int x = 1, y = 1, row = 0;
  auto put = [&](uint32_t cp) {
    if (!stbtt_FindGlyphIndex(&f, int(cp))) return;
    int w = 0, h = 0, ox = 0, oy = 0, adv = 0, lsb = 0;
    stbtt_GetCodepointHMetrics(&f, int(cp), &adv, &lsb);
    uint8_t* sdf = stbtt_GetCodepointSDF(&f, sc, int(cp), PAD, 128, 128.f / PAD, &w, &h, &ox, &oy);
    if (x + w + 1 >= W) { x = 1; y += row + 1; row = 0; }
    if (y + h + 1 >= H) { stbtt_FreeSDF(sdf, nullptr); return; }
    for (int j = 0; j < h; j++) memcpy(&px[(y + j) * W + x], sdf + j * w, w);
    Glyph g{float(ox), float(oy), float(ox + w), float(oy + h), float(x) / W, float(y) / H, float(x + w) / W, float(y + h) / H, adv * sc};
    if (cp < index_.size()) index_[cp] = int(g_.size());
    g_.push_back(g);
    x += w + 1;
    row = std::max(row, h);
    if (sdf) stbtt_FreeSDF(sdf, nullptr);
  };
  for (uint32_t c = 32; c < 127; c++) put(c);
  for (uint32_t c = 0xA0; c < 0x180; c++) put(c);
  for (uint32_t c : {0x2013u, 0x2014u, 0x2018u, 0x2019u, 0x201Cu, 0x201Du, 0x2022u, 0x2026u, 0x20ACu}) put(c);
  atlas = gfx::texture2D(W, H, gfx::Fmt::R8, 0, px.data());
}
int Font::find(uint32_t cp) const {
  int i = cp < index_.size() ? index_[cp] : -1;
  return i >= 0 ? i : (index_.size() > '?' ? index_['?'] : -1);
}
static uint32_t nextCp(const std::string& s, size_t& i) {
  unsigned char c = s[i++];
  if (c < 0x80) return c;
  int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
  uint32_t cp = c & (0x3F >> n);
  while (n-- && i < s.size()) cp = cp << 6 | (s[i++] & 0x3F);
  return cp;
}
float Font::measure(const std::string& s, float px) const {
  float w = 0;
  for (size_t i = 0; i < s.size();) { int g = find(nextCp(s, i)); if (g >= 0) w += g_[g].adv; }
  return w * px / kBase;
}
static Vec4 ndc(float x, float y, int W, int H) { return {x / W * 2 - 1, 1 - y / H * 2, 0, 0}; }
static void quad(std::vector<UIQuad>& o, const Vec2 p[4], const Vec2 uv[4], const Vec4 box[4], Vec4 c, Vec4 mode, int W, int H) {
  for (int k : {0, 1, 2, 0, 2, 3}) { Vec4 q = ndc(p[k].x, p[k].y, W, H); o.push_back({{q.x, q.y, uv[k].x, uv[k].y}, c, mode, box[k]}); }
}
void Font::text(std::vector<UIQuad>& out, const std::string& s, float x, float y, float px, Vec4 c, float bold, int W, int H) const {
  float k = px / kBase;
  Vec4 b[4];
  for (size_t i = 0; i < s.size();) {
    int gi = find(nextCp(s, i));
    if (gi < 0) continue;
    const Glyph& g = g_[gi];
    if (g.x1 > g.x0) {
      Vec2 p[4] = {{x + g.x0 * k, y + g.y0 * k}, {x + g.x1 * k, y + g.y0 * k}, {x + g.x1 * k, y + g.y1 * k}, {x + g.x0 * k, y + g.y1 * k}};
      Vec2 t[4] = {{g.u0, g.v0}, {g.u1, g.v0}, {g.u1, g.v1}, {g.u0, g.v1}};
      quad(out, p, t, b, c, {1, bold, 0, 0}, W, H);
    }
    x += g.adv * k;
  }
}
void uiBox(std::vector<UIQuad>& out, float x, float y, float w, float h, float r, Vec4 c, int W, int H) {
  Vec2 p[4] = {{x - 1, y - 1}, {x + w + 1, y - 1}, {x + w + 1, y + h + 1}, {x - 1, y + h + 1}}, t[4];
  float hx = w / 2, hy = h / 2;
  Vec4 b[4] = {{-hx - 1, -hy - 1, hx, hy}, {hx + 1, -hy - 1, hx, hy}, {hx + 1, hy + 1, hx, hy}, {-hx - 1, hy + 1, hx, hy}};
  quad(out, p, t, b, c, {0, std::min(r, std::min(hx, hy)), 0, 0}, W, H);
}
void uiSoft(std::vector<UIQuad>& out, float x, float y, float w, float h, float r, float soft, Vec4 c, int W, int H) {
  float hx = w / 2, hy = h / 2, cx = x + hx, cy = y + hy, ex = hx + soft, ey = hy + soft;
  Vec2 p[4] = {{cx - ex, cy - ey}, {cx + ex, cy - ey}, {cx + ex, cy + ey}, {cx - ex, cy + ey}}, t[4];
  Vec4 b[4] = {{-ex, -ey, hx, hy}, {ex, -ey, hx, hy}, {ex, ey, hx, hy}, {-ex, ey, hx, hy}};
  quad(out, p, t, b, c, {0, std::min(r, std::min(hx, hy)), soft, 0}, W, H);
}
void uiFrame(std::vector<UIQuad>& out, float x, float y, float w, float h, float r, float thick, Vec4 c, int W, int H) {
  size_t at = out.size();
  uiBox(out, x, y, w, h, r, c, W, H);
  for (; at < out.size(); at++) out[at].mode.w = thick;
}
void uiPicture(std::vector<UIQuad>& out, float x, float y, float w, float h, float r, Vec2 uv0, Vec2 uv1, Vec4 c, int W, int H) {
  float hx = w / 2, hy = h / 2;
  Vec2 p[4] = {{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}}, t[4] = {uv0, {uv1.x, uv0.y}, uv1, {uv0.x, uv1.y}};
  Vec4 b[4] = {{-hx, -hy, hx, hy}, {hx, -hy, hx, hy}, {hx, hy, hx, hy}, {-hx, hy, hx, hy}};
  quad(out, p, t, b, c, {5, std::min(r, std::min(hx, hy)), 0, 0}, W, H);
}
void uiRing(std::vector<UIQuad>& out, float cx, float cy, float r, float th, Vec4 c, int W, int H, float from, float to) {
  float e = r + th;
  Vec2 p[4] = {{cx - e, cy - e}, {cx + e, cy - e}, {cx + e, cy + e}, {cx - e, cy + e}}, t[4];
  Vec4 b[4] = {{-e, -e, r, r}, {e, -e, r, r}, {e, e, r, r}, {-e, e, r, r}};
  quad(out, p, t, b, c, {2, th, from, to - from}, W, H);
}
void uiKey(std::vector<UIQuad>& out, float cx, float cy, float r, float radius, Vec4 c, float press, int W, int H) {
  float e = r * 1.25f;  // room for the shadow
  Vec2 p[4] = {{cx - e, cy - e}, {cx + e, cy - e}, {cx + e, cy + e}, {cx - e, cy + e}}, t[4];
  Vec4 b[4] = {{-e, -e, r, r}, {e, -e, r, r}, {e, e, r, r}, {-e, e, r, r}};
  quad(out, p, t, b, c, {4, std::min(radius, r), press, 0}, W, H);
}
void uiIcon(std::vector<UIQuad>& out, float cx, float cy, float r, int icon, Vec4 c, int W, int H, int turn) {
  Vec2 p[4] = {{cx - r, cy - r}, {cx + r, cy - r}, {cx + r, cy + r}, {cx - r, cy + r}}, t[4];
  Vec4 b[4];
  static const float x[4] = {-1, 1, 1, -1}, y[4] = {-1, -1, 1, 1};
  for (int i = 0; i < 4; i++) { int k = (i - turn + 8) % 4; b[i] = {x[k], y[k], 0, 0}; }
  quad(out, p, t, b, c, {3, float(icon), 0, 0}, W, H);
}
void uiLine(std::vector<UIQuad>& out, Vec2 a, Vec2 b, float th, Vec4 c, int W, int H) {
  Vec2 d = b - a;
  float l = length(d), hx = l / 2 + th / 2, hy = th / 2;
  if (l < 1e-3f) d = {1, 0}; else d = d * (1 / l);
  Vec2 m = (a + b) * 0.5f, n{-d.y, d.x}, t[4];
  Vec2 p[4] = {m - d * (hx + 1) - n * (hy + 1), m + d * (hx + 1) - n * (hy + 1), m + d * (hx + 1) + n * (hy + 1), m - d * (hx + 1) + n * (hy + 1)};
  Vec4 q[4] = {{-hx - 1, -hy - 1, hx, hy}, {hx + 1, -hy - 1, hx, hy}, {hx + 1, hy + 1, hx, hy}, {-hx - 1, hy + 1, hx, hy}};
  quad(out, p, t, q, c, {0, hy, 0, 0}, W, H);
}
}  // namespace zino
