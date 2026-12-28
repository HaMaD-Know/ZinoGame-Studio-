#include "gfx/device.h"
#include <cstring>
#include "core/log.h"

namespace zino::gfx {

static Caps gCaps;
static GLuint gEmptyVao, gRawSampler, gBackbuffer;
const Caps& caps() { return gCaps; }

struct FmtInfo { GLint internal; GLenum format, type; };
static FmtInfo info(Fmt f) {
  switch (f) {
    case Fmt::R8: return {GL_R8, GL_RED, GL_UNSIGNED_BYTE};
    case Fmt::RG8: return {GL_RG8, GL_RG, GL_UNSIGNED_BYTE};
    case Fmt::RGBA8: return {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE};
    case Fmt::SRGBA8: return {GL_SRGB8_ALPHA8, GL_RGBA, GL_UNSIGNED_BYTE};
    case Fmt::RGB10A2: return {GL_RGB10_A2, GL_RGBA, GL_UNSIGNED_INT_2_10_10_10_REV};
    case Fmt::R16F: return {GL_R16F, GL_RED, GL_HALF_FLOAT};
    case Fmt::RG16F: return {GL_RG16F, GL_RG, GL_HALF_FLOAT};
    case Fmt::RGBA16F: return {GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT};
    case Fmt::RG11B10F:
      if (!gCaps.floatTargets) return info(Fmt::RGBA16F);
      return {GL_R11F_G11F_B10F, GL_RGB, GL_HALF_FLOAT};
    case Fmt::R32F: return {GL_R32F, GL_RED, GL_FLOAT};
    case Fmt::RGBA32F: return {GL_RGBA32F, GL_RGBA, GL_FLOAT};
    case Fmt::RGBA8UI: return {GL_RGBA8UI, GL_RGBA_INTEGER, GL_UNSIGNED_BYTE};
    case Fmt::Depth: return {GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT};
  }
  return {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE};
}

void initDevice() {
  GLint n = 0;
  glGetIntegerv(GL_NUM_EXTENSIONS, &n);
  bool es = strstr((const char*)glGetString(GL_VERSION), "OpenGL ES") != nullptr;
  gCaps.floatTargets = !es;
  for (int i = 0; i < n; i++) {
    const char* e = (const char*)glGetStringi(GL_EXTENSIONS, i);
    if (!e) continue;
    if (strstr(e, "color_buffer_float")) gCaps.floatTargets = true;
    if (strstr(e, "texture_filter_anisotropic")) glGetFloatv(0x84FF, &gCaps.maxAniso);
  }
  glGetIntegerv(GL_MAX_TEXTURE_SIZE, &gCaps.maxTexture);
  gCaps.renderer = (const char*)glGetString(GL_RENDERER);
  glGenVertexArrays(1, &gEmptyVao);
  glGenSamplers(1, &gRawSampler);
  glSamplerParameteri(gRawSampler, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glSamplerParameteri(gRawSampler, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glSamplerParameteri(gRawSampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glSamplerParameteri(gRawSampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glSamplerParameteri(gRawSampler, GL_TEXTURE_COMPARE_MODE, GL_NONE);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  while (glGetError() != GL_NO_ERROR) {}
}
GLuint samplerRaw() { return gRawSampler; }

int mipCount(int w, int h) { int n = 1; for (int s = std::max(w, h); s > 1; s >>= 1) n++; return n; }

static void params(Texture& t, unsigned f) {
  GLenum tg = t.target;
  bool nearest = f & Nearest || t.fmt == Fmt::RGBA8UI || t.fmt == Fmt::R32F || t.fmt == Fmt::RGBA32F || (t.fmt == Fmt::Depth && !(f & Compare));
  GLint mag = nearest ? GL_NEAREST : GL_LINEAR;
  GLint min = f & Mips ? (nearest ? GL_NEAREST_MIPMAP_NEAREST : GL_LINEAR_MIPMAP_LINEAR) : mag;
  GLint wrap = f & Repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE;
  glTexParameteri(tg, GL_TEXTURE_MIN_FILTER, min);
  glTexParameteri(tg, GL_TEXTURE_MAG_FILTER, mag);
  glTexParameteri(tg, GL_TEXTURE_WRAP_S, wrap);
  glTexParameteri(tg, GL_TEXTURE_WRAP_T, wrap);
  if (tg == GL_TEXTURE_3D || tg == GL_TEXTURE_CUBE_MAP) glTexParameteri(tg, GL_TEXTURE_WRAP_R, wrap);
  glTexParameteri(tg, GL_TEXTURE_MAX_LEVEL, t.levels - 1);
  if (f & Compare) {
    glTexParameteri(tg, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(tg, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
  }
  if (f & Aniso && gCaps.maxAniso > 1) glTexParameterf(tg, GL_TEXTURE_MAX_ANISOTROPY_EXT, std::min(8.f, gCaps.maxAniso));
}
static Texture begin(GLenum target, int w, int h, int layers, Fmt f, unsigned flags) {
  Texture t;
  t.target = target; t.w = w; t.h = h; t.layers = layers; t.fmt = f;
  t.levels = flags & Mips ? mipCount(w, h) : 1;
  glGenTextures(1, &t.id);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(target, t.id);
  return t;
}
Texture texture2D(int w, int h, Fmt f, unsigned flags, const void* data) {
  Texture t = begin(GL_TEXTURE_2D, w, h, 1, f, flags);
  FmtInfo i = info(f);
  for (int l = 0; l < t.levels; l++)
    glTexImage2D(GL_TEXTURE_2D, l, i.internal, std::max(1, w >> l), std::max(1, h >> l), 0, i.format, i.type, l == 0 ? data : nullptr);
  params(t, flags);
  if (data && t.levels > 1) glGenerateMipmap(GL_TEXTURE_2D);
  return t;
}
static Texture layered(GLenum tg, int w, int h, int d, Fmt f, unsigned flags) {
  Texture t = begin(tg, w, h, d, f, flags);
  FmtInfo i = info(f);
  for (int l = 0; l < t.levels; l++)
    glTexImage3D(tg, l, i.internal, std::max(1, w >> l), std::max(1, h >> l), tg == GL_TEXTURE_3D ? std::max(1, d >> l) : d, 0, i.format, i.type, nullptr);
  params(t, flags);
  return t;
}
Texture textureArray(int w, int h, int layers, Fmt f, unsigned flags) { return layered(GL_TEXTURE_2D_ARRAY, w, h, layers, f, flags); }
Texture texture3D(int w, int h, int d, Fmt f, unsigned flags) { return layered(GL_TEXTURE_3D, w, h, d, f, flags); }
Texture textureCube(int size, Fmt f, unsigned flags) {
  Texture t = begin(GL_TEXTURE_CUBE_MAP, size, size, 6, f, flags);
  FmtInfo i = info(f);
  for (int l = 0; l < t.levels; l++)
    for (int s = 0; s < 6; s++)
      glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + s, l, i.internal, std::max(1, size >> l), std::max(1, size >> l), 0, i.format, i.type, nullptr);
  params(t, flags);
  return t;
}
void upload(const Texture& t, int x, int y, int w, int h, const void* data) {
  FmtInfo i = info(t.fmt);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(t.target, t.id);
  glTexSubImage2D(t.target, 0, x, y, w, h, i.format, i.type, data);
}
void generateMips(const Texture& t) {
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(t.target, t.id);
  glGenerateMipmap(t.target);
}
void destroy(Texture& t) { if (t.id) glDeleteTextures(1, &t.id); t = {}; }

static void attach(GLenum point, const Attach& a) {
  const Texture& t = *a.tex;
  if (t.target == GL_TEXTURE_2D) glFramebufferTexture2D(GL_FRAMEBUFFER, point, GL_TEXTURE_2D, t.id, a.level);
  else if (t.target == GL_TEXTURE_CUBE_MAP) glFramebufferTexture2D(GL_FRAMEBUFFER, point, GL_TEXTURE_CUBE_MAP_POSITIVE_X + a.layer, t.id, a.level);
  else glFramebufferTextureLayer(GL_FRAMEBUFFER, point, t.id, a.level, std::max(0, a.layer));
}
Target target(std::initializer_list<Attach> colors, Attach depth) {
  Target t;
  glGenFramebuffers(1, &t.fbo);
  glBindFramebuffer(GL_FRAMEBUFFER, t.fbo);
  GLenum bufs[8];
  int n = 0;
  for (auto& c : colors) {
    attach(GL_COLOR_ATTACHMENT0 + n, c);
    bufs[n] = GL_COLOR_ATTACHMENT0 + n;
    n++;
    t.w = std::max(1, c.tex->w >> c.level);
    t.h = std::max(1, c.tex->h >> c.level);
  }
  if (depth.tex) {
    attach(GL_DEPTH_ATTACHMENT, depth);
    if (!n) { t.w = depth.tex->w; t.h = depth.tex->h; }
  }
  if (n) glDrawBuffers(n, bufs);
  else { GLenum none = GL_NONE; glDrawBuffers(1, &none); glReadBuffer(GL_NONE); }
  GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
  if (st != GL_FRAMEBUFFER_COMPLETE) logError("Render target incomplete (0x%x, %dx%d)", st, t.w, t.h);
  return t;
}
void Target::bind() const {
  glBindFramebuffer(GL_FRAMEBUFFER, fbo);
  glViewport(0, 0, w, h);
}
void destroy(Target& t) { if (t.fbo) glDeleteFramebuffers(1, &t.fbo); t = {}; }
void setBackbuffer(GLuint fbo) { gBackbuffer = fbo; }
void bindBackbuffer(int w, int h) {
  glBindFramebuffer(GL_FRAMEBUFFER, gBackbuffer);
  glViewport(0, 0, w, h);
}

// ---------------------------------------------------------------- shaders
static std::string readShader(const std::string& name, int depth = 0) {
  size_t n = 0;
  const unsigned char* d = zinoEmbedded(name.c_str(), &n);
  if (!d) { logError("Missing shader file %s", name.c_str()); return ""; }
  std::string src((const char*)d, n), out;
  size_t p = 0;
  while (p < src.size()) {
    size_t e = src.find('\n', p);
    if (e == std::string::npos) e = src.size();
    std::string line = src.substr(p, e - p);
    p = e + 1;
    if (line.rfind("#include", 0) == 0 && depth < 8) {
      size_t a = line.find('"'), b = line.rfind('"');
      out += readShader(line.substr(a + 1, b - a - 1), depth + 1);
    } else out += line + "\n";
  }
  return out;
}
static GLuint compile(GLenum stage, const std::string& src, std::string& err) {
  GLuint s = glCreateShader(stage);
  const char* p = src.c_str();
  glShaderSource(s, 1, &p, nullptr);
  glCompileShader(s);
  GLint ok = 0;
  glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[4096] = "";
    glGetShaderInfoLog(s, sizeof log, nullptr, log);
    err = log;
    glDeleteShader(s);
    return 0;
  }
  return s;
}
Shader loadShader(const char* file, const std::string& defines, const std::string& inject) {
#ifdef __EMSCRIPTEN__
  const bool es = true;
#else
  const bool es = strstr((const char*)glGetString(GL_VERSION), "OpenGL ES") != nullptr;
#endif
  std::string head = es ? "#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\nprecision highp sampler3D;\n"
                          "precision highp samplerCube;\nprecision highp sampler2DArray;\nprecision highp sampler2DArrayShadow;\nprecision highp usampler2D;\n"
                        : "#version 410 core\n";
  for (size_t p = 0; p < defines.size();) {
    size_t e = defines.find(' ', p);
    if (e == std::string::npos) e = defines.size();
    std::string d = defines.substr(p, e - p);
    p = e + 1;
    if (d.empty()) continue;
    size_t q = d.find('=');
    head += "#define " + (q == std::string::npos ? d + " 1" : d.substr(0, q) + " " + d.substr(q + 1)) + "\n";
  }
  std::string body = readShader(file);
  size_t at = body.find("//@INJECT");
  if (at != std::string::npos) body.replace(at, 9, inject);
  Shader s;
  GLuint v = compile(GL_VERTEX_SHADER, head + "#define VERT 1\n" + body, s.error);
  GLuint f = v ? compile(GL_FRAGMENT_SHADER, head + "#define FRAG 1\n" + body, s.error) : 0;
  if (v && f) {
    s.prog = glCreateProgram();
    glAttachShader(s.prog, v);
    glAttachShader(s.prog, f);
    static const char* attrs[] = {"aPos", "aNormal", "aUV", "aColor", "aJoints", "aWeights", "aI0", "aI1", "aI2", "aI3"};
    for (int i = 0; i < 10; i++) glBindAttribLocation(s.prog, i, attrs[i]);
    glLinkProgram(s.prog);
    GLint ok = 0;
    glGetProgramiv(s.prog, GL_LINK_STATUS, &ok);
    if (!ok) {
      char log[4096] = "";
      glGetProgramInfoLog(s.prog, sizeof log, nullptr, log);
      s.error = log;
      glDeleteProgram(s.prog);
      s.prog = 0;
    } else {
      GLuint b = glGetUniformBlockIndex(s.prog, "Frame");
      if (b != GL_INVALID_INDEX) glUniformBlockBinding(s.prog, b, 0);
    }
  }
  if (v) glDeleteShader(v);
  if (f) glDeleteShader(f);
  if (!s.prog && inject.empty()) logError("Shader %s [%s] failed:\n%s", file, defines.c_str(), s.error.c_str());
  return s;
}
GLint Shader::loc(const char* n) const {
  auto it = locs_.find(n);
  if (it != locs_.end()) return it->second;
  return locs_[n] = glGetUniformLocation(prog, n);
}
void Shader::tex(const char* n, int unit, const Texture& t, GLuint sampler) const {
  GLint l = loc(n);
  if (l < 0) return;
  glActiveTexture(GL_TEXTURE0 + unit);
  glBindTexture(t.target, t.id);
  glBindSampler(unit, sampler);
  glUniform1i(l, unit);
}
void destroy(Shader& s) { if (s.prog) glDeleteProgram(s.prog); s = {}; }

// ---------------------------------------------------------------- geometry
MeshBuffer meshBuffer(const std::vector<Vertex>& v, const std::vector<uint32_t>& idx, const std::vector<SkinVertex>* skin) {
  MeshBuffer m;
  m.count = int(idx.size());
  glGenVertexArrays(1, &m.vao);
  glBindVertexArray(m.vao);
  glGenBuffers(1, &m.vbo);
  glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
  glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(v.size() * sizeof(Vertex)), v.data(), GL_STATIC_DRAW);
  auto attr = [](int i, int n, GLenum type, bool norm, size_t stride, size_t off) {
    glEnableVertexAttribArray(i);
    glVertexAttribPointer(i, n, type, norm, GLsizei(stride), (void*)off);
  };
  attr(0, 3, GL_FLOAT, false, sizeof(Vertex), offsetof(Vertex, pos));
  attr(1, 3, GL_FLOAT, false, sizeof(Vertex), offsetof(Vertex, nrm));
  attr(2, 2, GL_FLOAT, false, sizeof(Vertex), offsetof(Vertex, uv));
  attr(3, 4, GL_UNSIGNED_BYTE, true, sizeof(Vertex), offsetof(Vertex, color));
  if (skin && !skin->empty()) {
    glGenBuffers(1, &m.sbo);
    glBindBuffer(GL_ARRAY_BUFFER, m.sbo);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(skin->size() * sizeof(SkinVertex)), skin->data(), GL_STATIC_DRAW);
    attr(4, 4, GL_UNSIGNED_BYTE, false, sizeof(SkinVertex), 0);
    attr(5, 4, GL_UNSIGNED_BYTE, true, sizeof(SkinVertex), 4);
  }
  glGenBuffers(1, &m.ibo);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.ibo);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(idx.size() * 4), idx.data(), GL_STATIC_DRAW);
  glBindVertexArray(0);
  return m;
}
void MeshBuffer::draw(int n, int first, int indices) const {
  glBindVertexArray(vao);
  glDrawElementsInstanced(GL_TRIANGLES, indices, GL_UNSIGNED_INT, reinterpret_cast<const void*>(size_t(first) * 4), n);
}
void destroy(MeshBuffer& m) {
  if (m.vao) glDeleteVertexArrays(1, &m.vao);
  for (GLuint b : {m.vbo, m.ibo, m.sbo}) if (b) glDeleteBuffers(1, &b);
  m = {};
}
GLuint emptyVao() { return gEmptyVao; }
void fullscreen() {
  glBindVertexArray(gEmptyVao);
  glDrawArrays(GL_TRIANGLES, 0, 3);
}
void depthState(bool test, bool write, GLenum func) {
  if (test) glEnable(GL_DEPTH_TEST); else glDisable(GL_DEPTH_TEST);
  glDepthMask(write);
  glDepthFunc(func);
}
void blendState(Blend b) {
  if (b == Blend::Off) { glDisable(GL_BLEND); return; }
  glEnable(GL_BLEND);
  if (b == Blend::Alpha) glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
  else if (b == Blend::Add) glBlendFunc(GL_ONE, GL_ONE);
  else glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
}
void cullState(int m) {
  if (!m) { glDisable(GL_CULL_FACE); return; }
  glEnable(GL_CULL_FACE);
  glCullFace(m == 1 ? GL_BACK : GL_FRONT);
}
}  // namespace zino::gfx
