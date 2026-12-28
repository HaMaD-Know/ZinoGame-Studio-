// Photo mode: follows light along whole paths, bounce by bounce. PASS 0 draws one sample per pixel, PASS 1 averages samples.
#include "common.glsl"
#include "fullscreen.glsl"
#ifdef FRAG
out vec4 oColor;
#if PASS == 1
uniform sampler2D uColor, uOld;
uniform float uCount;
uniform vec2 uRows;  // the rows that have a new sample in this frame
void main() {
  vec3 c = texelFetch(uColor, ivec2(gl_FragCoord.xy), 0).rgb, old = texelFetch(uOld, ivec2(gl_FragCoord.xy), 0).rgb;
  if (any(isnan(c)) || any(isinf(c))) c = vec3(0.0);
  float y = gl_FragCoord.y;
  oColor = vec4(uCount < 0.5 ? (y < uRows.x ? old : c) : y > uRows.x && y < uRows.y ? mix(old, c, 1.0 / (uCount + 1.0)) : old, 1.0);
}
#else
#define RAY_STEPS 900
#include "lighting.glsl"
#include "rays.glsl"
uniform sampler2D uG0, uG1, uG2, uDepth;
uniform float uSample;
uint seed;
float rnd() {
  seed = seed * 747796405u + 2891336453u;
  uint w = ((seed >> ((seed >> 28) + 4u)) ^ seed) * 277803737u;
  return float(((w >> 22) ^ w) >> 8) / 16777216.0;
}
void main() {
  float dep = textureLod(uDepth, vUV, 0.0).r;
  if (dep >= 1.0) discard;
  vec4 g0 = textureLod(uG0, vUV, 0.0), g1 = textureLod(uG1, vUV, 0.0);
  float pk = floor(g0.a * 255.0 + 0.5);
  seed = uint(gl_FragCoord.x) * 1973u + uint(gl_FragCoord.y) * 9277u;
  rnd(); rnd();
  // the first bounce matters most, so its numbers fill their range evenly from sample to sample
  vec4 e = fract(vec4(rnd(), rnd(), rnd(), rnd()) + uSample * vec4(0.8566749, 0.7338919, 0.6287067, 0.5385973));
  float eg = fract(rnd() + uSample * 0.4613970), el = fract(rnd() + uSample * 0.6180340);
  seed += uint(uSample) * 26699u + 1u;
  rnd();
  Surf s;
  s.pos = worldFromDepth(vUV, dep);
  s.N = octDecode(g1.xy);
  s.albedo = g0.rgb * g0.rgb;
  s.metallic = floor(pk / 16.0) / 15.0;
  s.rough = max(g1.b, 0.04);
  s.ao = 1.0;
  s.model = int(g1.a * 3.0 + 0.5);
  s.emissive = textureLod(uG2, vUV, 0.0).rgb;
  vec3 V = normalize(uCamPos.xyz - s.pos), T = vec3(1.0), sum = s.emissive;
  s.pos += s.N * linearZ(dep) * 0.0008;
  float sun = max(uSunDir.w, 0.05) * 0.07;
  for (int b = 0; b < BOUNCES; b++) {
    sum += T * min(rayDirect(s, V, b == 0 ? vec4(e.zw, eg, rnd()) : vec4(rnd(), rnd(), rnd(), rnd()), sun, true), vec3(b == 0 ? 400.0 : 20.0));
    if (b == BOUNCES - 1) break;
    // go on along a mirrored or a scattered direction, by how much light each carries
    float nv = saturate(dot(s.N, V)), fc = s.model == MODEL_CLEARCOAT ? 0.04 + 0.96 * pow(1.0 - nv, 5.0) : 0.0;
    vec2 ab = envBRDF(s.rough, nv);
    vec3 spec = mix(vec3(0.04), s.albedo, s.metallic) * ab.x + ab.y, kd = s.albedo * (1.0 - s.metallic);
    if (s.model >= MODEL_FOLIAGE) spec = vec3(0.0);
    float lit = b == 0 ? uGround.w : 1.0, ps = maxc(spec), pd = maxc(kd), rough = s.rough;
    vec2 to = b == 0 ? e.xy : vec2(rnd(), rnd());
    if (rnd() < fc) { rough = 0.05; ps = 1.0; pd = 0.0; spec = vec3(1.0); }
    float p = ps + pd > 0.0 ? clamp(ps / (ps + pd), pd > 0.0 ? 0.1 : 1.0, ps > 0.0 ? 0.9 : 0.0) : 0.0;
    bool mirror = (b == 0 ? el : rnd()) < p;
    vec3 d;
    if (mirror) { d = rayGlossyDir(s.N, V, rough, to); T *= spec / p; }
    else { d = rayDiffuseDir(s.N, to); if (s.model == MODEL_FOLIAGE && rnd() < 0.35) d = -d; T *= kd / (1.0 - p); }
    T *= lit;
    float keep = min(maxc(T), 1.0);
    if (keep < 0.003 || (b > 1 && rnd() > keep)) break;
    if (b > 1) T /= keep;
    vec3 o = s.pos + s.N * (dot(d, s.N) > 0.0 ? 0.012 : -0.012) + (s.model == MODEL_FOLIAGE ? d * 0.1 : vec3(0.0));
    RayHit h;
    if (!rayTrace(o, d, 2000.0, RAY_NEAREST, h)) { sum += T * textureLod(uEnv, d, mirror ? rough * 2.0 : 2.0).rgb; break; }
    s = raySurface(h, o, d);
    if (s.model == MODEL_TOON) s.model = MODEL_STANDARD;
    V = -d;
    if (mirror || s.ao > 0.5) sum += min(T * s.emissive, vec3(40.0));
  }
  oColor = vec4(min(sum, vec3(500.0)), 1.0);
}
#endif
#endif
