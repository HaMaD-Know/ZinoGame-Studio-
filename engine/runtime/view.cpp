#include "runtime/view.h"
#include "core/log.h"

namespace zino {

int View::gpu(MeshAsset& m) {
  if (m.gpu < 0 && !m.data.v.empty()) m.gpu = r_.addMesh(m.data);
  return m.gpu;
}
DrawItem& View::push(const std::shared_ptr<MeshAsset>& mesh, const Mat4& m, const Mat4& prev, const Material& mat, uint32_t id) {
  DrawItem d;
  d.mesh = mesh ? gpu(*mesh) : -1;
  d.model = m;
  d.prev = prev;
  d.mat = mat;
  d.entity = id;
  in.draws.push_back(d);
  return in.draws.back();
}
void View::material(const Entity& e, Material& m) {
  if (!e.texture.empty()) {
    auto it = textures_.find(e.texture);
    if (it == textures_.end()) {
      int id = -1;
      if (auto img = w_.assets.image(e.texture)) {
        if (!img->tex.id) img->tex = gfx::texture2D(img->w, img->h, gfx::Fmt::SRGBA8, gfx::Repeat | gfx::Mips | gfx::Aniso, img->rgba.data());
        id = r_.textureSet(&img->tex, nullptr, nullptr, nullptr);
      }
      it = textures_.emplace(e.texture, id).first;
    }
    m.textures = it->second;
    if (auto img = w_.assets.image(e.texture)) m.average = img->average;
  }
  if (!e.shader.empty()) {
    auto it = shaders_.find(e.shader);
    if (it == shaders_.end()) {
      int id = -1;
      for (auto& s : w_.project()["shaders"].items())
        if (s["id"].str() == e.shader) {
          std::string err;
          id = r_.customShader(s["code"].str(), &err);
          if (onShader) onShader(e.shader, err);
        }
      it = shaders_.emplace(e.shader, id).first;
    }
    m.shader = it->second;
  }
}
void View::forgetAsset(const std::string& id) { textures_.erase(id); }

void View::build(float dt, bool editing) {
  in.clear();
  for (auto it = terrains_.begin(); it != terrains_.end();) {  // free what belonged to deleted terrains
    if (!it->second.t.expired()) { ++it; continue; }
    for (auto& c : it->second.chunks) if (c.mesh >= 0) r_.removeMesh(c.mesh);
    if (it->second.field.id) gfx::destroy(it->second.field);
    it = terrains_.erase(it);
  }
  for (auto it = roads_.begin(); it != roads_.end();) {
    if (!it->second.r.expired()) { ++it; continue; }
    for (int m : it->second.meshes) r_.removeMesh(m);
    it = roads_.erase(it);
  }
  t_ += dt;
  joints.clear();
  in.cam = w_.camera;
  in.env = w_.env;
  if (w_.playing) {
    in.env.motionBlur = std::max(in.env.motionBlur, 0.75f * w_.rig.rush);
    in.env.aberration += 0.5f * std::max(0.f, w_.rig.rush - 0.35f);
  }
  in.time = w_.clock;
  in.dt = dt;
  for (size_t i = 0; i < w_.objects().size(); i++) if (!w_.objects()[i]->dead) draw(*w_.objects()[i], dt, editing);
  if (marks_ != w_.markVersion) {  // tyre marks: strips with soft edges
    marks_ = w_.markVersion;
    in.marksChanged = true;
    in.marks.clear();
    for (auto& m : w_.marks) {
      auto v = [&](Vec3 p, float side) { in.marks.push_back({Vec4(p, m.dark), {side, m.at, 0, 0}}); };
      v(m.a, -1); v(m.b, 1); v(m.c, 1); v(m.a, -1); v(m.c, 1); v(m.d, -1);
    }
  }
  in.markTime = w_.time;
  for (auto& p : w_.particles) {
    float k = p.age / p.life, in0 = saturate(p.age * 12);
    Vec4 c = p.c0 + (p.c1 - p.c0) * k;
    in.particles.push_back({p.pos, p.size, {c.xyz(), c.w * in0}, p.rot, p.shape, p.lit, p.seed, p.vel, p.stretch});
  }
}

void View::draw(Obj& o, float dt, bool editing) {
  Entity& e = o.e;
  if (!e.visible && !editing) { o.drawn = false; return; }
  Mat4 m = w_.renderMatrix(o);
  for (auto& p : o.act.parts) if (p.visual && p.id == e.id) m = m * Mat4::trs(p.p, Quat::euler(p.r), p.s);
  Mat4 last = o.drawn ? o.lastDraw : m;
  if (length(last.col(3) - m.col(3)) > 4) last = m;
  Mat4 delta = last * inverse(m);  // how the whole thing moved since the last frame
  o.lastDraw = m;
  o.drawn = true;
  if (e.light) {
    LightItem l;
    Trs t;
    decompose(m, t.p, t.r, t.s);
    l.type = e.light->type == "spot" ? LightItem::Spot : LightItem::Point;
    l.pos = t.p;
    l.dir = t.r * Vec3(0, -1, 0);
    l.color = e.light->color;
    l.intensity = e.light->intensity;
    l.range = std::max(0.2f, e.light->range);
    l.inner = std::min(e.light->inner, e.light->outer - 0.5f);
    l.outer = clamp(e.light->outer, 1.f, 85.f);
    l.shadow = e.light->shadow;
    if (l.intensity > 0 && e.visible) in.lights.push_back(l);
  }
  if (e.water) {
    Trs t;
    decompose(m, t.p, t.r, t.s);
    WaterItem wi;
    wi.center = t.p;
    wi.half = {std::fabs(t.s.x) / 2, std::fabs(t.s.z) / 2};
    wi.yaw = radians(toEuler(t.r).y);
    wi.height = e.water->height;
    wi.length = e.water->length;
    wi.speed = e.water->speed;
    wi.clarity = e.water->clarity;
    wi.color = e.water->color;
    in.water.push_back(wi);
    return;
  }
  if (o.terrain) { terrain(o, m); return; }
  if (o.road) { road(o); return; }
  if (!o.scattered.empty()) {
    Vec3 eye = w_.camera.pos, fwd = w_.camera.forward();
    float focal = float(r_.height()) / (2 * std::tan(radians(w_.camera.fov) / 2)), behind = std::min(70.f, w_.env.shadowDistance);
    for (auto& g : o.scattered) {
      if (!g.mesh[0]) continue;
      AABB b = g.mesh[0]->data.box;
      if (g.mesh[1]) b.add(g.mesh[1]->data.box);
      float size = length(b.extent()) + length(b.center());
      for (auto& at : g.at) {
        Vec3 d = at.col(3) - eye;
        float rad = size * length(at.col(1)), far = length(d);
        if (rad * focal < far * 1.6f || dot(d, fwd) < -behind - rad) continue;  // too small to see, or far behind
        for (int k = 0; k < 2; k++) if (g.mesh[k]) push(g.mesh[k], at, at, g.mat[k], e.id);
      }
    }
  }

  if (e.shape == "bot" && e.id == w_.playerId && w_.firstPerson()) return;  // the camera is inside its head
  if (e.shape == "bot") bot(o, m, delta, dt);
  else if (e.shape == "car") car(o, m, delta, dt);
  else if (e.shape.rfind("model:", 0) == 0) model(o, m, delta, dt);
  else if (!e.shape.empty()) {
    Material mat = e.mat;
    material(e, mat);
    if (!e.visible) mat.opacity = 0.25f;
    if (e.shape.rfind("tree:", 0) == 0) {
      Material bark;
      bark.pattern = 20;
      bark.color = {1, 1, 1};
      bark.roughness = 0.9f;
      push(w_.assets.shape(e.shape + ":t"), m, last, bark, e.id);
      mat.pattern = 0;
      mat.leaf = mat.vertexColor = true;
      mat.shading = Shading::Foliage;
      mat.sway = 0.4f;
      push(w_.assets.shape(e.shape + ":l"), m, last, mat, e.id);
    } else {
      if (e.shape == "mushroom" || e.shape.rfind("flower", 0) == 0) { mat.vertexColor = true; mat.doubleSided = true; }
      if (e.shape == "plane") mat.doubleSided = true;
      auto mesh = w_.assets.shape(e.shape);
      if (mesh && mesh->baked) { mat.baked = true; mat.pattern = 0; if (mat.color == Vec3(0.8f, 0.8f, 0.8f)) mat.color = {1, 1, 1}; }
      if (mat.opacity > 0.004f) push(mesh, m, last, mat, e.id).shadow = e.shadow;
    }
  }
}

// ---------------------------------------------------------------- terrain
void View::terrain(Obj& o, const Mat4&) {
  const TerrainCfg& t = *o.e.terrain;
  Terrain& tr = *o.terrain;
  TerrainGpu& up = terrains_[&tr];
  if (up.t.expired()) up.t = o.terrain;
  const int n = tr.desc.res, kCells = 64, side = (n - 1 + kCells - 1) / kCells;
  if (up.version != tr.version) {  // only the parts whose heights changed are made again
    up.version = tr.version;
    up.field.w = 0;
    up.chunks.resize(size_t(side * side));
    for (int cz = 0; cz < side; cz++)
      for (int cx = 0; cx < side; cx++) {
        Chunk& c = up.chunks[size_t(cz * side + cx)];
        int x0 = cx * kCells, z0 = cz * kCells, x1 = std::min(n - 1, x0 + kCells), z1 = std::min(n - 1, z0 + kCells);
        uint64_t key = 14695981039346656037ull;
        for (int z = z0; z <= z1; z++) for (int x = x0; x <= x1; x++) {
          const Vertex& v = tr.mesh->data.v[size_t(z * n + x)];
          uint32_t w[3];
          memcpy(w, &v.pos.y, 4);
          memcpy(w + 1, &v.nrm.x, 4);
          w[2] = v.color;
          for (uint32_t q : w) key = (key ^ q) * 1099511628211ull;
        }
        if (c.mesh >= 0 && c.key == key) continue;
        if (c.mesh >= 0) r_.removeMesh(c.mesh);
        c.key = key;
        MeshData m = tr.chunk(x0, z0, x1, z1);
        c.box = m.box;
        c.mesh = r_.addMesh(std::move(m));
      }
  }
  Mat4 at = Mat4::translate(o.e.pos);
  Material m = o.e.mat;
  m.color = t.tint;
  auto id = [](const std::string& s) { for (size_t i = 0; i < kPatternNames.size(); i++) if (kPatternNames[i] == s) return float(i); return 8.f; };
  m.pattern = int(id(t.low));
  m.user = {t.snow + o.e.pos.y, t.shore + o.e.pos.y, t.slopeLimit, t.scale};
  m.roughness = 0.9f * (1 - 0.8f * t.wet);
  for (auto& c : up.chunks) {
    DrawItem& d = push(nullptr, at, at, m, o.e.id);
    d.mesh = c.mesh;
    d.terrain = true;
    d.layers = {id(t.low), id(t.slope), id(t.path), id(t.peak)};
  }
  if (!t.grass || t.low != "grass") return;
  if (!up.field.w) {
    std::vector<Vec4> f(size_t(n) * size_t(n));
    float s = tr.desc.size / float(n - 1);
    for (int z = 0; z < n; z++)
      for (int x = 0; x < n; x++) {
        const Vertex& v = tr.mesh->data.v[size_t(z) * size_t(n) + size_t(x)];
        float wy = v.pos.y, slope = 1 - v.nrm.y, amount = smoothstep(t.slopeLimit * 0.75f, t.slopeLimit * 0.35f, slope);
        amount *= smoothstep(t.shore + 0.9f, t.shore + 2.4f, wy) * (1 - smoothstep(t.snow - 5, t.snow - 1, wy));
        amount *= smoothstep(-0.45f, 0.05f, noise2(float(x) * s * 0.06f, float(z) * s * 0.06f, 77) + 0.3f);
        if (x == 0 || z == 0 || x == n - 1 || z == n - 1) amount = 0;
        amount *= 1 - saturate(float(v.color & 255) / 90);  // none beside roads
        f[size_t(z) * size_t(n) + size_t(x)] = {wy, v.nrm.x, v.nrm.z, amount};
      }
    if (up.field.id) gfx::destroy(up.field);
    up.field = gfx::texture2D(n, n, gfx::Fmt::RGBA32F, gfx::Nearest, f.data());
  }
  GrassItem g;
  g.field = &up.field;
  g.origin = {o.e.pos.x - tr.desc.size / 2, o.e.pos.z - tr.desc.size / 2};
  g.size = {tr.desc.size, tr.desc.size};
  g.y = o.e.pos.y;
  g.height = t.grassHeight;
  g.density = t.grassDensity;
  g.tintA = t.grassA;
  g.tintB = t.grassB;
  in.grass.push_back(g);
}

// ---------------------------------------------------------------- roads
void View::road(Obj& o) {
  Road& r = *o.road;
  RoadGpu& up = roads_[&r];
  if (up.r.expired()) {
    up.r = o.road;
    for (auto& p : r.pieces) { up.meshes.push_back(gpu(*p.surface)); if (p.rails) up.meshes.push_back(gpu(*p.rails)); }
  }
  static const std::vector<std::string> kinds = {"asphalt", "wet", "concrete", "dirt", "sand"};
  float kind = 0, beside = 9;
  for (size_t i = 0; i < kinds.size(); i++) if (kinds[i] == r.cfg.surface) kind = float(i);
  for (auto& t : w_.objects()) if (t->terrain && t->e.terrain) for (size_t i = 0; i < kPatternNames.size(); i++) if (kPatternNames[i] == t->e.terrain->path) beside = float(i);
  Material m;
  m.color = r.cfg.lineColor;
  m.emissive = r.cfg.kerbA;
  m.user = {r.cfg.start, r.cfg.surface == "wet" ? 1.f : 0.f, 0, 0};
  Material solid;
  solid.baked = true;
  solid.color = {1, 1, 1};
  solid.doubleSided = false;
  Mat4 at;
  for (auto& p : r.pieces) {
    DrawItem& d = push(p.surface, at, at, m, o.e.id);
    d.road = true;
    d.layers = {kind, beside, (r.cfg.kerbs ? 1.f : 0.f) + (r.cfg.lines ? 2.f : 0.f), r.length};
    d.shadow = false;  // the ground below throws it
    for (auto& a : {p.surface}) if (a->data.box.extent().y > 6) d.shadow = true;
    if (p.rails) push(p.rails, at, at, solid, o.e.id);
  }
  for (auto& l : r.lamps) {
    if (length(l - w_.camera.pos) > 90) continue;
    LightItem k;
    k.pos = l;
    k.color = {1, 0.62f, 0.28f};
    k.intensity = 55;
    k.range = 17;
    k.radius = 0.3f;
    in.lights.push_back(k);
  }
}
void View::headlight(const Mat4& m, Vec3 at, float power, bool shadow) {
  LightItem l;
  l.type = LightItem::Spot;
  l.pos = m.point(at);
  l.dir = normalize(m.dir({0, -0.13f, -1}));
  l.color = {1, 0.93f, 0.80f};
  l.intensity = power;
  l.range = 46;
  l.inner = 9;
  l.outer = 27;
  l.shadow = shadow;
  in.lights.push_back(l);
}

// ---------------------------------------------------------------- imported models
void View::model(Obj& o, const Mat4& m, const Mat4& delta, float dt) {
  auto md = w_.assets.model(o.e.shape.substr(6));
  if (!md) return;
  int anim = -1;
  if (!md->anims.empty()) {
    if (o.e.anim.empty() && o.character >= 0) {  // characters pick a fitting animation on their own
      static const char* idle[] = {"idle", "stand", "survey"}; static const char* walk[] = {"walk"}; static const char* run[] = {"run", "sprint", "walk"}; static const char* jump[] = {"jump", "fall"};
      auto pick = [&](auto& names) { for (auto* n : names) { int a = md->findAnim(n); if (a >= 0) return a; } return -1; };
      anim = !o.grounded && o.air > 0.2f ? pick(jump) : o.gait > 5.5f ? pick(run) : o.gait > 0.4f ? pick(walk) : pick(idle);
      if (anim < 0) anim = o.gait > 0.4f || md->anims.size() == 1 ? 0 : pick(idle);
    } else if (!o.e.anim.empty() && o.e.anim != "none") anim = md->findAnim(o.e.anim);
  }
  if (anim >= 0) {
    if (w_.playing || o.e.anim.empty() == false) o.animTime += dt * o.e.animSpeed * w_.timeScale;
    float len = std::max(0.01f, md->anims[size_t(anim)].length);
    if (o.animTime > len || o.animTime < 0) o.animTime -= len * std::floor(o.animTime / len);
  }
  std::vector<Mat4> pose, frames;
  std::vector<ModelAsset::Bend> bend;
  for (auto& b : o.act.bones) if (int n = md->findNode(b.name); n >= 0) bend.push_back({n, b.p * b.w, Quat::euler(b.r * b.w)});
  bool shown = posing == o.e.id;
  md->pose(anim, o.animTime, pose, bend.empty() ? nullptr : &bend, shown ? &frames : nullptr);
  Mat4 base = m * md->fit;
  // cars: the body leans on its springs, the wheels roll and steer
  const Ride* ride = o.ride.get();
  bool night = w_.env.time < 6.4f || w_.env.time > 18.2f, wheels = md->wheels.ok();
  Mat4 roll[4];
  if (ride && wheels) {
    Vec3 s = {length(m.col(0)), length(m.col(1)), length(m.col(2))};
    float low = md->wheels.at[0].y;
    for (int k = 0; k < 4; k++) {
      Vec3 c = md->wheels.at[k];
      float turn = k < 2 ? clamp(-ride->steer * 24 - float(ride->drift) * 0.f + (ride->drift ? float(ride->drift) * 26 : 0.f), -32.f, 32.f) : 0;
      roll[k] = m * Mat4::translate(c + Vec3(0, -ride->travel[k] / std::max(0.01f, s.y), 0)) * Mat4::rotate(Quat::euler({0, turn, 0}) * Quat::axisAngle({1, 0, 0}, ride->spin[k])) * Mat4::translate(-c) * md->fit;
    }
    base = m * Mat4::translate({0, low + ride->bob / std::max(0.01f, s.y), 0}) * Mat4::rotate(Quat::euler({ride->pitch, 0, ride->roll})) * Mat4::translate({0, -low, 0}) * md->fit;
  }
  if (o.e.car && wheels && night) {
    float w = md->size.x * 0.36f, z = -md->size.z * 0.5f;
    bool mine = o.e.id == w_.playerId;
    if (length(m.col(3) - w_.camera.pos) < 120) { headlight(m, {-w, 0, z}, 420, mine); headlight(m, {w, 0, z}, 420, false); }
  }
  if (shown) for (auto& n : md->bones()) joints.push_back({n, base * frames[size_t(md->findNode(n))]});
  for (size_t n = 0; n < md->nodes.size(); n++) {
    auto& node = md->nodes[n];
    if (node.prims.empty()) continue;
    int joints = -1;
    if (node.skin >= 0) {
      auto& sk = md->skins[size_t(node.skin)];
      joints = int(in.joints.size());
      for (size_t k = 0; k < sk.joints.size(); k++) in.joints.push_back(pose[size_t(sk.joints[k])] * sk.bind[k]);
    }
    for (auto& p : node.prims) {
      Material mat;
      mat.shading = o.e.mat.shading;
      mat.sway = 0;
      if (p.material >= 0) {
        auto& s = md->materials[size_t(p.material)];
        mat.color = s.color;
        mat.metallic = s.metallic;
        mat.roughness = s.roughness;
        mat.opacity = s.opacity;
        mat.emissive = s.emissive;
        mat.glow = s.glow;
        mat.cutout = s.cutout;
        mat.doubleSided = s.doubleSided;
        if (s.textures == -1 && (s.base >= 0 || s.normal >= 0 || s.mr >= 0 || s.glowTex >= 0)) {
          auto up = [&](int i, bool color) -> const gfx::Texture* {
            if (i < 0) return nullptr;
            auto& im = *md->images[size_t(i)];
            auto& t = color ? im.tex : im.linear;
            if (!t.id) t = gfx::texture2D(im.w, im.h, color ? gfx::Fmt::SRGBA8 : gfx::Fmt::RGBA8, gfx::Repeat | gfx::Mips | gfx::Aniso, im.rgba.data());
            return &t;
          };
          s.textures = r_.textureSet(up(s.base, true), up(s.normal, false), up(s.mr, false), up(s.glowTex, true));
          if (s.textures < 0) s.textures = -2;
        }
        mat.textures = std::max(-1, s.textures);
        if (s.base >= 0 && md->images[size_t(s.base)]) mat.average = md->images[size_t(s.base)]->average;
        if (s.coat && mat.shading == Shading::Standard) mat.shading = Shading::Clearcoat;
        if (s.role == ModelAsset::Paint) { if (o.e.mat.metallic > 0) mat.metallic = o.e.mat.metallic; if (o.e.mat.roughness != 0.5f) mat.roughness = o.e.mat.roughness; }
        if (s.role == ModelAsset::Headlight && o.e.car) { mat.emissive = {1, 0.90f, 0.72f}; mat.glow = night ? 9.f : 0.f; }
        if (s.role == ModelAsset::BrakeLight && o.e.car) { mat.emissive = {1, 0.02f, 0.015f}; mat.glow = ride && ride->braking ? 9.f : night ? 2.2f : 0.f; }
      }
      mat.vertexColor = p.colored;
      bool own = md->painted && !(p.material >= 0 && md->materials[size_t(p.material)].role == ModelAsset::Paint);  // only the paint takes the object's colour
      if (md->painted && !own && !(o.e.mat.color == Vec3(0.8f, 0.8f, 0.8f))) mat.color = o.e.mat.color;  // a fresh coat covers the old one
      else if (!own) mat.color = mat.color * (o.e.mat.color == Vec3(0.8f, 0.8f, 0.8f) ? Vec3(1) : o.e.mat.color);
      mat.opacity *= o.e.mat.opacity;
      if (o.e.mat.glow > 0) { mat.glow += o.e.mat.glow; mat.emissive = o.e.mat.emissive; }
      Mat4 world = p.skinned ? base : base * pose[n];
      if (ride && wheels) for (int k = 0; k < 4; k++) if (md->wheels.node[k] == int(n)) world = roll[k] * pose[n];
      DrawItem& d = push(p.mesh, world, delta * world, mat, o.e.id);
      d.shadow = o.e.shadow;
      if (p.skinned) {
        d.joints = joints;
        d.box = AABB();
        d.box.add(Vec3(-0.75f));
        d.box.add(Vec3(0.75f));
        d.box = d.box.transformed(m);
      }
    }
  }
}

// ---------------------------------------------------------------- Zino bot
const std::vector<std::string>& View::botBones() {
  static const std::vector<std::string> n = {"Body", "Chest", "Head", "Left arm", "Left elbow", "Right arm", "Right elbow", "Left leg", "Left knee", "Right leg", "Right knee"};
  return n;
}
void View::bot(Obj& o, const Mat4& m, const Mat4& delta, float dt) {
  auto box = w_.assets.shape("rounded"), ball = w_.assets.shape("sphere"), pill = w_.assets.shape("capsule"), tube = w_.assets.shape("cylinder");
  float t = float(w_.clock) + float(o.e.id) * 1.7f, walk = saturate(o.gait / 1.4f), run = saturate((o.gait - 4) / 4), ph = o.stride;
  bool air = o.character >= 0 && !o.grounded && o.air > 0.08f && !o.swimming;
  o.emoteT += dt;
  const std::string& em = o.emote.empty() ? o.e.anim : o.emote;

  Material main = o.e.mat, white, dark, eye;
  main.shading = o.e.mat.shading == Shading::Standard ? Shading::Clearcoat : o.e.mat.shading;
  material(o.e, main);
  white.color = {0.80f, 0.82f, 0.86f};
  white.roughness = 0.42f;
  white.shading = Shading::Clearcoat;
  dark.color = {0.022f, 0.025f, 0.035f};
  dark.roughness = 0.22f;
  dark.shading = Shading::Clearcoat;
  eye.color = eye.emissive = {0.12f, 0.85f, 1.f};
  eye.glow = 7;
  Material joint = dark;
  joint.roughness = 0.5f;
  joint.metallic = 0.6f;
  if (o.e.mat.opacity < 1) white.opacity = dark.opacity = joint.opacity = eye.opacity = o.e.mat.opacity;

  auto part = [&](const std::shared_ptr<MeshAsset>& mesh, const Mat4& at, Vec3 size, const Material& mat) {
    Mat4 k = at * Mat4::scale(size);
    push(mesh, k, delta * k, mat, o.e.id).shadow = o.e.shadow;
  };
  auto T = [](float x, float y, float z) { return Mat4::translate({x, y, z}); };
  auto R = [](float x, float y, float z) { return Mat4::rotate(Quat::euler({x, y, z})); };

  // pose, in degrees
  float s = std::sin(ph), c = std::cos(ph), breathe = std::sin(t * 1.9f) * (1 - walk);
  float leg[2] = {s, -s}, legBend[2], armX[2], armZ[2] = {-7 - breathe, 7 + breathe}, armBend[2], lean = 4 * walk + 9 * run, bob = std::fabs(c) * 0.035f * walk * (1 + run), hip = 0.78f - o.land * 0.16f, sway = s * 3 * walk, headX = 0, headY = 0, hop = 0, spin = 0;
  float swing = lerp(26, 46, run) * walk;
  for (int i = 0; i < 2; i++) {
    float k = i ? -1.f : 1.f;
    legBend[i] = std::max(0.f, -std::cos(ph) * k) * lerp(38, 88, run) * walk + o.land * 55 + 3;
    leg[i] = leg[i] * swing + legBend[i] * 0.25f + o.land * 26;
    armX[i] = -s * k * swing * 1.05f;
    armBend[i] = lerp(12, 78, run) * walk + 10;
  }
  if (walk < 0.05f) { headY = std::sin(t * 0.45f) * 16 * smoothstep(0.3f, 0.9f, std::sin(t * 0.23f)); headX = std::sin(t * 0.7f) * 2; }
  if (air) {
    float up = saturate(o.vy / 8 + 0.4f);
    leg[0] = lerp(18, 52, up); leg[1] = lerp(-8, -22, up);
    legBend[0] = lerp(24, 74, up); legBend[1] = 34;
    armX[0] = lerp(20, 60, up); armX[1] = lerp(10, -45, up);
    armZ[0] = lerp(-72, -28, up); armZ[1] = lerp(72, 28, up);
    armBend[0] = armBend[1] = 28;
    lean = 6;
  }
  if (o.swimming) {
    lean = 28 + 30 * walk;
    for (int i = 0; i < 2; i++) { float k = i ? -1.f : 1.f; leg[i] = std::sin(t * 6) * 22 * k; legBend[i] = 14; armX[i] = 60 + std::sin(t * 3 + (i ? PI : 0)) * 55; armZ[i] = (i ? 1.f : -1.f) * 30; armBend[i] = 20; }
  }
  if (walk < 0.3f && !air && !em.empty()) {
    float q = o.emoteT;
    if (em == "wave") { armX[1] = 8; armZ[1] = 152 + std::sin(q * 9) * 16; armBend[1] = 24; headY = -8; }
    else if (em == "cheer") { hop = std::fabs(std::sin(q * 6.5f)) * 0.16f; for (int i = 0; i < 2; i++) { armZ[i] = (i ? 1.f : -1.f) * (158 + std::sin(q * 13) * 8); armX[i] = 0; armBend[i] = 8; legBend[i] = 20; leg[i] = 8; } headX = 10; }
    else if (em == "dance") { sway = std::sin(q * 6) * 12; spin = std::sin(q * 3) * 24; hop = std::fabs(std::sin(q * 6)) * 0.05f; for (int i = 0; i < 2; i++) { float k = i ? 1.f : -1.f; armX[i] = 45 + std::sin(q * 6 + k) * 38; armZ[i] = k * 42; armBend[i] = 80; legBend[i] = 16 + 14 * std::sin(q * 6 + k * 1.5f); leg[i] = legBend[i] * 0.5f; } headY = std::sin(q * 6) * 14; }
    else if (em == "sit") { hip = 0.28f; for (int i = 0; i < 2; i++) { leg[i] = 84; legBend[i] = 14; armX[i] = -28; armBend[i] = 6; } }
  }

  // a joint at `at`, turned by the walk cycle or by a clip made in the Studio
  Vec3 turned;
  auto bend = [&](const char* name, const Mat4& at, Vec3 own) {
    if (posing == o.e.id) joints.push_back({name, at});
    const Acting::Bone* b = o.act.bones.empty() ? nullptr : o.act.bone(name);
    turned = b ? lerp(own, b->r, b->w) : own;
    return b ? at * Mat4::trs(b->p * b->w, Quat::euler(turned), {1, 1, 1}) : at * Mat4::rotate(Quat::euler(turned));
  };
  static const char* names[2][4] = {{"Left arm", "Left elbow", "Left leg", "Left knee"}, {"Right arm", "Right elbow", "Right leg", "Right knee"}};
  Mat4 root = m * T(0, hop, 0) * R(0, spin, 0);
  Mat4 pelvis = bend("Body", root * T(0, hip + bob + breathe * 0.004f, 0), {-lean, 0, sway * 0.5f});
  const Acting::Bone* body = o.act.bone("Body");
  float upright = lean * (body ? 1 - body->w : 1);
  Mat4 chest = bend("Chest", pelvis * T(0, 0.05f, 0), {0, -s * 7 * walk, -sway});
  // body
  part(box, pelvis * T(0, 0.02f, 0), {0.34f, 0.17f, 0.24f}, joint);
  part(box, chest * T(0, 0.28f, 0), {0.47f, 0.44f, 0.31f}, main);
  part(box, chest * T(0, 0.33f, -0.115f), {0.33f, 0.21f, 0.11f}, white);
  part(ball, chest * T(0, 0.33f, -0.172f), {0.085f, 0.085f, 0.03f}, eye);
  part(box, chest * T(0, 0.31f, 0.19f), {0.31f, 0.33f, 0.15f}, white);  // backpack
  part(tube, chest * T(0, 0.53f, 0), {0.15f, 0.09f, 0.15f}, joint);
  // head
  Mat4 head = bend("Head", chest * T(0, 0.745f, 0), {lean * 0.8f + headX, headY + s * 4 * walk, sway * 0.4f});
  part(box, head, {0.50f, 0.40f, 0.43f}, main);
  part(box, head * T(0, -0.005f, -0.105f), {0.42f, 0.285f, 0.25f}, dark);
  o.blink = o.blink > 0 ? o.blink - dt : (std::sin(t * 1.3f) > 0.995f ? 0.12f : 0);
  float lid = o.blink > 0 ? 0.15f : 1;
  for (int k = -1; k <= 1; k += 2) {
    part(pill, head * T(float(k) * 0.088f, 0.005f, -0.228f), {0.062f, 0.115f * lid, 0.022f}, eye);
    part(tube, head * T(float(k) * 0.262f, -0.01f, 0) * R(0, 0, 90), {0.17f, 0.05f, 0.17f}, white);
  }
  part(tube, head * T(0, 0.25f, 0), {0.026f, 0.13f, 0.026f}, joint);
  part(ball, head * T(0, 0.33f, 0), {0.075f, 0.075f, 0.075f}, eye);
  // limbs
  for (int i = 0; i < 2; i++) {
    float k = i ? 1.f : -1.f;
    Mat4 hipJ = bend(names[i][2], pelvis * R(upright, 0, 0) * T(k * 0.125f, -0.04f, 0), {leg[i], 0, 0});
    float thigh = turned.x;
    part(ball, hipJ, {0.17f, 0.17f, 0.17f}, joint);
    part(pill, hipJ * T(0, -0.17f, 0), {0.155f, 0.36f, 0.155f}, white);
    Mat4 knee = bend(names[i][3], hipJ * T(0, -0.34f, 0), {-legBend[i], 0, 0});
    part(ball, knee, {0.13f, 0.13f, 0.13f}, joint);
    part(pill, knee * T(0, -0.15f, 0), {0.165f, 0.32f, 0.165f}, main);
    Mat4 foot = knee * T(0, -0.33f, 0) * R(-turned.x - thigh + (air ? -18 : 0), 0, 0);
    part(box, foot * T(0, 0.0f, -0.055f), {0.18f, 0.13f, 0.31f}, main);
    part(box, foot * T(0, -0.05f, -0.055f), {0.185f, 0.04f, 0.315f}, dark);
    Mat4 sh = bend(names[i][0], chest * T(k * 0.29f, 0.43f, 0), {armX[i], 0, armZ[i]});
    part(ball, sh, {0.19f, 0.19f, 0.19f}, main);
    part(pill, sh * T(0, -0.14f, 0), {0.115f, 0.29f, 0.115f}, white);
    Mat4 el = bend(names[i][1], sh * T(0, -0.275f, 0), {armBend[i], 0, 0});
    part(ball, el, {0.105f, 0.105f, 0.105f}, joint);
    part(pill, el * T(0, -0.12f, 0), {0.125f, 0.25f, 0.125f}, main);
    part(ball, el * T(0, -0.27f, 0), {0.13f, 0.14f, 0.13f}, dark);
  }
}

// ---------------------------------------------------------------- car
void View::car(Obj& o, const Mat4& m, const Mat4& delta, float dt) {
  auto box = w_.assets.shape("rounded"), ball = w_.assets.shape("sphere"), tube = w_.assets.shape("cylinder");
  Material paint = o.e.mat, glass, rubber, metal, head, tail, trim;
  if (paint.shading == Shading::Standard) paint.shading = Shading::Clearcoat;
  material(o.e, paint);
  glass.color = {0.015f, 0.02f, 0.028f};
  glass.roughness = 0.06f;
  glass.shading = Shading::Clearcoat;
  rubber.color = {0.018f, 0.018f, 0.02f};
  rubber.roughness = 0.85f;
  metal.color = {0.75f, 0.76f, 0.78f};
  metal.metallic = 1;
  metal.roughness = 0.25f;
  trim = rubber;
  trim.roughness = 0.5f;
  head.color = head.emissive = {1, 0.93f, 0.80f};
  bool night = w_.env.time < 6.7f || w_.env.time > 17.6f;
  head.glow = night ? 18 : 3;
  tail.color = tail.emissive = {0.9f, 0.02f, 0.02f};
  tail.glow = (o.ride ? o.ride->braking : o.gas < -0.05f) || (o.vehicle >= 0 && w_.input.key("space") && o.e.id == w_.playerId) ? 10 : night ? 3.5f : 1.f;
  auto part = [&](const std::shared_ptr<MeshAsset>& mesh, const Mat4& at, Vec3 size, const Material& mat) { Mat4 k = m * at * Mat4::scale(size); push(mesh, k, delta * k, mat, o.e.id); };
  auto T = [](float x, float y, float z) { return Mat4::translate({x, y, z}); };
  part(w_.assets.shape("carbody"), Mat4(), {1, 1, 1}, paint);
  part(w_.assets.shape("carcabin"), Mat4(), {1, 1, 1}, glass);
  part(box, T(0, 0.885f, 0.22f), {1.12f, 0.05f, 0.95f}, paint);           // roof
  part(box, T(0, -0.20f, 0), {1.86f, 0.12f, 3.2f}, trim);                 // sills
  part(box, T(0, -0.17f, -2.03f), {1.35f, 0.16f, 0.14f}, trim);
  part(box, T(0, -0.13f, 2.02f), {1.35f, 0.16f, 0.14f}, trim);
  part(box, T(0, 0.52f, 1.86f), {1.62f, 0.045f, 0.30f}, paint);           // spoiler
  for (int k = -1; k <= 1; k += 2) {
    float x = float(k);
    part(box, T(x * 0.55f, 0.47f, 1.88f), {0.05f, 0.12f, 0.18f}, trim);
    part(ball, T(x * 0.60f, 0.08f, -1.98f), {0.34f, 0.13f, 0.16f}, head);
    part(box, T(x * 0.58f, 0.17f, 2.03f), {0.42f, 0.09f, 0.07f}, tail);
    part(box, T(x * 0.90f, 0.46f, -0.58f), {0.20f, 0.11f, 0.12f}, paint);  // mirrors
    if (night && (o.vehicle >= 0 || o.ride)) {
      LightItem l;
      l.type = LightItem::Spot;
      l.pos = m.point({x * 0.6f, 0.12f, -2.15f});
      l.dir = normalize(m.dir({0, -0.16f, -1}));
      l.color = {1, 0.93f, 0.80f};
      l.intensity = 260;
      l.range = 38;
      l.inner = 12;
      l.outer = 30;
      l.shadow = k < 0;
      in.lights.push_back(l);
    }
  }
  for (int i = 0; i < 4; i++) {
    float x = i & 1 ? 1.f : -1.f, sx = length(m.col(0));
    Mat4 w = m * T(x * 0.875f, -0.36f, i < 2 ? -1.31f : 1.31f), old = delta * w;
    if (o.vehicle >= 0 && w_.playing) {
      Vec3 p;
      Quat q;
      bool c;
      float slip;
      w_.physics().wheel(o.vehicle, i, p, q, c, slip);
      Mat4 rel = inverse(Mat4::trs(o.e.pos, o.e.rot, {1, 1, 1})) * Mat4::trs(p, q, {1, 1, 1});  // relative to the last physics step
      Mat4 rigid = m;
      for (int k = 0; k < 3; k++) { Vec3 a = normalize(m.col(k)); rigid.m[k * 4] = a.x; rigid.m[k * 4 + 1] = a.y; rigid.m[k * 4 + 2] = a.z; }
      w = rigid * rel * Mat4::scale(Vec3(sx));
      old = delta * w;
    }
    if (o.ride) {
      const Ride& r = *o.ride;
      float turn = i < 2 ? clamp(-r.steer * 24 + float(r.drift) * 26, -32.f, 32.f) : 0;
      w = m * T(x * 0.875f, -0.36f - r.travel[i] / sx, i < 2 ? -1.31f : 1.31f) * Mat4::rotate(Quat::euler({0, turn, 0}) * Quat::axisAngle({1, 0, 0}, r.spin[i]));
      old = delta * w;
    }
    auto wheel = [&](const std::shared_ptr<MeshAsset>& mesh, const Mat4& at, Vec3 size, const Material& mat) { Mat4 k = at * Mat4::scale(size); push(mesh, w * k, old * k, mat, o.e.id); };
    Mat4 side = Mat4::rotate(Quat::euler({0, 0, 90}));
    wheel(tube, side, {0.74f, 0.25f, 0.74f}, rubber);
    wheel(tube, side, {0.50f, 0.262f, 0.50f}, trim);
    for (int k = 0; k < 5; k++) wheel(box, Mat4::rotate(Quat::euler({float(k) * 72, 0, 0})) * T(x * 0.122f, 0.13f, 0), {0.03f, 0.25f, 0.07f}, metal);
    wheel(tube, side, {0.13f, 0.285f, 0.13f}, metal);
  }
  (void)dt;
}

// ---------------------------------------------------------------- 2D
Vec3 View::project(Vec3 p) const {
  Vec4 c = Mat4::perspective(radians(in.cam.fov), float(r_.width()) / float(std::max(1, r_.height())), in.cam.near, in.cam.far) * (in.cam.view() * Vec4(p, 1));
  if (c.w < 0.05f) return {0, 0, -1};
  return {(c.x / c.w * 0.5f + 0.5f) * float(r_.width()), (0.5f - c.y / c.w * 0.5f) * float(r_.height()), c.w};
}
Ray View::ray(float px, float py) const {
  float a = float(r_.width()) / float(std::max(1, r_.height())), t = std::tan(radians(in.cam.fov) / 2);
  Vec3 d{(px / float(std::max(1, r_.width())) * 2 - 1) * t * a, (1 - py / float(std::max(1, r_.height())) * 2) * t, -1};
  return {in.cam.pos, normalize(in.cam.rot * d)};
}
void View::label(const std::string& s, float x, float y, float px, Vec4 c, float bold, int align, float outline) {
  Font& f = r_.font();
  int W = r_.width(), H = r_.height();
  if (align) x -= f.measure(s, px) * (align == 1 ? 0.5f : 1.f);
  if (outline > 0) f.text(in.ui, s, x, y + px * 0.04f, px, {0, 0, 0, c.w * outline}, bold * 0.12f + 0.2f, W, H);
  f.text(in.ui, s, x, y, px, c, bold * 0.12f, W, H);
}
static std::vector<std::string> wrap(const Font& f, const std::string& s, float px, float width) {
  std::vector<std::string> out;
  std::string line, word;
  auto flush = [&] { if (word.empty()) return; if (!line.empty() && f.measure(line + " " + word, px) > width) { out.push_back(line); line.clear(); } line += (line.empty() ? "" : " ") + word; word.clear(); };
  for (char c : s) { if (c == '\n') { flush(); out.push_back(line); line.clear(); } else if (c == ' ') flush(); else word += c; }
  flush();
  if (!line.empty()) out.push_back(line);
  return out;
}

void View::drawings() {
  int W = r_.width(), H = r_.height();
  float k = float(H) / 720;
  for (auto& d : w_.drawing) {
    size_t first = in.ui.size();
    float base = (d.y + (d.kind == Draw::Box ? d.h : 0)) * k;
    if (d.kind == Draw::Text) {
      if (d.a.w > 0.004f) label(d.text, d.x * k, d.y * k, d.size * k, d.a, d.bold, int(d.w), d.shadow);
    } else if (d.kind == Draw::Box) {
      if (d.shadow > 0) uiBox(in.ui, d.x * k, (d.y + 3) * k, d.w * k, d.h * k, d.size * k, {0, 0, 0, d.a.w * d.shadow}, W, H);
      size_t at = in.ui.size();
      uiBox(in.ui, d.x * k, d.y * k, d.w * k, d.h * k, d.size * k, d.a, W, H);
      static const int corner[6] = {0, 1, 2, 0, 2, 3};
      for (size_t i = 0; at + i < in.ui.size(); i++) { int c = corner[i % 6]; if (d.down ? c >= 2 : c == 1 || c == 2) in.ui[at + i].color = d.b; }
    } else if (d.kind == Draw::Ring) uiRing(in.ui, d.x * k, d.y * k, d.w * k, d.h * k, d.a, W, H, d.from, d.to);
    else uiLine(in.ui, {d.x * k, d.y * k}, {d.w * k, d.h * k}, d.size * k, d.a, W, H);
    if (d.slant != 0 && d.kind != Draw::Line) for (size_t i = first; i < in.ui.size(); i++) { float y = (1 - in.ui[i].pos.y) / 2 * float(H); in.ui[i].pos.x += (base - y) * d.slant * 2 / float(W); }
  }
}
void View::hud(const Controls& ctl, float s) {
  int W = r_.width(), H = r_.height();
  float fw = float(W), fh = float(H);
  Font& f = r_.font();
  // words in the world, far ones first
  struct Tag { float z; const Obj* o; Vec3 p; bool bubble; };
  std::vector<Tag> tags;
  for (auto& op : w_.objects()) {
    Obj& o = *op;
    if (o.dead || !o.e.visible) continue;
    Vec3 at = w_.renderMatrix(o).col(3);
    if (o.e.text) { Vec3 p = project(at); if (p.z > 0.2f) tags.push_back({p.z, &o, p, false}); }
    if (!o.say.empty() && (o.sayUntil > w_.time)) { AABB b = w_.bounds(o); Vec3 p = project({at.x, b.hi.y + 0.25f, at.z}); if (p.z > 0.2f && p.z < 80) tags.push_back({p.z, &o, p, true}); }
  }
  std::sort(tags.begin(), tags.end(), [](auto& a, auto& b) { return a.z > b.z; });
  float focal = fh / (2 * std::tan(radians(in.cam.fov) / 2));
  for (auto& t : tags) {
    if (t.bubble) {
      float px = clamp(16 * s * 9 / std::max(5.f, t.z), 9 * s, 18 * s), pad = px * 0.65f, w = 0;
      auto lines = wrap(f, t.o->say, px, 15 * px);
      for (auto& l : lines) w = std::max(w, f.measure(l, px));
      float h = float(lines.size()) * px * 1.25f, x = clamp(t.p.x - w / 2 - pad, 4 * s, std::max(4 * s, fw - w - pad * 2 - 4 * s)), y = std::max(4 * s, t.p.y - h - pad * 2);
      uiBox(in.ui, x, y + px * 0.12f, w + pad * 2, h + pad * 1.6f, px * 0.8f, {0, 0, 0, 0.18f}, W, H);
      uiBox(in.ui, x, y, w + pad * 2, h + pad * 1.6f, px * 0.8f, {1, 1, 1, 0.96f}, W, H);
      uiBox(in.ui, t.p.x - px * 0.22f, y + h + pad * 1.6f - px * 0.1f, px * 0.44f, px * 0.44f, px * 0.2f, {1, 1, 1, 0.96f}, W, H);
      for (size_t i = 0; i < lines.size(); i++) label(lines[i], x + pad, y + pad * 0.8f + px * (0.95f + 1.25f * float(i)), px, {0.08f, 0.09f, 0.12f, 1}, 0);
    } else {
      auto& c = *t.o->e.text;
      float px = c.fixed ? c.size * 60 * s : c.size * maxComp(vabs(t.o->e.scale)) * focal / t.z, a = c.fixed ? 1 : saturate((90 - t.z) / 20) * saturate((px - 4 * s) / (4 * s));
      if (a <= 0 || px > fh) continue;
      auto lines = wrap(f, c.text, px, 1e9f);
      for (size_t i = 0; i < lines.size(); i++) label(lines[i], t.p.x, t.p.y + px * (0.35f + float(i) * 1.2f - float(lines.size() - 1) * 0.6f), px, {c.color, a}, 0.15f, 1, 0.55f);
    }
  }
  if (!w_.playing) return;
  drawings();

  const Hud& g = w_.hud;
  float m = 16 * s, y = m;
  Vec4 panel{0.03f, 0.04f, 0.06f, 0.55f}, white{1, 1, 1, 1};
  if (g.showScore) {
    std::string t = std::to_string(w_.score);
    float px = 26 * s, w = f.measure(t, px) + 62 * s;
    uiBox(in.ui, m, y, w, 44 * s, 22 * s, panel, W, H);
    uiBox(in.ui, m + 10 * s, y + 10 * s, 24 * s, 24 * s, 12 * s, {1, 0.76f, 0.12f, 1}, W, H);
    uiBox(in.ui, m + 15 * s, y + 15 * s, 14 * s, 14 * s, 7 * s, {1, 0.90f, 0.45f, 1}, W, H);
    label(t, m + 44 * s, y + 31 * s, px, white, 0.25f);
    y += 52 * s;
  }
  for (auto& [n, v] : g.labels) {
    std::string t = n + ": " + v;
    float px = 17 * s, w = f.measure(t, px) + 26 * s;
    uiBox(in.ui, m, y, w, 32 * s, 16 * s, panel, W, H);
    label(t, m + 13 * s, y + 22 * s, px, white, 0.05f);
    y += 38 * s;
  }
  float by = m;
  for (auto& [n, b] : g.bars) {
    float w = std::min(220 * s, fw * 0.4f), x = (fw - w) / 2;
    label(n, fw / 2, by + 12 * s, 13 * s, white, 0.1f, 1, 0.5f);
    uiBox(in.ui, x, by + 18 * s, w, 14 * s, 7 * s, panel, W, H);
    if (b.first > 0.01f) uiBox(in.ui, x + 2 * s, by + 20 * s, std::max(10 * s, (w - 4 * s) * b.first), 10 * s, 5 * s, {std::pow(b.second.x, 0.45f), std::pow(b.second.y, 0.45f), std::pow(b.second.z, 0.45f), 1}, W, H);
    by += 42 * s;
  }
  if (g.messageUntil > w_.time && !w_.ended) {
    float a = saturate((g.messageUntil - w_.time) * 4), px = std::min(44 * s, fw / std::max(8.f, f.measure(g.message, 1) * 1.15f));
    auto lines = wrap(f, g.message, px, fw * 0.9f);
    for (size_t i = 0; i < lines.size(); i++) label(lines[i], fw / 2, fh * 0.30f + float(i) * px * 1.2f, px, {1, 1, 1, a}, 0.35f, 1, 0.6f);
  }
  if (w_.ended) {
    uiBox(in.ui, 0, 0, fw, fh, 0, {0.02f, 0.03f, 0.06f, 0.45f}, W, H);
    float px = std::min(68 * s, fw * 0.86f / std::max(1.f, f.measure(g.title, 1)));
    label(g.title, fw / 2, fh * 0.45f, px, white, 0.45f, 1, 0.5f);
    label(g.subtitle, fw / 2, fh * 0.45f + 44 * s, 20 * s, {1, 1, 1, 0.6f + 0.3f * std::sin(float(w_.clock) * 4)}, 0.1f, 1, 0.5f);
    return;
  }
  for (auto& b : ctl.buttons) {
    bool on = b.finger >= 0;
    uiBox(in.ui, b.x - b.r, b.y - b.r, b.r * 2, b.r * 2, b.r, {1, 1, 1, on ? 0.38f : 0.16f}, W, H);
    uiRing(in.ui, b.x, b.y, b.r, 2 * s, {1, 1, 1, 0.55f}, W, H);
    float px = std::min(18 * s, b.r * 1.6f / std::max(1.f, f.measure(b.label, 1)));
    label(b.label, b.x, b.y + px * 0.35f, px, white, 0.2f, 1, 0.3f);
  }
  if (ctl.touch && !w_.frozen && (w_.playerId || ctl.stickFinger >= 0) && !(w_.get(w_.playerId) && w_.get(w_.playerId)->ride && w_.get(w_.playerId)->ride->pilot > 0)) {
    Vec2 c = ctl.stickFinger >= 0 ? ctl.stickAt : Vec2{92 * s, fh - 92 * s}, k = ctl.stickFinger >= 0 ? ctl.stickNow : c;
    float r = 56 * s;
    uiBox(in.ui, c.x - r, c.y - r, r * 2, r * 2, r, {1, 1, 1, 0.10f}, W, H);
    uiRing(in.ui, c.x, c.y, r, 2 * s, {1, 1, 1, 0.4f}, W, H);
    uiBox(in.ui, k.x - 25 * s, k.y - 25 * s, 50 * s, 50 * s, 25 * s, {1, 1, 1, 0.55f}, W, H);
  }
}

// ---------------------------------------------------------------- touch and mouse while playing
void Controls::layout(const World& w, int W, int H, float s) {
  std::vector<Button> want;
  Obj* p = w.get(w.playerId);
  float r = 36 * s, x = float(W) - 62 * s, y = float(H) - 66 * s;
  if (w.frozen || (p && p->ride && p->ride->pilot > 0)) { buttons.clear(); return; }
  if (touch && p && p->ride && p->e.car->drivable) {
    want.push_back({"Drift", "space", x, y, r * 1.25f});
    want.push_back({"Nitro", "n", x - 104 * s, y + 4 * s, r * 1.05f});
    want.push_back({"Brake", "down", x - 6 * s, y - 100 * s, r * 0.95f});
  } else if (touch && p && (p->vehicle >= 0 || (p->e.player && p->e.player->jump > 0))) want.push_back({p->vehicle >= 0 ? "Brake" : "Jump", "space", x, y, r * 1.15f});
  static const float ox[] = {-92, 0, -92, -178, -178, 0}, oy[] = {0, -96, -92, 0, -92, -186};
  if (want.size() > 1) {  // cars: buttons of scripts go above
    for (size_t i = 0; i < w.hud.buttons.size() && i < 3; i++) want.push_back({w.hud.buttons[i].label, w.hud.buttons[i].key, x - (100 + 78 * float(i)) * s, y - 96 * s, r * 0.85f});
    for (auto& b : want) for (auto& o : buttons) if (o.key == b.key) b.finger = o.finger;
    buttons = want;
    return;
  }
  size_t k = want.empty() ? 1 : 0;
  if (want.empty() && !w.hud.buttons.empty()) want.push_back({w.hud.buttons[0].label, w.hud.buttons[0].key, x, y, r * 1.15f});
  for (size_t i = k; i < w.hud.buttons.size() && i - k < 6; i++) want.push_back({w.hud.buttons[i].label, w.hud.buttons[i].key, x + ox[i - k] * s, y + oy[i - k] * s, r});
  for (auto& b : want) for (auto& o : buttons) if (o.key == b.key) b.finger = o.finger;
  buttons = want;
}
void Controls::down(World& w, int id, float x, float y, bool isTouch, float s, int W, int H) {
  touch = isTouch;
  pointer = downAt = {x, y};
  downTime = w.clock;
  moved = 0;
  if (w.ended) return;
  for (auto& b : buttons) if (length(Vec2{x - b.x, y - b.y}) < b.r * 1.2f) { b.finger = id; w.input.down.insert(b.key); w.input.pressed.insert(b.key); return; }
  if (isTouch && w.playerId && !w.frozen && stickFinger < 0 && x < float(W) * 0.42f && y > float(H) * 0.35f) { stickFinger = id; stickAt = stickNow = {x, y}; return; }
  if (lookFinger < 0) { lookFinger = id; lookLast = {x, y}; }
  if (!isTouch) { w.input.down.insert("mouse"); w.input.pressed.insert("mouse"); }
  w.input.pointerDown = true;
}
void Controls::move(World& w, int id, float x, float y, float s) {
  if (id == stickFinger) {
    Vec2 d = Vec2{x, y} - stickAt;
    float r = 56 * s, l = length(d);
    if (l > r) d = d * (r / l);
    stickNow = stickAt + d;
    Vec2 v = d * (1 / r);
    if (length(v) < 0.12f) v = {};
    w.input.stick = {v.x, -v.y};
    return;
  }
  for (auto& b : buttons) if (b.finger == id) return;
  pointer = {x, y};
  if (id == lookFinger) {
    Vec2 d = Vec2{x, y} - lookLast;
    lookLast = {x, y};
    moved += length(d);
    if (moved > 5 * s) w.input.look += d * (0.28f / s);
  }
}
void Controls::up(World& w, int id, float x, float y, float s) {
  if (!touch) w.input.down.erase("mouse");
  if (id == stickFinger) {
    stickFinger = -1;
    w.input.stick = {};
    if (length(Vec2{x, y} - stickAt) < 9 * s && w.clock - downTime < 0.3) { pointer = {x, y}; w.input.tapped = true; }  // menus of scripts reach under the stick
    return;
  }
  for (auto& b : buttons) if (b.finger == id) { b.finger = -1; w.input.down.erase(b.key); return; }
  if (w.ended) { if (w.clock - downTime < 1) w.restart(); return; }
  if (id == lookFinger) lookFinger = -1;
  w.input.pointerDown = false;
  if (moved < 9 * s && w.clock - downTime < 0.6) { pointer = {x, y}; w.input.tapped = true; }
}
void Controls::cancel(World& w) {
  stickFinger = lookFinger = -1;
  for (auto& b : buttons) b.finger = -1;
  w.input = Input();
}
}  // namespace zino
