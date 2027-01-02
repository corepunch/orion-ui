#ifndef SCENER_H
#define SCENER_H

#include <orion/ui.h>
#include <orion/gem.h>
#include "simplegl.h"

#include "build/generated/apps/scener/scener.h"

enum {
  SCENER_TAB_CREATE,
  SCENER_TAB_MODIFY,
  SCENER_TAB_HIERARCHY,
  SCENER_TAB_MOTION,
  SCENER_TAB_DISPLAY,
  SCENER_TAB_RENDER,
  SCENER_TAB_UTILITIES,
};

/* Private viewport requests. */
enum { kViewportTogglePlayback = evUser + 800 };

typedef struct scene_doc_s {
  Scene           scene;
  char            filename[512];
  bool            modified;
  window_t       *win;
  window_t       *viewport_win;
  bool            playing;
  struct scene_doc_s *next;
} scene_doc_t;

typedef struct {
  scene_doc_t    *active_doc;
  scene_doc_t    *docs;
  window_t       *chrome_win;
  window_t       *menubar_win;
  window_t       *main_toolbar_win;
  window_t       *command_panel_win;
  hinstance_t     hinstance;
  accel_table_t  *accel;
  accel_table_t  *navigation_accel;
  bool            viewport_navigating;
  bool            snap_grid, snap_angle;
  int             debug_flags;
} app_state_t;

extern app_state_t *g_app;

void scener_sync_command_state(void);
void scener_sync_tool_ui(void);
void scener_sync_viewport_camera(scene_doc_t *doc);
void scener_frame_selection(scene_doc_t *doc);
enum { NAV_NONE, NAV_ORBIT, NAV_PAN, NAV_ZOOM, NAV_FLY };
int scener_navigation_binding(int gesture);
int scener_navigation_gesture(uint32_t msg, uint32_t mods);
void scener_binding_list(window_t *list, winproc_t proc, const char *title, int width);
/* Capture Orion’s flag alongside the generated shortcuts. Darwin's sys/param.h
   later redefines FSHIFT for fixed-point arithmetic in the unity build. */
enum { SCENER_ACCEL_SHIFT = FSHIFT };
enum { FLY_FORWARD, FLY_BACK, FLY_LEFT, FLY_RIGHT, FLY_UP, FLY_DOWN, FLY_FAST, FLY_COUNT };
uint16_t scener_fly_key(int action);
void scener_navigation_bindings_init(void);
bool scener_install_shortcuts(void);
bool scener_shortcut_event(window_t *, uint32_t, uint32_t, void *);
void scener_apply_shortcuts(void);
void scener_show_navigation(void);
result_t scener_navigation_proc(window_t *, uint32_t, uint32_t, void *);
void scener_scale_view(Scene *scene, float factor);
void scener_zoom_view(scene_doc_t *doc, bool zoom_in);
result_t scener_assets_proc(window_t *, uint32_t, uint32_t, void *);
void scener_asset_browser(window_t *parent);
void scener_select_by_name(scene_doc_t *doc);
uint16_t scener_active_tool(void);
void handle_menu_command(uint16_t id);
bool scener_create_primitive(scene_doc_t *doc, uint16_t id, vec3 ground_pos);
bool scener_add_character(window_t *parent, const char *source, const char *name);
accel_table_t *scener_active_accelerators(void);

result_t scener_toolbar_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
result_t scener_menubar_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);

window_t *create_command_panel_window(void);
void scener_select_panel_tab(int tab);
void scener_inspect_selection(void);
void scener_sync_panel_checks(void);
void scener_visit_creation_properties(uint16_t command,
    void (*visit)(void *, const char *, const char *), void *context);
void property_browser_init(window_t *panel);
void property_browser_refresh(void);
void scener_rig_panel_refresh(void);
void scener_panels_create(window_t *tabs);
void scener_panels_changed(bool time_only);
bool scener_panels_command(uint32_t wparam, void *control); /* a command of a plugin page's control */
bool scener_panels_select(const char *id);
window_t *create_viewport_window(window_t *parent, scene_doc_t *doc);

scene_doc_t *create_document(const char *path);
scene_doc_t *create_document_ex(const char *path, bool show_windows);
void close_document(scene_doc_t *doc);
bool scener_open_file_path(const char *path);
void doc_update_title(scene_doc_t *doc);

#endif
