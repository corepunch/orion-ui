#include "imageeditor.h"
#include <orion/user/toolbar.h>

#if IMAGEEDITOR_RIBBON
#define FLIPBOOK_JOG_ID 0x7fffu
#define FLIPBOOK_READOUT_ID 0x7ffeu
#define FLIPBOOK_PROGRESS_HEIGHT 4

static const toolbar_item_t kFlipbookItems[] = {
  {.type = TOOLBAR_ITEM_BUTTON, .ident = ID_ANIM_PLAY, .icon = "play", .checked_icon = "pause",
   .tooltip = "Play / pause (Space)"},
  {.type = TOOLBAR_ITEM_BUTTON, .ident = ID_ANIM_PREV_FRAME, .icon = "nav-arrow-left", .tooltip = "Previous frame (Left)"},
  {.type = TOOLBAR_ITEM_SLIDER, .ident = FLIPBOOK_JOG_ID, .style = SLIDER_JOG,
   .tooltip = "Drag left for later frames, right for earlier frames"},
  {.type = TOOLBAR_ITEM_BUTTON, .ident = ID_ANIM_NEXT_FRAME, .icon = "nav-arrow-right", .tooltip = "Next frame (Right)"},
  {.type = TOOLBAR_ITEM_CUSTOM, .ident = FLIPBOOK_READOUT_ID, .tooltip = "Current frame / total frames"},
};

static anim_timeline_t *flipbook_timeline(void) {
  return g_app && g_app->active_doc ? g_app->active_doc->anim : NULL;
}

static bool flipbook_select(int target) {
  canvas_doc_t *doc = g_app ? g_app->active_doc : NULL;
  if (!doc || !doc->anim || !doc->anim->frame_count) return false;
  target = CLAMP(target, 0, doc->anim->frame_count - 1);
  anim_stop_playback(doc);
  bool ok = target == doc->anim->active_frame || cmd_frame_select(doc, target);
  timeline_toolbar_sync();
  return ok;
}

// A docked strip only reserves its four pixels, never captures or changes a
// frame. Even when touched, it cannot send input to the drawing canvas.
static result_t flipbook_progress_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  switch (msg) {
    case evCreate: return true;
    case evDestroy:
      if (g_app && g_app->timeline_progress_win == win) g_app->timeline_progress_win = NULL;
      return true;
    case evPaint: {
      irect16_t area = get_client_rect(win);
      anim_timeline_t *tl = flipbook_timeline();
      int count = tl ? tl->frame_count : 0;
      int filled = count > 0 ? (int)((int64_t)area.w * (tl->active_frame + 1) / count) : 0;
      fill_rect(get_sys_color(brWindowDarkBg), area);
      if (filled > 0) fill_rect(get_sys_color(brAccent), rect_split_left(area, CLAMP(filled, 0, area.w)));
      return true;
    }
    case evLeftButtonDown: case evLeftButtonUp: case evMouseMove: case evWheel:
    case evMouseZoom: case evRightButtonDown: case evRightButtonUp: return true;
    default: return false;
  }
}

static result_t flipbook_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  anim_timeline_t *tl = flipbook_timeline();
  switch (msg) {
    case evCreate: return true;
    case evPaint: return true;
    case evClose: return true;
    case evDockOrient: {
      bool vertical = wparam != 0;
      toolbar_button_info_t prev = {.ident = ID_ANIM_PREV_FRAME, .mask = TBIF_IMAGE,
                                    .icon = vertical ? "nav-arrow-up" : "nav-arrow-left"};
      toolbar_button_info_t next = {.ident = ID_ANIM_NEXT_FRAME, .mask = TBIF_IMAGE,
                                    .icon = vertical ? "nav-arrow-down" : "nav-arrow-right"};
      toolbar_button_info_t jog = {.ident = FLIPBOOK_JOG_ID, .mask = TBIF_TOOLTIP,
                                   .tooltip = vertical ? ui_tr("Drag up for later frames, down for earlier frames")
                                                       : ui_tr("Drag left for later frames, right for earlier frames")};
      send_message(win, tbSetButtonInfo, 0, &prev);
      send_message(win, tbSetButtonInfo, 0, &next);
      send_message(win, tbSetButtonInfo, 0, &jog);
      return true;
    }
    case evDestroy:
      if (g_app && g_app->timeline_win == win) g_app->timeline_win = NULL;
      return true;
    case tbDrawItem:
      if (wparam == FLIPBOOK_READOUT_ID && lparam) {
        toolbar_draw_item_t *draw = lparam;
        char number[32], a[16], b[16];
        int count = tl ? tl->frame_count : 0;
        ui_format_number(count ? tl->active_frame + 1 : 0, 0, a, sizeof(a));
        ui_format_number(count, 0, b, sizeof(b));
        snprintf(number, sizeof(number), ui_tr("%s/%s"), a, b);
        // The frame counter is a normal toolbar cell, never a width override.
        // Large frame counts use two lines rather than widening the whole rail.
        const char *font = "Toolbar::label";
        int height = text_char_height(font);
        uint32_t color = get_sys_color(count ? brTextSecondary : brTextDisabled);
        if (text_strwidth(font, number) <= draw->rect.w) {
          irect16_t label = rect_center(draw->rect, text_strwidth(font, number), height);
          draw_text(font, number, label.x, label.y, color);
        } else {
          char first[24];
          snprintf(first, sizeof(first), "%s/", a);
          irect16_t label = rect_center(draw->rect, draw->rect.w, MIN(draw->rect.h, 2 * height));
          draw_text_ellipsized(font, first, label.x + MAX(0, (label.w - text_strwidth(font, first)) / 2),
                               label.y, label.w, color);
          draw_text_ellipsized(font, b, label.x + MAX(0, (label.w - text_strwidth(font, b)) / 2),
                               label.y + height, label.w, color);
        }
      }
      return true;
    case evCommand:
      if (HIWORD(wparam) == sliderValueChanged && LOWORD(wparam) == FLIPBOOK_JOG_ID && lparam)
        return flipbook_select((int)send_message(lparam, slGetPos, 0, NULL));
      if (HIWORD(wparam) == btnClicked) {
        uint32_t id = LOWORD(wparam);
        if (id == FLIPBOOK_READOUT_ID) return true;
        if (tl && id == ID_ANIM_PREV_FRAME) return flipbook_select(tl->active_frame - 1);
        if (tl && id == ID_ANIM_NEXT_FRAME) return flipbook_select(tl->active_frame + 1);
        handle_menu_command(id);
        return true;
      }
      return false;
    case evWheel: {
      int dx = (int16_t)LOWORD((uintptr_t)lparam), dy = (int16_t)HIWORD((uintptr_t)lparam);
      int delta = dx ? dx : -dy;
      if (tl && delta) flipbook_select(tl->active_frame + (delta > 0 ? 1 : -1));
      return true;
    }
    default: return false;
  }
}

window_t *create_timeline_window(void) {
  if (!g_app || !g_app->ribbon_win || !g_app->chrome_win) return NULL;
  if (g_app->timeline_win) return g_app->timeline_win;
  window_t *host = g_app->chrome_win;
  window_t *progress = create_window("Playback progress", WINDOW_NOTITLE | WINDOW_NOFILL | WINDOW_NOFOCUS |
    WINDOW_NOTABSTOP | WINDOW_NODRAG | WINDOW_NORESIZE | WINDOW_NOTRAYBUTTON,
    MAKERECT(0, 0, 1, FLIPBOOK_PROGRESS_HEIGHT), host, flipbook_progress_proc, g_app->hinstance, NULL);
  if (progress) {
    g_app->timeline_progress_win = progress;
    dock_window(progress, DOCK_BOTTOM, DOCK_EDGE(DOCK_BOTTOM), DOCK_NOFLOAT, FLIPBOOK_PROGRESS_HEIGHT, FLIPBOOK_PROGRESS_HEIGHT);
    show_window(progress, true);
  }
  window_t *win = create_window("Flipbook", WINDOW_ALWAYSONTOP | WINDOW_NOTRAYBUTTON | WINDOW_NOCLOSE |
    WINDOW_NORESIZE | WINDOW_NOTITLE | WINDOW_TOOLBAR | WINDOW_NOFOCUS | WINDOW_NOTABSTOP,
    MAKERECT(0, 0, 1, TIMELINE_WIN_H), host, flipbook_proc, g_app->hinstance, NULL);
  if (!win) return NULL;
  g_app->timeline_win = win;
  send_message(win, tbSetStyle, TOOLBAR_STYLE_GRIP, NULL);
  send_message(win, tbSetOrientation, TOOLBAR_VERTICAL, NULL);
  send_message(win, tbSetItems, ARRAY_LEN(kFlipbookItems), (void *)kFlipbookItems);
  isize16_t ideal = {0};
  if (send_message(win, tbGetIdealSize, 0, &ideal)) resize_window(win, ideal.w, ideal.h);
  dock_window(win, DOCK_FLOAT, DOCK_EDGE(DOCK_LEFT) | DOCK_EDGE(DOCK_RIGHT) | DOCK_EDGE(DOCK_TOP),
              DOCK_TOOLBAR | DOCK_FLOAT_SNAP, 0, 0);
  show_window(win, true);
  dock_float_aligned(win, DOCK_ALIGN_START, DOCK_ALIGN_CENTER);
  timeline_toolbar_sync();
  return win;
}

void timeline_toolbar_sync(void) {
  imageeditor_sync_frame_controls();
  if (!g_app || !g_app->timeline_win) return;
  window_t *win = g_app->timeline_win;
  anim_timeline_t *tl = flipbook_timeline();
  int count = tl ? tl->frame_count : 0, active = count ? tl->active_frame : 0;
  send_message(win, tbSetState, ID_ANIM_PLAY, (void *)(uintptr_t)(count > 1 ? tl->playing ? TBSTATE_CHECKED : 0 : TBSTATE_DISABLED));
  send_message(win, tbSetState, ID_ANIM_PREV_FRAME, (void *)(uintptr_t)(active > 0 ? 0 : TBSTATE_DISABLED));
  send_message(win, tbSetState, ID_ANIM_NEXT_FRAME, (void *)(uintptr_t)(active + 1 < count ? 0 : TBSTATE_DISABLED));
  send_message(win, tbSetState, FLIPBOOK_READOUT_ID, (void *)(uintptr_t)(count ? 0 : TBSTATE_DISABLED));
  window_t *jog = get_window_item(win, FLIPBOOK_JOG_ID);
  if (jog) {
    slider_range_t range = {0, MAX(0, count - 1)}, current = {0};
    if (!send_message(jog, slGetRange, 0, &current) || current.min_val != range.min_val || current.max_val != range.max_val)
      send_message(jog, slSetRange, 0, &range);
    if (send_message(jog, slGetPos, 0, NULL) != active) send_message(jog, slSetPos, 0, (void *)(intptr_t)active);
    enable_window(jog, count > 1);
  }
  invalidate_window(win);
  if (g_app->timeline_progress_win) invalidate_window(g_app->timeline_progress_win);
}

void timeline_win_refresh(void) { timeline_toolbar_sync(); }

#elif !IMAGEEDITOR_BW
#define FRAME_ITEM_BASE 0x8000u // item idents travel in LOWORD(wparam)
#define FRAME_MAX_VISIBLE 8

typedef struct {
  int first_frame, visible_count;
  canvas_doc_t *last_doc;
  int last_count;
} timeline_state_t;

static const toolbar_item_t kTimelineToolbar[] = {
  {.type = TOOLBAR_ITEM_BUTTON, .ident = ID_ANIM_PREV_FRAME, .icon = "fast-arrow-left", .w = 40, .tooltip = "Previous frame (Left)"},
  {.type = TOOLBAR_ITEM_BUTTON, .ident = ID_ANIM_PLAY, .icon = "play", .w = 40, .tooltip = "Play / pause (Space)"},
  {.type = TOOLBAR_ITEM_BUTTON, .ident = ID_ANIM_NEXT_FRAME, .icon = "fast-arrow-right", .w = 40, .tooltip = "Next frame (Right)"},
  {.type = TOOLBAR_ITEM_BUTTON, .ident = ID_ANIM_TRACE, .icon = "eye", .w = 40, .tooltip = "Onion skin"},
  {.type = TOOLBAR_ITEM_BUTTON, .ident = ID_ANIM_NEW_FRAME, .icon = "plus", .w = 40, .tooltip = "New frame (N)"},
  {.type = TOOLBAR_ITEM_BUTTON, .ident = ID_ANIM_DUPLICATE_FRAME, .icon = "copy", .w = 40, .tooltip = "Duplicate frame (D)"},
  {.type = TOOLBAR_ITEM_BUTTON, .ident = ID_ANIM_DELETE_FRAME, .icon = "trash", .w = 40, .tooltip = "Delete frame (Shift+Delete / Shift+Backspace)"},
  {.type = TOOLBAR_ITEM_SPACER, .w = 6},
};

static canvas_doc_t *tl_doc(void) {
  return g_app ? g_app->active_doc : NULL;
}

static int timeline_fixed_width(void) {
  return ui_px("Toolbar::grip", "width") + 2 * (TOOLBAR_PADDING + TOOLBAR_BEVEL_WIDTH) +
         7 * (40 + ui_px("Toolbar", "gap")) + 6 + ui_px("Toolbar", "gap");
}

// Inter-frame TOOLBAR_ITEM_SPACER width: the toolbar also adds ui_px("Toolbar", "gap")
// after the previous frame and after the spacer, so spacer + 2*SPACING = GAP.
#define TIMELINE_FRAME_SPACER_W (TIMELINE_FRAME_GAP - 2 * ui_px("Toolbar", "gap"))

static void timeline_layout(window_t *win, bool follow) {
  timeline_state_t *st = win->userdata;
  canvas_doc_t *doc = tl_doc();
  int count = doc && doc->anim ? doc->anim->frame_count : 0;
  int available = MAX(1, win->frame.w);
  st->visible_count = MIN(MAX(1, count), CLAMP((available - timeline_fixed_width()) /
                          (TIMELINE_FRAME_W + TIMELINE_FRAME_GAP), 1, FRAME_MAX_VISIBLE));
  st->first_frame = CLAMP(st->first_frame, 0, MAX(0, count - st->visible_count));
  if (follow && count) {
    int active = doc->anim->active_frame;
    if (active < st->first_frame) st->first_frame = active;
    if (active >= st->first_frame + st->visible_count) st->first_frame = active - st->visible_count + 1;
  }
}

static void timeline_build_items(window_t *win) {
  timeline_state_t *st = win->userdata;
  canvas_doc_t *doc = tl_doc();
  int count = doc && doc->anim ? doc->anim->frame_count : 0;
  toolbar_item_t items[ARRAY_LEN(kTimelineToolbar) + 2 * FRAME_MAX_VISIBLE];
  memcpy(items, kTimelineToolbar, sizeof(kTimelineToolbar));
  int n = ARRAY_LEN(kTimelineToolbar);
  items[1].icon = "play";
  items[1].checked_icon = "pause";
  items[1].state = doc && doc->anim && doc->anim->playing ? TBSTATE_CHECKED : 0;
  items[3].state = g_app && g_app->anim_trace_enabled ? TBSTATE_CHECKED : 0;
  for (int i = st->first_frame; i < MIN(count, st->first_frame + st->visible_count); i++) {
    if (i > st->first_frame)
      items[n++] = (toolbar_item_t){.type = TOOLBAR_ITEM_SPACER, .w = TIMELINE_FRAME_SPACER_W};
    items[n++] = (toolbar_item_t){.type = TOOLBAR_ITEM_CUSTOM, .ident = FRAME_ITEM_BASE + i,
      .w = TIMELINE_FRAME_W, .style = TOOLBAR_ITEM_FLAG_REORDERABLE,
      .state = i == doc->anim->active_frame ? TBSTATE_CHECKED : 0, .tooltip = "Select frame; drag to reorder"};
  }
  send_message(win, tbSetItems, n, items);
}

static void timeline_ensure_frame_visible(timeline_state_t *st, window_t *win, int frame_idx) {
  if (frame_idx < st->first_frame) st->first_frame = frame_idx;
  if (frame_idx >= st->first_frame + st->visible_count) st->first_frame = frame_idx - st->visible_count + 1;
  timeline_build_items(win);
}

static bool timeline_select_frame(window_t *win, timeline_state_t *st,
                                  int target_idx) {
  canvas_doc_t *doc = tl_doc();
  if (!win || !st || !doc || !doc->anim) return false;
  if (target_idx < 0 || target_idx >= doc->anim->frame_count) return false;

  anim_stop_playback(doc);

  if (doc->anim->active_frame == target_idx) {
    timeline_ensure_frame_visible(st, win, target_idx);
    invalidate_window(win);
    return true;
  }

  if (!cmd_frame_select(doc, target_idx)) return false;
  timeline_ensure_frame_visible(st, win, target_idx);
  timeline_toolbar_sync();
  invalidate_window(win);
  return true;
}

static void timeline_draw_frame(int idx, toolbar_draw_item_t *draw) {
  theme_draw(THEME_PART_TOOLBAR_BUTTON, draw->rect, draw->state);
  char number[16];
  snprintf(number, sizeof(number), "%d", idx + 1);
  irect16_t label = rect_center(draw->rect, text_strwidth("Text", number), text_char_height("Text"));
  draw_text("Text", number, label.x, label.y, theme_foreground(THEME_PART_TOOLBAR_BUTTON, draw->state));
}

static result_t timeline_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  timeline_state_t *st = win->userdata;
  switch (msg) {
    case evCreate:
      st = allocate_window_data(win, sizeof(*st));
      if (!st) return false;
      send_message(win, tbSetStyle, TOOLBAR_STYLE_GRIP, NULL);
      return true;
    case evPaint: return true;
    case evDestroy:
      if (g_app && g_app->timeline_win == win) g_app->timeline_win = NULL;
      return true;
    case evResize:
      timeline_layout(win, true);
      timeline_build_items(win);
      return true;
    case evClose:
      show_window(win, false);
      return true;
    case tbDrawItem:
      if (wparam >= FRAME_ITEM_BASE && lparam) timeline_draw_frame(wparam - FRAME_ITEM_BASE, lparam);
      return true;
    case evCommand:
      if (HIWORD(wparam) == btnClicked) {
        uint32_t ident = LOWORD(wparam);
        if (ident >= FRAME_ITEM_BASE) return timeline_select_frame(win, st, ident - FRAME_ITEM_BASE);
        handle_menu_command(ident);
        return true;
      }
      if (HIWORD(wparam) == tbItemDrop && lparam) {
        toolbar_drop_item_t *drop = lparam;
        canvas_doc_t *doc = tl_doc();
        int from = (int)(drop->from_ident - FRAME_ITEM_BASE), to = (int)(drop->to_ident - FRAME_ITEM_BASE);
        if (!doc || !doc->anim || from < 0 || to < 0 || from >= doc->anim->frame_count || to >= doc->anim->frame_count) return false;
        cmd_frame_move(doc, from, to);
        return true;
      }
      return false;
    case evWheel: {
      int dx = (int16_t)LOWORD((uintptr_t)lparam), dy = (int16_t)HIWORD((uintptr_t)lparam);
      int delta = dx ? dx : -dy;
      if (!delta) return true;
      st->first_frame += delta > 0 ? 1 : -1;
      timeline_layout(win, false);
      timeline_build_items(win);
      return true;
    }
    case evTimer:
      if (tl_doc() && tl_doc()->anim && tl_doc()->anim->playing) anim_tick(tl_doc());
      return true;

    default: return false;
  }
}

window_t *create_timeline_window(void) {
  if (!g_app) return NULL;
  window_t *win = create_window("Frames", WINDOW_ALWAYSONTOP | WINDOW_NOTRAYBUTTON |
    WINDOW_NORESIZE | WINDOW_NOTITLE | WINDOW_TOOLBAR,
    MAKERECT(0, 0, 500, TIMELINE_WIN_H), g_app->chrome_win, timeline_proc, g_app->hinstance, NULL);
  if (!win) return NULL;
  g_app->timeline_win = win;
  if (win->parent) dock_window(win, DOCK_BOTTOM,
                              DOCK_EDGE(DOCK_TOP) | DOCK_EDGE(DOCK_BOTTOM), DOCK_TOOLBAR, 0, 0);
  timeline_toolbar_sync();
  show_window(win, tl_doc() && tl_doc()->anim && tl_doc()->anim->frame_count > 1);
  return win;
}

void timeline_toolbar_sync(void) {
  if (!g_app || !g_app->timeline_win) return;
  window_t *win = g_app->timeline_win;
  timeline_layout(win, true);
  timeline_build_items(win);
}

void timeline_win_refresh(void) {
  if (!g_app || !g_app->timeline_win) return;
  timeline_state_t *st = g_app->timeline_win->userdata;
  canvas_doc_t *doc = tl_doc();
  timeline_toolbar_sync();
  int count = doc && doc->anim ? doc->anim->frame_count : 0;
  if (st && count > 1 && (st->last_doc != doc || st->last_count <= 1))
    show_window(g_app->timeline_win, true);
  if (st) { st->last_doc = doc; st->last_count = count; }
  invalidate_window(g_app->timeline_win);
}

#else
window_t *create_timeline_window(void) { return NULL; }
void timeline_toolbar_sync(void) { imageeditor_sync_frame_controls(); }
void timeline_win_refresh(void) { imageeditor_sync_frame_controls(); }
#endif

window_t *imageeditor_animation_timer_window(void) {
  if (!g_app) return NULL;
#if IMAGEEDITOR_BW
  return g_app->ribbon_win ? g_app->ribbon_win : g_app->tool_win;
#else
  return g_app->timeline_win;
#endif
}

void anim_tick(canvas_doc_t *doc) {
  if (!doc || !doc->anim) return;
  anim_timeline_t *tl = doc->anim;
  if (!tl->playing || tl->frame_count < 1) return;
  int old_delay = tl->frames[tl->active_frame].delay_ms;

  int next = tl->active_frame + 1;
  if (next >= tl->frame_count) {
    if (!tl->loop) {
      anim_stop_playback(doc);
      return;
    }
    next = 0;
  }

  if (doc_anim_load(doc, next)) {
    if (doc->layer.count > 0)
      doc->layer.stack[doc->layer.active]->pixels = doc->pixels;
    doc->canvas_dirty = true;
    int delay = tl->frames[next].delay_ms;
    if (delay != old_delay && delay > 0 && g_app && g_app->anim_timer_id && imageeditor_animation_timer_window()) {
      axCancelTimer(g_app->anim_timer_id);
      g_app->anim_timer_id = axSetTimer(imageeditor_animation_timer_window(), delay, NULL, (bool_t)1);
      if (!g_app->anim_timer_id) {
        anim_stop_playback(doc);
      }
    }
    if (doc->canvas_win) invalidate_window(doc->canvas_win);
    timeline_win_refresh();
  }
}
