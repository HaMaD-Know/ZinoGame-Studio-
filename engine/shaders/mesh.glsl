// The main object shader. Variants:
//   (none)   fills the G-buffer      FORWARD  transparent objects, lit directly
//   SHADOW   depth only              MASK     selection silhouette
//   SKINNED  bone animation          TEXTURED imported textures      TERRAIN  layered ground
//   ROAD     asphalt with markings
#include "common.glsl"
uniform highp sampler2D uInst;
uniform int uBase;
vec4 inst(int id, int k) { int t = id * 12 + k; return texelFetch(uInst, ivec2(t % 1536, t / 1536), 0); }

VARY vec3 vWorld;
VARY vec3 vNormal;
VARY vec3 vLocal;
VARY vec3 vLocalN;
VARY vec2 vUV;
VARY vec4 vColor;
VARY vec4 vCur;
VARY vec4 vPrev;
#ifdef VERT
flat out int vInst;
#else
flat in int vInst;
#endif

#ifdef VERT
in vec3 aPos;
in vec3 aNormal;
in vec2 aUV;
in vec4 aColor;
#ifdef SKINNED
in vec4 aJoints;
in vec4 aWeights;
uniform highp sampler2D uJoints;
mat4 bone(int i) { int t = i * 4; ivec2 b = ivec2(t % 1024, t / 1024); return mat4(texelFetch(uJoints, b, 0), texelFetch(uJoints, b + ivec2(1, 0), 0), texelFetch(uJoints, b + ivec2(2, 0), 0), texelFetch(uJoints, b + ivec2(3, 0), 0)); }
#endif
#ifdef SHADOW
uniform mat4 uShadowVP;
#endif
vec3 wind(vec3 p, float amount, float t) {
  vec2 dir = uWind.xy;
  float g = sin(dot(p.xz, dir) * 0.25 - t * uWind.w) * 0.6 + sin(dot(p.xz, dir.yx) * 0.6 + t * uWind.w * 1.7) * 0.25;
  float flutter = sin(t * 7.0 + p.x * 3.1 + p.y * 2.3 + p.z * 2.7) * 0.10;
  return vec3(dir.x * (0.35 + g) + flutter, -abs(g) * 0.12, dir.y * (0.35 + g) + flutter) * amount * uWind.z;
}
void main() {
  vInst = uBase + gl_InstanceID;
  vec4 r0 = inst(vInst, 0), r1 = inst(vInst, 1), r2 = inst(vInst, 2);
  vec4 p = vec4(aPos, 1.0);
  vec3 n = aNormal;
#ifdef SKINNED
  int first = int(inst(vInst, 10).w);
  mat4 skin = bone(first + int(aJoints.x)) * aWeights.x + bone(first + int(aJoints.y)) * aWeights.y + bone(first + int(aJoints.z)) * aWeights.z + bone(first + int(aJoints.w)) * aWeights.w;
  p = skin * p;
  n = mat3(skin) * n;
#endif
  vec3 w = vec3(dot(r0, p), dot(r1, p), dot(r2, p));
  vec3 c0 = vec3(r0.x, r1.x, r2.x), c1 = vec3(r0.y, r1.y, r2.y), c2 = vec3(r0.z, r1.z, r2.z);
  vec3 size = vec3(length(c0), length(c1), length(c2));
  vec3 wn = normalize(cross(c1, c2) * n.x + cross(c2, c0) * n.y + cross(c0, c1) * n.z);
  wn *= sign(dot(cross(c0, c1), c2));
  float sway = inst(vInst, 10).z;
  vec3 wOff = vec3(0.0), wOffPrev = vec3(0.0);
  if (sway > 0.0) {
    float k = sway * (1.0 - aColor.a);  // vertex alpha: 1 = rigid, 0 = fully bending
    wOff = wind(w, k, uCamPos.w);
    wOffPrev = wind(w, k, uCamPos.w - uMisc.y);
  }
  w += wOff;
  vWorld = w;
  vNormal = wn;
  vLocal = p.xyz * size;
  vLocalN = n;
  vUV = aUV;
  vColor = aColor;
#ifdef SHADOW
  gl_Position = uShadowVP * vec4(w, 1.0);
  if (uShadowVP[3][3] == 1.0) gl_Position.z = max(gl_Position.z, -1.0);  // sun: keep casters behind the near plane
#else
  vec4 q0 = inst(vInst, 3), q1 = inst(vInst, 4), q2 = inst(vInst, 5);
  vec3 pw = vec3(dot(q0, p), dot(q1, p), dot(q2, p)) + wOffPrev;
  vCur = uViewProjNJ * vec4(w, 1.0);
  vPrev = uPrevViewProj * vec4(pw, 1.0);
  gl_Position = uViewProj * vec4(w, 1.0);
#endif
}
#else  // ------------------------------------------------------------------ fragment

struct SurfaceIn { vec3 worldPos, localPos, normal, viewDir; vec2 uv; vec4 vertexColor, params; float time; };
struct Surface { vec3 color; float metallic, roughness; vec3 emissive; float opacity; vec3 normal; float ao; };
//@INJECT

uniform sampler2DArray uMatA, uMatB;
#ifdef TEXTURED
uniform sampler2D uTexBase, uTexNormal, uTexMR, uTexEmissive;
uniform vec4 uTexFlags;  // which maps exist: base, normal, metal-rough, emissive
#endif

struct Layer { vec3 c; float h, r, m; vec3 n; };
// Samples a baked material on three axes and blends by the surface direction, so nothing ever stretches
Layer triplanar(float layer, vec3 p, vec3 N, float bump) {
  vec3 w = pow(abs(N), vec3(6.0));
  w /= w.x + w.y + w.z;
  vec4 a = vec4(0.0), b = vec4(0.0);
  vec3 n = vec3(0.0), s = vec3(N.x < 0.0 ? -1.0 : 1.0, N.y < 0.0 ? -1.0 : 1.0, N.z < 0.0 ? -1.0 : 1.0);
  vec3 dx = dFdx(p), dy = dFdy(p);
  if (w.x > 0.02) { vec4 k = textureGrad(uMatB, vec3(p.zy, layer), dx.zy, dy.zy); a += w.x * textureGrad(uMatA, vec3(p.zy, layer), dx.zy, dy.zy); b += w.x * k; vec2 t = (k.xy * 2.0 - 1.0) * bump; n += w.x * vec3(N.x, t.y + N.y, t.x + N.z); }
  if (w.y > 0.02) { vec4 k = textureGrad(uMatB, vec3(p.xz, layer), dx.xz, dy.xz); a += w.y * textureGrad(uMatA, vec3(p.xz, layer), dx.xz, dy.xz); b += w.y * k; vec2 t = (k.xy * 2.0 - 1.0) * bump; n += w.y * vec3(t.x + N.x, N.y, t.y + N.z); }
  if (w.z > 0.02) { vec4 k = textureGrad(uMatB, vec3(p.xy, layer), dx.xy, dy.xy); a += w.z * textureGrad(uMatA, vec3(p.xy, layer), dx.xy, dy.xy); b += w.z * k; vec2 t = (k.xy * 2.0 - 1.0) * bump; n += w.z * vec3(t.x + N.x, t.y + N.y, N.z); }
  float tw = (w.x > 0.02 ? w.x : 0.0) + (w.y > 0.02 ? w.y : 0.0) + (w.z > 0.02 ? w.z : 0.0);
  a /= tw; b /= tw;
  return Layer(a.rgb * a.rgb, a.a, b.b, b.a, normalize(n));
}
Layer blendLayers(Layer a, Layer b, float t) {  // height-aware, so grass grows between the stones
  float k = saturate((t * 2.0 - 1.0 + (b.h - a.h) * 0.8) * 2.5 + 0.5);
  if (t <= 0.001) k = 0.0;
  if (t >= 0.999) k = 1.0;
  return Layer(mix(a.c, b.c, k), mix(a.h, b.h, k), mix(a.r, b.r, k), mix(a.m, b.m, k), normalize(mix(a.n, b.n, k)));
}

#if defined(SHADOW) || defined(MASK)
out vec4 oMask;
#elif defined(FORWARD)
#include "lighting.glsl"
out vec4 oColor;
#ifndef TEXTURED  // keeps the sampler count within the 16 that phones guarantee
uniform sampler2D uSceneColor, uSceneDepth;
#endif
#else
#include "brdf.glsl"
layout(location = 0) out vec4 oG0;
layout(location = 1) out vec4 oG1;
layout(location = 2) out vec4 oG2;
layout(location = 3) out vec4 oG3;
#endif

void main() {
  vec4 colOp = inst(vInst, 6), mrec = inst(vInst, 7), emi = inst(vInst, 8), pat = inst(vInst, 9), extra = inst(vInst, 10), user = inst(vInst, 11);
  int flags = int(extra.x);
  if ((flags & 8) != 0) {  // leaf cards: cut a pointed leaf cluster out of the quad
    vec2 q = vUV * 2.0 - 1.0;
    float a = atan(q.y, q.x), r = length(q);
    float edge = 0.62 + 0.30 * abs(sin(a * 3.5 + vColor.r * 6.0)) * (0.75 + 0.25 * sin(a * 9.0));
    if (r > edge) discard;
  }
#ifdef SHADOW
  if (colOp.a < 0.99) { if (hash12(floor(gl_FragCoord.xy)) > colOp.a * 0.75) discard; }
  oMask = vec4(1.0);
#elif defined(MASK)
  oMask = vec4(1.0);
#else
  vec3 N = normalize(vNormal);
  vec3 V = normalize(uCamPos.xyz - vWorld);
  if (!gl_FrontFacing) N = -N;
  Surface s = Surface(colOp.rgb * mix(vec3(1.0), vColor.rgb, (flags & 16) != 0 ? 1.0 : 0.0), mrec.x, mrec.y, emi.rgb * mrec.z, colOp.a, N, 1.0);

  if ((flags & 128) != 0) {  // props carry their looks in the vertices; a glow below zero is for the night
    s.color = colOp.rgb * vColor.rgb * vColor.rgb;
    s.roughness = fract(vUV.x);
    s.metallic = floor(vUV.x) / 15.0;
    s.emissive += vColor.rgb * vColor.rgb * (vUV.y < 0.0 ? -vUV.y * smoothstep(0.12, -0.08, uSkyA.y) : vUV.y);
  }

#ifdef ROAD
  // uv = metres from the middle and along; vColor = bend, half width / 20, driving line, covered (tunnel or bridge)
  // colOp = lines, emi = kerbs; pat = surface, shoulder layer, 1 kerbs + 2 lines, length; user = start line, wetness, 0, 0
  float hw = vColor.g * 20.0, u = vUV.x, au = abs(u), along = vUV.y, bend = (vColor.r - 0.5) / 14.0;
  vec2 fw = fwidth(vUV);
  float near = saturate(1.0 - max(fw.x, fw.y) * 6.0);  // small detail fades before it can shimmer
  float big = vnoise(vec3(vWorld.xz * 0.06, 2.0)), mid = vnoise(vec3(vWorld.xz * 0.9, 4.0));
  float grain = mix(0.5, vnoise(vec3(vWorld.xz * 34.0, 1.0)) * 0.6 + vnoise(vec3(vWorld.xz * 75.0, 6.0)) * 0.4, near);
  int kind = int(pat.x + 0.5);  // 0 asphalt, 1 wet, 2 concrete, 3 dirt, 4 sand
  s.emissive = vec3(0.0);
  s.metallic = 0.0;
  vec3 worn = vec3(0.0);
  if (kind < 3) {
    vec3 base = kind == 2 ? vec3(0.27, 0.26, 0.245) : kind == 1 ? vec3(0.030, 0.031, 0.035) : vec3(0.058, 0.057, 0.058);
    s.color = base * (0.78 + 0.34 * big) * (0.72 + 0.56 * grain) * (0.9 + 0.2 * mid);
    s.roughness = 0.86 - 0.10 * mid;
    float line = (vColor.b * 2.0 - 1.0) * hw, off = abs(u - line);
    float rubber = exp(-sq((off - 0.74) * 2.6)) * (0.35 + 0.65 * smoothstep(0.25, 0.7, vnoise(vec3(u * 0.7, along * 0.05, 8.0)))) * smoothstep(0.0, 0.02, abs(bend) + 0.007);
    s.color *= 1.0 - 0.42 * rubber;
    s.roughness -= 0.18 * rubber;
    // repairs and cracks
    vec2 cell = floor(vec2(u / 3.1 + 7.0, along / 11.0));
    float h = hash12(cell);
    if (h > 0.88) { vec2 q = abs(fract(vec2(u / 3.1 + 7.0, along / 11.0)) - 0.5); float e = smoothstep(0.42, 0.40, max(q.x, q.y)); s.color *= mix(1.0, 0.72 + 0.5 * hash12(cell + 9.0), e); s.roughness -= 0.08 * e; }
    float c1 = abs(vnoise(vec3(vWorld.xz * 0.55 + mid * 0.6, 11.0)) - 0.5), crack = (1.0 - smoothstep(0.0, 0.012 + fw.x * 0.6, c1)) * step(0.55, vnoise(vec3(vWorld.xz * 0.12, 21.0))) * near;
    s.color *= 1.0 - 0.6 * crack;
  }
  float scuff = smoothstep(0.30, 0.62, vnoise(vec3(vWorld.xz * vec2(1.6, 1.6), 14.0)) * 0.7 + grain * 0.35 + 0.12);
  int marks = int(pat.z + 0.5);
  if ((marks & 2) != 0 && kind < 3) {
    float edge = 1.0 - smoothstep(0.075, 0.075 + fw.x, abs(au - hw + 0.42));
    float dash = (1.0 - smoothstep(0.07, 0.07 + fw.x, au)) * (1.0 - smoothstep(1.6, 1.6 + fw.y, abs(mod(along, 9.0) - 4.5)));
    float ink = max(edge, dash) * scuff;
    s.color = mix(s.color, colOp.rgb, ink * 0.88);
    s.roughness = mix(s.roughness, 0.55, ink);
  }
  if (user.x >= 0.0 && au < hw - 0.1) {  // chequered start line, and boxes behind it for the grid
    float d = along - user.x; d -= pat.w * floor(d / pat.w + 0.5);
    if (d > 0.0 && d < 1.6) { vec2 q = floor(vec2(u + 40.0, d) / 0.8); s.color = mix(s.color, mod(q.x + q.y, 2.0) < 0.5 ? vec3(0.72) : vec3(0.02), 0.6 + 0.4 * scuff); s.roughness = 0.6; }
    if (d < -1.0 && d > -40.0) {
      float g = -d - 3.0, row = floor(g / 8.0), side = u > 0.0 ? 1.0 : 0.0; g = g - row * 8.0 - side * 4.0;
      float x = abs(au - hw * 0.44);
      if (row >= 0.0 && row < 4.0 && ((abs(g) < 0.09 && x < 1.15) || (abs(x - 1.1) < 0.06 && g > 0.0 && g < 1.4))) s.color = mix(s.color, vec3(0.7), scuff);
    }
  }
  float kerb = 0.0;
  if ((marks & 1) != 0) kerb = smoothstep(hw - fw.x, hw, au) * (1.0 - smoothstep(hw + 0.93, hw + 0.95 + fw.x, au)) * smoothstep(0.0055, 0.0075, abs(bend) + (sign(u) == sign(bend) ? 0.0015 : 0.0));
  if (kerb > 0.0) {
    float stripe = fract(along / 2.8);
    vec3 k = mix(vec3(0.70, 0.69, 0.66), emi.rgb, smoothstep(0.0, fw.y, stripe) * (1.0 - smoothstep(0.5, 0.5 + fw.y, stripe)));
    s.color = mix(s.color, k * (0.55 + 0.45 * scuff), kerb);
    s.roughness = mix(s.roughness, 0.55, kerb);
  }
  Layer A = triplanar(kind == 3 ? 9.0 : kind == 4 ? 10.0 : 12.0, vWorld * (kind < 3 ? 0.5 : 0.3), N, kind < 3 ? 0.35 : 0.9);
  s.normal = A.n;
  if (kind >= 3) {
    float ruts = exp(-sq((au - 1.5) * 1.3));
    s.color = A.c * (0.8 + 0.3 * big) * (1.0 - 0.22 * ruts);
    s.roughness = A.r;
  }
  // the strip beside the road, with an uneven edge
  float rim = vColor.a > 0.5 ? 0.0 : smoothstep(-0.10, 0.10, au - hw - 0.35 * (vnoise(vec3(vWorld.xz * 1.3, 3.0)) - 0.25) - kerb * 1.0) * (1.0 - kerb);
  if (rim > 0.0 && kind != 2) {
    Layer S = triplanar(pat.y, vWorld * 0.35, N, 1.0);
    float grit = smoothstep(1.6, 0.0, au - hw) * 0.35;
    s.color = mix(s.color, S.c * (0.75 + 0.4 * big) * (1.0 - grit), rim);
    s.roughness = mix(s.roughness, S.r, rim);
    s.normal = normalize(mix(s.normal, S.n, rim));
  }
  if (user.y > 0.0) {  // rain: a damp film everywhere, puddles in the dips
    float dip = smoothstep(0.52 - 0.20 * user.y, 0.66 - 0.16 * user.y, big * 0.6 + vnoise(vec3(vWorld.xz * 0.35, 31.0)) * 0.5 + 0.10 * smoothstep(hw * 0.5, hw, au)) * smoothstep(0.985, 0.998, N.y) * (1.0 - rim * 0.5);
    float film = user.y * (0.35 + 0.65 * dip);
    s.color *= mix(1.0, 0.55, film);
    s.roughness = mix(s.roughness, mix(0.32, 0.05, dip), film);
    s.normal = normalize(mix(s.normal, N, 0.4 * film + 0.6 * dip * film));
  }
  s.ao = 1.0;
#elif defined(TERRAIN)
  // pat = layer ids (low ground, slope, path/shore, peak), user = snow height, shore height, slope limit, texture scale
  float slope = 1.0 - N.y, macro = vnoise(vec3(vWorld.xz * 0.035, 1.7)), fine = vnoise(vec3(vWorld.xz * 0.21, 5.1));
  vec3 tp = vWorld * user.w;
  Layer L = triplanar(pat.x, tp, N, 1.0);
  Layer L2 = triplanar(pat.x, tp.zyx * 0.23 + 0.37, N, 0.6);  // second scale hides the tiling
  L.c = mix(L.c, L2.c, 0.45);
  float dirt = smoothstep(0.62, 0.85, macro * 0.7 + fine * 0.35);
  float shore = saturate(1.0 - (vWorld.y - user.y) / 2.2 + (fine - 0.5) * 0.7);
  L = blendLayers(L, triplanar(pat.z, tp, N, 1.0), max(max(shore, dirt * 0.75), vColor.r));
  float peak = smoothstep(-4.0, 5.0, vWorld.y - user.x + (macro - 0.5) * 12.0) * smoothstep(0.42, 0.22, slope);
  if (peak > 0.001) L = blendLayers(L, triplanar(pat.w, tp, N, 1.0), peak);
  float cliff = smoothstep(user.z - 0.10, user.z + 0.10, slope + (fine - 0.5) * 0.10) * (1.0 - vColor.r * 0.8);
  if (cliff > 0.001) L = blendLayers(L, triplanar(pat.y, tp * 0.55, N, 1.3), cliff);
  s.color = L.c * mix(0.82, 1.14, macro) * colOp.rgb;
  s.roughness = L.r * mix(mrec.y / 0.9, 1.0, smoothstep(0.25, 0.7, macro) * 0.5);
  s.metallic = 0.0;
  s.normal = L.n;
  s.ao = mix(1.0, saturate(L.h * 1.4 + 0.15), 0.5);
#else
  if (pat.w > 0.5) {
    bool world = (flags & 4) != 0;
    vec3 ln = world ? N : normalize(vLocalN);
    if (!gl_FrontFacing && !world) ln = -ln;
    vec3 p = (world ? vWorld : vLocal) * pat.x;
    Layer L = triplanar(pat.w, p, ln, pat.y);
    s.color *= L.c;
    s.roughness = saturate(L.r * mrec.y * 2.0);
    s.metallic = max(L.m, mrec.x);
    s.ao = mix(1.0, saturate(L.h * 1.5 + 0.1), 0.6 * min(pat.y, 1.0));
    if (world) s.normal = L.n;
    else {  // rotate the bumped normal from object space to world space
      vec3 a = normalize(vec3(inst(vInst, 0).x, inst(vInst, 1).x, inst(vInst, 2).x)), b = normalize(vec3(inst(vInst, 0).y, inst(vInst, 1).y, inst(vInst, 2).y)), c = normalize(vec3(inst(vInst, 0).z, inst(vInst, 1).z, inst(vInst, 2).z));
      s.normal = normalize(N + mat3(a, b, c) * (L.n - ln));
    }
  }
#endif
#ifdef TEXTURED
  if (uTexFlags.x > 0.5) { vec4 t = texture(uTexBase, vUV); s.color *= t.rgb; s.opacity *= t.a; if ((flags & 32) != 0) { if (t.a < 0.5) discard; s.opacity = 1.0; } }
  if (uTexFlags.z > 0.5) { vec4 t = texture(uTexMR, vUV); s.roughness *= t.g; s.metallic *= t.b; }
  if (uTexFlags.w > 0.5) s.emissive *= texture(uTexEmissive, vUV).rgb;
  if (uTexFlags.y > 0.5) {  // tangent frame from screen derivatives
    vec3 dp1 = dFdx(vWorld), dp2 = dFdy(vWorld);
    vec2 du1 = dFdx(vUV), du2 = dFdy(vUV);
    vec3 p1 = cross(dp2, N), p2 = cross(N, dp1), T = p1 * du1.x + p2 * du2.x, B = p1 * du1.y + p2 * du2.y;
    float im = inversesqrt(max(max(dot(T, T), dot(B, B)), 1e-12));
    vec3 t = texture(uTexNormal, vUV).xyz * 2.0 - 1.0;
    s.normal = normalize(mat3(T * im, B * im, N) * t);
  }
#endif
#ifdef CUSTOM
  surface(SurfaceIn(vWorld, vLocal, N, V, vUV, vColor, user, uCamPos.w), s);
  s.normal = normalize(s.normal);
  s.color = max(s.color, 0.0);
  s.emissive = max(s.emissive, 0.0);
#endif
  // widen highlights where the normal changes faster than a pixel can show
  vec3 dnx = dFdx(s.normal), dny = dFdy(s.normal);
  float r = clamp(s.roughness, 0.045, 1.0);
  r = sqrt(sqrt(saturate(sq(r * r) + min(0.25 * (dot(dnx, dnx) + dot(dny, dny)), 0.12))));
  int model = flags & 3;
#ifdef FORWARD
  Surf f = Surf(vWorld, s.normal, saturate(s.color), s.emissive, s.metallic, r, s.ao, model);
  vec2 uv = gl_FragCoord.xy * uScreen.zw;
  float z = linearZ(gl_FragCoord.z);
  float sh = sunShadow(vWorld, N, gl_FragCoord.xy) * cloudShadow(vWorld);
  float nv = saturate(dot(s.normal, V)), fr = 0.04 + 0.96 * pow(1.0 - nv, 5.0);
  vec3 R = reflect(-V, s.normal), rad = envRadiance(R, r);
  vec3 lit = uSunColor.rgb * sh * brdfDirect(f, V, uSunDir.xyz, 1.0) + clusteredLights(f, V, uv, z) + ambientLight(f, V, s.ao, rad);
  float a = s.opacity;
#ifndef TEXTURED
  if ((flags & 64) != 0) {  // glass: bends and tints whatever is behind it
    vec2 off = (uView * vec4(s.normal, 0.0)).xy * vec2(-1.0, -1.0) * 0.06 / max(z * 0.25, 1.0);
    vec2 ruv = clamp(uv + off, 0.001, 0.999);
    if (linearZ(textureLod(uSceneDepth, ruv, 0.0).r) < z) ruv = uv;
    vec3 behind = textureLod(uSceneColor, ruv, 0.0).rgb * mix(vec3(1.0), s.color, 0.35 + 0.65 * a);
    f.albedo = vec3(0.0); f.metallic = 0.0;
    vec3 spec = uSunColor.rgb * sh * brdfDirect(f, V, uSunDir.xyz, 1.0) + clusteredLights(f, V, uv, z);
    lit = behind * (1.0 - fr) + rad * fr + spec;
    a = 1.0;
  }
#endif
  vec3 c = lit + s.emissive;
  vec4 fog = heightFog(vWorld, sh);
  c = c * fog.a + fog.rgb;
  a = mix(max(a, fr * a), a, 0.5);
  oColor = vec4(c * a, a);
#else
  oG0 = vec4(sqrt(saturate(s.color)), (floor(saturate(s.metallic) * 15.0 + 0.5) * 16.0 + floor(saturate(s.ao) * 15.0 + 0.5)) / 255.0);
  oG1 = vec4(octEncode(s.normal), r, float(model) / 3.0);
  oG2 = vec4(s.emissive, 1.0);
  oG3 = vec4((vCur.xy / vCur.w - vPrev.xy / vPrev.w) * 0.5, 0.0, 0.0);
#endif
#endif
}
#endif
