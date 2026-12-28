// GPU grass: every blade is generated in the vertex shader from its instance number, no vertex buffers.
#include "common.glsl"
VARY vec3 vN;
VARY vec3 vC;
VARY float vT;
VARY vec4 vCur;
VARY vec4 vPrev;
VARY vec3 vW;
#ifdef VERT
uniform highp sampler2D uHeight;  // rgba: height, normal.xz, grass amount
uniform vec4 uField;    // origin xz, size xz of the height texture
uniform vec4 uRing;     // cell size, blades per side, blade height, blade width
uniform vec4 uBand;     // inner radius, outer radius, fade
uniform vec3 uTintA, uTintB;
uniform float uFieldY;
uniform mat4 uShadowVP;
vec4 field(vec2 xz) {
  vec2 p = (xz - uField.xy) / uField.zw * vec2(textureSize(uHeight, 0) - 1);
  ivec2 i = ivec2(floor(p)), m = textureSize(uHeight, 0) - 1;
  vec2 f = p - vec2(i);
  if (i.x < 0 || i.y < 0 || i.x >= m.x || i.y >= m.y) return vec4(0.0);
  return mix(mix(texelFetch(uHeight, i, 0), texelFetch(uHeight, i + ivec2(1, 0), 0), f.x), mix(texelFetch(uHeight, i + ivec2(0, 1), 0), texelFetch(uHeight, i + ivec2(1, 1), 0), f.x), f.y);
}
float gust(vec2 p, float t) { return sin(dot(p, uWind.xy) * 0.35 - t * uWind.w * 1.4) * 0.5 + sin(dot(p, uWind.yx) * 0.9 + p.x * 0.3 - t * uWind.w * 2.3) * 0.28 + 0.45; }
vec3 bend(vec3 base, vec2 face, vec2 h, float H, float t, float T) {
  float w = gust(base.xz, T) * uWind.z;
  vec2 lean = face * (0.18 + 0.35 * h.y) + uWind.xy * w * 0.75;
  float k = t * t;
  return base + vec3(lean.x * k, t * (1.0 - 0.28 * dot(lean, lean) * t), lean.y * k) * H;
}
void main() {
  int side = int(uRing.y), id = gl_InstanceID;
  vec2 cell = floor(uCamPos.xz / uRing.x) + vec2(float(id % side), float(id / side)) - float(side / 2);
  vec2 h = hash22(mod(cell, 4096.0) + 0.5), xz = (cell + h) * uRing.x;
  float d = length(xz - uCamPos.xz);
  gl_Position = vec4(2.0, 2.0, 2.0, 1.0);
  vN = vec3(0.0, 1.0, 0.0); vC = vec3(0.0); vT = 0.0; vCur = vec4(1.0); vPrev = vec4(1.0); vW = vec3(0.0);
  if (d < uBand.x + h.x * uBand.z || d > uBand.y - h.x * uBand.z) return;
  vec4 f = field(xz);
  float patchy = vnoise(vec3(xz * 0.14, 3.0));
  if (f.a * (0.55 + 0.6 * patchy) < h.y) return;
  vec3 base = vec3(xz.x, f.x + uFieldY, xz.y);
  vec4 cp = uViewProj * vec4(base + vec3(0.0, 0.3, 0.0), 1.0);
  if (cp.w < -1.0 || abs(cp.x) > cp.w * 1.15 + 1.0) return;
  // 7 vertices per blade: three pairs and a tip
  int v = gl_VertexID; float lv = float(v / 2) / 3.0, sd = v == 6 ? 0.0 : (v & 1) == 0 ? -1.0 : 1.0;
  float ang = h.x * 6.2831 + h.y * 13.0, H = uRing.z * (0.55 + 0.75 * patchy) * (0.7 + 0.6 * h.x) * mix(0.5, 1.0, f.a);
  vec2 face = vec2(cos(ang), sin(ang)), sideV = vec2(-face.y, face.x);
  float width = uRing.w * (1.0 - lv * lv) * (0.8 + 0.4 * h.y);
  vec3 p = bend(base, face, h, H, lv, uCamPos.w) + vec3(sideV.x, 0.0, sideV.y) * sd * width;
  vec3 q = bend(base, face, h, H, lv, uCamPos.w - uMisc.y) + vec3(sideV.x, 0.0, sideV.y) * sd * width;
  vec3 up = normalize(vec3(f.y, sqrt(max(0.0, 1.0 - dot(f.yz, f.yz))), f.z));
  vN = normalize(up * 1.5 + vec3(face.x, 0.0, face.y) * 0.45 + vec3(sideV.x, 0.0, sideV.y) * sd * 0.35);
  vC = mix(uTintA, uTintB, saturate(patchy * 0.8 + h.x * 0.45)) * mix(0.55, 1.45, lv);
  vT = lv; vW = p;
  vCur = uViewProjNJ * vec4(p, 1.0); vPrev = uPrevViewProj * vec4(q, 1.0);
  gl_Position = uViewProj * vec4(p, 1.0);
}
#else
layout(location = 0) out vec4 oG0;
layout(location = 1) out vec4 oG1;
layout(location = 2) out vec4 oG2;
layout(location = 3) out vec4 oG3;
void main() {
  oG0 = vec4(sqrt(saturate(vC)), floor(mix(5.0, 15.0, vT) + 0.5) / 255.0);
  oG1 = vec4(octEncode(normalize(vN)), 0.62, 2.0 / 3.0);
  oG2 = vec4(0.0);
  oG3 = vec4((vCur.xy / vCur.w - vPrev.xy / vPrev.w) * 0.5, 0.0, 0.0);
}
#endif
