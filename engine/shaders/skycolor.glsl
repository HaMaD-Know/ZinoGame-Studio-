// Complete sky radiance for a direction: atmosphere, sun or moon disc, stars and clouds.
uniform sampler2D uSkyView, uCloudA, uCloudB;
vec4 cloudLayer(vec3 d) {  // small rotated blur removes the ray-march dither; TAA smooths the rest
  vec2 uv = domeUV(d), px = 1.1 / vec2(textureSize(uCloudB, 0));
  float a = ign(gl_FragCoord.xy) * 6.2832;
  vec4 s = vec4(0.0);
  for (int i = 0; i < 5; i++) {
    float r = sqrt((float(i) + 0.5) / 5.0) * 1.5, b = a + float(i) * 2.39996;
    vec2 q = uv + vec2(cos(b), sin(b)) * r * px;
    s += mix(textureLod(uCloudA, q, 0.0), textureLod(uCloudB, q, 0.0), uSkyB.z);
  }
  return s / 5.0;
}
vec3 skyBase(vec3 d) {
  vec3 s = textureLod(uSkyView, skyUV(d), 0.0).rgb * uSunColor.w;
  vec3 night = mix(vec3(0.010, 0.014, 0.026), vec3(0.0035, 0.006, 0.016), sqrt(saturate(d.y))) * (0.15 + 0.85 * saturate(uSkyA.w));
  return s + night;
}
vec3 skyColor(vec3 d, float disc) {
  vec3 c = skyBase(d);
  float horizon = smoothstep(-0.01, 0.02, d.y);
  if (disc > 0.0 && uSkyA.w > 0.01 && d.y > 0.0) {  // stars on a sparse grid, twinkling
    vec3 g = d * 160.0, id = floor(g), h = hash33(id);
    float star = step(0.9965, h.x) * smoothstep(0.45, 0.0, length(fract(g) - 0.5));
    float tw = 0.7 + 0.3 * sin(uCamPos.w * (1.0 + h.y * 3.0) + h.z * 40.0);
    c += star * tw * mix(vec3(0.7, 0.8, 1.0), vec3(1.0, 0.85, 0.7), h.y) * uSkyA.w * 1.1;
    float band = exp(-sq(dot(d, normalize(vec3(0.3, 0.45, -0.7)))) * 14.0);
    c += band * vec3(0.020, 0.018, 0.030) * uSkyA.w * (0.3 + fbm(d * 7.0));
  }
  if (disc > 0.0) {
    float cs = dot(d, uSkyA.xyz);
    float edge = smoothstep(0.99990, 0.99996, cs);
    vec3 T = textureLod(uSkyView, skyUV(uSkyA.xyz), 0.0).rgb;
    c += edge * horizon * uSunColor.w * (vec3(26.0) * T / max(maxc(T), 1e-3)) * smoothstep(-0.02, 0.04, uSkyA.y) * disc;
    vec3 m = normalize(vec3(-uSkyA.x, max(0.35, -uSkyA.y), -uSkyA.z));
    float mc = dot(d, m);
    if (uSkyA.w > 0.01 && mc > 0.9993) {
      float crater = 0.65 + 0.5 * fbm(d * 90.0);
      c += smoothstep(0.9994, 0.99945, mc) * crater * vec3(0.95, 0.93, 0.86) * uSkyA.w * 1.4 * disc;
    }
  }
  if (d.y > 0.0 && uSkyB.x > 0.0) {
    vec4 cl = cloudLayer(d);
    float f = smoothstep(0.0, 0.12, d.y);
    c = c * mix(1.0, cl.a, f) + cl.rgb * f;
  }
  if (d.y < 0.0) c = mix(skyBase(normalize(vec3(d.x, 0.012, d.z))), uGround.rgb * (uSunColor.rgb * max(uSunDir.y, 0.0) / PI + skyBase(vec3(0.0, 1.0, 0.0))), smoothstep(-0.02, -0.35, d.y));
  return c;
}
