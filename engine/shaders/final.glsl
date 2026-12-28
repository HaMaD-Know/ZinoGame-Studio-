// Final image: sharpening, bloom, exposure, film tone curve, colour grading, lens effects and selection outline.
#include "common.glsl"
#include "fullscreen.glsl"
#ifdef FRAG
out vec4 oCol;
uniform sampler2D uSrc, uBloom, uExposure, uMask, uDepth;
uniform vec4 uGrade;    // saturation, contrast, warmth, vignette
uniform vec4 uLens;     // bloom amount, grain, chromatic aberration, sharpen
uniform vec4 uOutline;  // colour, on/off
uniform int uTone;
uniform vec2 uOutPx;
vec3 aces(vec3 c) {  // Stephen Hill's fit of the ACES reference transform
  c = mat3(0.59719, 0.07600, 0.02840, 0.35458, 0.90834, 0.13383, 0.04823, 0.01566, 0.83777) * c;
  c = (c * (c + 0.0245786) - 0.000090537) / (c * (0.983729 * c + 0.4329510) + 0.238081);
  return saturate(mat3(1.60475, -0.10208, -0.00327, -0.53108, 1.10813, -0.07276, -0.07367, -0.00605, 1.07602) * c);
}
vec3 agx(vec3 c) {  // softer, more photographic highlights
  c = mat3(0.842479, 0.0423283, 0.0423756, 0.0784336, 0.878469, 0.0784336, 0.0792237, 0.0791661, 0.879143) * c;
  c = clamp((log2(max(c, 1e-10)) + 12.47393) / 16.5, 0.0, 1.0);
  vec3 x2 = c * c, x4 = x2 * x2;
  c = 15.5 * x4 * x2 - 40.14 * x4 * c + 31.96 * x4 - 6.868 * x2 * c + 0.4298 * x2 + 0.1191 * c - 0.00232;
  c = pow(max(c, 0.0), vec3(1.25)); float l = luma(c); c = l + 1.25 * (c - l);
  c = mat3(1.19688, -0.0528968, -0.0529716, -0.0980209, 1.15190, -0.0980434, -0.0990297, -0.0989612, 1.15107) * c;
  return pow(saturate(c), vec3(2.2));
}
vec3 tap(vec2 uv) { return textureLod(uSrc, uv, 0.0).rgb; }
void main() {
  vec2 uv = vUV, q = uv - 0.5;
  if (uWaterInfo.y > 0.5) uv += vec2(sin(uv.y * 22.0 + uCamPos.w * 2.0), cos(uv.x * 19.0 + uCamPos.w * 1.7)) * 0.0022;
  vec3 c = tap(uv);
  if (uLens.z > 0.0) { vec2 o = q * dot(q, q) * uLens.z * 0.02; c.r = tap(uv + o).r; c.b = tap(uv - o).b; }
  float expo = texelFetch(uExposure, ivec2(0), 0).r;
  if (uLens.w > 0.0) {  // contrast-adaptive sharpening
    vec3 a = tap(uv + vec2(0.0, uScreen.w)), b = tap(uv - vec2(0.0, uScreen.w)), d = tap(uv + vec2(uScreen.z, 0.0)), e = tap(uv - vec2(uScreen.z, 0.0));
    float k = expo; vec3 lc = c * k / (1.0 + c * k), la = a * k / (1.0 + a * k), lb = b * k / (1.0 + b * k), ld = d * k / (1.0 + d * k), le = e * k / (1.0 + e * k);
    vec3 mn = min(lc, min(min(la, lb), min(ld, le))), mx = max(lc, max(max(la, lb), max(ld, le)));
    vec3 w = -sqrt(saturate(min(mn, 1.0 - mx) / max(mx, 1e-4))) * 0.2 * uLens.w;
    lc = clamp((lc + (la + lb + ld + le) * w) / (1.0 + 4.0 * w), mn, mx); c = lc / max(1.0 - lc, 1e-3) / k;
  }
  c = mix(c, textureLod(uBloom, uv, 0.0).rgb, uLens.x);
  c *= expo;
  if (uWaterInfo.y > 0.5) c *= uUnderwater.rgb;
  c *= vec3(1.0 + uGrade.z * 0.12, 1.0, 1.0 - uGrade.z * 0.12);
  c *= 1.0 - uGrade.w * smoothstep(0.25, 0.95, length(q * vec2(1.05, 1.0)) * 1.3);
  c = uTone == 0 ? aces(c * 1.35) : uTone == 1 ? agx(c) : saturate(c);
  c = mix(vec3(luma(c)), c, uGrade.x);
  c = pow(saturate(c), vec3(1.0 / 2.2));
  c = saturate((c - 0.5) * uGrade.y + 0.5);
  float n = hash12(gl_FragCoord.xy + fract(uCamPos.w) * 91.0) - 0.5;
  c += n * (uLens.y * 0.06 * (1.0 - luma(c) * 0.6) + 1.0 / 255.0);
  if (uOutline.a > 0.0) {
    float m = textureLod(uMask, vUV, 0.0).r, e = 0.0;
    for (int i = 0; i < 12; i++) { float a = float(i) * PI / 6.0; e = max(e, textureLod(uMask, vUV + vec2(cos(a), sin(a)) * uOutPx * 2.2, 0.0).r); }
    c = mix(c, uOutline.rgb, saturate(e - m) * uOutline.a);
    c = mix(c, uOutline.rgb, m * 0.06);
  }
  oCol = vec4(c, 1.0);
}
#endif
