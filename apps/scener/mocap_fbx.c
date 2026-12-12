#include "simplegl.h"
#include "vendor/ufbx/ufbx.h"
#include <float.h>
#include <errno.h>

#define MIXAMO_MAX_JOINTS 256
#define MIXAMO_MAX_DEPTH 64
#define MIXAMO_AXES 3
#define MIXAMO_MAX_SAMPLES 4000000

typedef struct {
  const ufbx_node *node;
  ufbx_transform rest;
  ufbx_quat delta;
} mixamo_joint_t;

static ufbx_quat mixamo_inverse(ufbx_quat q) {
  q.x = -q.x;
  q.y = -q.y;
  q.z = -q.z;
  return q;
}

static vec3 mixamo_position(ufbx_vec3 p) {
  return v3((float)p.x, (float)p.y, (float)p.z);
}

static int mixamo_skeleton(const ufbx_node *node, int parent, bvh_clip_t *clip, mixamo_joint_t *bones) {
  if (node->bone) {
    if (clip->njoints >= MIXAMO_MAX_JOINTS || !node->name.length ||
        node->name.length >= sizeof(clip->joints[0].name) ||
        strpbrk(node->name.data, " \t\r\n{}") || bvh_find(clip, node->name.data) >= 0) return 0;
    int index = clip->njoints++;
    bvh_joint_t *joint = &clip->joints[index];
    memcpy(joint->name, node->name.data, node->name.length);
    joint->parent = parent;
    bones[index].node = node;
    bones[index].rest = ufbx_matrix_to_transform(&node->node_to_world);
    joint->offset = mixamo_position(bones[index].rest.translation);
    if (parent >= 0)
      joint->offset = vsub(joint->offset, mixamo_position(bones[parent].rest.translation));
    if (!isfinite(joint->offset.x) || !isfinite(joint->offset.y) || !isfinite(joint->offset.z)) return 0;
    joint->firstChannel = clip->nchannels;
    joint->nchannels = parent < 0 ? BVH_MAX_CHANNELS : MIXAMO_AXES;
    for (int i = 0; i < joint->nchannels; i++)
      joint->channels[i] = (parent < 0 ? 0 : MIXAMO_AXES) + i;
    clip->nchannels += joint->nchannels;
    parent = index;
  }
  for (size_t i = 0; i < node->children.count; i++)
    if (!mixamo_skeleton(node->children.data[i], parent, clip, bones)) return 0;
  return 1;
}

/* Mixamo exports can start with an empty take. Use the actual skeletal key range. */
static const ufbx_anim *mixamo_take(const ufbx_scene *scene, double *start, double *end) {
  for (size_t i = 0; i < scene->anim_stacks.count; i++) {
    const ufbx_anim_stack *stack = scene->anim_stacks.data[i];
    *start = INFINITY;
    *end = -INFINITY;
    for (size_t j = 0; j < stack->layers.count; j++) {
      ufbx_anim_prop_list props = stack->layers.data[j]->anim_props;
      for (size_t k = 0; k < props.count; k++) {
        const ufbx_node *node = ufbx_as_node(props.data[k].element);
        if (!node || !node->bone) continue;
        for (int axis = 0; axis < MIXAMO_AXES; axis++) {
          const ufbx_anim_curve *curve = props.data[k].anim_value->curves[axis];
          if (!curve || !curve->keyframes.count) continue;
          *start = fmin(*start, curve->min_time);
          *end = fmax(*end, curve->max_time);
        }
      }
    }
    if (*end >= *start) return stack->anim;
  }
  return NULL;
}

static int mixamo_sample(const ufbx_scene *pose, mixamo_joint_t *bones, bvh_clip_t *clip, int frame) {
  float *first = clip->data + (size_t)frame * clip->nchannels;
  float *row = first;
  for (int i = 0; i < clip->njoints; i++) {
    const bvh_joint_t *joint = &clip->joints[i];
    const ufbx_node *node = pose->nodes.data[bones[i].node->typed_id];
    ufbx_transform world = ufbx_matrix_to_transform(&node->node_to_world);
    /* BVH rest axes are aligned with the world. Remove FBX bind rotations
       first, then express the animated delta relative to the parent delta. */
    ufbx_quat delta = ufbx_quat_mul(world.rotation, mixamo_inverse(bones[i].rest.rotation));
    bones[i].delta = delta;
    if (joint->parent < 0) {
      vec3 move = vsub(mixamo_position(world.translation), joint->offset);
      *row++ = move.x;
      *row++ = move.y;
      *row++ = move.z;
    } else {
      delta = ufbx_quat_mul(mixamo_inverse(bones[joint->parent].delta), delta);
    }
    /* Scener post-multiplies the BVH X,Y,Z channels in file order. */
    ufbx_vec3 angles = ufbx_quat_to_euler(delta, UFBX_ROTATION_ORDER_ZYX);
    *row++ = (float)angles.x;
    *row++ = (float)angles.y;
    *row++ = (float)angles.z;
  }
  for (int i = 0; i < clip->nchannels; i++) if (!isfinite(first[i])) return 0;
  return 1;
}

bvh_clip_t *mixamo_load_fbx(const char *path, double fps, double units_per_meter) {
  if (!isfinite(units_per_meter) || units_per_meter < FLT_MIN || units_per_meter > FLT_MAX) {
    fprintf(stderr, "[mixamo] %s: invalid units per metre %g\n", path, units_per_meter);
    fflush(stderr);
    return NULL;
  }
  ufbx_load_opts opts = {0};
  opts.file_format = UFBX_FILE_FORMAT_FBX;
  opts.ignore_geometry = true;
  opts.ignore_embedded = true;
  opts.target_axes = ufbx_axes_right_handed_z_up;
  opts.target_unit_meters = 1.0 / units_per_meter;
  opts.node_depth_limit = MIXAMO_MAX_DEPTH;
  ufbx_error error = {0};
  ufbx_scene *scene = ufbx_load_file(path, &opts, &error);
  bvh_clip_t *clip = NULL;
  mixamo_joint_t *bones = NULL;
  char detail[512];
  const char *reason = NULL;
  if (!scene) goto decode_error;
  const ufbx_node *hips = NULL;
  for (size_t i = 0; i < scene->nodes.count; i++) {
    const ufbx_node *node = scene->nodes.data[i];
    const char *base = strrchr(node->name.data, ':');
    if (!node->bone || strcmp(base ? base + 1 : node->name.data, "Hips")) continue;
    if (hips) { reason = "multiple Hips skeletons"; goto fail; }
    hips = node;
  }
  if (!hips) { reason = "missing Mixamo Hips bone"; goto fail; }
  double start, end;
  const ufbx_anim *anim = mixamo_take(scene, &start, &end);
  if (!anim) { reason = "no animated skeleton"; goto fail; }
  if (fps == 0) fps = scene->settings.frames_per_second;
  double frames = round((end - start) * fps) + 1;
  if (!isfinite(frames) || fps < FLT_MIN || fps > FLT_MAX || frames < 1 || frames > MIXAMO_MAX_SAMPLES) {
    reason = "invalid frame rate or animation duration";
    goto fail;
  }
  reason = "cannot allocate motion data";
  clip = calloc(1, sizeof(*clip));
  if (!clip) goto fail;
  bones = calloc(MIXAMO_MAX_JOINTS, sizeof(*bones));
  clip->cjoints = MIXAMO_MAX_JOINTS;
  clip->joints = calloc(clip->cjoints, sizeof(*clip->joints));
  if (!bones || !clip->joints) goto fail;
  if (!mixamo_skeleton(hips, -1, clip, bones)) {
    reason = "invalid bone transform, name or hierarchy size";
    goto fail;
  }
  clip->nframes = (int)frames;
  clip->frameTime = (float)(1.0 / fps);
  if (clip->nframes > MIXAMO_MAX_SAMPLES / clip->njoints) {
    reason = "too many joint samples";
    goto fail;
  }
  clip->data = malloc((size_t)clip->nframes * clip->nchannels * sizeof(float));
  if (!clip->data) goto fail;
  for (int i = 0; i < clip->nframes; i++) {
    ufbx_scene *pose = ufbx_evaluate_scene(scene, anim, start + i / fps, NULL, &error);
    if (!pose) goto decode_error;
    int ok = mixamo_sample(pose, bones, clip, i);
    ufbx_free_scene(pose);
    if (!ok) { reason = "non-finite joint transform"; goto fail; }
  }
  free(bones);
  ufbx_free_scene(scene);
  return clip;

decode_error:
  ufbx_format_error(detail, sizeof(detail), &error);
  reason = detail;
fail:
  fprintf(stderr, "[mixamo] %s: %s\n", path, reason);
  fflush(stderr);
  bvh_free(clip);
  free(bones);
  ufbx_free_scene(scene);
  return NULL;
}

static int mixamo_write_joint(FILE *file, const bvh_clip_t *clip, int index, int depth) {
  const bvh_joint_t *joint = &clip->joints[index];
  int indent = depth * 2;
  fprintf(file, "%*s%s %s\n%*s{\n", indent, "", depth ? "JOINT" : "ROOT", joint->name, indent, "");
  fprintf(file, "%*sOFFSET %.9g %.9g %.9g\n", indent + 2, "", joint->offset.x, joint->offset.y, joint->offset.z);
  fprintf(file, "%*sCHANNELS %d %sXrotation Yrotation Zrotation\n", indent + 2, "", joint->nchannels,
          depth ? "" : "Xposition Yposition Zposition ");
  int next = index + 1;
  while (next < clip->njoints && clip->joints[next].parent == index)
    next = mixamo_write_joint(file, clip, next, depth + 1);
  if (next == index + 1)
    fprintf(file, "%*sEnd Site\n%*s{\n%*sOFFSET 0 0 0\n%*s}\n", indent+2, "", indent+2, "", indent+4, "", indent+2, "");
  fprintf(file, "%*s}\n", indent, "");
  return next;
}

int mixamo_convert(const char *src, const char *dst, double fps, double units_per_meter) {
  bvh_clip_t *clip = mixamo_load_fbx(src, fps, units_per_meter);
  if (!clip) return 0;
  FILE *file = fopen(dst, "wbx");
  if (!file) {
    fprintf(stderr, "[mixamo] cannot create %s: %s\n", dst, strerror(errno));
    fflush(stderr);
    bvh_free(clip);
    return 0;
  }
  fputs("HIERARCHY\n", file);
  mixamo_write_joint(file, clip, 0, 0);
  fprintf(file, "MOTION\nFrames: %d\nFrame Time: %.9g\n", clip->nframes, clip->frameTime);
  for (int i = 0; i < clip->nframes; i++) {
    const float *row = clip->data + (size_t)i * clip->nchannels;
    for (int j = 0; j < clip->nchannels; j++)
      fprintf(file, "%.9g%c", row[j], j+1 == clip->nchannels ? '\n' : ' ');
  }
  int failed = ferror(file);
  if (fclose(file) != 0 || failed) {
    fprintf(stderr, "[mixamo] failed to write %s\n", dst);
    fflush(stderr);
    remove(dst);
    bvh_free(clip);
    return 0;
  }
  printf("%s -> %s (%d bones, %d frames, %g fps)\n", src, dst, clip->njoints, clip->nframes, 1.0 / clip->frameTime);
  bvh_free(clip);
  return 1;
}
