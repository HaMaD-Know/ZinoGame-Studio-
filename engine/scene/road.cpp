#include "scene/road.h"
#include <algorithm>
#include "scene/assets.h"
#include "scene/props.h"

namespace zino {

static constexpr float kPiece = 128;  // metres of road per mesh

static Vec3 spline(Vec3 a, Vec3 b, Vec3 c, Vec3 d, float t) {  // centripetal Catmull-Rom: no loops at tight corners
  auto knot = [](float t0, Vec3 p, Vec3 q) { return t0 + std::max(1e-3f, std::sqrt(length(Vec3(q.x - p.x, 0, q.z - p.z)))); };
  float t0 = 0, t1 = knot(t0, a, b), t2 = knot(t1, b, c), t3 = knot(t2, c, d);
  t = lerp(t1, t2, t);
  Vec3 A1 = a * ((t1 - t) / (t1 - t0)) + b * ((t - t0) / (t1 - t0)), A2 = b * ((t2 - t) / (t2 - t1)) + c * ((t - t1) / (t2 - t1)), A3 = c * ((t3 - t) / (t3 - t2)) + d * ((t - t2) / (t3 - t2));
  Vec3 B1 = A1 * ((t2 - t) / (t2 - t0)) + A2 * ((t - t0) / (t2 - t0)), B2 = A2 * ((t3 - t) / (t3 - t1)) + A3 * ((t - t1) / (t3 - t1));
  return B1 * ((t2 - t) / (t2 - t1)) + B2 * ((t - t1) / (t2 - t1));
}

std::shared_ptr<Road> Road::make(const RoadCfg& cfg, Vec3 origin, const std::function<float(float, float)>& ground) {
  auto r = std::make_shared<Road>();
  r->cfg = cfg;
  r->origin = origin;
  if (cfg.points.size() < (cfg.closed ? 3u : 2u)) return r;
  r->layOut(origin, ground);
  r->racingLine();
  r->build(ground);
  return r;
}
float Road::wrap(float s) const {
  if (length <= 0) return 0;
  if (!cfg.closed) return clamp(s, 0.f, length);
  s = std::fmod(s, length);
  return s < 0 ? s + length : s;
}

void Road::layOut(Vec3 o0, const std::function<float(float, float)>& ground) {
  const auto& P = cfg.points;
  int n = int(P.size()), spans = cfg.closed ? n : n - 1;
  auto pt = [&](int i) { return o0 + (cfg.closed ? P[size_t(((i % n) + n) % n)] : P[size_t(clamp(i, 0, n - 1))]).p; };
  auto ends = [&](int i) {  // open roads continue straight past their ends
    if (cfg.closed || (i >= 0 && i < n)) return pt(i);
    return i < 0 ? pt(0) * 2 - pt(1) : pt(n - 1) * 2 - pt(n - 2);
  };
  struct Raw { Vec3 p; float s, half, bank, t; int from; };
  std::vector<Raw> raw;
  float total = 0;
  for (int i = 0; i < spans; i++) {
    const RoadPoint &a = P[size_t(i)], &b = P[size_t((i + 1) % n)];
    float chord = zino::length(pt(i + 1) - pt(i));
    int m = std::max(4, int(chord / 0.5f));
    for (int k = 0; k < m; k++) {
      float t = float(k) / float(m), e = smoothstep(0, 1, t);
      Vec3 p = spline(ends(i - 1), ends(i), ends(i + 1), ends(i + 2), t);
      if (!raw.empty()) total += zino::length(Vec3(p.x - raw.back().p.x, 0, p.z - raw.back().p.z));
      float wa = a.width > 0 ? a.width : cfg.width, wb = b.width > 0 ? b.width : cfg.width;
      raw.push_back({p, total, lerp(wa, wb, e) / 2, lerp(a.bank, b.bank, e), t, i});
    }
  }
  Vec3 last = cfg.closed ? raw.front().p : pt(n - 1);
  total += zino::length(Vec3(last.x - raw.back().p.x, 0, last.z - raw.back().p.z));
  Raw end = raw.front();
  end.p = last;
  end.s = total;
  if (!cfg.closed) { end.half = (P.back().width > 0 ? P.back().width : cfg.width) / 2; end.bank = P.back().bank; }
  end.from = spans - 1;
  raw.push_back(end);
  int N = std::max(8, int(std::lround(total / 2)));
  length = total;
  step = total / float(N);
  int count = cfg.closed ? N : N + 1;
  at.assign(size_t(count), {});
  std::vector<float> y(at.size()), bank(at.size()), kv(at.size());
  // what each point switches on stays on until another point changes it
  std::vector<uint8_t> flags(size_t(spans), 0);
  uint8_t rails = RailLeft | RailRight, kind = 0;
  for (int round = 0; round < (cfg.closed ? 2 : 1); round++)
    for (int i = 0; i < spans; i++) {
      const RoadPoint& q = P[size_t(i)];
      if (!q.rail.empty()) rails = q.rail == "both" ? RailLeft | RailRight : q.rail == "left" ? +RailLeft : q.rail == "right" ? +RailRight : 0;
      if (!q.kind.empty()) kind = q.kind == "bridge" ? +Bridge : q.kind == "tunnel" ? +Tunnel : 0;
      flags[size_t(i)] = uint8_t(rails | kind);
    }
  size_t r = 0;
  for (int i = 0; i < count; i++) {
    float s = float(i) * step;
    while (r + 2 < raw.size() && raw[r + 1].s <= s) r++;
    const Raw &a = raw[r], &b = raw[r + 1];
    float t = saturate((s - a.s) / std::max(1e-4f, b.s - a.s));
    At& o = at[size_t(i)];
    o.p = lerp(a.p, b.p, t);
    o.half = lerp(a.half, b.half, t);
    o.flags = flags[size_t(a.from)];
    bank[size_t(i)] = lerp(a.bank, b.bank, t);
    y[size_t(i)] = cfg.follow ? ground(o.p.x, o.p.z) + (o.p.y - o0.y) : o.p.y;
  }
  auto idx = [&](int i) { return size_t(cfg.closed ? ((i % count) + count) % count : clamp(i, 0, count - 1)); };
  auto blur = [&](std::vector<float>& v, int reach, int times) {
    for (int k = 0; k < times; k++) {
      std::vector<float> o(v.size());
      for (int i = 0; i < count; i++) { float sum = 0; for (int j = -reach; j <= reach; j++) sum += v[idx(i + j)]; o[size_t(i)] = sum / float(reach * 2 + 1); }
      v.swap(o);
    }
  };
  if (cfg.follow) blur(y, 9, 3);
  blur(y, 3, 2);
  for (int i = 0; i < count; i++) at[size_t(i)].p.y = y[size_t(i)];
  for (int i = 0; i < count; i++) {
    Vec3 a = at[idx(i - 1)].p, b = at[size_t(i)].p, c = at[idx(i + 1)].p;
    at[size_t(i)].dir = normalize(c - a);
    Vec3 u{b.x - a.x, 0, b.z - a.z}, v{c.x - b.x, 0, c.z - b.z};
    float turn = std::atan2(u.z * v.x - u.x * v.z, u.x * v.x + u.z * v.z);  // positive: to the left
    kv[size_t(i)] = -turn / step;
  }
  if (!cfg.closed && count > 2) { at[0].dir = normalize(at[1].p - at[0].p); at.back().dir = normalize(at.back().p - at[at.size() - 2].p); }
  blur(kv, 2, 2);
  std::vector<float> lean(kv.size());
  for (size_t i = 0; i < kv.size(); i++) lean[i] = bank[i] + cfg.lean * clamp(kv[i] * 28, -1.f, 1.f);
  blur(lean, 5, 2);
  for (int i = 0; i < count; i++) {
    At& o = at[size_t(i)];
    o.curve = kv[size_t(i)];
    Vec3 flat = normalize(cross(o.dir, {0, 1, 0}));
    Quat q = Quat::axisAngle(o.dir, radians(lean[size_t(i)]));
    o.right = q * flat;
    o.up = normalize(cross(o.right, o.dir));
  }
}

/// Pulls a line through the road straight like a rubber band, then works out how fast each part can be taken.
void Road::racingLine() {
  int n = int(at.size());
  if (n < 8) return;
  auto idx = [&](int i) { return size_t(cfg.closed ? ((i % n) + n) % n : clamp(i, 0, n - 1)); };
  std::vector<float> e(at.size(), 0.f);
  for (int reach : {12, 6, 3})
    for (int k = 0; k < 160; k++)
      for (int i = 0; i < n; i++) {
        const At &a = at[idx(i - reach)], &b = at[size_t(i)], &c = at[idx(i + reach)];
        Vec3 mid = (a.p + a.right * e[idx(i - reach)] + c.p + c.right * e[idx(i + reach)]) * 0.5f;
        float want = dot(mid - b.p, b.right), lim = std::max(0.f, b.half - 1.9f);
        e[size_t(i)] = clamp(lerp(e[size_t(i)], want, 0.5f), -lim, lim);
      }
  for (int i = 0; i < n; i++) {
    At& o = at[size_t(i)];
    o.line = e[size_t(i)];
    auto q = [&](int k) { const At& a = at[idx(k)]; return a.p + a.right * e[idx(k)]; };
    Vec3 a = q(i - 3), b = q(i), c = q(i + 3), u = b - a, v = c - b;
    u.y = v.y = 0;
    float k = std::fabs(std::atan2(u.z * v.x - u.x * v.z, dot(u, v))) / std::max(0.1f, (zino::length(u) + zino::length(v)) * 0.5f);
    o.speed = std::min(90.f, std::sqrt(17.f / std::max(k, 1e-4f)));
  }
  for (int k = 0; k < 2; k++)  // brake in time for what comes next
    for (int i = n - 1; i >= 0; i--) {
      if (!cfg.closed && i == n - 1) continue;
      at[size_t(i)].speed = std::min(at[size_t(i)].speed, std::sqrt(sq(at[idx(i + 1)].speed) + 2 * 15 * step));
    }
}

Road::At Road::sample(float s) const {
  if (at.empty()) return {};
  s = wrap(s) / step;
  int n = int(at.size()), i = int(s);
  if (!cfg.closed) i = std::min(i, n - 2);
  const At &a = at[size_t(i % n)], &b = at[size_t((i + 1) % n)];
  float t = saturate(s - float(i));
  At o = a;
  o.p = lerp(a.p, b.p, t);
  o.dir = normalize(lerp(a.dir, b.dir, t));
  o.right = normalize(lerp(a.right, b.right, t));
  o.up = normalize(cross(o.right, o.dir));
  o.half = lerp(a.half, b.half, t);
  o.curve = lerp(a.curve, b.curve, t);
  o.line = lerp(a.line, b.line, t);
  o.speed = lerp(a.speed, b.speed, t);
  return o;
}
Road::Spot Road::find(Vec3 p, float hint) const {
  Spot r;
  if (at.empty()) return r;
  int n = int(at.size()), best = 0;
  float bd = 1e30f;
  auto look = [&](int from, int to) {
    for (int i = from; i <= to; i++) {
      int k = cfg.closed ? ((i % n) + n) % n : i;
      if (k < 0 || k >= n) continue;
      Vec3 d = p - at[size_t(k)].p;
      float q = d.x * d.x + d.z * d.z + d.y * d.y * 2;  // a little more for height: the road may pass over itself
      if (q < bd) { bd = q; best = k; }
    }
  };
  if (hint >= 0) look(int(hint / step) - 12, int(hint / step) + 12);
  if (hint < 0 || bd > 40 * 40) look(0, n - 1);
  const At& a = at[size_t(best)];
  r.s = wrap(float(best) * step + clamp(dot(p - a.p, a.dir), -step, step));
  r.at = sample(r.s);
  Vec3 d = p - r.at.p;
  r.side = dot(d, r.at.right);
  r.height = dot(d, r.at.up);
  return r;
}

// ---------------------------------------------------------------- meshes
void Road::build(const std::function<float(float, float)>& ground) {
  int n = int(at.size()), segs = cfg.closed ? n : n - 1, per = std::max(8, int(kPiece / step));
  auto A = [&](int i) -> const At& { return at[size_t(i % n)]; };
  auto quadSolid = [&](Vec3 a, Vec3 b, Vec3 c, Vec3 d) { uint32_t k = uint32_t(solid.size()); solid.insert(solid.end(), {a, b, c, d}); solidTris.insert(solidTris.end(), {k, k + 1, k + 2, k, k + 2, k + 3}); };
  // ---- the surface
  for (int from = 0; from < segs; from += per) {
    int to = std::min(segs, from + per);
    MeshData m, rails;
    m.simplify = false;
    const int kCols = 13;
    for (int i = from; i <= to; i++) {
      const At& a = A(i);
      float h = a.half, e = h + kEdge, s = float(i) * step;
      float u[kCols] = {-e - 1.7f, -e, -h - 0.95f, -h - 0.02f, -h * 0.72f, -h * 0.36f, 0, h * 0.36f, h * 0.72f, h + 0.02f, h + 0.95f, e, e + 1.7f};
      float y[kCols] = {-3.2f, -0.10f, -0.03f, 0, 0.02f, 0.045f, 0.05f, 0.045f, 0.02f, 0, -0.03f, -0.10f, -3.2f};  // a slight crown, so rain runs off
      auto pos = [&](int c) { return a.p + a.right * u[c] + (c == 0 || c == kCols - 1 ? Vec3(0, y[c], 0) : a.up * y[c]); };
      for (int c = 0; c < kCols; c++) {
        Vec3 side = pos(std::min(c + 1, kCols - 1)) - pos(std::max(c - 1, 0)), nrm = c == 0 ? normalize(-a.right + a.up * 0.6f) : c == kCols - 1 ? normalize(a.right + a.up * 0.6f) : normalize(cross(side, a.dir));
        uint32_t col = uint32_t(clamp(a.curve * 28 * 0.5f + 0.5f, 0.f, 1.f) * 255 + 0.5f) | uint32_t(clamp(h / 20, 0.f, 1.f) * 255 + 0.5f) << 8 | uint32_t(clamp(a.line / h * 0.5f + 0.5f, 0.f, 1.f) * 255 + 0.5f) << 16 | (a.flags & (Bridge | Tunnel) ? 0xff000000u : 0u);
        m.add(pos(c), nrm, {u[c], s}, col);
      }
      if (i < to) {
        const At& b = A(i + 1);
        float hb = b.half, eb = hb + kEdge;
        auto P = [&](const At& q, float x, float yy) { return q.p + q.right * x + q.up * yy; };
        quadSolid(P(a, -e, -0.1f), P(a, 0, 0.05f), P(b, 0, 0.05f), P(b, -eb, -0.1f));
        quadSolid(P(a, 0, 0.05f), P(a, e, -0.1f), P(b, eb, -0.1f), P(b, 0, 0.05f));
        quadSolid(P(a, -e - 1.7f, 0) - Vec3(0, 3.2f, 0), P(a, -e, -0.1f), P(b, -eb, -0.1f), P(b, -eb - 1.7f, 0) - Vec3(0, 3.2f, 0));
        quadSolid(P(a, e, -0.1f), P(a, e + 1.7f, 0) - Vec3(0, 3.2f, 0), P(b, eb + 1.7f, 0) - Vec3(0, 3.2f, 0), P(b, eb, -0.1f));
        for (int side = -1; side <= 1; side += 2)
          if (a.flags & (side < 0 ? RailLeft : RailRight) || a.flags & (Bridge | Tunnel)) {
            float xa = railAt(a) * float(side), xb = railAt(b) * float(side);
            Vec3 lo0 = P(a, xa, -0.3f), hi0 = P(a, xa, 1.6f), lo1 = P(b, xb, -0.3f), hi1 = P(b, xb, 1.6f);
            if (side < 0) quadSolid(lo0, lo1, hi1, hi0); else quadSolid(lo0, hi0, hi1, lo1);
          }
      }
    }
    for (int i = 0; i < to - from; i++)
      for (int c = 0; c + 1 < kCols; c++) { uint32_t a = uint32_t(i * kCols + c), b = a + kCols; m.i.insert(m.i.end(), {a, a + 1, b + 1, a, b + 1, b}); }
    for (int stepBy : {2, 4}) {
      MeshData::Lod l;
      l.error = stepBy == 2 ? 0.05f : 0.2f;
      for (int i = 0; i < to - from; i += stepBy)
        for (int c = 0; c + 1 < kCols; c++) { uint32_t a = uint32_t(i * kCols + c), b = uint32_t(std::min(i + stepBy, to - from) * kCols + c); l.i.insert(l.i.end(), {a, a + 1, b + 1, a, b + 1, b}); }
      m.lods.push_back(std::move(l));
    }
    m.computeBox();
    // ---- rails, bridges and tunnels
    props::Builder k(rails);
    for (int side = -1; side <= 1; side += 2) {
      uint8_t bit = side < 0 ? RailLeft : RailRight;
      float sd = float(side);
      for (int i = from; i < to; i++) {
        const At &a = A(i), &b = A(i + 1);
        if (!(a.flags & bit) || (a.flags & Tunnel)) continue;
        bool first = i == 0 && !cfg.closed ? true : !(A(i + n - 1).flags & bit), last = !(b.flags & bit) || (!cfg.closed && i == segs - 1);
        auto P = [&](const At& q, float out, float y) { return q.p + q.right * (sd * (railAt(q) + out)) + q.up * y; };
        bool stone = cfg.rail == "stone", neon = cfg.rail == "neon";
        if (cfg.rail == "metal" && !(a.flags & Bridge)) {
          k.paint({0.42f, 0.44f, 0.46f}, 0.42f, 0.9f);
          static const float prof[][2] = {{0, 0.42f}, {-0.07f, 0.47f}, {-0.07f, 0.53f}, {0, 0.58f}, {0, 0.62f}, {-0.07f, 0.67f}, {-0.07f, 0.73f}, {0, 0.78f}};
          for (int q = 0; q + 1 < 8; q++) k.quad(P(a, prof[q][0], prof[q][1]), P(b, prof[q][0], prof[q][1]), P(b, prof[q + 1][0], prof[q + 1][1]), P(a, prof[q + 1][0], prof[q + 1][1]), side > 0);
          k.quad(P(a, 0.03f, 0.42f), P(b, 0.03f, 0.42f), P(b, 0.03f, 0.78f), P(a, 0.03f, 0.78f), side < 0);
          if (i % 2 == 0) {
            k.paint({0.30f, 0.31f, 0.33f}, 0.6f, 0.7f);
            k.box(P(a, 0.12f, 0.2f), a.right * 0.07f, a.up * 0.62f, a.dir * 0.06f);
            if (i % 8 == 0) { k.paint(side > 0 ? Vec3(0.9f, 0.1f, 0.02f) : Vec3(0.9f, 0.5f, 0.03f), 0.3f, 0, -2.5f); k.box(P(a, 0.02f, 0.88f), a.right * 0.03f, a.up * 0.07f, a.dir * 0.05f); }
          }
        } else if (stone) {  // whitewashed blocks with black bands, as on hill roads
          if (i % 2) continue;
          Vec3 c = (P(a, 0.12f, 0) + P(b, 0.12f, 0)) * 0.5f;
          bool black = (i / 2) % 2;
          k.paint(black ? Vec3(0.035f, 0.035f, 0.04f) : Vec3(0.72f, 0.70f, 0.64f), 0.85f, 0);
          k.box(c + a.up * 0.28f, a.right * 0.22f, a.up * 0.52f, a.dir * 0.82f);
          k.paint(black ? Vec3(0.72f, 0.55f, 0.03f) : Vec3(0.60f, 0.58f, 0.52f), 0.85f, 0);
          k.box(c + a.up * 0.83f, a.right * 0.25f, a.up * 0.05f, a.dir * 0.85f);
        } else {  // concrete barrier
          int band = (i / 2) % 2;
          Vec3 col = a.flags & Bridge && !neon ? Vec3(0.52f, 0.50f, 0.46f) : band ? Vec3(0.62f, 0.45f, 0.03f) : Vec3(0.04f, 0.04f, 0.045f);
          k.paint(neon ? Vec3(0.20f, 0.20f, 0.22f) : Vec3(0.48f, 0.47f, 0.44f), 0.85f, 0);
          k.quad(P(a, -0.22f, -0.1f), P(b, -0.22f, -0.1f), P(b, -0.22f, 0.12f), P(a, -0.22f, 0.12f), side > 0);
          k.quad(P(a, -0.22f, 0.12f), P(b, -0.22f, 0.12f), P(b, -0.03f, 0.36f), P(a, -0.03f, 0.36f), side > 0);
          k.quad(P(a, 0.08f, 0.95f), P(b, 0.08f, 0.95f), P(b, 0.26f, 0.95f), P(a, 0.26f, 0.95f), side > 0);
          k.quad(P(a, 0.26f, -0.6f), P(b, 0.26f, -0.6f), P(b, 0.26f, 0.95f), P(a, 0.26f, 0.95f), side < 0);
          if (neon) {
            k.quad(P(a, -0.03f, 0.36f), P(b, -0.03f, 0.36f), P(b, 0.03f, 0.66f), P(a, 0.03f, 0.66f), side > 0);
            k.paint(side < 0 ? Vec3(1.f, 0.05f, 0.45f) : Vec3(0.03f, 0.65f, 1.f), 0.4f, 0, 7);
            k.quad(P(a, 0.02f, 0.66f), P(b, 0.02f, 0.66f), P(b, 0.03f, 0.74f), P(a, 0.03f, 0.74f), side > 0);
            k.paint({0.20f, 0.20f, 0.22f}, 0.85f, 0);
            k.quad(P(a, 0.03f, 0.74f), P(b, 0.03f, 0.74f), P(b, 0.08f, 0.95f), P(a, 0.08f, 0.95f), side > 0);
          } else {
            k.paint(col, 0.75f, 0);
            k.quad(P(a, -0.03f, 0.36f), P(b, -0.03f, 0.36f), P(b, 0.08f, 0.95f), P(a, 0.08f, 0.95f), side > 0);
          }
          if (first) { k.paint({0.48f, 0.47f, 0.44f}, 0.85f, 0); k.box(P(a, 0.08f, 0.42f), a.right * 0.18f, a.up * 0.52f, a.dir * 0.05f); }
          if (last) { k.paint({0.48f, 0.47f, 0.44f}, 0.85f, 0); k.box(P(b, 0.08f, 0.42f), a.right * 0.18f, a.up * 0.52f, a.dir * 0.05f); }
        }
      }
    }
    for (int i = from; i < to; i++) {
      const At &a = A(i), &b = A(i + 1);
      if (a.flags & Bridge) {
        auto P = [&](const At& q, float x, float y) { return q.p + q.right * x + q.up * y; };
        float ea = a.half + kEdge + 0.05f, eb = b.half + kEdge + 0.05f;
        k.paint({0.44f, 0.42f, 0.38f}, 0.9f, 0);
        for (int side = -1; side <= 1; side += 2) { float x = float(side); k.quad(P(a, ea * x, -0.05f), P(b, eb * x, -0.05f), P(b, eb * x, -1.1f), P(a, ea * x, -1.1f), side > 0); k.quad(P(a, ea * x, -1.1f), P(b, eb * x, -1.1f), P(b, eb * 0.4f * x, -2.0f), P(a, ea * 0.4f * x, -2.0f), side > 0); }
        k.quad(P(a, -ea * 0.4f, -2.0f), P(b, -eb * 0.4f, -2.0f), P(b, eb * 0.4f, -2.0f), P(a, ea * 0.4f, -2.0f), true);
        if (i % 11 == 5) {
          float floor = ground(a.p.x, a.p.z) - 3, top = a.p.y - 1.8f;
          if (top - floor > 1.5f) {
            Vec3 mid{a.p.x, (top + floor) / 2, a.p.z}, flat = normalize(Vec3(a.dir.x, 0, a.dir.z)), out = normalize(cross(flat, {0, 1, 0}));
            k.box(mid, out * (ea * 0.38f), Vec3(0, (top - floor) / 2, 0), flat * 0.7f);
            k.box({a.p.x, top - 0.3f, a.p.z}, out * (ea * 0.55f), Vec3(0, 0.45f, 0), flat * 0.9f);
          }
        }
      }
      if (a.flags & Tunnel) {
        const int arc = 12;
        auto ring = [&](const At& q, float grow, int j) {
          float t = float(j) / arc, ang = PI * t, r = q.half + kEdge + grow, high = 6.4f + grow;
          float c = std::cos(ang), sn = std::sin(ang);
          c = (c < 0 ? -1.f : 1.f) * std::pow(std::fabs(c), 0.62f);
          sn = std::pow(sn, 0.8f);
          return q.p + q.right * (c * r) + q.up * (sn * high - (j == 0 || j == arc ? 0.6f : 0.f));
        };
        for (int j = 0; j < arc; j++) {
          bool tile = j < 2 || j >= arc - 2;
          k.paint(tile ? Vec3(0.60f, 0.56f, 0.46f) : Vec3(0.26f, 0.25f, 0.24f), tile ? 0.35f : 0.9f, 0);
          k.quad(ring(a, 0, j), ring(b, 0, j), ring(b, 0, j + 1), ring(a, 0, j + 1), true);
          float g0 = 2.4f + 1.6f * noise2(float(i) * 0.35f, float(j) * 0.9f, 5), g1 = 2.4f + 1.6f * noise2(float(i + 1) * 0.35f, float(j) * 0.9f, 5);
          float h0 = 2.4f + 1.6f * noise2(float(i) * 0.35f, float(j + 1) * 0.9f, 5), h1 = 2.4f + 1.6f * noise2(float(i + 1) * 0.35f, float(j + 1) * 0.9f, 5);
          float sh = 0.8f + 0.4f * noise2(float(i) * 0.8f, float(j) * 1.7f, 9);
          k.paint(Vec3(0.20f, 0.17f, 0.13f) * sh, 0.95f, 0);
          k.quad(ring(a, g0, j), ring(b, g1, j), ring(b, h1, j + 1), ring(a, h0, j + 1), false);
        }
        bool in = !(A(i + n - 1).flags & Tunnel) || (!cfg.closed && i == 0), out = !(b.flags & Tunnel) || (!cfg.closed && i == segs - 1);
        for (int e = 0; e < 2; e++) {
          if (e ? !out : !in) continue;
          const At& q = e ? b : a;
          Vec3 push = q.dir * (e ? 0.6f : -0.6f);
          for (int j = 0; j < arc; j++) {
            k.paint(j % 2 ? Vec3(0.62f, 0.45f, 0.03f) : Vec3(0.05f, 0.05f, 0.055f), 0.8f, 0);
            k.quad(ring(q, 0, j) + push, ring(q, 0, j + 1) + push, ring(q, 0.9f, j + 1) + push, ring(q, 0.9f, j) + push, e == 0);
            k.paint({0.42f, 0.38f, 0.32f}, 0.9f, 0);
            k.quad(ring(q, 0.9f, j) + push, ring(q, 0.9f, j + 1) + push, ring(q, 4.4f, j + 1) - push * 2, ring(q, 4.4f, j) - push * 2, e == 0);
            k.quad(ring(q, 0, j) + push, ring(q, 0, j + 1) + push, ring(q, 0, j + 1), ring(q, 0, j), e != 0);
          }
        }
        if (i % 4 == 1) {
          Vec3 top = a.p + a.up * 6.1f;
          k.paint({1.f, 0.62f, 0.25f}, 0.4f, 0, 14);
          for (int side = -1; side <= 1; side += 2) k.box(top + a.right * (float(side) * a.half * 0.42f) - a.up * 0.12f, a.right * 0.22f, a.up * 0.05f, a.dir * 0.9f);
          if (i % 8 == 1) lamps.push_back(top - a.up * 0.8f);
        }
      }
    }
    Piece piece;
    piece.surface = std::make_shared<MeshAsset>();
    piece.surface->data = std::move(m);
    if (!rails.i.empty()) { rails.computeBox(); piece.rails = std::make_shared<MeshAsset>(); piece.rails->data = std::move(rails); }
    pieces.push_back(std::move(piece));
  }
}
}  // namespace zino
