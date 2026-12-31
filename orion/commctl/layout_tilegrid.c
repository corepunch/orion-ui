// TileGrid: an adaptive grid of equal-width tiles (NSCollectionView grid layout / SwiftUI's
// LazyVGrid with an adaptive GridItem).
//
// Every child is a tile. The grid picks as many columns as fit the minimum tile width, stretches the
// tiles evenly to fill the row, measures each tile at that width, and gives every tile in a row the
// height of the tallest, so tiles that reflow their own content (Cards) stay aligned. The grid scrolls
// vertically, owns the selection and keyboard navigation, and reports to its root:
//   evCommand, HIWORD = tgnSelChange | tgnActivate, LOWORD = tile index, lparam = grid.

#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include <orion/user/user.h>
#include <orion/user/messages.h>
#include <orion/user/draw.h>
#include <orion/user/theme.h>
#include "commctl_internal.h"

#define TILEGRID_DEFAULT_MIN_W 232
#define TILEGRID_DEFAULT_GAP   6
#define TILEGRID_MEASURE_H     4000

typedef struct {
  int  min_w;
  int  selected;
} tilegrid_state_t;

static int tilegrid_index_of(window_t *grid, const window_t *child) {
  int i = 0;
  for (window_t *c = grid->children; c; c = c->next, i++) if (c == child) return i;
  return -1;
}

static void tilegrid_notify(window_t *grid, int index, uint16_t code) {
  window_t *root = get_root_window(grid);
  if (root) send_message(root, evCommand, MAKEDWORD((uint16_t)index, code), grid);
}

// Lays the tiles out for a client width; with apply=false only computes the content height.
static int tilegrid_layout(window_t *win, int client_w, bool apply) {
  irect16_t pad = layout_padding_for(win);
  int gap = layout_spacing_for(win), count = layout_child_count(win);
  tilegrid_state_t *g = (tilegrid_state_t *)win->userdata;
  int content_w = MAX(1, client_w - pad.x - pad.w);
  int cols = MAX(1, (content_w + gap) / (g->min_w + gap));
  int tile_w = MAX(1, (content_w - (cols - 1) * gap) / cols);
  irect16_t content = window_scroll_content_rect(win);
  int y = 0;
  for (int first = 0; first < count; first += cols) {
    int row_h = 1;
    for (int i = first; i < MIN(count, first + cols); i++)
      row_h = MAX(row_h, layout_measure_child(layout_child_at(win, i), tile_w, TILEGRID_MEASURE_H).desired_h);
    if (apply)
      for (int i = first; i < MIN(count, first + cols); i++)
        layout_arrange_child(layout_child_at(win, i),
                             window_scroll_rect_to_client(win, R(content.x + (i - first) * (tile_w + gap), content.y + y, tile_w, row_h)));
    y += row_h + gap;
  }
  return count ? y - gap : 0;
}

static void tilegrid_sync_states(window_t *win);

static void tilegrid_relayout(window_t *win) {
  tilegrid_state_t *g = (tilegrid_state_t *)win->userdata;
  if (!g) return;
  tilegrid_sync_states(win);   // every tile is an item from the first layout, selected or not
  window_set_scroll_content(win, 0, 0,
                            layout_padding_for(win), (irect16_t){0});
  tilegrid_layout(win, get_client_rect(win).w, true);
  invalidate_window(win);
}

static void tilegrid_sync_states(window_t *win) {
  tilegrid_state_t *g = (tilegrid_state_t *)win->userdata;
  int i = 0;
  for (window_t *c = win->children; c; c = c->next, i++) {
    uint32_t state = i == g->selected ? CTRL_SELECTED | (window_has_focus(win) ? CTRL_FOCUSED : 0) : 0;
    send_message(c, cdSetState, state, NULL);
  }
}

static void tilegrid_select(window_t *win, int index, bool announce) {
  tilegrid_state_t *g = (tilegrid_state_t *)win->userdata;
  int count = layout_child_count(win);
  if (index < 0 || index >= count) {
    fprintf(stderr, "[tg] win=%u select index=%d out of range (count=%d)\n", (unsigned)win->id, index, count);
    fflush(stderr);
    return;
  }
  bool changed = index != g->selected;
  g->selected = index;
  tilegrid_sync_states(win);
  window_ensure_rect_visible(win, window_scroll_rect_from_client(win, layout_child_at(win, index)->frame), SB_VERT);
  if (announce && changed) tilegrid_notify(win, index, tgnSelChange);
}

static void tilegrid_move(window_t *win, int dx, int dy) {
  tilegrid_state_t *g = (tilegrid_state_t *)win->userdata;
  int count = layout_child_count(win);
  if (!count) return;
  if (g->selected < 0) { tilegrid_select(win, 0, true); return; }
  window_t *cur = layout_child_at(win, g->selected);
  int best = -1, best_score = INT_MAX;
  for (int i = 0; i < count; i++) {
    if (i == g->selected) continue;
    window_t *c = layout_child_at(win, i);
    int score;
    if (dx) { if ((dx > 0) != (i > g->selected)) continue; score = abs(i - g->selected); }
    else { int dist = (c->frame.y - cur->frame.y) * dy; if (dist <= 0) continue; score = dist * 4 + abs(c->frame.x - cur->frame.x); }
    if (score < best_score) { best_score = score; best = i; }
  }
  if (best >= 0) tilegrid_select(win, best, true);
}

result_t win_tilegrid(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  tilegrid_state_t *g = (tilegrid_state_t *)win->userdata;
  switch (msg) {
    case evCreate: {
      g = calloc(1, sizeof(*g));
      if (!g) {
        fprintf(stderr, "[tg] win=%u state allocation failed\n", (unsigned)win->id);
        fflush(stderr);
        return false;
      }
      g->min_w = TILEGRID_DEFAULT_MIN_W;
      g->selected = -1;
      win->userdata = g;
      win->flags |= WINDOW_AUTO_LAYOUT | WINDOW_LAYOUT_CONTAINER | WINDOW_VSCROLL;
      win->vscroll.visible_mode = SB_VIS_AUTO;
      win->layout.layout_spacing = TILEGRID_DEFAULT_GAP;
      win->layout.layout_padding = (irect16_t){10, 6, 10, 10};
      if (lparam && (uintptr_t)lparam > 0x1000000) {
        const form_ctrl_def_t *cd = (const form_ctrl_def_t *)lparam;
        if (cd->layout_spacing > 0) win->layout.layout_spacing = cd->layout_spacing;
        if (cd->padding.x || cd->padding.y || cd->padding.w || cd->padding.h) win->layout.layout_padding = cd->padding;
      }
      return true;
    }
    case evDestroy:
      free(g);
      win->userdata = NULL;
      return false;

    case tgSetMinTileWidth:
      if (!g || wparam < 1) {
        fprintf(stderr, "[tg] win=%u tgSetMinTileWidth rejected value=%u\n", (unsigned)win->id, (unsigned)wparam);
        fflush(stderr);
        return false;
      }
      g->min_w = (int)wparam;
      tilegrid_relayout(win);
      return true;
    case tgGetSelection: return g ? (result_t)g->selected : (result_t)-1;
    case tgSetSelection: {
      int index = (int)wparam;
      if (!g || index < -1 || index >= layout_child_count(win)) return false;
      g->selected = index;
      tilegrid_sync_states(win);
      if (index >= 0)
        window_ensure_rect_visible(win, window_scroll_rect_from_client(win, layout_child_at(win, index)->frame), SB_VERT);
      return true;
    }
    case tgClear:
      while (win->children) destroy_window(win->children);
      if (g) g->selected = -1;
      tilegrid_relayout(win);
      return true;

    case evMeasureScrollContent: {
      layout_measure_t *m = lparam;
      irect16_t pad = layout_padding_for(win);
      m->desired_w = 0;
      m->desired_h = tilegrid_layout(win, m->avail_w + pad.x + pad.w, false);
      return true;
    }
    case evMeasure: {
      layout_measure_t *m = (layout_measure_t *)lparam;
      if (!m || !g) return true;
      int w = m->avail_w > 0 ? m->avail_w : get_client_rect(win).w;
      m->desired_w = w;
      irect16_t pad = layout_padding_for(win);
      m->desired_h = tilegrid_layout(win, w, false) + pad.y + pad.h;
      return true;
    }
    case evArrange: {
      layout_arrange_t *a = (layout_arrange_t *)lparam;
      if (a) { win->frame = a->rect; tilegrid_relayout(win); }
      return true;
    }
    case evResize:
      tilegrid_relayout(win);
      return true;
    case evVScroll:
      tilegrid_relayout(win);
      return true;
    case evPaint:
      theme_draw_in(win, THEME_PART_TILE_GRID, get_client_rect(win), CTRL_NORMAL);
      layout_paint_children(win);
      return true;
    case evParentNotify:
      return false;

    case evSetFocus:
    case evKillFocus:
      if (g) tilegrid_sync_states(win);
      return false;
    case evLeftButtonDown:
      set_focus(win);
      return true;
    case evCommand: {
      window_t *tile = (window_t *)lparam;
      uint16_t code = HIWORD(wparam);
      int index = tile && tile->parent == win ? tilegrid_index_of(win, tile) : -1;
      if (index < 0 || (code != cdnClicked && code != cdnActivated)) return false;
      set_focus(win);
      tilegrid_select(win, index, true);
      if (code == cdnActivated) tilegrid_notify(win, index, tgnActivate);
      return true;
    }
    case evKeyDown:
      if (!g) return false;
      switch (wparam) {
        case AX_KEY_LEFTARROW:  tilegrid_move(win, -1, 0); return true;
        case AX_KEY_RIGHTARROW: tilegrid_move(win,  1, 0); return true;
        case AX_KEY_UPARROW:    tilegrid_move(win, 0, -1); return true;
        case AX_KEY_DOWNARROW:  tilegrid_move(win, 0,  1); return true;
        case AX_KEY_ENTER:      if (g->selected >= 0) tilegrid_notify(win, g->selected, tgnActivate); return true;
        default: return false;
      }
    default:
      return false;
  }
}
