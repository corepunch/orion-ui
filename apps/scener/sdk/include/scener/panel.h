#ifndef SCENER_PANEL_H
#define SCENER_PANEL_H
#include <orion/ui.h>

struct scener_schema; /* schema.h */

/** # Panel plugins
 * A plugin that adds a page to Scener's command panel. It is a shared library exporting `scener_get_panel`, built with
 * Orion for its controls. Everything about the scene goes through `scener_panel_host_t`. All calls are on the UI thread.
 * A model plugin with a schema needs none: the Parameters page serves it. */
#define SCENER_PANEL_ABI 4
/* Orion has no stable binary interface, so a page must be built with the headers Scener was built with. */
#define SCENER_PANEL_UI ((uint32_t)sizeof(window_t) << 16 | (uint32_t)tcSetPageGlyph)
#ifdef _WIN32
#define SCENER_PANEL_API __declspec(dllexport)
#else
#define SCENER_PANEL_API __attribute__((visibility("default")))
#endif

/** What a page may ask of Scener. Models are the scene's <model> elements, 0 to model_count - 1 in document order. An index holds until the next
   SCENER_PANEL_SCENE. Strings hold until the next call that changes the scene. */
typedef struct {
	void *context;
	int (*model_count)(void *context);
	int (*selected_model)(void *context); /* -1 when something else or nothing is selected */
	bool (*select_model)(void *context, int model);
	const char *(*attribute)(void *context, int model, const char *key); /* NULL when it is not there */
	bool (*set_attribute)(void *context, int model, const char *key, const char *value); /* NULL removes it; marks the document modified */
	bool (*reload_model)(void *context, int model); /* reads its file, or runs its plugin, again; false when that fails */
	int (*clip_count)(void *context, int model);
	const char *(*clip_name)(void *context, int model, int clip);
	float (*clip_length)(void *context, int model, int clip);
	float (*time)(void *context);
	void (*set_time)(void *context, float seconds);
	void (*log)(void *context, const char *message);
	const char *(*model_folder)(void *context, int model); /* directory containing the scene, resolved by Scener */
	bool (*preview_attributes)(void *context, int model, const char *const *keys, const char *const *values, int count); /* transient plugin inputs; zero clears */
	const void *(*document_token)(void *context); /* stable identity while a document is open */
	const struct scener_schema *(*model_schema)(void *context, int model); /* of its plugin; NULL when that has none */
} scener_panel_host_t;

/** What changed. */
typedef enum {
	SCENER_PANEL_SCENE, /* another document, another selection or an edit: read everything again */
	SCENER_PANEL_TIME   /* only the time moved; many times a second while playing */
} scener_panel_event_t;

/** The page, as its entry point returns it. */
typedef struct {
	uint32_t abi, ui;          /* SCENER_PANEL_ABI, SCENER_PANEL_UI */
	const char *id, *title;
	const char *icon;          /* an Orion icon name, or NULL */
	/* Makes the page as a child of tabs and returns it, or NULL. The host outlives the page. Button, slider and combo
	   box commands of the page's controls arrive at the page as evCommand, with the control in lparam. Free its data at evDestroy. */
	window_t *(*create)(window_t *tabs, const scener_panel_host_t *host);
	void (*changed)(window_t *page, scener_panel_event_t event); /* may be NULL */
} scener_panel_t;

typedef const scener_panel_t *(*scener_get_panel_fn)(void);
#endif
