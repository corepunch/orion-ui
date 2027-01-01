#ifndef ORION_MATH_GEOMETRY_H
#define ORION_MATH_GEOMETRY_H

#include "math3d.h"

static inline int ray_intersect_aabb(vec3 origin, vec3 dir, vec3 low, vec3 high, float *distance) {
  float start = 0, end = INFINITY;
  const float o[] = {origin.x, origin.y, origin.z}, d[] = {dir.x, dir.y, dir.z};
  const float lo[] = {low.x, low.y, low.z}, hi[] = {high.x, high.y, high.z};
  for (int i = 0; i < 3; i++) {
    if (fabsf(d[i]) < 1e-8f) {
      if (o[i] < lo[i] || o[i] > hi[i]) return 0;
      continue;
    }
    float a = (lo[i] - o[i]) / d[i], b = (hi[i] - o[i]) / d[i];
    start = fmaxf(start, fminf(a, b));
    end = fminf(end, fmaxf(a, b));
    if (start > end) return 0;
  }
  if (distance) *distance = start;
  return 1;
}

// Two-sided, including edges and the ray origin. The returned parameter t
// in origin + dir*t is a distance only when dir has unit length.
static inline bool ray_intersect_triangle(vec3 origin, vec3 dir, vec3 a, vec3 b, vec3 c,
                                          float det_epsilon, float *distance) {
  vec3 e1 = vsub(b, a), e2 = vsub(c, a), h = vcross(dir, e2);
  float det = vdot(e1, h);
  if (det == 0 || fabsf(det) < det_epsilon) return false;
  vec3 delta = vsub(origin, a);
  float u = vdot(delta, h) / det;
  if (u < 0 || u > 1) return false;
  vec3 q = vcross(delta, e1);
  float v = vdot(dir, q) / det;
  if (v < 0 || u + v > 1) return false;
  float t = vdot(e2, q) / det;
  if (!(t >= 0)) return false;
  if (distance) *distance = t;
  return true;
}

// Inward-facing planes in left, right, bottom, top, near, far order.
static inline void mat4_frustum_planes(mat4 m, vec4 planes[6]) {
  for (int i = 0; i < 6; i++) {
    float *p = planes[i], sign = (i & 1) ? -1 : 1;
    for (int j = 0; j < 4; j++) p[j] = m.m[4*j+3] + sign * m.m[4*j+i/2];
    float len = vlen(v3(p[0], p[1], p[2]));
    float scale = len > 0 ? 1 / len : 0;
    for (int j = 0; j < 4; j++) p[j] *= scale;
  }
}

#endif
