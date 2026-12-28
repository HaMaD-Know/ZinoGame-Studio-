// Zino Engine - thin graphics device layer: textures, render targets, buffers, shader programs.
#pragma once
#include <initializer_list>
#include <string>
#include <unordered_map>
#include <vector>
#include "core/math.h"
#include "gfx/gl.h"

namespace zino::gfx {

bool loadGL(void* (*getProc)(const char*));

enum class Fmt { R8, RG8, RGBA8, SRGBA8, RGB10A2, R16F, RG16F, RGBA16F, RG11B10F, R32F, RGBA32F, RGBA8UI, Depth };
enum Flags : unsigned { Nearest = 1, Repeat = 2, Mips = 4, Compare = 8, Aniso = 16 };

struct Caps {
  bool floatTargets = true;  ///< EXT_color_buffer_float (else only 16F targets)
  float maxAniso = 1;
  int maxTexture = 4096;
  std::string renderer;
};
const Caps& caps();
void initDevice();

struct Texture {
  GLuint id = 0;
  GLenum target = GL_TEXTURE_2D;
  int w = 0, h = 0, layers = 1, levels = 1;
  Fmt fmt = Fmt::RGBA8;
  explicit operator bool() const { return id != 0; }
};
Texture texture2D(int w, int h, Fmt f, unsigned flags = 0, const void* data = nullptr);
Texture textureArray(int w, int h, int layers, Fmt f, unsigned flags = 0);
Texture texture3D(int w, int h, int d, Fmt f, unsigned flags = 0);
Texture textureCube(int size, Fmt f, unsigned flags = 0);
void upload(const Texture& t, int x, int y, int w, int h, const void* data);
void generateMips(const Texture& t);
void destroy(Texture& t);
int mipCount(int w, int h);

/// A framebuffer: any set of colour attachments plus an optional depth texture.
struct Attach { const Texture* tex; int level = 0; int layer = -1; };
struct Target {
  GLuint fbo = 0;
  int w = 0, h = 0;
  void bind() const;
};
Target target(std::initializer_list<Attach> colors, Attach depth = {nullptr});
void destroy(Target& t);
void bindBackbuffer(int w, int h);
void setBackbuffer(GLuint fbo);  ///< framebuffer that counts as "the screen"

/// Compiled program. Source files hold both stages behind #ifdef VERT / #ifdef FRAG.
class Shader {
 public:
  GLuint prog = 0;
  std::string error;  ///< compiler output when the program failed to build
  explicit operator bool() const { return prog != 0; }
  void use() const { glUseProgram(prog); }
  GLint loc(const char* n) const;
  void set(const char* n, int v) const { glUniform1i(loc(n), v); }
  void set(const char* n, float v) const { glUniform1f(loc(n), v); }
  void set(const char* n, Vec2 v) const { glUniform2f(loc(n), v.x, v.y); }
  void set(const char* n, Vec3 v) const { glUniform3f(loc(n), v.x, v.y, v.z); }
  void set(const char* n, Vec4 v) const { glUniform4f(loc(n), v.x, v.y, v.z, v.w); }
  void set(const char* n, const Mat4& m) const { glUniformMatrix4fv(loc(n), 1, GL_FALSE, m.m); }
  void tex(const char* n, int unit, const Texture& t, GLuint sampler = 0) const;

 private:
  mutable std::unordered_map<std::string, GLint> locs_;
};
/// `defines` is a space separated list such as "SKINNED TAPS=8". `inject` replaces the line `//@INJECT`.
Shader loadShader(const char* file, const std::string& defines = "", const std::string& inject = "");
void destroy(Shader& s);

/// Vertex + index buffer.
struct Vertex { Vec3 pos, nrm; Vec2 uv; uint32_t color = 0xffffffffu; };
struct SkinVertex { uint8_t joints[4]; uint8_t weights[4]; };
struct MeshBuffer {
  GLuint vao = 0, vbo = 0, ibo = 0, sbo = 0;
  int count = 0;
  void draw(int instances) const { draw(instances, 0, count); }
  void draw(int instances, int first, int indices) const;
};
MeshBuffer meshBuffer(const std::vector<Vertex>& v, const std::vector<uint32_t>& i, const std::vector<SkinVertex>* skin = nullptr);
void destroy(MeshBuffer& m);

GLuint emptyVao();   ///< for draws that generate their vertices in the shader
void fullscreen();  ///< draws one triangle that covers the target
void depthState(bool test, bool write, GLenum func = GL_LEQUAL);
enum class Blend { Off, Alpha, Add, Premul };
void blendState(Blend b);
void cullState(int mode);  ///< 0 none, 1 back faces, 2 front faces
GLuint samplerRaw();       ///< non-comparing sampler, to read depth textures that have compare enabled

}  // namespace zino::gfx
