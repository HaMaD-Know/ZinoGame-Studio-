// Physically based reflection: GGX microfacets, energy-conserving diffuse, optional clear coat.
float distGGX(float nh, float a) { float a2 = a * a, d = (nh * a2 - nh) * nh + 1.0; return a2 / (PI * d * d + 1e-7); }
float visSmith(float nv, float nl, float a) {
  float a2 = a * a;
  return 0.5 / (nl * sqrt(nv * nv * (1.0 - a2) + a2) + nv * sqrt(nl * nl * (1.0 - a2) + a2) + 1e-5);
}
vec3 fresnel(vec3 f0, float vh) { float f = pow(1.0 - vh, 5.0); return f + f0 * (1.0 - f); }
// Analytic fit of the environment BRDF (Karis), so no lookup texture is needed
vec2 envBRDF(float rough, float nv) {
  vec4 r = rough * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04);
  float a = min(r.x * r.x, exp2(-9.28 * nv)) * r.x + r.y;
  return vec2(-1.04, 1.04) * a + r.zw;
}

#define MODEL_STANDARD 0
#define MODEL_CLEARCOAT 1
#define MODEL_FOLIAGE 2
#define MODEL_TOON 3

struct Surf {
  vec3 pos, N, albedo, emissive;
  float metallic, rough, ao;
  int model;
};

vec3 brdfDirect(Surf s, vec3 V, vec3 L, float specScale) {  // includes the N.L term
  float nl = dot(s.N, L), nv = abs(dot(s.N, V)) + 1e-4;
  vec3 diffuse = s.albedo * (1.0 - s.metallic) / PI;
  if (s.model == MODEL_TOON) {
    float band = smoothstep(0.0, 0.04, nl) * 0.65 + smoothstep(0.5, 0.54, nl) * 0.35;
    float h = saturate(dot(s.N, normalize(V + L)));
    return diffuse * band * 1.1 + smoothstep(0.985, 0.99, h) * 0.12 * (1.0 - s.rough) * band;
  }
  vec3 through = vec3(0.0);
  if (s.model == MODEL_FOLIAGE) {
    float back = saturate(-nl * 0.6 + 0.4) * 0.5 + pow(saturate(dot(V, -L)), 6.0) * 1.2;
    through = s.albedo * vec3(1.05, 1.25, 0.45) * back / PI;
  }
  if (nl <= 0.0) return through;
  vec3 H = normalize(V + L);
  float nh = saturate(dot(s.N, H)), vh = saturate(dot(V, H));
  float a = max(s.rough * s.rough, 0.002);
  vec3 F = fresnel(mix(vec3(0.04), s.albedo, s.metallic), vh);
  vec3 spec = F * min(distGGX(nh, a) * visSmith(nv, nl, a), 500.0) * specScale;
  vec3 c = (diffuse * (1.0 - F) + spec) * nl;
  if (s.model == MODEL_CLEARCOAT) {
    float fc = 0.04 + 0.96 * pow(1.0 - vh, 5.0);
    c = c * (1.0 - fc) + fc * min(distGGX(nh, 0.006) * visSmith(nv, nl, 0.006), 800.0) * specScale * nl;
  }
  return c + through;
}
