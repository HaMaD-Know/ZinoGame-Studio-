// Scene lighting: cascaded sun shadows, clustered point/spot lights and sky image-based lighting.
#include "brdf.glsl"
uniform sampler2DArrayShadow uShadow;
uniform sampler2DArray uShadowRaw;
uniform sampler2DArrayShadow uLocalMap;
uniform sampler2D uLights;
uniform highp usampler2D uClusters;
uniform samplerCube uEnv, uIrr;
uniform highp sampler3D uNoise3;

vec2 vogel(int i, int n, float phi) {
  float r = sqrt((float(i) + 0.5) / float(n)), a = float(i) * 2.39996323 + phi;
  return r * vec2(cos(a), sin(a));
}
float cloudShadow(vec3 p) {
  if (uSkyB.w <= 0.0 || uSkyB.x <= 0.0) return 1.0;
  vec2 q = (p.xz + uSunDir.xz / max(uSunDir.y, 0.15) * (400.0 - p.y)) / 900.0 + uCamPos.w * uWind.xy * 0.004;
  float n = textureLod(uNoise3, vec3(q, 0.37), 0.0).r;
  return 1.0 - uSkyB.w * smoothstep(1.0 - uSkyB.x * 0.9, 1.25 - uSkyB.x * 0.9, n);
}
float sunShadow(vec3 p, vec3 N, vec2 px) {
  float z = dot(p - uCamPos.xyz, -vec3(uView[0][2], uView[1][2], uView[2][2]));
  int count = int(uMisc.w), c = 0;
  float dither = ign(px);
  for (int i = 0; i < 3; i++) if (z > uCascadeSplit[i] * (0.9 + 0.1 * dither)) c = i + 1;
  if (c >= count) return 1.0;
  float nl = saturate(dot(N, uSunDir.xyz)), texel = uCascadeTexel[c];
  vec3 q = p + N * texel * (1.0 + 2.0 * (1.0 - nl)) + uSunDir.xyz * texel;
  vec3 s = (uCascade[c] * vec4(q, 1.0)).xyz * 0.5 + 0.5;
  if (any(greaterThan(abs(s.xy - 0.5), vec2(0.499))) || s.z > 1.0) return 1.0;
  float phi = dither * 2.0 * PI, size = 1.0 / float(textureSize(uShadow, 0).x);
  float radius = max(uSunDir.w * 0.035 / texel, 1.3) * size;
#ifdef SOFT_SHADOWS  // contact hardening: blur grows with the distance to whatever casts the shadow
  float blocker = 0.0, hits = 0.0, range = 400.0;
  float search = clamp(uSunDir.w * 0.9 / texel, 2.0, 24.0) * size;
  for (int i = 0; i < 8; i++) {
    float d = textureLod(uShadowRaw, vec3(s.xy + vogel(i, 8, phi) * search, float(c)), 0.0).r;
    if (d < s.z - 0.0004) { blocker += d; hits += 1.0; }
  }
  if (hits == 0.0) return 1.0;
  float gap = (s.z - blocker / hits) * range;
  radius = clamp(gap * uSunDir.w * 0.09 / texel, 1.1, 24.0) * size;
#endif
  float sh = 0.0;
  for (int i = 0; i < SHADOW_TAPS; i++) sh += texture(uShadow, vec4(s.xy + vogel(i, SHADOW_TAPS, phi) * radius, float(c), s.z));
  sh /= float(SHADOW_TAPS);
  return c == count - 1 ? mix(sh, 1.0, smoothstep(0.8, 1.0, z / uCascadeSplit[c])) : sh;
}
float localShadow(int idx, vec3 p, vec3 N, vec3 L, float dist, vec2 px) {
  vec4 s = uLocalShadow[idx] * vec4(p + N * (0.02 + 0.012 * dist) + L * 0.02, 1.0);
  if (s.w <= 0.0) return 1.0;
  s.xyz = s.xyz / s.w * 0.5 + 0.5;
  if (any(greaterThan(abs(s.xy - 0.5), vec2(0.5)))) return 1.0;
  float phi = ign(px) * 2.0 * PI, sh = 0.0, size = 2.2 / float(textureSize(uLocalMap, 0).x);
  for (int i = 0; i < 6; i++) sh += texture(uLocalMap, vec4(s.xy + vogel(i, 6, phi) * size, float(idx), s.z - 0.0006));
  return sh / 6.0;
}
// Which face of a point light's six shadow layers sees this direction
int cubeFace(vec3 d) {
  vec3 a = abs(d);
  if (a.x >= a.y && a.x >= a.z) return d.x > 0.0 ? 0 : 1;
  if (a.y >= a.z) return d.y > 0.0 ? 2 : 3;
  return d.z > 0.0 ? 4 : 5;
}
ivec3 clusterOf(vec2 uv, float z) {
  return ivec3(clamp(vec3(uv * vec2(16.0, 9.0), log2(max(z, 0.01)) * uZ.z + uZ.w), vec3(0.0), vec3(15.0, 8.0, 23.0)));
}
uint clusterByte(ivec3 c, int i) {
  uvec4 t = texelFetch(uClusters, ivec2(c.x * 8 + i / 4, c.z * 9 + c.y), 0);
  return t[i & 3];
}
vec3 localLight(int id, Surf s, vec3 V, vec2 px, bool shadows) {
  vec4 a = texelFetch(uLights, ivec2(0, id), 0), b = texelFetch(uLights, ivec2(1, id), 0);
  vec4 c = texelFetch(uLights, ivec2(2, id), 0), d = texelFetch(uLights, ivec2(3, id), 0);
  vec3 to = a.xyz - s.pos;
  float dist = length(to);
  if (dist > a.w) return vec3(0.0);
  vec3 L = to / max(dist, 1e-4);
  float att = sq(saturate(1.0 - sq(sq(dist / a.w)))) / max(dist * dist, d.z * d.z);
  if (b.w > 0.5) att *= sq(saturate((dot(-L, c.xyz) - c.w) / max(d.x - c.w, 1e-3)));
  if (att <= 0.0) return vec3(0.0);
  if (shadows && d.y >= 0.0) att *= localShadow(int(d.y) + (b.w > 0.5 ? 0 : cubeFace(-L)), s.pos, s.N, L, dist, px);
  return b.rgb * att * brdfDirect(s, V, L, 1.0);
}
vec3 clusteredLights(Surf s, vec3 V, vec2 uv, float z) {
  vec3 sum = vec3(0.0);
  if (uMisc.z < 0.5) return sum;
  ivec3 c = clusterOf(uv, z);
  int n = int(clusterByte(c, 0));
  for (int i = 1; i <= n && i < 32; i++) sum += localLight(int(clusterByte(c, i)), s, V, uv * uScreen.xy, true);
  return sum;
}
vec3 envSpecular(Surf s, vec3 V, vec3 radiance) {
  float nv = saturate(dot(s.N, V));
  vec3 f0 = mix(vec3(0.04), s.albedo, s.metallic);
  vec2 ab = envBRDF(s.rough, nv);
  vec3 fss = f0 * ab.x + ab.y;
  float ems = 1.0 - (ab.x + ab.y);  // light that bounced more than once inside the microfacets
  return radiance * fss * (1.0 + ems * (f0 + (1.0 - f0) / 21.0));
}
vec3 envRadiance(vec3 R, float rough) { return textureLod(uEnv, R, sqrt(rough) * 1.1 * 5.0).rgb; }
vec3 skyLight(Surf s) {
  vec3 irr = textureLod(uIrr, s.N, 0.0).rgb;
  return s.model == MODEL_FOLIAGE ? mix(irr, textureLod(uIrr, -s.N, 0.0).rgb, 0.35) : irr;
}
vec3 ambientLight(Surf s, vec3 V, float ao, vec3 radiance, vec3 irr, vec3 coat) {
  vec3 kd = s.albedo * (1.0 - s.metallic);
  vec3 multi = max(vec3(ao), ((ao * (2.0404 * s.albedo - 0.3324) + (-4.7951 * s.albedo + 0.6417)) * ao + (2.7552 * s.albedo + 0.6903)) * ao);
  float nv = saturate(dot(s.N, V));
  float so = saturate(pow(nv + ao, exp2(-16.0 * s.rough - 1.0)) - 1.0 + ao);
  if (s.model == MODEL_TOON) {
    float rim = smoothstep(0.62, 0.7, 1.0 - nv);
    return kd * irr * mix(ao, 1.0, 0.4) + rim * irr * 0.45;
  }
  vec3 c = kd * irr * multi + envSpecular(s, V, radiance) * so;
  if (s.model == MODEL_CLEARCOAT) {
    float fc = 0.04 + 0.96 * pow(1.0 - nv, 5.0);
    c = c * (1.0 - fc) + coat * fc * so;
  }
  return c * uGround.w;
}
vec3 ambientLight(Surf s, vec3 V, float ao, vec3 radiance) {
  return ambientLight(s, V, ao, radiance, skyLight(s), s.model == MODEL_CLEARCOAT ? envRadiance(reflect(-V, s.N), 0.08) : vec3(0.0));
}
// Fog without a ray march: exponential in height, coloured by the sky behind it and the sun
vec4 heightFog(vec3 p, float shadow) {
  vec3 v = p - uCamPos.xyz;
  float dist = length(v), dy = v.y * uFog.y;
  float base = uFog.x * exp(-max(uCamPos.y - uFog.z, -10.0) * uFog.y);
  float f = base * dist * (abs(dy) > 1e-3 ? (1.0 - exp(-dy)) / dy : 1.0);
  float T = exp(-min(f, 30.0));
  vec3 d = v / max(dist, 1e-4);
  vec3 amb = textureLod(uIrr, vec3(d.x, 0.25, d.z), 0.0).rgb / PI * 1.6;
  float ph = 0.08 + uFog.w * pow(saturate(dot(d, uSunDir.xyz) * 0.5 + 0.5), 8.0) * 0.55;
  return vec4((amb + uSunColor.rgb * ph * shadow * 0.25) * uFogColor.rgb * (1.0 - T), T);
}
