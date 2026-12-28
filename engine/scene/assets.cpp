#include "scene/assets.h"
#include <cstring>
#include "core/log.h"
#include "scene/props.h"
#include "scene/road.h"
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#endif
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#include "stb_image.h"
#define CGLTF_IMPLEMENTATION
#include "cgltf.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace zino {

std::string base64Encode(const uint8_t* d, size_t n) {
  static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string o;
  o.reserve((n + 2) / 3 * 4);
  for (size_t i = 0; i < n; i += 3) {
    uint32_t v = uint32_t(d[i]) << 16 | (i + 1 < n ? uint32_t(d[i + 1]) << 8 : 0) | (i + 2 < n ? d[i + 2] : 0);
    o += t[v >> 18];
    o += t[v >> 12 & 63];
    o += i + 1 < n ? t[v >> 6 & 63] : '=';
    o += i + 2 < n ? t[v & 63] : '=';
  }
  return o;
}

// ---------------------------------------------------------------- shapes and images
std::shared_ptr<MeshAsset> Assets::shape(const std::string& name) {
  auto it = shapes_.find(name);
  if (it != shapes_.end()) return it->second;
  auto m = std::make_shared<MeshAsset>();
  int kind = 0, seed = 1;
  char part = 't';
  if (sscanf(name.c_str(), "tree:%d:%d:%c", &kind, &seed, &part) == 3) {
    MeshData trunk, leaves;
    shapes::tree(uint32_t(seed), kind, trunk, leaves);
    m->data = part == 'l' ? std::move(leaves) : std::move(trunk);
    m->data.computeBox();
  } else if (name.rfind("letters:", 0) == 0 || name.rfind("italic:", 0) == 0) m->data = props::letters(name);
  else if (m->data = shapes::byName(name); m->data.v.empty()) { m->data = props::make(name); m->baked = !m->data.v.empty(); }
  if (m->data.v.empty() && name.rfind("tree:", 0) != 0) m = nullptr;
  return shapes_[name] = m;
}

std::shared_ptr<ImageAsset> decodeImage(const uint8_t* data, size_t size) {
  int w, h, n;
  if (!stbi_info_from_memory(data, int(size), &w, &h, &n) || w > 8192 || h > 8192) return nullptr;
  uint8_t* p = stbi_load_from_memory(data, int(size), &w, &h, &n, 4);
  if (!p) return nullptr;
  auto a = std::make_shared<ImageAsset>();
  a->w = w;
  a->h = h;
  a->rgba.assign(p, p + size_t(w) * size_t(h) * 4);
  stbi_image_free(p);
  while (a->w > 2048 || a->h > 2048) {  // halve huge pictures so they fit on tablets
    int W = std::max(1, a->w / 2), H = std::max(1, a->h / 2);
    std::vector<uint8_t> o(size_t(W) * size_t(H) * 4);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) for (int c = 0; c < 4; c++) {
      auto at = [&](int X, int Y) { return int(a->rgba[(size_t(std::min(Y, a->h - 1)) * size_t(a->w) + size_t(std::min(X, a->w - 1))) * 4 + size_t(c)]); };
      o[(size_t(y) * size_t(W) + size_t(x)) * 4 + size_t(c)] = uint8_t((at(x * 2, y * 2) + at(x * 2 + 1, y * 2) + at(x * 2, y * 2 + 1) + at(x * 2 + 1, y * 2 + 1)) / 4);
    }
    a->rgba = std::move(o);
    a->w = W;
    a->h = H;
  }
  Vec3 sum;
  float seen = 0;
  for (size_t k = 0, step = std::max<size_t>(1, a->rgba.size() / 4 / 4096); k < a->rgba.size() / 4; k += step) {
    const uint8_t* c = &a->rgba[k * 4];
    if (c[3] < 128) continue;
    auto lin = [](uint8_t v) { return std::pow(float(v) / 255, 2.2f); };
    sum += Vec3(lin(c[0]), lin(c[1]), lin(c[2]));
    seen++;
  }
  if (seen > 0) a->average = sum / seen;
  return a;
}

void Assets::add(const std::string& id, const std::string& type, const uint8_t* data, size_t size) {
  if (type == "image") {
    if (auto i = decodeImage(data, size)) images_[id] = i;
    else logError("This picture couldn't be read. PNG and JPG files work best.");
  } else if (type == "model") {
    std::string err;
    if (auto m = loadModel(data, size, &err)) models_[id] = m;
    else logError("This 3D model couldn't be read: %s", err.c_str());
  } else if (type == "sound") sounds_[id].assign(data, data + size);
}
void Assets::remove(const std::string& id) { models_.erase(id); images_.erase(id); sounds_.erase(id); }

// ---------------------------------------------------------------- glTF
std::shared_ptr<ModelAsset> loadModel(const uint8_t* data, size_t size, std::string* error) {
  cgltf_options opt{};
  cgltf_data* g = nullptr;
  auto fail = [&](const char* why) { if (error) *error = why; if (g) cgltf_free(g); return nullptr; };
  if (cgltf_parse(&opt, data, size, &g) != cgltf_result_success) return fail("it isn't a valid .glb file");
  for (size_t i = 0; i < g->buffers_count; i++)
    if (!g->buffers[i].data && g->buffers[i].uri && strncmp(g->buffers[i].uri, "data:", 5) != 0) return fail("it needs extra files. Export it as a single .glb file");
  if (cgltf_load_buffers(&opt, g, nullptr) != cgltf_result_success) return fail("its data is damaged");
  if (cgltf_validate(g) != cgltf_result_success) return fail("its data is damaged");
  for (size_t i = 0; i < g->extensions_required_count; i++) {
    std::string e = g->extensions_required[i];
    if (e == "KHR_mesh_quantization") continue;
    if (e == "KHR_draco_mesh_compression" || e == "EXT_meshopt_compression" || e == "KHR_texture_basisu") return fail("it uses compression. Export it again without compression");
  }
  auto m = std::make_shared<ModelAsset>();
  for (size_t i = 0; i < g->images_count; i++) {
    std::shared_ptr<ImageAsset> img;
    auto& im = g->images[i];
    if (im.buffer_view) img = decodeImage(cgltf_buffer_view_data(im.buffer_view), im.buffer_view->size);
    else if (im.uri && !strncmp(im.uri, "data:", 5)) if (const char* c = strchr(im.uri, ',')) { auto b = base64Decode(c + 1); img = decodeImage(b.data(), b.size()); }
    m->images.push_back(img);
  }
  auto tex = [&](const cgltf_texture_view& v) { int i = v.texture && v.texture->image ? int(v.texture->image - g->images) : -1; return i >= 0 && m->images[size_t(i)] ? i : -1; };
  for (size_t i = 0; i < g->materials_count; i++) {
    auto& s = g->materials[i];
    ModelAsset::Mat o;
    std::string name = s.name ? s.name : "";
    for (auto& c : name) c = char(tolower((unsigned char)c));
    auto has = [&](const char* w) { return name.find(w) != std::string::npos; };
    o.role = has("paint") ? ModelAsset::Paint : has("headlight") || has("headlamp") ? ModelAsset::Headlight : has("brake") || has("taillight") || has("stop lamp") ? ModelAsset::BrakeLight : ModelAsset::Plain;
    m->painted |= o.role == ModelAsset::Paint;
    o.coat = s.has_clearcoat && s.clearcoat.clearcoat_factor > 0.25f;
    if (s.has_pbr_metallic_roughness) {
      auto& p = s.pbr_metallic_roughness;
      o.color = {p.base_color_factor[0], p.base_color_factor[1], p.base_color_factor[2]};
      o.opacity = s.alpha_mode == cgltf_alpha_mode_blend ? p.base_color_factor[3] : 1;
      o.metallic = p.metallic_factor;
      o.roughness = p.roughness_factor;
      o.base = tex(p.base_color_texture);
      o.mr = tex(p.metallic_roughness_texture);
    }
    o.normal = tex(s.normal_texture);
    o.glowTex = tex(s.emissive_texture);
    o.emissive = {s.emissive_factor[0], s.emissive_factor[1], s.emissive_factor[2]};
    o.glow = maxComp(o.emissive) > 0 ? (s.has_emissive_strength ? s.emissive_strength.emissive_strength : 1.f) : 0;
    o.cutout = s.alpha_mode != cgltf_alpha_mode_opaque && o.opacity > 0.98f;
    o.doubleSided = s.double_sided;
    m->materials.push_back(o);
  }
  // nodes sorted so that parents come first
  std::vector<int> index(g->nodes_count, -1);
  std::vector<const cgltf_node*> order;
  for (size_t i = 0; i < g->nodes_count; i++) if (!g->nodes[i].parent) order.push_back(&g->nodes[i]);
  for (size_t i = 0; i < order.size(); i++) for (size_t c = 0; c < order[i]->children_count; c++) order.push_back(order[i]->children[c]);
  for (size_t i = 0; i < order.size(); i++) index[size_t(order[i] - g->nodes)] = int(i);
  size_t triangles = 0;
  std::map<const cgltf_primitive*, ModelAsset::Prim> made;  // parts that use the same mesh share it, so they draw in one go
  for (auto* n : order) {
    ModelAsset::Node o;
    o.name = n->name ? n->name : "";
    o.parent = n->parent ? index[size_t(n->parent - g->nodes)] : -1;
    if (n->has_matrix) { Mat4 mm; memcpy(mm.m, n->matrix, sizeof mm.m); decompose(mm, o.t, o.r, o.s); }
    else {
      if (n->has_translation) o.t = {n->translation[0], n->translation[1], n->translation[2]};
      if (n->has_rotation) o.r = {n->rotation[0], n->rotation[1], n->rotation[2], n->rotation[3]};
      if (n->has_scale) o.s = {n->scale[0], n->scale[1], n->scale[2]};
    }
    o.skin = n->skin ? int(n->skin - g->skins) : -1;
    for (size_t k = 0; n->mesh && k < n->mesh->primitives_count; k++) {
      auto& p = n->mesh->primitives[k];
      if (p.type != cgltf_primitive_type_triangles) continue;
      if (auto it = made.find(&p); it != made.end() && !it->second.skinned) { o.prims.push_back(it->second); triangles += it->second.mesh->data.i.size() / 3; continue; }
      const cgltf_accessor *pos = nullptr, *nrm = nullptr, *uv = nullptr, *col = nullptr, *jo = nullptr, *we = nullptr;
      for (size_t a = 0; a < p.attributes_count; a++) {
        auto& at = p.attributes[a];
        if (at.type == cgltf_attribute_type_position) pos = at.data;
        else if (at.type == cgltf_attribute_type_normal) nrm = at.data;
        else if (at.type == cgltf_attribute_type_texcoord && at.index == 0) uv = at.data;
        else if (at.type == cgltf_attribute_type_color && at.index == 0) col = at.data;
        else if (at.type == cgltf_attribute_type_joints && at.index == 0) jo = at.data;
        else if (at.type == cgltf_attribute_type_weights && at.index == 0) we = at.data;
      }
      if (!pos || !pos->count) continue;
      auto mesh = std::make_shared<MeshAsset>();
      MeshData& d = mesh->data;
      d.v.resize(pos->count);
      bool skinned = jo && we && n->skin;
      if (skinned) d.skin.resize(pos->count);
      for (size_t i = 0; i < pos->count; i++) {
        float f[4] = {0, 0, 0, 1};
        Vertex& v = d.v[i];
        cgltf_accessor_read_float(pos, i, f, 3);
        v.pos = {f[0], f[1], f[2]};
        if (nrm && cgltf_accessor_read_float(nrm, i, f, 3)) v.nrm = normalize(Vec3(f[0], f[1], f[2]));
        if (uv && cgltf_accessor_read_float(uv, i, f, 2)) v.uv = {f[0], f[1]};
        if (col) {
          f[3] = 1;
          cgltf_accessor_read_float(col, i, f, 4);
          v.color = 0;
          for (int c = 0; c < 4; c++) v.color |= uint32_t(saturate(f[c]) * 255 + 0.5f) << (c * 8);
        }
        if (skinned) {
          cgltf_uint j[4]{};
          cgltf_accessor_read_uint(jo, i, j, 4);
          cgltf_accessor_read_float(we, i, f, 4);
          float sum = std::max(1e-6f, f[0] + f[1] + f[2] + f[3]);
          int left = 255;
          for (int c = 3; c >= 0; c--) { d.skin[i].joints[c] = uint8_t(std::min(j[c], 255u)); int w = c ? int(f[c] / sum * 255 + 0.5f) : left; w = std::min(w, left); d.skin[i].weights[c] = uint8_t(w); left -= w; }
        }
      }
      if (p.indices) { d.i.resize(p.indices->count); for (size_t i = 0; i < d.i.size(); i++) d.i[i] = uint32_t(cgltf_accessor_read_index(p.indices, i)); }
      else { d.i.resize(pos->count); for (size_t i = 0; i < d.i.size(); i++) d.i[i] = uint32_t(i); }
      d.i.resize(d.i.size() / 3 * 3);
      if (!nrm) d.computeNormals();
      d.computeBox();
      triangles += d.i.size() / 3;
      o.prims.push_back({mesh, p.material ? int(p.material - g->materials) : -1, skinned, col != nullptr});
      made[&p] = o.prims.back();
    }
    m->nodes.push_back(std::move(o));
  }
  if (!triangles) return fail("there is nothing to show in it");
  if (triangles > 1500000) return fail("it has too many triangles. Simplify it first");
  for (size_t i = 0; i < g->skins_count; i++) {
    ModelAsset::Skin s;
    for (size_t j = 0; j < g->skins[i].joints_count && j < 256; j++) {
      s.joints.push_back(index[size_t(g->skins[i].joints[j] - g->nodes)]);
      Mat4 b;
      if (g->skins[i].inverse_bind_matrices) cgltf_accessor_read_float(g->skins[i].inverse_bind_matrices, j, b.m, 16);
      s.bind.push_back(b);
    }
    m->skins.push_back(std::move(s));
  }
  for (size_t i = 0; i < g->animations_count; i++) {
    ModelAsset::Anim a;
    a.name = g->animations[i].name ? g->animations[i].name : "animation" + std::to_string(i + 1);
    for (size_t c = 0; c < g->animations[i].channels_count; c++) {
      auto& ch = g->animations[i].channels[c];
      if (!ch.target_node || ch.target_path > cgltf_animation_path_type_scale || ch.target_path == cgltf_animation_path_type_invalid) continue;
      ModelAsset::Channel o;
      o.node = index[size_t(ch.target_node - g->nodes)];
      o.path = ch.target_path == cgltf_animation_path_type_translation ? 0 : ch.target_path == cgltf_animation_path_type_rotation ? 1 : 2;
      o.step = ch.sampler->interpolation == cgltf_interpolation_type_step;
      bool cubic = ch.sampler->interpolation == cgltf_interpolation_type_cubic_spline;
      size_t n = ch.sampler->input->count;
      for (size_t k = 0; k < n; k++) {
        float t = 0, f[4] = {0, 0, 0, 1};
        cgltf_accessor_read_float(ch.sampler->input, k, &t, 1);
        cgltf_accessor_read_float(ch.sampler->output, cubic ? k * 3 + 1 : k, f, 4);
        o.times.push_back(t);
        o.values.push_back({f[0], f[1], f[2], f[3]});
        a.length = std::max(a.length, t);
      }
      if (n) a.channels.push_back(std::move(o));
    }
    if (!a.channels.empty()) m->anims.push_back(std::move(a));
  }
  cgltf_free(g);
  g = nullptr;
  // fit into a unit box and merge the rest pose for picking
  std::vector<Mat4> world;
  m->pose(-1, 0, world);
  for (size_t n = 0; n < m->nodes.size(); n++)
    for (auto& p : m->nodes[n].prims) {
      MeshData src;
      src.v = p.mesh->data.v;
      src.i = p.mesh->data.i;
      if (p.skinned) {
        auto& sk = m->skins[size_t(m->nodes[n].skin)];
        std::vector<Mat4> j(sk.joints.size());
        for (size_t k = 0; k < j.size(); k++) j[k] = world[size_t(sk.joints[k])] * sk.bind[k];
        for (size_t k = 0; k < src.v.size(); k++) {
          Vec3 q;
          for (int c = 0; c < 4; c++) if (auto w = p.mesh->data.skin[k].weights[c]; w && p.mesh->data.skin[k].joints[c] < j.size()) q += j[p.mesh->data.skin[k].joints[c]].point(src.v[k].pos) * (w / 255.f);
          src.v[k].pos = q;
        }
        m->merged.append(src, Mat4());
      } else m->merged.append(src, world[n]);
    }
  m->merged.computeBox();
  Vec3 e = m->merged.box.hi - m->merged.box.lo;
  float s = 1 / std::max(maxComp(e), 1e-6f);
  m->fit = Mat4::scale(Vec3(s)) * Mat4::translate(-m->merged.box.center());
  m->size = e * s;
  for (auto& v : m->merged.v) v.pos = m->fit.point(v.pos);
  m->merged.computeBox();
  // wheels of cars
  std::vector<std::pair<Vec3, int>> found;
  for (size_t n = 0; n < m->nodes.size(); n++) {
    std::string name = m->nodes[n].name;
    for (auto& c : name) c = char(tolower((unsigned char)c));
    if (name.rfind("wheel", 0) != 0 || m->nodes[n].prims.empty()) continue;
    Mat4 at = m->fit * world[n];
    found.push_back({at.col(3), int(n)});
    AABB b;
    for (auto& p : m->nodes[n].prims) b.add(p.mesh->data.box.transformed(at));
    m->wheels.radius = std::max(m->wheels.radius, b.extent().y);
  }
  for (auto& [p, n] : found) { int k = (p.z > 0 ? 2 : 0) + (p.x > 0 ? 1 : 0); m->wheels.node[k] = n; m->wheels.at[k] = p; }
  return m;
}

int ModelAsset::findAnim(const std::string& name) const {
  auto low = [](std::string s) { for (auto& c : s) c = char(tolower((unsigned char)c)); return s; };
  std::string n = low(name);
  for (size_t i = 0; i < anims.size(); i++) if (low(anims[i].name) == n) return int(i);
  for (size_t i = 0; i < anims.size(); i++) if (low(anims[i].name).find(n) != std::string::npos) return int(i);
  return -1;
}
std::vector<std::string> ModelAsset::bones() const {
  std::vector<std::string> r;
  std::vector<bool> used(nodes.size(), skins.empty());
  for (auto& s : skins) for (int j : s.joints) if (j >= 0 && size_t(j) < nodes.size()) used[size_t(j)] = true;
  for (size_t i = 0; i < nodes.size(); i++) if (used[i] && !nodes[i].name.empty() && std::find(r.begin(), r.end(), nodes[i].name) == r.end()) r.push_back(nodes[i].name);
  return r;
}
void ModelAsset::pose(int anim, float t, std::vector<Mat4>& out, const std::vector<Bend>* bend, std::vector<Mat4>* frames) const {
  std::vector<Vec3> T(nodes.size()), S(nodes.size());
  std::vector<Quat> R(nodes.size());
  for (size_t i = 0; i < nodes.size(); i++) { T[i] = nodes[i].t; R[i] = nodes[i].r; S[i] = nodes[i].s; }
  if (anim >= 0 && anim < int(anims.size()))
    for (auto& c : anims[size_t(anim)].channels) {
      size_t k = size_t(std::upper_bound(c.times.begin(), c.times.end(), t) - c.times.begin());
      Vec4 a = c.values[k ? k - 1 : 0], b = c.values[std::min(k, c.values.size() - 1)];
      float f = k && k < c.times.size() && !c.step ? (t - c.times[k - 1]) / std::max(1e-6f, c.times[k] - c.times[k - 1]) : 0;
      if (c.path == 1) R[size_t(c.node)] = slerp({a.x, a.y, a.z, a.w}, {b.x, b.y, b.z, b.w}, f);
      else (c.path ? S : T)[size_t(c.node)] = lerp(a.xyz(), b.xyz(), f);
    }
  std::vector<Quat> turn(bend ? nodes.size() : 0);
  if (bend) for (auto& b : *bend) if (b.node >= 0 && size_t(b.node) < nodes.size()) { T[size_t(b.node)] += R[size_t(b.node)] * b.p; turn[size_t(b.node)] = b.r; }
  out.resize(nodes.size());
  if (frames) frames->resize(nodes.size());
  for (size_t i = 0; i < nodes.size(); i++) {
    Mat4 up = nodes[i].parent >= 0 ? out[size_t(nodes[i].parent)] : Mat4();
    if (frames) (*frames)[i] = up * Mat4::trs(T[i], R[i], {1, 1, 1});
    out[i] = up * Mat4::trs(T[i], bend ? R[i] * turn[i] : R[i], S[i]);
  }
}

// ---------------------------------------------------------------- terrain
static constexpr float kSculptUnit = 0.002f;  // metres per step of the stored sculpt data
static float terrainShape(const TerrainDesc& d, float x, float z) {  // x, z in metres
  uint32_t s = uint32_t(d.seed);
  float u = x / 100 * d.detail, v = z / 100 * d.detail, r = length(Vec2{x, z}) / (d.size * 0.5f), h = 0;
  if (d.style == "flat") h = 0;
  else if (d.style == "mountains") {
    float wx = u + 0.35f * noise2(u * 1.3f, v * 1.3f, s + 7), wz = v + 0.35f * noise2(u * 1.3f + 9, v * 1.3f, s + 8);
    float m = ridge2(wx * 1.6f, wz * 1.6f, 6, s), mask = smoothstep(-0.25f, 0.45f, fbm2(u * 0.9f, v * 0.9f, 3, s + 3) + r * 0.35f);
    h = m * mask + 0.1f * fbm2(u * 3, v * 3, 4, s + 1);
  } else if (d.style == "island") {
    float n = fbm2(u * 1.7f, v * 1.7f, 5, s) * 0.5f;
    h = lerp(0.42f + n * 0.75f, -0.5f, smoothstep(0.35f, 0.92f, r + n * 0.28f));
    if (h > 0.45f) h += (h - 0.45f) * 1.5f * ridge2(u * 3, v * 3, 4, s + 5);
  } else if (d.style == "canyon") {
    float n = fbm2(u * 1.1f, v * 1.1f, 5, s), c = std::fabs(n);
    float walls = smoothstep(0.06f, 0.26f, c), step = std::floor(walls * 4) / 4;
    h = lerp(walls, step + smoothstep(0.6f, 1.f, walls * 4 - step * 4) * 0.25f, 0.75f) + 0.05f * fbm2(u * 5, v * 5, 3, s + 2);
  } else if (d.style == "dunes") {
    float w = noise2(u * 1.2f, v * 1.2f, s) * 1.5f, t = u * 3 + w, f = t - std::floor(t);
    h = 0.6f * (f < 0.7f ? smoothstep(0, 0.7f, f) : 1 - smoothstep(0.7f, 1, f)) + 0.3f * fbm2(u, v, 3, s + 4);
  } else h = 0.5f * fbm2(u * 1.4f, v * 1.4f, 5, s) + 0.25f * noise2(u * 0.6f, v * 0.6f, s + 1) + 0.12f;
  h *= d.height;
  if (d.flat > 0) h *= smoothstep(d.flat, d.flat * 1.8f + 6, length(Vec2{x, z}));
  return h;
}
std::shared_ptr<Terrain> Assets::terrain(const TerrainDesc& desc) {
  auto t = std::make_shared<Terrain>();
  t->desc = desc;
  int n = t->desc.res = clamp(desc.res, 17, 513);
  t->h.resize(size_t(n) * size_t(n));
  t->sculpt.assign(t->h.size(), 0);
  auto bytes = base64Decode(desc.sculpt);
  if (bytes.size() == t->sculpt.size() * 2) memcpy(t->sculpt.data(), bytes.data(), bytes.size());
  for (int z = 0; z < n; z++)
    for (int x = 0; x < n; x++) {
      float s = desc.size / float(n - 1);
      size_t k = size_t(z) * size_t(n) + size_t(x);
      t->h[k] = terrainShape(desc, float(x) * s - desc.size / 2, float(z) * s - desc.size / 2) + float(t->sculpt[k]) * kSculptUnit;
    }
  t->base = t->h;
  t->mesh = std::make_shared<MeshAsset>();
  t->rebuildMesh();
  return t;
}
void Terrain::follow(const std::vector<std::shared_ptr<Road>>& roads, Vec3 origin) {
  int n = desc.res;
  float s = desc.size / float(n - 1);
  if (roads.empty() && bend.empty()) return;
  struct Near { float d = 1e9f, core = 0, y = 0, sum = 0, w = 0, reach = 1; };
  std::vector<Near> f(h.size());
  for (auto& r : roads) {
    const size_t count = r->at.size();
    std::vector<float> under(count, 0);  // 1 = deep inside a tunnel: the hill closes around it
    for (size_t i = 0; i < count; i++) {
      if (!(r->at[i].flags & Road::Tunnel)) continue;
      int in = 0;
      for (int side : {-1, 1}) { int k = 1; while (k < 9 && r->at[(i + count * 4 + size_t(side * k + int(count))) % count].flags & Road::Tunnel) k++; in = side < 0 ? k : std::min(in, k); }
      under[i] = smoothstep(1, 8, float(in));
    }
    for (size_t i = 0; i < count; i++) {
      const Road::At& a = r->at[i];
      float core = a.half + Road::kEdge + 1.2f, reach = core + r->cfg.blend;
      if (under[i] > 0) reach = std::max(reach, core + 26);
      if (a.flags & Road::Bridge) reach = core + 2;
      Vec3 c = a.p - origin;
      int x0 = std::max(0, int((c.x - reach + desc.size / 2) / s)), x1 = std::min(n - 1, int((c.x + reach + desc.size / 2) / s) + 1);
      int z0 = std::max(0, int((c.z - reach + desc.size / 2) / s)), z1 = std::min(n - 1, int((c.z + reach + desc.size / 2) / s) + 1);
      for (int z = z0; z <= z1; z++)
        for (int x = x0; x <= x1; x++) {
          Vec3 d{float(x) * s - desc.size / 2 - c.x, 0, float(z) * s - desc.size / 2 - c.z};
          float along = d.x * a.dir.x + d.z * a.dir.z, side = d.x * a.right.x + d.z * a.right.z, l = std::sqrt(d.x * d.x + d.z * d.z);
          if (l > reach || std::fabs(along) > r->step * 6) continue;
          Near& k = f[size_t(z) * size_t(n) + size_t(x)];
          size_t at = size_t(z) * size_t(n) + size_t(x);
          float y = c.y + a.dir.y * along + a.right.y * clamp(side, -core, core) - 0.42f;
          if (a.flags & Road::Bridge) y = std::min(base[at], y - 3.5f);  // the land stays below bridges
          if (under[i] > 0) y += 8.5f * under[i] * smoothstep(core - 0.5f, core + 3.5f, std::fabs(side));
          float w = 1 / std::pow(l + 0.5f, 5.f);
          k.sum += w * y;
          k.w += w;
          if (l < k.d) { k.d = l; k.y = y; k.core = core; k.reach = reach; }
        }
    }
  }
  bend.assign(h.size(), {});
  path.assign(h.size(), 0);
  for (size_t i = 0; i < h.size(); i++) {
    Near& k = f[i];
    if (k.w > 0) {
      float t = smoothstep(k.reach, k.core + 0.5f, k.d), in = smoothstep(k.core + 5, k.core, k.d);
      bend[i] = {t, lerp(k.sum / k.w, k.y, in)};
      path[i] = uint8_t(smoothstep(k.core + 3.2f, k.core - 0.5f, k.d) * 255);
    }
    h[i] = lerp(base[i], bend[i].y, bend[i].x);
  }
  if (roads.empty()) bend.clear();
  rebuildMesh();
}
float Terrain::height(float x, float z) const { return heightIn(h, x, z); }
float Terrain::heightIn(const std::vector<float>& f, float x, float z) const {
  float s = float(desc.res - 1) / desc.size, u = clamp((x + desc.size / 2) * s, 0.f, float(desc.res - 1)), v = clamp((z + desc.size / 2) * s, 0.f, float(desc.res - 1));
  int i = std::min(int(u), desc.res - 2), j = std::min(int(v), desc.res - 2);
  size_t w = size_t(desc.res), k = size_t(j) * w + size_t(i);
  float fx = u - float(i), fz = v - float(j), a = f[k], b = f[k + 1], c = f[k + w], d = f[k + w + 1];
  return fx + fz < 1 ? a + (b - a) * fx + (c - a) * fz : d + (c - d) * (1 - fx) + (b - d) * (1 - fz);  // same diagonal as the mesh
}
Vec3 Terrain::normal(float x, float z) const {
  float e = desc.size / float(desc.res - 1);
  return normalize(Vec3(height(x - e, z) - height(x + e, z), 2 * e, height(x, z - e) - height(x, z + e)));
}
void Terrain::rebuildMesh() {
  int n = desc.res;
  float s = desc.size / float(n - 1);
  MeshData& m = mesh->data;
  m.v.resize(h.size());
  for (int z = 0; z < n; z++)
    for (int x = 0; x < n; x++) {
      Vertex& v = m.v[size_t(z) * size_t(n) + size_t(x)];
      v.pos = {float(x) * s - desc.size / 2, at(x, z), float(z) * s - desc.size / 2};
      v.nrm = normalize(Vec3(at(x - 1, z) - at(x + 1, z), 2 * s, at(x, z - 1) - at(x, z + 1)));
      v.uv = {float(x) / float(n - 1), float(z) / float(n - 1)};
      v.color = 0xff000000u | (path.empty() ? 0u : path[size_t(z) * size_t(n) + size_t(x)]);
    }
  if (m.i.empty())
    for (int z = 0; z + 1 < n; z++)
      for (int x = 0; x + 1 < n; x++) {
        uint32_t a = uint32_t(z * n + x), b = a + 1, c = a + uint32_t(n), d = c + 1;
        m.i.insert(m.i.end(), {a, c, b, b, c, d});
      }
  m.computeBox();
  version++;
}
MeshData Terrain::chunk(int x0, int z0, int x1, int z1) const {
  MeshData m;
  m.simplify = false;
  const int n = desc.res, w = x1 - x0, d = z1 - z0;
  auto src = [&](int x, int z) -> const Vertex& { return mesh->data.v[size_t(z0 + z) * size_t(n) + size_t(x0 + x)]; };
  for (int z = 0; z <= d; z++) for (int x = 0; x <= w; x++) m.v.push_back(src(x, z));
  auto id = [&](int x, int z) { return uint32_t(z * (w + 1) + x); };
  const float drop = desc.size / float(n - 1) * 1.5f + 0.4f;
  std::vector<uint32_t> below(m.v.size(), 0);
  for (int z = 0; z <= d; z++) for (int x = 0; x <= w; x++) if (!x || !z || x == w || z == d) { Vertex v = src(x, z); v.pos.y -= drop; below[id(x, z)] = uint32_t(m.v.size()); m.v.push_back(v); }
  auto grid = [&](int step, std::vector<uint32_t>& out) {
    auto sx = [&](int k) { return std::min(k, w); };
    auto sz = [&](int k) { return std::min(k, d); };
    for (int z = 0; z < d; z += step)
      for (int x = 0; x < w; x += step) {
        uint32_t a = id(x, z), b = id(sx(x + step), z), c = id(x, sz(z + step)), e = id(sx(x + step), sz(z + step));
        out.insert(out.end(), {a, c, b, b, c, e});
      }
    auto wall = [&](uint32_t a, uint32_t b) { out.insert(out.end(), {b, a, below[a], b, below[a], below[b]}); };
    for (int x = 0; x < w; x += step) { wall(id(sx(x + step), 0), id(x, 0)); wall(id(x, d), id(sx(x + step), d)); }
    for (int z = 0; z < d; z += step) { wall(id(0, z), id(0, sz(z + step))); wall(id(w, sz(z + step)), id(w, z)); }
  };
  grid(1, m.i);
  for (int step : {2, 4, 8}) {
    if (step * 2 > w || step * 2 > d) break;
    MeshData::Lod l;
    grid(step, l.i);
    // how far the simpler ground is from the real one
    for (int z = 0; z <= d; z++)
      for (int x = 0; x <= w; x++) {
        int ax = std::min(x / step * step, w - 1), az = std::min(z / step * step, d - 1), bx = std::min(ax + step, w), bz = std::min(az + step, d);
        float fx = float(x - ax) / float(bx - ax), fz = float(z - az) / float(bz - az);
        float a = src(ax, az).pos.y, b = src(bx, az).pos.y, c = src(ax, bz).pos.y, e = src(bx, bz).pos.y;
        float y = fx + fz <= 1 ? a + (b - a) * fx + (c - a) * fz : e + (c - e) * (1 - fx) + (b - e) * (1 - fz);
        l.error = std::max(l.error, std::fabs(y - src(x, z).pos.y));
      }
    m.lods.push_back(std::move(l));
  }
  m.computeBox();
  return m;
}
std::string Terrain::encodeSculpt() const {
  for (auto v : sculpt) if (v) return base64Encode(reinterpret_cast<const uint8_t*>(sculpt.data()), sculpt.size() * 2);
  return "";
}
void Terrain::brush(float x, float z, float radius, float strength, int mode, float target) {
  int n = desc.res;
  float s = desc.size / float(n - 1);
  std::vector<float> src = mode == 2 ? h : std::vector<float>();
  int x0 = int((x - radius + desc.size / 2) / s), x1 = int((x + radius + desc.size / 2) / s) + 1, z0 = int((z - radius + desc.size / 2) / s), z1 = int((z + radius + desc.size / 2) / s) + 1;
  for (int j = std::max(0, z0); j <= std::min(n - 1, z1); j++)
    for (int i = std::max(0, x0); i <= std::min(n - 1, x1); i++) {
      float dx = float(i) * s - desc.size / 2 - x, dz = float(j) * s - desc.size / 2 - z, r = std::sqrt(dx * dx + dz * dz) / radius;
      if (r >= 1) continue;
      float w = (1 - r * r) * (1 - r * r) * strength;
      size_t k = size_t(j) * size_t(n) + size_t(i);
      float d = w;
      if (mode == 1) d = -w;
      if (mode == 2) {
        auto g = [&](int a, int b) { return src[size_t(clamp(b, 0, n - 1)) * size_t(n) + size_t(clamp(a, 0, n - 1))]; };
        d = ((g(i - 1, j) + g(i + 1, j) + g(i, j - 1) + g(i, j + 1)) / 4 - h[k]) * saturate(w * 3);
      }
      if (mode == 3) d = (target - h[k]) * saturate(w * 2);
      int16_t before = sculpt[k];
      sculpt[k] = int16_t(std::lround(clamp(float(before) + d / kSculptUnit, -32000.f, 32000.f)));
      base[k] += float(sculpt[k] - before) * kSculptUnit;
      h[k] = bend.empty() ? base[k] : lerp(base[k], bend[k].y, bend[k].x);
    }
  rebuildMesh();
}
}  // namespace zino
