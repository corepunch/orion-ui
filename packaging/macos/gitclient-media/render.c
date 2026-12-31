// Alternate entry point for the Git Client unity build. Only a CGL context and
// Orion surfaces are created. No platform window, event loop or screen capture.
#include "tests/test_graphics.h"
#include <orion/kernel/renderer.h>
#include <orion/user/image.h>
#if !defined(__APPLE__) || TARGET_OS_IOS || !defined(GITCLIENT_OFFSCREEN)
#error This renderer requires windowless macOS CGL
#endif

enum { MEDIA_WIDTH = 1440, MEDIA_HEIGHT = 900 };

static bool render_scene(const char *dir, const char *name, uint8_t *pixels) {
  window_t *chrome = g_gc->chrome_win, *main = g_gc->main_win;
  if (!chrome || !main || !window_is_maximized(main)) return false;
  window_t *ribbon = app_chrome_ribbon(chrome);
  if (!ribbon || send_message(ribbon, rbGetActiveTab, 0, NULL) != g_gc->tab) return false;
  // The maximized page fills the rectangle below the ribbon. Read both
  // surfaces into one image without using the OS screen compositor.
  window_t *layers[] = {chrome, main};
  for (int i = 0; i < ARRAY_LEN(layers); i++) {
    window_t *layer = layers[i];
    window_layout_sync(layer);
    send_message(layer, evNCPaint, 0, NULL);
    send_message(layer, evPaint, 0, NULL);
    window_surface_t *s = window_surface(layer);
    int top = layer->frame.y;
    if (!s || layer->frame.x || top < 0 || top >= MEDIA_HEIGHT || s->w != MEDIA_WIDTH ||
        s->h != MEDIA_HEIGHT - top || !R_ReadTextureSRGBA8(s->tex, s->w, s->h, pixels + 4 * MEDIA_WIDTH * top)) {
      fprintf(stderr, "Invalid surface for %s at (%d,%d), size %dx%d\n", name,
              layer->frame.x, top, s ? s->w : 0, s ? s->h : 0);
      return false;
    }
  }
  char path[4096];
  int n = snprintf(path, sizeof(path), "%s/%s.jpg", dir, name);
  return n > 0 && (size_t)n < sizeof(path) && save_image_jpg(path, pixels, MEDIA_WIDTH, MEDIA_HEIGHT, 96);
}

static bool render_workspace(const char *dir, uint8_t *pixels) {
  if (!g_gc->ephemeral || !g_gc->repo ||
      g_gc->checkout_count < 2 || g_gc->tab != GC_TAB_OVERVIEW) return false;
  send_message(g_gc->checkouts_win, RVM_SETSELECTION, 0, NULL);
  tableview_handle_master_selection(g_gc->main_win, g_gc->checkouts_win);
  if (!render_scene(dir, "01-overview", pixels)) return false;

  gc_set_view_mode(GC_TAB_CHANGES);
  send_message(g_gc->files_win, RVM_SETSELECTION, 0, NULL);
  send_message(g_gc->main_win, evCommand, MAKEDWORD(0, RVN_SELCHANGE), g_gc->files_win);
  if (g_gc->tab != GC_TAB_CHANGES || !g_gc->last_diff_path[0] || !render_scene(dir, "02-changes", pixels)) return false;

  gc_set_view_mode(GC_TAB_HISTORY);
  send_message(g_gc->log_win, RVM_SETSELECTION, 0, NULL);
  send_message(g_gc->main_win, evCommand, MAKEDWORD(0, RVN_SELCHANGE), g_gc->log_win);
  return g_gc->tab == GC_TAB_HISTORY && g_gc->selected_commit == 0 && render_scene(dir, "03-history", pixels);
}

int main(int argc, char **argv) {
  if (argc != 4 || !gc_workspace_file_is(argv[2])) return 2;
  if (!test_graphics_init(MEDIA_WIDTH, MEDIA_HEIGHT)) return 1;
  char icons[4096];
  snprintf(icons, sizeof(icons), "%s/../share/orion/icons", ui_get_exe_dir());
  svg_set_icons_dir(icons);
  set_appearance(APPEARANCE_DARK);
  g_ui_runtime.running = true;
  char *args[] = {argv[0], "--ephemeral", "--lang", argv[1], argv[2], NULL};
  uint8_t *pixels = malloc(4 * MEDIA_WIDTH * MEDIA_HEIGHT);
  bool ok = pixels && gem_init(5, args, 0) && render_workspace(argv[3], pixels);
  if (!ok) fprintf(stderr, "Offscreen render failed for %s\n", argv[1]);
  free(pixels);
  gem_shutdown();
  g_ui_runtime.running = false;
  test_graphics_shutdown();
  return ok ? 0 : 1;
}
