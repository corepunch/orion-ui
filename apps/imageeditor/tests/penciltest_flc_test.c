#define IMAGEEDITOR_BW 1
#define IMAGEEDITOR_BW_RETINA
#include "test_framework.h"
#include "test_env.h"
#include "apps/imageeditor/imageeditor.h"
#include "anim_test_helpers.h"

app_state_t *g_app;
int g_bw_retina_scale = 1;
static char flc_test_dir[512], flc_test_path[600];
static const char *flc_picker_result;
static int flc_error_count;
static bool flc_test_save_picker(openfilename_t *ofn) {
  if (!flc_picker_result) return false;
  snprintf(ofn->lpstrFile, ofn->nMaxFile, "%s", flc_picker_result);
  return true;
}
static int flc_test_message_box(window_t *win, const char *text, const char *title, uint32_t flags) {
  (void)win; (void)text; (void)title; (void)flags;
  flc_error_count++;
  return IDOK;
}
#define get_save_filename flc_test_save_picker
#define message_box flc_test_message_box

static void flc_roundtrip(void) {
  TEST("FLC saves every frame, live pixels, timing, names, palette and background");
  canvas_doc_t *doc = create_document(NULL, 5, 3);
  ASSERT_NOT_NULL(doc);
  doc->pixels[0] = 1;
  cmd_frame_add(doc, true);
  ASSERT_EQUAL(doc->anim->frame_count, 2);
  doc->pixels[4] = 2;
  doc->anim->fps = 24; doc->anim->loop = false;
  doc->anim->frames[0].delay_ms = 42;
  doc->anim->frames[1].delay_ms = 210;
  strcpy(doc->anim->frames[1].cel->name, "Hold pose");
  doc->background.color = MAKE_COLOR(210, 220, 230, 255);
  doc->background.show = false;
  doc->ipal.entries[7] = MAKE_COLOR(1, 2, 3, 123);
  ASSERT_TRUE(image_io_save(flc_test_path, doc));
  ASSERT_EQUAL(doc->anim->active_frame, 1);
  ASSERT_TRUE(flc_is_file(flc_test_path));
  int w = 0, h = 0; uint32_t pal[256], bg; bool show;
  anim_timeline_t *tl = flc_load(flc_test_path, &w, &h, pal, &bg, &show);
  ASSERT_NOT_NULL(tl);
  ASSERT_EQUAL(w, 5); ASSERT_EQUAL(h, 3); ASSERT_EQUAL(tl->frame_count, 2);
  ASSERT_EQUAL(tl->fps, 24); ASSERT_FALSE(tl->loop);
  ASSERT_EQUAL(tl->frames[0].delay_ms, 42); ASSERT_EQUAL(tl->frames[1].delay_ms, 210);
  ASSERT_STR_EQUAL(tl->frames[1].cel->name, "Hold pose");
  ASSERT_NOT_NULL(tl->frames[0].cel->cels);
  ASSERT_NOT_NULL(tl->frames[1].cel->cels);
  ASSERT_EQUAL(test_anim_cel_pixel(tl->frames[0].cel, IE_LAYER_PENCIL - 1, 4, 5, 3), 0);
  ASSERT_TRUE(test_anim_cel_matches(tl->frames[1].cel, IE_LAYER_PENCIL - 1, doc->pixels, 5, 3));
  ASSERT_EQUAL(memcmp(pal, doc->ipal.entries, sizeof(pal)), 0);
  ASSERT_EQUAL(bg, doc->background.color); ASSERT_FALSE(show);
  anim_timeline_free(tl);
  // Failed writes must leave an existing file readable and unchanged.
  doc->anim->frames[1].delay_ms = 70000;
  ASSERT_FALSE(image_io_save(flc_test_path, doc));
  tl = flc_load(flc_test_path, &w, &h, pal, &bg, &show);
  ASSERT_NOT_NULL(tl); ASSERT_EQUAL(tl->frames[1].delay_ms, 210);
  anim_timeline_free(tl);
  close_document(doc);
  PASS();
}

static void flc_open_covers_previous_document(void) {
  TEST("Opening PTF covers the previous maximized document at normal and Retina scale");
  resize_window(g_app->chrome_win, 1080, 758 - window_screen_y(g_app->chrome_win));
  for (int scale = 1; scale <= 2; scale++) {
    g_bw_retina_scale = scale;
    int w, h;
    imageeditor_default_canvas_size(&w, &h);
    canvas_doc_t *blank = create_document(NULL, w, h);
    ASSERT_NOT_NULL(blank);
    ASSERT_TRUE(imageeditor_open_file_path(flc_test_path));
    canvas_doc_t *doc = g_app->active_doc;
    ASSERT_TRUE(doc != blank);
    ASSERT_TRUE(window_is_maximized(blank->win));
    ASSERT_TRUE(window_is_maximized(doc->win));
    irect16_t area = imageeditor_document_workspace_rect();
    ASSERT_EQUAL(doc->win->frame.x, area.x);
    ASSERT_EQUAL(doc->win->frame.y, area.y);
    ASSERT_EQUAL(doc->win->frame.w, area.w);
    ASSERT_EQUAL(doc->win->frame.h, area.h);
    window_t *left = find_window(area.x, area.y + area.h - 1);
    window_t *right = find_window(area.x + area.w - 1, area.y + area.h - 1);
    ASSERT_NOT_NULL(left); ASSERT_NOT_NULL(right);
    ASSERT_TRUE(get_root_window(left) == doc->win);
    ASSERT_TRUE(get_root_window(right) == doc->win);
    irect16_t client = get_client_rect(doc->win);
    ASSERT_EQUAL(doc->canvas_win->frame.w, client.w);
    ASSERT_EQUAL(doc->canvas_win->frame.h, client.h);
    ASSERT_TRUE(fabsf(window_view_zoom(doc->canvas_win) - 32.0f) < 0.001f);
    close_document(doc); close_document(blank);
  }
  g_bw_retina_scale = 1;
  PASS();
}

static bool canvas_fitted(window_t *win) {
  irect16_t viewport = get_client_rect(win);
  frect_t bounds = window_view_bounds(win);
  return bounds.w <= viewport.w + 0.01f && bounds.h <= viewport.h + 0.01f &&
         fminf(fabsf(viewport.w - bounds.w), fabsf(viewport.h - bounds.h)) < 0.01f &&
         fabsf(bounds.x - (viewport.w - bounds.w) / 2) <= 1 &&
         fabsf(bounds.y - (viewport.h - bounds.h) / 2) <= 1;
}

static void flc_open_fits_document(void) {
  TEST("Opening PTF fills the available viewport at fractional zoom in both directions");
  char path[600]; snprintf(path, sizeof(path), "%s/fit.ptf", flc_test_dir);
  const int widths[] = {431, 2201}, heights[] = {319, 1601};
  for (int ratio = 1; ratio <= 2; ratio++) {
    g_bw_retina_scale = ratio;
    for (int i = 0; i < ARRAY_LEN(widths); i++) {
      resize_window(g_app->chrome_win, 1080, 758 - window_screen_y(g_app->chrome_win));
      canvas_doc_t *doc = create_document_pixels(NULL, widths[i], heights[i]);
      ASSERT_NOT_NULL(doc);
      cmd_frame_add(doc, true);
      ASSERT_EQUAL(doc->anim->frame_count, 2);
      ASSERT_TRUE(image_io_save(path, doc));
      close_document(doc);
      ASSERT_TRUE(imageeditor_open_file_path(path));
      doc = g_app->active_doc;
      window_t *win = doc->canvas_win;
      ASSERT_TRUE(canvas_fitted(win));
      ASSERT_FALSE(doc->win->hscroll.visible || doc->win->vscroll.visible);
      float fitted = window_view_zoom(win);
      ASSERT_TRUE(i ? fitted < 1 : fitted > 1);
      canvas_win_set_scale(win, fitted * 1.5f);
      window_view_pan(win, (ipoint16_t){12, -16});
      float manual_zoom = window_view_zoom(win);
      view_matrix_t manual = win->view->matrix;
      ASSERT_TRUE(cmd_frame_select(doc, 1));
      send_message(win, evSetFocus, 0, NULL);
      ASSERT_TRUE(fabsf(window_view_zoom(win) - manual_zoom) < 0.0001f);
      ASSERT_TRUE(memcmp(&win->view->matrix, &manual, sizeof(manual)) == 0);
      handle_menu_command(ID_VIEW_ZOOM_FIT);
      ASSERT_TRUE(canvas_fitted(win));
      ASSERT_TRUE(fabsf(window_view_zoom(win) - fitted) < 0.001f);
      close_document(doc);
    }
  }
  g_bw_retina_scale = 1;
  remove(path);
  PASS();
}

static void flc_open_fits_sample(const char *path) {
  TEST("External PencilTest project opens at fitted zoom without modifying its file");
  g_bw_retina_scale = 2;
  resize_window(g_app->chrome_win, 1080, 758 - window_screen_y(g_app->chrome_win));
  ASSERT_TRUE(imageeditor_open_file_path(path));
  canvas_doc_t *doc = g_app->active_doc;
  ASSERT_TRUE(canvas_fitted(doc->canvas_win));
  irect16_t viewport = get_client_rect(doc->canvas_win);
  frect_t bounds = window_view_bounds(doc->canvas_win);
  printf("\n    %d frames, %dx%d source, %.3fx zoom, %.2fx%.2f in %dx%d viewport\n",
         doc->anim->frame_count, doc->canvas_w, doc->canvas_h,
         window_view_zoom(doc->canvas_win), bounds.w, bounds.h, viewport.w, viewport.h);
  ASSERT_FALSE(doc->modified || doc->win->hscroll.visible || doc->win->vscroll.visible);
  close_document(doc);
  g_bw_retina_scale = 1;
  PASS();
}

static void flc_menu_and_retina(void) {
  TEST("Open preserves physical dimensions at Retina scale; File Save persists edited frames");
  g_bw_retina_scale = 2;
  ASSERT_TRUE(imageeditor_open_file_path(flc_test_path));
  canvas_doc_t *doc = g_app->active_doc;
  ASSERT_EQUAL(doc->canvas_w, 5); ASSERT_EQUAL(doc->canvas_h, 3);
  ASSERT_EQUAL(doc->anim->frame_count, 2);
  ASSERT_TRUE(cmd_frame_select(doc, 1));
  doc->pixels[8] = 1; doc->modified = true;
  handle_menu_command(ID_FILE_SAVE);
  ASSERT_FALSE(doc->modified);
  ASSERT_TRUE(imageeditor_open_file_path(flc_test_path));
  canvas_doc_t *again = g_app->active_doc;
  ASSERT_NOT_NULL(again->anim->frames[1].cel->cels);
  ASSERT_EQUAL(test_anim_cel_pixel(again->anim->frames[1].cel, IE_LAYER_PENCIL - 1, 8, 5, 3), 1);
  ASSERT_EQUAL(again->canvas_w, 5);
  close_document(again); close_document(doc);
  g_bw_retina_scale = 1;
  PASS();
}

static void flc_save_as(void) {
  TEST("Save As cancellation/failure preserves name and edits; success updates both");
  ASSERT_TRUE(imageeditor_open_file_path(flc_test_path));
  canvas_doc_t *doc = g_app->active_doc;
  doc->pixels[9] = 1; doc->modified = true;
  flc_picker_result = NULL;
  handle_menu_command(ID_FILE_SAVEAS);
  ASSERT_TRUE(doc->modified); ASSERT_STR_EQUAL(doc->filename, flc_test_path);
  char missing[600]; snprintf(missing, sizeof(missing), "%s/missing/save.flc", flc_test_dir);
  flc_picker_result = missing;
  int errors = flc_error_count;
  handle_menu_command(ID_FILE_SAVEAS);
  ASSERT_EQUAL(flc_error_count, errors + 1);
  ASSERT_TRUE(doc->modified); ASSERT_STR_EQUAL(doc->filename, flc_test_path);
  char saved[600]; snprintf(saved, sizeof(saved), "%s/save-as.flc", flc_test_dir);
  flc_picker_result = saved;
  handle_menu_command(ID_FILE_SAVEAS);
  ASSERT_FALSE(doc->modified); ASSERT_STR_EQUAL(doc->filename, saved);
  ASSERT_TRUE(imageeditor_open_file_path(saved));
  ASSERT_EQUAL(g_app->active_doc->pixels[9], 1);
  close_document(g_app->active_doc); close_document(doc); remove(saved);
  flc_picker_result = NULL;
  PASS();
}

static void fixture_u16(uint8_t *p, unsigned n) { p[0] = n; p[1] = n >> 8; }
static void fixture_u32(uint8_t *p, unsigned n) { fixture_u16(p, n); fixture_u16(p + 2, n >> 16); }
static size_t fixture_frame(uint8_t *out, int type, const uint8_t *data, int length) {
  size_t size = 22 + length;
  memset(out, 0, size);
  fixture_u32(out, size); fixture_u16(out + 4, 0xf1fa); fixture_u16(out + 6, 1);
  fixture_u32(out + 16, 6 + length); fixture_u16(out + 20, type);
  memcpy(out + 22, data, length);
  return size;
}

static void flc_external_compression(void) {
  TEST("external FLC COLOR256, BRUN, SS2, LC, BLACK, COPY and repeated frames decode");
  uint8_t file[1024] = {0}; size_t size = 128;
  // 5 x 3, odd widths exercise SS2's last-pixel opcode and line skips.
  uint8_t palette[] = {1,0, 0,3, 0,0,0, 255,255,255, 255,0,0};
  uint8_t brun[] = {1,0xfb,0,0,0,0,0, 1,5,1, 1,5,2};
  uint8_t ss2[] = {1,0, 0xff,0xff, 2,0x80, 2,0, 1,0xff,2,0, 0,1,1,2};
  uint8_t lc[] = {2,0, 1,0, 2, 0,1,0, 0,0xfe,1};
  uint8_t copy[] = {0,1,2,0,1, 2,0,1,2,0, 1,2,0,1,2};
  size += fixture_frame(file + size, 4, palette, sizeof(palette));
  size += fixture_frame(file + size, 15, brun, sizeof(brun));
  size += fixture_frame(file + size, 7, ss2, sizeof(ss2));
  size += fixture_frame(file + size, 12, lc, sizeof(lc));
  size += fixture_frame(file + size, 13, copy, 0);
  size += fixture_frame(file + size, 16, copy, sizeof(copy));
  fixture_u32(file + size, 16); fixture_u16(file + size + 4, 0xf1fa); size += 16;
  fixture_u32(file, size); fixture_u16(file + 4, 0xaf12); fixture_u16(file + 6, 7);
  fixture_u16(file + 8, 5); fixture_u16(file + 10, 3); fixture_u16(file + 12, 8); fixture_u32(file + 16, 100);
  char path[600]; snprintf(path, sizeof(path), "%s/external.flc", flc_test_dir);
  FILE *fp = fopen(path, "wb"); ASSERT_NOT_NULL(fp);
  ASSERT_EQUAL(fwrite(file, 1, size, fp), size); fclose(fp);
  int w, h; uint32_t pal[256], bg; bool show;
  anim_timeline_t *tl = flc_load(path, &w, &h, pal, &bg, &show);
  ASSERT_NOT_NULL(tl); ASSERT_EQUAL(tl->frame_count, 7); ASSERT_EQUAL(tl->fps, 10);
  uint32_t black = MAKE_COLOR(0,0,0,255), red = MAKE_COLOR(255,0,0,255), white = MAKE_COLOR(255,255,255,255);
  ASSERT_EQUAL(pal[test_anim_index(tl->frames[1].cel, 0, 5, 3)], black);
  ASSERT_EQUAL(pal[test_anim_index(tl->frames[1].cel, 5, 5, 3)], white);
  ASSERT_EQUAL(pal[test_anim_index(tl->frames[1].cel, 10, 5, 3)], red);
  ASSERT_EQUAL(pal[test_anim_index(tl->frames[2].cel, 6, 5, 3)], red);
  ASSERT_EQUAL(pal[test_anim_index(tl->frames[2].cel, 7, 5, 3)], black);
  ASSERT_EQUAL(pal[test_anim_index(tl->frames[2].cel, 9, 5, 3)], red);
  ASSERT_EQUAL(pal[test_anim_index(tl->frames[3].cel, 11, 5, 3)], white);
  ASSERT_EQUAL(pal[test_anim_index(tl->frames[3].cel, 12, 5, 3)], white);
  ASSERT_EQUAL(pal[test_anim_index(tl->frames[4].cel, 12, 5, 3)], black);
  ASSERT_EQUAL(memcmp(tl->frames[5].cel->data, tl->frames[6].cel->data, 15), 0);
  ASSERT_EQUAL(tl->frames[6].delay_ms, 100);
  anim_timeline_free(tl);
  // Same fixture with legacy FLI magic, 70 Hz time units and 6-bit palette.
  fixture_u16(file + 4, 0xaf11); fixture_u32(file + 16, 7);
  fixture_u16(file + 148, 11);
  for (int i = 0; i < 9; i++) file[154 + i] >>= 2;
  fp = fopen(path, "wb"); fwrite(file, 1, size, fp); fclose(fp);
  tl = flc_load(path, &w, &h, pal, &bg, &show);
  ASSERT_NOT_NULL(tl); ASSERT_EQUAL(tl->frames[0].delay_ms, 100);
  ASSERT_EQUAL(pal[test_anim_index(tl->frames[1].cel, 5, 5, 3)], MAKE_COLOR(252,252,252,255));
  anim_timeline_free(tl);
  ASSERT_TRUE(imageeditor_open_file_path(path));
  canvas_doc_t *legacy = g_app->active_doc;
  ASSERT_EQUAL(legacy->layer.count, IE_LAYER_COUNT);
  ASSERT_EQUAL(legacy->layer.active, IE_LAYER_COLOR);
  ASSERT_TRUE(cmd_frame_select(legacy, 1));
  ASSERT_EQUAL(canvas_get_pixel(legacy, 0, 0), black);
  ASSERT_EQUAL(legacy->layer.stack[IE_LAYER_BG]->pixels[0], 255);
  close_document(legacy); remove(path);
  PASS();
}

static void flc_reject_corruption(void) {
  TEST("truncated and malformed animations fail without adding a document");
  FILE *fp = fopen(flc_test_path, "rb"); ASSERT_NOT_NULL(fp);
  fseek(fp, 0, SEEK_END); long size = ftell(fp); rewind(fp);
  uint8_t *file = malloc(size); ASSERT_NOT_NULL(file);
  ASSERT_EQUAL(fread(file, 1, size, fp), (size_t)size); fclose(fp);
  char path[600]; snprintf(path, sizeof(path), "%s/broken.flc", flc_test_dir);
  int cuts[] = {0, 5, 127, 128, 143, 149, (int)size - 1};
  canvas_doc_t *before = g_app->docs;
  for (int i = 0; i < ARRAY_LEN(cuts); i++) {
    fp = fopen(path, "wb"); fwrite(file, 1, cuts[i], fp); fclose(fp);
    ASSERT_FALSE(imageeditor_open_file_path(path)); ASSERT_TRUE(g_app->docs == before);
  }
  int offsets[] = {6, 8, 10, 12, 128, 144};
  for (int i = 0; i < ARRAY_LEN(offsets); i++) {
    uint8_t save[2]; memcpy(save, file + offsets[i], 2); memset(file + offsets[i], 0xff, 2);
    fp = fopen(path, "wb"); fwrite(file, 1, size, fp); fclose(fp);
    ASSERT_FALSE(imageeditor_open_file_path(path)); ASSERT_TRUE(g_app->docs == before);
    memcpy(file + offsets[i], save, 2);
  }
  free(file); remove(path);
  PASS();
}

static void flc_color_palette_roundtrip(void) {
  TEST("16 coloring swatches retain exact colors through FLC save and reopen");
  canvas_doc_t *doc = create_document(NULL, IE_PENCIL_COLORS, 2);
  ASSERT_NOT_NULL(doc);
  ASSERT_TRUE(cmd_pencil_layer(doc, IE_LAYER_COLOR));
  for (int i = 0; i < IE_PENCIL_COLORS; i++) {
    ASSERT_TRUE(cmd_pencil_color(doc, i));
    canvas_set_pixel(doc, i, 0, g_app->fg_color);
  }
  cmd_frame_add(doc, true);
  ASSERT_TRUE(cmd_pencil_color(doc, 4));
  canvas_set_pixel(doc, 0, 1, g_app->fg_color);
  char path[600]; snprintf(path, sizeof(path), "%s/colors.flc", flc_test_dir);
  ASSERT_TRUE(image_io_save(path, doc));
  ASSERT_TRUE(imageeditor_open_file_path(path));
  canvas_doc_t *again = g_app->active_doc;
  for (int frame = 0; frame < 2; frame++) {
    ASSERT_TRUE(cmd_frame_select(again, frame));
    for (int i = 0; i < IE_PENCIL_COLORS; i++) ASSERT_EQUAL(canvas_get_pixel(again, i, 0), pencil_default_colors()[i]);
  }
  ASSERT_EQUAL(canvas_get_pixel(again, 0, 1), pencil_default_colors()[4]);
  close_document(again); close_document(doc); remove(path);
  PASS();
}

int main(void) {
  TEST_START("Penciltest FLC persistence");
  const char *temp_dir = getenv("TEMP");
  if (!temp_dir) temp_dir = getenv("TMP");
  if (!temp_dir) temp_dir = getenv("TMPDIR");
  if (!temp_dir) temp_dir = "/tmp";
  snprintf(flc_test_dir, sizeof(flc_test_dir), "%s/orion-flc-XXXXXX", temp_dir);
  if (!mkdtemp(flc_test_dir)) { perror(flc_test_dir); return 1; }
  snprintf(flc_test_path, sizeof(flc_test_path), "%s/animation.ptf", flc_test_dir);
  test_env_init(); g_app = calloc(1, sizeof(*g_app));
  flc_roundtrip(); flc_open_covers_previous_document(); flc_open_fits_document(); flc_menu_and_retina(); flc_save_as(); flc_external_compression(); flc_reject_corruption();
  flc_color_palette_roundtrip();
  const char *fit_sample = getenv("PENCILTEST_FIT_TEST_PROJECT");
  if (fit_sample) flc_open_fits_sample(fit_sample);
  while (g_app->docs) close_document(g_app->docs);
  free(g_app); g_app = NULL; test_env_shutdown();
  if (getenv("FLC_TEST_KEEP_FILES")) printf("FLC fixture: %s\n", flc_test_path);
  else { remove(flc_test_path); rmdir(flc_test_dir); }
  TEST_END();
}
