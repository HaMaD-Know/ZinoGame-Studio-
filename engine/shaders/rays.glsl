// Ray tracing: finds the nearest triangle along a ray and works out what it looks like there.
// The scene comes as a tree of boxes over all objects (uRayTop) and one tree per mesh (uRayNodes, uRayTris); see render/rays.h.
#ifndef RAY_STEPS
#define RAY_STEPS 220
#endif
uniform highp sampler2D uRayTop, uRayNodes, uRayTris;
uniform sampler2DArray uMatA;
uniform vec4 uRayInfo;  // first object record, object count
#define RAY_NEAREST 0
#define RAY_ANY 1       // is anything in the way?
#define RAY_LAMP 2      // the same, but glowing objects let light out
struct RayHit { float t; int inst, tri; vec2 uv; };

ivec2 rayAt(int i) { return ivec2(i & 1023, i >> 10); }
vec4 rayObj(int inst, int k) { return texelFetch(uRayTop, rayAt(int(uRayInfo.x) + inst * 8 + k), 0); }
vec3 raySafe(vec3 d) { return 1.0 / (mix(vec3(-1.0), vec3(1.0), step(0.0, d)) * max(abs(d), vec3(1e-8))); }
vec2 rayBox(vec3 lo, vec3 hi, vec3 o, vec3 inv, float t) {
  vec3 a = (lo - o) * inv, b = (hi - o) * inv, mn = min(a, b), mx = max(a, b);
  return vec2(max(max(mn.x, mn.y), max(mn.z, 0.0)), min(min(mx.x, mx.y), min(mx.z, t)));
}
vec2 rayUV(float p) { float y = floor(p / 4096.0); return vec2(p - y * 4096.0, y) / 4095.0; }
vec3 rayColor(float p) { return mod(floor(vec3(p, p / 256.0, p / 65536.0)), 256.0) / 255.0; }
bool leafCut(int tri, vec2 uv) {  // leaf cards are cut to shape, as in mesh.glsl
  vec4 e = texelFetch(uRayTris, rayAt(tri * 4 + 3), 0);
  vec2 q = (rayUV(e.y) * (1.0 - uv.x - uv.y) + rayUV(e.z) * uv.x + rayUV(e.w) * uv.y) * 2.0 - 1.0;
  float a = atan(q.y, q.x);
  return length(q) > 0.62 + 0.30 * abs(sin(a * 3.5 + rayColor(e.x).r * 6.0)) * (0.75 + 0.25 * sin(a * 9.0));
}

bool rayTrace(vec3 o, vec3 d, float tmax, int mode, out RayHit h) {
  h = RayHit(tmax, -1, -1, vec2(0.0));
  if (uRayInfo.y < 0.5) return false;
  const int LEAVE = 0x3fffffff;
  int stack[44], sp = 0, ref = 0, inst = -1, flags = 0;
  vec3 ro = o, rd = d, inv = raySafe(d);
  bool low = false;
  for (int n = 0; n < RAY_STEPS; n++) {
    bool pop = true;
    if (ref >= 0) {
      vec4 a, b, c, e;
      if (low) { a = texelFetch(uRayNodes, rayAt(ref * 4), 0); b = texelFetch(uRayNodes, rayAt(ref * 4 + 1), 0); c = texelFetch(uRayNodes, rayAt(ref * 4 + 2), 0); e = texelFetch(uRayNodes, rayAt(ref * 4 + 3), 0); }
      else { a = texelFetch(uRayTop, rayAt(ref * 4), 0); b = texelFetch(uRayTop, rayAt(ref * 4 + 1), 0); c = texelFetch(uRayTop, rayAt(ref * 4 + 2), 0); e = texelFetch(uRayTop, rayAt(ref * 4 + 3), 0); }
      vec2 p = rayBox(a.xyz, b.xyz, ro, inv, h.t), q = rayBox(c.xyz, e.xyz, ro, inv, h.t);
      bool hp = p.x <= p.y, hq = q.x <= q.y;
      if (hp || hq) {
        int r0 = int(a.w), r1 = int(b.w);
        pop = false;
        if (hp && hq) {  // nearer box first
          bool swap = q.x < p.x;
          ref = swap ? r1 : r0;
          if (sp < 43) stack[sp++] = swap ? r0 : r1;
        } else ref = hp ? r0 : r1;
      }
    } else if (!low) {
      int i = (-ref - 1) / 4;
      vec4 m = rayObj(i, 3);
      int f = int(m.y);
      if (mode == RAY_NEAREST || ((f & 512) == 0 && (mode == RAY_ANY || (f & 256) == 0))) {
        vec4 r0 = rayObj(i, 0), r1 = rayObj(i, 1), r2 = rayObj(i, 2), p = vec4(o, 1.0);
        inst = i; flags = f; low = true; pop = false;
        ro = vec3(dot(r0, p), dot(r1, p), dot(r2, p));
        rd = vec3(dot(r0.xyz, d), dot(r1.xyz, d), dot(r2.xyz, d));
        inv = raySafe(rd);
        if (sp < 44) stack[sp++] = LEAVE;
        ref = int(m.x);
      }
    } else {
      int k = -ref - 1, first = k / 4, last = first + (k & 3);
      for (int t = first; t <= last; t++) {
        vec3 a = texelFetch(uRayTris, rayAt(t * 4), 0).xyz, e1 = texelFetch(uRayTris, rayAt(t * 4 + 1), 0).xyz - a, e2 = texelFetch(uRayTris, rayAt(t * 4 + 2), 0).xyz - a;
        vec3 p = cross(rd, e2), s = ro - a, q = cross(s, e1);
        float det = dot(e1, p);
        if (abs(det) < 1e-18) continue;
        vec3 w = vec3(dot(s, p), dot(rd, q), dot(e2, q)) / det;
        if (w.x < 0.0 || w.y < 0.0 || w.x + w.y > 1.0 || w.z <= 0.0 || w.z >= h.t) continue;
        if ((flags & 8) != 0 && leafCut(t, w.xy)) continue;
        h = RayHit(w.z, inst, t, w.xy);
        if (mode != RAY_NEAREST) return true;
      }
    }
    if (pop) {
      if (sp == 0) break;
      ref = stack[--sp];
      if (ref == LEAVE) {  // done with this object, back to the scene
        low = false; ro = o; rd = d; inv = raySafe(d);
        if (sp == 0) break;
        ref = stack[--sp];
      }
    }
  }
  return h.inst >= 0;
}
bool rayBlocked(vec3 o, vec3 d, float dist, int mode) { RayHit h; return rayTrace(o, d, dist, mode, h); }

vec3 rayLayer(float layer, vec3 p, vec3 n, float lod) {
  vec3 a = abs(n);
  vec2 uv = a.x > a.y && a.x > a.z ? p.zy : a.y > a.z ? p.xz : p.xy;
  vec3 c = textureLod(uMatA, vec3(uv, layer), lod).rgb;
  return c * c;
}
vec3 rayNormal(float p) { float y = floor(p / 4096.0); return octDecode(vec2(p - y * 4096.0, y) / 4095.0); }

// The surface a ray hit: a simpler version of what mesh.glsl does for pixels on the screen.
// Its `ao` is 0 for glowing things with a lamp inside, whose light must not count twice.
Surf raySurface(RayHit h, vec3 o, vec3 d) {
  vec4 r0 = rayObj(h.inst, 0), r1 = rayObj(h.inst, 1), r2 = rayObj(h.inst, 2), m = rayObj(h.inst, 3), col = rayObj(h.inst, 4), emi = rayObj(h.inst, 5);
  vec4 a = texelFetch(uRayTris, rayAt(h.tri * 4), 0), b = texelFetch(uRayTris, rayAt(h.tri * 4 + 1), 0), c = texelFetch(uRayTris, rayAt(h.tri * 4 + 2), 0);
  int flags = int(m.y);
  vec3 ln = normalize(rayNormal(a.w) * (1.0 - h.uv.x - h.uv.y) + rayNormal(b.w) * h.uv.x + rayNormal(c.w) * h.uv.y);
  vec3 N = normalize(ln.x * r0.xyz + ln.y * r1.xyz + ln.z * r2.xyz), P = o + d * h.t;
  if (dot(N, d) > 0.0) { N = -N; ln = -ln; }
  Surf s = Surf(P, N, col.rgb, emi.rgb, emi.w, clamp(col.w, 0.05, 1.0), (flags & 1024) != 0 ? 0.0 : 1.0, flags & 3);
  float px = float(textureSize(uMatA, 0).x) * max(h.t, 0.5) * 0.004;
  if ((flags & 128) != 0) {
    vec4 pat = rayObj(h.inst, 6), user = rayObj(h.inst, 7);
    float slope = 1.0 - N.y, macro = vnoise(vec3(P.xz * 0.035, 1.7)), lod = log2(px * user.w);
    vec3 t = P * user.w;
    vec3 k = rayLayer(pat.x, t, N, lod);
    k = mix(k, rayLayer(pat.z, t, N, lod), saturate(max(1.0 - (P.y - user.y) / 2.2, smoothstep(0.62, 0.85, macro) * 0.75)));
    k = mix(k, rayLayer(pat.w, t, N, lod), smoothstep(-4.0, 5.0, P.y - user.x) * smoothstep(0.42, 0.22, slope));
    s.albedo = mix(k, rayLayer(pat.y, t * 0.55, N, lod), smoothstep(user.z - 0.1, user.z + 0.1, slope)) * mix(0.82, 1.14, macro);
    s.rough = 0.9;
  } else {
    if ((flags & 16) != 0) s.albedo *= rayColor(texelFetch(uRayTris, rayAt(h.tri * 4 + 3), 0).x);
    if (m.z > 0.5) {
      vec3 p = P, n = N;
      if ((flags & 4) == 0) { vec4 q = vec4(P, 1.0); p = vec3(dot(r0, q), dot(r1, q), dot(r2, q)) / vec3(length(r0.xyz), length(r1.xyz), length(r2.xyz)); n = ln; }
      s.albedo *= rayLayer(m.z, p * m.w, n, log2(px * m.w));
    }
  }
  s.albedo = saturate(s.albedo);
  return s;
}
vec3 rayBasis(vec3 N, vec3 v) {
  vec3 up = abs(N.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0), T = normalize(cross(up, N)), B = cross(N, T);
  return normalize(T * v.x + B * v.y + N * v.z);
}
vec3 rayDiffuseDir(vec3 N, vec2 u) { float r = sqrt(u.x), a = u.y * 2.0 * PI; return rayBasis(N, vec3(cos(a) * r, sin(a) * r, sqrt(max(1.0 - u.x, 0.0)))); }
vec3 rayGlossyDir(vec3 N, vec3 V, float rough, vec2 u) {  // mirrored at a random microfacet
  float a = rough * rough, ct = sqrt((1.0 - u.y) / (1.0 + (a * a - 1.0) * u.y)), st = sqrt(max(1.0 - ct * ct, 0.0)), ph = u.x * 2.0 * PI;
  vec3 R = reflect(-V, rayBasis(N, vec3(cos(ph) * st, sin(ph) * st, ct)));
  return dot(R, N) > 0.0 ? R : reflect(-V, N);
}
// Light arriving straight from the sun and from one lamp, picked by how much it adds
vec3 rayDirect(Surf s, vec3 V, vec4 u, float sunSize, bool lampShadow) {
  vec3 c = vec3(0.0), o = s.pos + s.N * 0.012;
  float nl = dot(s.N, uSunDir.xyz);
  if ((nl > 0.0 || s.model == MODEL_FOLIAGE) && maxc(uSunColor.rgb) > 1e-4) {
    vec3 L = uSunDir.xyz;
    if (sunSize > 0.0) L = normalize(L + rayBasis(L, vec3(cos(u.x * 6.2832), sin(u.x * 6.2832), 0.0)) * sqrt(u.y) * sunSize);
    vec3 k = uSunColor.rgb * brdfDirect(s, V, L, 1.0);
    if (maxc(k) > 1e-4 && !rayBlocked(nl > 0.0 ? o : s.pos + L * 0.03, L, 600.0, RAY_ANY)) c += k * cloudShadow(s.pos);
  }
  int n = min(int(uMisc.z), 48), pick = -1;
  float sum = 0.0, r = u.z;
  vec3 all = vec3(0.0), best = vec3(0.0);
  for (int i = 0; i < n; i++) {
    vec4 a = texelFetch(uLights, ivec2(0, i), 0);
    vec3 to = a.xyz - s.pos;
    if (dot(to, to) > a.w * a.w) continue;
    vec3 k = localLight(i, s, V, vec2(0.0), false);
    float w = maxc(k);
    if (w <= 1e-5) continue;
    all += k;
    sum += w;
    float p = w / sum;
    if (r < p) { pick = i; best = k; r /= p; } else r = (r - p) / (1.0 - p);
  }
  if (pick < 0) return c;
  if (!lampShadow) return c + all;
  vec4 a = texelFetch(uLights, ivec2(0, pick), 0);
  float size = texelFetch(uLights, ivec2(3, pick), 0).z, z = u.w * 2.0 - 1.0, ph = r * 6.2832;
  vec3 to = a.xyz + vec3(sqrt(1.0 - z * z) * vec2(cos(ph), sin(ph)), z) * size - o;
  float dist = length(to);
  if (rayBlocked(o, to / dist, dist - 0.02, RAY_LAMP)) return c;
  return c + best * sum / max(maxc(best), 1e-6);
}
