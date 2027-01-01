#ifndef __SCENER_MODEL_H__
#define __SCENER_MODEL_H__

#include "simplegl.h"

#define WALKER_PROXY_JOINTS 24

/* A base colour image of a model file; texture is its GL copy, made when it is first drawn. */
struct model_image_s {
	unsigned char *pixels;
	int width, height, serial; /* serial: a stable order for sorting draws */
	int minFilter, magFilter, wrapS, wrapT; /* GL enums, which glTF uses too */
	unsigned texture;
};

/* A vertex before posing: in its skin's bind space, or in the space of its part's node. */
typedef struct { vec3 pos, nrm; unsigned short joint[4]; float weight[4]; } model_vertex_t;

/* One primitive. mesh holds the rest pose in metres; posed are the meshes clips move, lent to objects and kept for
   the life of the file, so their triangles, edges and GPU ranges are made once. */
typedef struct {
	Mesh mesh;
	model_vertex_t *source; /* one per vertex of mesh */
	int skin, node; /* skin -1: the part moves with node */
	Mesh **posed; int nposed, cposed;
	vec3 color; /* linear */
	float shininess, specular, metallic;
	int image; /* in model_file_t.images, -1 for none */
	int shaded, unlit, openEdges; /* shaded: Vertex.g holds a grey vertex colour */
} model_part_t;

typedef struct { int parent, fixed; vec3 pos, scale; quat rot; mat4 matrix; } model_node_t; /* fixed: placed by matrix */
typedef struct { int *nodes; mat4 *bind; int count; mat4 *place, *turn; } model_skin_t; /* place, turn: of the last model_pose, for points and normals */

typedef enum { MODEL_MOVE, MODEL_TURN, MODEL_SCALE } model_path_t;
typedef enum { MODEL_LINEAR, MODEL_STEP, MODEL_CUBIC } model_ease_t;
typedef struct { int node, keys; model_path_t path; model_ease_t ease; const float *times, *values; } model_channel_t;
typedef struct { char name[64]; float duration; model_channel_t *channels; int nchannels; } model_clip_t;
typedef struct { float *values; int keys; } model_track_t;
typedef struct { char *key, *value; } model_read_t; /* value NULL: it was not there */

/* Where a model comes from: a file at path, or plugin with the attributes of the element node. */
typedef struct { const char *path, *plugin, *folder; void *node, *attribute_context; const char *(*attribute)(void *context, void *node, const char *key); } model_source_t;

/* A model, whatever it was read from, kept for the life of the scene. A file that failed keeps its error, so it is
   read once. */
typedef struct model_file_s {
	char path[1024], plugin[64], error[192], warning[192]; /* path is the element's folder for a plugin */
	model_read_t *reads; int nreads, creads; /* the attributes the plugin asked for */
	int stale; /* to be read again: no longer found, and freed once no object borrows from it */
	model_part_t *parts; int nparts, cparts;
	model_image_t *images; int nimages;
	model_node_t *nodes; int nnodes, *order; /* order: parents first */
	mat4 *world; /* node matrices of the last model_pose */
	int walkerProxyJoint[WALKER_PROXY_JOINTS], walkerProxySupported;
	model_skin_t *skins; int nskins;
	model_clip_t *clips; int nclips;
	model_track_t *tracks; int ntracks, ctracks; /* the numbers channels point into, shared between them */
} model_file_t;

/* One <model clip>, as the scene plays it. */
typedef struct model_play_s { model_file_t *file; int clip, loop; float speed, offset; } model_play_t;

model_file_t *model_file(Scene *s, const model_source_t *from);
void model_files_free_stale(Scene *s);
int model_clip(const model_file_t *f, const char *name); /* -1 when there is none */
float model_play_time(const model_play_t *play, float sceneTime);
void model_pose(model_file_t *f, int clip, float seconds); /* places the nodes; clip -1 is the rest pose */
void model_deform(const model_file_t *f, const model_part_t *part, Mesh *m); /* moves m, a copy of part->mesh, to the last pose */
Mesh *model_part_lend(model_part_t *part); /* a posed mesh no object is using; give it back with scene_obj_release */
Mesh model_part_mesh(const model_part_t *part); /* a copy to hand to scene_add_obj */
unsigned model_image_texture(model_image_t *image); /* uploads on first use, so front end only */
void model_files_free(Scene *s);
void model_files_free_textures(Scene *s);

#endif
