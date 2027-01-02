#ifndef SCENER_PLUGIN_H
#define SCENER_PLUGIN_H
#include <stdint.h>

/** # Plugin libraries
 * Every plugin library exports one function, `scener_get_library`, which lists the plugins inside: one or several, of any kind. It is
 * Scener's LibClassDesc. A tool can so keep its model and its page together:
 *
 * ```c
 * static const scener_model_plugin_t model = {SCENER_MODEL_ABI, "plant", build, &plant};
 * static scener_panel_t panel = {SCENER_PANEL_ABI, "plant", "Plant", NULL, SCENER_PANEL_UI, create, changed};
 *
 * SCENER_LIBRARY({SCENER_MODEL, &model}, {SCENER_PANEL, &panel})
 * ```
 */

#define SCENER_LIBRARY_ABI 1
#ifdef _WIN32
#define SCENER_EXPORT __declspec(dllexport)
#else
#define SCENER_EXPORT __attribute__((visibility("default")))
#endif

/** What a plugin is, and with it the struct that describes it: `scener_exporter_t`, `scener_generator_t`, `scener_model_plugin_t` or
 * `scener_panel_t`. */
typedef enum { SCENER_EXPORTER, SCENER_GENERATOR, SCENER_MODEL, SCENER_PANEL, SCENER_KINDS } scener_kind_t;

/** How the struct of every kind starts. Each kind has a version of its own, so that a change to one leaves the others working. */
typedef struct {
	uint32_t abi;              /* SCENER_..._ABI of its kind */
	const char *id;            /* unique within its kind */
} scener_plugin_t;

/** One plugin of a library. */
typedef struct {
	scener_kind_t kind;
	const void *plugin;
} scener_class_t;

/** What `scener_get_library` returns. */
typedef struct {
	uint32_t abi;              /* SCENER_LIBRARY_ABI */
	uint32_t count;
	const scener_class_t *classes;
} scener_library_t;

/** Defines `scener_get_library`. The arguments are the library's `scener_class_t`s. Use it once, without a semicolon. */
#define SCENER_LIBRARY(...) \
	SCENER_EXPORT const scener_library_t *scener_get_library(void) { \
		static const scener_class_t classes[] = {__VA_ARGS__}; \
		static const scener_library_t library = {SCENER_LIBRARY_ABI, sizeof classes / sizeof *classes, classes}; \
		return &library; \
	}

/** The one function a library exports. */
SCENER_EXPORT const scener_library_t *scener_get_library(void);
#endif
