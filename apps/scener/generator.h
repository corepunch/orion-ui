#ifndef SCENER_GENERATOR_H
#define SCENER_GENERATOR_H
#include <stdint.h>

#define SCENER_GENERATOR_ABI 1
#ifdef _WIN32
#define SCENER_GENERATOR_API __declspec(dllexport)
#else
#define SCENER_GENERATOR_API __attribute__((visibility("default")))
#endif

/* All callbacks and attribute strings are borrowed for one build. Positions
   are local metres, Y up. Face indices refer to vertices in emission order. */
typedef struct {
	void *context;
	const char *(*attribute)(void *,const char *key,const char *fallback);
	int (*vertex)(void *,float x,float y,float z,float nx,float ny,float nz,float u,float v);
	void (*triangle)(void *,int a,int b,int c);
} scener_builder_t;

typedef struct {
	uint32_t abi;
	const char *id;
	const char *(*build)(const scener_builder_t *); /* NULL on success, static diagnostic otherwise */
} scener_generator_t;

typedef const scener_generator_t *(*scener_get_generator_fn)(void);
#endif
