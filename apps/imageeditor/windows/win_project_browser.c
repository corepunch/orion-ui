// My Projects: bounded, newest-first PTF gallery from PencilTest's own
// Documents folder. Cards use shared TileGrid, Card and ImageView controls.
#include "imageeditor.h"
#include <orion/user/gdi.h>
#include <time.h>

#if IMAGEEDITOR_BW
#define PENCIL_PROJECT_LIMIT 24
#define PENCIL_PREVIEW_EDGE 192

typedef struct { char path[MAX_FILENAME]; char name[256]; time_t modified; } pencil_project_entry_t;
typedef struct {
  const char *directory;
  char *out_path;
  size_t capacity;
} pencil_project_args_t;
typedef struct {
  pencil_project_args_t args;
  pencil_project_entry_t rows[PENCIL_PROJECT_LIMIT];
  int count, total;
} pencil_project_browser_t;

static int pencil_project_compare(const void *pa, const void *pb) {
  const pencil_project_entry_t *a = pa, *b = pb;
  if (a->modified != b->modified) return a->modified > b->modified ? -1 : 1;
  return strcasecmp(a->name, b->name);
}

static bool_t pencil_project_scan(const AXdirent *entry, void *userdata) {
  pencil_project_browser_t *st = userdata;
  size_t n = strlen(entry->name);
  if (entry->is_directory || entry->is_hidden || n <= 4 || strcasecmp(entry->name + n - 4, ".ptf")) return TRUE;
  pencil_project_entry_t row = {0};
  int len = snprintf(row.path, sizeof(row.path), "%s/%s", st->args.directory, entry->name);
  if (len <= 0 || (size_t)len >= sizeof(row.path)) return TRUE;
  snprintf(row.name, sizeof(row.name), "%.*s", (int)(n - 4), entry->name);
  row.modified = entry->modified;
  st->total++;
  int at = st->count;
  if (at == PENCIL_PROJECT_LIMIT) {
    if (pencil_project_compare(&row, &st->rows[at - 1]) >= 0) return TRUE;
    at--;
  } else st->count++;
  st->rows[at] = row;
  qsort(st->rows, (size_t)st->count, sizeof(st->rows[0]), pencil_project_compare);
  return TRUE;
}

static void pencil_project_card(window_t *card, const pencil_project_entry_t *row) {
  label_create_params_t title = {.color_index = brTextNormal, .font = LABEL_TEXT, .color_set = true, .truncate = true};
  label_create_params_t detail = {.color_index = brTextSecondary, .font = LABEL_TEXT, .color_set = true, .truncate = true};
  send_message(get_window_item(card, ID_PROJECT_CARD_TITLE), lbSetStyle, 0, &title);
  send_message(get_window_item(card, ID_PROJECT_CARD_DETAIL), lbSetStyle, 0, &detail);
  set_window_item_text(card, ID_PROJECT_CARD_TITLE, "%s", row->name);
  snprintf(card->title, sizeof(card->title), "%s", row->name);
  char iso[16] = "", when[32], frames[16];
  struct tm *tm = localtime(&row->modified);
  if (tm) strftime(iso, sizeof(iso), "%Y-%m-%d", tm);
  ui_format_date(iso, when, sizeof(when));
  pencil_preview_info_t info = {0};
  int w, h;
  uint8_t *rgba = flc_project_preview(row->path, PENCIL_PREVIEW_EDGE, &w, &h, &info);
  window_t *preview = get_window_item(card, ID_PROJECT_CARD_PREVIEW);
  bool has_preview = false;
  if (rgba) {
    bitmap_t *bitmap = bitmap_create(w, h, rgba);
    free(rgba);
    if (bitmap) {
      has_preview = send_message(preview, imageSetBitmap, 0, bitmap);
      if (!has_preview) bitmap_free(bitmap);
    }
  }
  if (!has_preview) send_message(preview, btnSetIconName, 0, "media-image");
  if (has_preview && info.frame_count) {
    ui_format_number(info.frame_count, 0, frames, sizeof(frames));
    set_window_item_text(card, ID_PROJECT_CARD_DETAIL, ui_tr("%s frames  ·  %s"), frames, when);
  } else set_window_item_text(card, ID_PROJECT_CARD_DETAIL, ui_tr("Preview unavailable  ·  %s"), when);
}

static int pencil_project_selection(window_t *win, const pencil_project_browser_t *st) {
  int i = (int)send_message(get_window_item(win, ID_PROJECT_BROWSER_PROJECTS), tgGetSelection, 0, NULL);
  return st && i >= 0 && i < st->count ? i : -1;
}

static void pencil_project_choose(window_t *win, pencil_project_browser_t *st, int i) {
  if (!st || i < 0 || i >= st->count || strlen(st->rows[i].path) >= st->args.capacity) return;
  snprintf(st->args.out_path, st->args.capacity, "%s", st->rows[i].path);
  end_dialog(win, PENCIL_OPEN_PROJECT);
}

static result_t pencil_project_browser_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  pencil_project_browser_t *st = win->userdata;
  switch (msg) {
    case evCreate: {
      if (!lparam || !(st = allocate_window_data(win, sizeof(*st)))) return false;
      st->args = *(const pencil_project_args_t *)lparam;
      window_t *grid = get_window_item(win, ID_PROJECT_BROWSER_PROJECTS);
      send_message(grid, tgSetMinTileWidth, 200, NULL);
      bool scanned = st->args.directory && *st->args.directory && axListDir(st->args.directory, pencil_project_scan, st);
      int added = 0;
      for (int i = 0; i < st->count; i++) {
        window_t *card = create_window_from_form(&imageeditor_project_card_form, 0, 0, grid, win_card, win->hinstance, NULL);
        if (!card) continue;
        st->rows[added] = st->rows[i];
        pencil_project_card(card, &st->rows[added++]);
      }
      st->count = added;
      window_t *empty = get_window_item(win, ID_PROJECT_BROWSER_EMPTY);
      if (!scanned) set_window_item_text(win, ID_PROJECT_BROWSER_EMPTY, "%s", ui_tr("Project storage is unavailable. Use Browse to open a file."));
      else if (st->total > st->count) set_window_item_text(win, ID_PROJECT_BROWSER_EMPTY, "%s", ui_tr("Showing recent projects. Browse to see all files."));
      show_window(empty, !scanned || !st->count || st->total > st->count);
      window_layout_sync(win);
      send_message(grid, tgSetSelection, st->count ? 0 : (uint32_t)-1, NULL);
      enable_window(get_window_item(win, ID_PROJECT_BROWSER_OPEN), st->count > 0);
      if (st->count) set_focus(grid);
      return true;
    }
    case evCommand:
      if (!st) return false;
      if (HIWORD(wparam) == tgnActivate) { pencil_project_choose(win, st, LOWORD(wparam)); return true; }
      if (HIWORD(wparam) == tgnSelChange) {
        enable_window(get_window_item(win, ID_PROJECT_BROWSER_OPEN), pencil_project_selection(win, st) >= 0);
        return true;
      }
      if (HIWORD(wparam) == btnClicked) switch (LOWORD(wparam)) {
        case ID_PROJECT_BROWSER_OPEN: pencil_project_choose(win, st, pencil_project_selection(win, st)); return true;
        case ID_PROJECT_BROWSER_BROWSE: end_dialog(win, PENCIL_OPEN_BROWSE); return true;
        case ID_PROJECT_BROWSER_CANCEL: end_dialog(win, PENCIL_OPEN_CANCEL); return true;
      }
      return false;
    case evDestroy:
      free(st); win->userdata = NULL; return true;
    default: return false;
  }
}

int pencil_project_browser(window_t *parent, const char *directory, char *path, size_t capacity) {
  if (!path || !capacity) return PENCIL_OPEN_CANCEL;
  path[0] = '\0';
  pencil_project_args_t args = {directory, path, capacity};
  form_def_t form = imageeditor_project_browser_form;
  // Fit the modal to the actual workspace, including portrait multitasking.
  irect16_t area = get_client_rect(get_root_window(parent));
  form.width = MIN(form.width, MAX(280, area.w - 24));
  form.height = MIN(form.height, MAX(240, area.h - 24));
  return show_dialog_from_form(&form, NULL, parent, pencil_project_browser_proc, &args);
}
#endif
