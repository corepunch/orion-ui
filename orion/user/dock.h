#ifndef __DOCK_H__
#define __DOCK_H__

#include "user.h"

typedef enum { DOCK_FLOAT, DOCK_TOP, DOCK_LEFT, DOCK_BOTTOM, DOCK_RIGHT, DOCK_FILL } dock_side_t;
typedef enum { DOCK_ALIGN_NONE, DOCK_ALIGN_START, DOCK_ALIGN_CENTER, DOCK_ALIGN_END } dock_align_t;
#define DOCK_EDGE(side) (1u << (side))
#define DOCK_ALL_EDGES (DOCK_EDGE(DOCK_TOP) | DOCK_EDGE(DOCK_LEFT) | DOCK_EDGE(DOCK_BOTTOM) | DOCK_EDGE(DOCK_RIGHT))
#define DOCK_RESIZABLE 1u
#define DOCK_TOOLBAR   2u
#define DOCK_MENU      4u
#define DOCK_NOFLOAT   8u
#define DOCK_OVERLAY_SPLITTER 16u // resize on the pane's edge without reserving a gap
#define DOCK_FLOAT_SNAP 32u // compact floating toolbar aligns to content edges without reserving space
#define DOCK_SPLITTER  5
#define DOCK_FLOAT_GAP 4

// The host owns its panes in every state, including floating. Extents are logical pixels.
typedef struct dock_state_s {
  dock_side_t side, last_side;
  dock_align_t horizontal, vertical;
  uint32_t allowed, flags;
  int extent, minimum, order;
  isize16_t maximum;   // fill pane: largest useful client size, 0 = unlimited
  bool collapsed;
  irect16_t floating, splitter;
} dock_state_t;

// Per-host layout bookkeeping, allocated on the first dock_layout().
typedef struct dock_host_s {
  bool busy;           // re-entrancy guard while panes are being placed
  irect16_t content;   // area left over for non-docked content
  window_t *pages[2];
  int split_height, selected_page;
  bool tabbed;
} dock_host_t;

bool dock_window(window_t *win, dock_side_t side, uint32_t allowed, uint32_t flags, int extent, int minimum);
bool dock_set_side(window_t *win, dock_side_t side);
// A fill pane's largest useful client size; 0 leaves that axis unlimited. Space beyond it
// goes to the resizable pane docked nearest the fill pane on that axis.
bool dock_set_maximum(window_t *win, int width, int height);
// Below split_height in client points, the selected pane fills the dock. A toolbar
// or tab selector can read the mode and select either of the same live windows.
bool dock_set_adaptive_pages(window_t *primary, window_t *secondary, int split_height);
bool dock_pages_tabbed(const window_t *host);
int dock_selected_page(const window_t *host);
bool dock_select_page(window_t *host, int page);
bool dock_float(window_t *win, irect16_t frame);
bool dock_float_aligned(window_t *win, dock_align_t horizontal, dock_align_t vertical);
bool dock_resize_float(window_t *win, int width, int height);
bool dock_collapse(window_t *win, bool collapsed);
irect16_t dock_layout(window_t *host, irect16_t area);
irect16_t dock_content_rect(window_t *host);
bool dock_handle_event(ui_event_t *event);
void dock_cancel_window(window_t *win);
void dock_forget_window(window_t *win);
void dock_paint(window_t *host);
void dock_paint_overlay(window_t *host);
int dock_cursor(window_t *hit, ipoint16_t screen);
window_t *dock_hit_test(window_t *host, ipoint16_t point);
bool dock_is_floating(const window_t *win);

#endif
