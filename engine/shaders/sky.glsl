// Physically based atmosphere (Rayleigh + Mie + ozone), after Hillaire 2020. Distances in kilometres.
#define R_GROUND 6360.0
#define R_TOP 6460.0
const vec3 RAYLEIGH = vec3(5.802, 13.558, 33.1) * 1e-3;
const vec3 OZONE = vec3(0.650, 1.881, 0.085) * 1e-3;
uniform float uHaze;  // Mie amount, 1 = clear day

vec2 raySphere(vec3 o, vec3 d, float r) {
  float b = dot(o, d), c = dot(o, o) - r * r, h = b * b - c;
  if (h < 0.0) return vec2(-1.0);
  h = sqrt(h);
  return vec2(-b - h, -b + h);
}
void atmo(float r, out vec3 rayleigh, out float mie, out vec3 extinction) {
  float h = max(r - R_GROUND, 0.0);
  rayleigh = RAYLEIGH * exp(-h / 8.0);
  mie = 3.996e-3 * uHaze * exp(-h / 1.2);
  extinction = rayleigh + mie * 1.11 + OZONE * max(0.0, 1.0 - abs(h - 25.0) / 15.0);
}
vec2 transUV(float r, float mu) {
  float H = sqrt(R_TOP * R_TOP - R_GROUND * R_GROUND);
  float rho = sqrt(max(r * r - R_GROUND * R_GROUND, 0.0));
  float d = max(0.0, -r * mu + sqrt(max(r * r * (mu * mu - 1.0) + R_TOP * R_TOP, 0.0)));
  float dmin = R_TOP - r, dmax = rho + H;
  return vec2((d - dmin) / (dmax - dmin), rho / H);
}
float phaseR(float c) { return 3.0 / (16.0 * PI) * (1.0 + c * c); }
float phaseM(float c, float g) {
  float g2 = g * g;
  return 3.0 / (8.0 * PI) * (1.0 - g2) * (1.0 + c * c) / ((2.0 + g2) * pow(max(1.0 + g2 - 2.0 * g * c, 1e-4), 1.5));
}
vec2 skyUV(vec3 d) {  // denser around the horizon
  float v = 0.5 + 0.5 * sign(d.y) * sqrt(abs(asin(clamp(d.y, -1.0, 1.0))) / (PI * 0.5));
  return vec2(atan(d.z, d.x) / (2.0 * PI) + 0.5, v);
}
