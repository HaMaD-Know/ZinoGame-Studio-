// Shared by every shader: per-frame data and small helpers.
#ifdef VERT
#define VARY out
#else
#define VARY in
#endif
#define PI 3.14159265359

layout(std140) uniform Frame {
  mat4 uView, uProj, uViewProj, uInvViewProj, uViewProjNJ, uPrevViewProj;
  mat4 uCascade[4];
  mat4 uLocalShadow[8];
  vec4 uCamPos;        // xyz, w = time in seconds
  vec4 uSunDir;        // xyz towards the main light, w = shadow softness
  vec4 uSunColor;      // light arriving at the ground, w = sky brightness
  vec4 uCascadeSplit;  // far distance of each cascade
  vec4 uCascadeTexel;  // world size of one shadow texel per cascade
  vec4 uScreen;        // render width, height, 1/width, 1/height
  vec4 uJitter;        // sub-pixel offset: current xy, previous zw (ndc)
  vec4 uFog;           // density, height falloff, base height, sun scattering
  vec4 uFogColor;      // tint, w = max distance of the volumetric march
  vec4 uZ;             // near, far, cluster scale, cluster bias
  vec4 uMisc;          // frame index, dt, light count, cascade count
  vec4 uWind;          // direction xz, strength, gust speed
  vec4 uSkyA;          // real sun direction, w = star brightness
  vec4 uSkyB;          // cloud cover, cloud density, cloud blend, cloud shadow strength
  vec4 uGround;        // average ground colour for bounce light, w = ambient strength
  vec4 uWaterInfo;     // water level at the camera, underwater flag, 0, 0
  vec4 uUnderwater;    // rgb tint
};

float saturate(float x) { return clamp(x, 0.0, 1.0); }
vec3 saturate(vec3 x) { return clamp(x, 0.0, 1.0); }
float sq(float x) { return x * x; }
float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
float maxc(vec3 c) { return max(c.r, max(c.g, c.b)); }

vec2 octEncode(vec3 n) {
  n /= abs(n.x) + abs(n.y) + abs(n.z);
  vec2 s = vec2(n.x >= 0.0 ? 1.0 : -1.0, n.y >= 0.0 ? 1.0 : -1.0);
  vec2 e = n.z >= 0.0 ? n.xy : (1.0 - abs(n.yx)) * s;
  return e * 0.5 + 0.5;
}
vec3 octDecode(vec2 e) {
  e = e * 2.0 - 1.0;
  vec3 n = vec3(e, 1.0 - abs(e.x) - abs(e.y));
  float t = saturate(-n.z);
  n.xy += vec2(n.x >= 0.0 ? -t : t, n.y >= 0.0 ? -t : t);
  return normalize(n);
}
float linearZ(float d) {  // view distance along the camera axis from a depth buffer value
  float z = d * 2.0 - 1.0;
  return 2.0 * uZ.x * uZ.y / (uZ.y + uZ.x - z * (uZ.y - uZ.x));
}
vec3 worldFromDepth(vec2 uv, float d) {
  vec4 p = uInvViewProj * vec4(vec3(uv, d) * 2.0 - 1.0, 1.0);
  return p.xyz / p.w;
}
float hash12(vec2 p) {
  vec3 q = fract(vec3(p.xyx) * 0.1031);
  q += dot(q, q.yzx + 33.33);
  return fract((q.x + q.y) * q.z);
}
vec2 hash22(vec2 p) {
  vec3 q = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973));
  q += dot(q, q.yzx + 33.33);
  return fract((q.xx + q.yz) * q.zy);
}
vec3 hash33(vec3 p) {
  p = fract(p * vec3(0.1031, 0.1030, 0.0973));
  p += dot(p, p.yxz + 33.33);
  return fract((p.xxy + p.yxx) * p.zyx);
}
float ign(vec2 px) {  // interleaved gradient noise, animated so TAA averages it out
  px += 5.588238 * mod(uMisc.x, 64.0);
  return fract(52.9829189 * fract(dot(px, vec2(0.06711056, 0.00583715))));
}
float vnoise(vec3 p) {
  vec3 i = floor(p), f = fract(p);
  f = f * f * (3.0 - 2.0 * f);
  vec2 e = vec2(0.0, 1.0);
  return mix(mix(mix(hash33(i).x, hash33(i + e.yxx).x, f.x), mix(hash33(i + e.xyx).x, hash33(i + e.yyx).x, f.x), f.y),
             mix(mix(hash33(i + e.xxy).x, hash33(i + e.yxy).x, f.x), mix(hash33(i + e.xyy).x, hash33(i + e.yyy).x, f.x), f.y), f.z);
}
float fbm(vec3 p) {
  float s = 0.0, a = 0.5;
  for (int i = 0; i < 4; i++) { s += a * vnoise(p); p = p * 2.03 + 17.0; a *= 0.5; }
  return s;
}
// Direction <-> cloud dome texture coordinates (upper hemisphere)
vec2 domeUV(vec3 d) { return d.xz / (1.0 + max(d.y, 0.0)) * 0.49 + 0.5; }
vec3 domeDir(vec2 uv) {
  vec2 p = (uv - 0.5) / 0.49;
  float r2 = dot(p, p);
  return vec3(2.0 * p.x, 1.0 - r2, 2.0 * p.y) / (1.0 + r2);
}
