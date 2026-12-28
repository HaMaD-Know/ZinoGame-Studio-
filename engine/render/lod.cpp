// Simpler versions of detailed meshes, made once when a mesh is uploaded.
#include "meshoptimizer.h"
#include "render/meshes.h"

namespace zino {
void MeshData::buildLods() {
  if (!lods.empty() || !simplify || i.size() < 1200 * 3) return;
  const float weight[3] = {0.25f, 0.25f, 0.25f}, scale = meshopt_simplifyScale(&v[0].pos.x, v.size(), sizeof(Vertex));
  const std::vector<uint32_t>* from = &i;
  float error = 0;
  lods.reserve(5);
  for (int k = 0; k < 5 && from->size() > 400 * 3; k++) {
    size_t want = size_t(double(from->size()) * 0.42) / 3 * 3;
    Lod l;
    l.i.resize(from->size());
    float e = 0;
    size_t n = meshopt_simplifyWithAttributes(l.i.data(), from->data(), from->size(), &v[0].pos.x, v.size(), sizeof(Vertex), &v[0].nrm.x, sizeof(Vertex), weight, 3, nullptr, want, 1.f, meshopt_SimplifyPrune, &e);
    if (n > want * 3 / 2) {  // many loose pieces: rebuild it roughly
      float e2 = 0;
      std::vector<uint32_t> rough(from->size());
      size_t n2 = meshopt_simplifySloppy(rough.data(), from->data(), from->size(), &v[0].pos.x, v.size(), sizeof(Vertex), want, 1.f, &e2);
      if (n2 > 0 && n2 < n) { l.i.swap(rough); n = n2; e = std::max(e, e2); }
    }
    if (n < 12 || n > from->size() * 4 / 5) break;
    l.i.resize(n);
    meshopt_optimizeVertexCache(l.i.data(), l.i.data(), n, v.size());
    error += e * scale;
    l.error = error;
    lods.push_back(std::move(l));
    from = &lods.back().i;
  }
}
}  // namespace zino
