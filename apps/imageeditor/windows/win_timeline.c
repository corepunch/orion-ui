#include "imageeditor.h"
#include <orion/user/toolbar.h>

#if !IMAGEEDITOR_BW || IMAGEEDITOR_RIBBON
#define FRAME_ITEM_BASE 0x8000u // item idents travel in LOWORD(wparam)
#if IMAGEEDITOR_RIBBON
#define FRAME_MAX_VISIBLE 12
#define FRAME_SCRUB_ID 0x7fffu
#define FRAME_READOUT_W 104
#define FRAME_SCRUB_MIN_W 86
#define FRAME_CELL_W 48
#else
#define FRAME_MAX_VISIBLE 8
#endif

typedef struct {
  int first_frame, visible_count;
  canvas_doc_t *last_doc;
  int last_count;
#if IMAGEEDITOR_RIBBON
  int built_count;
#endif
} timeline_state_t;

#if !IMAGEEDITOR_RIBBON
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
#endif

static canvas_doc_t *tl_doc(void) {
  return g_app ? g_app->active_doc : NULL;
}

#if !IMAGEEDITOR_RIBBON
static int timeline_fixed_width(void) {
  return ui_px("Toolbar::grip", "width") + 2 * (TOOLBAR_PADDING + TOOLBAR_BEVEL_WIDTH) +
         7 * (40 + ui_px("Toolbar", "gap")) + 6 + ui_px("Toolbar", "gap");
}

// Inter-frame TOOLBAR_ITEM_SPACER width: the toolbar also adds ui_px("Toolbar", "gap")
// after the previous frame and after the spacer, so spacer + 2*SPACING = GAP.
#define TIMELINE_FRAME_SPACER_W (TIMELINE_FRAME_GAP - 2 * ui_px("Toolbar", "gap"))
#endif

static void timeline_layout(window_t *win, bool follow) {
  timeline_state_t *st = win->userdata;
  canvas_doc_t *doc = tl_doc();
  int count = doc && doc->anim ? doc->anim->frame_count : 0;
  int available = MAX(1, win->frame.w);
#if IMAGEEDITOR_RIBBON
  // Leave room for a full-range scrubber alongside a bounded neighborhood
  // of individual frames. The native slider never needs a decoded thumbnail.
  int gap = ui_px(ui_selector(win, "Toolbar"), "gap");
  int fixed = 2 * toolbar_effective_padding(win) + FRAME_READOUT_W + FRAME_SCRUB_MIN_W + gap;
  st->visible_count = MIN(count, CLAMP((available - fixed) / (FRAME_CELL_W + gap), 0, FRAME_MAX_VISIBLE));
  if (st->last_doc != doc) st->first_frame = 0;
#else
  st->visible_count = MIN(MAX(1, count), CLAMP((available - timeline_fixed_width()) /
                          (TIMELINE_FRAME_W + TIMELINE_FRAME_GAP), 1, FRAME_MAX_VISIBLE));
#endif
  st->first_frame = CLAMP(st->first_frame, 0, MAX(0, count - st->visible_count));
  if (follow && count && st->visible_count) {
    int active = doc->anim->active_frame;
    if (active < st->first_frame) st->first_frame = active;
    if (active >= st->first_frame + st->visible_count) st->first_frame = active - st->visible_count + 1;
  }
}

static void timeline_build_items(window_t *win) {
  timeline_state_t *st = win->userdata;
  canvas_doc_t *doc = tl_doc();
  int count = doc && doc->anim ? doc->anim->frame_count : 0;
#if IMAGEEDITOR_RIBBON
  // The slot IDs identify the visible neighborhood rather than the absolute
  // frame index, so even a 65,535-frame project fits 16-bit command IDs.
  // Rebuild only when the number of slots changes: the slider must keep its
  // identity and mouse/touch capture throughout playback and scrubbing.
  if (st->built_count != st->visible_count) {
    toolbar_item_t items[FRAME_MAX_VISIBLE + 2] = {
      {.type = TOOLBAR_ITEM_CUSTOM, .ident = ID_ANIM_EXPOSURE_SHEET,
       .w = FRAME_READOUT_W, .tooltip = "Cel Bank & Exposure Sheet..."},
    };
    int n = 1;
    for (int i = 0; i < st->visible_count; ++i)
      items[n++] = (toolbar_item_t){.type = TOOLBAR_ITEM_CUSTOM,
        .ident = FRAME_ITEM_BASE + i, .w = FRAME_CELL_W, .tooltip = "Select frame"};
    items[n++] = (toolbar_item_t){.type = TOOLBAR_ITEM_SLIDER, .ident = FRAME_SCRUB_ID,
      .w = FRAME_SCRUB_MIN_W, .style = SLIDER_TROUGH | TOOLBAR_ITEM_FLAG_FLEXSPACE,
      .tooltip = "Scrub through the animation"};
    send_message(win, tbSetItems, n, items);
    st->built_count = st->visible_count;
  }
  send_message(win, tbSetState, ID_ANIM_EXPOSURE_SHEET, (void *)(uintptr_t)(count ? 0 : TBSTATE_DISABLED));
  for (int i = 0; i < st->visible_count; ++i) {
    unsigned state = doc && st->first_frame + i == doc->anim->active_frame ? TBSTATE_CHECKED : 0;
    send_message(win, tbSetState, FRAME_ITEM_BASE + i, (void *)(uintptr_t)state);
  }
  window_t *slider = get_window_item(win, FRAME_SCRUB_ID);
  if (slider) {
    slider_range_t range = {0, MAX(0, count - 1)}, current = {0};
    if (!send_message(slider, slGetRange, 0, &current) || current.min_val != range.min_val || current.max_val != range.max_val)
      send_message(slider, slSetRange, 0, &range);
    int active = count ? doc->anim->active_frame : 0;
    if (send_message(slider, slGetPos, 0, NULL) != active)
      send_message(slider, slSetPos, 0, (void *)(intptr_t)active);
    enable_window(slider, count > 1);
  }
  invalidate_window(win);
#else
  toolbar_item_t items[ARRAY_LEN(kTimelineToolbar) + 2 * FRAME_MAX_VISIBLE];
  memcpy(items, kTimelineToolbar, sizeof(kTimelineToolbar));
  int n = ARRAY_LEN(kTimelineToolbar);
  items[1].icon = "play";
  items[1].checked_icon = "phosphor-pause-fill";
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
#endif
}

static void timeline_ensure_frame_visible(timeline_state_t *st, window_t *win, int frame_idx) {
  if (st->visible_count) {
    if (frame_idx < st->first_frame) st->first_frame = frame_idx;
    if (frame_idx >= st->first_frame + st->visible_count) st->first_frame = frame_idx - st->visible_count + 1;
  }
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

  if (!cmd_frame_select(doc, target_idx)) { timeline_toolbar_sync(); return false; }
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
#if IMAGEEDITOR_RIBBON
      st->built_count = -1;
#else
      send_message(win, tbSetStyle, TOOLBAR_STYLE_GRIP, NULL);
#endif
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
#if !IMAGEEDITOR_RIBBON
      show_window(win, false);
#endif
      return true;
    case tbDrawItem:
      if (wparam >= FRAME_ITEM_BASE && lparam) {
        int idx = (int)(wparam - FRAME_ITEM_BASE);
#if IMAGEEDITOR_RIBBON
        idx += st->first_frame;
#endif
        timeline_draw_frame(idx, lparam);
      }
#if IMAGEEDITOR_RIBBON
      else if (wparam == ID_ANIM_EXPOSURE_SHEET && lparam) {
        toolbar_draw_item_t *draw = lparam;
        canvas_doc_t *doc = tl_doc();
        char number[32], a[16], b[16];
        int count = doc && doc->anim ? doc->anim->frame_count : 0;
        ui_format_number(count ? doc->anim->active_frame + 1 : 0, 0, a, sizeof(a));
        ui_format_number(count, 0, b, sizeof(b));
        snprintf(number, sizeof(number), ui_tr("%s/%s"), a, b);
        theme_draw(THEME_PART_TOOLBAR_BUTTON, draw->rect, draw->state);
        irect16_t label = rect_center(draw->rect, text_strwidth("Text", number), text_char_height("Text"));
        draw_text("Text", number, label.x, label.y, theme_foreground(THEME_PART_TOOLBAR_BUTTON, draw->state));
      }
#endif
      return true;
    case evCommand:
      if (HIWORD(wparam) == btnClicked) {
        uint32_t ident = LOWORD(wparam);
        if (ident >= FRAME_ITEM_BASE) {
          int target = (int)(ident - FRAME_ITEM_BASE);
#if IMAGEEDITOR_RIBBON
          target += st->first_frame;
#endif
          return timeline_select_frame(win, st, target);
        }
        handle_menu_command(ident);
        return true;
      }
#if IMAGEEDITOR_RIBBON
      if (HIWORD(wparam) == sliderValueChanged && LOWORD(wparam) == FRAME_SCRUB_ID && lparam) {
        int target = (int)send_message(lparam, slGetPos, 0, NULL);
        return timeline_select_frame(win, st, target);
      }
#else
      if (HIWORD(wparam) == tbItemDrop && lparam) {
        toolbar_drop_item_t *drop = lparam;
        canvas_doc_t *doc = tl_doc();
        int from = (int)(drop->from_ident - FRAME_ITEM_BASE), to = (int)(drop->to_ident - FRAME_ITEM_BASE);
        if (!doc || !doc->anim || from < 0 || to < 0 || from >= doc->anim->frame_count || to >= doc->anim->frame_count) return false;
        cmd_frame_move(doc, from, to);
        return true;
      }
#endif
      return false;
    case evWheel: {
      int dx = (int16_t)LOWORD((uintptr_t)lparam), dy = (int16_t)HIWORD((uintptr_t)lparam);
      int delta = dx ? dx : -dy;
      if (!delta) return true;
#if IMAGEEDITOR_RIBBON
      canvas_doc_t *doc = tl_doc();
      if (doc && doc->anim && doc->anim->frame_count)
        timeline_select_frame(win, st, CLAMP(doc->anim->active_frame + (delta > 0 ? 1 : -1), 0, doc->anim->frame_count - 1));
#else
      st->first_frame += delta > 0 ? 1 : -1;
      timeline_layout(win, false);
      timeline_build_items(win);
#endif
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
#if IMAGEEDITOR_RIBBON
  // The hosted/rail layout keeps its existing compact frame controls.
  if (!g_app->ribbon_win) return NULL;
#endif
  if (g_app->timeline_win) return g_app->timeline_win;
  window_t *win = create_window("Frames", WINDOW_ALWAYSONTOP | WINDOW_NOTRAYBUTTON |
#if IMAGEEDITOR_RIBBON
    WINDOW_NOCLOSE | WINDOW_NODRAG |
#endif
    WINDOW_NORESIZE | WINDOW_NOTITLE | WINDOW_TOOLBAR,
    MAKERECT(0, 0, 500, TIMELINE_WIN_H), g_app->chrome_win, timeline_proc, g_app->hinstance, NULL);
  if (!win) return NULL;
  g_app->timeline_win = win;
#if IMAGEEDITOR_RIBBON
#ifdef AX_PLATFORM_TOUCH
  send_message(win, tbSetButtonSize, 44, NULL);
#endif
  if (win->parent) dock_window(win, DOCK_BOTTOM, DOCK_EDGE(DOCK_BOTTOM), DOCK_TOOLBAR | DOCK_NOFLOAT, 0, 0);
  show_window(win, true);
#else
  if (win->parent) dock_window(win, DOCK_BOTTOM,
                              DOCK_EDGE(DOCK_TOP) | DOCK_EDGE(DOCK_BOTTOM), DOCK_TOOLBAR, 0, 0);
  show_window(win, tl_doc() && tl_doc()->anim && tl_doc()->anim->frame_count > 1);
#endif
  timeline_toolbar_sync();
  return win;
}

void timeline_toolbar_sync(void) {
#if IMAGEEDITOR_RIBBON
  imageeditor_sync_frame_controls();
#endif
  if (!g_app || !g_app->timeline_win) return;
  window_t *win = g_app->timeline_win;
  timeline_layout(win, true);
  timeline_build_items(win);
}

void timeline_win_refresh(void) {
  timeline_toolbar_sync();
  if (!g_app || !g_app->timeline_win) return;
  timeline_state_t *st = g_app->timeline_win->userdata;
  canvas_doc_t *doc = tl_doc();
  int count = doc && doc->anim ? doc->anim->frame_count : 0;
#if !IMAGEEDITOR_RIBBON
  if (st && count > 1 && (st->last_doc != doc || st->last_count <= 1))
    show_window(g_app->timeline_win, true);
#endif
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
