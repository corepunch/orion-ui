#include <stdio.h>
#include <limits.h>
#include <math.h>
#include "user.h"
#include "messages.h"
#include "draw.h"
#include "theme.h"
#include "animation.h"
#include <platform/platform.h>


// ── Overlay scrollbar constants ───────────────────────────────────────────────
// Visual thumb is 6 px wide; hit zone is 16 px so the target is always
// reachable even though the gutter is invisible.
#define SB_OVERLAY_THUMB_W   6
#define SB_OVERLAY_HIT_W    16
// Thumb auto-hides after this many milliseconds of no activity.
#define SB_OVERLAY_HIDE_MS  1500

// ── Helpers ───────────────────────────────────────────────────────────────────

static int ui_sb_max_pos(win_sb_t const *sb) {
  return MAX(sb->min_val, sb->max_val - sb->page);
}

static int ui_sb_clamp_range(win_sb_t const *sb, int pos) {
  int max_pos = sb->max_val - sb->page;
  if (max_pos < sb->min_val) max_pos = sb->min_val;
  if (pos < sb->min_val) return sb->min_val;
  if (pos > max_pos)     return max_pos;
  return pos;
}

static int ui_sb_thumb_len(win_sb_t const *sb, int track) {
  int range = sb->max_val - sb->min_val;
  if (range <= 0 || sb->page >= range) return track;
  int tl = track * sb->page / range;
  return tl < 8 ? 8 : tl;
}

static int ui_sb_thumb_off(win_sb_t const *sb, int track, int tl) {
  int travel = sb->max_val - sb->min_val - sb->page;
  if (travel <= 0) return 0;
  int tt = track - tl;
  if (tt <= 0) return 0;
  return CLAMP((sb->pos - sb->min_val) * tt / travel, 0, tt);
}

// ── Overlay reveal / hide ─────────────────────────────────────────────────────

// Reveal the overlay thumb and (re)start the auto-hide timer.
// Safe to call repeatedly — cancels any pending timer before starting a new one.
static void sb_overlay_reveal(window_t *win, win_sb_t *sb) {
  bool was_visible = sb->overlay_visible;
  sb->overlay_visible = true;
  // Cancel previous timer if any.
  if (sb->hide_timer_id) {
    axCancelTimer(sb->hide_timer_id);
    sb->hide_timer_id = 0;
  }
  sb->hide_timer_id = axSetTimer(win, SB_OVERLAY_HIDE_MS, NULL, false);
  if (!was_visible)
    invalidate_window(win);
}

// Hide the overlay thumb for a single bar and clear the timer handle.
static void sb_overlay_hide(window_t *win, win_sb_t *sb) {
  sb->overlay_visible = false;
  sb->hide_timer_id   = 0;
  invalidate_window(win);
}

// ── set_scroll_info helpers ───────────────────────────────────────────────────

static void set_scroll_info_one(win_sb_t *sb, scroll_info_t const *info) {
  if (info->fMask & SIF_RANGE) {
    sb->min_val = info->nMin;
    sb->max_val = info->nMax;
  }
  if (info->fMask & SIF_PAGE) {
    sb->page = info->nPage;
  }
  // A rubber-banding position stays where the pan or spring put it.
  if (info->fMask & SIF_POS) {
    sb->pos = sb->rubber ? info->nPos : ui_sb_clamp_range(sb, info->nPos);
  }
  if ((info->fMask & (SIF_RANGE | SIF_PAGE)) && !sb->rubber) {
    sb->pos = ui_sb_clamp_range(sb, sb->pos);
  }
  if (sb->visible_mode == SB_VIS_HIDE) {
    sb->visible = false;
  } else if (sb->visible_mode == SB_VIS_SHOW) {
    sb->visible = true;
  } else {
    bool should_show = (sb->page < sb->max_val - sb->min_val);
    sb->visible = should_show;
  }
  if (sb->visible && !sb->enabled) {
    sb->enabled = true;
  }
}

void set_scroll_info(window_t *win, int bar, scroll_info_t const *info, bool redraw) {
  if (!win || !info) return;
  if (bar == SB_VERT) {
    set_scroll_info_one(&win->vscroll, info);
  } else if (bar == SB_HORZ) {
    set_scroll_info_one(&win->hscroll, info);
  } else {
    set_scroll_info_one(&win->hscroll, info);
    set_scroll_info_one(&win->vscroll, info);
  }
  if (redraw) invalidate_window(win);
}

void get_scroll_info(window_t *win, int bar, scroll_info_t *info) {
  if (!win || !info) return;
  if (bar == SB_BOTH) bar = SB_HORZ;
  win_sb_t *sb = (bar == SB_VERT) ? &win->vscroll : &win->hscroll;
  if (info->fMask & SIF_RANGE) {
    info->nMin = sb->min_val;
    info->nMax = sb->max_val;
  }
  if (info->fMask & SIF_PAGE) info->nPage = sb->page;
  if (info->fMask & SIF_POS)  info->nPos  = sb->pos;
}

static void scroll_publish_content(window_t *win, int width, int height, int x, int y, irect16_t inset, bool measure) {
  if (!win || width < 0 || height < 0) {
    fprintf(stderr, "[sb] invalid content win=%u size=%dx%d\n", win ? win->id : 0, width, height);
    fflush(stderr);
    return;
  }
  irect16_t before = get_client_rect(win);
  win_sb_t bars[] = {win->hscroll, win->vscroll};
  int extent[] = {width, height}, position[] = {x, y};
  bool allowed[] = {(win->flags & WINDOW_HSCROLL) != 0, (win->flags & WINDOW_VSCROLL) != 0};
  int available[] = {MAX(0, win->frame.w - inset.x - inset.w),
                     MAX(0, win->frame.h - titlebar_height(win) - statusbar_height(win) - inset.y - inset.h)};
  int strip = ui_flag("Scrollbar", "--overlay") ? 0 : ui_px("Scrollbar", "width");
  int gutter[] = {(win->flags & WINDOW_STATUSBAR) ? 0 : strip, strip};
  for (int axis = 0; axis < 2; axis++)
    bars[axis].visible = allowed[axis] && bars[axis].visible_mode == SB_VIS_SHOW;
  // Start without automatic gutters, then converge as either bar can reduce
  // the other axis's page. Both states are committed before notifying layout.
  for (int pass = 0; pass < 3; pass++) {
    bool visible[] = {bars[0].visible, bars[1].visible};
    int page[] = {MAX(0, available[0] - (visible[1] ? gutter[1] : 0)),
                  MAX(0, available[1] - (visible[0] ? gutter[0] : 0))};
    if (measure) {
      window_scroll_content_t *content = &win->scroll_content;
      irect16_t pad = content->padding;
      layout_measure_t m = {MAX(0, page[0] - pad.x - pad.w), MAX(0, page[1] - pad.y - pad.h),
                            content->width, content->height};
      if (send_message(win, evMeasureScrollContent, 0, &m)) {
        if (m.desired_w < 0 || m.desired_h < 0 ||
            m.desired_w > INT_MAX - pad.x - pad.w || m.desired_h > INT_MAX - pad.y - pad.h) {
          fprintf(stderr, "[sb] invalid measured content win=%u size=%dx%d\n", win->id, m.desired_w, m.desired_h);
          fflush(stderr);
          return;
        }
        content->width = m.desired_w; content->height = m.desired_h;
        extent[0] = m.desired_w ? m.desired_w + pad.x + pad.w : 0;
        extent[1] = m.desired_h ? m.desired_h + pad.y + pad.h : 0;
      }
    }
    for (int axis = 0; axis < 2; axis++) {
      scroll_info_t info = {.fMask = SIF_ALL, .nMax = extent[axis], .nPage = page[axis], .nPos = position[axis]};
      set_scroll_info_one(&bars[axis], &info);
      bars[axis].visible &= allowed[axis];
      bars[axis].enabled = bars[axis].page < extent[axis];
    }
  }
  win->hscroll = bars[0];
  win->vscroll = bars[1];
  irect16_t after = get_client_rect(win);
  if (before.w != after.w || before.h != after.h)
    send_message(win, evResize, 0, NULL);
  invalidate_window(win);
}

void set_scroll_content(window_t *win, int width, int height, int x, int y) {
  scroll_publish_content(win, width, height, x, y, (irect16_t){0}, false);
}

// The width the vertical bar takes from the content while it shows; an overlay bar takes none.
int window_scroll_gutter_width(const window_t *win) {
  return win && win->vscroll.visible && !ui_flag("Scrollbar", "--overlay") ? ui_px("Scrollbar", "width") : 0;
}

irect16_t window_scroll_viewport(const window_t *win) {
  return rect_inset_edges(get_client_rect(win), win->scroll_content.viewport_inset);
}

irect16_t window_scroll_content_rect(const window_t *win) {
  irect16_t rect = rect_inset_edges(window_scroll_viewport(win), win->scroll_content.padding);
  if (win->scroll_content.width) rect.w = win->scroll_content.width;
  rect.h = win->scroll_content.height;
  return rect;
}

irect16_t window_scroll_rect_to_client(const window_t *win, irect16_t rect) {
  return rect_offset(rect, -win->hscroll.pos, -win->vscroll.pos);
}

irect16_t window_scroll_rect_from_client(const window_t *win, irect16_t rect) {
  return rect_offset(rect, win->hscroll.pos, win->vscroll.pos);
}

void window_sync_scroll_content(window_t *win) {
  if (!win || !win->scroll_content.enabled) return;
  window_scroll_content_t *content = &win->scroll_content;
  irect16_t pad = content->padding;
  int width = content->width ? content->width + pad.x + pad.w : 0;
  int height = content->height ? content->height + pad.y + pad.h : 0;
  scroll_publish_content(win, width, height, win->hscroll.pos, win->vscroll.pos, content->viewport_inset, true);
}

void window_set_scroll_content(window_t *win, int width, int height,
                               irect16_t padding, irect16_t viewport_inset) {
  if (!win || width < 0 || height < 0 || padding.x < 0 || padding.y < 0 || padding.w < 0 || padding.h < 0 ||
      viewport_inset.x < 0 || viewport_inset.y < 0 || viewport_inset.w < 0 || viewport_inset.h < 0 ||
      width > INT_MAX - padding.x - padding.w || height > INT_MAX - padding.y - padding.h) {
    fprintf(stderr, "[sb] invalid managed content win=%u size=%dx%d padding=%d,%d,%d,%d inset=%d,%d,%d,%d\n",
            win ? win->id : 0, width, height, padding.x, padding.y, padding.w, padding.h,
            viewport_inset.x, viewport_inset.y, viewport_inset.w, viewport_inset.h);
    fflush(stderr);
    return;
  }
  win->scroll_content = (window_scroll_content_t){true, width, height, padding, viewport_inset};
  window_sync_scroll_content(win);
}

int get_scroll_pos(window_t *win, int bar) {
  if (!win) return 0;
  if (bar == SB_VERT) return win->vscroll.pos;
  return win->hscroll.pos;
}

void enable_scroll_bar(window_t *win, int bar, bool enable) {
  if (!win) return;
  if (bar == SB_HORZ || bar == SB_BOTH) win->hscroll.enabled = enable;
  if (bar == SB_VERT || bar == SB_BOTH) win->vscroll.enabled = enable;
  invalidate_window(win);
}

void set_scroll_bounce(window_t *win, int bar, bool bounce) {
  if (!win || (bar != SB_HORZ && bar != SB_VERT && bar != SB_BOTH)) {
    fprintf(stderr, "[sb] set_scroll_bounce rejected win=%u bar=%d\n", win ? win->id : 0, bar);
    fflush(stderr);
    return;
  }
  if (bar == SB_HORZ || bar == SB_BOTH) win->hscroll.bounce_mode = bounce ? 1 : -1;
  if (bar == SB_VERT || bar == SB_BOTH) win->vscroll.bounce_mode = bounce ? 1 : -1;
}

void show_scroll_bar(window_t *win, int bar, bool show) {
  if (!win) return;
  if (bar == SB_HORZ || bar == SB_BOTH) {
    win->hscroll.visible = show;
    win->hscroll.visible_mode = show ? SB_VIS_SHOW : SB_VIS_HIDE;
  }
  if (bar == SB_VERT || bar == SB_BOTH) {
    win->vscroll.visible = show;
    win->vscroll.visible_mode = show ? SB_VIS_SHOW : SB_VIS_HIDE;
  }
  invalidate_window(win);
}

void reset_scroll_bar_auto(window_t *win, int bar) {
  if (!win) return;
  if (bar == SB_HORZ || bar == SB_BOTH) win->hscroll.visible_mode = SB_VIS_AUTO;
  if (bar == SB_VERT || bar == SB_BOTH) win->vscroll.visible_mode = SB_VIS_AUTO;
}

// ── Mouse coordinate helpers ──────────────────────────────────────────────────

static int sb_mouse_axis_coord(uint32_t wparam, bool vertical) {
  return vertical ? (int16_t)HIWORD(wparam) : (int16_t)LOWORD(wparam);
}

static int sb_mouse_axis_delta(void *lparam, bool vertical) {
  uint32_t delta = (uint32_t)(uintptr_t)lparam;
  return vertical ? (int16_t)HIWORD(delta) : (int16_t)LOWORD(delta);
}

// ── Scroll helpers ────────────────────────────────────────────────────────────

// Moves to new_pos, which lies past the range only while rubber-banding.
// Returns true if the position changed. In overlay mode, also reveals the
// thumb and restarts the hide timer.
static bool sb_move(window_t *win, win_sb_t *sb, uint32_t scroll_msg, int new_pos) {
  sb->rubber = new_pos != ui_sb_clamp_range(sb, new_pos);
  if (new_pos == sb->pos) return false;
  sb->pos = new_pos;
  send_message(win, scroll_msg, (uint32_t)new_pos, NULL);
  invalidate_window(win);
  if (ui_flag("Scrollbar", "--overlay"))
    sb_overlay_reveal(win, sb);
  // a. Scroll under stationary pointer: re-evaluate hover after content moves
  // under a stationary cursor.  Synthesise an evMouseMove at the last known
  // pointer position so the window proc can update item-level hover state.
  {
    int sx = g_ui_runtime.last_mouse_sx;
    int sy = g_ui_runtime.last_mouse_sy;
    int abs_x = win->parent ? window_screen_x(win) : win->frame.x;
    int abs_y = win->parent ? window_screen_y(win)
                            : (win->frame.y + titlebar_height(win));
    int lx = sx - abs_x + (int)win->hscroll.pos;
    int ly = sy - abs_y + (int)win->vscroll.pos;
    if (lx >= 0 && lx < win->frame.w && ly >= 0)
      send_message(win, evMouseMove, MAKEDWORD((uint16_t)lx, (uint16_t)ly), NULL);
  }
  return true;
}

static bool sb_try_scroll(window_t *win, win_sb_t *sb, uint32_t scroll_msg, int new_pos) {
  return sb_move(win, sb, scroll_msg, ui_sb_clamp_range(sb, new_pos));
}

void window_ensure_rect_visible(window_t *win, irect16_t rect, int bar) {
  if (!win || !win->scroll_content.enabled || rect.w < 0 || rect.h < 0 ||
      (bar != SB_HORZ && bar != SB_VERT && bar != SB_BOTH)) {
    fprintf(stderr, "[sb] invalid reveal win=%u rect=%d,%d,%d,%d bar=%d\n",
            win ? win->id : 0, rect.x, rect.y, rect.w, rect.h, bar);
    fflush(stderr);
    return;
  }
  irect16_t visible = rect_inset_edges(window_scroll_viewport(win), win->scroll_content.padding);
  int start[] = {rect.x, rect.y}, length[] = {rect.w, rect.h};
  int origin[] = {visible.x, visible.y}, page[] = {visible.w, visible.h};
  win_sb_t *bars[] = {&win->hscroll, &win->vscroll};
  int flags[] = {WINDOW_HSCROLL, WINDOW_VSCROLL};
  uint32_t messages[] = {evHScroll, evVScroll};
  for (int axis = 0; axis < 2; axis++) {
    if (!(win->flags & flags[axis]) || (bar != SB_BOTH && bar != axis)) continue;
    int pos = bars[axis]->pos;
    int top = start[axis] - origin[axis], bottom = top + length[axis];
    if (top < pos || length[axis] > page[axis]) pos = top;
    else if (bottom > pos + page[axis]) pos = bottom - page[axis];
    sb_try_scroll(win, bars[axis], messages[axis], pos);
  }
}

// ── Classic drag helpers ──────────────────────────────────────────────────────

static void sb_handle_drag_move(window_t *win, win_sb_t *sb, uint32_t scroll_msg,
                                 int mouse_delta, int track) {
  sb->drag_mouse += mouse_delta;
  int eff_track = track - 2 * ui_px("Scrollbar", "width");
  int track_len  = (eff_track > 0 ? eff_track : track);
  int pos_eff    = sb->drag_mouse;
  int tl         = ui_sb_thumb_len(sb, track_len);
  int tp         = track_len - tl;
  int tr         = sb->max_val - sb->min_val - sb->page;
  if (tp > 0 && tr > 0) {
    sb_try_scroll(win, sb, scroll_msg,
                  sb->drag_start_pos + (pos_eff - sb->drag_start_mouse) * tr / tp);
  }
}

static void sb_handle_track_click(window_t *win, win_sb_t *sb, uint32_t scroll_msg,
                                   int pos, int track) {
  if (track >= 2 * ui_px("Scrollbar", "width")) {
    if (pos < ui_px("Scrollbar", "width")) {
      sb_try_scroll(win, sb, scroll_msg, sb->pos - SB_ARROW_STEP);
      return;
    }
    if (pos >= track - ui_px("Scrollbar", "width")) {
      sb_try_scroll(win, sb, scroll_msg, sb->pos + SB_ARROW_STEP);
      return;
    }
    int eff_track = track - 2 * ui_px("Scrollbar", "width");
    int pos_eff   = pos - ui_px("Scrollbar", "width");
    if (eff_track > 0) {
      int tl = ui_sb_thumb_len(sb, eff_track);
      int to = ui_sb_thumb_off(sb, eff_track, tl);
      if (pos_eff >= to && pos_eff < to + tl) {
        sb->dragging         = true;
        sb->drag_start_mouse = pos_eff;
        sb->drag_mouse       = pos_eff;
        sb->drag_start_pos   = sb->pos;
        set_capture(win);
      } else {
        sb_try_scroll(win, sb, scroll_msg,
                      sb->pos + (pos_eff < to ? -sb->page : sb->page));
      }
    }
  } else {
    int tl = ui_sb_thumb_len(sb, track);
    int to = ui_sb_thumb_off(sb, track, tl);
    if (pos >= to && pos < to + tl) {
      sb->dragging         = true;
      sb->drag_start_mouse = pos;
      sb->drag_mouse       = pos;
      sb->drag_start_pos   = sb->pos;
      set_capture(win);
    } else {
      sb_try_scroll(win, sb, scroll_msg,
                    sb->pos + (pos < to ? -sb->page : sb->page));
    }
  }
}

// ── Overlay drag helpers ──────────────────────────────────────────────────────

// Begin or page-scroll in overlay mode.  track is the full content extent
// along the scroll axis (no gutter deduction, no arrow buttons).
static void sb_handle_track_click_overlay(window_t *win, win_sb_t *sb,
                                          uint32_t scroll_msg, int pos, int track) {
  int tl = ui_sb_thumb_len(sb, track);
  int to = ui_sb_thumb_off(sb, track, tl);
  if (pos >= to && pos < to + tl) {
    // Begin thumb drag.
    sb->dragging         = true;
    sb->drag_start_mouse = pos;
    sb->drag_mouse       = pos;
    sb->drag_start_pos   = sb->pos;
    set_capture(win);
  } else {
    sb_try_scroll(win, sb, scroll_msg,
                  sb->pos + (pos < to ? -sb->page : sb->page));
  }
}

// Update scroll position while dragging an overlay thumb.
// track is the full content extent (no arrow deduction).
static void sb_handle_drag_move_overlay(window_t *win, win_sb_t *sb,
                                        uint32_t scroll_msg,
                                        int mouse_delta, int track) {
  sb->drag_mouse += mouse_delta;
  int tl = ui_sb_thumb_len(sb, track);
  int tp = track - tl;
  int tr = sb->max_val - sb->min_val - sb->page;
  if (tp > 0 && tr > 0) {
    sb_try_scroll(win, sb, scroll_msg,
                  sb->drag_start_pos +
                  (sb->drag_mouse - sb->drag_start_mouse) * tr / tp);
  }
}

// ── Public API ────────────────────────────────────────────────────────────────

bool scrollbar_handle_builtin_mouse(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  bool has_h = (win->flags & WINDOW_HSCROLL) && win->hscroll.visible;
  bool has_v = (win->flags & WINDOW_VSCROLL) && win->vscroll.visible;

  int t = titlebar_height(win);
  int s = statusbar_height(win);
  int content_h = win->frame.h - t - s;

  bool h_merged = has_h && (win->flags & WINDOW_STATUSBAR);

  bool overlay = ui_flag("Scrollbar", "--overlay");

  if (overlay) {
    // ── Overlay mode ──────────────────────────────────────────────────────────
    //
    // In overlay mode the scrollbar gutter has zero reserved width/height; the
    // thumb is drawn over the content.  Hit-testing uses a 16 px zone at the
    // content edge regardless of the 6 px visual thumb.

    // Convert mouse coords from content-space back to window-space.
    int cx = sb_mouse_axis_coord(wparam, false) - (int)win->hscroll.pos;
    int cy = sb_mouse_axis_coord(wparam, true)  - (int)win->vscroll.pos;

    if (msg == evMouseMove || msg == evLeftButtonUp) {
      // Drag continuation / release.
      if (win->hscroll.dragging) {
        int mouse_delta = sb_mouse_axis_delta(lparam, false);
        if (msg == evMouseMove) {
          sb_handle_drag_move_overlay(win, &win->hscroll, evHScroll,
                                      mouse_delta, win->frame.w);
        } else {
          win->hscroll.dragging = false;
          set_capture(NULL);
          // Restart hide timer after drag release.
          sb_overlay_reveal(win, &win->hscroll);
        }
        return true;
      }
      if (win->vscroll.dragging) {
        int mouse_delta = sb_mouse_axis_delta(lparam, true);
        if (msg == evMouseMove) {
          sb_handle_drag_move_overlay(win, &win->vscroll, evVScroll,
                                      mouse_delta, content_h);
        } else {
          win->vscroll.dragging = false;
          set_capture(NULL);
          sb_overlay_reveal(win, &win->vscroll);
        }
        return true;
      }

      if (msg == evMouseMove) {
        // Reveal bars when the pointer is within the hit zone at the edge.
        if (has_v && cx >= win->frame.w - SB_OVERLAY_HIT_W &&
            cy >= 0 && cy < content_h)
          sb_overlay_reveal(win, &win->vscroll);
        if (has_h && !h_merged &&
            cy >= content_h - SB_OVERLAY_HIT_W &&
            cx >= 0 && cx < win->frame.w)
          sb_overlay_reveal(win, &win->hscroll);
      }
      // Don't consume mouse-move/up — content should still receive them.
      return false;
    }

    if (msg != evLeftButtonDown && msg != evLeftButtonDoubleClick) return false;
    if (!has_h && !has_v) return false;

    // Hit-test using the 16 px zone at the window edge.
    if (has_v && cx >= win->frame.w - SB_OVERLAY_HIT_W && cx < win->frame.w &&
        cy >= 0 && cy < content_h) {
      if (!win->vscroll.enabled) return true;
      sb_overlay_reveal(win, &win->vscroll);
      sb_handle_track_click_overlay(win, &win->vscroll, evVScroll, cy, content_h);
      return true;
    }
    if (has_h && !h_merged &&
        cy >= content_h - SB_OVERLAY_HIT_W && cy < content_h &&
        cx >= 0 && cx < win->frame.w) {
      if (!win->hscroll.enabled) return true;
      sb_overlay_reveal(win, &win->hscroll);
      sb_handle_track_click_overlay(win, &win->hscroll, evHScroll, cx, win->frame.w);
      return true;
    }
    return false;

  } else {
    // ── Classic (reserved-gutter) mode ────────────────────────────────────────

    int h_x_min   = h_merged ? SB_STATUS_SPLIT_X(win->frame.w) : 0;
    int h_y_min   = h_merged ? content_h : content_h - ui_px("Scrollbar", "width");
    int h_y_max   = h_merged ? content_h + STATUSBAR_HEIGHT : content_h;
    int h_track   = (win->frame.w - h_x_min) -
                    (h_merged ? ui_px("Scrollbar", "width") : (has_v ? ui_px("Scrollbar", "width") : 0));
    int v_track = content_h - (has_h && !h_merged ? ui_px("Scrollbar", "width") : 0);

    if (msg == evMouseMove || msg == evLeftButtonUp) {
      if (win->hscroll.dragging) {
        int mouse_delta = sb_mouse_axis_delta(lparam, false);
        if (msg == evMouseMove)
          sb_handle_drag_move(win, &win->hscroll, evHScroll, mouse_delta, h_track);
        else {
          win->hscroll.dragging = false;
          set_capture(NULL);
        }
        return true;
      }
      if (win->vscroll.dragging) {
        int mouse_delta = sb_mouse_axis_delta(lparam, true);
        if (msg == evMouseMove)
          sb_handle_drag_move(win, &win->vscroll, evVScroll, mouse_delta, v_track);
        else {
          win->vscroll.dragging = false;
          set_capture(NULL);
        }
        return true;
      }
      return false;
    }

    if (msg != evLeftButtonDown && msg != evLeftButtonDoubleClick) return false;
    if (!has_h && !has_v) return false;

    // Mouse messages are delivered to window procedures in content space, but
    // built-in scrollbars live in the fixed viewport/non-client area. Convert
    // back before hit-testing so scrolling the client does not move the
    // scrollbar's clickable strip over the content.
    int cx = sb_mouse_axis_coord(wparam, false) - (int)win->hscroll.pos;
    int cy = sb_mouse_axis_coord(wparam, true) - (int)win->vscroll.pos;

    if (has_h && cy >= h_y_min && cy < h_y_max && cx >= h_x_min && cx < win->frame.w) {
      if (!win->hscroll.enabled) return true;
      int lx = cx - h_x_min;
      if (lx >= h_track) return true;
      sb_handle_track_click(win, &win->hscroll, evHScroll, lx, h_track);
      return true;
    }

    if (has_v && cx >= win->frame.w - ui_px("Scrollbar", "width") && cx < win->frame.w &&
        cy >= 0 && cy < content_h) {
      if (!win->vscroll.enabled) return true;
      if (cy >= v_track) return true;
      sb_handle_track_click(win, &win->vscroll, evVScroll, cy, v_track);
      return true;
    }

    return false;
  }
}

// Called from message.c on evTimer for windows that have built-in scrollbars.
// Checks whether the timer ID matches a pending overlay-hide timer and, if so,
// hides the corresponding thumb.  Does NOT consume the event (the window proc
// may also have timers of its own).
// ── Touch momentum ────────────────────────────────────────────────────────────

static bool sb_available(window_t *win, win_sb_t *sb, uint32_t flag) {
  return (win->flags & flag) && (sb->visible || sb->visible_mode == SB_VIS_HIDE) && sb->enabled && sb->max_val - sb->page > sb->min_val;
}

// A touch pan moves the axis: it has room to scroll, or it rubber-bands.
static bool sb_pannable(window_t *win, win_sb_t *sb, uint32_t flag) {
  return sb_available(win, sb, flag) || ((win->flags & flag) && sb->bounce_mode > 0);
}

bool scrollbar_can_scroll(window_t *win) {
  return win && (sb_available(win, &win->hscroll, WINDOW_HSCROLL) || sb_available(win, &win->vscroll, WINDOW_VSCROLL));
}

bool scrollbar_can_pan(window_t *win) {
  return win && (sb_pannable(win, &win->hscroll, WINDOW_HSCROLL) || sb_pannable(win, &win->vscroll, WINDOW_VSCROLL));
}

// The content shown for a finger offset past the end, and its inverse.
static float sb_rubber(float excess, float page) {
  if (page <= 0) return 0;
  return copysignf((1 - 1 / (fabsf(excess) * BOUNCE_RESISTANCE / page + 1)) * page, excess);
}

static float sb_unrubber(float shown, float page) {
  if (page <= 1) return 0;
  float a = MIN(fabsf(shown), page - 1);
  return copysignf(a * page / ((page - a) * BOUNCE_RESISTANCE), shown);
}

// One global momentum record: only one touch fling or pan gesture is live at a time.
// An axis either coasts (velocity) or springs back to an end (spring), where its
// offset from the end follows (from + (speed + k * from) * t) * e^(-k * t).
static struct {
  window_t *win;
  uint32_t win_id, time;
  float pos[2], velocity[2];
  bool spring[2];
  float edge[2], from[2], speed[2], elapsed[2];
} g_fling;
static struct {
  uint32_t win_id, time, velocity_time;
  bool active[2];
  float finger[2], velocity[2], travel[2];
} g_pan;

static void fling_cancel(void) {
  memset(&g_fling, 0, sizeof(g_fling));
}

bool scrollbar_is_flinging(const window_t *win) {
  return win && g_fling.win == win && g_fling.win_id == win->id;
}

bool scrollbar_stop_fling(window_t *win) {
  if (!scrollbar_is_flinging(win)) return false;
  fling_cancel();
  return true;
}

static void fling_finish(void) {
  window_t *win = g_fling.win;
  uint32_t id = g_fling.win_id;
  fling_cancel();
  if (!win || !is_window(win) || win->id != id) return;
  if (win->hscroll.rubber) sb_try_scroll(win, &win->hscroll, evHScroll, win->hscroll.pos);
  if (win->vscroll.rubber) sb_try_scroll(win, &win->vscroll, evVScroll, win->vscroll.pos);
}

static void fling_spring(int axis, float edge, float pos, float speed) {
  g_fling.spring[axis] = true;
  g_fling.edge[axis] = edge;
  g_fling.from[axis] = pos - edge;
  g_fling.speed[axis] = speed;
  g_fling.elapsed[axis] = 0;
}

void scrollbar_fling(window_t *win, float vx, float vy) {
  if (!win || !isfinite(vx) || !isfinite(vy)) {
    fprintf(stderr, "[sb] fling rejected win=%u vx=%f vy=%f\n", win ? win->id : 0, vx, vy);
    fflush(stderr);
    return;
  }
  if (scrollbar_is_flinging(win)) fling_cancel();
  else fling_finish();
  win_sb_t *axes[] = {&win->hscroll, &win->vscroll};
  const uint32_t flags[] = {WINDOW_HSCROLL, WINDOW_VSCROLL};
  const float velocity[] = {vx, vy};
  bool any = false;
  for (int axis = 0; axis < 2; axis++) {
    win_sb_t *sb = axes[axis];
    if (!sb_pannable(win, sb, flags[axis])) continue;
    if (sb->rubber) fling_spring(axis, (float)ui_sb_clamp_range(sb, sb->pos), (float)sb->pos, velocity[axis]);
    else if (fabsf(velocity[axis]) >= FLING_START_SPEED) g_fling.velocity[axis] = velocity[axis];
    else continue;
    g_fling.pos[axis] = (float)sb->pos;
    any = true;
  }
  if (!any) return;
  g_fling.win = win;
  g_fling.win_id = win->id;
  g_fling.time = ui_animation_time();
  request_animate(win);
}

// Advances a spring by dt; returns false once it rests at its end.
static bool fling_spring_step(int axis, float dt) {
  float k = BOUNCE_SPRING_RATE, t = g_fling.elapsed[axis] += dt;
  float a = g_fling.from[axis], b = g_fling.speed[axis] + k * a, decay = expf(-k * t);
  float offset = (a + b * t) * decay, speed = (b - k * (a + b * t)) * decay;
  g_fling.pos[axis] = g_fling.edge[axis] + offset;
  return fabsf(offset) >= 0.5f || fabsf(speed) >= FLING_MIN_SPEED;
}

bool scrollbar_animation_step(window_t *win) {
  if (!scrollbar_is_flinging(win)) return false;
  uint32_t now = ui_animation_time();
  float dt = (float)(now - g_fling.time);
  g_fling.time = now;
  float rate = logf(FLING_DECAY), decay = expf(rate * dt);
  float travel = expm1f(rate * dt) / rate;
  win_sb_t *axes[] = {&win->hscroll, &win->vscroll};
  const uint32_t flags[] = {WINDOW_HSCROLL, WINDOW_VSCROLL};
  const uint32_t messages[] = {evHScroll, evVScroll};
  bool live = false;
  for (int axis = 0; axis < 2; axis++) {
    win_sb_t *sb = axes[axis];
    if (g_fling.velocity[axis] == 0 && !g_fling.spring[axis]) continue;
    if (!sb_pannable(win, sb, flags[axis])) {
      g_fling.velocity[axis] = 0;
      g_fling.spring[axis] = false;
      if (sb->rubber) sb_try_scroll(win, sb, messages[axis], sb->pos);
      continue;
    }
    if (g_fling.spring[axis]) {
      if (fling_spring_step(axis, dt)) { sb_move(win, sb, messages[axis], (int)lroundf(g_fling.pos[axis])); live = true; }
      else { g_fling.spring[axis] = false; sb_try_scroll(win, sb, messages[axis], (int)g_fling.edge[axis]); }
      continue;
    }
    float lo = (float)sb->min_val, hi = (float)ui_sb_max_pos(sb);
    float speed = g_fling.velocity[axis];
    float pos = g_fling.pos[axis] + speed * travel;
    g_fling.velocity[axis] *= decay;
    if ((pos < lo || pos > hi) && sb->bounce_mode >= 0) {
      float edge = CLAMP(pos, lo, hi);
      float hit = log1pf((edge - g_fling.pos[axis]) * rate / speed) / rate;
      fling_spring(axis, edge, edge, speed * expf(rate * hit));
      g_fling.velocity[axis] = 0;
      live |= fling_spring_step(axis, MAX(0, dt - hit));
      sb_move(win, sb, messages[axis], (int)lroundf(g_fling.pos[axis]));
      continue;
    }
    g_fling.pos[axis] = CLAMP(pos, lo, hi);
    sb_try_scroll(win, sb, messages[axis], (int)lroundf(g_fling.pos[axis]));
    if (g_fling.pos[axis] != pos || fabsf(g_fling.velocity[axis]) < FLING_MIN_SPEED) g_fling.velocity[axis] = 0;
    else live = true;
  }
  if (live) request_animate(win);
  else fling_cancel();
  return true;
}

void scrollbar_handle_builtin_timer(window_t *win, uint32_t timer_id) {
  if (!timer_id) return;
  if ((win->flags & WINDOW_HSCROLL) && win->hscroll.hide_timer_id == timer_id) {
    sb_overlay_hide(win, &win->hscroll);
    return;
  }
  if ((win->flags & WINDOW_VSCROLL) && win->vscroll.hide_timer_id == timer_id) {
    sb_overlay_hide(win, &win->vscroll);
  }
}

void scrollbar_handle_builtin_wheel(window_t *win, void *lparam) {
  if (!win) return;
  scrollbar_stop_fling(win);
  // A wheel ends any rubber band at once.
  if (win->hscroll.rubber) sb_try_scroll(win, &win->hscroll, evHScroll, win->hscroll.pos);
  if (win->vscroll.rubber) sb_try_scroll(win, &win->vscroll, evVScroll, win->vscroll.pos);
  // sb_try_scroll already calls sb_overlay_reveal in overlay mode when the
  // position changes, so no additional reveal call is needed here.
  if ((win->flags & WINDOW_HSCROLL) && win->hscroll.visible && win->hscroll.enabled) {
    int delta = (int16_t)LOWORD((uintptr_t)lparam);
    sb_try_scroll(win, &win->hscroll, evHScroll, win->hscroll.pos + delta);
  }
  if ((win->flags & WINDOW_VSCROLL) && win->vscroll.visible && win->vscroll.enabled) {
    int delta = -(int16_t)HIWORD((uintptr_t)lparam);
    sb_try_scroll(win, &win->vscroll, evVScroll, win->vscroll.pos + delta);
  }
}

bool scrollbar_handle_builtin_gesture(window_t *win, const ax_gesture_t *gesture) {
  if (!win) return false;
  if (!gesture || gesture->phase > AX_GESTURE_CANCEL || !isfinite(gesture->x) ||
      !isfinite(gesture->y) || !isfinite(gesture->previous_x) || !isfinite(gesture->previous_y) ||
      !isfinite(gesture->scale) || gesture->scale <= 0 || !isfinite(gesture->rotation)) {
    fprintf(stderr, "[sb] invalid gesture win=%u phase=%u\n", win->id, gesture ? gesture->phase : UINT32_MAX);
    fflush(stderr);
    return false;
  }
  win_sb_t *axes[] = {&win->hscroll, &win->vscroll};
  const uint32_t flags[] = {WINDOW_HSCROLL, WINDOW_VSCROLL};
  const uint32_t messages[] = {evHScroll, evVScroll};
  const float deltas[] = {gesture->previous_x - gesture->x, gesture->previous_y - gesture->y};
  if (gesture->phase == AX_GESTURE_BEGIN) {
    if (!scrollbar_can_pan(win)) return false;
    if (!scrollbar_stop_fling(win)) fling_finish();
    memset(&g_pan, 0, sizeof(g_pan));
    g_pan.win_id = win->id;
    g_pan.time = g_pan.velocity_time = gesture->time;
  }
  if (g_pan.win_id != win->id) return false;
  bool handled = false, settle = false;
  float dt = gesture->time ? (float)(gesture->time - g_pan.velocity_time) : 0;
  for (int axis = 0; axis < 2; axis++) {
    win_sb_t *sb = axes[axis];
    bool available = sb_pannable(win, sb, flags[axis]);
    float lo = (float)sb->min_val, hi = (float)ui_sb_max_pos(sb);
    if (gesture->phase == AX_GESTURE_BEGIN) {
      g_pan.active[axis] = available;
      // The finger picks up a stretched band where it shows the content.
      float edge = CLAMP((float)sb->pos, lo, hi);
      g_pan.finger[axis] = edge + sb_unrubber((float)sb->pos - edge, (float)sb->page);
    }
    if (!g_pan.active[axis]) continue;
    handled = true;
    if (gesture->phase == AX_GESTURE_UPDATE && available) {
      float finger = g_pan.finger[axis] + deltas[axis];
      bool elastic = sb->bounce_mode > 0 || (sb->bounce_mode == 0 && gesture->time);
      if (!elastic) finger = CLAMP(finger, lo, hi);
      g_pan.finger[axis] = finger;
      float edge = CLAMP(finger, lo, hi);
      sb_move(win, sb, messages[axis], (int)lroundf(edge + sb_rubber(finger - edge, (float)sb->page)));
      g_pan.travel[axis] += deltas[axis];
      if (dt >= 8) {
        g_pan.velocity[axis] += (g_pan.travel[axis] / dt - g_pan.velocity[axis]) * MIN(dt / 50, 1);
        g_pan.travel[axis] = 0;
      }
    } else if (gesture->phase == AX_GESTURE_END || gesture->phase == AX_GESTURE_CANCEL) {
      g_pan.active[axis] = false;
      settle |= sb->rubber;
    }
  }
  if (gesture->phase == AX_GESTURE_UPDATE && gesture->time) {
    g_pan.time = gesture->time;
    if (dt >= 8) g_pan.velocity_time = gesture->time;
  }
  bool coast = handled && gesture->phase == AX_GESTURE_END && gesture->time && gesture->time - g_pan.time < 50;
  if (settle || coast) scrollbar_fling(win, coast ? g_pan.velocity[0] : 0, coast ? g_pan.velocity[1] : 0);
  return handled;
}

// ── Status-bar merged hscroll ─────────────────────────────────────────────────
// The shared status row retains its geometry in both themes. Each part is
// painted by the theme, using the same bounds as scrollbar hit-testing.

void scrollbar_draw_statusbar_merged_hscroll(window_t *win, irect16_t row, int split_x) {
  if (!win) return;
  win_sb_t *sb = &win->hscroll;
  irect16_t corner = rect_split_right(row, ui_px("Scrollbar", "width"));
  theme_draw(THEME_PART_SCROLLBAR_CORNER, corner, CTRL_NORMAL);

  int bw = row.w - split_x - ui_px("Scrollbar", "width");
  if (bw <= 0)
    return;

  int sx = row.x + split_x;
  theme_draw(THEME_PART_SCROLLBAR_TRACK, R(sx, row.y, bw, row.h), CTRL_NORMAL);
  if (bw >= 2 * ui_px("Scrollbar", "width")) {
    irect16_t left_arr  = {sx, row.y, ui_px("Scrollbar", "width"), row.h};
    irect16_t right_arr = {sx + bw - ui_px("Scrollbar", "width"), row.y, ui_px("Scrollbar", "width"), row.h};
    theme_draw(THEME_PART_SCROLLBAR_ARROW_LEFT, left_arr, sb->enabled ? CTRL_NORMAL : CTRL_DISABLED);
    theme_draw(THEME_PART_SCROLLBAR_ARROW_RIGHT, right_arr, sb->enabled ? CTRL_NORMAL : CTRL_DISABLED);
    int eff_track = bw - 2 * ui_px("Scrollbar", "width");
    if (eff_track > 0) {
      int tl = ui_sb_thumb_len(sb, eff_track);
      int to = ui_sb_thumb_off(sb, eff_track, tl);
      theme_draw(THEME_PART_SCROLLBAR_THUMB, R(left_arr.x + left_arr.w + to, row.y, tl, row.h), sb->enabled ? CTRL_NORMAL : CTRL_DISABLED);
    }
  } else {
    int tl = ui_sb_thumb_len(sb, bw);
    int to = ui_sb_thumb_off(sb, bw, tl);
    theme_draw(THEME_PART_SCROLLBAR_THUMB, R(sx + to, row.y, tl, row.h), sb->enabled ? CTRL_NORMAL : CTRL_DISABLED);
  }
}


// ── draw_builtin_scrollbars ───────────────────────────────────────────────────

void draw_builtin_scrollbars(window_t *win) {
  bool has_h = (win->flags & WINDOW_HSCROLL) && win->hscroll.visible;
  bool has_v = (win->flags & WINDOW_VSCROLL) && win->vscroll.visible;
  if (!has_h && !has_v) return;


  int t = titlebar_height(win);
  int s = statusbar_height(win);

  window_t *root = get_root_window(win);
  int root_t = titlebar_height(root);
  int base_x = window_screen_x(win) - root->frame.x;
  int base_y = window_screen_y(win) + t - (root->frame.y + root_t);
  int lift_x, lift_y;
  window_lift_offset(win, &lift_x, &lift_y);
  base_x += lift_x; base_y += lift_y;

  bool h_merged = has_h && (win->flags & WINDOW_STATUSBAR);
  int content_h = win->frame.h - t - s;

  if (ui_flag("Scrollbar", "--overlay")) {
    // ── Overlay mode: draw thin transparent thumbs over content ──────────────
    //
    // No gutter fill, no arrow buttons.  Each thumb is SB_OVERLAY_THUMB_W px
    // wide and is only rendered when overlay_visible is set.  The thumb uses
    // the full content_h / frame.w as its track (no arrow deduction).

    if (has_v && win->vscroll.overlay_visible) {
      win_sb_t *sb = &win->vscroll;
      int track = content_h;
      int tl = ui_sb_thumb_len(sb, track);
      int to = ui_sb_thumb_off(sb, track, tl);
      theme_draw(THEME_PART_SCROLLBAR_THUMB, R(base_x + win->frame.w - SB_OVERLAY_THUMB_W,
                       base_y + to,
                       SB_OVERLAY_THUMB_W, tl), sb->enabled ? CTRL_NORMAL : CTRL_DISABLED);
    }

    if (has_h && !h_merged && win->hscroll.overlay_visible) {
      win_sb_t *sb = &win->hscroll;
      int track = win->frame.w;
      int tl = ui_sb_thumb_len(sb, track);
      int to = ui_sb_thumb_off(sb, track, tl);
      theme_draw(THEME_PART_SCROLLBAR_THUMB, R(base_x + to,
                       base_y + content_h - SB_OVERLAY_THUMB_W,
                       tl, SB_OVERLAY_THUMB_W), sb->enabled ? CTRL_NORMAL : CTRL_DISABLED);
    }
    return;
  }

  // ── Classic mode: reserved-gutter bars with arrow buttons ────────────────

  if (has_h && !h_merged) {
    win_sb_t *sb = &win->hscroll;
    int bw = win->frame.w - (has_v ? ui_px("Scrollbar", "width") : 0);
    irect16_t hbar = {base_x, base_y + content_h - ui_px("Scrollbar", "width"), bw, ui_px("Scrollbar", "width")};
    theme_draw(THEME_PART_SCROLLBAR_TRACK, hbar, CTRL_NORMAL);
    if (bw >= 2 * ui_px("Scrollbar", "width")) {
      irect16_t left_arr  = rect_split_left(hbar, ui_px("Scrollbar", "width"));
      irect16_t right_arr = rect_split_right(hbar, ui_px("Scrollbar", "width"));
      theme_draw(THEME_PART_SCROLLBAR_ARROW_LEFT, left_arr, sb->enabled ? CTRL_NORMAL : CTRL_DISABLED);
      theme_draw(THEME_PART_SCROLLBAR_ARROW_RIGHT, right_arr, sb->enabled ? CTRL_NORMAL : CTRL_DISABLED);
      int eff_track = bw - 2 * ui_px("Scrollbar", "width");
      if (eff_track > 0) {
        int tl = ui_sb_thumb_len(sb, eff_track);
        int to = ui_sb_thumb_off(sb, eff_track, tl);
        theme_draw(THEME_PART_SCROLLBAR_THUMB, R(left_arr.x + left_arr.w + to, hbar.y, tl, ui_px("Scrollbar", "width")), sb->enabled ? CTRL_NORMAL : CTRL_DISABLED);
      }
    } else {
      int tl = ui_sb_thumb_len(sb, bw);
      int to = ui_sb_thumb_off(sb, bw, tl);
      theme_draw(THEME_PART_SCROLLBAR_THUMB, R(hbar.x + to, hbar.y, tl, ui_px("Scrollbar", "width")), sb->enabled ? CTRL_NORMAL : CTRL_DISABLED);
    }
  }

  if (has_v) {
    win_sb_t *sb = &win->vscroll;
    int bh = content_h - (has_h && !h_merged ? ui_px("Scrollbar", "width") : 0);
    irect16_t vbar = {base_x + win->frame.w - ui_px("Scrollbar", "width"), base_y, ui_px("Scrollbar", "width"), bh};
    theme_draw(THEME_PART_SCROLLBAR_TRACK, vbar, CTRL_NORMAL);
    if (bh >= 2 * ui_px("Scrollbar", "width")) {
      irect16_t top_arr = rect_split_top(vbar, ui_px("Scrollbar", "width"));
      irect16_t bot_arr = rect_split_bottom(vbar, ui_px("Scrollbar", "width"));
      theme_draw(THEME_PART_SCROLLBAR_ARROW_UP, top_arr, sb->enabled ? CTRL_NORMAL : CTRL_DISABLED);
      theme_draw(THEME_PART_SCROLLBAR_ARROW_DOWN, bot_arr, sb->enabled ? CTRL_NORMAL : CTRL_DISABLED);
      int eff_track = bh - 2 * ui_px("Scrollbar", "width");
      if (eff_track > 0) {
        int tl = ui_sb_thumb_len(sb, eff_track);
        int to = ui_sb_thumb_off(sb, eff_track, tl);
        theme_draw(THEME_PART_SCROLLBAR_THUMB, R(vbar.x, top_arr.y + top_arr.h + to, ui_px("Scrollbar", "width"), tl), sb->enabled ? CTRL_NORMAL : CTRL_DISABLED);
      }
    } else {
      int tl = ui_sb_thumb_len(sb, bh);
      int to = ui_sb_thumb_off(sb, bh, tl);
      theme_draw(THEME_PART_SCROLLBAR_THUMB, R(vbar.x, vbar.y + to, ui_px("Scrollbar", "width"), tl), sb->enabled ? CTRL_NORMAL : CTRL_DISABLED);
    }
  }

  if (has_h && !h_merged && has_v) {
    irect16_t corner = {base_x + win->frame.w - ui_px("Scrollbar", "width"),
                        base_y + content_h - ui_px("Scrollbar", "width"),
                        ui_px("Scrollbar", "width"), ui_px("Scrollbar", "width")};
    theme_draw(THEME_PART_SCROLLBAR_CORNER, corner, CTRL_NORMAL);
  }
}
