#ifndef ORION_MATH_QUATERNION_H
#define ORION_MATH_QUATERNION_H

#include "math3d.h"

typedef struct { float w, x, y, z; } quat;

static inline quat quat_identity(void) { return (quat){1, 0, 0, 0}; }

static inline quat quat_mul(quat a, quat b) {
  return (quat){
    a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z,
    a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y,
    a.w*b.y - a.x*b.z + a.y*b.w + a.z*b.x,
    a.w*b.z + a.x*b.y - a.y*b.x + a.z*b.w,
  };
}

static inline quat quat_normalize(quat q) {
  float length = sqrtf(q.w*q.w + q.x*q.x + q.y*q.y + q.z*q.z);
  if (length < 0.000001f) return quat_identity();
  return (quat){q.w/length, q.x/length, q.y/length, q.z/length};
}

static inline quat quat_from_mat4(mat4 m) {
  float xx = m.m[0], yx = m.m[1], zx = m.m[2];
  float xy = m.m[4], yy = m.m[5], zy = m.m[6];
  float xz = m.m[8], yz = m.m[9], zz = m.m[10];
  float trace = xx + yy + zz;
  quat q;
  if (trace > 0) {
    float k = sqrtf(trace + 1)*2;
    q = (quat){0.25f*k, (zy-yz)/k, (xz-zx)/k, (yx-xy)/k};
  } else if (xx > yy && xx > zz) {
    float k = sqrtf(1 + xx - yy - zz)*2;
    q = (quat){(zy-yz)/k, 0.25f*k, (xy+yx)/k, (xz+zx)/k};
  } else if (yy > zz) {
    float k = sqrtf(1 + yy - xx - zz)*2;
    q = (quat){(xz-zx)/k, (xy+yx)/k, 0.25f*k, (yz+zy)/k};
  } else {
    float k = sqrtf(1 + zz - xx - yy)*2;
    q = (quat){(yx-xy)/k, (xz+zx)/k, (yz+zy)/k, 0.25f*k};
  }
  return quat_normalize(q);
}

static inline mat4 mat4_from_quat(quat q) {
  q = quat_normalize(q);
  float x = q.x, y = q.y, z = q.z, w = q.w;
  mat4 m = mat4_identity();
  m.m[0] = 1-2*(y*y+z*z); m.m[4] = 2*(x*y-w*z);   m.m[8]  = 2*(x*z+w*y);
  m.m[1] = 2*(x*y+w*z);   m.m[5] = 1-2*(x*x+z*z); m.m[9]  = 2*(y*z-w*x);
  m.m[2] = 2*(x*z-w*y);   m.m[6] = 2*(y*z+w*x);   m.m[10] = 1-2*(x*x+y*y);
  return m;
}

static inline quat quat_slerp(quat a, quat b, float t) {
  float dot = a.w*b.w + a.x*b.x + a.y*b.y + a.z*b.z;
  if (dot < 0) {
    dot = -dot;
    b = (quat){-b.w, -b.x, -b.y, -b.z};
  }
  float ka = 1 - t, kb = t;
  if (dot < 0.9995f) {
    float angle = acosf(dot), sine = sinf(angle);
    ka = sinf(ka*angle)/sine;
    kb = sinf(kb*angle)/sine;
  }
  return quat_normalize((quat){a.w*ka+b.w*kb, a.x*ka+b.x*kb, a.y*ka+b.y*kb, a.z*ka+b.z*kb});
}

/* Reflect a rotation across x = 0. */
static inline quat quat_mirror_x(quat q) { return (quat){q.w, q.x, -q.y, -q.z}; }

#endif
