// Procedural material library. Runs once at start-up and fills two texture arrays:
//   A = colour (gamma 2) + height,  B = normal.xy, roughness, metalness
// Everything tiles: all noise is periodic.
#include "fullscreen.glsl"
#ifdef FRAG
#define PI 3.14159265359
layout(location = 0) out vec4 oA;
layout(location = 1) out vec4 oB;
uniform int uId;
uniform float uTexel;

float sat(float x) { return clamp(x, 0.0, 1.0); }
vec2 h2(vec2 p, float per) {
  p = mod(p, per);
  vec3 q = fract(vec3(p.xyx) * vec3(0.1031, 0.1030, 0.0973) + float(uId) * 0.137);
  q += dot(q, q.yzx + 33.33);
  return fract((q.xx + q.yz) * q.zy);
}
float gn(vec2 p, float per) {  // periodic gradient noise, -1..1
  vec2 i = floor(p), f = p - i, u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
  float r[4];
  for (int k = 0; k < 4; k++) {
    vec2 o = vec2(float(k & 1), float(k >> 1));
    float a = h2(i + o, per).x * 2.0 * PI;
    r[k] = dot(vec2(cos(a), sin(a)), f - o);
  }
  return 1.5 * mix(mix(r[0], r[1], u.x), mix(r[2], r[3], u.x), u.y);
}
float fb(vec2 uv, float per, int oct) {
  float s = 0.0, a = 0.5;
  for (int i = 0; i < oct; i++) { s += a * gn(uv * per, per); per *= 2.0; a *= 0.5; uv += 0.317; }
  return s;
}
vec4 voro(vec2 p, float per, float jit) {  // x: distance, y: edge distance, zw: cell id hash
  vec2 i = floor(p), f = p - i, mg = vec2(0.0), mr = vec2(0.0);
  float md = 9.0;
  for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {
    vec2 g = vec2(float(x), float(y)), r = g + mix(vec2(0.5), h2(i + g, per), jit) - f;
    float d = dot(r, r);
    if (d < md) { md = d; mr = r; mg = g; }
  }
  float ed = 9.0;
  for (int y = -2; y <= 2; y++) for (int x = -2; x <= 2; x++) {
    vec2 g = mg + vec2(float(x), float(y)), r = g + mix(vec2(0.5), h2(i + g, per), jit) - f;
    if (dot(mr - r, mr - r) > 1e-5) ed = min(ed, dot(0.5 * (mr + r), normalize(r - mr)));
  }
  return vec4(sqrt(md), ed, h2(i + mg, per));
}
struct M { vec3 c; float h, r, m; };

M mat(int id, vec2 uv) {
  M o = M(vec3(0.5), 0.5, 0.7, 0.0);
  if (id == 1) {  // prototype grid
    vec2 g = abs(fract(uv * 2.0) - 0.5), k = abs(fract(uv * 8.0) - 0.5);
    float big = smoothstep(0.485, 0.492, max(g.x, g.y)), small = smoothstep(0.47, 0.49, max(k.x, k.y));
    float chk = mod(floor(uv.x * 2.0) + floor(uv.y * 2.0), 2.0);
    o.c = vec3(mix(0.62, 0.70, chk)) + big * 0.28 + small * 0.05;
    o.h = 0.5 - big * 0.1; o.r = 0.62;
  } else if (id == 2) {  // bricks
    vec2 p = uv * vec2(4.0, 12.0);
    p.x += 0.5 * mod(floor(p.y), 2.0);
    vec2 i = floor(p), f = p - i, hh = h2(mod(i, vec2(4.0, 12.0)), 64.0);
    vec2 d = min(f, 1.0 - f) * vec2(0.5, 0.1667) + fb(uv, 16.0, 4) * 0.012;
    float b = smoothstep(0.008, 0.03, min(d.x, d.y)), n = fb(uv, 24.0, 5);
    vec3 br = mix(vec3(0.42, 0.13, 0.075), vec3(0.62, 0.25, 0.14), hh.x) * (0.85 + 0.5 * n) * mix(0.75, 1.1, hh.y);
    o.c = mix(vec3(0.50, 0.47, 0.43) * (0.9 + 0.4 * n), br, b);
    o.h = b * (0.72 + 0.12 * hh.y) + 0.10 * n + 0.1; o.r = mix(0.95, 0.78 - 0.1 * n, b);
  } else if (id == 3) {  // wooden planks
    float row = floor(uv.x * 5.0), hh = h2(vec2(row, 3.0), 64.0).x;
    vec2 p = vec2(fract(uv.x * 5.0), fract(uv.y + hh));
    float gap = smoothstep(0.0, 0.035, min(p.x, 1.0 - p.x)) * smoothstep(0.0, 0.005, min(p.y, 1.0 - p.y));
    float g = fb(vec2(uv.x + hh, uv.y * 0.125), 40.0, 4), ring = sin((uv.x * 5.0 + hh * 9.0) * 14.0 + fb(uv + hh, 4.0, 3) * 9.0) * 0.5 + 0.5;
    o.c = mix(vec3(0.33, 0.185, 0.095), vec3(0.60, 0.385, 0.215), sat(0.45 + 0.35 * ring * 0.8 + g * 0.6)) * mix(0.72, 1.12, h2(vec2(row, 9.0), 64.0).y);
    o.c *= mix(0.2, 1.0, gap); o.h = gap * (0.75 + 0.12 * g + 0.05 * ring); o.r = 0.62 + 0.15 * g + (1.0 - gap) * 0.3;
  } else if (id == 4) {  // polished wood
    float w = fb(uv, 3.0, 4), ring = fract((uv.x * 6.0 + w * 1.1)), g = fb(vec2(uv.x, uv.y * 0.0625), 64.0, 3);
    ring = smoothstep(0.0, 0.7, ring) * smoothstep(1.0, 0.85, ring);
    o.c = mix(vec3(0.23, 0.105, 0.045), vec3(0.50, 0.265, 0.12), ring * 0.8 + g * 0.45 + 0.1); o.h = 0.5 + 0.04 * g; o.r = 0.28 + 0.12 * (1.0 - ring);
  } else if (id == 5) {  // marble
    float a = fb(uv + 0.15 * vec2(fb(uv, 3.0, 5), fb(uv.yx + 0.3, 3.0, 5)), 4.0, 6), b = fb(uv + 0.2 * a, 9.0, 5);
    float v = pow(1.0 - sat(abs(a) * 5.0), 3.0), v2 = pow(1.0 - sat(abs(b) * 7.0), 4.0);
    o.c = mix(vec3(0.90, 0.89, 0.87) - 0.08 * sat(b + 0.5), vec3(0.32, 0.33, 0.36), v * 0.75 + v2 * 0.22); o.h = 0.5; o.r = 0.12 + 0.08 * v;
  } else if (id == 6) {  // cobblestone
    vec4 v = voro(uv * 7.0, 7.0, 0.75);
    float n = fb(uv, 20.0, 5), e = smoothstep(0.02, 0.22, v.y + 0.03 * n);
    o.c = mix(vec3(0.17, 0.155, 0.13), mix(vec3(0.34, 0.33, 0.32), vec3(0.50, 0.46, 0.41), v.z) * (0.85 + 0.5 * n) * mix(0.8, 1.15, v.w), e);
    o.h = e * (0.75 + 0.15 * v.w) + 0.12 * n; o.r = mix(0.95, 0.68, e);
  } else if (id == 7) {  // rock
    float a = fb(uv, 4.0, 7), r1 = 1.0 - abs(fb(uv + a * 0.06, 5.0, 6)) * 2.2, s = fb(vec2(uv.x * 0.5 + a * 0.05, uv.y), 8.0, 5);
    vec4 v = voro(uv * 5.0 + a * 0.6, 5.0, 1.0);
    float crack = smoothstep(0.0, 0.07, v.y);
    o.h = sat(0.35 + 0.35 * r1 + 0.35 * s) * mix(0.72, 1.0, crack);
    o.c = mix(vec3(0.20, 0.185, 0.175), vec3(0.47, 0.44, 0.405), sat(o.h * 1.1 + 0.3 * a)) * mix(0.75, 1.0, crack); o.r = 0.86 - 0.1 * a;
  } else if (id == 8) {  // grass ground
    float n = fb(uv, 6.0, 5), f1 = fb(uv, 64.0, 3), f2 = abs(gn(vec2(uv.x * 128.0, uv.y * 32.0), 128.0));
    o.c = mix(vec3(0.085, 0.145, 0.035), vec3(0.215, 0.30, 0.085), sat(0.5 + n * 0.7 + f1 * 0.55)) * (0.8 + 0.4 * f2);
    o.c = mix(o.c, vec3(0.30, 0.27, 0.12), 0.35 * smoothstep(0.1, 0.5, fb(uv + 0.5, 9.0, 4))); o.h = 0.5 + 0.35 * f1 + 0.2 * f2; o.r = 0.92;
  } else if (id == 9) {  // dirt with pebbles
    float n = fb(uv, 5.0, 7); vec4 v = voro(uv * 18.0, 18.0, 0.95);
    float peb = step(0.72, v.z) * smoothstep(0.42, 0.2, v.x);
    o.c = mix(vec3(0.20, 0.125, 0.07), vec3(0.38, 0.26, 0.16), sat(0.5 + n)); o.c = mix(o.c, vec3(0.42, 0.38, 0.33) * (0.7 + 0.5 * v.w), peb);
    o.h = 0.4 + 0.3 * n + 0.35 * peb; o.r = mix(0.96, 0.75, peb);
  } else if (id == 10) {  // sand with wind ripples
    float w = fb(uv, 3.0, 4), rip = sin((uv.y * 14.0 + w * 1.6) * 2.0 * PI) * 0.5 + 0.5, g = h2(floor(uv * 512.0), 512.0).x;
    o.c = mix(vec3(0.62, 0.47, 0.29), vec3(0.80, 0.66, 0.45), sat(0.35 + 0.35 * rip + 0.4 * w)) * (0.92 + 0.14 * g); o.h = 0.4 + 0.22 * rip + 0.2 * w + 0.03 * g; o.r = 0.9;
  } else if (id == 11) {  // snow
    float n = fb(uv, 4.0, 6), g = h2(floor(uv * 512.0), 512.0).x;
    o.c = vec3(0.88, 0.91, 0.96) * (0.95 + 0.07 * n); o.h = 0.5 + 0.35 * n; o.r = 0.72 - 0.35 * step(0.985, g);
  } else if (id == 12) {  // concrete
    float n = fb(uv, 4.0, 7), f = fb(uv, 40.0, 4); vec4 v = voro(uv * 26.0, 26.0, 1.0);
    float pit = step(0.86, v.z) * smoothstep(0.2, 0.08, v.x);
    o.c = vec3(0.50, 0.495, 0.48) * (0.88 + 0.35 * n + 0.12 * f) * (1.0 - 0.45 * pit); o.h = 0.55 + 0.08 * n + 0.05 * f - 0.3 * pit; o.r = 0.80 + 0.12 * f;
  } else if (id == 13) {  // diamond plate steel
    vec2 p = uv * 8.0, i = floor(p); float alt = mod(i.x + i.y, 2.0) * 2.0 - 1.0; vec2 f = fract(p) - 0.5;
    vec2 q = vec2(f.x + alt * f.y, f.y - alt * f.x) * 0.7071; float d = length(q * vec2(1.0, 3.4)), b = smoothstep(0.42, 0.28, d);
    float n = fb(uv, 12.0, 5), s = fb(vec2(uv.x, uv.y * 0.125), 80.0, 3);
    o.c = vec3(0.56, 0.57, 0.58) * (0.92 + 0.15 * n); o.h = 0.4 + 0.45 * b + 0.02 * s; o.r = 0.36 + 0.16 * n + 0.10 * s - 0.08 * b; o.m = 1.0;
  } else if (id == 14) {  // rusty metal
    float n = fb(uv, 4.0, 7), f = fb(uv + 0.2, 24.0, 5), k = smoothstep(-0.12, 0.10, n + 0.35 * f);
    vec3 rust = mix(vec3(0.20, 0.07, 0.03), vec3(0.55, 0.235, 0.075), sat(0.5 + f * 1.1));
    o.c = mix(vec3(0.42, 0.43, 0.44) * (0.9 + 0.2 * f), rust, k); o.h = 0.45 + k * (0.15 + 0.3 * f); o.r = mix(0.38, 0.92, k); o.m = 1.0 - k;
  } else if (id == 15) {  // ceramic tiles
    vec2 p = uv * 4.0, i = floor(p), f = fract(p), hh = h2(i, 4.0); float d = min(min(f.x, 1.0 - f.x), min(f.y, 1.0 - f.y)), t = smoothstep(0.012, 0.035, d), n = fb(uv, 8.0, 4);
    o.c = mix(vec3(0.42, 0.41, 0.39), vec3(0.87, 0.875, 0.86) * mix(0.93, 1.03, hh.x) + 0.02 * n, t); o.h = mix(0.35, 0.65 + 0.01 * hh.y, t); o.r = mix(0.9, 0.10 + 0.05 * hh.y, t);
  } else if (id == 16) {  // woven fabric
    vec2 p = uv * 48.0, f = fract(p) - 0.5; float ov = mod(floor(p.x) + floor(p.y), 2.0);
    float a = ov > 0.5 ? cos(f.x * PI) * (0.65 + 0.35 * cos(f.y * PI * 2.0)) : cos(f.y * PI) * (0.65 + 0.35 * cos(f.x * PI * 2.0)), n = fb(uv, 10.0, 4);
    o.c = vec3(0.70) * (0.55 + 0.45 * a) * (0.95 + 0.2 * n); o.h = a * 0.7 + 0.1; o.r = 0.93;
  } else if (id == 17) {  // sci-fi panels
    vec2 p = uv * 2.0, i = floor(p), f = fract(p), hh = h2(i, 2.0); if (hh.x > 0.45) { f.x = fract(f.x * 2.0); f.x = 0.5 + (f.x - 0.5) * 0.999; }
    float d = min(min(f.x, 1.0 - f.x), min(f.y, 1.0 - f.y)), b = smoothstep(0.015, 0.03, d), in1 = smoothstep(0.10, 0.115, d) * (1.0 - smoothstep(0.125, 0.14, d));
    vec2 bolt = abs(f - 0.5) - 0.43; float bo = smoothstep(0.02, 0.012, length(bolt)), n = fb(uv, 16.0, 5), vent = step(0.5, hh.y) * step(abs(f.x - 0.5), 0.22) * step(abs(f.y - 0.5), 0.16) * smoothstep(-0.2, 0.2, sin(f.y * 90.0));
    o.c = vec3(0.47, 0.49, 0.52) * (0.9 + 0.2 * n) * mix(0.25, 1.0, b) * (1.0 - 0.55 * vent); o.h = 0.25 + 0.45 * b - 0.12 * in1 + 0.15 * bo - 0.2 * vent; o.r = 0.40 + 0.18 * n + 0.2 * (1.0 - b); o.m = 0.85;
  } else if (id == 18) {  // leather
    vec4 v = voro(uv * 30.0 + fb(uv, 6.0, 3), 30.0, 0.9); float e = smoothstep(0.0, 0.25, v.y), n = fb(uv, 5.0, 4);
    o.c = vec3(0.30, 0.155, 0.085) * (0.8 + 0.35 * e + 0.3 * n); o.h = 0.35 + 0.4 * e; o.r = 0.48 + 0.2 * (1.0 - e);
  } else if (id == 19) {  // ice
    float a = fb(uv, 3.0, 6), cr = pow(1.0 - sat(abs(fb(uv + a * 0.1, 5.0, 5)) * 9.0), 3.0);
    o.c = mix(vec3(0.50, 0.72, 0.84), vec3(0.86, 0.95, 1.0), sat(0.45 + a) + cr * 0.5); o.h = 0.5 + 0.1 * a - 0.08 * cr; o.r = 0.07 + 0.25 * cr + 0.08 * sat(a);
  } else if (id == 20) {  // bark
    float w = fb(uv, 5.0, 5), r = abs(fb(vec2(uv.x + w * 0.05, uv.y * 0.25), 12.0, 5)) * 2.4;
    o.h = sat(r) * 0.85; o.c = mix(vec3(0.085, 0.06, 0.042), vec3(0.32, 0.245, 0.18), o.h) * (0.85 + 0.5 * w); o.r = 0.95;
  } else if (id == 21) {  // roof shingles
    vec2 p = uv * vec2(6.0, 8.0); p.x += 0.5 * mod(floor(p.y), 2.0); vec2 i = floor(p), f = fract(p), hh = h2(mod(i, vec2(6.0, 8.0)), 64.0);
    float e = smoothstep(0.0, 0.05, min(f.x, 1.0 - f.x)), n = fb(uv, 20.0, 5);
    o.c = mix(vec3(0.30, 0.115, 0.085), vec3(0.50, 0.215, 0.15), hh.x) * (0.8 + 0.5 * n) * mix(0.35, 1.0, e) * mix(0.55, 1.0, smoothstep(0.0, 0.12, f.y)); o.h = (1.0 - f.y) * 0.7 * e + 0.12 * n + 0.1; o.r = 0.85;
  }
  o.c = clamp(o.c, 0.0, 1.0);
  return o;
}
void main() {
  vec2 uv = fract(vUV);
  M a = mat(uId, uv), dx = mat(uId, uv + vec2(uTexel, 0.0)), dy = mat(uId, uv + vec2(0.0, uTexel));
  vec2 slope = vec2(a.h - dx.h, a.h - dy.h) / uTexel * 0.022;  // relief of ~2 cm per metre
  vec3 n = normalize(vec3(slope, 1.0));
  oA = vec4(sqrt(a.c), sat(a.h));
  oB = vec4(n.xy * 0.5 + 0.5, clamp(a.r, 0.04, 1.0), a.m);
}
#endif
