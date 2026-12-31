#define IMAGEEDITOR_BW 1
#define IMAGEEDITOR_BW_RETINA
#define SHAREDIR "../share/imageeditor"
#include "test_framework.h"
#include "test_env.h"
#include "test_graphics.h"
#include "apps/imageeditor/imageeditor.h"
#include "apps/imageeditor/commands/commands.h"
#include <sys/stat.h>
#include <utime.h>

app_state_t *g_app;
int g_bw_retina_scale = 1;
static char dir[512], project_path[600];

static void test_middle_frame(void) {
  TEST("PTF thumbnail is the genuine middle exposure and does not open or modify a project");
  canvas_doc_t *doc = create_document(NULL, 16, 8);
  ASSERT_NOT_NULL(doc);
  ASSERT_TRUE(cmd_pencil_layer(doc, IE_LAYER_COLOR));
  const uint32_t colors[] = {MAKE_COLOR(10,20,30,255), MAKE_COLOR(80,90,100,255), MAKE_COLOR(120,130,140,255)};
  for (int i = 0; i < 3; i++) {
    doc->ipal.entries[i + 1] = colors[i];
    if (i) cmd_frame_add(doc, true);
    memset(doc->pixels, i + 1, 16 * 8);
  }
  ASSERT_EQUAL(doc->anim->frame_count, 3);
  ASSERT_TRUE(image_io_save(project_path, doc));
  int w, h; pencil_preview_info_t info;
  canvas_doc_t *before = g_app->active_doc;
  uint8_t *rgba = flc_project_preview(project_path, 192, &w, &h, &info);
  ASSERT_NOT_NULL(rgba); ASSERT_EQUAL(w, 16); ASSERT_EQUAL(h, 8);
  ASSERT_EQUAL(info.frame_count, 3); ASSERT_EQUAL(info.frame_index, 1);
  ASSERT_EQUAL(info.width, 16); ASSERT_EQUAL(info.height, 8);
  for (int i = 0; i < w*h; i++) {
    ASSERT_EQUAL(rgba[i*4], 80); ASSERT_EQUAL(rgba[i*4+1], 90); ASSERT_EQUAL(rgba[i*4+2], 100); ASSERT_EQUAL(rgba[i*4+3], 255);
  }
  free(rgba);
  ASSERT(g_app->active_doc == before, "preview does not replace active document");
  ASSERT_EQUAL(doc->anim->active_frame, 2);
  rgba = flc_project_preview(project_path, 4, &w, &h, &info);
  ASSERT_NOT_NULL(rgba); ASSERT_EQUAL(w, 4); ASSERT_EQUAL(h, 2); free(rgba);
  close_document(doc);
  PASS();
}

static void test_preview_background(void) {
  TEST("thumbnail includes a saved background picture and remains bounded");
  canvas_doc_t *doc = create_document(NULL, 8, 8);
  ASSERT_NOT_NULL(doc);
  bg_image_t *img = bg_image_new(8, 8);
  ASSERT_NOT_NULL(img);
  for (int i = 0; i < 64; i++) { img->pixels[i*4] = 17; img->pixels[i*4+1] = 98; img->pixels[i*4+2] = 222; img->pixels[i*4+3] = 255; }
  ASSERT_TRUE(cmd_background_set_image(doc, img));
  bg_image_release(img);
  char path[600]; snprintf(path, sizeof(path), "%s/background.ptf", dir);
  ASSERT_TRUE(image_io_save(path, doc));
  int w, h; pencil_preview_info_t info;
  uint8_t *rgba = flc_project_preview(path, 4, &w, &h, &info);
  ASSERT_NOT_NULL(rgba); ASSERT_EQUAL(w,4); ASSERT_EQUAL(h,4);
  ASSERT_EQUAL(rgba[0],17); ASSERT_EQUAL(rgba[1],98); ASSERT_EQUAL(rgba[2],222); ASSERT_EQUAL(rgba[3],255);
  free(rgba); close_document(doc);
  // Earlier corruption remains a placeholder, not a document open.
  FILE *fp = fopen(path, "wb"); ASSERT_NOT_NULL(fp); fputs("bad", fp); fclose(fp);
  ASSERT_NULL(flc_project_preview(path, 192, &w, &h, &info)); ASSERT_EQUAL(w,0); ASSERT_EQUAL(h,0);
  PASS();
}

static uint32_t desired_command;
static int gallery_count;
static char first_name[256];
static bool browse_enabled, open_enabled, preview_selects_card;
static bool choose_second;
static const char *gallery_screenshot;
static bool screenshot_saved;
static void project_dialog_create(window_t *win, uint32_t msg, uint32_t wp, void *lp, void *ud) {
  (void)msg; (void)wp; (void)lp; (void)ud;
  if (!win->parent && !strcmp(win->title, "My Projects"))
    post_message(win, evCommand, MAKEDWORD(desired_command, btnClicked), NULL);
}
static void project_dialog_command(window_t *win, uint32_t msg, uint32_t wp, void *lp, void *ud) {
  (void)msg; (void)lp; (void)ud;
  if (win->parent || strcmp(win->title, "My Projects") || HIWORD(wp) != btnClicked) return;
  window_t *grid = get_window_item(win, ID_PROJECT_BROWSER_PROJECTS);
  gallery_count = 0;
  for (window_t *card = grid->children; card; card = card->next) {
    if (!gallery_count) snprintf(first_name, sizeof(first_name), "%s", card->title);
    gallery_count++;
  }
  if (gallery_screenshot) {
    uint8_t *rgba = NULL; int w = 0, h = 0;
    if (window_capture(win, &rgba, &w, &h)) {
      screenshot_saved = save_image_png(gallery_screenshot, rgba, w, h);
      free(rgba);
    }
  }
  browse_enabled = window_is_enabled(get_window_item(win, ID_PROJECT_BROWSER_BROWSE));
  open_enabled = window_is_enabled(get_window_item(win, ID_PROJECT_BROWSER_OPEN));
  if (choose_second && grid->children && grid->children->next) {
    window_t *card = grid->children->next;
    window_t *preview = get_window_item(card, ID_PROJECT_CARD_PREVIEW), *hit = preview;
    send_message(preview, evHitTest, MAKEDWORD(10,10), &hit);
    if (hit == card) send_message(card, evLeftButtonDown, MAKEDWORD(10,10), NULL);
    preview_selects_card = hit == card && send_message(grid, tgGetSelection, 0, NULL) == 1;
  }
}

static int run_browser(const char *folder, int command, char *out, size_t cap) {
  desired_command = command; gallery_count = -1; first_name[0] = 0; preview_selects_card = false;
  register_window_hook(evCreate, project_dialog_create, NULL);
  register_window_hook(evCommand, project_dialog_command, NULL);
  g_ui_runtime.running = true;
  int result = pencil_project_browser(g_app->menubar_win, folder, out, cap);
  g_ui_runtime.running = false;
  deregister_window_hook(evCreate, project_dialog_create, NULL);
  deregister_window_hook(evCommand, project_dialog_command, NULL);
  return result;
}

static void test_project_gallery(void) {
  TEST("My Projects shows only PTFs, selects newest, supports Browse and an empty folder");
  char path[600], out[600];
  snprintf(path, sizeof(path), "%s/readme.txt", dir); FILE *fp = fopen(path, "wb"); ASSERT_NOT_NULL(fp); fputs("notes", fp); fclose(fp);
  snprintf(path, sizeof(path), "%s/.hidden.ptf", dir); fp = fopen(path, "wb"); ASSERT_NOT_NULL(fp); fclose(fp);
  snprintf(path, sizeof(path), "%s/background.ptf", dir); struct utimbuf times = {1,1}; ASSERT_EQUAL(utime(path, &times), 0);
  ASSERT_EQUAL(run_browser(dir, ID_PROJECT_BROWSER_OPEN, out, sizeof(out)), PENCIL_OPEN_PROJECT);
  ASSERT_EQUAL(gallery_count, 2); ASSERT_STR_EQUAL(first_name, "middle"); ASSERT_TRUE(browse_enabled && open_enabled);
  ASSERT_STR_EQUAL(out, project_path);
  ASSERT_TRUE(imageeditor_open_file_path(out)); ASSERT_EQUAL(g_app->active_doc->anim->frame_count, 3);
  close_document(g_app->active_doc);
  choose_second = true;
  ASSERT_EQUAL(run_browser(dir, ID_PROJECT_BROWSER_OPEN, out, sizeof(out)), PENCIL_OPEN_PROJECT);
  ASSERT_TRUE(preview_selects_card); ASSERT_STR_EQUAL(out, path);
  choose_second = false;
  ASSERT_EQUAL(run_browser(dir, ID_PROJECT_BROWSER_BROWSE, out, sizeof(out)), PENCIL_OPEN_BROWSE);
  ASSERT_EQUAL(out[0], 0);
  char empty[600]; snprintf(empty, sizeof(empty), "%s/empty", dir); ASSERT_TRUE(axMkDir(empty));
  ASSERT_EQUAL(run_browser(empty, ID_PROJECT_BROWSER_CANCEL, out, sizeof(out)), PENCIL_OPEN_CANCEL);
  ASSERT_EQUAL(gallery_count, 0); ASSERT_TRUE(browse_enabled); ASSERT_FALSE(open_enabled); ASSERT_EQUAL(out[0], 0);
  rmdir(empty); remove(project_path); remove(path);
  snprintf(path, sizeof(path), "%s/readme.txt", dir); remove(path);
  snprintf(path, sizeof(path), "%s/.hidden.ptf", dir); remove(path);
  PASS();
}

static void test_real_preview_pack(const char *folder) {
  TEST("selected real PencilTest project pack produces bounded middle-frame thumbnails");
  const char *names[] = {"bouncing-ball.ptf", "gremlin-alarm.ptf", "moon-moth.ptf", "rabbit-door.ptf", "expressive-man.ptf", "man-and-rabbit.ptf"};
  for (int i = 0; i < ARRAY_LEN(names); i++) {
    char path[600]; snprintf(path, sizeof(path), "%s/%s", folder, names[i]);
    int w,h; pencil_preview_info_t info;
    uint8_t *rgba = flc_project_preview(path, 192, &w, &h, &info);
    ASSERT_NOT_NULL(rgba); ASSERT_TRUE(w > 0 && h > 0 && w <= 192 && h <= 192);
    ASSERT_EQUAL(info.frame_index, info.frame_count / 2);
    bool different = false;
    for (int p = 1; p < w*h; p++) if (memcmp(rgba, rgba + 4*p, 4)) { different = true; break; }
    ASSERT_TRUE(different);
    printf("\n    %s %d/%d (%dx%d)\n", names[i], info.frame_index + 1, info.frame_count, w, h);
    free(rgba);
  }
  gallery_screenshot = getenv("PENCILTEST_PREVIEW_SCREENSHOT");
  if (gallery_screenshot) {
    char path[600];
    ASSERT_EQUAL(run_browser(folder, ID_PROJECT_BROWSER_BROWSE, path, sizeof(path)), PENCIL_OPEN_BROWSE);
    ASSERT_EQUAL(gallery_count, 6);
    ASSERT_TRUE(screenshot_saved);
    gallery_screenshot = NULL;
  }
  PASS();
}

int main(void) {
  TEST_START("PencilTest project gallery");
  snprintf(dir, sizeof(dir), "/tmp/orion-pencils-XXXXXX"); if (!mkdtemp(dir)) return 1;
  snprintf(project_path, sizeof(project_path), "%s/middle.ptf", dir);
  if (!test_graphics_init(768, 1024)) return 1;
  test_env_init(); ui_update_screen_size(768 * UI_WINDOW_SCALE, 1024 * UI_WINDOW_SCALE);
  g_app = calloc(1, sizeof(*g_app)); g_app->current_tool = ID_TOOL_PENCIL;
  create_pencil_ribbon(0);
  test_middle_frame(); test_preview_background(); test_project_gallery();
  const char *pack = getenv("PENCILTEST_PREVIEW_TEST_DIR");
  if (pack) test_real_preview_pack(pack);
  while (g_app->docs) close_document(g_app->docs);
  test_env_shutdown(); free(g_app); g_app = NULL; rmdir(dir); test_graphics_shutdown();
  TEST_END();
}
