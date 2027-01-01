#ifndef __SCENER_MODEL_H__
#define __SCENER_MODEL_H__

#include "simplegl.h"

/* A base colour image of a model file; texture is its GL copy, made when it is first drawn. */
struct model_image_s {
	unsigned char *pixels;
	int width, height, serial; /* serial: a stable order for sorting draws */
	int minFilter, magFilter, wrapS, wrapT; /* GL enums, which glTF uses too */
	unsigned texture;
};

/* One primitive in the file's rest pose, in metres. */
typedef struct {
	Mesh mesh;
	vec3 color; /* linear */
	float shininess, specular, metallic;
	int image; /* in model_file_t.images, -1 for none */
	int shaded, unlit, openEdges; /* shaded: Vertex.g holds a grey vertex colour */
} model_part_t;

/* A loaded file, kept for the life of the scene. A file that failed keeps its error, so it is read once. */
typedef struct model_file_s {
	char path[1024], error[192], warning[192];
	model_part_t *parts; int nparts, cparts;
	model_image_t *images; int nimages;
} model_file_t;

const model_file_t *model_file(Scene *s, const char *path);
Mesh model_part_mesh(const model_part_t *part); /* a copy to hand to scene_add_obj */
unsigned model_image_texture(model_image_t *image); /* uploads on first use, so front end only */
void model_files_free(Scene *s);
void model_files_free_textures(Scene *s);

#endif
