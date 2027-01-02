#ifndef SCENER_MODEL_H
#define SCENER_MODEL_H
#include <stdbool.h>
#include <stdint.h>

struct scener_schema; /* schema.h */

/** # Model plugins
 * A plugin that builds a skinned, textured and animated model for `<model plugin="ID" .../>`. It is a shared library
 * exporting `scener_get_model_plugin` and depends on nothing in Scener but this SDK. */

/* Local metres, Y up, front +Z; seconds; counterclockwise triangles. Scener copies everything it is given. The add
   functions return the new index, or -1 once the model is invalid; the first mistake becomes the scene's error, so a
   plugin may ignore them and return. */

#define SCENER_MODEL_ABI 2
#ifdef _WIN32
#define SCENER_MODEL_API __declspec(dllexport)
#else
#define SCENER_MODEL_API __attribute__((visibility("default")))
#endif

/** A joint. Add parents before their children, and joints before parts. */
typedef struct {
	int parent;                /* an earlier joint, or -1 */
	float move[3], turn[4], scale[3]; /* the rest pose, from the parent; turn is a quaternion x y z w */
	const float *inverse_bind; /* column-major 4x4 from model space to the joint when bound; NULL: bound in the rest pose */
} scener_model_joint_t;

/** A texture. */
typedef struct {
	const uint8_t *pixels;     /* RGBA, sRGB colour, top row first */
	int width, height;
	bool smooth, repeat;       /* false keeps hard pixels; false clamps at the edges */
} scener_model_image_t;

/** A vertex. */
typedef struct {
	float position[3], normal[3], uv[2]; /* uv 0 0 is the image's first pixel */
	float shade;               /* multiplies the colour; 1 leaves it alone */
	uint16_t joint[4];
	float weight[4];           /* need not add up to 1 */
} scener_model_vertex_t;

/** A mesh with one material. */
typedef struct {
	const scener_model_vertex_t *vertices;
	const uint32_t *triangles; /* three vertices each */
	int nvertices, ntriangles;
	int image;                 /* from image(), or -1 */
	float color[3];            /* linear, multiplies the image */
	float roughness, metallic;
	bool unlit, two_sided;     /* two_sided gives an open mesh backs, so that it casts a shadow */
} scener_model_part_t;

typedef enum { SCENER_MODEL_MOVE, SCENER_MODEL_TURN, SCENER_MODEL_SCALE } scener_model_path_t;

/** The movement of one joint in a clip. */
typedef struct {
	int clip, joint;
	scener_model_path_t path;
	int keys;
	const float *times;        /* rising, from 0 */
	const float *values;       /* 3 per key, or 4 for TURN; linear between keys */
} scener_model_track_t;

/** What `build` is given. Pass `context` to every function. */
typedef struct {
	void *context;
	const char *folder;        /* of the file that holds the element, for relative paths; "" is the working folder */
	/* An XML attribute, valid until build returns. A model is built once for all elements whose attributes read here agree. */
	const char *(*attribute)(void *context, const char *key, const char *fallback);
	int (*joint)(void *context, const scener_model_joint_t *joint);
	int (*image)(void *context, const scener_model_image_t *image);
	int (*part)(void *context, const scener_model_part_t *part); /* after the joints it uses */
	int (*clip)(void *context, const char *name);
	int (*track)(void *context, const scener_model_track_t *track);
	void (*warn)(void *context, const char *message);
} scener_model_builder_t;

/** The plugin, as its entry point returns it. */
typedef struct {
	uint32_t abi;              /* SCENER_MODEL_ABI */
	const char *id;
	const char *(*build)(const scener_model_builder_t *builder); /* NULL on success, otherwise an error message */
	const struct scener_schema *schema; /* of the XML file that `src` names; gives the model a Parameters page. NULL: none */
} scener_model_plugin_t;

/** Reads the XML file named by the element's `src`, or the unsaved draft of the Parameters page, into `out`. NULL on success,
 * otherwise an error message to return from `build`. In the SDK's library. */
const char *scener_model_read(const scener_model_builder_t *builder, const struct scener_schema *schema, void *out);

typedef const scener_model_plugin_t *(*scener_get_model_plugin_fn)(void);
#endif
