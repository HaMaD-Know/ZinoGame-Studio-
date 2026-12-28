#include "render/renderer.h"
#include <array>
#include <cstring>
#include <map>
#include "core/log.h"
#include "render/rays.h"

namespace zino {
using namespace gfx;

const std::vector<std::string> kPatternNames = {"none", "grid", "bricks", "planks", "wood", "marble", "cobblestone", "rock", "grass", "dirt", "sand", "snow",
                                                "concrete", "metal", "rust", "tiles", "fabric", "scifi", "leather", "ice", "bark", "roof"};

Quality Quality::preset(int l) {
  Quality q;
  q.level = l;
  if (l <= 0) { q.rays = 0; q.scale = 0.7f; q.shadowSize = 1024; q.cascades = 3; q.shadowTaps = 5; q.gtaoSlices = 1; q.gtaoSteps = 4; q.bakeSize = 256; q.cloudSize = 384; q.localLayers = 2; q.localSize = 256; q.soft = q.contact = q.ssr = q.volumetric = q.localFog = q.waterSSR = false; }
  else if (l == 1) { q.rays = 0; q.scale = 0.85f; q.shadowSize = 1536; q.cascades = 3; q.shadowTaps = 6; q.gtaoSlices = 1; q.gtaoSteps = 5; q.fogSteps = 12; q.ssrSteps = 22; q.bakeSize = 512; q.cloudSize = 640; q.localLayers = 6; q.soft = q.localFog = false; }
  else if (l >= 3) { q.rays = 2; q.shadowSize = 3072; q.shadowTaps = 18; q.gtaoSlices = 3; q.gtaoSteps = 7; q.fogSteps = 36; q.ssrSteps = 60; q.cloudSize = 1536; q.localSize = 1024; }
  return q;
}

struct alignas(16) FrameUBO {
  Mat4 view, proj, viewProj, invViewProj, viewProjNJ, prevViewProj, cascade[4], local[8];
  Vec4 cam, sunDir, sunColor, split, texel, screen, jitter, fog, fogColor, z, misc, wind, skyA, skyB, ground, water, underwater;
};
static constexpr int kStride = 12, kInstW = 1536, kInstH = 256, kMaxInst = kInstW / kStride * kInstH, kMaxLights = 250, kMaxJoints = 1024 / 4 * 64;

struct Batch { uint32_t variant; int mesh, tex, base, count; bool twoSided; int lod = 0; };
enum : uint32_t { V_SKIN = 1, V_TEX = 2, V_TERRAIN = 4, V_ROAD = 8, V_CUSTOM = 256 };
enum class Pass { GBuffer, Forward, Shadow, Mask };

struct Renderer::Impl {
  Quality q;
  int outW = 1, outH = 1, w = 0, h = 0;
  bool sizeDirty = true, shadersDirty = true, ready = false, bakeDirty = true;
  uint32_t frame = 0;
  FrameStats st;
  Font font;

  // geometry
  struct Lod { int first, count; float error; };
  struct MeshSlot { MeshData cpu; MeshBuffer gpu; std::vector<Lod> lods; bool used = false; };
  std::vector<MeshSlot> meshes;
  std::map<std::string, int> named;
  MeshBuffer waterGrid;
  struct TexSet { const Texture* t[4]; };
  std::vector<TexSet> texSets;
  std::vector<std::string> customs;

  // shaders
  std::map<uint64_t, Shader> meshPrograms;
  Shader sDeferred, sSky, sAO, sAOBlur, sSSR, sSSRBlur, sCloud, sCloudNoise, sEnvSky, sIrr, sPrefilter, sTrans, sMulti, sSkyView, sFogMarch, sFog, sTAA, sDown, sUp, sLum, sExpo, sDof, sMB, sCopy, sFinal, sGrid, sLines, sUI, sGrass, sWater, sParticle, sBake, sMarks;
  Shader sTrace, sGather, sSmooth, sRayLight, sRayWater, sPath, sAverage;  // built when first needed

  // frame resources
  Texture g0, g1, g2, g3, depth, depth2, hdr, scene, ao, aoTmp, ssr, ssrTmp, fog, hist[2], post[2], mask, bloom[7], lum, expo[2];
  Target tG, tMarks, tHdrDepth, tHdr, tScene, tDepth2, tAo, tAoTmp, tSsr, tSsrTmp, tFog, tHist[2], tPost[2], tMask, tBloom[7], tLum, tExpo[2];
  int bloomN = 0;
  // sizes that don't change
  Texture inst[3], lights, clusters, joints, shadow, local, trans, multi, skyView, cloudTex[3], noise3, envRaw, env, irr, matA, matB, black;
  Target tShadow[4], tLocal[8], tTrans, tMulti, tSkyView, tCloud[3];
  GLuint ubo = 0, dynVao[4] = {}, dynVbo[4] = {};
  size_t markCount = 0;
  int instRing = 0, histIdx = 0, expoIdx = 0, instCursor = 0;
  std::vector<Vec4> instData;

  // sky state
  uint64_t skyKey = 0, envKey = 0, envBuild = 0;
  int envStep = -1, cloudRow = 0, cloudOld = 0, cloudNew = 1, cloudWork = 2;
  float cloudBlend = 1, cloudTime = 0;
  bool envReady = false, cloudReady = false, lutReady = false;

  Mat4 prevVP;
  bool haveHistory = false;
  FrameUBO u;

  // ray tracing
  RayScene rays;
  Texture rayTex[5][3], photo[2];  // traced and smoothed (2 + 2 swapped), history (2 swapped): light, mirror, meta
  Target tRay[5], tPhoto[2];
  int rayIdx = 0, photoIdx = 0, photoCount = 0, photoRow = 0;  // rows below photoRow already have sample number photoCount
  float photoPart = 0.1f;  // how much of the picture one frame traces
  bool rayHistory = false, rayReady = false, photoOn = false, rayUsed = false;
  uint64_t photoKey = 0;
  void buildRayShaders();
  void initRaySize();
  void traceRays();
  void tracePhoto(int from, int to);

  float cascadeRadius[4] = {};
  std::vector<Batch> main, forward, casters, maskBatches;

  // ------------------------------------------------------------ setup
  std::string litDefs() const {
    std::string s = "SHADOW_TAPS=" + std::to_string(q.shadowTaps);
    if (q.soft) s += " SOFT_SHADOWS";
    return s;
  }
  void buildShaders() {
    for (Shader* s : {&sDeferred, &sSky, &sAO, &sAOBlur, &sSSR, &sSSRBlur, &sCloud, &sCloudNoise, &sEnvSky, &sIrr, &sPrefilter, &sTrace, &sGather, &sSmooth, &sRayLight, &sRayWater, &sPath, &sAverage, &sTrans, &sMulti, &sSkyView, &sFogMarch, &sFog, &sTAA, &sDown, &sUp, &sLum, &sExpo, &sDof, &sMB, &sCopy, &sFinal, &sGrid, &sLines, &sUI, &sGrass, &sWater, &sParticle, &sBake, &sMarks}) destroy(*s);
    for (auto& p : meshPrograms) destroy(p.second);
    meshPrograms.clear();
    std::string lit = litDefs();
    sDeferred = loadShader("deferred.glsl", lit + (q.contact ? " CONTACT" : "") + (q.ssr ? " SSR" : ""));
    sSky = loadShader("skybg.glsl", "PASS=0 FARZ");
    sEnvSky = loadShader("skybg.glsl", "PASS=1");
    sIrr = loadShader("skybg.glsl", "PASS=2");
    sPrefilter = loadShader("skybg.glsl", "PASS=3");
    sAO = loadShader("gtao.glsl", "SLICES=" + std::to_string(q.gtaoSlices) + " STEPS=" + std::to_string(q.gtaoSteps));
    sAOBlur = loadShader("gtao.glsl", "BLUR");
    if (q.ssr) { sSSR = loadShader("ssr.glsl", "SSR_STEPS=" + std::to_string(q.ssrSteps)); sSSRBlur = loadShader("ssr.glsl", "BLUR"); }
    sCloud = loadShader("clouds.glsl");
    sTrans = loadShader("atmosphere.glsl", "PASS=0");
    sMulti = loadShader("atmosphere.glsl", "PASS=1");
    sSkyView = loadShader("atmosphere.glsl", "PASS=2");
    if (q.volumetric) sFogMarch = loadShader("volumetric.glsl", "SHADOW_TAPS=1 MARCH FOG_STEPS=" + std::to_string(q.fogSteps) + (q.localFog ? " LOCAL_FOG" : ""));
    sFog = loadShader("volumetric.glsl", "SHADOW_TAPS=1");
    sTAA = loadShader("taa.glsl");
    sDown = loadShader("post.glsl", "PASS=0");
    sUp = loadShader("post.glsl", "PASS=1");
    sLum = loadShader("post.glsl", "PASS=2");
    sExpo = loadShader("post.glsl", "PASS=3");
    sDof = loadShader("post.glsl", "PASS=4");
    sMB = loadShader("post.glsl", "PASS=5");
    sCopy = loadShader("post.glsl", "PASS=6");
    sFinal = loadShader("final.glsl");
    sGrid = loadShader("overlay.glsl", "GRID");
    sLines = loadShader("overlay.glsl", "LINES");
    sMarks = loadShader("overlay.glsl", "MARKS");
    sUI = loadShader("overlay.glsl", "UI");
    sGrass = loadShader("grass.glsl");
    sWater = loadShader("water.glsl", lit + (q.waterSSR ? " WATER_SSR" : ""));
    sParticle = loadShader("particle.glsl", "SHADOW_TAPS=3");
    shadersDirty = rayReady = false;
  }
  Shader& program(uint32_t variant, Pass p) {
    uint64_t key = uint64_t(variant) << 4 | uint64_t(p);
    auto it = meshPrograms.find(key);
    if (it != meshPrograms.end()) return it->second;
    std::string d = litDefs(), inject;
    if (variant & V_SKIN) d += " SKINNED";
    if (variant & V_TEX) d += " TEXTURED";
    if (variant & V_TERRAIN) d += " TERRAIN";
    if (variant & V_ROAD) d += " ROAD";
    if (p == Pass::Forward) d += " FORWARD";
    if (p == Pass::Shadow) d += " SHADOW";
    if (p == Pass::Mask) d += " MASK";
    if (variant >= V_CUSTOM && (p == Pass::GBuffer || p == Pass::Forward)) { d += " CUSTOM"; inject = customs[variant / V_CUSTOM - 1]; }
    Shader s = loadShader("mesh.glsl", d, inject);
    if (!s && !inject.empty()) s = loadShader("mesh.glsl", d, "void surface(SurfaceIn i, inout Surface s) { s.color = vec3(0.0); s.emissive = vec3(1.0, 0.0, 0.8); }");
    return meshPrograms[key] = std::move(s);
  }

  void initFixed() {
    glGenBuffers(1, &ubo);
    glBindBuffer(GL_UNIFORM_BUFFER, ubo);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(FrameUBO), nullptr, GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, ubo);
    for (auto& t : inst) t = texture2D(kInstW, kInstH, Fmt::RGBA32F, Nearest);
    lights = texture2D(4, kMaxLights + 6, Fmt::RGBA32F, Nearest);
    clusters = texture2D(16 * 8, 9 * 24, Fmt::RGBA8UI, Nearest);
    joints = texture2D(1024, 64, Fmt::RGBA32F, Nearest);
    uint32_t z = 0xff000000u;
    black = texture2D(1, 1, Fmt::RGBA8, 0, &z);
    trans = texture2D(256, 64, Fmt::RGBA16F);
    multi = texture2D(32, 32, Fmt::RGBA16F);
    skyView = texture2D(256, 160, Fmt::RGBA16F);
    tTrans = target({{&trans}});
    tMulti = target({{&multi}});
    tSkyView = target({{&skyView}});
    envRaw = textureCube(128, Fmt::RGBA16F, Mips);
    env = textureCube(128, Fmt::RGBA16F, Mips);
    irr = textureCube(16, Fmt::RGBA16F);
    for (int i = 0; i < 2; i++) { expo[i] = texture2D(1, 1, Fmt::RGBA16F, Nearest); tExpo[i] = target({{&expo[i]}}); tExpo[i].bind(); glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT); }
    lum = texture2D(64, 64, Fmt::R16F, Mips);
    tLum = target({{&lum}});
    glGenVertexArrays(4, dynVao);
    glGenBuffers(4, dynVbo);
    for (int k = 0; k < 4; k++) {  // particles (instanced), lines, ui, tyre marks
      glBindVertexArray(dynVao[k]);
      glBindBuffer(GL_ARRAY_BUFFER, dynVbo[k]);
      int n = k & 1 ? 2 : 4;
      for (int i = 0; i < n; i++) { glEnableVertexAttribArray(6 + i); glVertexAttribPointer(6 + i, 4, GL_FLOAT, GL_FALSE, n * 16, (void*)size_t(i * 16)); if (k == 0) glVertexAttribDivisor(6 + i, 1); }
    }
    glBindVertexArray(0);
    MeshData wg = shapes::polarGrid(1500, 150, 160);
    waterGrid = meshBuffer(wg.v, wg.i);
    size_t n = 0;
    const unsigned char* ttf = zinoEmbedded("Rubik.ttf", &n);
    font.init(ttf, n);
    // tiling 3D noise for clouds and fog
    noise3 = texture3D(64, 64, 64, Fmt::RGBA8, Repeat);
    sCloudNoise = loadShader("clouds.glsl", "NOISE");
    sCloudNoise.use();
    depthState(false, false);
    blendState(Blend::Off);
    cullState(0);
    for (int s = 0; s < 64; s++) {
      Target t = target({{&noise3, 0, s}});
      t.bind();
      sCloudNoise.set("uSlice", (s + 0.5f) / 64);
      fullscreen();
      destroy(t);
    }
    ready = true;
  }
  void initQuality() {
    destroy(shadow);
    destroy(local);
    for (auto& t : tShadow) destroy(t);
    for (auto& t : tLocal) destroy(t);
    shadow = textureArray(q.shadowSize, q.shadowSize, q.cascades, Fmt::Depth, Compare);
    for (int i = 0; i < q.cascades; i++) tShadow[i] = target({}, {&shadow, 0, i});
    local = textureArray(q.localSize, q.localSize, std::max(1, q.localLayers), Fmt::Depth, Compare);
    for (int i = 0; i < q.localLayers; i++) tLocal[i] = target({}, {&local, 0, i});
    for (int i = 0; i < 3; i++) { destroy(cloudTex[i]); destroy(tCloud[i]); cloudTex[i] = texture2D(q.cloudSize, q.cloudSize, Fmt::RGBA16F); tCloud[i] = target({{&cloudTex[i]}}); }
    cloudReady = envReady = false;
    if (matA.w != q.bakeSize) bakeMaterials();
  }
  void bakeMaterials() {
    destroy(matA);
    destroy(matB);
    int n = int(kPatternNames.size());
    matA = textureArray(q.bakeSize, q.bakeSize, n, Fmt::RGBA8, Repeat | Mips | Aniso);
    matB = textureArray(q.bakeSize, q.bakeSize, n, Fmt::RGBA8, Repeat | Mips | Aniso);
    if (!sBake) sBake = loadShader("bake.glsl");
    sBake.use();
    sBake.set("uTexel", 1.f / q.bakeSize);
    depthState(false, false);
    blendState(Blend::Off);
    cullState(0);
    for (int i = 0; i < n; i++) {
      Target t = target({{&matA, 0, i}, {&matB, 0, i}});
      t.bind();
      sBake.set("uId", i);
      fullscreen();
      destroy(t);
    }
    generateMips(matA);
    generateMips(matB);
    destroy(sBake);
  }
  void initSize() {
    for (auto& set : rayTex) for (auto& t : set) destroy(t);
    for (auto& t : tRay) destroy(t);
    for (auto& t : photo) destroy(t);
    for (auto& t : tPhoto) destroy(t);
    rayHistory = false;
    photoCount = photoRow = 0;
    w = std::max(16, int(outW * q.scale));
    h = std::max(16, int(outH * q.scale));
    for (Texture* t : {&g0, &g1, &g2, &g3, &depth, &depth2, &hdr, &scene, &ao, &aoTmp, &ssr, &ssrTmp, &fog, &hist[0], &hist[1], &post[0], &post[1], &mask}) destroy(*t);
    for (Target* t : {&tG, &tMarks, &tHdrDepth, &tHdr, &tScene, &tDepth2, &tAo, &tAoTmp, &tSsr, &tSsrTmp, &tFog, &tHist[0], &tHist[1], &tPost[0], &tPost[1], &tMask}) destroy(*t);
    for (int i = 0; i < 7; i++) { destroy(bloom[i]); destroy(tBloom[i]); }
    int hw = (w + 1) / 2, hh = (h + 1) / 2;
    g0 = texture2D(w, h, Fmt::RGBA8, Nearest);
    g1 = texture2D(w, h, Fmt::RGB10A2, Nearest);
    g2 = texture2D(w, h, Fmt::RG11B10F, Nearest);
    g3 = texture2D(w, h, Fmt::RG16F, Nearest);
    depth = texture2D(w, h, Fmt::Depth);
    depth2 = texture2D(w, h, Fmt::Depth);
    hdr = texture2D(w, h, Fmt::RGBA16F);
    scene = texture2D(w, h, Fmt::RGBA16F);
    ao = texture2D(hw, hh, Fmt::RG16F, Nearest);
    aoTmp = texture2D(hw, hh, Fmt::RG16F, Nearest);
    ssr = texture2D(hw, hh, Fmt::RGBA16F);
    ssrTmp = texture2D(hw, hh, Fmt::RGBA16F);
    fog = texture2D(hw, hh, Fmt::RGBA16F);
    for (int i = 0; i < 2; i++) { hist[i] = texture2D(w, h, Fmt::RGBA16F); post[i] = texture2D(w, h, Fmt::RGBA16F); }
    mask = texture2D(w, h, Fmt::R8);
    tG = target({{&g0}, {&g1}, {&g2}, {&g3}}, {&depth});
    tMarks = target({{&g0}}, {&depth});
    tHdrDepth = target({{&hdr}}, {&depth});
    tHdr = target({{&hdr}});
    tScene = target({{&scene}});
    tDepth2 = target({}, {&depth2});
    tAo = target({{&ao}});
    tAoTmp = target({{&aoTmp}});
    tSsr = target({{&ssr}});
    tSsrTmp = target({{&ssrTmp}});
    tFog = target({{&fog}});
    for (int i = 0; i < 2; i++) { tHist[i] = target({{&hist[i]}}); tPost[i] = target({{&post[i]}}); }
    tMask = target({{&mask}});
    bloomN = 0;
    for (int i = 0, bw = w / 2, bh = h / 2; i < 7 && std::min(bw, bh) >= 4; i++, bw /= 2, bh /= 2) {
      bloom[i] = texture2D(bw, bh, Fmt::RG11B10F);
      tBloom[i] = target({{&bloom[i]}});
      bloomN++;
    }
    haveHistory = false;
    sizeDirty = false;
  }

  // ------------------------------------------------------------ sky
  static Vec3 transmittance(Vec3 d, float haze, float alt = 0.2f) {  // same model as sky.glsl, evaluated on the CPU
    const float RG = 6360, RT = 6460;
    Vec3 o{0, RG + alt, 0}, od;
    float b = dot(o, d), c = dot(o, o) - RG * RG, disc = b * b - c;
    if (disc > 0 && -b - std::sqrt(disc) > 0) return {0, 0, 0};
    float L = -b + std::sqrt(b * b - dot(o, o) + RT * RT), dt = L / 40;
    for (int i = 0; i < 40; i++) {
      float h = std::max(0.f, length(o + d * ((i + 0.5f) * dt)) - RG), r = std::exp(-h / 8), m = 3.996e-3f * 1.11f * haze * std::exp(-h / 1.2f), oz = std::max(0.f, 1 - std::fabs(h - 25) / 15);
      od += Vec3(5.802e-3f * r + m + 0.650e-3f * oz, 13.558e-3f * r + m + 1.881e-3f * oz, 33.1e-3f * r + m + 0.085e-3f * oz) * dt;
    }
    return {std::exp(-od.x), std::exp(-od.y), std::exp(-od.z)};
  }
  static uint64_t hashF(uint64_t h, float f, float step) { return (h ^ uint64_t(int64_t(std::lround(f / step)))) * 1099511628211ull; }

  void setupSky(const Environment& e) {
    float a = (e.time - 6) / 12 * PI, tl = radians(e.tilt), az = radians(e.azimuth);
    Vec3 s{std::cos(a), std::sin(a) * std::cos(tl), std::sin(a) * std::sin(tl)};
    s = normalize(Vec3(s.x * std::cos(az) + s.z * std::sin(az), s.y, -s.x * std::sin(az) + s.z * std::cos(az)));
    const float E0 = 20 * e.sun;
    float day = smoothstep(-0.05f, 0.03f, s.y);
    Vec3 sunCol = transmittance({s.x, std::max(s.y, 0.012f), s.z}, e.haze) * E0 * day;
    Vec3 moon = normalize(Vec3(-s.x, std::max(0.35f, -s.y), -s.z));
    Vec3 moonCol = Vec3(0.30f, 0.42f, 0.70f) * 0.55f * smoothstep(0.02f, -0.12f, s.y) * std::max(0.2f, e.sun);
    bool useSun = s.y > -0.045f;
    u.sunDir = Vec4(useSun ? normalize(Vec3(s.x, std::max(s.y, 0.02f), s.z)) : moon, e.softness);
    u.sunColor = Vec4(useSun ? sunCol : moonCol, E0);
    u.skyA = Vec4(s, smoothstep(-0.02f, -0.2f, s.y));
    u.skyB = {saturate(e.clouds), e.cloudDensity, cloudBlend, e.cloudShadows * saturate(e.clouds * 1.6f)};
    u.ground = Vec4(e.ground, e.ambient);
    float wd = radians(e.windDir);
    u.wind = {std::cos(wd), std::sin(wd), e.wind, 1.2f + e.wind};
    uint64_t k = 1469598103934665603ull;
    for (int i = 0; i < 3; i++) k = hashF(k, s[i], 0.0015f);
    k = hashF(k, e.haze, 0.01f);
    skyKey = k;
    k = hashF(hashF(hashF(k, e.clouds, 0.02f), e.cloudDensity, 0.02f), e.sun, 0.01f);
    for (int i = 0; i < 3; i++) k = hashF(k, e.ground[i], 0.01f);
    envKey = k;
  }
  uint64_t doneSky = 0, doneEnv = 0;
  float doneHaze = -1;

  void updateSky(const Environment& e, float dt) {
    depthState(false, false);
    blendState(Blend::Off);
    cullState(0);
    if (doneHaze != e.haze) {
      tTrans.bind();
      sTrans.use();
      sTrans.set("uHaze", e.haze);
      fullscreen();
      tMulti.bind();
      sMulti.use();
      sMulti.set("uHaze", e.haze);
      sMulti.tex("uTrans", 0, trans);
      fullscreen();
      doneHaze = e.haze;
      doneSky = 0;
    }
    if (doneSky != skyKey) {
      tSkyView.bind();
      sSkyView.use();
      sSkyView.set("uHaze", e.haze);
      sSkyView.set("uSun", u.skyA.xyz());
      sSkyView.tex("uTrans", 0, trans);
      sSkyView.tex("uMulti", 1, multi);
      fullscreen();
      doneSky = skyKey;
    }
    // clouds: a strip per frame into the work texture, then cross-fade to it
    if (e.clouds > 0.001f) {
      auto strip = [&](Target& t, int y0, int y1) {
        t.bind();
        glEnable(GL_SCISSOR_TEST);
        glScissor(0, y0, t.w, y1 - y0);
        sCloud.use();
        sCloud.set("uHaze", e.haze);
        sCloud.set("uSeedTime", cloudTime);
        Vec3 l = u.skyA.w > 0.5f ? u.sunColor.xyz() : transmittance(normalize(Vec3(u.sunDir.x, std::max(u.sunDir.y, 0.03f), u.sunDir.z)), e.haze, 2.f) * u.sunColor.w * smoothstep(-0.05f, 0.03f, u.skyA.y);
        sCloud.set("uLightCol", l);
        sCloud.tex("uNoise3", 0, noise3);
        sCloud.tex("uSkyView", 1, skyView);
        fullscreen();
        glDisable(GL_SCISSOR_TEST);
      };
      if (!cloudReady) {
        cloudTime = float(e.windDir) + 40;
        strip(tCloud[cloudOld], 0, q.cloudSize);
        strip(tCloud[cloudNew], 0, q.cloudSize);
        cloudBlend = 1;
        cloudRow = 0;
        cloudReady = true;
      } else {
        const int frames = 48, rows = (q.cloudSize + frames - 1) / frames;
        cloudBlend = std::min(1.f, cloudBlend + 1.f / frames);
        int y = cloudRow * rows;
        if (y < q.cloudSize) strip(tCloud[cloudWork], y, std::min(q.cloudSize, y + rows));
        if (++cloudRow >= frames) {
          int o = cloudOld;
          cloudOld = cloudNew; cloudNew = cloudWork; cloudWork = o;
          cloudRow = 0;
          cloudBlend = 0;
          cloudTime += dt * frames * (0.4f + e.wind * 3);
        }
      }
      u.skyB.z = cloudBlend;
      uploadUBO();
    }
    // environment light: spread over 13 frames, or all at once the first time
    if (envStep < 0 && (doneEnv != envKey || !envReady)) { envStep = 0; envBuild = envKey; }
    int todo = envReady ? 1 : 13;
    while (envStep >= 0 && todo-- > 0) { envPass(envStep, e); if (++envStep >= 13) { envStep = -1; doneEnv = envBuild; envReady = true; } }
  }
  void bindSky(Shader& s) {
    s.tex("uSkyView", 1, skyView);
    s.tex("uCloudA", 2, cloudTex[cloudOld]);
    s.tex("uCloudB", 3, cloudTex[cloudNew]);
  }
  void envPass(int step, const Environment& e) {
    depthState(false, false);
    blendState(Blend::Off);
    cullState(0);
    if (step == 0) {
      sEnvSky.use();
      sEnvSky.set("uHaze", e.haze);
      bindSky(sEnvSky);
      for (int f = 0; f < 6; f++) { Target t = target({{&envRaw, 0, f}}); t.bind(); sEnvSky.set("uFace", f); fullscreen(); destroy(t); }
      generateMips(envRaw);
    } else if (step == 1) {
      sIrr.use();
      sIrr.tex("uSrc", 0, envRaw);
      for (int f = 0; f < 6; f++) { Target t = target({{&irr, 0, f}}); t.bind(); sIrr.set("uFace", f); fullscreen(); destroy(t); }
    } else {  // 11 half-steps: mips 0..5 (three faces at a time), remaining tiny mips with the last one
      int k = step - 2, mip = k / 2, half = k % 2;
      sPrefilter.use();
      sPrefilter.tex("uSrc", 0, envRaw);
      auto run = [&](int m, int f) {
        float l = std::min(m, 5) / 5.5f;
        Target t = target({{&env, m, f}});
        t.bind();
        sPrefilter.set("uRough", l * l);
        sPrefilter.set("uFace", f);
        fullscreen();
        destroy(t);
      };
      if (mip == 5) { for (int m = 5; m < env.levels; m++) for (int f = 0; f < 6; f++) run(m, f); }
      else for (int f = half * 3; f < half * 3 + 3; f++) run(mip, f);
    }
  }

  // ------------------------------------------------------------ draw lists
  int pushInstance(const DrawItem& d) {
    if (instCursor >= kMaxInst) return -1;
    const Material& m = d.mat;
    int flags = int(m.shading) | (m.worldUV ? 4 : 0) | (m.leaf ? 8 : 0) | (m.vertexColor ? 16 : 0) | (m.cutout ? 32 : 0) | (m.glass ? 64 : 0) | (m.baked ? 128 : 0);
    Vec4 t[kStride];
    for (int r = 0; r < 3; r++) {
      t[r] = {d.model.at(r, 0), d.model.at(r, 1), d.model.at(r, 2), d.model.at(r, 3)};
      t[3 + r] = {d.prev.at(r, 0), d.prev.at(r, 1), d.prev.at(r, 2), d.prev.at(r, 3)};
    }
    t[6] = Vec4(m.color, m.opacity);
    t[7] = {m.metallic, m.roughness, m.glow, 0};
    t[8] = Vec4(m.emissive, 0);
    t[9] = d.terrain || d.road ? d.layers : Vec4(m.scale, m.bump, 0, float(m.pattern));
    t[10] = {float(flags), 0, m.sway, float(std::max(0, d.joints))};
    t[11] = m.user;
    instData.insert(instData.end(), t, t + kStride);
    return instCursor++;
  }
  static uint32_t variantOf(const DrawItem& d) {
    return (d.joints >= 0 ? +V_SKIN : 0u) | (d.mat.textures >= 0 ? +V_TEX : 0u) | (d.terrain ? +V_TERRAIN : 0u) | (d.road ? +V_ROAD : 0u) | (d.mat.shader >= 0 ? uint32_t(d.mat.shader + 1) * V_CUSTOM : 0);
  }
  /// The simplest version of a mesh that is at most `error` metres off.
  int lodFor(const DrawItem& d, float error) const {
    auto& ls = meshes[d.mesh].lods;
    if (ls.size() < 2) return 0;
    float s = std::max({length(d.model.col(0)), length(d.model.col(1)), length(d.model.col(2))});
    int k = 0;
    while (k + 1 < int(ls.size()) && ls[size_t(k) + 1].error * s <= error) k++;
    return k;
  }
  /// `error` < 0 takes the version chosen for the main view.
  template <class F> std::vector<Batch> collect(const std::vector<DrawItem>& draws, const std::vector<int>& order, F keep, bool depthOnly = false, float error = -1) {
    std::vector<Batch> out;
    for (int i : order) {
      const DrawItem& d = draws[i];
      if (!keep(d)) continue;
      uint32_t v = variantOf(d);
      int tex = d.mat.textures;
      if (depthOnly) { v &= V_SKIN | (d.mat.cutout ? +V_TEX : 0u); if (!(v & V_TEX)) tex = -1; }
      bool two = d.mat.leaf || d.mat.doubleSided || d.mat.cutout;
      int lod = error < 0 ? d.lod : std::max(d.lod, lodFor(d, error));
      int at = pushInstance(d);
      if (at < 0) break;
      if (!out.empty()) { Batch& b = out.back(); if (b.variant == v && b.mesh == d.mesh && b.tex == tex && b.lod == lod && b.twoSided == two && b.base + b.count == at) { b.count++; continue; } }
      out.push_back({v, d.mesh, tex, at, 1, two, lod});
    }
    return out;
  }
  void bindMeshTextures(Shader& s, int tex) {
    if (tex < 0) return;
    static const char* names[4] = {"uTexBase", "uTexNormal", "uTexMR", "uTexEmissive"};
    const TexSet& t = texSets[tex];
    Vec4 f;
    for (int i = 0; i < 4; i++) { bool ok = t.t[i] && t.t[i]->id; f[i] = ok; s.tex(names[i], 12 + i, ok ? *t.t[i] : black); }
    s.set("uTexFlags", f);
  }
  void bindLighting(Shader& s) {
    s.tex("uShadow", 4, shadow);
    s.tex("uShadowRaw", 5, shadow, samplerRaw());
    s.tex("uLocalMap", 6, local);
    s.tex("uLights", 7, lights);
    s.tex("uClusters", 8, clusters);
    s.tex("uEnv", 9, env);
    s.tex("uIrr", 10, irr);
    s.tex("uNoise3", 11, noise3);
  }
  void drawBatches(const std::vector<Batch>& bs, Pass pass, const Mat4* vp = nullptr, int cull = 1) {
    GLuint cur = 0;
    int curTex = -2, curCull = -1;
    for (auto& b : bs) {
      Shader& s = program(b.variant, pass);
      if (!s) continue;
      if (s.prog != cur) {
        s.use();
        cur = s.prog;
        curTex = -2;
        s.tex("uInst", 0, inst[instRing]);
        if (b.variant & V_SKIN) s.tex("uJoints", 1, joints);
        if (pass == Pass::GBuffer || pass == Pass::Forward) { s.tex("uMatA", 2, matA); s.tex("uMatB", 3, matB); }
        if (pass == Pass::Forward) {
          bindLighting(s);
          if (!(b.variant & V_TEX)) { s.tex("uSceneColor", 14, scene); s.tex("uSceneDepth", 15, depth2); }
        }
        if (vp) s.set("uShadowVP", *vp);
      }
      if (b.tex != curTex) { bindMeshTextures(s, b.tex); curTex = b.tex; }
      int c = b.twoSided ? 0 : cull;
      if (c != curCull) { cullState(c); curCull = c; }
      s.set("uBase", b.base);
      const MeshSlot& m = meshes[b.mesh];
      const Lod& l = m.lods[size_t(b.lod)];
      m.gpu.draw(b.count, l.first, l.count);
      st.draws++;
      st.instances += b.count;
      st.triangles += l.count / 3 * b.count;
    }
  }

  // ------------------------------------------------------------ shadows and lights
  void setupCascades(const Camera& cam, float aspect, float dist) {
    float lam = 0.82f, n = 0.5f, prev = cam.near;
    int N = q.cascades;
    Vec3 L = u.sunDir.xyz();
    float th = std::tan(radians(cam.fov) * 0.5f), diag = std::sqrt(th * th * (1 + aspect * aspect));
    for (int i = 0; i < N; i++) {
      float p = float(i + 1) / N, far = lam * n * std::pow(dist / n, p) + (1 - lam) * (n + (dist - n) * p);
      // smallest sphere around the frustum slice, so the map never swims when the camera turns
      float k = (far + prev) * 0.5f * (1 + diag * diag), r;
      Vec3 c;
      if (k >= far) { c = cam.pos + cam.forward() * far; r = far * diag; }
      else { c = cam.pos + cam.forward() * k; r = std::sqrt((far - k) * (far - k) + far * far * diag * diag); }
      r = std::ceil(r * 4) / 4;
      Mat4 v = Mat4::lookAt(Vec3(), -L, {0, 1, 0});
      float texel = 2 * r / q.shadowSize;
      Vec3 lc = v.point(c);
      lc.x = std::floor(lc.x / texel) * texel;
      lc.y = std::floor(lc.y / texel) * texel;
      Mat4 pm = Mat4::ortho(lc.x - r, lc.x + r, lc.y - r, lc.y + r, -lc.z - 200, -lc.z + 200);
      u.cascade[i] = pm * v;
      u.split[i] = far;
      u.texel[i] = texel;
      cascadeRadius[i] = r;
      prev = far;
    }
    for (int i = N; i < 4; i++) { u.split[i] = u.split[N - 1]; u.texel[i] = u.texel[N - 1]; u.cascade[i] = u.cascade[N - 1]; }
  }
  struct LocalView { Mat4 vp; };
  std::vector<LocalView> localViews;

  int setupLights(const FrameInput& in, const Mat4& view, const Mat4& proj) {
    const Camera& cam = in.cam;
    Frustum fr(proj * view);
    std::vector<std::pair<float, const LightItem*>> vis;
    for (auto& l : in.lights) {
      if (l.intensity <= 0 || l.range <= 0) continue;
      AABB b;
      b.lo = l.pos - Vec3(l.range);
      b.hi = l.pos + Vec3(l.range);
      if (fr.visible(b)) vis.push_back({length(l.pos - cam.pos), &l});
    }
    std::stable_sort(vis.begin(), vis.end(), [](auto& a, auto& b) { return a.first < b.first; });
    if (vis.size() > kMaxLights) vis.resize(kMaxLights);
    std::vector<Vec4> data;
    std::vector<uint8_t> grid(16 * 9 * 24 * 32, 0);
    localViews.clear();
    float slices = 24 / std::log2(150 / 0.3f), bias = -std::log2(0.3f) * slices;
    u.z = {cam.near, cam.far, slices, bias};
    for (size_t i = 0; i < vis.size(); i++) {
      const LightItem& l = *vis[i].second;
      int layer = -1, need = l.type == LightItem::Spot ? 1 : 6;
      if (l.shadow && int(localViews.size()) + need <= q.localLayers) {
        layer = int(localViews.size());
        if (l.type == LightItem::Spot) localViews.push_back({Mat4::perspective(radians(std::min(170.f, l.outer * 2 + 2)), 1, 0.08f, l.range) * Mat4::lookAt(l.pos, l.pos + l.dir, {0, 1, 0})});
        else {
          static const Vec3 dirs[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
          for (auto& d : dirs) localViews.push_back({Mat4::perspective(radians(91.5f), 1, 0.08f, l.range) * Mat4::lookAt(l.pos, l.pos + d, {0, 1, 0})});
        }
      }
      data.push_back(Vec4(l.pos, l.range));
      data.push_back(Vec4(l.color * l.intensity, l.type == LightItem::Spot ? 1.f : 0.f));
      data.push_back(Vec4(normalize(l.dir), std::cos(radians(l.outer))));
      data.push_back({std::cos(radians(std::min(l.inner, l.outer - 0.5f))), float(layer), std::max(l.radius, 0.02f), 0});
      // which clusters does the light's sphere touch
      Vec3 c = view.point(l.pos);
      float d = -c.z, zn = std::max(d - l.range, cam.near), zf = d + l.range;
      if (zf <= cam.near) continue;
      auto slice = [&](float z) { return clamp(int(std::floor(std::log2(std::max(z, 0.01f)) * slices + bias)), 0, 23); };
      auto span = [&](float ctr, float p, int n, int& a, int& b) {
        float lo = std::min((ctr - l.range) / zn, (ctr - l.range) / zf) * p, hi = std::max((ctr + l.range) / zn, (ctr + l.range) / zf) * p;
        a = clamp(int(std::floor((lo * 0.5f + 0.5f) * n)), 0, n - 1);
        b = clamp(int(std::floor((hi * 0.5f + 0.5f) * n)), 0, n - 1);
      };
      int x0, x1, y0, y1;
      span(c.x, proj.m[0], 16, x0, x1);
      span(c.y, proj.m[5], 9, y0, y1);
      for (int z = slice(zn); z <= slice(zf); z++)
        for (int y = y0; y <= y1; y++)
          for (int x = x0; x <= x1; x++) {
            uint8_t* cell = &grid[size_t(((z * 9 + y) * 16 + x) * 32)];
            if (cell[0] < 31) cell[++cell[0]] = uint8_t(i);
          }
    }
    if (!data.empty()) upload(lights, 0, 0, 4, int(data.size() / 4), data.data());
    upload(clusters, 0, 0, clusters.w, clusters.h, grid.data());
    for (size_t i = 0; i < localViews.size() && i < 8; i++) u.local[i] = localViews[i].vp;
    st.lights = int(vis.size());
    return int(vis.size());
  }
  void uploadUBO() {
    glBindBuffer(GL_UNIFORM_BUFFER, ubo);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(FrameUBO), &u);
  }

  void render(FrameInput& in);
  void drawGrass(const std::vector<GrassItem>& gs);
  void drawForward(FrameInput& in);
  void drawOverlays(FrameInput& in, const Mat4& vp);
};

void Renderer::Impl::buildRayShaders() {
  if (rayReady) return;
  rayReady = true;
  for (Shader* s : {&sTrace, &sGather, &sSmooth, &sRayLight, &sRayWater, &sPath, &sAverage}) destroy(*s);
  std::string lit = litDefs();
  sTrace = loadShader("raytrace.glsl", "PASS=0 SHADOW_TAPS=1 RAY_LAMPS=" + std::to_string(q.rays > 1 ? 1 : 0));
  sGather = loadShader("raytrace.glsl", "PASS=1");
  sSmooth = loadShader("raytrace.glsl", "PASS=2");
  sRayLight = loadShader("deferred.glsl", lit + (q.contact ? " CONTACT" : "") + " RAYS");
  sRayWater = loadShader("water.glsl", lit + " WATER_SSR RAYS");
}
void Renderer::Impl::initRaySize() {
  if (tRay[0].fbo) return;
  int hw = (w + 1) / 2, hh = (h + 1) / 2;
  for (int i = 0; i < 5; i++) {  // 0 traced, 1-2 smoothing, 3-4 history
    rayTex[i][0] = texture2D(hw, hh, Fmt::RGBA16F, Nearest);
    rayTex[i][1] = texture2D(hw, hh, Fmt::RGBA16F, Nearest);
    if (i != 1 && i != 2) rayTex[i][2] = texture2D(hw, hh, Fmt::RGBA16F, Nearest);
    tRay[i] = i == 1 || i == 2 ? target({{&rayTex[i][0]}, {&rayTex[i][1]}}) : target({{&rayTex[i][0]}, {&rayTex[i][1]}, {&rayTex[i][2]}});
  }
}
/// Leaves smoothed light and reflections in rayTex[1].
void Renderer::Impl::traceRays() {
  initRaySize();
  tRay[0].bind();
  sTrace.use();
  bindLighting(sTrace);
  sTrace.tex("uDepth", 0, depth);
  sTrace.tex("uG1", 1, g1);
  sTrace.tex("uPrevColor", 2, hist[histIdx]);
  sTrace.set("uHasPrev", haveHistory ? 1.f : 0.f);
  sTrace.tex("uMatA", 12, matA);
  rays.bind(sTrace, 13);
  fullscreen();
  int old = 3 + rayIdx, now = 4 - rayIdx;
  tRay[now].bind();
  sGather.use();
  sGather.tex("uLight", 0, rayTex[0][0]);
  sGather.tex("uMirror", 1, rayTex[0][1]);
  sGather.tex("uMeta", 2, rayTex[0][2]);
  sGather.tex("uLightOld", 3, rayTex[old][0]);
  sGather.tex("uMirrorOld", 4, rayTex[old][1]);
  sGather.tex("uMetaOld", 5, rayTex[old][2]);
  sGather.tex("uVelocity", 6, g3);
  sGather.tex("uDepth", 7, depth);
  sGather.set("uReset", rayHistory && haveHistory ? 0.f : 1.f);
  fullscreen();
  rayIdx = 1 - rayIdx;
  rayHistory = true;
  sSmooth.use();
  static const int steps[5] = {1, 2, 4, 8, 14};
  int src = now;
  for (int i = 0; i < 5; i++) {
    int dst = i % 2 ? 2 : 1;
    tRay[dst].bind();
    sSmooth.tex("uLight", 0, rayTex[src][0]);
    sSmooth.tex("uMirror", 1, rayTex[src][1]);
    sSmooth.tex("uMeta", 2, rayTex[now][2]);
    sSmooth.set("uStep", steps[i]);
    fullscreen();
    src = dst;
  }
}
/// Lights the pixels of `hdr` between two rows with one more random path each.
void Renderer::Impl::tracePhoto(int from, int to) {
  if (!sPath) sPath = loadShader("path.glsl", "PASS=0 SHADOW_TAPS=1 BOUNCES=5");
  tHdr.bind();
  if (photoCount) glClear(GL_COLOR_BUFFER_BIT);
  sPath.use();
  bindLighting(sPath);
  sPath.tex("uG0", 0, g0);
  sPath.tex("uG1", 1, g1);
  sPath.tex("uG2", 2, g2);
  sPath.tex("uDepth", 3, depth);
  sPath.tex("uMatA", 12, matA);
  sPath.set("uSample", float(photoCount));
  rays.bind(sPath, 13);
  glEnable(GL_SCISSOR_TEST);  // in strips, so that no single draw keeps a slow graphics card busy for too long
  for (int y = from, n = h / 12 + 1; y < to; y += n) { glScissor(0, y, w, std::min(n, to - y)); fullscreen(); glFlush(); }
  glDisable(GL_SCISSOR_TEST);
}

static float halton(int i, int b) { float f = 1, r = 0; while (i > 0) { f /= b; r += f * (i % b); i /= b; } return r; }

void Renderer::Impl::drawGrass(const std::vector<GrassItem>& gs) {
  if (gs.empty() || !sGrass) return;
  sGrass.use();
  cullState(0);
  // three rings: dense near the camera, sparser and wider further out
  struct Ring { float cell; int side; float r0, r1, fade, wide; };
  float k = q.level <= 0 ? 0.55f : q.level == 1 ? 0.8f : q.level == 2 ? 1.f : 1.25f;
  Ring rings[3] = {{0.085f / k, int(230 * k), 0, 9.6f, 1.5f, 1.f}, {0.21f / k, int(250 * k), 8.3f, 26, 4, 2.2f}, {0.55f / k, int(250 * k), 22, 66, 12, 5.f}};
  for (auto& g : gs) {
    if (!g.field) continue;
    sGrass.tex("uHeight", 0, *g.field);
    sGrass.set("uField", Vec4(g.origin.x, g.origin.y, g.size.x, g.size.y));
    sGrass.set("uFieldY", g.y);
    sGrass.set("uTintA", g.tintA);
    sGrass.set("uTintB", g.tintB);
    for (auto& r : rings) {
      float cell = r.cell / std::sqrt(std::max(0.05f, g.density));
      int side = std::min(int(r.side * std::sqrt(std::max(0.05f, g.density))), 420);
      sGrass.set("uRing", Vec4(cell, float(side), g.height, 0.0085f * r.wide));
      sGrass.set("uBand", Vec4(r.r0, std::min(r.r1, cell * side * 0.5f), r.fade, 0));
      glBindVertexArray(gfx::emptyVao());
      glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 7, side * side);
      st.draws++;
      st.triangles += side * side * 5;
    }
  }
}

void Renderer::Impl::drawForward(FrameInput& in) {
  blendState(Blend::Premul);
  depthState(true, true);
  if (!in.water.empty() && sWater) {
    Shader& sWater = rayUsed && sRayWater ? sRayWater : this->sWater;
    sWater.use();
    bindLighting(sWater);
    sWater.tex("uSceneColor", 0, scene);
    sWater.tex("uSceneDepth", 1, depth2);
    if (rayUsed) { sWater.tex("uMatA", 12, matA); rays.bind(sWater, 13); }
    cullState(0);
    for (auto& w : in.water) {
      sWater.set("uWaterBox", Vec4(w.center.x, w.center.z, w.half.x, w.half.y));
      sWater.set("uWaterParam", Vec4(w.center.y, w.height, std::max(w.length, 0.5f), w.speed));
      sWater.set("uWaterColor", Vec4(w.color, w.clarity));
      sWater.set("uWaterRot", w.yaw);
      waterGrid.draw(1);
      st.draws++;
    }
  }
  drawBatches(forward, Pass::Forward);
  if (!in.particles.empty() && sParticle) {
    Vec3 f = in.cam.forward();
    std::sort(in.particles.begin(), in.particles.end(), [&](auto& a, auto& b) { return dot(a.pos, f) > dot(b.pos, f); });
    glBindBuffer(GL_ARRAY_BUFFER, dynVbo[0]);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(in.particles.size() * sizeof(ParticleItem)), in.particles.data(), GL_STREAM_DRAW);
    sParticle.use();
    bindLighting(sParticle);
    sParticle.tex("uSceneDepth", 1, depth2);
    depthState(true, false);
    cullState(0);
    glBindVertexArray(dynVao[0]);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, GLsizei(in.particles.size()));
    st.draws++;
  }
  blendState(Blend::Off);
}

void Renderer::Impl::drawOverlays(FrameInput& in, const Mat4& vp) {
  depthState(false, false);
  cullState(0);
  blendState(Blend::Alpha);
  if (in.gridStep > 0 && sGrid) {
    sGrid.use();
    sGrid.set("uGridStep", in.gridStep);
    sGrid.tex("uDepth", 0, depth);
    fullscreen();
  }
  if ((!in.lines.empty() || !in.tris.empty()) && sLines) {
    std::vector<Vec4> v;
    for (auto& t : in.tris) for (auto& p : t.p) { v.push_back(vp * Vec4(p, 1)); v.push_back(t.color); }
    for (auto& l : in.lines) {
      Vec4 a = vp * Vec4(l.a, 1), b = vp * Vec4(l.b, 1);
      const float nw = 0.05f;
      if (a.w < nw && b.w < nw) continue;
      if (a.w < nw) a = a + (b - a) * ((nw - a.w) / (b.w - a.w));
      if (b.w < nw) b = b + (a - b) * ((nw - b.w) / (a.w - b.w));
      Vec2 d{(b.x / b.w - a.x / a.w) * outW, (b.y / b.w - a.y / a.w) * outH};
      float len = length(d);
      if (len < 1e-4f) continue;
      Vec2 n{-d.y / len * l.width / outW, d.x / len * l.width / outH};
      Vec4 c[4] = {{a.x + n.x * a.w, a.y + n.y * a.w, a.z, a.w}, {a.x - n.x * a.w, a.y - n.y * a.w, a.z, a.w}, {b.x - n.x * b.w, b.y - n.y * b.w, b.z, b.w}, {b.x + n.x * b.w, b.y + n.y * b.w, b.z, b.w}};
      for (int k : {0, 1, 2, 0, 2, 3}) { v.push_back(c[k]); v.push_back(l.color); }
    }
    glBindBuffer(GL_ARRAY_BUFFER, dynVbo[1]);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * 16), v.data(), GL_STREAM_DRAW);
    sLines.use();
    glBindVertexArray(dynVao[1]);
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(v.size() / 2));
  }
  if (!in.ui.empty() && sUI) {
    glBindBuffer(GL_ARRAY_BUFFER, dynVbo[2]);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(in.ui.size() * sizeof(UIQuad)), in.ui.data(), GL_STREAM_DRAW);
    sUI.use();
    sUI.tex("uFont", 0, font.atlas);
    sUI.tex("uPic", 1, in.pictures.empty() ? font.atlas : *in.pictures[0].tex);
    glBindVertexArray(dynVao[2]);
    size_t from = 0;
    for (size_t i = 0; i <= in.pictures.size(); i++) {
      size_t to = i < in.pictures.size() ? in.pictures[i].first : in.ui.size();
      if (to > from) glDrawArrays(GL_TRIANGLES, GLint(from), GLsizei(to - from));
      if (i < in.pictures.size()) sUI.tex("uPic", 1, *in.pictures[i].tex);
      from = to;
    }
  }
  blendState(Blend::Off);
}

void Renderer::Impl::render(FrameInput& in) {
  if (!ready) return;
  if (shadersDirty) { buildShaders(); initQuality(); sizeDirty = true; }
  if (sizeDirty) initSize();
  const Environment& e = in.env;
  const Camera& cam = in.cam;
  st = {};
  frame++;
  instRing = (instRing + 1) % 3;
  instCursor = 0;
  instData.clear();

  // ---- camera and frame constants
  float aspect = float(outW) / outH;
  Mat4 view = cam.view(), proj = Mat4::perspective(radians(cam.fov), aspect, cam.near, cam.far), vpNJ = proj * view;
  int photoTo = 0;
  if (photoOn) {  // start over when anything about the picture changes
    uint64_t k = 14695981039346656037ull;
    auto mix = [&](const void* p, size_t n) { for (size_t i = 0; i < n; i++) k = (k ^ static_cast<const uint8_t*>(p)[i]) * 1099511628211ull; };
    mix(&view, sizeof view);
    mix(&proj, sizeof proj);
    mix(&e.time, sizeof e.time);
    size_t n = in.draws.size();
    mix(&n, sizeof n);
    if (k != photoKey) photoCount = photoRow = 0;
    else photoTo = std::min(h, photoRow + std::max(8, int(h * photoPart)));  // a moving picture is drawn the usual way
    photoKey = k;
  }
  int ji = photoOn ? photoCount + 1 : int(frame % 16) + 1;
  Vec2 jit{(halton(ji, 2) - 0.5f) * 2 / w, (halton(ji, 3) - 0.5f) * 2 / h};
  Mat4 pj = proj;
  pj.m[8] += -jit.x;
  pj.m[9] += -jit.y;
  if (in.cameraCut) haveHistory = false;
  u.view = view;
  u.proj = proj;
  u.viewProj = pj * view;
  u.invViewProj = inverse(u.viewProj);
  u.viewProjNJ = vpNJ;
  u.prevViewProj = haveHistory ? prevVP : vpNJ;
  u.cam = Vec4(cam.pos, float(std::fmod(in.time, 3600.0)));
  u.screen = {float(w), float(h), 1.f / w, 1.f / h};
  u.jitter = {jit.x, jit.y, 0, 0};
  u.fog = {e.fog, e.fogFalloff, e.fogBase, e.shafts};
  u.fogColor = Vec4(e.fogColor, 90);
  setupSky(e);
  setupCascades(cam, aspect, e.shadowDistance);
  int nLights = setupLights(in, view, proj);
  u.misc = {float(frame % 4096), in.dt, float(nLights), float(q.cascades)};
  u.water = {-1e6f, 0, 0, 0};
  u.underwater = {1, 1, 1, 0};
  for (auto& wt : in.water) {
    Vec3 rel = cam.pos - wt.center;
    float c = std::cos(wt.yaw), s = std::sin(wt.yaw);
    if (std::fabs(rel.x * c - rel.z * s) < wt.half.x && std::fabs(rel.x * s + rel.z * c) < wt.half.y && rel.y < 0) { u.water = {wt.center.y, 1, 0, 0}; u.underwater = Vec4(lerp(Vec3(1, 1, 1), wt.color * 1.6f, 0.75f), 0); }
  }
  uploadUBO();
  updateSky(e, in.dt);

  // ---- draw lists
  std::vector<int> order;
  for (size_t i = 0; i < in.draws.size(); i++) {
    DrawItem& d = in.draws[i];
    if (d.mesh < 0 || d.mesh >= int(meshes.size()) || !meshes[d.mesh].used) continue;
    if (!d.box.valid()) { d.box = meshes[d.mesh].cpu.box.transformed(d.model); if (d.mat.sway > 0) { d.box.lo -= Vec3(0.6f); d.box.hi += Vec3(0.6f); } }
    order.push_back(int(i));
  }
  // an error of about a pixel is never seen; the low settings accept a little more
  float pixel = 2 * std::tan(radians(cam.fov) / 2) / float(h) * (photoOn ? 0.5f : q.level > 1 ? 0.9f : 1.6f);
  for (int i : order) {
    DrawItem& d = in.draws[i];
    Vec3 closest = vmax(d.box.lo, vmin(d.box.hi, cam.pos));
    d.lod = lodFor(d, length(closest - cam.pos) * pixel);
  }
  auto key = [&](int i) { const DrawItem& d = in.draws[i]; return std::make_tuple(variantOf(d), d.mat.textures, d.mesh, d.mat.leaf || d.mat.doubleSided || d.mat.cutout, d.lod); };
  std::sort(order.begin(), order.end(), [&](int a, int b) { auto x = key(a), y = key(b); return x != y ? x < y : length(in.draws[a].model.col(3) - cam.pos) < length(in.draws[b].model.col(3) - cam.pos); });
  Frustum fr(vpNJ);
  main = collect(in.draws, order, [&](const DrawItem& d) { return !d.mat.transparent() && fr.visible(d.box); });
  std::vector<int> back = order;
  std::sort(back.begin(), back.end(), [&](int a, int b) { return length(in.draws[a].box.center() - cam.pos) > length(in.draws[b].box.center() - cam.pos); });
  forward = collect(in.draws, back, [&](const DrawItem& d) { return d.mat.transparent() && fr.visible(d.box); });
  std::vector<Batch> casc[4], loc[8];
  for (int i = 0; i < q.cascades; i++) {
    Frustum f(u.cascade[i]);
    float minSize = u.texel[i] * 2;  // ignore objects smaller than a couple of shadow texels
    casc[i] = collect(in.draws, order, [&](const DrawItem& d) { return d.shadow && !d.mat.glass && maxComp(d.box.extent()) > minSize && f.visible(d.box, true); }, true, u.texel[i] * 0.8f);
  }
  for (size_t i = 0; i < localViews.size() && i < 8; i++) {
    Frustum f(localViews[i].vp);
    loc[i] = collect(in.draws, order, [&](const DrawItem& d) { return d.shadow && !d.mat.glass && d.mat.glow < 0.5f && f.visible(d.box); }, true);
  }
  maskBatches.clear();
  if (!in.selected.empty()) maskBatches = collect(in.draws, order, [&](const DrawItem& d) { return std::find(in.selected.begin(), in.selected.end(), d.entity) != in.selected.end(); });
  for (auto& b : maskBatches) { b.variant &= V_SKIN; b.tex = -1; }
  if (instCursor) {
    int rows = (instCursor * kStride + kInstW - 1) / kInstW;
    instData.resize(size_t(rows) * kInstW);
    upload(inst[instRing], 0, 0, kInstW, rows, instData.data());
  }
  if (!in.joints.empty()) {
    size_t n = std::min<size_t>(in.joints.size(), kMaxJoints), rows = (n * 4 + 1023) / 1024;
    std::vector<Vec4> jd(rows * 1024);
    memcpy(static_cast<void*>(jd.data()), in.joints.data(), n * sizeof(Mat4));
    upload(joints, 0, 0, 1024, int(rows), jd.data());
  }

  // ---- what rays can hit
  rayUsed = photoOn || (q.rays > 0 && e.rays > 0.5f);
  if (rayUsed) {
    buildRayShaders();
    rays.build(in, [this](int id) { return id >= 0 && id < int(meshes.size()) && meshes[size_t(id)].used ? &meshes[size_t(id)].cpu : nullptr; });
    rays.upload();
    st.rayTriangles = rays.triangles();
  } else if (rayHistory) rayHistory = false;

  // ---- shadow maps
  blendState(Blend::Off);
  depthState(true, true);
  glEnable(GL_POLYGON_OFFSET_FILL);
  glPolygonOffset(1.6f, 2.5f);
  for (int i = 0; i < q.cascades; i++) { tShadow[i].bind(); glClear(GL_DEPTH_BUFFER_BIT); drawBatches(casc[i], Pass::Shadow, &u.cascade[i], 1); }
  for (size_t i = 0; i < localViews.size() && i < 8; i++) { tLocal[i].bind(); glClear(GL_DEPTH_BUFFER_BIT); drawBatches(loc[i], Pass::Shadow, &localViews[i].vp, 1); }
  glDisable(GL_POLYGON_OFFSET_FILL);

  // ---- G-buffer
  tG.bind();
  glClearColor(0, 0, 0, 0);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  drawBatches(main, Pass::GBuffer);
  drawGrass(in.grass);
  if (in.marksChanged) {
    in.marksChanged = false;
    markCount = in.marks.size();
    glBindBuffer(GL_ARRAY_BUFFER, dynVbo[3]);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(std::max<size_t>(1, markCount) * sizeof(FrameInput::MarkVertex)), in.marks.data(), GL_DYNAMIC_DRAW);
  }
  if (markCount && sMarks) {  // rubber on the road: darkens what is there
    tMarks.bind();
    depthState(true, false);
    cullState(0);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_ZERO, GL_SRC_COLOR, GL_ZERO, GL_ONE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-2, -2);
    sMarks.use();
    sMarks.set("uNow", float(in.markTime));
    glBindVertexArray(dynVao[3]);
    glDrawArrays(GL_TRIANGLES, 0, GLsizei(markCount));
    glDisable(GL_POLYGON_OFFSET_FILL);
    blendState(Blend::Off);
  }

  // ---- ambient occlusion
  depthState(false, false);
  cullState(0);
  tAoTmp.bind();
  sAO.use();
  sAO.tex("uDepth", 0, depth);
  sAO.tex("uG1", 1, g1);
  fullscreen();
  tAo.bind();
  sAOBlur.use();
  sAOBlur.tex("uAO", 0, aoTmp);
  fullscreen();

  // ---- reflections
  bool usual = !photoOn || !photoCount;  // a photo starts from the usual picture and replaces it strip by strip
  bool traced = rayUsed && !photoOn && sTrace && sGather && sSmooth && sRayLight;
  if (traced) traceRays();
  else if (q.ssr && usual) {
    tSsrTmp.bind();
    if (haveHistory) {
      sSSR.use();
      sSSR.tex("uDepth", 0, depth);
      sSSR.tex("uG1", 1, g1);
      sSSR.tex("uPrevColor", 2, hist[histIdx]);
      fullscreen();
    } else { glClear(GL_COLOR_BUFFER_BIT); }
    tSsr.bind();
    sSSRBlur.use();
    sSSRBlur.tex("uSSR", 0, ssrTmp);
    sSSRBlur.tex("uG1", 1, g1);
    sSSRBlur.tex("uDepth", 2, depth);
    fullscreen();
  }

  // ---- lighting and sky
  if (usual) {
    Shader& s = traced ? sRayLight : sDeferred;
    tHdr.bind();
    glClear(GL_COLOR_BUFFER_BIT);
    s.use();
    bindLighting(s);
    s.tex("uG0", 0, g0);
    s.tex("uG1", 1, g1);
    s.tex("uG2", 2, g2);
    s.tex("uDepth", 3, depth);
    s.tex("uAO", 12, ao);
    if (traced) { s.tex("uSSR", 13, rayTex[1][1]); s.tex("uRayLight", 14, rayTex[1][0]); s.tex("uRayMeta", 15, rayTex[3 + rayIdx][2]); }
    else if (q.ssr) s.tex("uSSR", 13, ssr);
    fullscreen();
  }
  if (photoTo > photoRow) tracePhoto(photoRow, photoTo);
  tHdrDepth.bind();
  depthState(true, false);
  sSky.use();
  sSky.set("uHaze", e.haze);
  bindSky(sSky);
  fullscreen();
  depthState(false, false);

  // ---- fog and light shafts
  if (e.fog > 1e-5f || u.water.y > 0.5f) {
    if (q.volumetric) {
      tFog.bind();
      sFogMarch.use();
      bindLighting(sFogMarch);
      sFogMarch.tex("uDepth", 0, depth);
      fullscreen();
    }
    tHdr.bind();
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_SRC_ALPHA);
    sFog.use();
    sFog.set("uAnalytic", q.volumetric ? 0.f : 1.f);
    bindLighting(sFog);
    sFog.tex("uDepth", 0, depth);
    if (q.volumetric) sFog.tex("uFogTex", 1, fog);
    fullscreen();
    blendState(Blend::Off);
  }

  // ---- transparent objects, water, particles
  if (!forward.empty() || !in.water.empty() || !in.particles.empty()) {
    glBindFramebuffer(GL_READ_FRAMEBUFFER, tHdrDepth.fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, tDepth2.fbo);
    glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, tScene.fbo);
    glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    tHdrDepth.bind();
    drawForward(in);
    depthState(false, false);
    cullState(0);
  }

  // ---- photo mode: average all samples so far
  if (photoOn) {
    if (!sAverage) sAverage = loadShader("path.glsl", "PASS=1");
    if (!photo[0].id) for (int i = 0; i < 2; i++) { photo[i] = texture2D(w, h, Fmt::RGBA32F, Nearest); tPhoto[i] = target({{&photo[i]}}); }
    int to = 1 - photoIdx;
    tPhoto[to].bind();
    sAverage.use();
    sAverage.tex("uColor", 0, hdr);
    sAverage.tex("uOld", 1, photo[photoIdx]);
    sAverage.set("uCount", float(photoCount));
    sAverage.set("uRows", Vec2{float(photoRow), float(photoTo)});
    fullscreen();
    photoIdx = to;
    photoRow = photoTo;
    if (photoRow >= h) { photoRow = 0; photoCount++; }
  }

  // ---- temporal anti-aliasing
  int next = 1 - histIdx;
  tHist[next].bind();
  sTAA.use();
  sTAA.set("uReset", haveHistory ? 0.f : 1.f);
  sTAA.tex("uColor", 0, hdr);
  sTAA.tex("uHistory", 1, hist[histIdx]);
  sTAA.tex("uVelocity", 2, g3);
  sTAA.tex("uDepth", 3, depth);
  fullscreen();
  histIdx = next;
  prevVP = vpNJ;
  const Texture* img = photoOn ? &photo[photoIdx] : &hist[histIdx];

  // ---- depth of field, motion blur
  int pi = 0;
  if (e.dof > 0.01f) {
    tPost[pi].bind();
    sDof.use();
    sDof.set("uP", Vec4(std::max(0.3f, e.focus), e.dof * 3, 0, 0));
    sDof.tex("uSrc", 0, *img);
    sDof.tex("uDepth", 1, depth);
    fullscreen();
    img = &post[pi];
    pi ^= 1;
  }
  if (e.motionBlur > 0.01f && haveHistory) {
    tPost[pi].bind();
    sMB.use();
    sMB.set("uP", Vec4(e.motionBlur, 0, 0, 0));
    sMB.tex("uSrc", 0, *img);
    sMB.tex("uAux", 1, g3);
    sMB.tex("uDepth", 2, depth);
    fullscreen();
    img = &post[pi];
  }

  // ---- bloom
  for (int i = 0; i < bloomN; i++) {
    const Texture& src = i ? bloom[i - 1] : *img;
    tBloom[i].bind();
    sDown.use();
    sDown.tex("uSrc", 0, src);
    sDown.set("uP", Vec4(1.f / src.w, 1.f / src.h, i == 0 ? 1.f : 0.f, 0));
    fullscreen();
  }
  blendState(Blend::Add);
  for (int i = bloomN - 1; i > 0; i--) {
    tBloom[i - 1].bind();
    sUp.use();
    sUp.tex("uSrc", 0, bloom[i]);
    sUp.set("uP", Vec4(1.f / bloom[i].w, 1.f / bloom[i].h, 1.f, 0));
    fullscreen();
  }
  blendState(Blend::Off);

  // ---- automatic exposure
  tLum.bind();
  sLum.use();
  sLum.tex("uSrc", 0, *img);
  sLum.set("uP", Vec4(1.f / 64, 1.f / 64, 0, 0));
  fullscreen();
  generateMips(lum);
  int en = 1 - expoIdx;
  tExpo[en].bind();
  sExpo.use();
  sExpo.tex("uSrc", 0, lum);
  sExpo.tex("uAux", 1, expo[expoIdx]);
  sExpo.set("uP", Vec4(haveHistory ? in.dt : -1.f, -3.2f, 4.5f, e.exposure + 0.25f));
  fullscreen();
  expoIdx = en;

  // ---- selection mask
  bool outline = !maskBatches.empty();
  if (outline) {
    tMask.bind();
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    drawBatches(maskBatches, Pass::Mask, nullptr, 0);
    cullState(0);
  }

  // ---- final image
  bindBackbuffer(outW, outH);
  sFinal.use();
  sFinal.tex("uSrc", 0, *img);
  sFinal.tex("uBloom", 1, bloomN ? bloom[0] : black);
  sFinal.tex("uExposure", 2, expo[expoIdx]);
  sFinal.tex("uMask", 3, outline ? mask : black);
  sFinal.set("uGrade", Vec4(e.saturation, e.contrast, e.warmth, e.vignette));
  sFinal.set("uLens", Vec4(e.bloom / std::max(1.f, bloomN * 0.35f), e.grain, e.aberration, e.sharpen));
  sFinal.set("uOutline", Vec4(1.0f, 0.62f, 0.12f, outline ? 1.f : 0.f));
  sFinal.set("uTone", e.tone);
  sFinal.set("uOutPx", Vec2{1.f / outW, 1.f / outH});
  fullscreen();
  drawOverlays(in, vpNJ);
  haveHistory = true;
  glBindVertexArray(0);
  for (int i = 0; i < 16; i++) glBindSampler(i, 0);
}

// ---------------------------------------------------------------- public interface
Renderer::Renderer() : d(std::make_unique<Impl>()) {}
Renderer::~Renderer() = default;
void Renderer::init() { gfx::initDevice(); d->initFixed(); logInfo("Zino renderer on %s", gfx::caps().renderer.c_str()); }
void Renderer::setQuality(const Quality& q) { d->q = q; d->shadersDirty = true; }
const Quality& Renderer::quality() const { return d->q; }
void Renderer::setScale(float s) { if (std::fabs(s - d->q.scale) > 0.001f) { d->q.scale = s; d->sizeDirty = true; } }
void Renderer::resize(int w, int h) { w = std::max(1, w); h = std::max(1, h); if (w != d->outW || h != d->outH) { d->outW = w; d->outH = h; d->sizeDirty = true; } }
int Renderer::width() const { return d->outW; }
int Renderer::height() const { return d->outH; }
void Renderer::render(FrameInput& in) { d->render(in); }
FrameStats Renderer::stats() const { return d->st; }
void Renderer::setPhoto(bool on) { if (on != d->photoOn) { d->photoOn = on; d->photoCount = d->photoRow = 0; d->photoPart = 0.1f; d->haveHistory = false; } }
void Renderer::restartPhoto() { d->photoCount = d->photoRow = 0; d->photoKey = 0; }
void Renderer::pacePhoto(float k) { d->photoPart = clamp(d->photoPart * clamp(k, 0.6f, 1.3f), 0.01f, 1.f); }
float Renderer::photoSamples() const { return d->photoOn ? d->photoCount + float(d->photoRow) / d->h : 0; }
Font& Renderer::font() { return d->font; }

int Renderer::addMesh(MeshData m) {
  if (!m.box.valid()) m.computeBox();
  size_t i = 0;
  while (i < d->meshes.size() && d->meshes[i].used) i++;
  if (i == d->meshes.size()) d->meshes.emplace_back();
  auto& s = d->meshes[i];
  if (d->ready) m.buildLods();
  std::vector<uint32_t> all;
  s.lods = {{0, int(m.i.size()), 0}};
  if (!m.lods.empty()) {
    all = m.i;
    for (auto& l : m.lods) { s.lods.push_back({int(all.size()), int(l.i.size()), l.error}); all.insert(all.end(), l.i.begin(), l.i.end()); }
    m.lods.clear();
  }
  if (d->ready) s.gpu = gfx::meshBuffer(m.v, all.empty() ? m.i : all, m.skin.empty() ? nullptr : &m.skin);
  s.cpu = std::move(m);
  s.used = true;
  return int(i);
}
int Renderer::meshByName(const std::string& n) {
  auto it = d->named.find(n);
  if (it != d->named.end()) return it->second;
  MeshData m = shapes::byName(n);
  if (m.i.empty()) return d->named[n] = -1;
  return d->named[n] = addMesh(std::move(m));
}
const MeshData* Renderer::mesh(int id) const { return id >= 0 && id < int(d->meshes.size()) && d->meshes[id].used ? &d->meshes[id].cpu : nullptr; }
void Renderer::removeMesh(int id) { if (!mesh(id)) return; auto& s = d->meshes[id]; gfx::destroy(s.gpu); s.cpu = {}; s.used = false; d->rays.forget(id); }
int Renderer::customShader(const std::string& code, std::string* error) {
  for (size_t i = 0; i < d->customs.size(); i++) if (d->customs[i] == code) return int(i);
  if (d->ready) {
    gfx::Shader s = gfx::loadShader("mesh.glsl", d->litDefs() + " CUSTOM", code);
    if (!s) { if (error) *error = s.error; return -1; }
    gfx::destroy(s);
  }
  d->customs.push_back(code);
  return int(d->customs.size() - 1);
}
int Renderer::textureSet(const gfx::Texture* a, const gfx::Texture* b, const gfx::Texture* c, const gfx::Texture* e) {
  for (size_t i = 0; i < d->texSets.size(); i++) { auto& t = d->texSets[i].t; if (t[0] == a && t[1] == b && t[2] == c && t[3] == e) return int(i); }
  d->texSets.push_back({{a, b, c, e}});
  return int(d->texSets.size() - 1);
}
}  // namespace zino
