// Measure occlusion in scene units so the same pose shades alike at different resolutions.
float occlusion(vec3 v) {
  ivec2 pixel = ivec2(gl_FragCoord.xy), size = textureSize(depths, 0);
  vec2 density = vec2(size) / canvas;
  float z = texelFetch(depths, pixel, 0).r, occ = 0.0;
  for (int i = 0; i < 16; ++i) {
    float a = 2.39996 * float(i), r = 0.55 + 13.0 * pow((float(i) + 0.5) / 16.0, 1.65);
    ivec2 q = pixel + ivec2(round(vec2(cos(a), sin(a)) * r * density));
    if (any(lessThan(q, ivec2(0))) || any(greaterThanEqual(q, size))) continue;
    vec3 delta = vec3(vec2(q - pixel) / density, (z - texelFetch(depths, q, 0).r) * depth_span);
    float d = length(delta);
    if (d > 0.0 && d < 24.0) occ += max(0.0, dot(delta, v) / d - 0.06) * (1.0 - d / 24.0);
  }
  return max(0.42, 1.0 - 0.1 * occ);
}

vec4 frag() {
  vec3 v = normalize(n);
  float light = max(0.0, dot(v, vec3(-0.49, -0.72, 0.49)));
  float rim = max(0.0, dot(v, vec3(0.74, -0.52, -0.425)));
  float spec = pow(max(0.0, dot(v, vec3(-0.28, -0.42, 0.862))), 46.0);
  float gleam = pow(max(0.0, dot(v, vec3(0.91, -0.4, 0.10))), 9.0);
  float lum = 0.68 + 0.41 * light + 0.28 * rim + 0.05 * v.z - 0.04 * v.y;
  vec3 shine = (30.0 * spec + 40.0 * gleam + vec3(4, 8, 12) * (1.0 - light)) / 255.0;
  return vec4((base * lum + shine) * occlusion(v), 1.0);
}
