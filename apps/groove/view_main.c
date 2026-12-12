// VIEW: dock the timeline and sample library, with a toolbar selector on short windows.

#include "groove.h"

static void show_more_actions(window_t *win, uint16_t id) {
  bool compact = id == ID_COMPACT_TOOLBAR_MORE;
  const menu_item_t *items = compact ? CONTEXT_MENU_COMPACT_MORE_ITEMS : CONTEXT_MENU_MORE_ITEMS;
  int count = compact ? CONTEXT_MENU_COMPACT_MORE_COUNT : CONTEXT_MENU_MORE_COUNT;
  irect16_t r = {0};
  if (!send_message(win, tbGetItemRect, id, &r) ||
      !show_popup_menu(win, items, count,
                       window_screen_x(win) + r.x, window_screen_y(win) + toolbar_content_offset(win) + r.y + r.h)) {
    fprintf(stderr, "[groove] more actions menu unavailable win=%u\n", win->id);
    fflush(stderr);
  }
}

static void sync_page_selector(window_t *win) {
  window_t *tabs = get_window_item(win, ID_COMPACT_TOOLBAR_PAGES);
  if (tabs) send_message(tabs, sgSetSelection, (uint32_t)dock_selected_page(win), NULL);
}

void groove_select_page(groove_page_t page) {
  window_t *win = g_app->win;
  if (!dock_pages_tabbed(win)) return;
  dock_select_page(win, page);
  sync_page_selector(win);
}

static void sync_workspace_toolbar(window_t *win) {
  bool tabbed = dock_pages_tabbed(win);
  int width = get_client_rect(win).w;
  bool minimal = width < (tabbed ? GR_TABBED_TOOLBAR_MIN_W : GR_NARROW_TOOLBAR_MIN_W);
  groove_toolbar_mode_t mode = GR_TOOLBAR_WIDE;
  if (tabbed) mode = minimal ? GR_TOOLBAR_TABBED_MIN : GR_TOOLBAR_TABBED;
  else if (width < GR_WIDE_TOOLBAR_MIN_W) mode = minimal ? GR_TOOLBAR_NARROW_MIN : GR_TOOLBAR_NARROW;
  if (g_app->toolbar_mode == mode) return;
  const form_def_t *form = mode == GR_TOOLBAR_WIDE ? &groove_main_window_form : &groove_compact_toolbar_form;
  const toolbar_item_t *items = form->toolbar_items;
  toolbar_item_t shown[ARRAY_LEN(groove_compact_toolbar_toolbar)];
  int count = 0;
  for (int i = 0; i < form->toolbar_count && mode != GR_TOOLBAR_WIDE; i++) {
    int id = items[i].ident;
    if (!tabbed && id == ID_COMPACT_TOOLBAR_PAGES) continue;
    if (minimal && (id == ID_FILE_SAVE || id == ID_DELETE || (tabbed && id == ID_FILE_OPEN))) continue;
    shown[count++] = items[i];
  }
  const char *context = ui_get_string_context();
  ui_set_string_context(form->id);
  send_message(win, tbSetItems, count ? count : form->toolbar_count, (void *)(count ? shown : items));
  ui_set_string_context(context);
  g_app->toolbar_mode = mode;
  sync_page_selector(win);
  transport_refresh();
}

result_t main_win_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  groove_t *app = g_app;
  if (!app) return false; // late message after app_shutdown
  switch (msg) {
    case evCreate: {
      app->win = win;
      app->toolbar = win;
      app->accel = load_accelerators(groove_default_accels, ARRAY_LEN(groove_default_accels));
      toolbar_state_t *toolbar = toolbar_get_state(win);
      if (!toolbar || !toolbar->item_count)
        send_message(win, tbSetItems, (uint32_t)groove_main_window_form.toolbar_count, (void *)groove_main_window_form.toolbar_items);
#ifdef AX_PLATFORM_IOS
      send_message(win, tbSetButtonSize, BUTTON_HEIGHT + 4, NULL);
#endif
      if (app->sheet) {
        window_t *timeline = get_window_item(win, ID_MAIN_WINDOW_TIMELINE);
        if (!app->tracks || !timeline) {
          fprintf(stderr, "[groove] timeline unavailable parent=%u\n", (unsigned)win->id);
          fflush(stderr);
          return false;
        }
        app->library = create_window_from_form(&groove_library_window_form, 0, 0, win,
                                                win_transport, app->hinstance, NULL);
        if (!app->library) {
          fprintf(stderr, "[groove] library form creation failed parent=%u\n", (unsigned)win->id);
          fflush(stderr);
          return false;
        }
        dock_window(timeline, DOCK_FILL, 0, DOCK_NOFLOAT, 0, GR_RULER_H + GR_TRACKS * GR_MIN_ROW);
        dock_set_maximum(timeline, 0, GR_SHEET_MAX_H);
        dock_window(app->library, DOCK_BOTTOM, DOCK_EDGE(DOCK_BOTTOM) | DOCK_EDGE(DOCK_RIGHT), DOCK_RESIZABLE | DOCK_NOFLOAT | DOCK_OVERLAY_SPLITTER, 340, 100);
        dock_set_adaptive_pages(timeline, app->library, GR_SPLIT_MIN_H);
        sync_workspace_toolbar(win);
        app->timer = axSetTimer(win, 33, NULL, true);
        return true;
      }
      app->sheet = create_window("Arrangement", WINDOW_NOTITLE | WINDOW_NOFILL | WINDOW_HSCROLL,
                                  MAKERECT(0, 0, 1, 1), win, win_sheet, app->hinstance, NULL);
      app->tracks = create_window("Tracks", WINDOW_NOTITLE | WINDOW_NOFILL | WINDOW_NOACTIVATE | WINDOW_NOTABSTOP | WINDOW_NODRAG,
                                  MAKERECT(0, 0, GR_SHEET_HEADER_W, 1), win, win_tracks, app->hinstance, NULL);
      app->library = create_window("Library", WINDOW_NOTITLE | WINDOW_NORESIZE | WINDOW_NOCLOSE | WINDOW_NOCOLLAPSE,
                                    MAKERECT(0, 0, 800, 340), win, win_transport, app->hinstance, NULL);
      dock_window(app->library, DOCK_BOTTOM, DOCK_EDGE(DOCK_BOTTOM) | DOCK_EDGE(DOCK_RIGHT), DOCK_RESIZABLE | DOCK_NOFLOAT | DOCK_OVERLAY_SPLITTER, 340, 100);
      if (app->tracks) dock_window(app->tracks, DOCK_LEFT, DOCK_EDGE(DOCK_LEFT), DOCK_NOFLOAT, GR_SHEET_HEADER_W, GR_SHEET_HEADER_W);
      dock_window(app->sheet, DOCK_FILL, 0, DOCK_NOFLOAT, 0, 100);
      dock_set_maximum(app->sheet, 0, GR_SHEET_MAX_H);
      app->timer = axSetTimer(win, 33, NULL, true);
      return true;
    }
    case evPaint: return false;
    case evResize:
      if (app->library && get_window_item(win, ID_MAIN_WINDOW_TIMELINE)) sync_workspace_toolbar(win);
      return false;
    case evTimer:
      if (app->song.playing || app->shown_playing) invalidate_window(app->sheet);
      if (app->song.playing != app->shown_playing) transport_refresh(); // the mixer stopped at the song's end
      app->peak_credit = GR_PEAKS_PER_TICK;
      if (app->peaks_pending) {
        app->peaks_pending = false;
        if (app->library) invalidate_window(app->library);
        invalidate_window(app->sheet);
      }
      return true;
    case evCommand: {
      uint16_t id = LOWORD(wparam), code = HIWORD(wparam);
      if (code == sgnSelChange && id == ID_COMPACT_TOOLBAR_PAGES) {
        groove_select_page((groove_page_t)send_message(lparam, sgGetSelection, 0, NULL));
        return true;
      }
      if (code == btnClicked && (id == ID_MAIN_WINDOW_MORE || id == ID_COMPACT_TOOLBAR_MORE)) { show_more_actions(win, id); return true; }
      if (HIWORD(wparam) == kAcceleratorNotification || HIWORD(wparam) == kMenuBarNotificationItemClick || HIWORD(wparam) == btnClicked) { app_command(LOWORD(wparam)); return true; }
      return false;
    }
    case evClose:
#ifndef AX_PLATFORM_IOS
      if (app_confirm_replace_song(win)) ui_request_quit();
#endif
      return true;
    case evDestroy:
      if (app->accel) free_accelerators(app->accel);
      app->accel = NULL;
      app->toolbar = NULL;
      return true;
    default: return false;
  }
}
