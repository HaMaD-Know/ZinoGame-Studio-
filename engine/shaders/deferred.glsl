// Lights every opaque pixel from the G-buffer: sun, local lights, sky, ambient occlusion and reflections.
#include "common.glsl"
#include "fullscreen.glsl"
#ifdef FRAG
#include "lighting.glsl"
uniform sampler2D uG0, uG1, uG2, uDepth, uAO, uSSR;
out vec4 oColor;
#ifdef RAYS
uniform sampler2D uRayLight, uRayMeta;  // traced at half resolution; uSSR holds the reflections
void traced(vec2 uv, float z, vec3 N, out vec4 light, out vec4 mirror) {
  vec2 sz = vec2(textureSize(uRayMeta, 0)), p = uv * sz - 0.5, f = fract(p);
  ivec2 b = ivec2(floor(p));
  float w = 0.0;
  light = mirror = vec4(0.0);
  for (int i = 0; i < 4; i++) {
    ivec2 o = ivec2(i & 1, i >> 1), t = clamp(b + o, ivec2(0), ivec2(sz) - 1);
    vec4 g = texelFetch(uRayMeta, t, 0);
    float k = ((o.x == 1 ? f.x : 1.0 - f.x) * (o.y == 1 ? f.y : 1.0 - f.y) + 0.01) * (pow(saturate(dot(octDecode(g.yz), N)), 16.0) + 0.01) / (0.02 + abs(g.x - z) / z);
    light += texelFetch(uRayLight, t, 0) * k; mirror += texelFetch(uSSR, t, 0) * k; w += k;
  }
  light /= w; mirror /= w;
}
#endif
float contactShadow(vec3 p, vec3 N, float z, vec2 px) {  // short ray towards the sun, catches tiny gaps
  vec3 o = p + N * (0.01 + z * 0.0015);
  float len = 0.25 + z * 0.012, st = len / 10.0, t = st * (0.3 + ign(px));
  for (int i = 0; i < 10; i++) {
    vec4 c = uViewProj * vec4(o + uSunDir.xyz * t, 1.0);
    vec2 uv = c.xy / c.w * 0.5 + 0.5;
    if (any(greaterThan(abs(uv - 0.5), vec2(0.5)))) break;
    float d = c.w - linearZ(textureLod(uDepth, uv, 0.0).r);
    if (d > 0.012 + z * 0.0015 && d < 0.12 + z * 0.01) return 1.0 - smoothstep(len, len * 0.4, t) * 0.85 * (1.0 - smoothstep(35.0, 60.0, z));
    t += st;
  }
  return 1.0;
}
float aoUpsample(vec2 uv, float z) {  // joint bilateral upsampling from half resolution
  vec2 sz = vec2(textureSize(uAO, 0)), p = uv * sz - 0.5, f = fract(p);
  ivec2 b = ivec2(floor(p));
  float s = 0.0, w = 0.0;
  for (int i = 0; i < 4; i++) {
    ivec2 o = ivec2(i & 1, i >> 1);
    vec2 t = texelFetch(uAO, clamp(b + o, ivec2(0), ivec2(sz) - 1), 0).rg;
    float k = (o.x == 1 ? f.x : 1.0 - f.x) * (o.y == 1 ? f.y : 1.0 - f.y) / (0.02 + abs(t.g - z) / z) + 1e-5;
    s += t.r * k; w += k;
  }
  return s / w;
}
void main() {
  float d = textureLod(uDepth, vUV, 0.0).r;
  if (d >= 1.0) discard;
  vec4 g0 = textureLod(uG0, vUV, 0.0), g1 = textureLod(uG1, vUV, 0.0);
  float pk = floor(g0.a * 255.0 + 0.5), z = linearZ(d);
  Surf s;
  s.pos = worldFromDepth(vUV, d);
  s.N = octDecode(g1.xy);
  s.albedo = g0.rgb * g0.rgb;
  s.metallic = floor(pk / 16.0) / 15.0;
  s.rough = max(g1.b, 0.04);
  s.ao = mod(pk, 16.0) / 15.0;
  s.model = int(g1.a * 3.0 + 0.5);
  s.emissive = textureLod(uG2, vUV, 0.0).rgb;
  vec3 V = normalize(uCamPos.xyz - s.pos);
  float ssao = aoUpsample(vUV, z), ao = min(s.ao, 1.0) * ssao;
  float sh = 0.0;
  if (dot(s.N, uSunDir.xyz) > 0.0 || s.model == MODEL_FOLIAGE) {
    sh = sunShadow(s.pos, s.N, gl_FragCoord.xy) * cloudShadow(s.pos);
#ifdef CONTACT
    if (sh > 0.01 && s.model != MODEL_FOLIAGE) sh *= contactShadow(s.pos, s.N, z, gl_FragCoord.xy);
#endif
  }
  vec3 c = uSunColor.rgb * sh * brdfDirect(s, V, uSunDir.xyz, 1.0);
  c += clusteredLights(s, V, vUV, z) * mix(1.0, ssao, 0.4);
  vec3 rad = envRadiance(reflect(-V, s.N), s.rough);
#ifdef SSR
  vec4 r = textureLod(uSSR, vUV, 0.0);
  rad = mix(rad, r.rgb, r.a);
#endif
#ifdef RAYS
  vec4 bounce, mirror;
  traced(vUV, z, s.N, bounce, mirror);
  float far = s.model == MODEL_CLEARCOAT ? 0.0 : smoothstep(0.45, 0.6, s.rough);
  rad = mirror.a > 0.0 ? mix(mirror.rgb, bounce.rgb, far) : bounce.rgb;
  c += ambientLight(s, V, min(s.ao, 1.0) * mix(1.0, ssao, 0.6), rad, bounce.rgb, mirror.rgb) + s.emissive;
#else
  c += ambientLight(s, V, ao, rad) + s.emissive;
#endif
  oColor = vec4(min(c, vec3(500.0)), 1.0);
}
#endif
