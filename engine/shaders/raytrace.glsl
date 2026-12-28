// Ray-traced reflections and bounced light for moving pictures, at half resolution.
// PASS 0 traces a ray of each kind per pixel, 1 adds it to the last frames, 2 smooths what noise is left.
#include "common.glsl"
#include "fullscreen.glsl"
#ifdef FRAG
layout(location = 0) out vec4 oLight;    // rgb bounced light, a = frames gathered
layout(location = 1) out vec4 oMirror;   // rgb reflection, a = frames gathered
#if PASS < 2
layout(location = 2) out vec4 oMeta;     // distance, normal, roughness
#endif

#if PASS == 0
#include "lighting.glsl"
#include "rays.glsl"
uniform sampler2D uDepth, uG1, uPrevColor;
uniform float uHasPrev;
vec3 shade(RayHit h, vec3 o, vec3 d, vec4 u, float limit, bool mirror) {
  Surf s = raySurface(h, o, d);
  if (!mirror && s.ao < 0.5) s.emissive = vec3(0.0);  // its lamp is counted already
  else if (uHasPrev > 0.5) {  // already on the screen? Then the last frame knows its colour, with every bounce so far
    vec4 c = uViewProj * vec4(s.pos, 1.0), p = uPrevViewProj * vec4(s.pos, 1.0);
    vec2 uv = c.xy / c.w * 0.5 + 0.5, pv = p.xy / p.w * 0.5 + 0.5;
    if (c.w > 0.0 && p.w > 0.0 && all(lessThan(abs(uv - 0.5), vec2(0.495))) && all(lessThan(abs(pv - 0.5), vec2(0.495)))) {
      float z = linearZ(textureLod(uDepth, uv, 0.0).r);
      if (abs(z - c.w) < 0.02 + 0.012 * c.w && dot(octDecode(textureLod(uG1, uv, 0.0).xy), s.N) > 0.3) return min(textureLod(uPrevColor, pv, 0.0).rgb, vec3(limit));
    }
  }
  if (s.model == MODEL_TOON) s.model = MODEL_STANDARD;
  vec3 V = -d, c = s.emissive + rayDirect(s, V, u, 0.0, RAY_LAMPS == 1);
  c += (s.albedo * (1.0 - s.metallic) * textureLod(uIrr, s.N, 0.0).rgb * 0.45 + mix(vec3(0.04), s.albedo, s.metallic) * envRadiance(reflect(d, s.N), max(s.rough, 0.3)) * 0.6) * uGround.w;
  return min(c, vec3(limit));
}
void main() {
  float dep = textureLod(uDepth, vUV, 0.0).r;
  oLight = oMirror = vec4(0.0);
  oMeta = vec4(uZ.y, 0.5, 0.5, 1.0);
  if (dep >= 1.0) return;
  vec4 g = textureLod(uG1, vUV, 0.0);
  vec3 P = worldFromDepth(vUV, dep), N = octDecode(g.xy), V = normalize(uCamPos.xyz - P);
  float z = linearZ(dep), rough = g.b;
  int model = int(g.a * 3.0 + 0.5);
  oMeta = vec4(z, g.xy, rough);
  vec3 o = P + N * (0.012 + z * 0.0015);
  // points that spread evenly over time, shifted at random per pixel
  vec2 px = gl_FragCoord.xy, r2 = vec2(0.75487766, 0.56984029) * uMisc.x;
  vec2 a = fract(hash22(px) + r2), b = fract(hash22(px + 51.7) + r2);
  vec4 u = vec4(hash22(px + uMisc.x * 1.37), hash22(px.yx + uMisc.x * 2.11 + 9.0));
  RayHit h;
  vec3 d = rayDiffuseDir(N, a);
  if (model == MODEL_FOLIAGE && u.w < 0.35) d = -d;
  oLight = vec4(rayTrace(model == MODEL_FOLIAGE ? P + d * 0.12 : o, d, 150.0, RAY_NEAREST, h) ? shade(h, o, d, u, 12.0, false) : textureLod(uEnv, d, 3.0).rgb, 1.0);
  if (model == MODEL_CLEARCOAT) rough = oMeta.w = min(rough, 0.08);
  if (rough < 0.62 && model < MODEL_FOLIAGE) {
    d = rayGlossyDir(N, V, rough, vec2(b.x, b.y * 0.92));
    oMirror = vec4(rayTrace(o, d, 400.0, RAY_NEAREST, h) ? shade(h, o, d, u.zwxy, 24.0, true) : textureLod(uEnv, d, rough * 3.0).rgb, 1.0);
  }
}

#elif PASS == 1
uniform sampler2D uLight, uMirror, uMeta, uLightOld, uMirrorOld, uMetaOld, uVelocity, uDepth;
uniform float uReset;
void main() {
  ivec2 px = ivec2(gl_FragCoord.xy), sz = textureSize(uLight, 0);
  vec4 l = texelFetch(uLight, px, 0), m = texelFetch(uMirror, px, 0), g = texelFetch(uMeta, px, 0);
  oMeta = g; oLight = l; oMirror = m;
  if (uReset > 0.5 || g.x >= uZ.y * 0.99) return;
  vec3 N = octDecode(g.yz);
  float zOld = (uPrevViewProj * vec4(worldFromDepth(vUV, textureLod(uDepth, vUV, 0.0).r), 1.0)).w;
  vec2 q = (vUV - textureLod(uVelocity, vUV, 0.0).rg) * vec2(sz) - 0.5, f = fract(q);
  ivec2 b = ivec2(floor(q));
  vec4 lo = vec4(0.0), mo = vec4(0.0);
  float w = 0.0;
  for (int i = 0; i < 4; i++) {
    ivec2 k = ivec2(i & 1, i >> 1), t = b + k;
    if (any(lessThan(t, ivec2(0))) || any(greaterThanEqual(t, sz))) continue;
    vec4 go = texelFetch(uMetaOld, t, 0);
    if (abs(go.x - zOld) > 0.02 + zOld * 0.06 || dot(octDecode(go.yz), N) < 0.75) continue;
    float s = (k.x == 1 ? f.x : 1.0 - f.x) * (k.y == 1 ? f.y : 1.0 - f.y) + 1e-4;
    lo += texelFetch(uLightOld, t, 0) * s; mo += texelFetch(uMirrorOld, t, 0) * s; w += s;
  }
  if (w < 0.01) return;
  lo /= w; mo /= w;
  float n = min(lo.a + 1.0, 32.0);
  oLight = vec4(mix(lo.rgb, l.rgb, 1.0 / n), n);
  if (m.a > 0.0) {  // reflections move differently from the surface they are on, so keep them near what is there now
    vec3 m1 = vec3(0.0), m2 = vec3(0.0);
    for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) { vec3 c = texelFetch(uMirror, clamp(px + ivec2(x, y), ivec2(0), sz - 1), 0).rgb; m1 += c; m2 += c * c; }
    m1 /= 9.0; m2 = sqrt(max(m2 / 9.0 - m1 * m1, 0.0));
    float wide = 1.0 + 3.0 * saturate(g.w * 3.0);
    vec3 old = clamp(mo.rgb, m1 - m2 * wide - 0.01, m1 + m2 * wide + 0.01);
    n = min(mo.a + 1.0, mix(5.0, 28.0, saturate(g.w * 2.5)));
    oMirror = vec4(mix(old, m.rgb, 1.0 / n), n);
  }
}

#else
uniform sampler2D uLight, uMirror, uMeta;
uniform int uStep;
vec3 viewPos(vec2 uv, float z) { return vec3((uv * 2.0 - 1.0) * z / vec2(uProj[0][0], uProj[1][1]), -z); }
void main() {
  ivec2 px = ivec2(gl_FragCoord.xy), sz = textureSize(uLight, 0);
  vec4 l = texelFetch(uLight, px, 0), m = texelFetch(uMirror, px, 0), g = texelFetch(uMeta, px, 0);
  oLight = l; oMirror = m;
  if (g.x >= uZ.y * 0.99) return;
  vec3 N = octDecode(g.yz), Nv = mat3(uView) * N, P = viewPos(vUV, g.x);
  float wl = 1.0, wm = 1.0, lobe = sq(g.w * g.w), reach = sq(g.w * g.w * 60.0 + 0.3), fresh = m.a < 4.0 ? 2.0 : 1.0;
  vec3 sl = l.rgb, sm = m.rgb;
  float jit = ign(gl_FragCoord.xy + float(uStep) * 13.0) * 6.2832, cs = cos(jit), sn = sin(jit);
  for (int i = 0; i < 8; i++) {  // a ring that widens from pass to pass
    float a = float(i) * 0.7854;
    vec2 k = vec2(cos(a), sin(a)) * ((i & 1) == 1 ? 1.45 : 1.0) * float(uStep);
    k = vec2(k.x * cs - k.y * sn, k.x * sn + k.y * cs);
    ivec2 t = px + ivec2(round(k));
    if (any(lessThan(t, ivec2(0))) || any(greaterThanEqual(t, sz))) continue;
    vec4 q = texelFetch(uMeta, t, 0);
    vec3 Q = viewPos((vec2(t) + 0.5) / vec2(sz), q.x);
    float nn = saturate(dot(octDecode(q.yz), N)), w = exp(-abs(dot(Q - P, Nv)) / (0.004 + g.x * 0.006)) * pow(nn, 24.0) * 0.8;
    vec4 c = texelFetch(uLight, t, 0), r = texelFetch(uMirror, t, 0);
    sl += c.rgb * w; wl += w;
    float v = w * (r.a > 0.0 ? 1.0 : 0.0) * exp(-dot(k, k) / (reach * fresh)) * exp(-abs(q.w - g.w) * 20.0) * exp((nn - 1.0) / (lobe * 2.0 + 2e-4));  // a mirror's curve must not smear
    sm += r.rgb * v; wm += v;
  }
  oLight = vec4(sl / wl, l.a);
  oMirror = vec4(sm / wm, m.a);
}
#endif
#endif
