// Fog and light shafts. MARCH: half-res ray march through the shadow maps. Otherwise composites over the scene.
#include "common.glsl"
#include "fullscreen.glsl"
#ifdef FRAG
out vec4 oCol;
uniform sampler2D uDepth;
#ifdef MARCH
#include "lighting.glsl"
void main() {
  float d = textureLod(uDepth, vUV, 0.0).r, z = linearZ(d);
  vec3 P = worldFromDepth(vUV, d), v = P - uCamPos.xyz;
  float full = length(v), reach = min(full, uFogColor.w);
  vec3 dir = v / full, sum = vec3(0.0);
  float T = 1.0, prev = 0.0, j = ign(gl_FragCoord.xy), g = 0.72, c = dot(dir, uSunDir.xyz);
  float ph = (1.0 - g * g) / (4.0 * PI * pow(1.0 + g * g - 2.0 * g * c, 1.5)) * 0.75 + 0.25 / (4.0 * PI);
  vec3 amb = textureLod(uIrr, vec3(dir.x, 0.25, dir.z), 0.0).rgb * 0.5;
  bool under = uWaterInfo.y > 0.5;
  for (int i = 0; i < FOG_STEPS; i++) {
    float k = (float(i) + j) / float(FOG_STEPS), t = reach * k * k, dt = max(t - prev, 0.0);
    vec3 p = uCamPos.xyz + dir * t;
    prev = t;
    float dens = uFog.x * exp(-max(p.y - uFog.z, -8.0) * uFog.y);
    dens *= 0.65 + 0.7 * textureLod(uNoise3, p * 0.03 + vec3(uWind.x, 0.0, uWind.y) * uCamPos.w * 0.01, 0.0).a;
    if (under) dens = 0.06;
    float ext = exp(-dens * dt), sh = sunShadow(p, uSunDir.xyz, gl_FragCoord.xy) * cloudShadow(p);
    vec3 L = uSunColor.rgb * sh * ph * uFog.w * 2.0 + amb;
#ifdef LOCAL_FOG
    vec4 cl = uViewProj * vec4(p, 1.0);
    ivec3 cc = clusterOf(cl.xy / max(cl.w, 1e-3) * 0.5 + 0.5, cl.w);
    int n = uMisc.z < 0.5 ? 0 : int(clusterByte(cc, 0));
    for (int q = 1; q <= n && q < 9; q++) {
      int id = int(clusterByte(cc, q));
      vec4 a = texelFetch(uLights, ivec2(0, id), 0), b = texelFetch(uLights, ivec2(1, id), 0), e = texelFetch(uLights, ivec2(2, id), 0), f = texelFetch(uLights, ivec2(3, id), 0);
      vec3 to = a.xyz - p; float dist = length(to), att = sq(saturate(1.0 - sq(sq(dist / a.w)))) / max(dist * dist, 0.25);
      vec3 l = to / dist;
      if (b.w > 0.5) att *= sq(saturate((dot(-l, e.xyz) - e.w) / max(f.x - e.w, 1e-3)));
      if (att > 1e-4 && f.y >= 0.0) { vec4 s = uLocalShadow[int(f.y) + (b.w > 0.5 ? 0 : cubeFace(-l))] * vec4(p, 1.0); s.xyz = s.xyz / s.w * 0.5 + 0.5; att *= texture(uLocalMap, vec4(s.xy, f.y + (b.w > 0.5 ? 0.0 : float(cubeFace(-l))), s.z - 0.001)); }
      L += b.rgb * att * 0.10;
    }
#endif
    sum += T * L * uFogColor.rgb * (1.0 - ext); T *= ext;
  }
  if (full > reach && !under) {  // beyond the march: closed-form fog
    vec4 a = heightFog(P, 0.75), b = heightFog(uCamPos.xyz + dir * reach, 0.75);
    sum += T * max(a.rgb - b.rgb, 0.0); T *= a.a / max(b.a, 1e-3);
  }
  if (d >= 1.0) { float keep = smoothstep(0.0, 0.35, dir.y); T = mix(max(T, 0.35), 1.0, keep); sum *= mix(0.65, 1.0, keep * 0.5); }
  oCol = vec4(sum, T);
}
#else
uniform sampler2D uFogTex;
uniform float uAnalytic;
#include "lighting.glsl"
void main() {
  float d = textureLod(uDepth, vUV, 0.0).r, z = linearZ(d);
  if (uAnalytic > 0.5) {
    vec3 P = worldFromDepth(vUV, d);
    vec4 f = heightFog(P, 0.8);
    if (d >= 1.0) { float keep = smoothstep(0.0, 0.35, normalize(P - uCamPos.xyz).y); f = mix(vec4(f.rgb * 0.65, max(f.a, 0.35)), vec4(0.0, 0.0, 0.0, 1.0), keep); }
    oCol = f;
    return;
  }
  vec2 px = 1.0 / vec2(textureSize(uFogTex, 0)), o = (vec2(ign(gl_FragCoord.xy), ign(gl_FragCoord.yx + 9.0)) - 0.5);
  vec4 s = vec4(0.0);
  float w = 0.0;
  for (int i = 0; i < 5; i++) {
    vec2 uv = vUV + (o + (i == 0 ? vec2(0.0) : vec2(i < 3 ? 1.0 : -1.0, (i & 1) == 0 ? 1.0 : -1.0) * 0.9)) * px;
    float k = exp(-abs(linearZ(textureLod(uDepth, uv, 0.0).r) - z) / z * 8.0) + 1e-3;
    s += textureLod(uFogTex, uv, 0.0) * k; w += k;
  }
  oCol = s / w;
}
#endif
#endif
