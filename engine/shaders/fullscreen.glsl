#ifndef VARY
#ifdef VERT
#define VARY out
#else
#define VARY in
#endif
#endif
VARY vec2 vUV;
#ifdef VERT
void main() {
  vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
  vUV = p;
#ifdef FARZ
  gl_Position = vec4(p * 2.0 - 1.0, 1.0, 1.0);
#else
  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
#endif
}
#endif
