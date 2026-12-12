// Orthographic, vertex-coloured MODL sprites. See docs/drawing.md for the profile.
#include "skinned_sprite.h"
#include "draw.h"
#include <orion/kernel/renderer.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { float r[3][3], n[3][3], p[3]; } skin_joint_t;
typedef struct { const uint8_t *p; size_t size; } skin_chunk_t;

typedef struct { skin_chunk_t vertices, weights, colors, faces; } skin_mesh_t;

struct skinned_sprite_s {
  uint8_t *file;
  skin_chunk_t view, bones, frames, clips;
  skin_mesh_t meshes[32];
  int mesh_count;
  uint32_t *visible;
  int width, height, joints, poses, last_frame;
  R_ModelVertex *points;
  R_ModelBatch batches[R_MODEL_MAX_BATCHES];
  int batch_count;
  irect16_t bounds;
};

struct skinned_sprite_cache_s {
  R_ModelTarget target;
  int frame;
};

static uint32_t skin_u16(const uint8_t *p) { return p[0] | (uint32_t)p[1]<<8; }
static uint32_t skin_u32(const uint8_t *p) { return skin_u16(p) | skin_u16(p+2)<<16; }
static float skin_float(const uint8_t *p) {
  uint32_t bits = skin_u32(p);
  float value;
  memcpy(&value, &bits, sizeof(value));
  return value;
}

static bool skin_fields(skinned_sprite_t *s, skin_chunk_t block, skin_mesh_t *mesh) {
  while (block.size) {
    if (block.size < 8) return false;
    const uint8_t *tag = block.p;
    uint32_t size = skin_u32(tag+4);
    bool container = size > INT32_MAX;
    if (container) size = 0u-size;
    if (size > block.size-8) return false;
    skin_chunk_t field = {tag+8, size}, *dest = NULL;
    if (mesh) {
      if      (!memcmp(tag, "VRTX", 4)) dest = &mesh->vertices;
      else if (!memcmp(tag, "WGHT", 4)) dest = &mesh->weights;
      else if (!memcmp(tag, "VCOL", 4)) dest = &mesh->colors;
      else if (!memcmp(tag, "FACE", 4)) dest = &mesh->faces;
    } else {
      if      (!memcmp(tag, "VIEW", 4)) dest = &s->view;
      else if (!memcmp(tag, "BONE", 4)) dest = &s->bones;
      else if (!memcmp(tag, "FRAM", 4)) dest = &s->frames;
      else if (!memcmp(tag, "ANIM", 4)) dest = &s->clips;
      else if (!memcmp(tag, "MESH", 4)) {
        if (!container || s->mesh_count == 32 || !skin_fields(s, field, &s->meshes[s->mesh_count++])) return false;
      }
    }
    if (dest) {
      if (container || dest->p || !size) return false;
      *dest = field;
    }
    block.p += 8+size;
    block.size -= 8+size;
  }
  return true;
}

static bool skin_validate_mesh(const skin_mesh_t *mesh, int joints) {
  size_t count = mesh->vertices.size/16, weights = mesh->weights.size/32;
  if (!count || count > 65536 || mesh->vertices.size%16 || mesh->colors.size != count*3 ||
      !mesh->faces.size || mesh->faces.size%6 || mesh->faces.size > 6*131072 || mesh->weights.size%32) return false;
  for (size_t i = 0; i < count; i++) {
    const uint8_t *v = mesh->vertices.p+i*16;
    uint32_t start = skin_u32(v+8), n = skin_u32(v+12);
    if (!n || n > 4 || start > weights || n > weights-start) return false;
    float sum = 0;
    for (uint32_t j = 0; j < n; j++) {
      const uint8_t *p = mesh->weights.p+32*(start+j);
      float bias = skin_float(p+28);
      if (skin_u32(p+24) >= (uint32_t)joints || !(bias >= 0 && bias <= 1)) return false;
      for (int k = 0; k < 6; k++) if (!(fabsf(skin_float(p+4*k)) <= 4096)) return false;
      sum += bias;
    }
    if (fabsf(sum-1) > .001f) return false;
  }
  for (size_t i = 0; i < mesh->faces.size; i += 2)
    if (skin_u16(mesh->faces.p+i) >= count) return false;
  return true;
}

static bool skin_validate(skinned_sprite_t *s, size_t size) {
  const uint8_t *file = s->file;
  if (size < 20 || memcmp(file, "MODL", 4) || skin_u32(file+4) != 8u-(uint32_t)size ||
      memcmp(file+8, "VERS", 4) || skin_u32(file+12) != 4 || skin_u32(file+16) != 200 ||
      !skin_fields(s, (skin_chunk_t){file+20, size-20}, NULL)) return false;
  s->joints = (int)(s->bones.size/80);
  if (!s->joints || s->joints > 128 || s->bones.size%80 || s->view.size != 20 ||
      !s->frames.size || s->frames.size%(40*s->joints) || !s->clips.size || s->clips.size%48 ||
      !s->mesh_count || s->clips.size/48 > 1024) return false;
  s->poses = (int)(s->frames.size/(40*s->joints));
  s->width = skin_u16(s->view.p);
  s->height = skin_u16(s->view.p+2);
  if (!s->width || !s->height || s->width > 512 || s->height > 512) return false;
  for (int i = 4; i < 20; i += 4) if (!(fabsf(skin_float(s->view.p+i)) <= 4096)) return false;
  for (int i = 0; i < s->joints; i++) {
    const uint8_t *b = s->bones.p+i*80;
    uint32_t parent = skin_u32(b+36);
    if (skin_u32(b+32) != (uint32_t)i || (parent != UINT32_MAX && parent >= (uint32_t)i)) return false;
  }
  s->visible = calloc(s->poses, sizeof(*s->visible));
  if (!s->visible) return false;
  for (size_t i = 0; i < s->clips.size; i += 48) {
    const uint8_t *p = s->clips.p+i;
    uint32_t first = skin_u32(p+32), end = skin_u32(p+36), fps = skin_u32(p+44);
    if (!p[0] || first >= end || end > (uint32_t)s->poses || !fps || fps > 60) return false;
    uint32_t mask = skin_u32(p+40);
    if (!mask || (s->mesh_count < 32 && mask >> s->mesh_count)) return false;
    for (uint32_t j = first; j < end; j++) {
      if (s->visible[j]) return false;
      s->visible[j] = mask;
    }
  }
  size_t points = 0;
  for (int i = 0; i < s->mesh_count; i++) {
    const skin_mesh_t *mesh = &s->meshes[i];
    if (!skin_validate_mesh(mesh, s->joints)) return false;
    points += mesh->vertices.size/16;
  }
  s->points = calloc(points, sizeof(*s->points));
  return s->points != NULL;
}

void skinned_sprite_free(skinned_sprite_t *s) {
  if (!s) return;
  free(s->file);
  free(s->visible);
  free(s->points);
  free(s);
}

skinned_sprite_t *skinned_sprite_load(const char *path) {
  FILE *fp = path ? fopen(path, "rb") : NULL;
  skinned_sprite_t *s = calloc(1, sizeof(*s));
  long size = fp && !fseek(fp, 0, SEEK_END) ? ftell(fp) : -1;
  if (!s || size < 20 || size > 8388608 || fseek(fp, 0, SEEK_SET) ||
      !(s->file = malloc(size)) || fread(s->file, 1, size, fp) != (size_t)size || !skin_validate(s, size)) goto fail;
  s->last_frame = -1;
  fclose(fp);
  return s;
fail:
  fprintf(stderr, "[skin] cannot load model path=%s bytes=%ld\n", path ? path : "(null)", size);
  fflush(stderr);
  if (fp) fclose(fp);
  skinned_sprite_free(s);
  return NULL;
}

bool skinned_sprite_clip(const skinned_sprite_t *s, const char *name, sprite_clip_t *clip) {
  if (s && name && clip && strlen(name) <= 32) for (size_t i = 0; i < s->clips.size; i += 48) {
    const uint8_t *p = s->clips.p+i;
    if (strncmp((const char *)p, name, 32)) continue;
    int first = skin_u32(p+32), end = skin_u32(p+36), fps = skin_u32(p+44);
    *clip = (sprite_clip_t){first, end-first, (1000+fps/2)/fps};
    return true;
  }
  fprintf(stderr, "[skin] clip unavailable model=%p name=%s output=%p\n", (void *)s, name ? name : "(null)", (void *)clip);
  fflush(stderr);
  return false;
}

// Compose local TRS and its inverse transpose together. Non-uniform eye and lip
// scales must never affect the normals as if they were positions.
static bool skin_pose(const skinned_sprite_t *s, int frame, skin_joint_t *joints) {
  for (int i = 0; i < s->joints; i++) {
    const uint8_t *p = s->frames.p + (frame*s->joints+i)*40;
    uint32_t id = skin_u32(s->bones.p+i*80+36);
    const skin_joint_t *parent = id == UINT32_MAX ? NULL : joints+id;
    skin_joint_t *j = joints+i;
    float x = skin_float(p+12), y = skin_float(p+16), z = skin_float(p+20), w = skin_float(p+24);
    if (!(fabsf(x*x+y*y+z*z+w*w-1) < .001f)) return false;
    float r[3][3] = {
      {1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)},
      {2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)},
      {2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)}
    };
    for (int row = 0; row < 3; row++) {
      j->p[row] = parent ? parent->p[row] : skin_float(p+row*4);
      if (parent) for (int k = 0; k < 3; k++) j->p[row] += parent->r[row][k]*skin_float(p+k*4);
      if (!(fabsf(j->p[row]) <= 4096)) return false;
      for (int col = 0; col < 3; col++) {
        float scale = skin_float(p+28+col*4);
        if (!(scale >= 0 && scale <= 100)) return false;
        if (!scale) {
          j->r[row][col] = j->n[row][col] = 0;
          continue;
        }
        float a = parent ? 0 : r[row][col], b = a;
        if (parent) for (int k = 0; k < 3; k++) {
          a += parent->r[row][k]*r[k][col];
          b += parent->n[row][k]*r[k][col];
        }
        j->r[row][col] = a*scale;
        j->n[row][col] = b/scale;
        if (!(fabsf(j->r[row][col]) < 4096 && fabsf(j->n[row][col]) < 4096)) return false;
      }
    }
  }
  return true;
}

static void skin_project(R_ModelVertex *points, const skinned_sprite_t *s, const skin_mesh_t *mesh, const skin_joint_t *joints) {
  const uint8_t *view = s->view.p;
  float cx = skin_float(view+4), cy = skin_float(view+8);
  float yaw = skin_float(view+12), pitch = skin_float(view+16);
  float a = cosf(yaw), b = sinf(yaw), c = cosf(pitch), d = sinf(pitch);
  for (size_t i = 0; i < mesh->vertices.size/16; i++) {
    const uint8_t *v = mesh->vertices.p+16*i;
    uint32_t first = skin_u32(v+8), count = skin_u32(v+12);
    float pos[3] = {0}, normal[3] = {0};
    for (uint32_t k = 0; k < count; k++) {
      const uint8_t *p = mesh->weights.p+32*(first+k);
      const skin_joint_t *j = joints+skin_u32(p+24);
      float bias = skin_float(p+28);
      for (int row = 0; row < 3; row++) {
        float x = j->p[row], n = 0;
        for (int col = 0; col < 3; col++) {
          x += j->r[row][col]*skin_float(p+4*col);
          n += j->n[row][col]*skin_float(p+12+4*col);
        }
        pos[row] += x*bias;
        normal[row] += n*bias;
      }
    }
    float front = -b*pos[0]-a*pos[1], nf = -b*normal[0]-a*normal[1];
    points[i] = (R_ModelVertex){cx+a*pos[0]-b*pos[1], cy+d*front-c*pos[2], c*front+d*pos[2],
                                a*normal[0]-b*normal[1], d*nf-c*normal[2], c*nf+d*normal[2], {0}};
    memcpy(points[i].rgb, mesh->colors.p+3*i, 3);
  }
}

bool skinned_sprite_frame(skinned_sprite_t *s, int frame) {
  if (!s || frame < 0 || frame >= s->poses) goto fail;
  size_t stride = s->joints*40;
  if (s->last_frame >= 0 && s->visible[frame] == s->visible[s->last_frame] &&
      !memcmp(s->frames.p+s->last_frame*stride, s->frames.p+frame*stride, stride)) return true;
  skin_joint_t joints[128];
  if (!s->visible[frame] || !skin_pose(s, frame, joints)) goto fail;
  float left = INFINITY, top = INFINITY, right = -INFINITY, bottom = -INFINITY;
  R_ModelVertex *points = s->points;
  s->batch_count = 0;
  for (int k = 0; k < s->mesh_count; k++) {
    if (!(s->visible[frame] & (1u << k))) continue;
    const skin_mesh_t *mesh = &s->meshes[k];
    int count = (int)(mesh->vertices.size/16);
    skin_project(points, s, mesh, joints);
    s->batches[s->batch_count++] = (R_ModelBatch){points, mesh->faces.p, count, (int)(mesh->faces.size/2)};
    for (int i = 0; i < count; i++) {
      const R_ModelVertex *v = points+i;
      if (!v->nx && !v->ny && !v->nz) continue;
      left = fminf(left, v->x);
      right = fmaxf(right, v->x);
      top = fminf(top, v->y);
      bottom = fmaxf(bottom, v->y);
    }
    points += count;
  }
  s->bounds = left < right && top < bottom
    ? R(floorf(left), floorf(top), ceilf(right)-floorf(left), ceilf(bottom)-floorf(top))
    : R(0, 0, 0, 0);
  s->last_frame = frame;
  return true;
fail:
  fprintf(stderr, "[skin] rejected frame=%d poses=%d\n", frame, s ? s->poses : 0);
  fflush(stderr);
  return false;
}

static irect16_t skin_fit(const skinned_sprite_t *s, irect16_t dst) {
  float scale = fminf((float)dst.w/s->width, (float)dst.h/s->height);
  return rect_center(dst, fmaxf(1, roundf(s->width*scale)), fmaxf(1, roundf(s->height*scale)));
}

irect16_t skinned_sprite_bounds(const skinned_sprite_t *s, irect16_t dst) {
  if (!s || !s->bounds.w || dst.w <= 0 || dst.h <= 0) return R(0, 0, 0, 0);
  dst = skin_fit(s, dst);
  float sx = (float)dst.w/s->width, sy = (float)dst.h/s->height;
  int x = floorf(s->bounds.x*sx), y = floorf(s->bounds.y*sy);
  return R(dst.x+x, dst.y+y, ceilf((s->bounds.x+s->bounds.w)*sx)-x, ceilf((s->bounds.y+s->bounds.h)*sy)-y);
}

void skinned_sprite_release_cache(skinned_sprite_cache_t **cache) {
  if (!cache || !*cache) return;
  R_DestroyModelTarget(&(*cache)->target);
  free(*cache);
  *cache = NULL;
}

bool skinned_sprite_draw(const skinned_sprite_t *s, skinned_sprite_cache_t **cache, irect16_t dst) {
  if (!cache || !s || s->last_frame < 0 || dst.w <= 0 || dst.h <= 0) {
    fprintf(stderr, "[skin] invalid draw frame=%d size=%dx%d\n", s ? s->last_frame : -1, dst.w, dst.h);
    fflush(stderr);
    return false;
  }
  if (!s->bounds.w) return true;
  if (!*cache && !(*cache = calloc(1, sizeof(**cache)))) {
    fprintf(stderr, "[skin] view cache allocation failed size=%dx%d\n", dst.w, dst.h);
    fflush(stderr);
    return false;
  }
  dst = skin_fit(s, dst);
  // Supersample small views. Limit the long edge without changing the camera.
  float scale = fmaxf(2, ui_surface_scale());
  scale = fminf(scale, 2048.0f/fmaxf(dst.w, dst.h));
  int w = fmaxf(1, roundf(dst.w*scale)), h = fmaxf(1, roundf(dst.h*scale));
  skinned_sprite_cache_t *view = *cache;
  if (view->frame != s->last_frame || view->target.w != w || view->target.h != h) {
    view->frame = -1;
    if (!R_RenderModel(&view->target, w, h, s->width, s->height, s->batches, s->batch_count)) return false;
    view->frame = s->last_frame;
  }
  draw_sprite_region((int)view->target.color, dst, UV_RECT(0, 0, 1, 1), 0xFFFFFFFFu, 0);
  return true;
}
