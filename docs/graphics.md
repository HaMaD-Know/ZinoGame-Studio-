# How a frame is drawn

The renderer lives in `engine/render/renderer.cpp`. Its shaders are in `engine/shaders` and use one GLSL source for WebGL 2 and OpenGL 4.1.

1. **Materials.** At startup `bake.glsl` paints 21 procedural materials into texture arrays. Meshes look them up from three sides and blend, so nothing stretches.
2. **Sky.** `atmosphere.glsl` works out light scattering for the time of day. `clouds.glsl` marches through a cloud layer. The result also lights the scene and appears in reflections.
3. **Shadows.** The sun uses cascaded shadow maps that follow the camera. Up to eight more shadow maps go to nearby lamps.
4. **Geometry.** Opaque objects, terrain and grass go into a G-buffer. Copies of the same mesh are drawn together.
5. **Occlusion and light.** `gtao.glsl` darkens corners. `deferred.glsl` adds sun, sky and lamps. Lamps are sorted into a 16 × 9 × 24 grid so each pixel reads only the ones near it.
6. **Reflections.** `ssr.glsl` traces the depth buffer and falls back to the sky.
7. **See-through things.** Water, glass and particles are drawn over the lit scene. `volumetric.glsl` adds fog and light shafts.
8. **Finish.** `taa.glsl` smooths edges over time, then come depth of field, motion blur and bloom. `final.glsl` sets exposure, tone curve and colour.

Quality 0 to 3 changes shadow size, sample counts and grass density. The engine also lowers its internal resolution by itself when frames are slow.

## Your own surface shader

In the Studio choose **Code**, then **New shader**. Change the fields of `s`:

```glsl
void surface(SurfaceIn i, inout Surface s) {
  float rim = pow(1.0 - max(dot(i.normal, i.viewDir), 0.0), 3.0);
  s.color = vec3(0.05, 0.02, 0.09);
  s.emissive = vec3(0.3, 0.6, 1.0) * rim * 4.0;
  s.roughness = 0.3;
}
```

`SurfaceIn` holds `worldPos`, `localPos`, `normal`, `viewDir`, `uv`, `vertexColor` and `time`. `Surface` holds `color`, `metallic`, `roughness`, `emissive`, `opacity`, `normal` and `ao`. `vnoise(vec3)` and `fbm(vec3)` give soft random patterns.
