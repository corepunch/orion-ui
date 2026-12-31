// Message queue and dispatch implementation
// Extracted from mapview/window.c

#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <stdarg.h>
#include <stdio.h>
#include <math.h>

#include "user.h"
#include "messages.h"
#include "draw.h"
#include "scrollbar.h"
#include "toolbar.h"
#include "dock.h"
#include "page_host.h"
#include "page.h"
#include "theme.h"
#include "animation.h"
#include <orion/kernel/renderer.h>
#include <orion/kernel/http.h>

#define CONTAINS(x, y, x1, y1, w1, h1) \
((x1) <= (x) && (y1) <= (y) && (x1) + (w1) > (x) && (y1) + (h1) > (y))

// Message queue structure for Orion-posted messages only.
typedef struct {
  window_t *target;
  uint32_t msg;
  uint32_t wparam;
  void *lparam;
} msg_t;

static struct {
  uint8_t read, write;
  msg_t messages[0x100];
} queue = {0};

// Free framework-owned asynchronous payloads attached to queue messages.
// Currently only HTTP progress snapshots are queue-owned.
static void free_posted_lparam(uint32_t msg, void *lparam) {
  if (!lparam) return;
  if (msg == evHttpProgress)
    free(lparam);
}
static void discard_posted_lparam(uint32_t msg, void *lparam) {
  if (msg == evHttpDone) http_response_free(lparam);
  else free_posted_lparam(msg, lparam);
}
// Window hooks
typedef struct winhook_s {
  winhook_func_t func;
  uint32_t msg;
  void *userdata;
  struct winhook_s *next;
} winhook_t;

static winhook_t *g_hooks = NULL;

// External references

// Forward declarations for kernel/event.c helpers.
// wake_event_loop() posts a sentinel to make get_message() return 0 (loop exit).
extern void wake_event_loop(void);
// dispatch_message() routes a platform or Orion event to its target window proc.
void dispatch_message(ui_event_t *evt);
// Forward declarations for kernel/init.c per-frame rendering.
extern void ui_begin_frame(void);
extern void ui_end_frame(void);

// Forward declarations
extern void draw_panel(window_t const *win);
extern void draw_window_controls(window_t *win);
extern void draw_statusbar(window_t *win, const char *text);
extern void draw_button(irect16_t r, int dx, int dy, bool pressed);
extern void set_fullscreen(void);
extern window_t *get_root_window(window_t *window);

// Forward declarations for kernel/event.c helpers.
extern void wake_event_loop(void);
void dispatch_message(ui_event_t *evt);
// Forward declarations for kernel/init.c per-frame rendering.
extern void ui_begin_frame(void);
extern void ui_end_frame(void);

extern int titlebar_height(window_t const *win);
extern int statusbar_height(window_t const *win);
// Returns win's frame rect in absolute screen coordinates.
// For root windows, frame.x/y are already screen-absolute.
// For child windows, frame.x/y are root-client-space coords; they are mapped
// to screen by adding the root's screen origin and the root's non-client height.
// root_titlebar_h should be titlebar_height(root) — callers that already have
// it pass it in to avoid recomputing.
static irect16_t win_frame_in_screen(window_t *win, window_t *root, int root_titlebar_h) {
  (void)root;
  (void)root_titlebar_h;
  return (irect16_t){
    window_screen_x(win),
    window_screen_y(win),
    win->frame.w,
    win->frame.h
  };
}

// Register a window hook
void register_window_hook(uint32_t msg, winhook_func_t func, void *userdata) {
  winhook_t *hook = malloc(sizeof(winhook_t));
  hook->func = func;
  hook->msg = msg;
  hook->userdata = userdata;
  hook->next = g_hooks;
  g_hooks = hook;
}

// De-register a window hook
void deregister_window_hook(uint32_t msg, winhook_func_t func, void *userdata) {
  if (!g_hooks) return;
  while (g_hooks && msg == g_hooks->msg && func == g_hooks->func && userdata == g_hooks->userdata) {
    winhook_t *h = g_hooks;
    g_hooks = g_hooks->next;
    free(h);
  }
  for (winhook_t *w=g_hooks?g_hooks->next:NULL,*p=g_hooks;w;w=w->next,p=p->next) {
    if (msg == w->msg && func == w->func && userdata == w->userdata) {
      winhook_t *h = w;
      p->next = w->next;
      free(h);
    }
  }
}

// Remove window from hooks
void remove_from_global_hooks(window_t *win) {
  if (!g_hooks) return;
  while (g_hooks && win == g_hooks->userdata) {
    winhook_t *h = g_hooks;
    g_hooks = g_hooks->next;
    free(h);
  }
  for (winhook_t *w=g_hooks?g_hooks->next:NULL,*p=g_hooks;w;w=w->next,p=p->next) {
    if (w->userdata == win) {
      winhook_t *h = w;
      p->next = w->next;
      free(h);
    }
  }
}

// Clean up all hooks (called on shutdown)
void cleanup_all_hooks(void) {
  while (g_hooks) {
    winhook_t *next = g_hooks->next;
    free(g_hooks);
    g_hooks = next;
  }
  g_hooks = NULL;  // Ensure it's NULL for idempotency
}

void reset_message_queue(void) {
  memset(&queue, 0, sizeof(queue));
}

// Remove window from message queue
void remove_from_global_queue(window_t *win) {
  for (uint8_t w = queue.write, r = queue.read; r != w; r++) {
    if (queue.messages[r].target == win) {
      queue.messages[r].target = NULL;
    }
  }
}

static bool parent_notify_message(uint32_t msg) {
  switch (msg) {
    case evLeftButtonDown:
    case evLeftButtonDoubleClick:
    case evLeftButtonUp:
    case evRightButtonDown:
    case evRightButtonUp:
    case evMiddleButtonDown:
    case evMiddleButtonUp:
    case evMouseMove:
    case evKeyDown:
    case evKeyUp:
    case evTextInput:
      return true;
    default:
      return false;
  }
}

// Bind the current offscreen target. evPaint cannot assume the matching
// evNCPaint just ran: another root (menu popup, tooltip) can paint in between
// and leave its FBO bound. A rounded pane redirects its entire subtree.
static bool bind_root_surface(window_t *root) {
  if (!root) {
    fprintf(stderr, "[ui] root surface rejected: root window unavailable\n");
    fflush(stderr);
    return false;
  }
  window_t *target = get_draw_surface(root);
  window_surface_t *surf = window_surface_ensure(target);
  if (!surf || !R_EnsureWindowTarget(&surf->fbo, &surf->tex, &surf->w, &surf->h,
                                     ui_surface_px(target->frame.w), ui_surface_px(target->frame.h)))
    return false;
  R_BindWindowTarget(surf->fbo);
  R_SetFramebufferSRGB(false);   // surfaces hold sRGB bytes and blend in them, as CSS composites
  set_viewport_for_fbo(root);
  return true;
}

// Paint orchestration for lifted windows lives in paint.c.
bool paint_lifted_now(const window_t *win);
void paint_lift_shadow(window_t *root, window_t *win);
void paint_drag_visuals(window_t *root);
#define lifted_now paint_lifted_now

static bool paints_above_siblings(window_t *win) {
  return dock_is_floating(win) || win->role == WINDOW_ROLE_MDICLIENT;
}

static irect16_t isect_rect(irect16_t a, irect16_t b) {
  int left = MAX(a.x, b.x), top = MAX(a.y, b.y);
  int right = MIN(a.x + a.w, b.x + b.w), bottom = MIN(a.y + a.h, b.y + b.h);
  return R(left, top, MAX(0, right - left), MAX(0, bottom - top));
}

static intptr_t send_message_impl(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);

// Draws the `source` part of a redirected surface into the visual's rect. Surfaces are stored
// bottom row first, so the vertical texture coordinates run upwards.
static void paint_visual(const window_surface_t *surf, const window_visual_t *v, int w, int h, int x, int y) {
  if (!surf || !surf->tex || w <= 0 || h <= 0 || !(v->opacity > 0)) return;
  irect16_t r = R(x + (int)lroundf(v->rect.x), y + (int)lroundf(v->rect.y), 0, 0);
  r.w = (int16_t)(x + (int)lroundf(v->rect.x + v->rect.w) - r.x);
  r.h = (int16_t)(y + (int)lroundf(v->rect.y + v->rect.h) - r.y);
  if (r.w <= 0 || r.h <= 0) return;
  float u0 = v->source.x / w, u1 = (v->source.x + v->source.w) / w;
  float v0 = 1 - v->source.y / h, v1 = 1 - (v->source.y + v->source.h) / h;
  uint8_t alpha = (uint8_t)lroundf(fminf(1, v->opacity) * 255);
  draw_sprite_region((int)surf->tex, r, UV_RECT(u0, v0, u1, v1), color_with_alpha(0xffffff, alpha), 0);
}

// Send message to window (synchronous). While the window handles it, icon lookups resolve in
// its application instance's directories; instance-less windows inherit the sender's scope.
intptr_t send_message(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  if (!win) return false;
  hinstance_t scope = svg_icon_scope();
  window_t *context_owner = win;
  while (context_owner && !context_owner->database_context) context_owner = context_owner->parent;
  database_t *previous_db = db_set_message_context(context_owner ? context_owner->database_context : NULL);
  database_t *message_db = context_owner ? context_owner->database_context : NULL;
  db_message_retain(message_db);
  if (win->hinstance) svg_set_icon_scope(win->hinstance);
  intptr_t result = send_message_impl(win, msg, wparam, lparam);
  svg_set_icon_scope(scope);
  db_set_message_context(previous_db);
  db_message_release(message_db);
  return result;
}

static intptr_t send_message_impl(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  if (!win) return false;
  if (msg == evMouseZoom && (!lparam || !isfinite(*(const float *)lparam) || *(const float *)lparam <= 0)) {
    fprintf(stderr, "[input] invalid mouse zoom win=%u scale=%f\n", win->id, lparam ? *(const float *)lparam : 0);
    fflush(stderr); return false;
  }
  irect16_t const *frame = &win->frame;
  window_t *root = get_root_window(win);
  intptr_t value = 0;
  irect16_t paint_clip = {0};
  window_t *previous_surface = NULL;
  bool rounded_pane = msg == evPaint && g_ui_runtime.running && win->parent &&
                      ui_radius("TabView::tab") > 0 && page_is_pane(win);
  // A rounded pane, or a child with a compositor visual, paints its subtree into its own surface.
  window_visual_t visual;
  bool has_visual = msg == evPaint && g_ui_runtime.running && win->parent && window_get_visual(win, &visual);
  // A cached window (≈ WPF BitmapCache) paints into its surface once and is composited from it after.
  bool cached = msg == evPaint && g_ui_runtime.running && win->parent && window_is_cached(win);
  bool reuse = cached && window_cache_current(win);
  bool redirected = rounded_pane || has_visual || cached;
  // Call registered hooks
  for (winhook_t *hook = g_hooks; hook; hook = hook->next) {
    if (msg == hook->msg) {
      hook->func(win, msg, wparam, lparam, hook->userdata);
    }
  }
  if (page_handle_message(win, msg, wparam, lparam, &value)) return value;
  if (msg == evAnimate) {
    bool stepped = window_animation_step(win);
    if (is_window(win)) stepped |= scrollbar_animation_step(win);
    if (!is_window(win)) return stepped;
    value = win->proc(win, msg, wparam, lparam);
    return value || stepped;
  }
  // Handle special messages
  switch (msg) {
    case evHScroll:
    case evVScroll:
      if (win->scroll_content.enabled) {
        scroll_info_t si = {.fMask = SIF_POS, .nPos = (int)wparam};
        int axis = msg == evHScroll ? SB_HORZ : SB_VERT;
        set_scroll_info(win, axis, &si, false);
        wparam = get_scroll_pos(win, axis);
        invalidate_window(win);
      }
      break;
    case evCommand:
      if (page_host_command(win, wparam, lparam)) return true;
      break;
    case evSetFocus:
      if (g_ui_runtime.focused == win && page_host_selection(win))
        page_host_select(win, page_host_selection(win));
      break;
    case evResize:
      window_sync_scroll_content(win);
      page_host_layout(win);
      if (win->flags & WINDOW_TOOLBAR) toolbar_handle_message(win, msg, wparam, lparam);
      layout_docked_toolbars(win, get_client_rect(win));
      break;
    case evNCPaint:
      // Skip OpenGL calls if graphics aren't initialized (e.g., in tests)
      if (g_ui_runtime.running) {
        if (!bind_root_surface(root)) return false;
        if (win == root && (win->flags & WINDOW_TRANSPARENT) && wparam == 0)
          R_ClearWindowTarget(window_surface(root)->fbo);
        R_BindWindowTarget(window_surface(get_draw_surface(root))->fbo);
        set_viewport_for_fbo(root);
        bool floating_toolbar = toolbar_owns_floating_chrome(win);
        if (!floating_toolbar && !(win->flags&WINDOW_TRANSPARENT) && wparam == 0) {
          draw_panel(win);
        }
        if (caption_extent(win->flags) > 0) {
          draw_window_controls(win);
        }
        // Whole floating toolbar surfaces are painted over siblings in
        // evPaint, not here underneath them as another rectangular panel.
        if (!floating_toolbar) toolbar_draw_non_client(win);
        if (win->flags&WINDOW_STATUSBAR) {
          draw_statusbar(win, win->statusbar_text);
        }
      }
      break;
    case evPaint:
      // Skip OpenGL calls if graphics aren't initialized (e.g., in tests)
      if (g_ui_runtime.running) {
        if (redirected) previous_surface = set_draw_surface(win);
        if (!bind_root_surface(root)) {
          if (redirected) set_draw_surface(previous_surface);
          return false;
        }
        if (redirected && !reuse) R_ClearWindowTarget(window_surface(win)->fbo);
        if (lifted_now(win)) paint_lift_shadow(root, win);
        if (win->parent && (win->flags & WINDOW_TOOLBAR)) toolbar_draw_non_client(win);
        int t = titlebar_height(root);
        // Shift projection so that (0,0) in drawing space maps to the top-left
        // of the window's own client area.  For root windows (no parent),
        // cx=cy=0 and the projection is unchanged (backward compat).  For child
        // windows, cx/cy equal the child's frame.x/y so that drawing at (0,0)
        // appears at the child's screen position rather than at the root's
        // client origin.
        int lift_x, lift_y;
        bool lifted = window_lift_offset(win, &lift_x, &lift_y);
        int cx = 0;
        int cy = 0;
        if (win->parent) {
          cx = window_screen_x(win) - window_screen_x(root) + lift_x;
          cy = window_screen_y(win) + titlebar_height(win) - (window_screen_y(root) + t) + lift_y;
        }
        int scroll_x = (win->parent || win->scroll_content.enabled) ? 0 : win->hscroll.pos;
        int scroll_y = (win->parent || win->scroll_content.enabled) ? 0 : win->vscroll.pos;
        set_projection(scroll_x - cx, -t - cy + scroll_y,
                       root->frame.w + scroll_x - cx,
                       root->frame.h - t - cy + scroll_y);
        // In place, clip to this window and every ancestor. A lifted window
        // (or a descendant of one) is clipped to the root and its own shifted
        // client, so the copy can leave the parent it still belongs to.
        irect16_t clip = R(0, 0, root->frame.w, root->frame.h);
        if (lifted && win->parent) {
          irect16_t cr = get_client_rect(win);
          cr = rect_offset(cr, window_screen_x(win) - root->frame.x + lift_x,
                           window_screen_y(win) - root->frame.y + titlebar_height(win) + lift_y);
          clip = isect_rect(clip, cr);
        } else {
          for (window_t *owner = win; owner; owner = owner->parent) {
            irect16_t cr = get_client_rect(owner);
            cr = rect_offset(cr, window_screen_x(owner) - root->frame.x,
                             window_screen_y(owner) - root->frame.y + titlebar_height(owner));
            if (owner == win) {   // its own ink overflows its frame; its ancestors still clip it
              irect16_t ink = win->ink_overflow;
              cr = R(cr.x - ink.x, cr.y - ink.y, cr.w + ink.x + ink.w, cr.h + ink.y + ink.h);
            }
            clip = isect_rect(clip, cr);
          }
        }
        paint_clip = clip;
        set_scissor_fbo(root, clip);
        if (win->role == WINDOW_ROLE_PAGE) theme_draw(THEME_PART_PAGE, get_client_rect(win), CTRL_NORMAL);
      }
      break;
    case tbSetButtonInfo:
    case tbGetButtonInfo:
    case tbGetItemRect:
    case tbGetIdealSize:
      return toolbar_handle_message(win, msg, wparam, lparam);
    case tbGetState:
      return toolbar_item_state(win, (int)wparam);
    case tbSetItemColor:
    case tbSetItemIcon:
    case tbFitItem:
    case tbCheckButton:
    case tbSetState:
      return toolbar_handle_message(win, msg, wparam, lparam);
    case tbEnableItem:
    case tbSetItems:
    case tbSetColumns:
    case tbSetStrip:
    case tbSetButtonSize:
    case tbSetOrientation:
    case tbSetStyle:
    case tbModifyStyle:
      (void)toolbar_handle_message(win, msg, wparam, lparam);
      break;
    case evThemeChanged:
      window_invalidate_cache(win);
      break;
    case evStatusBar:
      if (lparam) {
        strncpy(win->statusbar_text, (const char*)lparam, sizeof(win->statusbar_text) - 1);
        win->statusbar_text[sizeof(win->statusbar_text) - 1] = '\0';
        invalidate_window(win);
      }
      break;
  }
  // Intercept mouse events for built-in scrollbars before calling win->proc
  if ((win->flags & (WINDOW_HSCROLL | WINDOW_VSCROLL)) &&
      (msg == evLeftButtonDown ||
       msg == evLeftButtonDoubleClick ||
       msg == evMouseMove ||
       msg == evLeftButtonUp)) {
    if (scrollbar_handle_builtin_mouse(win, msg, wparam, lparam)) return true;
  }
  // Non-client input must never reach the document or its child controls.
  if (msg == evLeftButtonDown || msg == evLeftButtonDoubleClick ||
      msg == evLeftButtonUp || msg == evRightButtonDown ||
      msg == evRightButtonUp || msg == evMiddleButtonDown ||
      msg == evMiddleButtonUp || msg == evMouseMove || msg == evWheel || msg == evMouseZoom) {
    ipoint16_t point = {(int16_t)LOWORD(wparam) - win->hscroll.pos,
                       (int16_t)HIWORD(wparam) - win->vscroll.pos};
    if ((win->flags & (WINDOW_HSCROLL | WINDOW_VSCROLL | WINDOW_STATUSBAR)) &&
        g_ui_runtime.captured != win &&
        !rect_contains_point(get_client_rect(win), point)) return true;
  }
  // Scrollbar timers do not consume the window's own timer notifications.
  if ((win->flags & (WINDOW_HSCROLL | WINDOW_VSCROLL)) && msg == evTimer)
    scrollbar_handle_builtin_timer(win, (uint32_t)wparam);
  if (win->parent && parent_notify_message(msg)) {
    parent_notify_t pn = {
      .child = win,
      .child_msg = msg,
      .child_wparam = wparam,
      .child_lparam = lparam,
    };
    if (send_message(win->parent, evParentNotify, 0, &pn))
      return true;
  }
  // The same window-owned matrix defines painting and pointer delivery.
  float saved_projection[16];
  bool view_paint = msg == evPaint && g_ui_runtime.running && window_has_view(win);
  if (view_paint) begin_draw_transform(&win->view->matrix, saved_projection);
  value = reuse ? true : win->proc(win, msg, wparam, lparam);
  if (!is_window(win)) {
    if (view_paint) end_draw_transform(saved_projection);
    return value;
  }
  if (view_paint) {
    end_draw_transform(saved_projection);
    win->proc(win, evPaint, WINDOW_PAINT_OVERLAY, NULL);
  }
  if (!value) {
    switch (msg) {
      case evMouseZoom:
        if (window_has_view(win)) {
          float x = (int16_t)LOWORD(wparam), y = (int16_t)HIWORD(wparam);
          ax_gesture_t zoom = {AX_GESTURE_UPDATE, x, y, x, y, *(const float *)lparam, 0};
          window_view_apply_gesture(win, &zoom);
          return true;
        }
        return false;
      case evGesture:
        if (window_has_view(win)) {
          const ax_gesture_t *gesture = lparam;
          if (!gesture || gesture->phase > AX_GESTURE_CANCEL || !isfinite(gesture->x) || !isfinite(gesture->y) ||
              !isfinite(gesture->previous_x) || !isfinite(gesture->previous_y) ||
              !isfinite(gesture->scale) || gesture->scale <= 0 || !isfinite(gesture->rotation)) {
            fprintf(stderr, "[view] invalid gesture win=%u phase=%u\n", win->id, gesture ? gesture->phase : UINT32_MAX);
            fflush(stderr); return false;
          }
          if (gesture->phase == AX_GESTURE_UPDATE) window_view_apply_gesture(win, gesture);
          return true;
        }
        return scrollbar_handle_builtin_gesture(win, lparam);
      case evPointerCancel:
        // Existing controls release their pressed state without an inside click.
        win->proc(win, evLeftButtonUp, MAKEDWORD(-1, -1), NULL);
        return true;
      case evPaint:
        if (g_ui_runtime.running) dock_paint(win);
        // Floating docks and MDI clients lie over the other children.
        for (window_t *sub = win->children; sub; sub = sub->next) {
          if (window_has_state(sub, WINDOW_STATE_VISIBLE) && !lifted_now(sub) && !paints_above_siblings(sub))
            send_message(sub, evPaint, wparam, lparam);
        }
        for (window_t *sub = win->children; sub; sub = sub->next)
          if (window_has_state(sub, WINDOW_STATE_VISIBLE) && !lifted_now(sub) && paints_above_siblings(sub))
            send_message(sub, evPaint, wparam, lparam);
        break;
      case evWheel:
        // Only drive built-in scrollbars when they are actually visible.
        // If this window can't handle wheel events, bubble to parent (WinAPI behavior).
        // wparam = mouse position MAKEDWORD(x,y), lparam = scroll deltas MAKEDWORD(dx,dy)
        if ((win->flags & (WINDOW_HSCROLL | WINDOW_VSCROLL)) &&
            (win->hscroll.visible || win->vscroll.visible)) {
          scrollbar_handle_builtin_wheel(win, lparam);
        } else if (win->parent) {
          // Bubble wheel event to parent, translating window-local mouse
          // coords from the child's client space into the parent's client space.
          int16_t clx = (int16_t)LOWORD(wparam);
          int16_t cly = (int16_t)HIWORD(wparam);
          uint32_t parent_wp = MAKEDWORD(
            (uint16_t)(clx + win->frame.x - win->hscroll.pos + win->parent->hscroll.pos),
            (uint16_t)(cly + win->frame.y + titlebar_height(win) - win->vscroll.pos + win->parent->vscroll.pos));
          send_message(win->parent, evWheel, parent_wp, lparam);
        }
        break;
      case evPaintStencil:
        break;
      case evResize:
        window_layout_sync(win);
        break;
      case evMeasure: {
        layout_measure_t *m = (layout_measure_t *)lparam;
        // If window has auto-layout, measure its children
        if (m && (win->flags & WINDOW_AUTO_LAYOUT)) {
          layout_measure_window(win, m);
        } else if (m) {
          // Fallback: use existing frame dimensions
          if (m->desired_w <= 0) m->desired_w = frame->w > 0 ? frame->w : 1;
          if (m->desired_h <= 0) m->desired_h = frame->h > 0 ? frame->h : 1;
        }
        if (m) {
          if (m->desired_w <= 0) m->desired_w = frame->w > 0 ? frame->w : 1;
          if (m->desired_h <= 0) m->desired_h = frame->h > 0 ? frame->h : 1;
          value = MAKEDWORD((uint16_t)m->desired_w, (uint16_t)m->desired_h);
        }
        break;
      }
      case evArrange: {
        layout_arrange_t *a = (layout_arrange_t *)lparam;
        if (a) {
          irect16_t r = a->rect;
          if (r.w < 1) r.w = 1;
          if (r.h < 1) r.h = 1;
          win->frame = r;
          send_message(win, evResize, 0, NULL);
          // If this window has auto-layout, sync its children
          window_layout_sync(win);
        }
        value = MAKEDWORD((uint16_t)MAX(1, win->frame.w),
                          (uint16_t)MAX(1, win->frame.h));
        break;
      }
      case evHitTest:
        {
          int x = (int16_t)LOWORD(wparam), y = (int16_t)HIWORD(wparam);
          if (!rect_contains_point(get_client_rect(win), (ipoint16_t){x, y})) break;
          window_t *floating = dock_hit_test(win, (ipoint16_t){x, y});
          if (floating) {
            *(window_t **)lparam = floating;
            send_message(floating, evHitTest, MAKEDWORD(x - floating->frame.x, y - floating->frame.y - titlebar_height(floating)), lparam);
            break;
          }
          window_t *target = window_child_hit_test(win, (ipoint16_t){x, y});
          for (window_t *item = win->children; item; item = item->next) {
            if (!window_has_state(item, WINDOW_STATE_VISIBLE)) continue;
            if (target && item != target) continue;
            irect16_t r = item->frame;
            if (rect_contains_point(r, (ipoint16_t){x, y})) {
              *(window_t **)lparam = item;
              send_message(item, evHitTest,
                           MAKEDWORD((uint16_t)(x - r.x),
                                     (uint16_t)(y - r.y - titlebar_height(item))),
                           lparam);
            }
          }
        }
        break;
      case evNCLeftButtonUp:
        (void)toolbar_handle_notitle_nc_left_button_up(win, wparam);
        break;
      case evCommand:
        break;
    }
  }
  if (msg == evMeasure) {
    layout_measure_t *m = (layout_measure_t *)lparam;
    if (value == true)
      value = 0;
    if (m && m->desired_w > 0 && m->desired_h > 0) {
      value = MAKEDWORD((uint16_t)m->desired_w, (uint16_t)m->desired_h);
    } else if (value) {
      int w = (int)LOWORD((uint32_t)value);
      int h = (int)HIWORD((uint32_t)value);
      if (w < 1) w = 1;
      if (h < 1) h = 1;
      if (m) {
        m->desired_w = w;
        m->desired_h = h;
      }
      value = MAKEDWORD((uint16_t)w, (uint16_t)h);
    } else {
      int w = frame->w > 0 ? frame->w : 1;
      int h = frame->h > 0 ? frame->h : 1;
      if (m) {
        m->desired_w = w;
        m->desired_h = h;
      }
      value = MAKEDWORD((uint16_t)w, (uint16_t)h);
    }
  } else if (msg == evArrange) {
    value = MAKEDWORD((uint16_t)MAX(1, win->frame.w),
                      (uint16_t)MAX(1, win->frame.h));
  }
  // Fallback for windows that do not paint their own disabled state.
  if (msg == evPaint && !reuse && !(win->flags & WINDOW_DRAWS_DISABLED) && window_is_disabled(win)) {
    int root_t = titlebar_height(root);
    irect16_t wf = win_frame_in_screen(win, root, root_t);
    // Render in FBO-local coordinates.
    set_viewport_for_fbo(root);
    theme_draw(THEME_PART_DISABLED_VEIL, R(wf.x - root->frame.x, wf.y - root->frame.y, wf.w, wf.h), CTRL_NORMAL);
  }
  // Draw built-in scrollbars on top of window content.
  // The bars are drawn in the root-relative coordinate space established by
  // paint setup, regardless of the window procedure's projection.
  if (msg == evPaint && g_ui_runtime.running && !reuse &&
      (win->flags & (WINDOW_HSCROLL | WINDOW_VSCROLL))) {
    int root_t = titlebar_height(root);
    irect16_t wf = win_frame_in_screen(win, root, root_t);
    int lift_x, lift_y;
    if (window_lift_offset(win, &lift_x, &lift_y)) wf = rect_offset(wf, lift_x, lift_y);
    int scroll_x = 0;
    int scroll_y = 0;
    set_viewport_for_fbo(root);
    set_projection(scroll_x, -root_t + scroll_y,
                   root->frame.w + scroll_x, root->frame.h - root_t + scroll_y);
    set_scissor_fbo(root, (irect16_t){
      wf.x - root->frame.x, wf.y - root->frame.y, wf.w, wf.h
    });
    draw_builtin_scrollbars(win);
  }
  if (msg == evPaint && g_ui_runtime.running) {
    dock_paint_overlay(win);
    if (win->role == WINDOW_ROLE_PAGE) page_paint_overlay(win, paint_clip);
  }
  // After the root's own children, including when the root paints them itself.
  if (msg == evPaint && !win->parent && g_ui_runtime.running)
    paint_drag_visuals(win);
  if (redirected) {
    set_draw_surface(previous_surface);
    if (!bind_root_surface(root)) return false;
    set_scissor_fbo(root, paint_clip);
    window_surface_t *surf = window_surface(win);
    ipoint16_t origin = {window_screen_x(win) - root->frame.x, window_screen_y(win) - root->frame.y};
    int dx, dy;
    window_lift_offset(win, &dx, &dy);
    if (cached) window_cache_validate(win);
    if (has_visual || cached) {
      if (!has_visual)
        visual = (window_visual_t){{0, 0, win->frame.w, win->frame.h}, {0, 0, win->frame.w, win->frame.h}, 1};
      paint_visual(surf, &visual, win->frame.w, win->frame.h, origin.x + dx, origin.y + dy);
    } else {
      irect16_t r = rect_offset(R(0, 0, win->frame.w, win->frame.h), origin.x + dx, origin.y + dy);
      render_rounded_rect(surf->tex, r, surf->w, surf->h,
                          ui_radius("TabView::tab") * ui_surface_scale(), 1, 0xffffffff);
    }
  }
  return value;
}

static void order_background_before_content(window_t *win, uint8_t nc_index) {
  for (uint8_t p = queue.read; p != nc_index; p++) {
    if (queue.messages[p].target == win && queue.messages[p].msg == evPaint) {
      msg_t paint = queue.messages[p];
      queue.messages[p] = queue.messages[nc_index];
      queue.messages[nc_index] = paint;
      return;
    }
  }
}

// Post message to window queue (asynchronous).
// Keeps Orion-posted lifecycle/repaint work separate from the platform's live
// input queue so repost_messages() cannot accidentally consume fresh mouse/
// keyboard events while flushing paints.
void post_message(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  for (uint8_t w = queue.write, r = queue.read; r != w; r++) {
    if (msg == evHttpDone) break;
    if (queue.messages[r].target == win &&
        queue.messages[r].msg == msg)
    {
      if (msg == evHttpProgress || msg == evThemeChanged) {
        // These messages carry a meaningful payload in wparam/lparam that must
        // reflect the latest value, not the value at the time of the first post.
        free_posted_lparam(msg, queue.messages[r].lparam);
        queue.messages[r].wparam = wparam;
        queue.messages[r].lparam = lparam;
      } else if (msg == evNCPaint && wparam == 0) {
        queue.messages[r].wparam = 0;
        order_background_before_content(win, r);
      } else {
        free_posted_lparam(msg, lparam);
      }
      return;
    }
  }

  uint8_t index = queue.write++;
  queue.messages[index] = (msg_t) {
    .target = win,
    .msg = msg,
    .wparam = wparam,
    .lparam = lparam,
  };
  if (msg == evNCPaint && wparam == 0)
    order_background_before_content(win, index);

  // Wake get_message() so the caller's while-loop exits and repost_messages()
  // can process the newly-queued message this iteration.
  wake_event_loop();
}

// Check whether 'target' is still a live window reachable from 'list'.
// Called by dispatch_message() before routing a posted Orion event to guard
// against dispatching to a window that was destroyed after post_message()
// was called.  O(window_count) per call; window counts are small in practice
// (typically < 50).
bool is_valid_window_ptr(window_t *target, window_t *list) {
  if (!target) return false;
  for (window_t *w = list; w; w = w->next) {
    toolbar_state_t *tb = toolbar_get_state(w);
    if (w == target || w->toolbar == target) return true;
    if (is_valid_window_ptr(target, w->children)) return true;
    if (is_valid_window_ptr(target, tb ? tb->children : NULL)) return true;
  }
  return false;
}

void repost_messages(void) {
  http_dispatch_pending();
  bool frame_began = g_ui_runtime.running;
  bool frame_had_paint = false;
  window_t *unfinished[0x100];
  int unfinished_count = 0;
  if (frame_began) {
    ui_begin_frame();   // make GL context current, bind platform framebuffer
  }
  ui_animation_begin_frame();
  for (uint8_t write = queue.write; queue.read != write;) {
    msg_t *m = &queue.messages[queue.read++];
    if (m->target == NULL) {
      discard_posted_lparam(m->msg, m->lparam);
      continue;
    }
    if (m->msg == evRefreshStencil) {
      // Stencil no longer used; discard.
      discard_posted_lparam(m->msg, m->lparam);
      continue;
    }
    if (!is_valid_window_ptr(m->target, g_ui_runtime.windows)) {
      discard_posted_lparam(m->msg, m->lparam);
      continue;
    }
    if (m->msg == evNCPaint && m->wparam == 0) {
      bool found = false;
      for (int i = 0; i < unfinished_count; i++)
        if (unfinished[i] == m->target) { found = true; break; }
      if (!found) unfinished[unfinished_count++] = m->target;
    }
    send_message(m->target, m->msg, m->wparam, m->lparam);
    if (m->msg == evPaint) {
      frame_had_paint = true;
      for (int i = 0; i < unfinished_count; i++) {
        if (unfinished[i] == m->target) {
          unfinished[i] = unfinished[--unfinished_count];
          break;
        }
      }
    }
    free_posted_lparam(m->msg, m->lparam);
  }
  // Composite baked root-window FBO textures to the screen. A move can
  // request a blit without posting evPaint (the surfaces are already valid).
  bool want_composite = frame_had_paint || g_ui_runtime.needs_composite;
  // Focus notifications can enqueue the matching client paint after this
  // frame's queue snapshot. Keep the previous screen until it is complete.
  bool complete = unfinished_count == 0;
  g_ui_runtime.needs_composite = !complete;
  bool present = frame_began && complete && want_composite;
  if (present) {
    composite_root_windows();
  }
  char screenshot_path[1024];
  int screenshot_quality = 90;
  bool quit_after_screenshot = false;
  if (frame_began && ui_dequeue_screenshot_for_frame(frame_had_paint && complete,
        screenshot_path, sizeof(screenshot_path), &screenshot_quality,
        &quit_after_screenshot)) {
    ui_save_screenshot(screenshot_path, screenshot_quality);
  }
  // An input-only pass has no new frame. Swapping it would expose an
  // undefined back buffer on double-buffered windows.
  if (present) {
    ui_end_frame();
  }
  ui_animation_end_frame();
  if (quit_after_screenshot) ui_request_quit();
}
