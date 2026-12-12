// Window management implementation
// Extracted from mapview/window.c

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdarg.h>
#include <ctype.h>
#include <math.h>

#include "user.h"
#include "dock.h"
#include "animation.h"
#include "page_host.h"
#include "messages.h"
#include "theme.h"
#include "ui_style.h"
#include "draw.h"
#include "theme.h"
#include "ui_style.h"
#include <orion/kernel/renderer.h>
#include <orion/commctl/commctl.h>

// NeXTSTEP-style database singleton
static database_t *g_app_database = NULL;

void ui_set_database(database_t *db) {
  g_app_database = db;
}

database_t *ui_get_database(void) {
  return g_app_database;
}

static bool streq(const char *a, const char *b) {
  if (!a || !b) return false;
  while (*a && *b) {
    if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
      return false;
    a++;
    b++;
  }
  return *a == '\0' && *b == '\0';
}

// Check if window is a layout container (arranges its children).
// Uses flags only - no proc checks, respecting user.dll/commctl.dll boundary.
static bool is_layout_container(const window_t *win) {
  if (!win) return false;
  return (win->flags & WINDOW_LAYOUT_CONTAINER) ||
         (win->flags & WINDOW_AUTO_LAYOUT);
}

static bool layout_child_flex_affects_parent(const window_t *parent, const window_t *child) {
  if (!parent || !child || !(child->flags & WINDOW_FLEXSPACE)) return false;

  bool parent_is_container = is_layout_container(parent);
  bool child_is_container = is_layout_container(child);

  // Horizontal action rows often contain local flex spacers.  If that row is
  // nested in a vertical container, keep the spacer local to the row instead of
  // promoting the whole row to a vertically flexible child.
  if (!child_is_container && parent_is_container &&
      (parent->flags & WINDOW_STACK_HORIZONTAL) &&
      parent->parent && is_layout_container(parent->parent) &&
      !(parent->parent->flags & WINDOW_STACK_HORIZONTAL)) {
    return false;
  }

  // Horizontal stack/flow rows use flex spacers locally.  They should not make
  // an orthogonal parent stack claim extra vertical room.
  if (child_is_container && (child->flags & WINDOW_LAYOUT_CONTAINER)) {
    bool child_horizontal  = (child->flags & WINDOW_STACK_HORIZONTAL) != 0;
    bool parent_horizontal = (parent->flags & WINDOW_STACK_HORIZONTAL) != 0;
    if (child_horizontal != parent_horizontal) return false;
  }

  return true;
}

// Global window state
ui_runtime_state_t g_ui_runtime = {
  .running = false,
  .windows = NULL,
  .focused = NULL,
  .tracked = NULL,
  .captured = NULL,
  .dragging = NULL,
  .resizing = NULL,
  .toolbar_down_win = NULL,
  .default_window_x = 20,
  .default_window_y = 20,
  .last_mouse_sx = 0,
  .last_mouse_sy = 0,
  .needs_composite = false,
  .tracked_toolbar = NULL,
};

// Forward declarations
extern void post_message(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
extern intptr_t send_message(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
extern void wake_event_loop(void);
extern int titlebar_height(window_t const *win);
extern int statusbar_height(window_t const *win);

// Window list management
void push_window(window_t *win, window_t **windows) {
  if (!win->parent && (win->flags & WINDOW_ALWAYSINBACK)) {
    win->next = *windows;
    *windows = win;
    return;
  }
  if (!*windows) {
    *windows = win;
  } else {
    window_t *p = *windows;
    while (p->next) p = p->next;
    p->next = win;
  }
}

static uint32_t next_child_id(window_t const *parent) {
  if (!parent) return 0;
  uint32_t max_id = 0;
  for (window_t *c = parent->children; c; c = c->next) {
    if (c->id > max_id)
      max_id = c->id;
  }
  toolbar_state_t *tb = window_toolbar_state((window_t *)parent);
  for (window_t *c = tb ? tb->children : NULL; c; c = c->next) {
    if (c->id > max_id)
      max_id = c->id;
  }
  if (max_id == UINT32_MAX)
    return UINT32_MAX;
  return max_id + 1;
}

// Internal: allocate and register a window without sending evCreate.
// Callers are responsible for sending evCreate (and invalidating if needed).
static window_t *alloc_window(char const *title, flags_t flags, irect16_t const *frame,
                               window_t *parent, winproc_t proc, hinstance_t hinstance) {
  static uint64_t next_lifetime_serial;
  window_t *win = malloc(sizeof(window_t));
  if (!win) return NULL;
  memset(win, 0, sizeof(window_t));
  win->lifetime_serial = ++next_lifetime_serial;
  win->frame = *frame;
  win->layout.layout_fixed_w = frame ? frame->w : 0;
  win->layout.layout_fixed_h = frame ? frame->h : 0;
  win->proc = proc;
  // Child controls participate in client-area layout, so they should not
  // reserve a caption unless they explicitly request a merged title toolbar.
  if (parent && !caption_merged_into_toolbar(flags))
    flags |= WINDOW_NOTITLE;
  
  // Phase 3: Merge class defaults with instance flags.
  // Find the class descriptor by proc and OR in default_flags.
  // This replaces the old hardcoded `if (proc == win_space)` check.
  const fe_component_desc_t *class_desc = find_window_class_desc_by_proc(proc);
  if (class_desc)
    flags |= class_desc->default_flags;
  if (flags & WINDOW_TOOLWINDOW)
    flags |= WINDOW_NOTRAYBUTTON;
  
  win->flags = flags;
  window_set_state(win, WINDOW_STATE_VISIBLE, (flags & WINDOW_HIDDEN) == 0);
  window_set_state(win, WINDOW_STATE_DISABLED, false);
  window_set_state(win, WINDOW_STATE_EDITING, false);
  window_set_state(win, WINDOW_STATE_PRESSED, false);
  window_set_state(win, WINDOW_STATE_HOVERED, false);
  // Inherit hinstance from parent for child windows; use supplied value for roots.
  win->hinstance = parent ? parent->hinstance : hinstance;
  if (parent) {
    win->id = next_child_id(parent);
  } else {
    bool used[256]={0};
    for (window_t *w = g_ui_runtime.windows; w; w = w->next) {
      used[w->id] = true;
    }
    for (int i = 1; i < 256; i++) {
      if (!used[i]) {
        win->id = i;
      }
    }
    if (win->id == 0) {
      printf("Too many windows open\n");
    }
  }
  win->parent = parent;
  strncpy(win->title, title, sizeof(win->title));
  // Default built-in scrollbar visibility to auto so set_scroll_info() can
  // auto-show / auto-hide them.  Without this, memset(0) would leave
  // visible_mode == SB_VIS_HIDE and the bars would never appear.
  if (flags & WINDOW_HSCROLL) win->hscroll.visible_mode = SB_VIS_AUTO;
  if (flags & WINDOW_VSCROLL) win->vscroll.visible_mode = SB_VIS_AUTO;
  if (!(flags & WINDOW_NOACTIVATE)) g_ui_runtime.focused = win;
  push_window(win, parent ? &parent->children : &g_ui_runtime.windows);
  return win;
}

// Create a new window.
// Delegates to create_window_from_form() so that both creation paths share a
// single implementation.  create_window_from_form() is declared in user.h and
// defined later in this file; the declaration makes the call valid here.
window_t* create_window_proc(char const *title,
                             flags_t flags,
                             irect16_t const *frame,
                             window_t *parent,
                             winproc_t proc,
                             hinstance_t hinstance,
                             void *lparam)
{
  form_def_t def = {
    .name        = title,
    .width       = frame ? frame->w : 0,
    .height      = frame ? frame->h : 0,
    .flags       = flags,
    .children    = NULL,
    .child_count = 0,
    .layout_spacing = 4,
  };
  int x = frame ? frame->x : 0;
  int y = frame ? frame->y : 0;
  return create_window_from_form(&def, x, y, parent, proc, hinstance, lparam);
}

window_t* create_window_class(char const *title,
                              flags_t flags,
                              irect16_t const *frame,
                              window_t *parent,
                              const char *class_name,
                              hinstance_t hinstance,
                              void *lparam)
{
  winproc_t proc = find_window_class_proc(class_name);
  if (!proc) return NULL;
  return create_window_proc(title, flags, frame, parent, proc, hinstance, lparam);
}

void *allocate_window_data(window_t *win, size_t size) {
  void *data = malloc(size);
  memset(data, 0, size);
  if (win->userdata) {
    free(win->userdata);
  }
  win->userdata = data;
  return data;
}

// Check if two windows overlap, including their non-client areas (title bar, status bar)
bool do_windows_overlap(const window_t *a, const window_t *b) {
  if (!window_has_state(a, WINDOW_STATE_VISIBLE) ||
      !window_has_state(b, WINDOW_STATE_VISIBLE))
    return false;
  int border = 1;
  int a_x1 = a->frame.x - border,              a_y1 = a->frame.y - border;
  int a_x2 = a->frame.x + a->frame.w + border, a_y2 = a->frame.y + a->frame.h + border;
  int b_x1 = b->frame.x - border,              b_y1 = b->frame.y - border;
  int b_x2 = b->frame.x + b->frame.w + border, b_y2 = b->frame.y + b->frame.h + border;
  return a_x1 < b_x2 && a_x2 > b_x1 && a_y1 < b_y2 && a_y2 > b_y1;
}

// Blit baked root-window textures without re-running evPaint.
void request_composite(void) {
  g_ui_runtime.needs_composite = true;
  wake_event_loop();
}

// Titlebar/toolbar only. Content (and child canvases) stay on the baked surface.
static void invalidate_window_chrome(window_t *win) {
  window_t *root = get_root_window(win);
  if (!root) return;
  if (g_ui_runtime.running && window_has_surface(root)) {
    post_message(root, evNCPaint, 1, NULL); // chrome only; do not wipe baked client
    request_composite();
    return;
  }
  invalidate_window(root);
}

// Invalidate overlapping windows
static void invalidate_overlaps(window_t *win) {
  for (window_t *t = g_ui_runtime.windows; t; t = t->next) {
    if (t != win && do_windows_overlap(t, win)) {
      invalidate_window(t);
    }
  }
}

// One global lift record (≈ ImageList_BeginDrag): only one drag is active at a time.
static struct { window_t *win; bool copy; int dx, dy; } g_lift;

bool window_is_lifted(const window_t *win) { return win && g_lift.win == win; }
bool window_lift_is_copy(const window_t *win) { return window_is_lifted(win) && g_lift.copy; }
window_t *window_lifted_child(window_t *root) {
  window_t *win = g_lift.win;
  return win && win->parent && get_root_window(win) == root &&
    (window_is_visible(win) || (g_lift.copy && g_ui_runtime.captured == win)) ? win : NULL;
}
ipoint16_t window_lift_delta(const window_t *win) {
  return window_is_lifted(win) ? (ipoint16_t){g_lift.dx, g_lift.dy} : (ipoint16_t){0, 0};
}

// Paint offset only. The frame, and therefore layout and hit-testing, stay put.
static void set_drag(window_t *win, int dx, int dy, bool copy) {
  if (!win) {
    fprintf(stderr, "[win] lift rejected: window unavailable dx=%d dy=%d copy=%d\n", dx, dy, copy);
    fflush(stderr);
    return;
  }
  if (window_is_lifted(win) && g_lift.copy == copy && g_lift.dx == dx && g_lift.dy == dy) return;
  window_t *previous = g_lift.win;
  g_lift.win = win; g_lift.copy = copy; g_lift.dx = dx; g_lift.dy = dy;
  if (previous && previous != win && is_window(previous)) invalidate_window(previous);
  invalidate_window(win);
}

void window_set_drag_visual(window_t *win, int dx, int dy) { set_drag(win, dx, dy, false); }
void window_set_drag_copy(window_t *win, int dx, int dy)   { set_drag(win, dx, dy, true); }

void window_clear_drag_visual(window_t *win) {
  if (!win) {
    fprintf(stderr, "[win] lift clear rejected: window unavailable\n");
    fflush(stderr);
    return;
  }
  if (!window_is_lifted(win)) return;
  memset(&g_lift, 0, sizeof(g_lift));
  invalidate_window(win);
}

// Move window to new position
void move_window(window_t *win, int x, int y) {
  if (!win || (win->frame.x == x && win->frame.y == y)) return;
  win->frame.x = x;
  win->frame.y = y;
  send_message(win, evMove, 0, NULL);
  mdi_layout_clients(win);
  // Root windows are already baked into surface_tex; only the compositor
  // needs to blit them at the new frame. Children share the parent FBO.
  if (win->parent) invalidate_window(win);
  else request_composite();
}

// Resize window
void resize_window(window_t *win, int new_w, int new_h) {
  // Update dimensions first so every subsequent call (including the
  // synchronous evResize delivery below) sees the new size.
  win->frame.w = new_w > 0 ? new_w : win->frame.w;
  win->frame.h = new_h > 0 ? new_h : win->frame.h;

  // Notify the window synchronously so child-window resize chains
  // (e.g. doc → canvas) propagate their frames before any queued
  // paint message runs.  Using send_message here prevents a one-frame
  // lag where a child's vertical scrollbar still uses the previous
  // dimensions while the parent's border has already moved.
  send_message(win, evResize, 0, NULL);
  window_layout_sync(win);

  mdi_layout_clients(win);

  invalidate_window(win);
}

// Per-application workspace registry (≈ SPI_GETWORKAREA scoped to an app instance).
#define MAX_WORKSPACES 16
static struct { window_t *owner; irect16_t area; } g_workspaces[MAX_WORKSPACES];

static int workspace_slot(hinstance_t hinstance) {
  for (int i = 0; i < MAX_WORKSPACES; i++) {
    window_t *owner = g_workspaces[i].owner;
    if (owner && is_window(owner) && !owner->parent && owner->hinstance == hinstance &&
        window_has_state(owner, WINDOW_STATE_VISIBLE)) return i;
  }
  return -1;
}

static bool registered_workspace_rect(hinstance_t hinstance, irect16_t *area) {
  int slot = workspace_slot(hinstance);
  if (slot >= 0) *area = g_workspaces[slot].area;
  return slot >= 0;
}

window_t *get_application_workspace_owner(hinstance_t hinstance) {
  int slot = workspace_slot(hinstance);
  return slot >= 0 ? g_workspaces[slot].owner : NULL;
}

void set_application_workspace(window_t *owner, const irect16_t *area) {
  if (!owner || owner->parent || !area || area->w <= 0 || area->h <= 0) {
    fprintf(stderr, "[win] workspace rejected owner=%p rect=%d,%d,%d,%d\n", (void *)owner,
            area ? area->x : 0, area ? area->y : 0, area ? area->w : 0, area ? area->h : 0);
    fflush(stderr);
    return;
  }
  int slot = -1;
  for (int i = 0; i < MAX_WORKSPACES; i++) {
    if (g_workspaces[i].owner == owner) { slot = i; break; }
    if (slot < 0 && (!g_workspaces[i].owner || !is_window(g_workspaces[i].owner))) slot = i;
  }
  if (slot < 0) {
    fprintf(stderr, "[win] workspace rejected owner=%u: registry full (%d)\n", owner->id, MAX_WORKSPACES);
    fflush(stderr);
    return;
  }
  g_workspaces[slot].owner = owner;
  g_workspaces[slot].area = *area;
  for (window_t *win = g_ui_runtime.windows; win; win = win->next)
    if (win != owner && !win->parent && win->hinstance == owner->hinstance) {
      if (window_is_maximized(win)) update_maximized_window(win);
      // A band that grew (a ribbon unfolding) must not cover a window's caption.
      else if (!(win->flags & (WINDOW_ALWAYSONTOP | WINDOW_NOTITLE)) && window_has_state(win, WINDOW_STATE_VISIBLE) && win->frame.y < area->y)
        move_window(win, win->frame.x, area->y);
    }
}

bool get_application_workspace(hinstance_t hinstance, irect16_t *area) {
  return area && registered_workspace_rect(hinstance, area);
}

static irect16_t window_safe_area_insets(void) {
#ifdef AX_PLATFORM_IOS
  if (g_ui_runtime.use_safe_area) {
    float left, top, right, bottom;
    axIOSGetSafeArea(&left, &top, &right, &bottom);
    return R((int)ceilf(left / UI_WINDOW_SCALE), (int)ceilf(top / UI_WINDOW_SCALE),
             (int)ceilf(right / UI_WINDOW_SCALE), (int)ceilf(bottom / UI_WINDOW_SCALE));
  }
#endif
  return R(0, 0, 0, 0);
}

static bool window_extends_safe_area(const window_t *win) {
  const flags_t styles = WINDOW_TOOLBAR | WINDOW_EXTEND_SAFE_AREA;
  return (win->flags & styles) == styles;
}

int window_toolbar_top_inset(const window_t *win) {
  return window_is_maximized(win) && window_extends_safe_area(win) ? window_safe_area_insets().y : 0;
}

static bool window_workspace_rect(window_t *win, irect16_t *area) {
  if (win->mdi_client) { *area = mdi_client_screen_rect(win->mdi_client); return area->w > 0 && area->h > 0; }
  *area = R(0, 0, ui_get_system_metrics(kSystemMetricScreenWidth),
                         ui_get_system_metrics(kSystemMetricScreenHeight));
  irect16_t insets = window_safe_area_insets();
  if (window_extends_safe_area(win)) insets.y = insets.h = 0;
  *area = rect_inset_edges(*area, insets);
  if (!registered_workspace_rect(win->hinstance, area))
    send_message(win, evGetWorkspaceRect, 0, area);
  if (area->w > 0 && area->h > 0) return true;
  fprintf(stderr, "[win] invalid workspace win=%u rect=%d,%d,%d,%d\n",
          win->id, area->x, area->y, area->w, area->h);
  fflush(stderr);
  return false;
}

void update_maximized_window(window_t *win) {
  if (!win || !is_window(win) || !window_is_maximized(win)) return;
  irect16_t area;
  if (!window_workspace_rect(win, &area)) return;
  move_window(win, area.x, area.y);
  resize_window(win, area.w, area.h);
}

bool maximize_window(window_t *win) {
  if (!win || !is_window(win) || win->parent ||
      (win->flags & (WINDOW_DIALOG | WINDOW_ALWAYSINBACK | WINDOW_ALWAYSONTOP))) {
    fprintf(stderr, "[win] maximize rejected win=%p: requires ordinary root\n", (void *)win);
    fflush(stderr);
    return false;
  }
  if (window_is_maximized(win)) return true;
  irect16_t area;
  if (!window_workspace_rect(win, &area)) return false;
  if (!win->placement && !(win->placement = calloc(1, sizeof(*win->placement)))) {
    fprintf(stderr, "[win] maximize rejected win=%u: placement allocation failed\n", win->id);
    fflush(stderr);
    return false;
  }
  win->placement->restore_frame = win->frame;
  win->placement->restore_decorations = win->flags & (WINDOW_NOTITLE | WINDOW_NORESIZE);
  win->flags |= WINDOW_STATE_MAXIMIZED | WINDOW_MAXIMIZEBOX | WINDOW_NOTITLE | WINDOW_NORESIZE;
  move_window(win, area.x, area.y);
  resize_window(win, area.w, area.h);
  move_to_top(win);
  sync_desktop_window();
  mdi_window_placement_changed(win);
  return true;
}

bool restore_window(window_t *win) {
  if (!win || !is_window(win) || !window_is_maximized(win)) {
    fprintf(stderr, "[win] restore rejected win=%p: requires maximized window\n", (void *)win);
    fflush(stderr);
    return false;
  }
  irect16_t area;
  if (!window_workspace_rect(win, &area)) return false;
  win->flags = (win->flags & ~(WINDOW_STATE_MAXIMIZED | WINDOW_NOTITLE | WINDOW_NORESIZE)) | win->placement->restore_decorations;
  // MDI documents leave maximized mode first; their tab band may give workspace back.
  mdi_window_placement_changed(win);
  window_workspace_rect(win, &area);
  irect16_t frame = window_restore_frame(win);
  frame.w = MIN(frame.w, area.w);
  frame.h = MIN(frame.h, area.h);
  frame.x = MAX(area.x, MIN(frame.x, area.x + area.w - frame.w));
  frame.y = MAX(area.y, MIN(frame.y, area.y + area.h - frame.h));
  move_window(win, frame.x, frame.y);
  resize_window(win, frame.w, frame.h);
  sync_desktop_window();
  return true;
}

void set_default_window_position(int x, int y) {
  g_ui_runtime.default_window_x = x;
  g_ui_runtime.default_window_y = y;
}

// Remove window from global window list
static void remove_from_global_list(window_t *win) {
  if (win == g_ui_runtime.windows) {
    g_ui_runtime.windows = win->next;
  } else if (g_ui_runtime.windows) {
    for (window_t *w=g_ui_runtime.windows->next,*p=g_ui_runtime.windows;w;p=w,w=w->next) {
      if (w == win) {
        p->next = w->next;
        break;
      }
    }
  }
}

static void remove_from_parent_child_list(window_t *win) {
  if (!win || !win->parent) return;

  toolbar_state_t *parent_tb = window_toolbar_state(win->parent);

  window_t **lists[] = {
    &win->parent->children,
    parent_tb ? &parent_tb->children : NULL,
  };

  for (size_t i = 0; i < sizeof(lists) / sizeof(lists[0]); i++) {
    window_t **link = lists[i];
    if (!link) continue;
    while (*link) {
      if (*link == win) {
        *link = win->next;
        win->next = NULL;
        return;
      }
      link = &(*link)->next;
    }
  }
}

bool window_reparent(window_t *win, window_t *parent, window_t *before) {
  bool valid = win && parent && is_window(win) && is_window(parent) && win->parent &&
               get_root_window(win) == get_root_window(parent) && !win->dock && win->role == WINDOW_ROLE_NORMAL &&
               win->parent->toolbar != win && (!before || (is_window(before) && before->parent == parent));
  if (valid) {
    bool child_found = false, before_found = before == NULL;
    for (window_t *c = win->parent->children; c; c = c->next) if (c == win) child_found = true;
    for (window_t *c = parent->children; c; c = c->next) if (c == before) before_found = true;
    valid = child_found && before_found;
  }
  for (window_t *p = parent; valid && p; p = p->parent) if (p == win) valid = false;
  if (!valid) {
    fprintf(stderr, "[window] reparent rejected win=%p parent=%p before=%p\n", (void *)win, (void *)parent, (void *)before);
    fflush(stderr); return false;
  }
  if (before == win) return true;
  window_t *old = win->parent;
  for (window_t *p = old; p; p = p->parent) send_message(p, evDescendantDetach, 0, win);
  remove_from_parent_child_list(win);
  win->parent = parent;
  window_t **link = &parent->children;
  while (*link && *link != before) link = &(*link)->next;
  win->next = *link; *link = win;
  for (window_t *p = g_ui_runtime.focused; p; p = p->parent) {
    if (p != win) continue;
    for (window_t *owner = win->parent; owner; owner = owner->parent)
      send_message(owner, evDescendantFocus, 0, g_ui_runtime.focused);
    break;
  }
  invalidate_window(old); invalidate_window(parent);
  return true;
}

static ipoint16_t window_point_to_screen(window_t *win, ipoint16_t point) {
  for (; win; win = win->parent) {
    point = window_content_to_client(win, point);
    point.x += win->frame.x - (int)win->hscroll.pos;
    point.y += win->frame.y + titlebar_height(win) - (int)win->vscroll.pos;
  }
  return point;
}

static ipoint16_t window_point_from_screen(window_t *win, ipoint16_t point) {
  if (!win) return point;
  point = window_point_from_screen(win->parent, point);
  point.x -= win->frame.x - (int)win->hscroll.pos;
  point.y -= win->frame.y + titlebar_height(win) - (int)win->vscroll.pos;
  return window_client_to_content(win, point);
}

ipoint16_t window_map_point(window_t *from, window_t *to, ipoint16_t point) {
  return window_point_from_screen(to, window_point_to_screen(from, point));
}

// Remove window hooks
extern void remove_from_global_hooks(window_t *win);

// Remove window from message queue
extern void remove_from_global_queue(window_t *win);

// Clear all toolbar child windows
void clear_toolbar_children(window_t *win) {
  toolbar_state_t *tb = window_toolbar_state(win);
  while (tb && tb->children) {
    window_t *tc   = tb->children;
    window_t *next = tc->next;
    // Detach from parent list before destroy so that any re-entrant traversal
    // (e.g. is_valid_window_ptr, evDestroy) sees only still-live nodes.
    tb->children = next;
    tc->next = NULL;
    destroy_window(tc);
  }
}

// Clear all child windows
void clear_window_children(window_t *win) {
  for (window_t *item = win->children, *next = item ? item->next : NULL;
       item; item = next, next = next?next->next:NULL) {
    destroy_window(item);
  }
  win->children = NULL;
}

// Destroy a window
void destroy_window(window_t *win) {
  database_t *window_database = win->database_context;
  db_message_retain(window_database);
  mdi_forget_document(win);
  if (g_ui_runtime.modal_window == win) g_ui_runtime.modal_window = NULL;
  for (;;) {
    window_t *owned = g_ui_runtime.windows;
    while (owned && owned->owner != win && owned->mdi_client != win) owned = owned->next;
    if (!owned) break;
    destroy_window(owned);
  }
  bool was_maximized = window_is_maximized(win);
  window_t *dock_parent = win->dock ? win->parent : NULL;
  window_t *root = get_root_window(win);
  invalidate_overlaps(win);
  if (win->role == WINDOW_ROLE_HOST && window_active_page(win))
    set_host_page(win, NULL);
  if (win->role == WINDOW_ROLE_PAGE && window_page_host(win))
    set_host_page(window_page_host(win), NULL);
  if (g_ui_runtime.tracked == win) track_mouse(NULL);
  dock_forget_window(win);
  for (window_t *p = win->parent; p; p = p->parent)
    send_message(p, evDescendantDestroy, 0, win);
  send_message(win, evDestroy, 0, NULL);
  if (g_ui_runtime.focused == win) set_focus(NULL);
  page_host_forget_window(win);
  if (g_ui_runtime.captured == win) set_capture(NULL);
  if (g_ui_runtime.tracked_toolbar == win) g_ui_runtime.tracked_toolbar = NULL;
  if (g_ui_runtime.dragging == win) g_ui_runtime.dragging = NULL;
  if (g_ui_runtime.resizing == win) g_ui_runtime.resizing = NULL;
  if (g_ui_runtime.toolbar_down_win == win) g_ui_runtime.toolbar_down_win = NULL;
  if (win->parent && win->parent->toolbar == win)
    win->parent->toolbar = NULL;
  if (win->parent)
    remove_from_parent_child_list(win);
  else
    remove_from_global_list(win);
  remove_from_global_hooks(win);
  remove_from_global_queue(win);
  clear_toolbar_children(win);
  if (win->toolbar) destroy_window(win->toolbar);
  clear_window_children(win);
  // Release the per-window render target before freeing the struct.
  window_surface_release(win);
  window_animation_release(win);
  free(win->style_vars);
  free(win->placement);
  free(win->pages);
  free(win->view);
  if (g_lift.win == win) g_lift.win = NULL;
  for (int i = 0; i < MAX_WORKSPACES; i++) if (g_workspaces[i].owner == win) g_workspaces[i].owner = NULL;
  free(win);
  if (dock_parent && is_window(dock_parent)) {
    dock_layout(dock_parent, get_client_rect(dock_parent));
    send_message(dock_parent, evDockChanged, 0, NULL);
  }
  if (was_maximized) sync_desktop_window();

  if (root && root != win && is_window(root) && window_has_state(root, WINDOW_STATE_VISIBLE)) {
    invalidate_window(root);
  }
  for (window_t *w = g_ui_runtime.windows; w; w = w->next) {
    if (window_has_state(w, WINDOW_STATE_VISIBLE))
      invalidate_window(w);
  }
  db_message_release(window_database);
}

// Find window at coordinates
#define CONTAINS(x, y, x1, y1, w1, h1) \
((x1) <= (x) && (y1) <= (y) && (x1) + (w1) > (x) && (y1) + (h1) > (y))

extern int titlebar_height(window_t const *win);
extern int statusbar_height(window_t const *win);

window_t *window_child_hit_test(window_t *win, ipoint16_t point) {
  window_t *mdi = mdi_client_hit_test(win, point);
  if (mdi) return mdi;
  window_t *hit = (window_t *)send_message(win, evChildHitTest, MAKEDWORD(point.x, point.y), NULL);
  if (!hit) return NULL;
  for (window_t *c = win->children; c; c = c->next)
    if (c == hit && window_has_state(c, WINDOW_STATE_VISIBLE) && rect_contains_point(c->frame, point)) return c;
  fprintf(stderr, "[window] child hit-test rejected win=%u child=%p point=%d,%d\n", win->id, (void *)hit, point.x, point.y);
  fflush(stderr); return NULL;
}

window_t *find_window(int x, int y) {
  window_t *last = NULL;
  for (window_t *win = g_ui_runtime.windows; win; win = win->next) {
    if (!window_has_state(win, WINDOW_STATE_VISIBLE)) continue;
    if (win->mdi_client && !rect_contains_point(mdi_client_screen_rect(win->mdi_client), (ipoint16_t){x, y})) continue;
    if (CONTAINS(x, y, win->frame.x, win->frame.y, win->frame.w, win->frame.h)) {
      window_t *hit = win;
      int t = titlebar_height(win);
      if (!window_has_state(win, WINDOW_STATE_DISABLED)) {
        send_message(win, evHitTest, MAKEDWORD(x - win->frame.x, y - win->frame.y - t), &hit);
      }
      if (hit) last = hit;
    }
  }
  return last;
}

// Get root window
window_t *get_root_window(window_t *window) {
  return window->parent ? get_root_window(window->parent) : window;
}

int window_screen_x(window_t const *win) {
  if (!win) return 0;
  if (!win->parent) return win->frame.x;
  return window_screen_x(win->parent) + win->frame.x;
}

int window_screen_y(window_t const *win) {
  if (!win) return 0;
  if (!win->parent) return win->frame.y;
  int inset = titlebar_height(win->parent);
  toolbar_state_t *tb = window_toolbar_state(win->parent);
  bool toolbar_child = win->parent->toolbar == win;
  for (window_t *child = tb ? tb->children : NULL; child; child = child->next)
    if (child == win) toolbar_child = true;
  if (toolbar_child) inset = toolbar_content_offset(win->parent);
  return window_screen_y(win->parent) + inset + win->frame.y;
}

irect16_t center_window_rect(irect16_t frame_rect, window_t const *owner) {
  int sw = ui_get_system_metrics(kSystemMetricScreenWidth);
  int sh = ui_get_system_metrics(kSystemMetricScreenHeight);
  int top_padding = 40; // Minimum padding from the top of the screen to avoid overlapping with system UI elements
  window_t *root = owner ? get_root_window((window_t *)owner) : NULL;

  if (root) {
    frame_rect.x = root->frame.x + (root->frame.w - frame_rect.w) / 2;
    frame_rect.y = root->frame.y + (root->frame.h - frame_rect.h) / 2;
  } else if (sw > 0 && sh > 0) {
    frame_rect.x = (sw - frame_rect.w) / 2;
    frame_rect.y = (sh - frame_rect.h) / 2;
  } else {
    frame_rect.x = 0;
    frame_rect.y = 0;
  }

  if (sw > 0) {
    int max_x = MAX(0, sw - frame_rect.w);
    frame_rect.x = MAX(0, MIN(frame_rect.x, max_x));
  }

  if (sh > 0) {
    int min_y = (sh - frame_rect.h >= top_padding) ? top_padding : 0;
    int max_y = MAX(0, sh - frame_rect.h);
    if (min_y > max_y) min_y = max_y;
    frame_rect.y = MAX(min_y, MIN(frame_rect.y, max_y));
  }

  return frame_rect;
}

// Find the first descendant (depth-first) with BUTTON_DEFAULT set.
// Analogous to DM_GETDEFID in WinAPI dialog management.
window_t *find_default_button(window_t *win) {
  for (window_t *child = win ? win->children : NULL; child; child = child->next) {
    if ((child->flags & BUTTON_DEFAULT) && !(child->flags & WINDOW_TOOLBAR)) return child;
    window_t *found = find_default_button(child);
    if (found) return found;
  }
  return NULL;
}

// Track mouse over window
void track_mouse(window_t *win) {
  if (g_ui_runtime.tracked == win)
    return;
  window_t *prev = g_ui_runtime.tracked;
  g_ui_runtime.tracked = win;
  if (prev) {
    send_message(prev, evMouseLeave, 0, win);
    if (is_window(prev))
      invalidate_window(prev);
  }
}

// Set window capture
void set_capture(window_t *win) {
  g_ui_runtime.captured = win;
}

// Set focused window
void set_focus(window_t* win) {
  if (win && get_root_window(win)->mdi_client) mdi_activate_document(get_root_window(win));
  if (win == g_ui_runtime.focused) {
    // A newly constructed child can already hold focus before its container selects it.
    for (window_t *p = win ? win->parent : NULL; p; p = p->parent)
      send_message(p, evDescendantFocus, 0, win);
    return;
  }
  if (g_ui_runtime.focused) {
    page_host_remember_focus(g_ui_runtime.focused);
    window_set_state(g_ui_runtime.focused, WINDOW_STATE_EDITING, false);
    post_message(g_ui_runtime.focused, evKillFocus, 0, win);
    invalidate_window_chrome(g_ui_runtime.focused);
  }
  if (win) {
    post_message(win, evSetFocus, 0, g_ui_runtime.focused);
    invalidate_window_chrome(win);
  }
  g_ui_runtime.focused = win;
  for (window_t *p = win ? win->parent : NULL; p; p = p->parent)
    send_message(p, evDescendantFocus, 0, win);
}

// Invalidate window (request repaint).
// Always routes to the root window so that evNCPaint redraws the panel
// background, erasing stale pixels from the previous state before evPaint
// redraws the content.
void invalidate_window(window_t *win) {
  window_t *root = get_root_window(win);
  post_message(root, evNCPaint, 0, NULL);
  post_message(root, evPaint, 0, NULL);
}

// Non-client hit-test (≈ WM_NCHITTEST): which part of `win` lies under the screen point. A window
// proc may answer evNcHitTest first; HT_NOWHERE from the proc means "default". The default knows
// the caption row (with its close and maximize buttons), toolbar grips and the caption-toolbar band
// (draggable except over its items), and the bottom-right grow box of a root window.
int window_nc_hit_test(window_t *win, int sx, int sy) {
  if (!win || !is_window(win)) return HT_NOWHERE;
  int custom = (int)send_message(win, evNcHitTest, MAKEDWORD((uint16_t)sx, (uint16_t)sy), NULL);
  if (custom != HT_NOWHERE) return custom;
  irect16_t frame = win->frame;
  if (!win->parent) {
    int lx = sx - frame.x, ly = sy - frame.y;
    if (lx >= frame.w - ui_px("Scrollbar", "width") && ly >= frame.h - ui_px("Scrollbar", "width") &&
        lx < frame.w && ly < frame.h && !(win->flags & WINDOW_NORESIZE))
      return HT_GROWBOX;
  }
  int band = titlebar_height(win);
  if (win->parent || sx < frame.x || sx >= frame.x + frame.w || sy < frame.y || sy >= frame.y + band) return HT_CLIENT;
  int caption_h = caption_extent(win->flags);
  if (caption_h > 0 && sy < frame.y + caption_h) {
    bool closable = !(win->flags & WINDOW_NOCLOSE);
    bool maximizable = (win->flags & WINDOW_MAXIMIZEBOX) &&
                       !(win->flags & (WINDOW_NORESIZE | WINDOW_DIALOG | WINDOW_ALWAYSINBACK | WINDOW_ALWAYSONTOP));
    caption_layout_t at = caption_layout(rect_split_top(frame, caption_h), closable, maximizable);
    if (closable && rect_contains_point(at.close, (ipoint16_t){sx, sy})) return HT_CLOSE;
    if (maximizable && rect_contains_point(at.maximize, (ipoint16_t){sx, sy})) return HT_MAXBUTTON;
    return (window_is_maximized(win) || (win->flags & WINDOW_NODRAG)) ? HT_CLIENT : HT_CAPTION;
  }
  if (window_is_maximized(win) || (win->flags & WINDOW_NODRAG)) return HT_CLIENT;
  // Below the caption row: the toolbar band. A grip owns the drag; otherwise a caption-less band
  // (WINDOW_NOTITLE or merged into the toolbar) drags from its empty space and leaves items alone.
  toolbar_state_t *tb = (win->flags & WINDOW_TOOLBAR) ? window_toolbar_state(win) : NULL;
  if (tb && (tb->style & TOOLBAR_STYLE_GRIP)) {
    int title_h = toolbar_content_offset(win);
    irect16_t grip = tb->orientation == TOOLBAR_VERTICAL
        ? R(frame.x, frame.y + title_h, frame.w, ui_px("Toolbar::grip", "width"))
        : R(frame.x, frame.y + title_h, ui_px("Toolbar::grip", "width"), band - title_h);
    return rect_contains_point(grip, (ipoint16_t){sx, sy}) ? HT_CAPTION : HT_CLIENT;
  }
  if (!(win->flags & WINDOW_TOOLBAR)) return HT_CAPTION;
  if (caption_h > 0) return HT_CLIENT;   // titled window with a toolbar: only the caption row drags
  return toolbar_hit_action(tb, sx - frame.x, sy - frame.y) ? HT_CLIENT : HT_CAPTION;
}

// Get child window by ID
window_t *get_window_item(window_t const *win, uint32_t id) {
  toolbar_state_t *tb = window_toolbar_state((window_t *)win);
  for (window_t *item = win->children; item; item = item->next) {
    if (item->id == id) {
      return item;
    }
    window_t *child = get_window_item(item, id);
    if (child) return child;
  }
  for (window_t *tc = tb ? tb->children : NULL; tc; tc = tc->next) {
    if (tc->id == id) return tc;
  }
  return NULL;
}

// Set window item text
void set_window_item_text(window_t *win, uint32_t id, const char *fmt, ...) {
  window_t *item = get_window_item(win, id);
  if (!item) return;
  va_list args;
  va_start(args, fmt);
  vsnprintf(item->title, sizeof(item->title), fmt, args);
  va_end(args);
  invalidate_window(item);
}

// Returns the client area of win in client coordinates {0, 0, client_w, client_h}.
// Analogous to WinAPI GetClientRect.
irect16_t get_client_rect(window_t const *win) {
  int t = titlebar_height(win);
  int s = statusbar_height(win);
  bool has_h = (win->flags & WINDOW_HSCROLL) && win->hscroll.visible;
  bool has_v = (win->flags & WINDOW_VSCROLL) && win->vscroll.visible;
  bool h_merged = has_h && (win->flags & WINDOW_STATUSBAR);
  bool overlay = ui_flag("Scrollbar", "--overlay");
  // Overlay scrollbars draw over content — no reserved gutter strips.
  int hstrip = (has_h && !h_merged && !overlay) ? ui_px("Scrollbar", "width") : 0;
  int vstrip = (has_v && !overlay) ? ui_px("Scrollbar", "width") : 0;
  int cw = win->frame.w - vstrip;
  int ch = win->frame.h - t - s - hstrip;
  if (cw < 0) cw = 0;
  if (ch < 0) ch = 0;
  return (irect16_t){0, 0, cw, ch};
}

// Adjusts *r (initially a desired client rect) to include the non-client area.
// Analogous to WinAPI AdjustWindowRectEx (without menu support).
// After the call, r->x/y are the window-top-left offsets relative to the
// desired client origin (r->x is 0, r->y is -titlebar_height), and
// r->w/r->h are the total window dimensions.
// Accounts for: title bar, toolbar (minimum one row), status bar, and
// scrollbar strips indicated by WINDOW_HSCROLL / WINDOW_VSCROLL.
// Note: WINDOW_HSCROLL merged with WINDOW_STATUSBAR does not add extra height
// (the bar is drawn inside the status-bar row in that case).
void adjust_window_rect(irect16_t *r, flags_t flags) {
  if (!r) return;
  // Compute non-client heights for the given flags.
  int t = 0;
  t += caption_extent(flags);
  if (flags & WINDOW_TOOLBAR)    t += theme_toolbar_band_height();
  int s = (flags & WINDOW_STATUSBAR) ? STATUSBAR_HEIGHT : 0;
  // Horizontal scrollbar: adds ui_px("Scrollbar", "width") to the bottom unless it is
  // merged with the status bar (WINDOW_STATUSBAR also set), or the active
  // theme uses overlay scrollbars (no reserved gutter).
  bool hscroll_standalone = (flags & WINDOW_HSCROLL) && !(flags & WINDOW_STATUSBAR);
  bool overlay = ui_flag("Scrollbar", "--overlay");
  int hstrip = (hscroll_standalone && !overlay) ? ui_px("Scrollbar", "width") : 0;
  // Vertical scrollbar: adds ui_px("Scrollbar", "width") to the right (Classic only).
  int vstrip = ((flags & WINDOW_VSCROLL) && !overlay) ? ui_px("Scrollbar", "width") : 0;
  r->y -= t;
  r->w += vstrip;
  r->h += t + s + hstrip;
}

window_t *create_window2(windef_t const *def, irect16_t const *r, window_t *parent) {
  irect16_t rect = {r->x, r->y, def->w, def->h};
  window_t *win = create_window(def->text, def->flags, &rect, parent, def->class_name, 0, NULL);
  win->id = def->id;
  return win;
}

// Load child windows from definition array
void load_window_children(window_t *win, windef_t const *def) {
  int x = WINDOW_PADDING;
  int y = WINDOW_PADDING;
  for (; def->class_name; def++) {
    int w = def->w == -1 ? win->frame.w - WINDOW_PADDING*2 : def->w;
    int h = def->h == 0 ? CONTROL_HEIGHT : def->h;
    if (x + w > win->frame.w - WINDOW_PADDING || streq(def->class_name, "space")) {
      x = WINDOW_PADDING;
      for (window_t *child = win->children; child; child = child->next) {
        y = MAX(y, child->frame.y + child->frame.h);
      }
      y += LINE_PADDING;
    }
    if (streq(def->class_name, "space"))
      continue;
    window_t *item = create_window2(def, MAKERECT(x, y, w, h), win);
    if (item) {
      x += item->frame.w + LINE_PADDING;
    }
  }
}

// Create a window from a form_def_t, instantiating all child controls from
// def->children before firing evCreate on the parent.
// This allows the window proc to find its children already in place during
// evCreate, analogous to WinAPI CreateDialogIndirect behaviour.
static void create_form_children(window_t *parent, const form_ctrl_def_t *children,
                                 int child_count);

static void propagate_database_message(window_t *win, database_t *db) {
  if (!win || !db) return;

  send_message(win, evSetDatabase, 0, db);

  for (window_t *child = win->children; child; child = child->next)
    propagate_database_message(child, db);

  toolbar_state_t *tb = window_toolbar_state(win);
  for (window_t *child = tb ? tb->children : NULL; child; child = child->next)
    propagate_database_message(child, db);
}

static bool form_children_use_parent_links(const form_ctrl_def_t *children, int child_count) {
  if (!children || child_count <= 0) return false;
  for (int i = 0; i < child_count; i++) {
    if (children[i].parent != 0)
      return true;
  }
  return false;
}

static bool form_children_have_parent(const form_ctrl_def_t *children, int child_count,
                                      uint32_t parent_id) {
  if (!children || child_count <= 0 || parent_id == 0) return false;
  for (int i = 0; i < child_count; i++) {
    if (children[i].parent == parent_id)
      return true;
  }
  return false;
}

static void warn_missing_form_class(const form_ctrl_def_t *cd,
                                    const char *scope,
                                    uint32_t parent_id) {
  if (!cd || !scope) return;
  fprintf(stderr,
          "create_window_from_form: class '%s' not found (scope=%s, id=%u, name=%s, parent=%u)\n",
          cd->class_name ? cd->class_name : "<null>",
          scope,
          (unsigned)cd->id,
          cd->name ? cd->name : "<null>",
          (unsigned)parent_id);
}

static void create_form_children_flat(window_t *parent, const form_ctrl_def_t *children,
                                      int child_count, uint32_t parent_id) {
  if (!parent || !children || child_count <= 0) return;

  for (int i = 0; i < child_count; i++) {
    const form_ctrl_def_t *cd = &children[i];
    if (cd->parent != parent_id) {
      continue;
    }

    winproc_t cp = find_window_class_proc(cd->class_name);
    if (!cp) {
      warn_missing_form_class(cd, "flat", parent_id);
      continue;
    }

    // Apply class defaults for dimensions and flags
    const fe_component_desc_t *class_desc = find_window_class_desc(cd->class_name);
    int16_t child_w = cd->size.w;
    int16_t child_h = cd->size.h;
    flags_t child_flags = cd->flags;
    uint8_t child_h_align = cd->h_align;
    uint8_t child_v_align = cd->v_align;
    
    if (class_desc) {
      // Apply default dimensions if not explicitly specified
      if (child_w == 0 && class_desc->default_layout_size.w > 0)
        child_w = class_desc->default_layout_size.w;
      if (child_h == 0 && class_desc->default_layout_size.h > 0)
        child_h = class_desc->default_layout_size.h;
      
      // Merge class default flags with instance flags
      child_flags |= class_desc->default_flags;

      // Use class default alignment if not explicitly set
      if (child_h_align == 0)
        child_h_align = class_desc->default_h_align;
      if (child_v_align == 0)
        child_v_align = class_desc->default_v_align;
    }

    irect16_t child_frame = {0, 0, child_w, child_h};
    window_t *child = create_window(cd->text ? ui_tr(cd->text) : "", child_flags,
                                    &child_frame, parent, cp, 0, (void *)cd);
    if (!child) continue;
    
    child->id = cd->id;
    window_set_style(child, cd->name, cd->style_class);   // name= is the #id, class= the classes
    child->context_menu = cd->context_menu;
    child->context_menu_count = cd->context_menu_count;
    child->layout.h_align = child_h_align;
    child->layout.v_align = child_v_align;
    child->layout.layout_margin = cd->margin;
    // A control's own padding (a Card's, from the theme) stands unless the form declares one;
    // a container's spacing and padding stand when its style sheet supplies them (layout_sheet).
    if ((cd->padding.x || cd->padding.y || cd->padding.w || cd->padding.h) && !(child->layout.layout_sheet & LAYOUT_SHEET_PADDING))
      child->layout.layout_padding = cd->padding;
    if (!(child->layout.layout_sheet & LAYOUT_SHEET_SPACING)) child->layout.layout_spacing = cd->layout_spacing;
    if (cd->placeholder) send_message(child, edSetPlaceholder, 0, (void *)ui_tr(cd->placeholder));
    if (cd->target && !cd->target_message) send_message(child, edSetList, cd->target, NULL);
    if (cd->icon) send_message(child, btnSetIconName, 0, (void *)cd->icon);
    if (cd->tooltip) send_message(child, btnSetTooltip, 0, (void *)ui_tr(cd->tooltip));

    if (form_children_have_parent(children, child_count, child->id))
      create_form_children_flat(child, children, child_count, child->id);

    if (child->flags & WINDOW_AUTO_LAYOUT)
      window_layout_sync(child);
  }

  // Propagate WINDOW_FLEXSPACE from children to parent
  // This allows flexible controls (like reportview/multiedit) to automatically
  // make their container windows flexible without explicit flags in XML
  if (parent && parent->children) {
    bool any_child_flexspace = false;
    for (window_t *child = parent->children; child; child = child->next) {
      if (layout_child_flex_affects_parent(parent, child)) {
        any_child_flexspace = true;
        break;
      }
    }
    if (any_child_flexspace && !(parent->flags & WINDOW_FLEXSPACE)) {
      parent->flags |= WINDOW_FLEXSPACE;
    }
  }
}

static void bind_form_source_databases(window_t *win, const form_ctrl_def_t *children, int count) {
  for (int i = 0; i < count; i++) {
    const form_ctrl_def_t *cd = &children[i];
    const char *dot = cd->source ? strchr(cd->source, '.') : NULL;
    if (cd->children && cd->child_count) bind_form_source_databases(win, cd->children, cd->child_count);
    if (!dot || dot == cd->source) continue;
    size_t length = (size_t)(dot - cd->source);
    char name[128];
    if (length >= sizeof(name)) {
      fprintf(stderr, "[window] invalid form database source win=%u id=%u source=%s\n", win->id, cd->id, cd->source);
      fflush(stderr);
      continue;
    }
    memcpy(name, cd->source, length); name[length] = 0;
    database_t *db = get_database_by_name(name);
    window_t *control = get_window_item(win, cd->id);
    if (db && control) send_message(control, evSetDatabase, 0, db);
  }
}

window_t *create_window_from_form(form_def_t const *def, int x, int y,
                                  window_t *parent, winproc_t proc,
                                  hinstance_t hinstance, void *lparam) {
  if (!def || !proc) return NULL;
  

  
  if (!(def->flags & WINDOW_AUTO_LAYOUT) && def->child_count > 0) {
    fprintf(stderr, "create_window_from_form: forms with children require auto_layout=true\n");
    return NULL;
  }

  // Resolve CW_USEDEFAULT for root windows: cascade down from the configured
  // default origin.
  // Loop until we find a position not already occupied by another root window,
  // so that windows always cascade rather than stacking on top of each other.
  if (!parent && (x == CW_USEDEFAULT || y == CW_USEDEFAULT)) {
    int nx = g_ui_runtime.default_window_x;
    int ny = g_ui_runtime.default_window_y;
    bool occupied = true;
    while (occupied) {
      occupied = false;
      for (window_t *w = g_ui_runtime.windows; w; w = w->next) {
        if (!w->parent && w->frame.x == nx && w->frame.y == ny) {
          occupied = true;
          nx += DEFAULT_WINDOW_CASCADE_X;
          ny += DEFAULT_WINDOW_CASCADE_Y;
          break;
        }
      }
    }
    if (x == CW_USEDEFAULT) x = nx;
    if (y == CW_USEDEFAULT) y = ny;
  }

  irect16_t r = {x, y, def->width, def->height};

  // Allocate the parent window without sending evCreate yet.
  // Declarative forms (those with an id) are resources: their title and
  // texts translate in the form's catalog context. Plain create_window()
  // titles are the caller's text and stay as given.
  const char *outer_context = ui_get_string_context();
  if (def->id) ui_set_string_context(def->id);
  const char *title = def->name ? def->name : "";
  // The app's sheet comes with its forms, as a page's with its <link>.
  hinstance_t owner = parent ? parent->hinstance : hinstance;
  if (def->stylesheet && !ui_has_instance_stylesheet(owner))
    ui_set_instance_stylesheet(owner, def->stylesheet, def->stylesheet_origin);
  window_t *win = alloc_window(def->id ? ui_tr(title) : title, def->flags, &r, parent, proc, hinstance);
  if (!win) { ui_set_string_context(outer_context); return NULL; }

  win->role = def->role;
  if (def->toolbar_items || def->toolbar_count || def->pane_toolbar_count || def->pane_toolbar_replace) {
    if (!win->pages) win->pages = calloc(1, sizeof(*win->pages));
    if (win->pages) {
      win->pages->toolbar_items = (const toolbar_item_t *)def->toolbar_items;
      win->pages->toolbar_count = def->toolbar_count;
      win->pages->pane_toolbar_items = def->pane_toolbar_items;
      win->pages->pane_toolbar_count = def->pane_toolbar_count;
      win->pages->pane_toolbar_replace = def->pane_toolbar_replace;
    } else {
      fprintf(stderr, "[window] page toolbar allocation failed win=%u\n", win->id);
      fflush(stderr);
    }
  }

  
  if (def->flags & WINDOW_AUTO_LAYOUT)
    win->flags |= WINDOW_AUTO_LAYOUT;
  win->flags &= ~WINDOW_STACK_HORIZONTAL;
  win->layout.layout_spacing    = def->layout_spacing;
  win->layout.layout_padding    = def->padding;
  win->layout.layout_margin     = def->margin;
  // Removed: forced spacing override - respect explicit spacing=0 from forms

  // Instantiate child controls before the parent proc receives evCreate.
  // Children inherit hinstance from the parent (pass 0 = inherit).

  create_form_children(win, def->children, def->child_count);

  if (def->toolbar_style && (win->flags & WINDOW_TOOLBAR))
    send_message(win, tbModifyStyle, def->toolbar_style, (void *)(uintptr_t)def->toolbar_style);
  // Auto-populate toolbar if defined
  if (def->toolbar_items && def->toolbar_count > 0 && (win->flags & WINDOW_TOOLBAR)) {
    send_message(win, tbSetItems, (uint32_t)def->toolbar_count, (void *)def->toolbar_items);
  }
  ui_set_string_context(outer_context);

  // Propagate the global database context through the full child tree.
  // Controls that care consume evSetDatabase; all other recipients ignore it.
  database_t *effective_db = ui_get_database();
  if (effective_db) {
    for (window_t *child = win->children; child; child = child->next)
      propagate_database_message(child, effective_db);
  }

  // Explicit sources take precedence over the inherited database.
  bind_form_source_databases(win, def->children, def->child_count);

  if (win->flags & WINDOW_AUTO_LAYOUT)
    window_layout_sync(win);

  // Now notify the parent that creation (with children already present) is complete.
  send_message(win, evCreate, 0, lparam);
  if (win->flags & WINDOW_AUTO_LAYOUT)
    window_layout_sync(win);
  // For root windows (no parent), check whether the proc destroyed the window
  // during evCreate (e.g. end_dialog called from within the proc).
  // Child windows are in parent->children, not the global list, so skip the
  // check for them — child self-destruction during create is not a supported pattern.
  if (!parent && !is_window(win)) return NULL;
  if (parent) invalidate_window(win);
  return win;
}

bool set_host_page_toolbars(window_t *host, bool shown) {
  if (!host || host->role != WINDOW_ROLE_HOST || (!host->pages && !(host->pages = calloc(1, sizeof(*host->pages))))) {
    fprintf(stderr, "[window] set_host_page_toolbars rejected host=%p role=%d\n", (void *)host, host ? (int)host->role : -1);
    fflush(stderr);
    return false;
  }
  host->pages->page_toolbars_hidden = !shown;
  return true;
}

bool set_host_page(window_t *host, window_t *page) {
  if (!host || host->role != WINDOW_ROLE_HOST) {
    fprintf(stderr, "[window] set_host_page rejected host=%p role=%d\n",
            (void *)host, host ? (int)host->role : -1);
    fflush(stderr);
    return false;
  }
  if (page && page->role != WINDOW_ROLE_PAGE) {
    fprintf(stderr, "[window] set_host_page rejected page=%p role=%d\n",
            (void *)page, (int)page->role);
    fflush(stderr);
    return false;
  }
  if (window_active_page(host) == page) return true;
  if (!host->pages && !(host->pages = calloc(1, sizeof(*host->pages)))) {
    fprintf(stderr, "[window] set_host_page rejected host=%u: link allocation failed\n", host->id);
    fflush(stderr);
    return false;
  }
  if (page && !page->pages && !(page->pages = calloc(1, sizeof(*page->pages)))) {
    fprintf(stderr, "[window] set_host_page rejected page=%u: link allocation failed\n", page->id);
    fflush(stderr);
    return false;
  }

  if (page && window_page_host(page) && window_page_host(page) != host)
    set_host_page(window_page_host(page), NULL);

  if (window_active_page(host)) {
    send_message(window_active_page(host), evDeactivate, 0, host);
    window_active_page(host)->pages->host = NULL;
  }
  host->pages->active_page = page;
  // The host's own items (a title, say) lead; the active page contributes the rest.
  int own = host->pages->toolbar_count, contributed = page && !host->pages->page_toolbars_hidden ? page->pages->toolbar_count : 0;
  toolbar_item_t *items = own + contributed ? calloc((size_t)(own + contributed), sizeof(*items)) : NULL;
  if (own + contributed && !items) {
    fprintf(stderr, "[window] set_host_page toolbar allocation failed host=%u count=%d\n", host->id, own + contributed);
    fflush(stderr);
  }
  if (items && own) memcpy(items, host->pages->toolbar_items, (size_t)own * sizeof(*items));
  if (items && contributed) memcpy(items + own, page->pages->toolbar_items, (size_t)contributed * sizeof(*items));
  send_message(host, tbSetItems, items ? (uint32_t)(own + contributed) : 0, items);
  free(items);
  if (page) {
    page->pages->host = host;
    send_message(page, evActivate, 0, host);
  }
  invalidate_window(host);
  return true;
}

static void create_form_children(window_t *parent, const form_ctrl_def_t *children,
                                 int child_count) {
  if (!parent || !children || child_count <= 0) return;

  if (form_children_use_parent_links(children, child_count)) {
    create_form_children_flat(parent, children, child_count, 0);
    return;
  }
  
  for (int i = 0; i < child_count; i++) {
    const form_ctrl_def_t *cd = &children[i];
    winproc_t cp = find_window_class_proc(cd->class_name);
    if (!cp) {
      warn_missing_form_class(cd, "tree", cd->parent);
      continue;
    }

    // Phase 3: Apply class defaults for width/height when form doesn't specify (0).
    // Get class descriptor to check for default dimensions.
    const fe_component_desc_t *class_desc = find_window_class_desc(cd->class_name);
    int16_t effective_w = cd->size.w;
    int16_t effective_h = cd->size.h;
    flags_t child_flags = cd->flags;
    uint8_t child_h_align = cd->h_align;
    uint8_t child_v_align = cd->v_align;
    if (class_desc) {
      if (effective_w == 0 && class_desc->default_layout_size.w > 0)
        effective_w = class_desc->default_layout_size.w;
      if (effective_h == 0 && class_desc->default_layout_size.h > 0)
        effective_h = class_desc->default_layout_size.h;
      child_flags |= class_desc->default_flags;
      if (child_h_align == 0)
        child_h_align = class_desc->default_h_align;
      if (child_v_align == 0)
        child_v_align = class_desc->default_v_align;
    }

    irect16_t child_frame = {0, 0, effective_w, effective_h};
    window_t *child = create_window(cd->text ? ui_tr(cd->text) : "", child_flags,
                                    &child_frame, parent, cp, 0, (void *)cd);
    if (!child) continue;
    child->id = cd->id;
    window_set_style(child, cd->name, cd->style_class);   // name= is the #id, class= the classes
    child->context_menu = cd->context_menu;
    child->context_menu_count = cd->context_menu_count;
    child->layout.h_align = child_h_align;
    child->layout.v_align = child_v_align;
    child->layout.layout_margin = cd->margin;
    // A control's own padding (a Card's, from the theme) stands unless the form declares one;
    // a container's spacing and padding stand when its style sheet supplies them (layout_sheet).
    if ((cd->padding.x || cd->padding.y || cd->padding.w || cd->padding.h) && !(child->layout.layout_sheet & LAYOUT_SHEET_PADDING))
      child->layout.layout_padding = cd->padding;
    if (!(child->layout.layout_sheet & LAYOUT_SHEET_SPACING)) child->layout.layout_spacing = cd->layout_spacing;
    if (cd->placeholder) send_message(child, edSetPlaceholder, 0, (void *)ui_tr(cd->placeholder));
    if (cd->target && !cd->target_message) send_message(child, edSetList, cd->target, NULL);
    if (cd->icon) send_message(child, btnSetIconName, 0, (void *)cd->icon);
    if (cd->tooltip) send_message(child, btnSetTooltip, 0, (void *)ui_tr(cd->tooltip));

    if (cd->children && cd->child_count > 0)
      create_form_children(child, cd->children, cd->child_count);

    if (child->flags & WINDOW_AUTO_LAYOUT)
      window_layout_sync(child);
  }

  // Propagate WINDOW_FLEXSPACE from children to parent
  if (parent && parent->children) {
    bool any_child_flexspace = false;
    for (window_t *child = parent->children; child; child = child->next) {
      if (layout_child_flex_affects_parent(parent, child)) {
        any_child_flexspace = true;
        break;
      }
    }
    if (any_child_flexspace && !(parent->flags & WINDOW_FLEXSPACE)) {
      parent->flags |= WINDOW_FLEXSPACE;
    }
  }
}

static bool window_contains_window(window_t *owner, window_t *child) {
  for (; child; child = child->parent ? child->parent : window_lifetime_parent(child)) if (child == owner) return true;
  return false;
}

// Show or hide window
void set_window_title(window_t *win, const char *title) {
  if (!win) {
    fprintf(stderr, "[window] set_window_title rejected: no window title=%s\n", title ? title : "");
    fflush(stderr);
    return;
  }
  bool was_empty = !win->title[0];
  snprintf(win->title, sizeof(win->title), "%s", title ? title : "");
  if ((win->flags & LABEL_COLLAPSE_EMPTY) && was_empty != !win->title[0]) {
    if (!win->title[0]) win->frame = R(0, 0, 0, 0);
    for (window_t *parent = win->parent; parent; parent = parent->parent)
      window_layout_sync(parent);
  }
  toolbar_relayout(win);  // a TOOLBAR_ITEM_TITLE measures the title
  invalidate_window(win);
  mdi_window_changed(win);
}

void set_window_subtitle(window_t *win, const char *subtitle) {
  if (!win) {
    fprintf(stderr, "[window] set_window_subtitle rejected: no window subtitle=%s\n", subtitle ? subtitle : "");
    fflush(stderr);
    return;
  }
  snprintf(win->subtitle, sizeof(win->subtitle), "%s", subtitle ? subtitle : "");
  toolbar_relayout(win);
  invalidate_window(win);
}

void show_window(window_t *win, bool visible) {
  bool changed = ((win->flags & WINDOW_STATE_VISIBLE) != 0) != visible;
  if (!visible) {
    dock_cancel_window(win);
    if (window_contains_window(win, g_ui_runtime.focused)) set_focus(NULL);
    bool dragging_copy = win->parent && window_lift_is_copy(g_ui_runtime.captured);
    if (!dragging_copy && window_contains_window(win, g_ui_runtime.captured)) {
      send_message(g_ui_runtime.captured, evPointerCancel, 0, NULL);
      set_capture(NULL);
    }
    if (window_contains_window(win, g_ui_runtime.tracked)) track_mouse(NULL);
  } else {
    window_set_state(win, WINDOW_STATE_VISIBLE, true);
    move_to_top(win);
    if (!(win->flags & WINDOW_NOACTIVATE) && window_is_visible(win) && window_is_enabled(win))
      set_focus(win);
  }
  window_set_state(win, WINDOW_STATE_VISIBLE, visible);
  if (changed) {
    for (window_t *parent = win->parent; parent; parent = parent->parent)
      window_layout_sync(parent);
    if (win->parent) invalidate_window(win->parent);
  }
  if (win->dock && win->parent) {
    dock_layout(win->parent, get_client_rect(win->parent));
    send_message(win->parent, evDockChanged, 0, NULL);
    invalidate_window(win->parent);
  }
  post_message(win, evShowWindow, visible, NULL);
  if (window_is_maximized(win)) sync_desktop_window();
  if (!visible) request_composite();
  else if (g_ui_runtime.running && get_root_window(win) && !window_has_surface(get_root_window(win)))
    invalidate_window(win);
}

// Check membership without dereferencing a potentially destroyed pointer.
extern bool is_valid_window_ptr(window_t *target, window_t *list);
bool is_window(window_t *win) {
  return win && is_valid_window_ptr(win, g_ui_runtime.windows);
}

// Enable or disable window
void enable_window(window_t *win, bool enable) {
  if (!enable && g_ui_runtime.focused == win) {
    set_focus(NULL);
  }
  window_set_state(win, WINDOW_STATE_DISABLED, !enable);
  invalidate_window(win);
}
