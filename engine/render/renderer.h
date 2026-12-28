// Zino Engine - the renderer: physically based deferred lighting with a full post-processing chain.
#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "gfx/device.h"
#include "render/meshes.h"

namespace zino {

enum class Shading { Standard, Clearcoat, Foliage, Toon };

struct Material {
  Vec3 color{0.8f, 0.8f, 0.8f};  // linear
  float metallic = 0, roughness = 0.5f, opacity = 1;
  Vec3 emissive{1, 1, 1};
  float glow = 0;
  int pattern = 0;  ///< baked material layer, 0 = plain
  float scale = 0.5f, bump = 1;
  bool worldUV = false, glass = false, leaf = false, vertexColor = false, cutout = false, doubleSided = false;
  bool baked = false;  ///< colour, roughness, metal and glow are in the vertices (props::Builder)
  Shading shading = Shading::Standard;
  float sway = 0;
  Vec4 user;         ///< free parameters for custom shaders
  int shader = -1;   ///< from Renderer::customShader
  int textures = -1; ///< from Renderer::textureSet
  Vec3 average{1, 1, 1};  ///< mean colour of the base texture, for traced rays
  bool transparent() const { return opacity < 0.995f || glass; }
};
/// Names accepted by materials ("brick", "wood", ...). Index = baked layer.
extern const std::vector<std::string> kPatternNames;

struct DrawItem {
  int mesh = -1;
  Mat4 model, prev;
  Material mat;
  uint32_t entity = 0;
  int joints = -1;  ///< first bone matrix in FrameInput::joints
  bool shadow = true, terrain = false, road = false;
  int lod = 0;      ///< chosen by the renderer: 0 = every triangle
  Vec4 layers;      ///< terrain: baked layer per zone; road: surface kind, shoulder layer, kerbs and lines, length
  AABB box;         ///< world bounds; filled in by the renderer when left empty
};
struct LightItem {
  enum Type { Point, Spot } type = Point;
  Vec3 pos, dir{0, -1, 0}, color{1, 1, 1};
  float intensity = 10, range = 10, inner = 20, outer = 35, radius = 0.05f;  // cone angles in degrees
  bool shadow = false;
};
struct WaterItem {
  Vec3 center;
  Vec2 half{50, 50};
  float yaw = 0, height = 0.3f, length = 14, speed = 1, clarity = 6;
  Vec3 color{0.1f, 0.42f, 0.5f};
};
struct GrassItem {
  const gfx::Texture* field = nullptr;  ///< rgba32f: height, normal.xz, amount
  Vec2 origin, size;
  float y = 0, height = 0.45f, density = 1;
  Vec3 tintA{0.13f, 0.225f, 0.045f}, tintB{0.33f, 0.42f, 0.12f};
};
struct ParticleItem { Vec3 pos; float size; Vec4 color; float rot, shape, lit, seed; Vec3 vel; float stretch; };

struct Camera {
  Vec3 pos{0, 2, 8};
  Quat rot;
  float fov = 60, near = 0.1f, far = 3000;
  Mat4 view() const { return Mat4::rotate(rot.conj()) * Mat4::translate(-pos); }
  Vec3 forward() const { return rot * Vec3(0, 0, -1); }
};

struct Environment {
  float time = 10.5f;      ///< hour of the day; drives sun, moon and stars
  float azimuth = 35, tilt = 25;
  float sun = 1, haze = 1, ambient = 1;
  float clouds = 0.45f, cloudDensity = 1, cloudShadows = 0.5f;
  float fog = 0.004f, fogFalloff = 0.06f, fogBase = 0, shafts = 1;
  Vec3 fogColor{1, 1, 1}, ground{0.18f, 0.19f, 0.13f};
  float windDir = 30, wind = 0.35f;
  float exposure = 0, bloom = 0.07f, saturation = 1.05f, contrast = 1.05f, warmth = 0, vignette = 0.35f, grain = 0.15f, aberration = 0, sharpen = 0.5f;
  float softness = 0.6f, dof = 0, focus = 10, motionBlur = 0;
  int tone = 0;
  float shadowDistance = 110;
  float rays = 0;          ///< ray tracing: traced reflections and bounced light
};

struct Quality {
  int level = 2;  ///< 0 low, 1 medium, 2 high, 3 ultra
  float scale = 1;
  int shadowSize = 2048, cascades = 4, shadowTaps = 10, gtaoSlices = 2, gtaoSteps = 5, fogSteps = 20, ssrSteps = 36, bakeSize = 1024, cloudSize = 1024, localSize = 512, localLayers = 8;
  int rays = 1;   ///< ray tracing when the scene asks for it: 0 never, 1 yes, 2 with shadows of lamps in what rays hit
  bool soft = true, contact = true, ssr = true, volumetric = true, localFog = true, waterSSR = true;
  static Quality preset(int level);
};

struct Line { Vec3 a, b; Vec4 color; float width = 2; bool onTop = false; };
struct Tri { Vec3 p[3]; Vec4 color; };
struct UIQuad { Vec4 pos, color, mode, box; };
struct UIPicture { size_t first = 0; const gfx::Texture* tex = nullptr; };  ///< from this vertex on, pictures come from `tex`

struct FrameInput {
  Camera cam;
  Environment env;
  double time = 0;
  float dt = 1 / 60.f;
  std::vector<DrawItem> draws;
  std::vector<LightItem> lights;
  std::vector<WaterItem> water;
  std::vector<GrassItem> grass;
  std::vector<ParticleItem> particles;
  std::vector<Mat4> joints;
  struct MarkVertex { Vec4 at; Vec4 info; };  ///< place and darkness; side (-1..1) and when it was made
  std::vector<MarkVertex> marks;              ///< tyre marks, three vertices per triangle
  bool marksChanged = false;
  double markTime = 0;
  std::vector<uint32_t> selected;
  std::vector<Line> lines;
  std::vector<Tri> tris;
  std::vector<UIQuad> ui;
  std::vector<UIPicture> pictures;
  float gridStep = 0;     ///< > 0 shows the editor grid
  bool cameraCut = false; ///< skip temporal history (teleports)
  void clear() { draws.clear(); lights.clear(); water.clear(); grass.clear(); particles.clear(); joints.clear(); lines.clear(); tris.clear(); ui.clear(); pictures.clear(); cameraCut = false; gridStep = 0; }
};

struct FrameStats { int draws = 0, instances = 0, triangles = 0, lights = 0, rayTriangles = 0; };

class Font;

class Renderer {
 public:
  Renderer();
  ~Renderer();
  void init();
  void setQuality(const Quality& q);
  const Quality& quality() const;
  void setScale(float s);     ///< internal resolution; cheap enough to change while running
  void resize(int w, int h);  ///< output size in physical pixels
  int width() const;
  int height() const;
  void render(FrameInput& in);
  FrameStats stats() const;
  /// Photo mode: every frame adds one path-traced sample per pixel for as long as nothing moves.
  void setPhoto(bool on);
  void restartPhoto();
  /// Traces more (above 1) or less of the picture per frame, so that the page stays responsive.
  void pacePhoto(float k);
  float photoSamples() const;

  int addMesh(MeshData m);     ///< keeps the CPU copy for picking and collision
  int meshByName(const std::string& name);
  const MeshData* mesh(int id) const;
  void removeMesh(int id);
  /// Compiles a user "surface" shader. Returns its id, or -1 and fills `error`.
  int customShader(const std::string& code, std::string* error);
  int textureSet(const gfx::Texture* base, const gfx::Texture* normal, const gfx::Texture* mr, const gfx::Texture* emissive);
  Font& font();

 private:
  struct Impl;
  std::unique_ptr<Impl> d;
};

/// Signed-distance-field text. Sizes are in pixels.
class Font {
 public:
  void init(const unsigned char* ttf, size_t size);
  float measure(const std::string& s, float px) const;
  /// Appends quads for one line of text; (x, y) is the left end of the baseline, y down.
  void text(std::vector<UIQuad>& out, const std::string& s, float x, float y, float px, Vec4 color, float bold, int screenW, int screenH) const;
  gfx::Texture atlas;

 private:
  struct Glyph { float x0, y0, x1, y1, u0, v0, u1, v1, adv; };
  std::vector<Glyph> g_;
  std::vector<int> index_;
  int find(uint32_t cp) const;
};
void uiBox(std::vector<UIQuad>& out, float x, float y, float w, float h, float radius, Vec4 color, int screenW, int screenH);
/// from, to: part of the ring, in turns clockwise from the top
void uiRing(std::vector<UIQuad>& out, float cx, float cy, float r, float thick, Vec4 color, int screenW, int screenH, float from = 0, float to = 1);
/// A raised touch button; radius: of its corners, press: 0..1
void uiKey(std::vector<UIQuad>& out, float cx, float cy, float r, float radius, Vec4 color, float press, int screenW, int screenH);
/// Pictures for buttons: 0 arrow (turned by `turn` quarter turns, 0 = right), 1 flame, 2 sliding car, 3 brake
void uiIcon(std::vector<UIQuad>& out, float cx, float cy, float r, int icon, Vec4 color, int screenW, int screenH, int turn = 0);
/// A box with soft edges, for shadows and glows.
void uiSoft(std::vector<UIQuad>& out, float x, float y, float w, float h, float radius, float soft, Vec4 color, int screenW, int screenH);
void uiFrame(std::vector<UIQuad>& out, float x, float y, float w, float h, float radius, float thick, Vec4 color, int screenW, int screenH);
/// Part of a picture; note its texture in FrameInput::pictures first.
void uiPicture(std::vector<UIQuad>& out, float x, float y, float w, float h, float radius, Vec2 uv0, Vec2 uv1, Vec4 tint, int screenW, int screenH);
void uiLine(std::vector<UIQuad>& out, Vec2 a, Vec2 b, float thick, Vec4 color, int screenW, int screenH);

}  // namespace zino
