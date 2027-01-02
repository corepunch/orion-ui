#ifndef SCENER_GENERATOR_H
#define SCENER_GENERATOR_H
#include <scener/plugin.h>

#define SCENER_GENERATOR_ABI 1

/** # Generator plugins
 * A plugin that supplies the mesh of a `<generator plugin="ID" .../>` element. Its library lists it as
 * `SCENER_GENERATOR`. */

/** What `build` is given. All callbacks and attribute strings are borrowed for one build. Positions
 * are local metres, Y up. Face indices refer to vertices in emission order. */
typedef struct {
	void *context;
	const char *(*attribute)(void *,const char *key,const char *fallback);
	int (*vertex)(void *,float x,float y,float z,float nx,float ny,float nz,float u,float v);
	void (*triangle)(void *,int a,int b,int c);
} scener_builder_t;

/** The generator, as its library lists it. */
typedef struct {
	uint32_t abi;
	const char *id;
	const char *(*build)(const scener_builder_t *); /* NULL on success, static diagnostic otherwise */
} scener_generator_t;

#endif
