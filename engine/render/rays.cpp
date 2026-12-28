#include "render/rays.h"
#include <algorithm>
#include <cstring>

namespace zino {
namespace {
constexpr int W = RayScene::kWidth;
float area(const AABB& b) { Vec3 d = b.hi - b.lo; return d.x < 0 ? 0 : d.x * d.y + d.y * d.z + d.z * d.x; }
void join(AABB& a, const AABB& b) { a.lo = vmin(a.lo, b.lo); a.hi = vmax(a.hi, b.hi); }
AABB none() { AABB b; b.lo = Vec3(1e30f); b.hi = Vec3(-1e30f); return b; }
int leafRef(int first, int count) { return -(first * 4 + count - 1) - 1; }
/// A direction in 24 bits, stored exactly as a float
float packDir(Vec3 n) {
  float s = std::fabs(n.x) + std::fabs(n.y) + std::fabs(n.z);
  if (s < 1e-12f) return 0;
  n = n / s;
  float x = n.x, y = n.y;
  if (n.z < 0) { x = (1 - std::fabs(n.y)) * (n.x >= 0 ? 1.f : -1.f); y = (1 - std::fabs(n.x)) * (n.y >= 0 ? 1.f : -1.f); }
  return std::floor((x * 0.5f + 0.5f) * 4095 + 0.5f) + std::floor((y * 0.5f + 0.5f) * 4095 + 0.5f) * 4096;
}
float packUV(Vec2 u) { auto k = [](float v) { return std::floor(clamp(v, 0.f, 1.f) * 4095 + 0.5f); }; return k(u.x) + k(u.y) * 4096; }
/// Four texels per node. An empty side becomes a point that no ray reaches.
void writeBoxes(Vec4*& o, const RayNode& n, float a, float b) {
  auto side = [&](const AABB& x, float r) { bool ok = x.valid(); *o++ = Vec4(ok ? x.lo : Vec3(1e25f), r); *o++ = Vec4(ok ? x.hi : Vec3(1e25f), r); };
  side(n.box[0], a);
  o[-1].w = b;
  side(n.box[1], 0);
}
}  // namespace

void buildRayTree(const std::vector<AABB>& boxes, int leaf, std::vector<RayNode>& nodes, std::vector<int>& order) {
  int n = int(boxes.size());
  nodes.clear();
  order.resize(size_t(n));
  for (int i = 0; i < n; i++) order[size_t(i)] = i;
  nodes.reserve(size_t(std::max(1, n / std::max(1, leaf / 2))));
  nodes.push_back({{none(), none()}, {-1, -1}});
  if (!n) return;
  std::vector<Vec3> mid;
  mid.resize(size_t(n));
  for (int i = 0; i < n; i++) mid[size_t(i)] = (boxes[size_t(i)].lo + boxes[size_t(i)].hi) * 0.5f;
  struct Job { int lo, hi, node, side, depth; };
  std::vector<Job> jobs;
  auto bounds = [&](int lo, int hi) { AABB b = none(); for (int i = lo; i < hi; i++) join(b, boxes[size_t(order[size_t(i)])]); return b; };
  if (n <= leaf) { nodes[0].box[0] = bounds(0, n); nodes[0].ref[0] = leafRef(0, n); return; }
  // splits [lo, hi) and returns the first item of the right half
  auto split = [&](int lo, int hi, int depth) {
    AABB c = none();
    for (int i = lo; i < hi; i++) { Vec3 m = mid[size_t(order[size_t(i)])]; c.lo = vmin(c.lo, m); c.hi = vmax(c.hi, m); }
    Vec3 size = c.hi - c.lo;
    constexpr int K = 12;
    float best = 1e30f;
    int axis = -1, cut = 0;
    if (depth < 40)
      for (int a = 0; a < 3; a++) {
        if (size[a] < 1e-9f) continue;
        AABB bin[K];
        int num[K] = {};
        for (auto& b : bin) b = none();
        float k = K * 0.99999f / size[a];
        for (int i = lo; i < hi; i++) { int id = order[size_t(i)], b = std::min(K - 1, int((mid[size_t(id)][a] - c.lo[a]) * k)); num[b]++; join(bin[b], boxes[size_t(id)]); }
        float right[K];
        AABB acc = none();
        int cnt = 0;
        for (int b = K - 1; b > 0; b--) { join(acc, bin[b]); cnt += num[b]; right[b] = cnt ? area(acc) * float(cnt) : 1e30f; }
        acc = none();
        cnt = 0;
        for (int b = 0; b < K - 1; b++) {
          join(acc, bin[b]);
          cnt += num[b];
          if (!cnt) continue;
          float cost = area(acc) * float(cnt) + right[b + 1];
          if (cost < best) { best = cost; axis = a; cut = b; }
        }
      }
    int m = (lo + hi) / 2;
    if (axis >= 0) {
      float k = K * 0.99999f / size[axis];
      m = int(std::partition(order.begin() + lo, order.begin() + hi, [&](int id) { return std::min(K - 1, int((mid[size_t(id)][axis] - c.lo[axis]) * k)) <= cut; }) - order.begin());
    }
    if (m <= lo || m >= hi) m = (lo + hi) / 2;
    return m;
  };
  auto place = [&](int lo, int hi, int node, int side, int depth) {
    nodes[size_t(node)].box[side] = bounds(lo, hi);
    if (hi - lo <= leaf) { nodes[size_t(node)].ref[side] = leafRef(lo, hi - lo); return; }
    jobs.push_back({lo, hi, node, side, depth});
  };
  int m = split(0, n, 0);
  place(0, m, 0, 0, 1);
  place(m, n, 0, 1, 1);
  while (!jobs.empty()) {
    Job j = jobs.back();
    jobs.pop_back();
    int id = int(nodes.size());
    nodes.push_back({{none(), none()}, {-1, -1}});
    nodes[size_t(j.node)].ref[j.side] = id;
    int c = split(j.lo, j.hi, j.depth);
    place(j.lo, c, id, 0, j.depth + 1);
    place(c, j.hi, id, 1, j.depth + 1);
  }
}

// ---------------------------------------------------------------- rows of the two big textures
int RayScene::Pool::take(int rows) {
  int run = 0;
  for (size_t i = 0; i < used.size(); i++) {
    run = used[i] ? 0 : run + 1;
    if (run == rows) { int r = int(i) - rows + 1; std::fill(used.begin() + r, used.begin() + r + rows, uint8_t(1)); return r; }
  }
  int old = int(used.size()), start = old - run, want = std::max(start + rows, std::max(64, old * 3 / 2));
  if (start + rows > 4096) return -1;
  want = std::min(want, 4096);
  used.resize(size_t(want), 0);
  data.resize(size_t(want) * W);
  std::fill(used.begin() + start, used.begin() + start + rows, uint8_t(1));
  return start;
}
void RayScene::Pool::give(int row, int rows) { if (rows) std::fill(used.begin() + row, used.begin() + row + rows, uint8_t(0)); }

void RayScene::writeNodes(const Part& p) {
  Vec4* o = &nodes_.data[size_t(p.nodeRow) * W];
  int nb = p.nodeRow * W / 4, tb = p.triRow * W / 4;
  auto ref = [&](int r) { return float(r >= 0 ? r + nb : r - tb * 4); };
  for (auto& n : p.tree) {
    writeBoxes(o, n, ref(n.ref[0]), ref(n.ref[1]));
  }
  nodes_.touch(p.nodeRow, p.nodeRows);
}
void RayScene::writeTris(const MeshData& m, const Part& p, const std::vector<Vec3>* pos, const std::vector<Vec3>* nrm) {
  Vec4* o = &tris_.data[size_t(p.triRow) * W];
  for (int t : p.order) {
    uint32_t id[3];
    float col[4] = {};
    for (int k = 0; k < 3; k++) {
      id[k] = m.i[size_t(t) * 3 + size_t(k)];
      const Vertex& v = m.v[id[k]];
      for (int c = 0; c < 4; c++) col[c] += float((v.color >> (8 * c)) & 255) / 3;
    }
    for (int k = 0; k < 3; k++) *o++ = Vec4(pos ? (*pos)[id[k]] : m.v[id[k]].pos, packDir(nrm ? (*nrm)[id[k]] : m.v[id[k]].nrm));
    *o++ = {std::round(col[0]) + std::round(col[1]) * 256 + std::round(col[2]) * 65536, packUV(m.v[id[0]].uv), packUV(m.v[id[1]].uv), packUV(m.v[id[2]].uv)};
  }
  tris_.touch(p.triRow, p.triRows);
}
bool RayScene::add(const MeshData& m, Part& p) {
  int n = int(m.i.size() / 3);
  std::vector<AABB> boxes;
  boxes.resize(size_t(n));
  for (int t = 0; t < n; t++) {
    AABB b = none();
    for (int k = 0; k < 3; k++) { Vec3 v = m.v[m.i[size_t(t * 3 + k)]].pos; b.lo = vmin(b.lo, v); b.hi = vmax(b.hi, v); }
    boxes[size_t(t)] = b;
  }
  buildRayTree(boxes, 4, p.tree, p.order);
  p.tris = n;
  int nr = (int(p.tree.size()) * 4 + W - 1) / W, tr = (n * 4 + W - 1) / W;
  int a = nodes_.take(nr);
  if (a < 0) return false;
  int b = tris_.take(tr);
  if (b < 0) { nodes_.give(a, nr); return false; }
  p.nodeRow = a; p.nodeRows = nr; p.triRow = b; p.triRows = tr;
  writeNodes(p);
  writeTris(m, p, nullptr, nullptr);
  return true;
}
void RayScene::forget(int mesh) {
  auto drop = [&](Part& p) { nodes_.give(p.nodeRow, p.nodeRows); tris_.give(p.triRow, p.triRows); };
  if (auto it = parts_.find(mesh); it != parts_.end()) { drop(it->second); parts_.erase(it); }
  for (size_t i = 0; i < moving_.size();) if (moving_[i].mesh == mesh) { drop(moving_[i].part); moving_.erase(moving_.begin() + long(i)); } else i++;
}
/// Moves the triangles of an animated figure and fits the boxes of its tree around them again.
void RayScene::bend(const MeshData& m, const FrameInput& in, int first, Part& p) {
  static thread_local std::vector<Vec3> pos, nrm;
  pos.resize(m.v.size());
  nrm.resize(m.v.size());
  for (size_t i = 0; i < m.v.size(); i++) {
    Vec3 a, b;
    for (int k = 0; k < 4; k++) {
      float w = float(m.skin[i].weights[k]) / 255;
      size_t j = size_t(first) + m.skin[i].joints[k];
      if (w <= 0 || j >= in.joints.size()) continue;
      a += in.joints[j].point(m.v[i].pos) * w;
      b += in.joints[j].dir(m.v[i].nrm) * w;
    }
    pos[i] = a;
    nrm[i] = b;
  }
  for (size_t i = p.tree.size(); i-- > 0;) {  // children come after their parents
    RayNode& n = p.tree[i];
    for (int s = 0; s < 2; s++) {
      if (n.box[s].hi.x < n.box[s].lo.x) continue;
      AABB b = none();
      if (n.ref[s] >= 0) { b = p.tree[size_t(n.ref[s])].box[0]; join(b, p.tree[size_t(n.ref[s])].box[1]); }
      else { int k = -n.ref[s] - 1; for (int t = k / 4; t <= k / 4 + k % 4; t++) for (int c = 0; c < 3; c++) { Vec3 v = pos[m.i[size_t(p.order[size_t(t)]) * 3 + size_t(c)]]; b.lo = vmin(b.lo, v); b.hi = vmax(b.hi, v); } }
      n.box[s] = b;
    }
  }
  writeNodes(p);
  writeTris(m, p, &pos, &nrm);
}

int RayScene::build(const FrameInput& in, const MeshOf& mesh) {
  std::vector<AABB> boxes;
  std::vector<const Part*> part;
  drawOf_.clear();
  triangles_ = 0;
  size_t moved = 0;
  int bent = 0;
  for (size_t i = 0; i < in.draws.size() && drawOf_.size() < 16000; i++) {
    const DrawItem& d = in.draws[i];
    const MeshData* m = mesh(d.mesh);
    if (!m || m->i.size() < 3 || !d.box.valid() || d.mat.opacity < 0.5f || d.mat.glass) continue;
    float far = length(d.box.center() - in.cam.pos), size = length(d.box.extent());
    if (far - size > 60 + size * 40) continue;  // too small to matter from here
    auto [it, fresh] = parts_.try_emplace(d.mesh);
    if (fresh && !add(*m, it->second)) { parts_.erase(it); continue; }
    const Part* p = &it->second;
    if (d.joints >= 0 && !m->skin.empty() && bent < 120000) {
      while (moved < moving_.size() && moving_[moved].mesh != d.mesh) {  // figures keep their order most of the time
        size_t k = moved + 1;
        while (k < moving_.size() && moving_[k].mesh != d.mesh) k++;
        if (k == moving_.size()) break;
        std::swap(moving_[moved], moving_[k]);
      }
      if (moved >= moving_.size() || moving_[moved].mesh != d.mesh) {
        Moving k{d.mesh, {}};
        if (add(*m, k.part)) moving_.insert(moving_.begin() + long(moved), std::move(k));
        else { moved = moving_.size(); }
      }
      if (moved < moving_.size() && moving_[moved].mesh == d.mesh) { bend(*m, in, d.joints, moving_[moved].part); moved++; p = nullptr; bent += int(m->v.size()); }
    }
    boxes.push_back(d.box);
    part.push_back(p);
    drawOf_.push_back(int(i));
    triangles_ += int(m->i.size() / 3);
  }
  {  // the list of animated copies has stopped moving, so its addresses are safe now
    size_t k = 0;
    for (auto& p : part) if (!p) p = &moving_[k++].part;
  }
  while (moving_.size() > moved + 8) { nodes_.give(moving_.back().part.nodeRow, moving_.back().part.nodeRows); tris_.give(moving_.back().part.triRow, moving_.back().part.triRows); moving_.pop_back(); }

  std::vector<RayNode> tree;
  std::vector<int> order;
  buildRayTree(boxes, 1, tree, order);
  count_ = int(boxes.size());
  int nodeRows = (int(tree.size()) * 4 + W - 1) / W;
  first_ = nodeRows * W;
  topRows_ = nodeRows + (count_ * 8 + W - 1) / W;
  top_.assign(size_t(std::max(1, topRows_)) * W, Vec4());
  Vec4* o = top_.data();
  for (auto& n : tree) {
    writeBoxes(o, n, float(n.ref[0]), float(n.ref[1]));
  }
  std::vector<int> draws(order.size());
  inverse_.resize(order.size());
  o = top_.data() + first_;
  for (size_t k = 0; k < order.size(); k++) {
    size_t id = size_t(order[k]);
    draws[k] = drawOf_[id];
    const DrawItem& d = in.draws[size_t(drawOf_[id])];
    const Material& m = d.mat;
    Mat4 inv = inverse(d.model);
    inverse_[k] = inv;
    int flags = int(m.shading) | (m.worldUV ? 4 : 0) | (m.leaf ? 8 : 0) | (m.vertexColor ? 16 : 0) | (d.terrain ? 128 : 0) | (m.glow >= 0.5f ? 256 : 0) | (d.shadow ? 0 : 512);
    if (m.glow > 0 && maxComp(m.emissive) > 0)
      for (auto& l : in.lights) {
        Vec3 a = d.box.lo - Vec3(0.3f), b = d.box.hi + Vec3(0.3f);
        if (l.pos.x > a.x && l.pos.y > a.y && l.pos.z > a.z && l.pos.x < b.x && l.pos.y < b.y && l.pos.z < b.z) { flags |= 1024; break; }
      }
    Vec3 color = m.color * m.average;
    for (int r = 0; r < 3; r++) *o++ = {inv.at(r, 0), inv.at(r, 1), inv.at(r, 2), inv.at(r, 3)};
    *o++ = {float(part[id]->nodeRow * W / 4), float(flags), float(d.terrain ? 0 : m.pattern), m.scale};
    *o++ = Vec4(color, m.roughness);
    *o++ = Vec4(m.emissive * m.glow, m.metallic);
    *o++ = d.layers;
    *o++ = d.terrain ? m.user : Vec4(m.sway, 0, 0, 0);
  }
  drawOf_ = std::move(draws);
  return count_;
}

void RayScene::upload() {
  auto flush = [](Pool& p) {
    int rows = int(p.used.size());
    if (!rows) { if (!p.tex.id) { Vec4 zero; p.tex = gfx::texture2D(1, 1, gfx::Fmt::RGBA32F, gfx::Nearest, &zero); } return; }
    if (p.tex.h != rows || p.tex.w != W) { gfx::destroy(p.tex); p.tex = gfx::texture2D(W, rows, gfx::Fmt::RGBA32F, gfx::Nearest, p.data.data()); }
    else if (p.dirtyHi > p.dirtyLo) gfx::upload(p.tex, 0, p.dirtyLo, W, p.dirtyHi - p.dirtyLo, &p.data[size_t(p.dirtyLo) * W]);
    p.dirtyLo = 1 << 30;
    p.dirtyHi = -1;
  };
  flush(nodes_);
  flush(tris_);
  ring_ = (ring_ + 1) % 3;
  gfx::Texture& t = topTex_[ring_];
  int rows = int(top_.size()) / W;
  if (t.h < rows) { gfx::destroy(t); t = gfx::texture2D(W, std::min(4096, rows + rows / 2 + 4), gfx::Fmt::RGBA32F, gfx::Nearest); }
  gfx::upload(t, 0, 0, W, rows, top_.data());
}
void RayScene::bind(gfx::Shader& s, int unit) const {
  s.tex("uRayTop", unit, topTex_[ring_]);
  s.tex("uRayNodes", unit + 1, nodes_.tex);
  s.tex("uRayTris", unit + 2, tris_.tex);
  s.set("uRayInfo", Vec4(float(first_), float(count_), 0, 0));
}
void RayScene::release() {
  gfx::destroy(nodes_.tex);
  gfx::destroy(tris_.tex);
  for (auto& t : topTex_) gfx::destroy(t);
  *this = RayScene();
}

RayHitCpu RayScene::trace(Vec3 o, Vec3 d, float tmax) const {
  RayHitCpu h;
  h.t = std::min(tmax, 1e10f);
  if (!count_) return h;
  auto fetch = [&](const std::vector<Vec4>& v, int i) { return v[size_t(i)]; };
  auto safe = [](Vec3 k) { Vec3 r; for (int i = 0; i < 3; i++) r[i] = 1 / (std::fabs(k[i]) < 1e-9f ? 1e-9f : k[i]); return r; };
  struct Item { int ref; bool low; };
  std::vector<Item> stack{{0, false}};
  int inst = -1;
  Vec3 ro = o, rd = d;
  while (!stack.empty()) {
    Item it = stack.back();
    stack.pop_back();
    if (it.ref >= 0) {
      const auto& src = it.low ? nodes_.data : top_;
      Vec4 a = fetch(src, it.ref * 4), b = fetch(src, it.ref * 4 + 1), c = fetch(src, it.ref * 4 + 2), e = fetch(src, it.ref * 4 + 3);
      Vec3 oo = it.low ? ro : o, inv = safe(it.low ? rd : d);
      auto hit = [&](Vec3 lo, Vec3 hi) {
        Vec3 x = (lo - oo) * inv, y = (hi - oo) * inv, mn = vmin(x, y), mx = vmax(x, y);
        float n = std::max(std::max(mn.x, mn.y), std::max(mn.z, 0.f)), f = std::min(std::min(mx.x, mx.y), std::min(mx.z, h.t));
        return n <= f;
      };
      if (hit(a.xyz(), b.xyz())) stack.push_back({int(a.w), it.low});
      if (hit(c.xyz(), e.xyz())) stack.push_back({int(b.w), it.low});
    } else if (!it.low) {
      inst = (-it.ref - 1) / 4;
      int at = first_ + inst * 8;
      ro = inverse_[size_t(inst)].point(o);
      rd = inverse_[size_t(inst)].dir(d);
      // finish this object before the next one: a separate search
      std::vector<Item> outer = std::move(stack);
      stack = {{int(top_[size_t(at + 3)].x), true}};
      while (!stack.empty()) {
        Item k = stack.back();
        stack.pop_back();
        if (k.ref >= 0) {
          Vec4 a = fetch(nodes_.data, k.ref * 4), b = fetch(nodes_.data, k.ref * 4 + 1), c = fetch(nodes_.data, k.ref * 4 + 2), e = fetch(nodes_.data, k.ref * 4 + 3);
          Vec3 inv = safe(rd);
          auto hit = [&](Vec3 lo, Vec3 hi) {
            Vec3 x = (lo - ro) * inv, y = (hi - ro) * inv, mn = vmin(x, y), mx = vmax(x, y);
            return std::max(std::max(mn.x, mn.y), std::max(mn.z, 0.f)) <= std::min(std::min(mx.x, mx.y), std::min(mx.z, h.t));
          };
          if (hit(a.xyz(), b.xyz())) stack.push_back({int(a.w), true});
          if (hit(c.xyz(), e.xyz())) stack.push_back({int(b.w), true});
          continue;
        }
        int q = -k.ref - 1;
        for (int t = q / 4; t <= q / 4 + q % 4; t++) {
          Vec3 a = tris_.data[size_t(t) * 4].xyz(), e1 = tris_.data[size_t(t) * 4 + 1].xyz() - a, e2 = tris_.data[size_t(t) * 4 + 2].xyz() - a;
          Vec3 p = cross(rd, e2);
          float det = dot(e1, p);
          if (std::fabs(det) < 1e-20f) continue;
          Vec3 s = ro - a;
          float u = dot(s, p) / det;
          Vec3 qv = cross(s, e1);
          float v = dot(rd, qv) / det, tt = dot(e2, qv) / det;
          if (u < 0 || v < 0 || u + v > 1 || tt <= 0 || tt >= h.t) continue;
          h.t = tt; h.u = u; h.v = v; h.tri = t; h.draw = drawOf_[size_t(inst)];
        }
      }
      stack = std::move(outer);
    }
  }
  return h;
}
}  // namespace zino
