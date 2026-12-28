// Volumetric clouds. NOISE bakes the tiling 3D density noise; otherwise ray-marches a strip of the cloud dome.
#include "common.glsl"
#include "fullscreen.glsl"
#ifdef FRAG
out vec4 oCol;
#ifdef NOISE
uniform float uSlice;
vec3 hp(vec3 p, float per) { return hash33(mod(p, per) + 1.7); }
float worley(vec3 p, float per) {
  p *= per; vec3 i = floor(p), f = p - i; float d = 1.0;
  for (int z = -1; z <= 1; z++) for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) { vec3 g = vec3(float(x), float(y), float(z)), r = g + hp(i + g, per) - f; d = min(d, dot(r, r)); }
  return 1.0 - sqrt(d);
}
float perlin(vec3 p, float per) {
  p *= per; vec3 i = floor(p), f = p - i, u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0); float r[8];
  for (int k = 0; k < 8; k++) { vec3 o = vec3(float(k & 1), float((k >> 1) & 1), float(k >> 2)); r[k] = dot(normalize(hp(i + o, per) * 2.0 - 1.0 + 1e-4), f - o); }
  return mix(mix(mix(r[0], r[1], u.x), mix(r[2], r[3], u.x), u.y), mix(mix(r[4], r[5], u.x), mix(r[6], r[7], u.x), u.y), u.z);
}
void main() {
  vec3 p = vec3(vUV, uSlice);
  float pf = 0.0, a = 0.6, per = 4.0;
  for (int i = 0; i < 4; i++) { pf += a * perlin(p, per); per *= 2.0; a *= 0.5; }
  pf = saturate(pf * 0.9 + 0.5);
  float w1 = worley(p, 4.0) * 0.625 + worley(p, 8.0) * 0.25 + worley(p, 16.0) * 0.125, w2 = worley(p, 8.0) * 0.625 + worley(p, 16.0) * 0.25 + worley(p, 32.0) * 0.125;
  oCol = vec4(saturate(mix(pf, 1.0, w1 * 0.55) * 1.25 - 0.32), w1, w2, pf);
}
#else
#include "sky.glsl"
uniform highp sampler3D uNoise3;
uniform sampler2D uSkyView;
uniform vec3 uLightCol;
uniform float uSeedTime;
#define C_LO 1.4
#define C_HI 3.6
float density(vec3 p, bool detail) {  // p in km, y = height above ground
  float h = (p.y - C_LO) / (C_HI - C_LO);
  if (h < 0.0 || h > 1.0) return 0.0;
  vec3 q = p + vec3(uWind.x, 0.0, uWind.y) * uSeedTime * 0.012;
  vec4 n = textureLod(uNoise3, q * vec3(0.105, 0.16, 0.105), 0.0);
  float cover = textureLod(uNoise3, vec3(q.xz * 0.021, 0.61), 0.0).a;
  float type = smoothstep(0.0, 0.12, h) * smoothstep(1.0, 0.35, h);
  float d = n.r * type - (1.0 - uSkyB.x * (0.55 + 0.9 * cover));
  if (d <= 0.0) return 0.0;
  if (detail) { float w = textureLod(uNoise3, q * 0.62, 0.0).b; d -= (1.0 - w) * 0.20 * (1.0 - saturate(d * 2.0)); }
  return max(d, 0.0) * uSkyB.y * 26.0;
}
void main() {
  vec2 e = abs(vUV - 0.5);
  if (dot(e, e) > 0.2501) { oCol = vec4(0.0, 0.0, 0.0, 1.0); return; }
  vec3 d = domeDir(vUV);
  d.y = max(d.y, 0.015); d = normalize(d);
  vec3 o = vec3(0.0, R_GROUND + 0.05, 0.0);
  float t0 = raySphere(o, d, R_GROUND + C_LO).y, t1 = raySphere(o, d, R_GROUND + C_HI).y;
  float len = min(t1 - t0, 14.0);
  const int N = 64;
  float dt = len / float(N), t = t0 + dt * (0.25 + 0.5 * fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))))), T = 1.0, c = dot(d, uSunDir.xyz);
  vec3 col = vec3(0.0), amb = textureLod(uSkyView, skyUV(vec3(0.0, 1.0, 0.0)), 0.0).rgb * uSunColor.w, hor = textureLod(uSkyView, skyUV(normalize(vec3(d.x, 0.12, d.z))), 0.0).rgb * uSunColor.w;
  float ph = mix(phaseM(c, 0.75), phaseM(c, -0.2), 0.45), first = -1.0;
  for (int i = 0; i < N && T > 0.01; i++, t += dt) {
    vec3 w = o + d * t; float hgt = length(w) - R_GROUND; vec3 p = vec3(w.x, hgt, w.z);
    float s = density(p, true);
    if (s <= 0.0) continue;
    if (first < 0.0) first = t;
    float od = 0.0, ls = 0.07;
    vec3 lp = p;
    for (int k = 0; k < 6; k++) { lp += uSunDir.xyz * ls; od += density(lp, k < 3) * ls; ls *= 1.5; }
    float beer = exp(-od * 1.1) * 0.8 + exp(-od * 0.22) * 0.2, powder = 1.0 - exp(-s * 0.35 - od * 1.5), h = (hgt - C_LO) / (C_HI - C_LO);
    vec3 L = uLightCol * beer * mix(1.0, powder * 1.6, 0.55) * (ph + 0.055) * 2.6 + mix(hor * 0.45, amb * 1.5 + hor * 0.35, h);
    float st = exp(-s * dt);
    col += T * L * (1.0 - st); T *= st;
  }
  if (first > 0.0) { float far = 1.0 - exp(-first * 0.028); col = mix(col, hor * (1.0 - T), far); }  // distant clouds melt into the haze
  oCol = vec4(col, T);
}
#endif
#endif
