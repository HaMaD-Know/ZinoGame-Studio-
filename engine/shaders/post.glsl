// Small post passes. PASS 0: bloom down, 1: bloom up, 2: log luminance, 3: exposure adaptation, 4: depth of field, 5: motion blur, 6: copy.
#include "common.glsl"
#include "fullscreen.glsl"
#ifdef FRAG
out vec4 oCol;
uniform sampler2D uSrc, uAux, uDepth;
uniform vec4 uP;
#if PASS == 0
vec3 s(vec2 o) { return textureLod(uSrc, vUV + o * uP.xy, 0.0).rgb; }
vec3 k(vec3 c) { return c / (1.0 + luma(c) * uP.z); }
void main() {
  vec3 a = s(vec2(-2, -2)), b = s(vec2(0, -2)), c = s(vec2(2, -2)), d = s(vec2(-2, 0)), e = s(vec2(0)), f = s(vec2(2, 0)), g = s(vec2(-2, 2)), h = s(vec2(0, 2)), i = s(vec2(2, 2));
  vec3 j = s(vec2(-1, -1)), l = s(vec2(1, -1)), m = s(vec2(-1, 1)), n = s(vec2(1, 1));
  vec3 r = k((j + l + m + n) * 0.25) * 0.5 + k((a + b + d + e) * 0.25) * 0.125 + k((b + c + e + f) * 0.25) * 0.125 + k((d + e + g + h) * 0.25) * 0.125 + k((e + f + h + i) * 0.25) * 0.125;
  oCol = vec4(max(r, 0.0), 1.0);
}
#elif PASS == 1
vec3 s(vec2 o) { return textureLod(uSrc, vUV + o * uP.xy, 0.0).rgb; }
void main() {
  vec3 c = s(vec2(0)) * 4.0 + (s(vec2(1, 0)) + s(vec2(-1, 0)) + s(vec2(0, 1)) + s(vec2(0, -1))) * 2.0 + s(vec2(1, 1)) + s(vec2(-1, 1)) + s(vec2(1, -1)) + s(vec2(-1, -1));
  oCol = vec4(c / 16.0 * uP.z, 1.0);
}
#elif PASS == 2
void main() {
  float l = 0.0;
  for (int i = 0; i < 4; i++) l += log2(max(luma(textureLod(uSrc, vUV + (vec2(float(i & 1), float(i >> 1)) - 0.5) * uP.xy, 0.0).rgb), 1e-4));
  oCol = vec4(l * 0.25, 0.0, 0.0, 1.0);
}
#elif PASS == 3
void main() {  // uP: dt, min EV, max EV, compensation
  float l = 0.0, w = 0.0;
  for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
    vec2 uv = (vec2(float(x), float(y)) + 0.5) / 8.0;
    float k = exp(-dot(uv - 0.5, uv - 0.5) * 3.0);
    l += textureLod(uSrc, uv, 3.0).r * k; w += k;
  }
  float ev = clamp(l / w, uP.y, uP.z), target = 0.18 * exp2(uP.w) / exp2(ev), prev = texelFetch(uAux, ivec2(0), 0).r;
  if (!(prev > 0.0) || uP.x < 0.0) { oCol = vec4(target); return; }
  oCol = vec4(exp2(mix(log2(prev), log2(target), 1.0 - exp(-uP.x * (target < prev ? 3.0 : 1.4)))));
}
#elif PASS == 4
float coc(vec2 uv) { float z = linearZ(textureLod(uDepth, uv, 0.0).r); return clamp((z - uP.x) / z * uP.y, -1.0, 1.0); }
void main() {  // uP: focus distance, strength
  float c = coc(vUV), rad = 11.0 * uScreen.y / 1080.0;
  vec3 s = textureLod(uSrc, vUV, 0.0).rgb; float w = 1.0, ph = ign(gl_FragCoord.xy) * 6.283;
  for (int i = 0; i < 40; i++) {
    float r = sqrt((float(i) + 0.5) / 40.0), a = float(i) * 2.39996323 + ph;
    vec2 uv = vUV + vec2(cos(a), sin(a)) * r * rad * uScreen.zw;
    float k = coc(uv), reach = k > c ? min(abs(k), abs(c) * 2.0) : abs(k), t = smoothstep(r - 0.12, r + 0.12, reach);
    vec3 q = textureLod(uSrc, uv, 0.0).rgb;
    t *= 1.0 + saturate(luma(q) * 0.15) * 2.0;
    s += q * t; w += t;
  }
  oCol = vec4(s / w, 1.0);
}
#elif PASS == 5
void main() {  // uAux = velocity, uP.x = shutter
  vec2 v = textureLod(uAux, vUV, 0.0).rg;
  float d = textureLod(uDepth, vUV, 0.0).r;
  if (d >= 1.0) { vec3 w = worldFromDepth(vUV, 1.0); vec4 p = uPrevViewProj * vec4(w, 1.0), n = uViewProjNJ * vec4(w, 1.0); v = (n.xy / n.w - p.xy / p.w) * 0.5; }
  v *= uP.x; float l = length(v * uScreen.xy); v *= min(1.0, 40.0 / max(l, 1e-3));
  vec3 s = textureLod(uSrc, vUV, 0.0).rgb;
  if (l < 0.75) { oCol = vec4(s, 1.0); return; }
  float w = 1.0, j = ign(gl_FragCoord.xy) - 0.5, z = linearZ(d);
  for (int i = -4; i <= 4; i++) {
    vec2 uv = vUV + v * ((float(i) + j) / 9.0);
    float k = linearZ(textureLod(uDepth, uv, 0.0).r) < z * 0.92 ? saturate(length(textureLod(uAux, uv, 0.0).rg * uScreen.xy) * 0.3) : 1.0;
    s += textureLod(uSrc, uv, 0.0).rgb * k; w += k;
  }
  oCol = vec4(s / w, 1.0);
}
#else
void main() { oCol = textureLod(uSrc, vUV, 0.0); }
#endif
#endif
