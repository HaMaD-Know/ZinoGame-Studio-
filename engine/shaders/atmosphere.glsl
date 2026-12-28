// Atmosphere lookup tables. PASS 0: transmittance, 1: multiple scattering, 2: sky view.
#include "common.glsl"
#include "fullscreen.glsl"
#ifdef FRAG
#include "sky.glsl"
out vec4 oCol;
uniform sampler2D uTrans, uMulti;
uniform vec3 uSun;

vec3 trans(vec3 p, vec3 d) {
  float r = length(p);
  return textureLod(uTrans, transUV(r, dot(p, d) / r), 0.0).rgb;
}
#if PASS == 0
void main() {
  float H = sqrt(R_TOP * R_TOP - R_GROUND * R_GROUND), rho = H * vUV.y;
  float r = sqrt(rho * rho + R_GROUND * R_GROUND), dmin = R_TOP - r, dmax = rho + H;
  float d = dmin + vUV.x * (dmax - dmin);
  float mu = d == 0.0 ? 1.0 : clamp((H * H - rho * rho - d * d) / (2.0 * r * d), -1.0, 1.0);
  vec3 o = vec3(0.0, r, 0.0), dir = vec3(sqrt(1.0 - mu * mu), mu, 0.0), od = vec3(0.0);
  float L = raySphere(o, dir, R_TOP).y, dt = L / 40.0;
  for (int i = 0; i < 40; i++) {
    vec3 ra, ex; float mi;
    atmo(length(o + dir * (float(i) + 0.5) * dt), ra, mi, ex);
    od += ex * dt;
  }
  oCol = vec4(exp(-od), 1.0);
}
#elif PASS == 1
void main() {
  float mu = vUV.x * 2.0 - 1.0, r = R_GROUND + 0.01 + vUV.y * (R_TOP - R_GROUND - 0.02);
  vec3 sun = vec3(sqrt(1.0 - mu * mu), mu, 0.0), o = vec3(0.0, r, 0.0), L2 = vec3(0.0), fms = vec3(0.0);
  for (int i = 0; i < 64; i++) {
    float z = 1.0 - (2.0 * float(i) + 1.0) / 64.0, a = float(i) * 2.39996323, s = sqrt(1.0 - z * z);
    vec3 d = vec3(s * cos(a), z, s * sin(a));
    float tg = raySphere(o, d, R_GROUND).x, tt = raySphere(o, d, R_TOP).y, L = tg > 0.0 ? tg : tt, dt = L / 20.0;
    vec3 T = vec3(1.0);
    for (int k = 0; k < 20; k++) {
      vec3 p = o + d * (float(k) + 0.5) * dt, ra, ex; float mi;
      atmo(length(p), ra, mi, ex);
      vec3 sT = exp(-ex * dt), sc = ra + mi;
      float shadow = raySphere(p, sun, R_GROUND).x > 0.0 ? 0.0 : 1.0;
      vec3 S = sc * trans(p, sun) * shadow / (4.0 * PI);
      L2 += T * (S - S * sT) / ex;
      fms += T * (sc - sc * sT) / ex;
      T *= sT;
    }
    if (tg > 0.0) { vec3 p = o + d * tg; L2 += T * trans(p * 1.0001, sun) * saturate(dot(normalize(p), sun)) * 0.3 / PI; }
  }
  L2 /= 64.0; fms /= 64.0;
  oCol = vec4(L2 / (1.0 - fms), 1.0);
}
#else
void main() {
  float az = (vUV.x - 0.5) * 2.0 * PI, v = vUV.y * 2.0 - 1.0, el = sign(v) * v * v * PI * 0.5;
  vec3 d = vec3(cos(az) * cos(el), sin(el), sin(az) * cos(el)), o = vec3(0.0, R_GROUND + 0.2, 0.0);
  float tg = raySphere(o, d, R_GROUND).x, L = tg > 0.0 ? tg : raySphere(o, d, R_TOP).y;
  float c = dot(d, uSun), pr = phaseR(c), pm = phaseM(c, 0.8);
  vec3 T = vec3(1.0), col = vec3(0.0);
  float prev = 0.0;
  for (int i = 0; i < 36; i++) {
    float t = L * sq((float(i) + 1.0) / 36.0), dt = t - prev;
    vec3 p = o + d * (prev + dt * 0.5), ra, ex; float mi;
    prev = t;
    float r = length(p), mu = dot(p, uSun) / r;
    atmo(r, ra, mi, ex);
    vec3 sT = exp(-ex * dt);
    float shadow = raySphere(p, uSun, R_GROUND).x > 0.0 ? 0.0 : 1.0;
    vec3 ms = textureLod(uMulti, vec2(mu * 0.5 + 0.5, (r - R_GROUND) / (R_TOP - R_GROUND)), 0.0).rgb;
    vec3 S = trans(p, uSun) * shadow * (ra * pr + mi * pm) + ms * (ra + mi);
    col += T * (S - S * sT) / ex;
    T *= sT;
  }
  oCol = vec4(col, 1.0);
}
#endif
#endif
