// Sky behind everything. PASS 0: screen, 1: cube map face, 2: diffuse irradiance, 3: glossy prefilter.
#include "common.glsl"
#include "fullscreen.glsl"
#ifdef FRAG
out vec4 oCol;
uniform int uFace;
uniform float uRough;
uniform samplerCube uSrc;
#if PASS < 2
#include "sky.glsl"
#include "skycolor.glsl"
#endif
vec3 faceDir(vec2 uv) {
  vec2 p = uv * 2.0 - 1.0;
  if (uFace == 0) return normalize(vec3(1.0, -p.y, -p.x));
  if (uFace == 1) return normalize(vec3(-1.0, -p.y, p.x));
  if (uFace == 2) return normalize(vec3(p.x, 1.0, p.y));
  if (uFace == 3) return normalize(vec3(p.x, -1.0, -p.y));
  if (uFace == 4) return normalize(vec3(p.x, -p.y, 1.0));
  return normalize(vec3(-p.x, -p.y, -1.0));
}
void main() {
#if PASS == 0
  vec4 a = uInvViewProj * vec4(vUV * 2.0 - 1.0, 1.0, 1.0);
  oCol = vec4(skyColor(normalize(a.xyz / a.w - uCamPos.xyz), 1.0), 1.0);
#elif PASS == 1
  oCol = vec4(min(skyColor(faceDir(vUV), 0.0), vec3(60.0)), 1.0);
#else
  vec3 N = faceDir(vUV), up = abs(N.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0), T = normalize(cross(up, N)), B = cross(N, T), s = vec3(0.0);
  float w = 0.0, size = float(textureSize(uSrc, 0).x);
  const int COUNT = 48;
  for (int i = 0; i < COUNT; i++) {
    float u = (float(i) + 0.5) / float(COUNT), ph = float(i) * 2.39996323;
#if PASS == 2
    float ct = sqrt(1.0 - u), st = sqrt(u);
    vec3 L = T * cos(ph) * st + B * sin(ph) * st + N * ct;
    s += textureLod(uSrc, L, 3.5).rgb; w += 1.0;
#else
    float a = uRough * uRough, ct = sqrt((1.0 - u) / (1.0 + (a * a - 1.0) * u)), st = sqrt(1.0 - ct * ct);
    vec3 H = T * cos(ph) * st + B * sin(ph) * st + N * ct, L = 2.0 * ct * H - N;
    float nl = dot(N, L);
    if (nl <= 0.0) continue;
    float dn = a * a / (PI * sq(ct * ct * (a * a - 1.0) + 1.0)), pdf = dn * 0.25, sa = 4.0 * PI / (6.0 * size * size);
    s += textureLod(uSrc, L, max(0.0, 0.5 * log2(1.0 / (float(COUNT) * pdf + 1e-4) / sa) + 0.5)).rgb * nl; w += nl;
#endif
  }
  oCol = vec4(s / max(w, 1e-4), 1.0);
#endif
}
#endif
