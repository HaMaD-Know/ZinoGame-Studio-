#include "scene/scene.h"

namespace zino {

bool parseColor(const std::string& in, Vec3& out) {
  static const std::map<std::string, const char*> names = {
      {"red", "#f43b3b"}, {"orange", "#ff8a1f"}, {"yellow", "#ffd52e"}, {"green", "#38c653"}, {"lime", "#a4e635"}, {"teal", "#1fbfae"}, {"cyan", "#34d5f5"}, {"blue", "#2f7bff"},
      {"navy", "#1c2f78"}, {"purple", "#8a4dff"}, {"pink", "#ff6fb5"}, {"magenta", "#e935c1"}, {"white", "#ffffff"}, {"black", "#0b0b0d"}, {"gray", "#8a8f98"}, {"grey", "#8a8f98"},
      {"brown", "#8a5a33"}, {"gold", "#ffc23d"}, {"silver", "#c9ced6"}, {"skin", "#f0b98d"}};
  std::string s;
  for (char c : in) if (c != ' ') s += char(tolower((unsigned char)c));
  auto it = names.find(s);
  if (it != names.end()) s = it->second;
  unsigned r, g, b;
  if (s.size() == 4 && s[0] == '#') s = std::string("#") + s[1] + s[1] + s[2] + s[2] + s[3] + s[3];
  if (s.size() < 7 || sscanf(s.c_str(), "#%2x%2x%2x", &r, &g, &b) != 3) return false;
  out = srgbToLinear(Vec3(float(r), float(g), float(b)) / 255.f);
  return true;
}
Vec3 colorOf(const Json& j, Vec3 d) {
  if (j.isArray()) return srgbToLinear(j.vec3());
  if (j.isString()) parseColor(j.str(), d);
  return d;
}

static void rd(const Json& j, const char* k, float& v) { v = j[k].num(v); if (!std::isfinite(v)) v = 0; }
static void rd(const Json& j, const char* k, int& v) { if (j[k].isNumber()) v = int(j[k].num()); }
static void rd(const Json& j, const char* k, bool& v) { v = j[k].boolean(v); }
static void rd(const Json& j, const char* k, std::string& v) { if (j[k].isString()) v = j[k].str(); }
static void rc(const Json& j, const char* k, Vec3& v) { v = colorOf(j[k], v); }

void Entity::read(const Json& j) {
  Entity e;
  e.id = uint32_t(j["id"].num());
  e.parent = uint32_t(j["parent"].num());
  rd(j, "name", e.name);
  rd(j, "tag", e.tag);
  rd(j, "shape", e.shape);
  e.pos = j["pos"].vec3();
  e.rot = Quat::euler(j["rot"].vec3());
  e.scale = j["scale"].isNumber() ? Vec3(j["scale"].num(1)) : j["scale"].vec3({1, 1, 1});
  if (!finite(e.pos)) e.pos = {};
  for (int i = 0; i < 3; i++) if (std::fabs(e.scale[i]) < 1e-3f || !std::isfinite(e.scale[i])) e.scale[i] = 1e-3f;
  rd(j, "visible", e.visible);
  rd(j, "shadow", e.shadow);
  rd(j, "locked", e.locked);
  rd(j, "anim", e.anim);
  rd(j, "animSpeed", e.animSpeed);

  const Json& m = j["mat"];
  Material& mt = e.mat;
  rc(m, "color", mt.color);
  mt.emissive = colorOf(m["emissive"], mt.color);
  rd(m, "metallic", mt.metallic);
  rd(m, "roughness", mt.roughness);
  rd(m, "opacity", mt.opacity);
  rd(m, "glow", mt.glow);
  rd(m, "scale", mt.scale);
  rd(m, "bump", mt.bump);
  rd(m, "glass", mt.glass);
  rd(m, "worldUV", mt.worldUV);
  rd(m, "doubleSided", mt.doubleSided);
  if (mt.glass && mt.opacity > 0.9f) mt.opacity = 0.25f;
  rd(m, "pattern", e.pattern);
  for (size_t i = 0; i < kPatternNames.size(); i++) if (kPatternNames[i] == e.pattern) mt.pattern = int(i);
  std::string sh = m["shading"].str("");
  mt.shading = sh == "clearcoat" ? Shading::Clearcoat : sh == "toon" ? Shading::Toon : Shading::Standard;
  rd(m, "texture", e.texture);
  rd(m, "shader", e.shader);
  for (int i = 0; i < 4; i++) mt.user[i] = m["params"].at(size_t(i)).num(0);

  if (const Json& c = j["body"]; c.isObject()) {
    BodyCfg b;
    rd(c, "type", b.type); rd(c, "shape", b.shape); rd(c, "mass", b.mass); rd(c, "friction", b.friction); rd(c, "bounce", b.bounce); rd(c, "gravity", b.gravity); rd(c, "drag", b.drag);
    rd(c, "sensor", b.sensor); rd(c, "lockRotation", b.lockRotation); rd(c, "flat", b.flat); rd(c, "fast", b.fast);
    if (b.type != "none") e.body = b;
  }
  if (const Json& c = j["light"]; c.isObject()) {
    LightCfg l;
    rd(c, "type", l.type); rc(c, "color", l.color); rd(c, "intensity", l.intensity); rd(c, "range", l.range); rd(c, "inner", l.inner); rd(c, "outer", l.outer); rd(c, "shadow", l.shadow);
    e.light = l;
  }
  if (const Json& c = j["player"]; c.isObject()) {
    PlayerCfg p;
    rd(c, "speed", p.speed); rd(c, "run", p.run); rd(c, "jump", p.jump); rd(c, "distance", p.distance); rd(c, "height", p.height); rd(c, "turn", p.turn); rd(c, "view", p.view); rd(c, "jumps", p.jumps);
    e.player = p;
  }
  if (const Json& c = j["car"]; c.isObject()) { CarCfg k; rd(c, "power", k.power); rd(c, "grip", k.grip); rd(c, "steer", k.steer); rd(c, "distance", k.distance); rd(c, "drivable", k.drivable); rd(c, "style", k.style); rd(c, "topSpeed", k.topSpeed); rd(c, "accel", k.accel); rd(c, "drift", k.drift); rd(c, "steering", k.steering); rd(c, "pilot", k.pilot); rd(c, "lane", k.lane); e.car = k; }
  if (const Json& c = j["particles"]; c.isObject()) {
    ParticleCfg p;
    rd(c, "preset", p.preset); rd(c, "rate", p.rate); rd(c, "size", p.size); rd(c, "spread", p.spread); rd(c, "speed", p.speed); rd(c, "on", p.on);
    if (c.has("color")) p.color = colorOf(c["color"], {1, 1, 1});
    e.particles = p;
  }
  if (const Json& c = j["water"]; c.isObject()) { WaterCfg w; rc(c, "color", w.color); rd(c, "height", w.height); rd(c, "length", w.length); rd(c, "speed", w.speed); rd(c, "clarity", w.clarity); e.water = w; }
  if (const Json& c = j["terrain"]; c.isObject()) {
    TerrainCfg t;
    auto& d = t.desc;
    rd(c, "size", d.size); rd(c, "height", d.height); rd(c, "detail", d.detail); rd(c, "seed", d.seed); rd(c, "res", d.res); rd(c, "style", d.style); rd(c, "sculpt", d.sculpt); rd(c, "flat", d.flat);
    d.size = clamp(d.size, 10.f, 1000.f);
    rd(c, "low", t.low); rd(c, "slope", t.slope); rd(c, "path", t.path); rd(c, "peak", t.peak);
    rd(c, "snow", t.snow); rd(c, "shore", t.shore); rd(c, "slopeLimit", t.slopeLimit); rd(c, "scale", t.scale);
    rc(c, "tint", t.tint); rd(c, "wet", t.wet);
    rd(c, "grass", t.grass); rd(c, "grassHeight", t.grassHeight); rd(c, "grassDensity", t.grassDensity); rc(c, "grassA", t.grassA); rc(c, "grassB", t.grassB);
    e.terrain = t;
  }
  if (const Json& c = j["scatter"]; c.isObject()) {
    ScatterCfg s;
    rd(c, "kind", s.kind); rd(c, "count", s.count); rd(c, "seed", s.seed); rd(c, "radius", s.radius); rd(c, "size", s.size); rd(c, "slope", s.slope); rd(c, "minHeight", s.minHeight); rd(c, "clear", s.clear); rd(c, "solid", s.solid); rc(c, "color", s.color);
    rd(c, "road", s.road); rd(c, "face", s.face); rd(c, "near", s.near); rd(c, "far", s.far); rd(c, "every", s.every); rd(c, "from", s.from); rd(c, "to", s.to); rd(c, "keep", s.keep); rd(c, "side", s.side);
    s.count = clamp(s.count, 0, 5000);
    e.scatter = s;
  }
  if (const Json& c = j["road"]; c.isObject()) {
    RoadCfg r;
    rd(c, "closed", r.closed); rd(c, "kerbs", r.kerbs); rd(c, "lines", r.lines); rd(c, "follow", r.follow); rd(c, "width", r.width); rd(c, "blend", r.blend); rd(c, "lean", r.lean); rd(c, "start", r.start);
    rd(c, "surface", r.surface); rd(c, "rail", r.rail); rc(c, "lineColor", r.lineColor); rc(c, "kerb", r.kerbA);
    r.width = clamp(r.width, 3.f, 38.f);
    r.blend = clamp(r.blend, 1.f, 80.f);
    for (auto& q : c["points"].items()) {
      RoadPoint k;
      if (q.isArray()) { k.p = q.vec3(); if (q.size() > 3) k.width = q.at(3).num(0); }
      else { k.p = q["p"].vec3(); rd(q, "width", k.width); rd(q, "bank", k.bank); rd(q, "rail", k.rail); rd(q, "kind", k.kind); }
      if (finite(k.p) && r.points.size() < 400) r.points.push_back(k);
    }
    e.road = r;
  }
  if (const Json& c = j["onRoad"]; c.isObject()) { RoadSpot r; rd(c, "distance", r.distance); rd(c, "side", r.side); rd(c, "edge", r.edge); rd(c, "height", r.height); rd(c, "turn", r.turn); rd(c, "tilt", r.tilt); e.onRoad = r; }
  if (const Json& c = j["sound"]; c.isObject()) { SoundCfg s; rd(c, "name", s.name); rd(c, "volume", s.volume); rd(c, "pitch", s.pitch); rd(c, "range", s.range); rd(c, "autoplay", s.autoplay); rd(c, "loop", s.loop); e.sound = s; }
  if (const Json& c = j["text"]; c.isObject()) { TextCfg t; rd(c, "text", t.text); rd(c, "size", t.size); rc(c, "color", t.color); rd(c, "fixed", t.fixed); e.text = t; }
  if (const Json& c = j["camera"]; c.isObject()) { CameraCfg k; rd(c, "fov", k.fov); rd(c, "target", k.target); rd(c, "distance", k.distance); rd(c, "height", k.height); e.camera = k; }
  for (auto& s : j["scripts"].items()) e.scripts.push_back(s.str());
  if (j["clips"].size()) {
    auto list = std::make_shared<std::vector<Clip>>(j["clips"].size());
    for (size_t i = 0; i < list->size(); i++) (*list)[i].read(j["clips"].at(i));
    e.clips = list;
  }
  *this = std::move(e);
}

const Clip* Entity::clip(const std::string& n) const {
  if (clips) for (auto& c : *clips) if (c.name == n) return &c;
  return nullptr;
}

void readEnvironment(const Json& j, Environment& e) {
  e = Environment();
  static const std::pair<const char*, float Environment::*> f[] = {
      {"time", &Environment::time}, {"azimuth", &Environment::azimuth}, {"tilt", &Environment::tilt}, {"sun", &Environment::sun}, {"haze", &Environment::haze}, {"ambient", &Environment::ambient},
      {"clouds", &Environment::clouds}, {"cloudDensity", &Environment::cloudDensity}, {"cloudShadows", &Environment::cloudShadows}, {"fog", &Environment::fog}, {"fogFalloff", &Environment::fogFalloff},
      {"fogBase", &Environment::fogBase}, {"shafts", &Environment::shafts}, {"windDir", &Environment::windDir}, {"wind", &Environment::wind}, {"exposure", &Environment::exposure}, {"bloom", &Environment::bloom},
      {"saturation", &Environment::saturation}, {"contrast", &Environment::contrast}, {"warmth", &Environment::warmth}, {"vignette", &Environment::vignette}, {"grain", &Environment::grain},
      {"aberration", &Environment::aberration}, {"sharpen", &Environment::sharpen}, {"softness", &Environment::softness}, {"dof", &Environment::dof}, {"focus", &Environment::focus}, {"motionBlur", &Environment::motionBlur},
      {"shadowDistance", &Environment::shadowDistance}, {"rays", &Environment::rays}};
  for (auto& [k, m] : f) rd(j, k, e.*m);
  rd(j, "tone", e.tone);
  rc(j, "fogColor", e.fogColor);
  rc(j, "ground", e.ground);
}

std::shared_ptr<MeshAsset> collisionMesh(const Entity& e, Assets& a, bool leaves) {
  int kind, seed;
  if (e.shape.rfind("model:", 0) == 0) {
    auto m = a.model(e.shape.substr(6));
    if (!m) return a.shape("cube");
    auto r = std::make_shared<MeshAsset>();
    r->data = m->merged;
    return r;
  }
  if (sscanf(e.shape.c_str(), "tree:%d:%d", &kind, &seed) == 2) return a.shape(e.shape + (leaves ? ":l" : ":t"));
  if (e.shape == "bot" || e.shape == "car" || e.shape.empty()) return nullptr;
  return a.shape(e.shape);
}
}  // namespace zino
