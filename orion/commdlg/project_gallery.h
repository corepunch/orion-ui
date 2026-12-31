#ifndef ORION_PROJECT_GALLERY_H
#define ORION_PROJECT_GALLERY_H
#include <orion/user/user.h>

// Standard document picker: the framework owns layout, card selection, the
// New tile and action routing. The application supplies its document source,
// metadata, preview rendering and create/open/delete/browse operations.
enum {
  PG_GRID = 31000, PG_EMPTY, PG_BROWSE, PG_DELETE, PG_CANCEL, PG_OPEN,
  PG_PREVIEW, PG_TITLE, PG_DETAIL,
};
typedef enum { PG_PREVIEW_DOCUMENT, PG_PREVIEW_WIDE } project_preview_kind_t;
typedef struct {
  const char *title, *new_title, *new_detail, *empty_text;
  const char *preview_class;   // NULL = standard ImageView
  project_preview_kind_t preview_kind; // standard document or wide preview geometry
  void *context;               // consumed by gallery, released by dispose
  int (*reload)(void *context, int *selection, const char **status);
  // Fill metadata and the framework-hosted preview control. Return openability.
  bool (*describe)(void *context, int index, window_t *preview,
                   char *name, size_t name_cap, char *detail, size_t detail_cap);
  bool (*can_remove)(void *context, int index); // optional per-row restriction
  bool (*activate)(void *context, window_t *gallery, int index); // -1 = New
  bool (*browse)(void *context, window_t *gallery);               // optional
  bool (*remove)(void *context, window_t *gallery, int index);    // optional
  void (*dispose)(void *context);
  bool heading;               // retain heading on fullscreen or existing app style
} project_gallery_config_t;

bool project_gallery_dialog(window_t *owner, const project_gallery_config_t *config);
window_t *project_gallery_startup(window_t *owner, const project_gallery_config_t *config);
#endif
