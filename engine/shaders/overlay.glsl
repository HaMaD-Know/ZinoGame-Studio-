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
void main() {
  vec4 c = vC;
  if (vT.z > 0.5 && vT.z < 1.5) {
    float d = texture(uFont, vT.xy).r, w = max(fwidth(d) * 0.75, 0.01);
    c.a *= smoothstep(0.5 - w, 0.5 + w, d + vT.w);
  } else if (vT.z < 0.5) {
    vec2 q = abs(vBox.xy) - vBox.zw + vT.w;
    float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - vT.w;
    c.a *= saturate(0.5 - d);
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
