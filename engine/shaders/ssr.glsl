// Screen-space reflections, traced at half resolution against the last frame. BLUR widens rough hits.
#include "common.glsl"
#include "fullscreen.glsl"
#ifdef FRAG
out vec4 oCol;
uniform sampler2D uDepth, uG1, uPrevColor, uSSR;
#ifdef BLUR
void main() {
  vec4 g = textureLod(uG1, vUV, 0.0);
  float rad = g.b * 5.0 + 0.6, z = linearZ(textureLod(uDepth, vUV, 0.0).r);
  vec2 px = 1.0 / vec2(textureSize(uSSR, 0));
  vec3 N = octDecode(g.xy);
  vec4 s = vec4(0.0); float w = 0.0;
  for (int i = 0; i < 9; i++) {
    float a = float(i) * 2.39996, r = sqrt(float(i) / 9.0) * rad;
    vec2 uv = vUV + vec2(cos(a), sin(a)) * r * px;
    vec4 t = textureLod(uSSR, uv, 0.0);
    float k = exp(-abs(linearZ(textureLod(uDepth, uv, 0.0).r) - z) / z * 30.0) * pow(saturate(dot(octDecode(textureLod(uG1, uv, 0.0).xy), N)), 16.0) + 1e-4;
    s += vec4(t.rgb * t.a, t.a) * k; w += k;
  }
  oCol = vec4(s.rgb / max(s.a, 1e-4), s.a / w);
}
#else
void main() {
  oCol = vec4(0.0);
  float d = textureLod(uDepth, vUV, 0.0).r;
  vec4 g = textureLod(uG1, vUV, 0.0);
  float rough = g.b;
  if (d >= 1.0 || rough > 0.62 || g.a > 0.6) return;
  vec3 P = worldFromDepth(vUV, d), N = octDecode(g.xy), V = normalize(uCamPos.xyz - P);
  float z = linearZ(d), a = rough * rough;
  vec2 u = fract(vec2(ign(gl_FragCoord.xy), hash12(gl_FragCoord.xy + mod(uMisc.x, 32.0) * 3.17)));
  // pick a microfacet from the GGX lobe
  float ph = u.x * 2.0 * PI, y = min(u.y, 0.85), ct = sqrt((1.0 - y) / (1.0 + (a * a - 1.0) * y)), st = sqrt(1.0 - ct * ct);
  vec3 up = abs(N.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0), T = normalize(cross(up, N)), B = cross(N, T);
  vec3 H = normalize(T * cos(ph) * st + B * sin(ph) * st + N * ct), R = reflect(-V, H);
  if (dot(R, N) <= 0.0) R = reflect(-V, N);
  vec3 o = P + N * (0.02 + z * 0.002);
  float maxLen = 40.0 + z;
  // march evenly in screen space
  vec4 c0 = uViewProj * vec4(o, 1.0), c1 = uViewProj * vec4(o + R * maxLen, 1.0);
  if (c1.w < uZ.x) { float t = (c0.w - uZ.x) / (c0.w - c1.w); c1 = mix(c0, c1, t * 0.98); }
  vec3 q0 = vec3(c0.xy / c0.w * 0.5 + 0.5, 1.0 / c0.w), q1 = vec3(c1.xy / c1.w * 0.5 + 0.5, 1.0 / c1.w), dq = q1 - q0;
  vec2 lim = mix((vec2(0.0) - q0.xy) / dq.xy, (vec2(1.0) - q0.xy) / dq.xy, step(0.0, dq.xy));
  float tmax = min(1.0, min(lim.x, lim.y)), prevT = 0.0, jit = ign(gl_FragCoord.xy + 17.0), hit = 0.0, t = 0.0;
  for (int i = 0; i < SSR_STEPS; i++) {
    float k = (float(i) + jit) / float(SSR_STEPS);
    t = tmax * k * mix(0.35, 1.0, k);
    vec3 q = q0 + dq * t;
    float rz = 1.0 / q.z, sz = linearZ(textureLod(uDepth, q.xy, 0.0).r), rz0 = 1.0 / (q0.z + dq.z * prevT);
    float thick = max(abs(rz - rz0) * 1.4, 0.08 + 0.012 * rz);
    if (rz > sz + 0.01 && rz - sz < thick) {
      float lo = prevT, hi = t;
      for (int j = 0; j < 5; j++) {
        float m = 0.5 * (lo + hi); vec3 qm = q0 + dq * m;
        if (1.0 / qm.z > linearZ(textureLod(uDepth, qm.xy, 0.0).r) + 0.005) hi = m; else lo = m;
      }
      t = hi; hit = 1.0;
      break;
    }
    prevT = t;
  }
  if (hit < 0.5) return;
  vec2 uv = q0.xy + dq.xy * t;
  float hd = textureLod(uDepth, uv, 0.0).r;
  if (hd >= 1.0) return;
  if (dot(octDecode(textureLod(uG1, uv, 0.0).xy), R) > 0.1) return;  // hit a back side
  vec4 pc = uPrevViewProj * vec4(worldFromDepth(uv, hd), 1.0);
  vec2 puv = pc.xy / pc.w * 0.5 + 0.5, e = smoothstep(vec2(0.0), vec2(0.09), puv) * smoothstep(vec2(0.0), vec2(0.09), 1.0 - puv);
  vec3 col = min(textureLod(uPrevColor, puv, 0.0).rgb, vec3(24.0));
  oCol = vec4(col, e.x * e.y * (1.0 - smoothstep(0.42, 0.62, rough)));
}
#endif
#endif
