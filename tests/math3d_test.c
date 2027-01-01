#include "test_framework.h"
#include <orion/math/geometry.h>
#include <orion/math/quaternion.h>

static bool close_matrix(mat4 a, mat4 b) {
  for (int i = 0; i < 16; i++)
    if (!(fabsf(a.m[i] - b.m[i]) < 1e-4f)) return false;
  return true;
}

static void test_affine(void) {
  TEST("column-major transforms distinguish positions, directions and surface normals");
  mat4 rotation = mat4_rotate_axis(v3(0, 0, 2), 90);
  ASSERT_TRUE(close_matrix(rotation, mat4_rot_z(90)));
  mat4 m = mat4_mul(mat4_translate(v3(4, 5, 6)), mat4_mul(rotation, mat4_scale(v3(2, 3, 4))));
  ASSERT_TRUE(vlen(vsub(mat4_xform_point(m, v3(1, 0, 0)), v3(4, 7, 6))) < 1e-5f);
  vec3 tangent = mat4_xform_dir(m, v3(1, 1, 0));
  ASSERT_TRUE(fabsf(vdot(tangent, mat4_xform_normal(m, v3(1, -1, 0)))) < 1e-5f);
  ASSERT_TRUE(close_matrix(mat4_mul(m, mat4_affine_inverse(m)), mat4_identity()));
  mat4 inv = m;
  ASSERT_FALSE(mat4_inverse(mat4_scale(v3(1, 0, 1)), &inv));
  ASSERT_TRUE(close_matrix(inv, m));
  PASS();
}

static void test_camera(void) {
  TEST("perspective projection, view and inverse round-trip homogeneous points in place");
  mat4 view = mat4_lookat(v3(0, 0, 5), v3(0, 0, 0), v3(0, 1, 0));
  mat4 m = mat4_mul(mat4_perspective(90, 2, 1, 11), view), inv;
  ASSERT_TRUE(mat4_inverse(m, &inv));
  ASSERT_TRUE(close_matrix(mat4_mul(inv, m), mat4_identity()));
  vec4 p = {2, 1, 4, 1};
  mat4_mul_vec4(m, p, p);
  ASSERT_TRUE(fabsf(p[0] - 1) < 1e-5f && fabsf(p[1] - 1) < 1e-5f && fabsf(p[2] + p[3]) < 1e-5f);
  mat4_mul_vec4(inv, p, p);
  ASSERT_TRUE(fabsf(p[0] - 2) < 1e-5f && fabsf(p[2] - 4) < 1e-5f);
  PASS();
}

static void test_frustum(void) {
  TEST("normalized inward planes bound the editor view in OpenGL clip order");
  mat4 m = mat4_ortho(-2, 4, -3, 5, 1, 9);
  vec4 planes[6];
  mat4_frustum_planes(m, planes);
  const float offsets[] = {2, 4, 3, 5, -1, 9};
  for (int i = 0; i < 6; i++) {
    float direction = i < 4 ? 1 : -1;
    ASSERT_TRUE(fabsf(planes[i][i/2] - ((i & 1) ? -direction : direction)) < 1e-5f);
    ASSERT_TRUE(fabsf(planes[i][3] - offsets[i]) < 1e-5f);
  }
  float distance;
  vec3 low = v3(-2, -3, -9), high = v3(4, 5, -1);
  ASSERT_TRUE(ray_intersect_aabb(v3(0, 0, 0), v3(0, 0, -1), low, high, &distance));
  ASSERT_TRUE(distance == 1);
  ASSERT_FALSE(ray_intersect_aabb(v3(5, 0, 0), v3(0, 0, -1), low, high, NULL));
  PASS();
}

static void test_quaternions(void) {
  TEST("quaternion composition, half turns, shortest arc and X reflection");
  mat4 rotations[] = {mat4_rot_x(180), mat4_rot_y(180), mat4_rot_z(180), mat4_rot_xyz(v3(17, 24, 35))};
  for (int i = 0; i < 4; i++)
    ASSERT_TRUE(close_matrix(mat4_from_quat(quat_from_mat4(rotations[i])), rotations[i]));
  quat x = quat_from_mat4(mat4_rot_x(50)), z = quat_from_mat4(mat4_rot_z(90));
  ASSERT_TRUE(close_matrix(mat4_from_quat(quat_mul(z, x)), mat4_mul(mat4_rot_z(90), mat4_rot_x(50))));
  ASSERT_TRUE(close_matrix(mat4_from_quat(quat_mirror_x(z)), mat4_rot_z(-90)));
  quat opposite = {-z.w, -z.x, -z.y, -z.z};
  ASSERT_TRUE(close_matrix(mat4_from_quat(quat_slerp(z, opposite, .5f)), mat4_rot_z(90)));
  ASSERT_TRUE(close_matrix(mat4_from_quat(quat_slerp(quat_identity(), opposite, .5f)), mat4_rot_z(45)));
  ASSERT_TRUE(close_matrix(mat4_from_quat((quat){0}), mat4_identity()));
  PASS();
}

static void test_triangle(void) {
  TEST("triangle picking includes both faces, boundary and origin, rejects parallel and rear hits");
  vec3 a = v3(0, 0, 0), b = v3(1, 0, 0), c = v3(0, 1, 0);
  vec3 origin = v3(.5f, .5f, 1), d = v3(0, 0, -2);
  float t = -1;
  ASSERT_TRUE(ray_intersect_triangle(origin, d, a, b, c, 1e-8f, &t));
  ASSERT_TRUE(t == .5f);
  ASSERT_TRUE(ray_intersect_triangle(origin, d, a, c, b, 1e-8f, NULL));
  ASSERT_TRUE(ray_intersect_triangle(a, d, a, b, c, 1e-8f, &t));
  ASSERT_TRUE(t == 0);
  ASSERT_FALSE(ray_intersect_triangle(origin, b, a, b, c, 0, &t));
  ASSERT_FALSE(ray_intersect_triangle(origin, vscale(d, -1), a, b, c, 1e-8f, &t));
  ASSERT_FALSE(ray_intersect_triangle(v3(1, 1, 1), d, a, b, c, 1e-8f, &t));
  ASSERT_FALSE(ray_intersect_triangle(origin, d, a, b, b, 0, &t));
  ASSERT_TRUE(t == 0);
  vec3 shallow = v3(0, 0, -5e-8f);
  ASSERT_TRUE(ray_intersect_triangle(origin, shallow, a, b, c, 1e-8f, NULL));
  ASSERT_FALSE(ray_intersect_triangle(origin, shallow, a, b, c, 1e-7f, NULL));
  PASS();
}

static void test_orientation(void) {
  TEST("linear determinant tracks reflected winding and ignores translation");
  mat4 r = mat4_rotate_unit_axis_rad(v3(0, 1, 0), radians_from_degrees(30));
  ASSERT_TRUE(close_matrix(r, mat4_rot_y(30)));
  mat4 m = mat4_mul(mat4_translate(v3(1, 2, 3)), mat4_mul(r, mat4_scale(v3(-2, 3, 4))));
  ASSERT_TRUE(fabsf(mat4_linear_determinant(m) + 24) < 1e-5f);
  ASSERT_TRUE(mat4_linear_determinant(mat4_scale(v3(1, 0, 1))) == 0);
  ASSERT_TRUE(vlen(vnormalize_or_zero(v3(0, 0, 0))) == 0);
  ASSERT_TRUE(fabsf(vlen(vnormalize_or_zero(v3(3, 4, 0))) - 1) < 1e-6f);
  PASS();
}

int main(void) {
  TEST_START("Orion 3D math");
  test_affine();
  test_camera();
  test_frustum();
  test_triangle();
  test_orientation();
  test_quaternions();
  TEST_END();
}
