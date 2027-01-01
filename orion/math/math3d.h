#ifndef ORION_MATH_MATH3D_H
#define ORION_MATH_MATH3D_H

#include <math.h>
#include <stdbool.h>

// Right-handed OpenGL coordinates, column-major matrices, column vectors.
// Angles are in degrees unless marked _rad. Projection maps near/far to NDC -1/+1.
typedef float vec2[2];
typedef struct { float x, y, z; } vec3;
typedef float vec4[4];
typedef struct { float m[16]; } mat4;

static inline vec3 v3(float x, float y, float z) { return (vec3){x, y, z}; }
static inline vec3 vadd(vec3 a, vec3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline vec3 vsub(vec3 a, vec3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline vec3 vscale(vec3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
static inline vec3 vmul(vec3 a, vec3 b) { return v3(a.x * b.x, a.y * b.y, a.z * b.z); }
static inline vec3 vcross(vec3 a, vec3 b) {
  return v3(a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x);
}
static inline float vdot(vec3 a, vec3 b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
static inline float vlen(vec3 a) { return sqrtf(vdot(a, a)); }
static inline vec3 vnormalize_or_zero(vec3 a) {
  float len = vlen(a);
  return len > 0 ? v3(a.x / len, a.y / len, a.z / len) : a;
}
// A degenerate surface normal defaults to the up axis.
static inline vec3 vnorm(vec3 a) {
  float len = vlen(a);
  return len > 1e-8f ? vscale(a, 1.0f / len) : v3(0, 0, 1);
}
static inline vec3 lerp(vec3 a, vec3 b, float t) { return vadd(a, vscale(vsub(b, a), t)); }

static inline mat4 mat4_identity(void) {
  return (mat4){{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1}};
}

static inline mat4 mat4_mul(mat4 a, mat4 b) {
  mat4 r = {{0}};
  for (int col = 0; col < 16; col += 4)
    for (int k = 0; k < 4; k++)
      for (int row = 0; row < 4; row++)
        r.m[col + row] += a.m[4*k + row] * b.m[col + k];
  return r;
}

static inline void mat4_mul_vec4(mat4 m, const vec4 v, vec4 out) {
  float x = v[0], y = v[1], z = v[2], w = v[3];
  for (int i = 0; i < 4; i++)
    out[i] = m.m[i]*x + m.m[i+4]*y + m.m[i+8]*z + m.m[i+12]*w;
}

static inline mat4 mat4_translate(vec3 t) {
  mat4 r = mat4_identity();
  r.m[12] = t.x; r.m[13] = t.y; r.m[14] = t.z;
  return r;
}

static inline mat4 mat4_scale(vec3 s) {
  mat4 r = mat4_identity();
  r.m[0] = s.x; r.m[5] = s.y; r.m[10] = s.z;
  return r;
}

static inline float radians_from_degrees(float degrees) { return degrees * 3.14159265358979323846f / 180.0f; }

static inline mat4 mat4_rot_x(float deg) {
  float a = radians_from_degrees(deg), c = cosf(a), s = sinf(a);
  return (mat4){{1,0,0,0, 0,c,s,0, 0,-s,c,0, 0,0,0,1}};
}
static inline mat4 mat4_rot_y(float deg) {
  float a = radians_from_degrees(deg), c = cosf(a), s = sinf(a);
  return (mat4){{c,0,-s,0, 0,1,0,0, s,0,c,0, 0,0,0,1}};
}
static inline mat4 mat4_rot_z(float deg) {
  float a = radians_from_degrees(deg), c = cosf(a), s = sinf(a);
  return (mat4){{c,s,0,0, -s,c,0,0, 0,0,1,0, 0,0,0,1}};
}
static inline mat4 mat4_rot_xyz(vec3 deg) {
  return mat4_mul(mat4_rot_z(deg.z), mat4_mul(mat4_rot_y(deg.y), mat4_rot_x(deg.x)));
}

// For callers that already have a normalized axis and the angle in radians.
static inline mat4 mat4_rotate_unit_axis_rad(vec3 n, float angle) {
  float c = cosf(angle), s = sinf(angle), t = 1 - c;
  float x = n.x, y = n.y, z = n.z;
  return (mat4){{
    c+t*x*x, t*x*y+s*z, t*x*z-s*y, 0,
    t*x*y-s*z, c+t*y*y, t*y*z+s*x, 0,
    t*x*z+s*y, t*y*z-s*x, c+t*z*z, 0,
    0, 0, 0, 1
  }};
}

static inline mat4 mat4_rotate_axis(vec3 axis, float degrees) {
  vec3 n = vnormalize_or_zero(axis);
  if (!n.x && !n.y && !n.z) return mat4_identity();
  return mat4_rotate_unit_axis_rad(n, radians_from_degrees(degrees));
}

static inline float mat4_linear_determinant(mat4 m) {
  vec3 x = v3(m.m[0], m.m[4], m.m[8]);
  vec3 y = v3(m.m[1], m.m[5], m.m[9]);
  vec3 z = v3(m.m[2], m.m[6], m.m[10]);
  return vdot(x, vcross(y, z));
}

static inline vec3 mat4_xform_dir(mat4 m, vec3 p) {
  return v3(m.m[0]*p.x + m.m[4]*p.y + m.m[8]*p.z,
            m.m[1]*p.x + m.m[5]*p.y + m.m[9]*p.z,
            m.m[2]*p.x + m.m[6]*p.y + m.m[10]*p.z);
}
static inline vec3 mat4_xform_point(mat4 m, vec3 p) {
  return vadd(mat4_xform_dir(m, p), v3(m.m[12], m.m[13], m.m[14]));
}

static inline bool mat4_try_affine_inverse(mat4 m, float epsilon, mat4 *out) {
  vec3 a = v3(m.m[0], m.m[1], m.m[2]), b = v3(m.m[4], m.m[5], m.m[6]);
  vec3 c = v3(m.m[8], m.m[9], m.m[10]), t = v3(m.m[12], m.m[13], m.m[14]);
  vec3 x = vcross(b, c);
  float det = vdot(a, x);
  if (!isfinite(det) || det == 0 || fabsf(det) < epsilon) return false;
  float q = 1.0f / det;
  x = vscale(x, q);
  vec3 y = vscale(vcross(c, a), q), z = vscale(vcross(a, b), q);
  *out = (mat4){{x.x,y.x,z.x,0, x.y,y.y,z.y,0, x.z,y.z,z.z,0, -vdot(x,t),-vdot(y,t),-vdot(z,t),1}};
  return true;
}

static inline mat4 mat4_affine_inverse(mat4 m) {
  mat4 r;
  return mat4_try_affine_inverse(m, 1e-10f, &r) ? r : mat4_identity();
}

static inline vec3 mat4_xform_normal(mat4 m, vec3 p) {
  mat4 inv = mat4_affine_inverse(m);
  return vnorm(v3(inv.m[0]*p.x + inv.m[1]*p.y + inv.m[2]*p.z,
                  inv.m[4]*p.x + inv.m[5]*p.y + inv.m[6]*p.z,
                  inv.m[8]*p.x + inv.m[9]*p.y + inv.m[10]*p.z));
}

// Projective inverse by row elimination with partial pivoting. Leave out unchanged on failure.
static inline bool mat4_inverse(mat4 m, mat4 *out) {
  if (m.m[3] == 0 && m.m[7] == 0 && m.m[11] == 0 && m.m[15] == 1)
    return mat4_try_affine_inverse(m, 0, out);
  mat4 r = mat4_identity();
  for (int i = 0; i < 4; i++) {
    int pivot = i;
    for (int k = i + 1; k < 4; k++)
      if (fabsf(m.m[4*i+k]) > fabsf(m.m[4*i+pivot])) pivot = k;
    float d = m.m[4*i+pivot];
    if (!isfinite(d) || d == 0) return false;
    for (int col = 0; col < 16; col += 4) {
      float a = m.m[col+pivot], b = r.m[col+pivot];
      m.m[col+pivot] = m.m[col+i]; r.m[col+pivot] = r.m[col+i];
      m.m[col+i] = a / d; r.m[col+i] = b / d;
    }
    for (int k = 0; k < 4; k++) {
      if (k == i) continue;
      float factor = m.m[4*i+k];
      for (int col = 0; col < 16; col += 4) {
        m.m[col+k] -= factor * m.m[col+i];
        r.m[col+k] -= factor * r.m[col+i];
      }
    }
  }
  *out = r;
  return true;
}

static inline mat4 mat4_perspective(float fovy_deg, float aspect, float zn, float zf) {
  float f = 1.0f / tanf(radians_from_degrees(fovy_deg) * .5f);
  mat4 r = {{0}};
  r.m[0] = f / aspect; r.m[5] = f;
  r.m[10] = (zf + zn) / (zn - zf); r.m[11] = -1;
  r.m[14] = (2 * zf * zn) / (zn - zf);
  return r;
}

static inline mat4 mat4_ortho(float left, float right, float bottom, float top, float zn, float zf) {
  mat4 m = mat4_identity();
  m.m[0] = 2 / (right - left); m.m[5] = 2 / (top - bottom); m.m[10] = -2 / (zf - zn);
  m.m[12] = -(right + left) / (right - left);
  m.m[13] = -(top + bottom) / (top - bottom);
  m.m[14] = -(zf + zn) / (zf - zn);
  return m;
}

static inline mat4 mat4_lookat(vec3 eye, vec3 center, vec3 up) {
  vec3 f = vnorm(vsub(center, eye)), s = vnorm(vcross(f, up)), u = vcross(s, f);
  return (mat4){{s.x,u.x,-f.x,0, s.y,u.y,-f.y,0, s.z,u.z,-f.z,0, -vdot(s,eye),-vdot(u,eye),vdot(f,eye),1}};
}

#endif
