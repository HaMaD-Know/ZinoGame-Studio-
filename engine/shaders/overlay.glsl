// Overlays. GRID: editor ground grid. LINES: world-space thick lines and gizmos. MARKS: tyre marks. UI: rounded boxes and SDF text.
#include "common.glsl"
#if defined(GRID)
#include "fullscreen.glsl"
#ifdef FRAG
out vec4 oCol;
uniform sampler2D uDepth;
uniform float uGridStep;
float grid(vec2 p, float s, float w) { vec2 q = p / s, d = fwidth(q), g = abs(fract(q - 0.5) - 0.5) / max(d, 1e-5); return (1.0 - saturate(min(g.x, g.y) - w)) * (1.0 - smoothstep(0.25, 0.6, max(d.x, d.y))); }
void main() {
  vec3 far = worldFromDepth(vUV, 1.0), d = normalize(far - uCamPos.xyz);
  float t = -uCamPos.y / d.y;
  vec3 p = uCamPos.xyz + d * t;
  vec2 q = t > 0.0 ? p.xz : vec2(0.0);
  float a = grid(q, uGridStep, 0.0) * 0.22 + grid(q, uGridStep * 10.0, 0.4) * 0.35;
  vec2 ax = abs(q) / max(fwidth(q), 1e-5);
  vec3 c = vec3(1.0);
  if (ax.y < 1.4) { c = vec3(1.0, 0.32, 0.36); a = 0.85; }
  if (ax.x < 1.4) { c = vec3(0.30, 0.55, 1.0); a = 0.85; }
  if (t <= 0.0 || linearZ(textureLod(uDepth, vUV, 0.0).r) < dot(p - uCamPos.xyz, -vec3(uView[0][2], uView[1][2], uView[2][2])) - 0.02 - t * 0.002) a = 0.0;
  oCol = vec4(c, a * exp(-t * 0.012));
}
#endif
#elif defined(LINES)
VARY vec4 vC;
#ifdef VERT
in vec4 aI0;  // clip-space position
in vec4 aI1;  // colour
void main() { vC = aI1; gl_Position = aI0; }
#else
out vec4 oCol;
void main() { oCol = vC; }
#endif
#elif defined(MARKS)
uniform float uNow;
VARY vec3 vM;  // darkness, side, distance
#ifdef VERT
in vec4 aI0;  // place, darkness
in vec4 aI1;  // side, time
void main() {
  gl_Position = uViewProj * vec4(aI0.xyz, 1.0);
  vM = vec3(aI0.w * smoothstep(40.0, 25.0, uNow - aI1.y), aI1.x, gl_Position.w);
}
#else
out vec4 oCol;
void main() { float a = vM.x * smoothstep(1.0, 0.45, abs(vM.y)) * smoothstep(150.0, 60.0, vM.z); oCol = vec4(vec3(1.0 - 0.72 * a), 1.0); }
#endif
#else
VARY vec4 vC;
VARY vec4 vT;   // uv, mode, edge softness
VARY vec4 vBox; // local xy, half size
VARY vec2 vArc; // rings: where the part starts and how long it is, in turns
#ifdef VERT
in vec4 aI0;  // ndc xy, uv
in vec4 aI1;  // colour
in vec4 aI2;  // mode, radius/softness, part of a ring
in vec4 aI3;  // box local xy, half size
void main() { vC = aI1; vT = vec4(aI0.zw, aI2.xy); vBox = aI3; vArc = aI2.zw; gl_Position = vec4(aI0.xy, 0.0, 1.0); }
#else
out vec4 oCol;
uniform sampler2D uFont;
// pictures on touch buttons, in a square from -1 to 1 with y down; below 0 is inside
float seg(vec2 p, vec2 a, vec2 b) { vec2 q = p - a, d = b - a; return length(q - d * saturate(dot(q, d) / dot(d, d))); }
float slab(vec2 p, vec2 h, float r) { vec2 q = abs(p) - h + r; return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r; }
float flame(vec2 p, float bend) {  // from a thin tip at y = -1 to a round belly
  float t = saturate((p.y + 1.0) * 0.5), x = p.x - bend * sin((1.0 - t) * 4.2) * (1.0 - t);
  float d = abs(x) - 0.62 * pow(max(sin(3.14159 * pow(t, 1.65)), 0.0), 0.75);
  return max(d * 0.75, abs(p.y) - 1.0);
}
float icon(vec2 p, int i) {
  if (i == 0) return seg(vec2(p.x, abs(p.y)), vec2(0.42, 0.0), vec2(-0.26, 0.62)) - 0.2;
  if (i == 1) {
    float d = min(flame((p - vec2(0.06, 0.0)) / 0.95, 0.34) * 0.95, flame((p - vec2(-0.36, 0.34)) / 0.58, -0.3) * 0.58);
    return max(d, -flame((p - vec2(0.03, 0.50)) / 0.42, 0.25) * 0.42);
  }
  if (i == 2) {
    float q = length(p - vec2(1.0, 0.95)), marks = max(min(abs(q - 1.18), abs(q - 1.56)) - 0.085, 0.16 - p.y);
    vec2 c = p - vec2(0.24, -0.34);
    c = vec2(c.x * 0.87 - c.y * 0.5, c.x * 0.5 + c.y * 0.87);  // the nose points up and to the right
    float car = slab(c, vec2(0.66, 0.36), 0.16);
    car = max(car, -slab(c - vec2(0.17, 0.0), vec2(0.09, 0.25), 0.05));
    car = max(car, -slab(c + vec2(0.42, 0.0), vec2(0.06, 0.23), 0.04));
    return min(marks, car);
  }
  float r = length(p), d = abs(r - 0.55) - 0.075;
  d = min(d, max(abs(r - 0.86) - 0.075, abs(p.y) - 0.5));
  return min(d, min(seg(p, vec2(0.0, -0.24), vec2(0.0, 0.04)) - 0.085, length(p - vec2(0.0, 0.27)) - 0.09));
}
void main() {
  vec4 c = vC;
  if (vT.z > 0.5 && vT.z < 1.5) {
    float d = texture(uFont, vT.xy).r, w = max(fwidth(d) * 0.75, 0.01);
    c.a *= smoothstep(0.5 - w, 0.5 + w, d + vT.w);
  } else if (vT.z < 0.5) {
    vec2 q = abs(vBox.xy) - vBox.zw + vT.w;
    float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - vT.w;
    c.a *= saturate(0.5 - d);
  } else if (vT.z > 3.5) {  // a raised button
    float r = vBox.z, d = slab(vBox.xy, vBox.zw, vT.w), in1 = saturate(0.5 - d), y = vBox.y / r;
    float shade = slab(vBox.xy - vec2(0.0, r * 0.09), vBox.zw, vT.w);
    vec3 k = c.rgb * (1.12 - 0.30 * y);
    k = mix(k, vec3(1.0), 0.22 * smoothstep(-0.05, -0.95, y) * smoothstep(-0.10 * r, -0.16 * r, d));       // light from above
    k = mix(k, c.rgb * 0.45, smoothstep(-0.075 * r, -0.045 * r, d));                                        // dark edge
    k = mix(k, vec3(1.0), 0.55 * smoothstep(0.03 * r, 0.0, abs(d + 0.095 * r)) * smoothstep(0.7, -1.0, y)); // bright line inside it
    k = mix(k, vec3(1.0), vArc.x * 0.35);
    float a = max(in1, 0.40 * smoothstep(0.15 * r, -0.10 * r, shade));
    c = vec4(mix(vec3(0.0), k, in1 / max(a, 1e-3)), c.a * a);
  } else if (vT.z > 2.5) {
    float d = icon(vBox.xy, int(vT.w + 0.5));
    c.a *= saturate(0.5 - d / max(length(vec2(dFdx(vBox.x), dFdy(vBox.x))), 1e-5));
  } else {
    float d = length(vBox.xy) - vBox.z;  // ring
    c.a *= saturate(vT.w * 0.5 - abs(d) + 0.5);
    if (vArc.y < 0.9995) {
      float t = fract(atan(vBox.x, -vBox.y) / 6.2831853 - vArc.x);
      c.a *= vArc.y <= 0.0 ? 0.0 : saturate(min(t, vArc.y - t) * 6.2831853 * length(vBox.xy) + 0.5);
    }
  }
  oCol = c;
}
#endif
#endif
