vec4 vert() {
  n = normal;
  base = color;
  return vec4(2.0 * position.xy / canvas - 1.0, -2.0 * position.z / depth_span, 1.0);
}
