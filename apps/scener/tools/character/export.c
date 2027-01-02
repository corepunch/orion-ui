/*
 * Native character GLB exporter and round-trip fixture. Usage: character_export --characters DIR --body BASE --out DIR
 * NAME [NAME ...]
 */
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>
#include <dirent.h>
#include "../../model_plugin.h"
#include <orion/user/image.h>
#include "../../models/character/make.h"

#define EXPORT_JOINTS RIG_JOINTS
#define EXPORT_PARTS (GROUPS + 2)
#define EXPORT_CLIPS RIG_TAKES
#define EXPORT_TRACKS (EXPORT_CLIPS * EXPORT_JOINTS * 2)
#define EXPORT_PATH 4096

typedef struct {
  uint8_t	 *data;
  size_t	  size, cap;
} bytes_t;
typedef struct {
  char		 *data;
  size_t	  size, cap;
  bool		  failed;
} export_text_t;
typedef struct {
  int		  parent;
  float		  move[3], turn[4], scale[3], inverse[16];
  char		  name[RIG_NAME];
} joint_t;
typedef struct {
  scener_model_vertex_t *vertices;
  uint32_t	 *triangles;
  int		  nvertices, ntriangles, image;
  float		  color[3], roughness, metallic;
  bool		  unlit, two_sided;
} part_t;
typedef struct {
  char		  name[RIG_NAME];
} clip_t;
typedef struct {
  int		  clip, joint, path, keys;
  float		 *times, *values;
} track_t;
typedef struct {
  const char	 *folder, *characters, *body, *character;
  joint_t	  joint[EXPORT_JOINTS];
  int		  njoints;
  part_t	  part[EXPORT_PARTS];
  int		  nparts;
  uint8_t	 *pixels;
  int		  width, height;
  bool		  smooth, repeat;
  clip_t	  clip[EXPORT_CLIPS];
  int		  nclips;
  track_t	  track[EXPORT_TRACKS];
  int		  ntracks;
} character_export_t;
typedef struct {
  size_t	  offset, length;
  int		  target;
} export_view_t;
typedef struct {
  int		  view, type, count, components;
  const char	 *shape;
  float		  low[4], high[4];
  bool		  bounds, normalized;
} export_accessor_t;
typedef struct {
  int		  pos, normal, uv, color, joints, weights, indices;
} export_part_accessors_t;
typedef struct {
  int		  input, output, clip, joint, path;
} animation_channel_t;

enum {
TYPE_UBYTE = 5121, TYPE_FLOAT = 5126, TYPE_SCALAR = 5126, TYPE_USHORT = 5123, TYPE_UINT = 5125};

extern const	scener_model_plugin_t *scener_get_model_plugin(void);

static bool
bytes_reserve(bytes_t * b, size_t add)
{
  if (add > SIZE_MAX - b->size)
    return false;
  size_t	  need = b->size + add;
  if (need <= b->cap)
    return true;
  size_t	  cap = b->cap ? b->cap : 65536;
  while (cap < need) {
    if (cap > SIZE_MAX / 2) {
      cap = need;
      break;
    } cap *= 2;
  }
  uint8_t	 *data = realloc(b->data, cap);
  if (!data)
    return false;
  b->data = data;
  b->cap = cap;
  return true;
}
static bool	bytes_put(bytes_t * b, const void *data, size_t size){
  if (!size)
    return true;
  if (!data || !bytes_reserve(b, size))
    return false;
  memcpy(b->data + b->size, data, size);
  b->size += size;
  return true;
}
static bool	bytes_align(bytes_t * b) {
  static const	  uint8_t zero[4] = {0};
  return bytes_put(b, zero, (4 - (b->size & 3)) & 3);
}
static bool
export_text_add(export_text_t * t, const char *fmt,...)
{
  va_list	  ap;
  va_start(ap, fmt);
  int		  n = vsnprintf(NULL, 0, fmt, ap);
  va_end(ap);
  if (n < 0)
    return false;
  size_t	  need = t->size + (size_t) n + 1;
  if (t->failed)
    return false;
  if (need > t->cap) {
    size_t	    cap = t->cap ? t->cap : 2048;
    while (cap < need) {
      if (cap > SIZE_MAX / 2) {
	t->failed = true;
	return false;
      } cap *= 2;
    } char	   *p = realloc(t->data, cap);
    if (!p) {
      t->failed = true;
      return false;
    } t->data = p;
    t->cap = cap;
  }
  va_start(ap, fmt);
  vsnprintf(t->data + t->size, (size_t) n + 1, fmt, ap);
  va_end(ap);
  t->size += (size_t) n;
  return true;
}
static bool
export_json_string(export_text_t * t, const char *s)
{
  if (!export_text_add(t, "\""))
    return false;
  for (; *s; s++) {
    unsigned char   c = (unsigned char)*s;
    if (c == '"' || c == '\\') {
      if (!export_text_add(t, "\\%c", c))
	return false;
    } else if (c < 32) {
      if (!export_text_add(t, "\\u%04x", c))
	return false;
    } else if (!export_text_add(t, "%c", c))
      return false;
  }
  return export_text_add(t, "\"");
}
static const char *
build_attribute(void *context, const char *key, const char *fallback)
{
  character_export_t *b = context;
  if (!strcmp(key, "characters"))
    return b->characters;
  if (!strcmp(key, "body"))
    return b->body;
  if (!strcmp(key, "character"))
    return b->character;
  if (!strcmp(key, "atlas"))
    return "256";
  return fallback;
}
static int
build_joint(void *context, const scener_model_joint_t * from)
{
  character_export_t *b = context;
  if (b->njoints >= EXPORT_JOINTS || !from)
    return -1;
  joint_t	 *to = &b->joint[b->njoints];
  to->parent = from->parent;
  memcpy(to->move, from->move, sizeof to->move);
  memcpy(to->turn, from->turn, sizeof to->turn);
  memcpy(to->scale, from->scale, sizeof to->scale);
  if (from->inverse_bind)
    memcpy(to->inverse, from->inverse_bind, sizeof to->inverse);
  else
    memset(to->inverse, 0, sizeof to->inverse);
  return b->njoints++;
}
static int
build_image(void *context, const scener_model_image_t * from)
{
  character_export_t *b = context;
  if (!from || !from->pixels || from->width < 1 || from->height < 1)
    return -1;
  size_t	  size = (size_t) from->width * (size_t) from->height * 4;
  b->pixels = malloc(size);
  if (!b->pixels)
    return -1;
  memcpy(b->pixels, from->pixels, size);
  b->width = from->width;
  b->height = from->height;
  b->smooth = from->smooth;
  b->repeat = from->repeat;
  return 0;
}
static int build_part(void *context, const scener_model_part_t *from) {
  character_export_t *b = context;
  if (!from || !from->vertices || !from->triangles || b->nparts >= EXPORT_PARTS ||
      from->nvertices < 1 || from->nvertices > UINT16_MAX || from->ntriangles < 1)
    return -1;

  int triangles = from->ntriangles;
  for (int i = 0; i < b->nparts; i++) triangles += b->part[i].ntriangles;
  if (triangles > BODY_TRIANGLES) return -1;
  for (int i = 0; i < b->nparts; i++) {
    const part_t *p = &b->part[i];
    if (p->image != from->image || memcmp(p->color, from->color, sizeof from->color) ||
        p->roughness != from->roughness || p->metallic != from->metallic ||
        p->unlit != from->unlit || p->two_sided != from->two_sided)
      return -1;
  }
  for (int v = 0; v < from->nvertices; v++) {
    const scener_model_vertex_t *x = &from->vertices[v];
    int influences = 0;
    float total = 0;
    for (int k = 0; k < 4; k++) {
      if (!isfinite(x->weight[k]) || x->weight[k] < 0) return -1;
      if (x->weight[k] > 0) {
        influences++;
        if (x->joint[k] >= b->njoints) return -1;
      }
      total += x->weight[k];
    }
    if (influences < 1 || influences > MESH_HOLDS || fabsf(total - 1.f) > 1e-5f) return -1;
  }
  for (int k = 0; k < from->ntriangles * 3; k++)
    if (from->triangles[k] >= (uint32_t)from->nvertices) return -1;

  part_t *to = &b->part[b->nparts];
  to->vertices = malloc(sizeof *to->vertices * (size_t)from->nvertices);
  to->triangles = malloc(sizeof *to->triangles * (size_t)from->ntriangles * 3);
  if (!to->vertices || !to->triangles) {
    free(to->vertices);
    free(to->triangles);
    *to = (part_t){0};
    return -1;
  }
  memcpy(to->vertices, from->vertices, sizeof *to->vertices * (size_t)from->nvertices);
  memcpy(to->triangles, from->triangles, sizeof *to->triangles * (size_t)from->ntriangles * 3);
  to->nvertices = from->nvertices;
  to->ntriangles = from->ntriangles;
  to->image = from->image;
  memcpy(to->color, from->color, sizeof to->color);
  to->roughness = from->roughness;
  to->metallic = from->metallic;
  to->unlit = from->unlit;
  to->two_sided = from->two_sided;
  return b->nparts++;
}
static int
build_clip(void *context, const char *name)
{
  character_export_t *b = context;
  if (!name || b->nclips >= EXPORT_CLIPS)
    return -1;
  clip_t	 *c = &b->clip[b->nclips];
  snprintf(c->name, sizeof c->name, "%s", name);
  return b->nclips++;
}
static int build_track(void *context, const scener_model_track_t *from) {
  character_export_t *b = context;
  if (!from || !from->times || !from->values || b->ntracks >= EXPORT_TRACKS || from->keys < 1 ||
      from->clip < 0 || from->clip >= b->nclips || from->joint < 0 || from->joint >= b->njoints ||
      (from->path != SCENER_MODEL_MOVE && from->path != SCENER_MODEL_TURN))
    return -1;
  int width = from->path == SCENER_MODEL_TURN ? 4 : 3;
  for (int k = 0; k < from->keys; k++) {
    if (!isfinite(from->times[k]) || from->times[k] < 0 || (k && from->times[k] < from->times[k - 1])) return -1;
    for (int j = 0; j < width; j++) if (!isfinite(from->values[k * width + j])) return -1;
  }
  track_t *to = &b->track[b->ntracks];
  to->times = malloc(sizeof(float) * (size_t)from->keys);
  to->values = malloc(sizeof(float) * (size_t)from->keys * (size_t)width);
  if (!to->times || !to->values) {
    free(to->times);
    free(to->values);
    memset(to, 0, sizeof *to);
    return -1;
  }
  memcpy(to->times, from->times, sizeof(float) * (size_t)from->keys);
  memcpy(to->values, from->values, sizeof(float) * (size_t)from->keys * (size_t)width);
  to->clip = from->clip;
  to->joint = from->joint;
  to->path = from->path;
  to->keys = from->keys;
  return b->ntracks++;
}
static void	build_warn(void *context, const char *message){
  (void)context;
  if (message)
    fprintf(stderr, "warning: %s\n", message);
}
static void
build_free(character_export_t * b)
{
  for (int i = 0; i < b->nparts; i++) {
    free(b->part[i].vertices);
    free(b->part[i].triangles);
  }
  for (int i = 0; i < b->ntracks; i++) {
    free(b->track[i].times);
    free(b->track[i].values);
  }
  free(b->pixels);
}

/* Use Orion's in-memory encoder, which the app uses for image output too. */
static bool
png_image(const character_export_t * b, bytes_t * out)
{
  size_t	  size = 0;
  uint8_t	 *png = encode_image_png(b->pixels, b->width, b->height, &size);
  bool		  good = png && bytes_put(out, png, size);
  free(png);
  return good;
}

static bool	grow_views(export_view_t * *v, int *n, int *cap){
  if (*n < *cap)
    return true;
  int		  c = *cap ? *cap * 2 : 32;
  export_view_t	 *p = realloc(*v, sizeof **v * (size_t) c);
  if (!p)
    return false;
  *v = p;
  *cap = c;
  return true;
}
static bool	grow_accessors(export_accessor_t * *v, int *n, int *cap){
  if (*n < *cap)
    return true;
  int		  c = *cap ? *cap * 2 : 32;
  export_accessor_t *p = realloc(*v, sizeof **v * (size_t) c);
  if (!p)
    return false;
  *v = p;
  *cap = c;
  return true;
}
static int
add_view(bytes_t * bin, export_view_t * *views, int *nviews, int *cviews, const void *data, size_t size, int target)
{
  if (!bytes_align(bin) || !grow_views(views, nviews, cviews) || *nviews >= 4096)
    return -1;
  int		  i = (*nviews)++;
  (*views)[i] = (export_view_t) {
    bin->size, size, target
  };
  return bytes_put(bin, data, size) ? i : -1;
}
static int
add_accessor(bytes_t * bin, export_view_t * *views, int *nviews, int *cviews, export_accessor_t * *accessors, int *naccessors, int *caccessors,
	     const void *data, size_t size, int target, int type, int count, int components, const char *shape, const float *low, const float *high)
{
  if (!bytes_align(bin) || !grow_views(views, nviews, cviews) || !grow_accessors(accessors, naccessors, caccessors) || *nviews >= 4096 || *naccessors >= 4096)
    return -1;
  int		  vi = (*nviews)++, ai = (*naccessors)++;
  (*views)[vi] = (export_view_t) {
    bin->size, size, target
  };
  if (!bytes_put(bin, data, size))
    return -1;
  export_accessor_t *a = &(*accessors)[ai];
  *a = (export_accessor_t) {
    .view = vi,.type = type,.count = count,.components = components,.shape = shape
  };
  if (low && high) {
    memcpy(a->low, low, (size_t) components * sizeof(float));
    memcpy(a->high, high, (size_t) components * sizeof(float));
    a->bounds = true;
  }
  return ai;
}
static void	glb_u32(uint8_t * p, uint32_t n) {
  p[0] = (uint8_t) n;
  p[1] = (uint8_t) (n >> 8);
  p[2] = (uint8_t) (n >> 16);
  p[3] = (uint8_t) (n >> 24);
}
/* Distribute the remainder by fractional weight so the stored bytes sum to 255. */
static void
pack_weights(const float weight[4], uint8_t packed[4])
{
  double total = (double)weight[0] + weight[1] + weight[2] + weight[3];
  double remainder[4];
  int unassigned = UINT8_MAX;
  for (int k = 0; k < 4; k++) {
    double scaled = UINT8_MAX * (double)weight[k] / total;
    packed[k] = (uint8_t)scaled;
    remainder[k] = scaled - packed[k];
    unassigned -= packed[k];
  }
  while (unassigned > 0) {
    int largest = 0;
    for (int k = 1; k < 4; k++)
      if (remainder[k] > remainder[largest]) largest = k;
    packed[largest]++;
    remainder[largest] = -1;
    unassigned--;
  }
}
static bool
write_glb(const char *path, character_export_t * b)
{
  bytes_t	  bin = {0}, png = {0};
  export_view_t	 *views = NULL;
  export_accessor_t *accessors = NULL;
  int		  nviews = 0, cviews = 0, naccessors = 0, caccessors = 0;
  export_part_accessors_t *pa = calloc((size_t) b->nparts, sizeof *pa);
  int		 *time_accessors = malloc(sizeof(int) * (size_t) b->nclips);
  int		 *track_output = malloc(sizeof(int) * (size_t) b->ntracks);
  bool		  ok = pa && time_accessors && track_output && b->njoints && b->nparts && b->nclips && png_image(b, &png);
  if (!ok)
    goto done;
  int		  image_view = add_view(&bin, &views, &nviews, &cviews, png.data, png.size, 0);
  if (image_view < 0) {
    ok = false;
    goto done;
  }
  int		  ibm = -1;
  float		 *matrices = malloc(sizeof(float) * (size_t) b->njoints * 16);
  if (!matrices) {
    ok = false;
    goto done;
  }
  for (int j = 0; j < b->njoints; j++)
    memcpy(matrices + (size_t) j * 16, b->joint[j].inverse, sizeof(float) * 16);
  ibm = add_accessor(&bin, &views, &nviews, &cviews, &accessors, &naccessors, &caccessors, matrices, sizeof(float) * (size_t) b->njoints * 16, 0, TYPE_FLOAT, b->njoints, 16, "MAT4", NULL, NULL);
  free(matrices);
  if (ibm < 0) {
    ok = false;
    goto done;
  }
  for (int i = 0; i < b->nparts; i++) {
    part_t	   *p = &b->part[i];
    size_t	    nv = (size_t) p->nvertices, ni = (size_t) p->ntriangles * 3;
    float	   *pos = malloc(sizeof(float) * nv * 3), *normal = malloc(sizeof(float) * nv * 3), *uv = malloc(sizeof(float) * nv * 2),
                   *color = malloc(sizeof(float) * nv * 4);
    uint8_t *weights = malloc(nv * 4), *joints = malloc(nv * 4);
    float	    low[3] = {INFINITY, INFINITY, INFINITY}, high[3] = {-INFINITY, -INFINITY, -INFINITY};
    if (!pos || !normal || !uv || !color || !weights || !joints) {
      free(pos);
      free(normal);
      free(uv);
      free(color);
      free(weights);
      free(joints);
      ok = false;
      goto done;
    }
    for (size_t v = 0; v < nv; v++) {
      const	      scener_model_vertex_t *x = &p->vertices[v];
      for (int k = 0; k < 3; k++) {
	pos[v * 3 + k] = x->position[k];
	normal[v * 3 + k] = x->normal[k];
	if (x->position[k] < low[k])
	  low[k] = x->position[k];
	if (x->position[k] > high[k])
	  high[k] = x->position[k];
      } uv[v * 2] = x->uv[0];
      uv[v * 2 + 1] = x->uv[1];
      pack_weights(x->weight, weights + v * 4);
      for (int k = 0; k < 4; k++)
        joints[v * 4 + k] = weights[v * 4 + k] ? (uint8_t)x->joint[k] : 0;
      color[v * 4] = color[v * 4 + 1] = color[v * 4 + 2] = x->shade;
      color[v * 4 + 3] = 1.f;
    }
    export_part_accessors_t *a = &pa[i];
    a->pos = add_accessor(&bin, &views, &nviews, &cviews, &accessors, &naccessors, &caccessors, pos, sizeof(float) * nv * 3, 34962, TYPE_FLOAT, (int)nv, 3, "VEC3", low, high);
    a->normal = add_accessor(&bin, &views, &nviews, &cviews, &accessors, &naccessors, &caccessors, normal, sizeof(float) * nv * 3, 34962, TYPE_FLOAT, (int)nv, 3, "VEC3", NULL, NULL);
    a->uv = add_accessor(&bin, &views, &nviews, &cviews, &accessors, &naccessors, &caccessors, uv, sizeof(float) * nv * 2, 34962, TYPE_FLOAT, (int)nv, 2, "VEC2", NULL, NULL);
    a->color = add_accessor(&bin, &views, &nviews, &cviews, &accessors, &naccessors, &caccessors, color, sizeof(float) * nv * 4, 34962, TYPE_FLOAT, (int)nv, 4, "VEC4", NULL, NULL);
    a->joints = add_accessor(&bin, &views, &nviews, &cviews, &accessors, &naccessors, &caccessors, joints, nv * 4, 34962, TYPE_UBYTE, (int)nv, 4, "VEC4", NULL, NULL);
    a->weights = add_accessor(&bin, &views, &nviews, &cviews, &accessors, &naccessors, &caccessors, weights, nv * 4, 34962, TYPE_UBYTE, (int)nv, 4, "VEC4", NULL, NULL);
    if (a->weights >= 0) accessors[a->weights].normalized = true;
    {
      uint16_t	     *packed = malloc(sizeof(uint16_t) * ni);
      if (!packed) {
	free(pos);
	free(normal);
	free(uv);
	free(color);
	free(weights);
	free(joints);
	ok = false;
	goto done;
      } for (size_t k = 0; k < ni; k++) {
	if (p->triangles[k] > UINT16_MAX) {
	  free(packed);
	  free(pos);
	  free(normal);
	  free(uv);
	  free(color);
	  free(weights);
	  free(joints);
	  ok = false;
	  goto done;
	} packed[k] = (uint16_t) p->triangles[k];
      } a->indices = add_accessor(&bin, &views, &nviews, &cviews, &accessors, &naccessors, &caccessors, packed, sizeof(uint16_t) * ni, 34963, TYPE_USHORT, (int)ni, 1, "SCALAR", NULL, NULL);
      free(packed);
    }
    free(pos);
    free(normal);
    free(uv);
    free(color);
    free(weights);
    free(joints);
    if (a->pos < 0 || a->normal < 0 || a->uv < 0 || a->color < 0 || a->joints < 0 || a->weights < 0 || a->indices < 0) {
      ok = false;
      goto done;
    }
  }
  for (int c = 0; c < b->nclips; c++)
    time_accessors[c] = -1;
  for (int i = 0; i < b->ntracks; i++) {
    track_t *t = &b->track[i];
    int width = t->path == SCENER_MODEL_TURN ? 4 : 3;
    if (t->clip < 0 || t->clip >= b->nclips || t->joint < 0 || t->joint >= b->njoints) {
      ok = false;
      goto done;
    }
    if (time_accessors[t->clip] < 0) {
      float low = t->times[0], high = t->times[t->keys - 1];
      time_accessors[t->clip] = add_accessor(&bin, &views, &nviews, &cviews, &accessors, &naccessors,
          &caccessors, t->times, sizeof(float) * (size_t) t->keys, 0, TYPE_SCALAR, t->keys, 1, "SCALAR", &low, &high);
    }
    track_output[i] = add_accessor(&bin, &views, &nviews, &cviews, &accessors, &naccessors, &caccessors,
        t->values, sizeof(float) * (size_t) t->keys * (size_t) width, 0, TYPE_FLOAT, t->keys, width,
        width == 4 ? "VEC4" : "VEC3", NULL, NULL);
    if (time_accessors[t->clip] < 0 || track_output[i] < 0) {
      ok = false;
      goto done;
    }
  }
  export_text_t js = {0}, nodes = {0}, meshes = {0}, materials = {0};
  export_text_t animations = {0}, channels = {0}, samplers = {0};
  export_text_t scene_nodes = {0}, joint_list = {0};
  for (int j = 0; j < b->njoints; j++) {
    if (j)
      export_text_add(&joint_list, ",");
    export_text_add(&joint_list, "%d", j);
  }
  for (int j = 0; j < b->njoints; j++) {
    joint_t *x = &b->joint[j];
    if (j)
      export_text_add(&nodes, ",");
    export_text_add(&nodes, "{\"name\":");
    if (x->name[0])
      export_json_string(&nodes, x->name);
    else
      export_text_add(&nodes, "\"Joint-%d\"", j);
    export_text_add(&nodes,
        ",\"translation\":[%.9g,%.9g,%.9g],\"rotation\":[%.9g,%.9g,%.9g,%.9g],\"scale\":[%.9g,%.9g,%.9g]",
        x->move[0], x->move[1], x->move[2], x->turn[0], x->turn[1], x->turn[2], x->turn[3],
        x->scale[0], x->scale[1], x->scale[2]);
    int children = 0;
    for (int k = 0; k < b->njoints; k++)
      children += b->joint[k].parent == j;
    if (children) {
      export_text_add(&nodes, ",\"children\":[");
      int first = 1;
      for (int k = 0; k < b->njoints; k++) {
        if (b->joint[k].parent == j) {
          export_text_add(&nodes, "%s%d", first ? "" : ",", k);
          first = 0;
        }
      }
      export_text_add(&nodes, "]");
    }
    export_text_add(&nodes, "}");
    if (x->parent < 0) {
      if (scene_nodes.size)
	export_text_add(&scene_nodes, ",");
      export_text_add(&scene_nodes, "%d", j);
    }
  }
  for (int i = 0; i < b->nparts; i++) {
    export_part_accessors_t *a = &pa[i];
    if (i)
      export_text_add(&meshes, ",");
    export_text_add(&meshes,
        "{\"name\":\"part-%d\",\"primitives\":[{\"attributes\":{\"POSITION\":%d,\"NORMAL\":%d,"
        "\"TEXCOORD_0\":%d,\"COLOR_0\":%d,\"JOINTS_0\":%d,\"WEIGHTS_0\":%d},\"indices\":%d,"
        "\"material\":0,\"mode\":4}]}",
        i, a->pos, a->normal, a->uv, a->color, a->joints, a->weights, a->indices);
    export_text_add(&nodes, ",{\"name\":\"part-%d\",\"mesh\":%d,\"skin\":0}", i, i);
    if (scene_nodes.size)
      export_text_add(&scene_nodes, ",");
    export_text_add(&scene_nodes, "%d", b->njoints + i);
  }
  if (b->nparts) {
    part_t *p = &b->part[0];
    export_text_add(&materials,
        "{\"pbrMetallicRoughness\":{\"baseColorFactor\":[%.8g,%.8g,%.8g,1],"
        "\"metallicFactor\":%.8g,\"roughnessFactor\":%.8g,\"baseColorTexture\":{\"index\":0}},"
        "\"doubleSided\":%s}",
        p->color[0], p->color[1], p->color[2], p->metallic, p->roughness, p->two_sided ? "true" : "false");
  }
  for (int c = 0; c < b->nclips; c++) {
    int n = 0;
    if (c)
      export_text_add(&animations, ",");
    export_text_add(&animations, "{\"name\":");
    export_json_string(&animations, b->clip[c].name);
    export_text_add(&animations, ",\"samplers\":[");
    for (int i = 0; i < b->ntracks; i++) {
      if (b->track[i].clip != c) continue;
      track_t *t = &b->track[i];
      if (n) export_text_add(&samplers, ",");
      export_text_add(&samplers, "{\"input\":%d,\"output\":%d,\"interpolation\":\"LINEAR\"}",
          time_accessors[c], track_output[i]);
      if (n) export_text_add(&channels, ",");
      export_text_add(&channels,
          "{\"sampler\":%d,\"target\":{\"node\":%d,\"path\":\"%s\"}}",
          n, t->joint, t->path == SCENER_MODEL_TURN ? "rotation" : "translation");
      n++;
    }
    export_text_add(&animations, "%s],\"channels\":[%s]}",
        samplers.data ? samplers.data : "", channels.data ? channels.data : "");
    free(samplers.data);
    free(channels.data);
    samplers = (export_text_t) {
      0
    };
    channels = (export_text_t) {
      0
    };
  }
  export_text_add(&js,
      "{\"asset\":{\"version\":\"2.0\",\"generator\":\"Scener character exporter\"},"
      "\"scene\":0,\"scenes\":[{\"nodes\":[%s]}],\"nodes\":[%s],\"meshes\":[%s],"
      "\"materials\":[%s],\"skins\":[{\"inverseBindMatrices\":%d,\"skeleton\":0,\"joints\":[%s]}],"
      "\"textures\":[{\"sampler\":0,\"source\":0}],\"samplers\":[{\"magFilter\":%d,"
      "\"minFilter\":%d,\"wrapS\":%d,\"wrapT\":%d}],\"images\":[{\"bufferView\":%d,"
      "\"mimeType\":\"image/png\"}],\"animations\":[%s],\"accessors\":[",
      scene_nodes.data, nodes.data, meshes.data, materials.data, ibm, joint_list.data,
      b->smooth ? 9729 : 9728, b->smooth ? 9987 : 9728, b->repeat ? 10497 : 33071,
      b->repeat ? 10497 : 33071, image_view, animations.data);
  for (int i = 0; i < naccessors; i++) {
    export_accessor_t *a = &accessors[i];
    if (i)
      export_text_add(&js, ",");
    export_text_add(&js, "{\"bufferView\":%d,\"componentType\":%d,\"count\":%d,\"type\":\"%s\"", a->view, a->type, a->count, a->shape);
    if (a->normalized) export_text_add(&js, ",\"normalized\":true");
    if (a->bounds) {
      export_text_add(&js, ",\"min\":[");
      for (int k = 0; k < a->components; k++)
	export_text_add(&js, "%s%.9g", k ? "," : "", a->low[k]);
      export_text_add(&js, "],\"max\":[");
      for (int k = 0; k < a->components; k++)
        export_text_add(&js, "%s%.9g", k ? "," : "", a->high[k]);
      export_text_add(&js, "]");
    }
    export_text_add(&js, "}");
  }
  export_text_add(&js, "],\"bufferViews\":[");
  for (int i = 0; i < nviews; i++) {
    if (i)
      export_text_add(&js, ",");
    const char *target = views[i].target == 34962 ? ",\"target\":34962" : views[i].target == 34963 ? ",\"target\":34963" : "";
    export_text_add(&js, "{\"buffer\":0,\"byteOffset\":%zu,\"byteLength\":%zu%s}",
        views[i].offset, views[i].length, target);
  }
  export_text_add(&js, "],\"buffers\":[{\"byteLength\":%zu}]}", bin.size);
  if (js.failed || nodes.failed || meshes.failed || materials.failed || animations.failed || scene_nodes.failed || joint_list.failed || !js.data || bin.size > UINT32_MAX || js.size > UINT32_MAX) {
    ok = false;
    free(js.data);
    free(nodes.data);
    free(meshes.data);
    free(materials.data);
    free(animations.data);
    free(scene_nodes.data);
    free(joint_list.data);
    goto done;
  } else {
    size_t jp = (4 - js.size % 4) % 4;
    size_t bp = (4 - bin.size % 4) % 4;
    size_t total = 12 + 8 + js.size + jp + 8 + bin.size + bp;
    char temporary[EXPORT_PATH];
    int path_size = snprintf(temporary, sizeof temporary, "%s.tmp.XXXXXX", path);
    if (path_size <= 0 || path_size >= (int)sizeof temporary)
      errno = ENAMETOOLONG;
    int fd = path_size > 0 && path_size < (int)sizeof temporary ? mkstemp(temporary) : -1;
    FILE *f = fd >= 0 ? fdopen(fd, "wb") : NULL;
    if (!f) {
      if (fd >= 0) {
        close(fd);
        remove(temporary);
      }
      fprintf(stderr, "%s: %s\n", path, strerror(errno));
      ok = false;
    } else {
      uint8_t header[20], chunk[8];
      uint8_t spaces[4] = {' ', ' ', ' ', ' '}, zeros[4] = {0};
      glb_u32(header, 0x46546c67);
      glb_u32(header + 4, 2);
      glb_u32(header + 8, (uint32_t)total);
      glb_u32(header + 12, (uint32_t)(js.size + jp));
      glb_u32(header + 16, 0x4e4f534a);
      ok = fwrite(header, 1, sizeof header, f) == sizeof header;
      ok = ok && fwrite(js.data, 1, js.size, f) == js.size;
      ok = ok && fwrite(spaces, 1, jp, f) == jp;
      glb_u32(chunk, (uint32_t)(bin.size + bp));
      glb_u32(chunk + 4, 0x004e4942);
      ok = ok && fwrite(chunk, 1, sizeof chunk, f) == sizeof chunk;
      ok = ok && fwrite(bin.data, 1, bin.size, f) == bin.size;
      ok = ok && fwrite(zeros, 1, bp, f) == bp;
      if (fclose(f) != 0) ok = false;
      if (ok && rename(temporary, path) != 0) {
        fprintf(stderr, "%s: %s\n", path, strerror(errno));
        ok = false;
      }
      if (!ok) remove(temporary);
    }
  }
  free(js.data);
  free(nodes.data);
  free(meshes.data);
  free(materials.data);
  free(animations.data);
  free(scene_nodes.data);
  free(joint_list.data);
done:free(pa);
  free(time_accessors);
  free(track_output);
  free(bin.data);
  free(png.data);
  free(views);
  free(accessors);
  return ok;
}

static bool	directory(const char *path){
  struct stat	  s;
  return !stat(path, &s) ? S_ISDIR(s.st_mode) : errno == ENOENT && !mkdir(path, 0777);
}
static bool
load_joint_names(character_export_t * b)
{
  store_t	  store;
  char		  error[CHARACTER_ERROR] = {0};
  if (!store_read(&store, b->body, error)) {
    fprintf(stderr, "%s\n", error);
    return false;
  }
  int		  n = 0;
  const char	 *names = store_get(&store, "rig.names", "u1", &n);
  if (!names || n < 1 || n > EXPORT_JOINTS * RIG_NAME) {
    store_free(&store);
    return false;
  }
  int		  j = 0, k = 0;
  for (int i = 0; i <= n; i++) {
    if (i == n || names[i] == '\n') {
      if (j >= b->njoints || k >= RIG_NAME) {
	store_free(&store);
	return false;
      } b->joint[j].name[k] = 0;
      j++;
      k = 0;
    } else {
      if (j >= b->njoints || k >= RIG_NAME - 1) {
	store_free(&store);
	return false;
      } b->joint[j].name[k++] = names[i];
    }
  }
  store_free(&store);
  return j == b->njoints;
}
static bool
safe_name(const char *s)
{
  if (!*s)
    return false;
  for (; *s; s++)
    if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') || *s == '-' || *s == '_'))
      return false;
  return true;
}
int
main(int argc, char **argv)
{
  const char	 *characters = NULL, *body = NULL, *out = NULL;
  int		  i = 1;
  while (i < argc && argv[i][0] == '-') {
    if (i + 1 >= argc)
      break;
    if (!strcmp(argv[i], "--characters"))
      characters = argv[i + 1];
    else if (!strcmp(argv[i], "--body"))
      body = argv[i + 1];
    else if (!strcmp(argv[i], "--out"))
      out = argv[i + 1];
    else
      break;
    i += 2;
  }
  if (!characters || !body || !out || i == argc) {
    fprintf(stderr, "usage: %s --characters DIR --body BASE --out DIR NAME [NAME ...]\n", argv[0]);
    return 1;
  }
  for (int k = i; k < argc; k++) if (!safe_name(argv[k])) {
    fprintf(stderr, "%s: invalid character name\n", argv[k]); return 1;
  }
  if (!directory(out)) { fprintf(stderr, "cannot create output directory: %s\n", out); return 2; }
  const		  scener_model_plugin_t *plugin = scener_get_model_plugin();
  if (!plugin || plugin->abi != SCENER_MODEL_ABI) {
    fprintf(stderr, "character model plugin ABI mismatch\n");
    return 1;
  }
  int		  failed = 0;
  for (; i < argc; i++) {
    const char	   *name = argv[i];
    if (!safe_name(name)) {
      fprintf(stderr, "%s: invalid character name\n", name);
      failed = 1;
      continue;
    } character_export_t b = {.folder = "",.characters = characters,.body = body,.character = name};
    scener_model_builder_t api = {&b, "", build_attribute, build_joint, build_image, build_part, build_clip, build_track, build_warn};
    const char	   *why = plugin->build(&api);
    char	    path[EXPORT_PATH];
    int		    n = snprintf(path, sizeof path, "%s/%s.glb", out, name);
    bool	    good = !why && n > 0 && n < (int)sizeof path && load_joint_names(&b) && write_glb(path, &b);
    if (!good)
      fprintf(stderr, "%s: %s\n", name, why ? why : "could not export character GLB");
    else
      printf("%s: %s (%d joints, %d parts, %d clips)\n", name, path, b.njoints, b.nparts, b.nclips);
    build_free(&b);
    failed |= !good;
  }
  return failed ? 2 : 0;
}
