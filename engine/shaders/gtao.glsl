// Ground-truth ambient occlusion at half resolution. BLUR: depth-aware denoise.
#include "common.glsl"
#include "fullscreen.glsl"
#ifdef FRAG
out vec4 oCol;
uniform sampler2D uDepth, uG1, uAO;
#ifdef BLUR
void main() {
  vec2 c = textureLod(uAO, vUV, 0.0).rg, px = 1.0 / vec2(textureSize(uAO, 0));
  float s = c.r, w = 1.0;
  for (int y = -2; y <= 1; y++) for (int x = -2; x <= 1; x++) {
    vec2 t = textureLod(uAO, vUV + (vec2(float(x), float(y)) + 0.5) * px, 0.0).rg;
    float k = exp(-abs(t.g - c.g) / c.g * 60.0);
    s += t.r * k; w += k;
  }
  oCol = vec4(s / w, c.g, 0.0, 1.0);
}
#else
vec3 viewPos(vec2 uv) {
  float d = textureLod(uDepth, uv, 0.0).r, z = linearZ(d);
  return vec3((uv * 2.0 - 1.0 + uJitter.xy * 0.0) * z / vec2(uProj[0][0], uProj[1][1]), -z);
}
void main() {
  float d = textureLod(uDepth, vUV, 0.0).r;
  if (d >= 1.0) { oCol = vec4(1.0, uZ.y, 0.0, 1.0); return; }
  vec3 P = viewPos(vUV), V = normalize(-P), N = normalize(mat3(uView) * octDecode(textureLod(uG1, vUV, 0.0).xy));
  float z = -P.z, radius = 1.1, sr = min(radius * uProj[1][1] * 0.5 / z, 0.22), n1 = ign(gl_FragCoord.xy), n2 = hash12(gl_FragCoord.xy + uMisc.x * 1.7), vis = 0.0;
  for (int s = 0; s < SLICES; s++) {
    float phi = (float(s) + n1) * PI / float(SLICES);
    vec2 om = vec2(cos(phi), sin(phi));
    vec3 dir = vec3(om, 0.0), ortho = dir - dot(dir, V) * V, axis = normalize(cross(dir, V)), pn = N - axis * dot(N, axis);
    float l = length(pn), sg = sign(dot(ortho, pn)), cn = saturate(dot(pn, V) / max(l, 1e-4)), n = sg * acos(cn);
    vec2 hc = vec2(-1.0);
    for (int side = 0; side < 2; side++) {
      float sd = side == 0 ? -1.0 : 1.0, h = -1.0;
      for (int i = 0; i < STEPS; i++) {
        float t = (float(i) + n2 + 0.1) / float(STEPS); t *= t;
        vec2 uv = vUV + sd * om * vec2(uScreen.y / uScreen.x, 1.0) * (sr * t + uScreen.w * 1.5);
        if (any(greaterThan(abs(uv - 0.5), vec2(0.5)))) break;
        vec3 q = viewPos(uv) - P;
        float len = length(q), f = saturate(1.0 - sq(len / radius));
        h = max(h, mix(-1.0, dot(q / max(len, 1e-4), V), f));
      }
      hc[side] = h;
    }
    float h0 = n + max(-acos(clamp(hc.x, -1.0, 1.0)) - n, -PI * 0.5), h1 = n + min(acos(clamp(hc.y, -1.0, 1.0)) - n, PI * 0.5);
    vis += l * 0.25 * ((cn + 2.0 * h0 * sin(n) - cos(2.0 * h0 - n)) + (cn + 2.0 * h1 * sin(n) - cos(2.0 * h1 - n)));
  }
  vis = saturate(vis / float(SLICES));
  oCol = vec4(pow(vis, 1.25), z, 0.0, 1.0);
}
#endif
#endif
