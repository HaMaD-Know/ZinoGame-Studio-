// Temporal anti-aliasing: reprojects the previous frame, clamps it to the local colour range and blends.
#include "common.glsl"
#include "fullscreen.glsl"
#ifdef FRAG
out vec4 oCol;
uniform sampler2D uColor, uHistory, uVelocity, uDepth;
uniform float uReset;
vec3 toY(vec3 c) { return vec3(0.25 * c.r + 0.5 * c.g + 0.25 * c.b, 0.5 * c.r - 0.5 * c.b, -0.25 * c.r + 0.5 * c.g - 0.25 * c.b); }
vec3 toR(vec3 c) { float t = c.x - c.z; return vec3(t + c.y, c.x + c.z, t - c.y); }
vec3 tm(vec3 c) { return c / (1.0 + maxc(c)); }
vec3 itm(vec3 c) { return c / max(1.0 - maxc(c), 1e-3); }
vec3 history(vec2 uv) {  // Catmull-Rom, keeps the image sharp while it moves
  vec2 sz = uScreen.xy, p = uv * sz, c = floor(p - 0.5) + 0.5, f = p - c;
  vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f), w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f);
  vec2 w12 = w1 + w2, t0 = (c - 1.0) / sz, t3 = (c + 2.0) / sz, t12 = (c + w2 / w12) / sz;
  vec3 r = textureLod(uHistory, vec2(t12.x, t0.y), 0.0).rgb * w12.x * w0.y + textureLod(uHistory, vec2(t0.x, t12.y), 0.0).rgb * w0.x * w12.y + textureLod(uHistory, t12, 0.0).rgb * w12.x * w12.y + textureLod(uHistory, vec2(t3.x, t12.y), 0.0).rgb * w3.x * w12.y + textureLod(uHistory, vec2(t12.x, t3.y), 0.0).rgb * w12.x * w3.y;
  float w = w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y;
  return max(r / w, 0.0);
}
void main() {
  ivec2 px = ivec2(gl_FragCoord.xy), mx = ivec2(uScreen.xy) - 1, best = px;
  float bd = 2.0;
  vec3 m1 = vec3(0.0), m2 = vec3(0.0), cur = vec3(0.0);
  for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {
    ivec2 q = clamp(px + ivec2(x, y), ivec2(0), mx);
    float d = texelFetch(uDepth, q, 0).r;
    if (d < bd) { bd = d; best = q; }
    vec3 c = toY(tm(max(texelFetch(uColor, q, 0).rgb, 0.0)));
    m1 += c; m2 += c * c;
    if (x == 0 && y == 0) cur = c;
  }
  vec2 vel;
  if (bd >= 1.0) { vec3 w = worldFromDepth(vUV, 1.0); vec4 p = uPrevViewProj * vec4(w, 1.0); vec4 n = uViewProjNJ * vec4(w, 1.0); vel = (n.xy / n.w - p.xy / p.w) * 0.5; }
  else vel = texelFetch(uVelocity, best, 0).rg;
  vec2 uv = vUV - vel;
  m1 /= 9.0; m2 = sqrt(max(m2 / 9.0 - m1 * m1, 0.0));
  float speed = length(vel * uScreen.xy);
  float g = mix(1.35, 0.9, saturate(speed * 0.1));
  if (uReset > 0.5 || any(greaterThan(abs(uv - 0.5), vec2(0.5)))) { oCol = vec4(itm(toR(cur)), 1.0); return; }
  vec3 h = toY(tm(history(uv))), e = m2 * g + 1e-4, dl = h - m1, ts = abs(dl / e);
  float k = max(ts.x, max(ts.y, ts.z));
  if (k > 1.0) h = m1 + dl / k;
  float a = mix(0.06, 0.14, saturate(speed * 0.04));
  oCol = vec4(itm(toR(mix(h, cur, a))), 1.0);
}
#endif
