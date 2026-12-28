// Water: Gerstner waves, refraction with depth absorption, screen-space + sky reflections, foam and caustic glints.
#include "common.glsl"
VARY vec3 vW;
VARY vec2 vFlat;
VARY float vCrest;
uniform vec4 uWaterBox;    // centre xz, half size xz
uniform vec4 uWaterParam;  // level, wave height, wave length, speed
uniform vec4 uWaterColor;  // rgb, w = clarity in metres
uniform float uWaterRot;
#ifdef VERT
in vec3 aPos;
void wave(inout vec3 p, inout float crest, vec2 xz, vec2 d, float len, float amp, float t) {
  float k = 2.0 * PI / len, f = k * dot(d, xz) - sqrt(9.8 * k) * t;
  p.xz += d * amp * cos(f) * 0.75;
  p.y += amp * sin(f);
  crest += sin(f) * 0.25;
}
void main() {
  vec2 xz = floor(uCamPos.xz * 2.0) * 0.5 + aPos.xz;
  vec3 p = vec3(xz.x, uWaterParam.x, xz.y);
  float t = uCamPos.w * uWaterParam.w, c = 0.0, L = uWaterParam.z, A = uWaterParam.y * exp(-length(aPos.xz) * 0.004);
  wave(p, c, xz, normalize(vec2(1.0, 0.35)), L, A * 0.42, t);
  wave(p, c, xz, normalize(vec2(-0.45, 1.0)), L * 0.61, A * 0.27, t);
  wave(p, c, xz, normalize(vec2(0.75, -0.9)), L * 0.37, A * 0.17, t);
  wave(p, c, xz, normalize(vec2(-1.0, -0.25)), L * 0.21, A * 0.09, t);
  vW = p; vFlat = xz; vCrest = c;
  gl_Position = uViewProj * vec4(p, 1.0);
}
#else
#include "lighting.glsl"
out vec4 oColor;
uniform sampler2D uSceneColor, uSceneDepth;
#ifdef RAYS
#include "rays.glsl"
#endif
vec2 slope(vec2 xz, vec2 d, float len, float amp, float t) {
  float k = 2.0 * PI / len;
  return d * k * amp * cos(k * dot(d, xz) - sqrt(9.8 * k) * t);
}
vec3 ripple(vec2 p, float t) {
  vec3 s = vec3(0.0);
  float a = 1.0, f = 0.55;
  for (int i = 0; i < 5; i++) {
    float an = float(i) * 2.4, v = dot(p, vec2(cos(an), sin(an))) * f * 2.4 + t * (0.9 + float(i) * 0.33) + 1.5 * vnoise(vec3(p * f * 0.7, float(i) * 3.0 + t * 0.12));
    s.xy += vec2(cos(an), sin(an)) * cos(v) * a; f *= 1.75; a *= 0.72;
  }
  return s;
}
void main() {
  vec2 rel = vFlat - uWaterBox.xy, rr = vec2(rel.x * cos(uWaterRot) - rel.y * sin(uWaterRot), rel.x * sin(uWaterRot) + rel.y * cos(uWaterRot));
  if (any(greaterThan(abs(rr), uWaterBox.zw))) discard;
  float t = uCamPos.w * uWaterParam.w, z = linearZ(gl_FragCoord.z), chop = 0.035 + 0.055 * saturate(uWaterParam.y * 2.0);
  float L = uWaterParam.z, A = uWaterParam.y * exp(-length(vFlat - uCamPos.xz) * 0.004);
  vec2 sl = slope(vFlat, normalize(vec2(1.0, 0.35)), L, A * 0.42, t) + slope(vFlat, normalize(vec2(-0.45, 1.0)), L * 0.61, A * 0.27, t)
          + slope(vFlat, normalize(vec2(0.75, -0.9)), L * 0.37, A * 0.17, t) + slope(vFlat, normalize(vec2(-1.0, -0.25)), L * 0.21, A * 0.09, t);
  vec3 g = normalize(vec3(-sl.x, 1.0, -sl.y));
  vec2 rp = ripple(vFlat, t).xy * chop * exp(-z * 0.012);
  vec3 N = normalize(vec3(g.x + rp.x, g.y, g.z + rp.y)), V = normalize(uCamPos.xyz - vW);
  bool under = V.y < 0.0 && uCamPos.y < vW.y;
  if (under) N = -N;
  vec2 uv = gl_FragCoord.xy * uScreen.zw;
  vec2 ruv = clamp(uv + N.xz * 0.45 * vec2(1.0, 1.0) / max(z * 0.35, 1.5), 0.002, 0.998);
  float bd = linearZ(textureLod(uSceneDepth, ruv, 0.0).r);
  if (bd < z) { ruv = uv; bd = linearZ(textureLod(uSceneDepth, uv, 0.0).r); }
  float thick = max(bd - z, 0.0);
  vec3 floorPos = worldFromDepth(ruv, textureLod(uSceneDepth, ruv, 0.0).r);
  float depthY = max(vW.y - floorPos.y, 0.0);
  float sh = sunShadow(vW, vec3(0.0, 1.0, 0.0), gl_FragCoord.xy) * cloudShadow(vW);
  vec3 absorb = exp(-thick * (1.0 - uWaterColor.rgb * 0.85) * 2.2 / max(uWaterColor.w, 0.1));
  vec3 back = textureLod(uSceneColor, ruv, 0.0).rgb;
  float ca = pow(saturate(1.0 - abs(sin(floorPos.x * 1.7 + rp.x * 40.0 + t) + sin(floorPos.z * 1.9 + rp.y * 40.0 - t * 0.8)) * 0.6), 5.0);
  back *= 1.0 + ca * sh * 1.4 * exp(-depthY * 0.6) * saturate(depthY * 3.0);
  vec3 irr = textureLod(uIrr, vec3(0.0, 1.0, 0.0), 0.0).rgb;
  vec3 scatter = uWaterColor.rgb * uWaterColor.rgb * (irr * 0.5 + uSunColor.rgb * sh * max(uSunDir.y, 0.0) * 0.07 + uSunColor.rgb * sh * pow(saturate(dot(V, -uSunDir.xyz)), 4.0) * 0.12 * saturate(vCrest + 0.4));
  vec3 body = back * absorb + scatter * (1.0 - absorb);
  vec3 R = reflect(-V, N);
  if (!under) R.y = abs(R.y);
  vec3 refl = envRadiance(R, 0.12);
#ifdef WATER_SSR
  vec3 ro = vW + N * 0.05, rd = R;
  float st = 0.35 + z * 0.02, hit = 0.0, len = st * (0.5 + ign(gl_FragCoord.xy));
  vec2 huv = vec2(0.0);
  for (int i = 0; i < 28; i++) {
    vec4 c = uViewProj * vec4(ro + rd * len, 1.0);
    if (c.w <= 0.0) break;
    huv = c.xy / c.w * 0.5 + 0.5;
    if (any(greaterThan(abs(huv - 0.5), vec2(0.5)))) break;
    float sd = textureLod(uSceneDepth, huv, 0.0).r, diff = c.w - linearZ(sd);
    if (sd < 1.0 && diff > 0.0 && diff < st * 2.5 + 0.4) { hit = 1.0; break; }
    len += st; st *= 1.13;
  }
#ifdef RAYS
  RayHit rh;
  if (!under && rayTrace(ro, rd, 500.0, RAY_NEAREST, rh)) {
    Surf rs = raySurface(rh, ro, rd);
    refl = min(rs.emissive + rayDirect(rs, -rd, vec4(ign(gl_FragCoord.xy + 3.0)), 0.0, false) + rs.albedo * skyLight(rs) * 0.7 * uGround.w, vec3(40.0));
  }
#endif
  if (hit > 0.0) { vec2 e = smoothstep(vec2(0.0), vec2(0.12), huv) * smoothstep(vec2(0.0), vec2(0.12), 1.0 - huv); refl = mix(refl, textureLod(uSceneColor, huv, 0.0).rgb, e.x * e.y); }
#endif
  float nv = saturate(dot(N, V)), F = under ? mix(0.02, 1.0, smoothstep(0.75, 0.6, nv)) : 0.02 + 0.98 * pow(1.0 - nv, 5.0);
  vec3 c = mix(body, refl, F);
  Surf s = Surf(vW, N, vec3(0.0), vec3(0.0), 0.0, 0.09, 1.0, MODEL_STANDARD);
  c += uSunColor.rgb * sh * brdfDirect(s, V, uSunDir.xyz, 1.0) + clusteredLights(s, V, uv, z);
  // foam where the water is shallow and on wave crests
  float fn = vnoise(vec3(vFlat * 1.8 + rp * 6.0, t * 0.25)) * 0.6 + vnoise(vec3(vFlat * 5.0 - rp * 6.0, t * 0.4)) * 0.4;
  float foam = smoothstep(0.55, 0.0, depthY + sin(t * 1.3 + fn * 5.0) * 0.08) * smoothstep(0.30, 0.62, fn) * step(0.01, uWaterParam.y);
  foam = max(foam, smoothstep(0.42, 0.75, vCrest * saturate(uWaterParam.y)) * smoothstep(0.45, 0.75, fn) * 0.8);
  c = mix(c, vec3(0.85, 0.9, 0.92) * (irr + uSunColor.rgb * sh * max(uSunDir.y, 0.0) / PI), saturate(foam) * 0.85);
  c = mix(back, c, smoothstep(0.0, 0.06, thick));
  vec4 fog = heightFog(vW, sh);
  oColor = vec4(c * fog.a + fog.rgb, 1.0);
}
#endif
