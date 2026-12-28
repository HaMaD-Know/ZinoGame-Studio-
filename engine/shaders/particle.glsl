// Soft, camera-facing particles. Shapes are drawn procedurally: 0 glow, 1 smoke, 2 spark, 3 square, 4 star, 5 ring, 6 snowflake/drop.
#include "common.glsl"
VARY vec2 vQ;
VARY vec4 vC;
VARY vec3 vW;
VARY vec3 vP;  // shape, lit, seed
#ifdef VERT
in vec4 aI0;  // position, size
in vec4 aI1;  // colour, alpha
in vec4 aI2;  // rotation, shape, lit, seed
in vec4 aI3;  // velocity, stretch
void main() {
  vec2 q = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)) * 2.0 - 1.0;
  vec3 right = vec3(uView[0][0], uView[1][0], uView[2][0]), up = vec3(uView[0][1], uView[1][1], uView[2][1]);
  float c = cos(aI2.x), s = sin(aI2.x), k = 1.0;
  if (aI3.w > 0.0) {  // stretch along the motion on screen
    vec2 v = vec2(dot(aI3.xyz, right), dot(aI3.xyz, up));
    float l = length(v);
    if (l > 0.01) { v /= l; c = v.y; s = -v.x; k = 1.0 + l * aI3.w; }
  }
  vec2 p = vec2(q.x, q.y * k) * aI0.w * 0.5;
  p = vec2(p.x * c - p.y * s, p.x * s + p.y * c);
  vW = aI0.xyz + right * p.x + up * p.y;
  vQ = q; vC = aI1; vP = aI2.yzw;
  gl_Position = uViewProj * vec4(vW, 1.0);
}
#else
#include "lighting.glsl"
out vec4 oColor;
uniform sampler2D uSceneDepth;
void main() {
  float r = length(vQ), a = 0.0, add = 0.0;
  int shape = int(vP.x + 0.5);
  if (shape == 0) { a = exp(-r * r * 4.0) * smoothstep(1.0, 0.6, r); add = 1.0; }
  else if (shape == 1) { float n = fbm(vec3(vQ * 1.6 + vP.z * 31.0, uCamPos.w * 0.25 + vP.z * 7.0)); a = smoothstep(1.0, 0.1, r + (n - 0.45) * 1.1) * 0.75; }
  else if (shape == 2) { a = pow(saturate(1.0 - abs(vQ.x)), 3.0) * saturate(1.0 - abs(vQ.y)); add = 1.0; }
  else if (shape == 3) { a = step(max(abs(vQ.x), abs(vQ.y)), 0.75); }
  else if (shape == 4) { float an = atan(vQ.x, vQ.y), st = abs(fract(an / (2.0 * PI) * 5.0) - 0.5) * 2.0; a = smoothstep(0.03, -0.03, r - mix(0.38, 0.95, st * st)); }
  else if (shape == 5) { a = smoothstep(0.16, 0.0, abs(r - 0.8)); add = 1.0; }
  else { a = smoothstep(1.0, 0.35, r) * 0.9; }
  float depth = linearZ(textureLod(uSceneDepth, gl_FragCoord.xy * uScreen.zw, 0.0).r), z = linearZ(gl_FragCoord.z);
  a *= vC.a * saturate((depth - z) / 0.35) * smoothstep(0.1, 0.5, z);
  if (a < 0.002) discard;
  vec3 c = vC.rgb;
  if (vP.y > 0.5) {  // lit like a soft ball of smoke
    vec3 n = normalize(vec3(vQ, sqrt(max(0.05, 1.0 - r * r))));
    vec3 N = normalize(n.x * vec3(uView[0][0], uView[1][0], uView[2][0]) + n.y * vec3(uView[0][1], uView[1][1], uView[2][1]) + n.z * vec3(uView[0][2], uView[1][2], uView[2][2]));
    Surf s = Surf(vW, N, c, vec3(0.0), 0.0, 1.0, 1.0, MODEL_STANDARD);
    c *= textureLod(uIrr, N, 0.0).rgb + uSunColor.rgb * sunShadow(vW, N, gl_FragCoord.xy) * (dot(N, uSunDir.xyz) * 0.4 + 0.6) / PI;
    c += clusteredLights(s, normalize(uCamPos.xyz - vW), gl_FragCoord.xy * uScreen.zw, z) * 0.7;
  }
  vec4 fog = heightFog(vW, 1.0);
  c = c * fog.a + fog.rgb * (1.0 - add);
  oColor = vec4(c * a, a * (1.0 - add));
}
#endif
