#include <stdlib.h>

#include "commctl_internal.h"
#include <orion/user/draw.h>
#include <orion/user/theme.h>
#include <orion/user/toolbar.h>
#include <orion/user/dock.h>

typedef struct {
  window_t *menubar;
  window_t *toolbar;
  toolbar_presentation_t presentation;
  bool ribbon;   // the menu row is a ribbon's tab row
} app_chrome_state_t;

typedef struct {
  winproc_t         menubar_proc;
  const menu_def_t *menus;
  int               menu_count;
  winproc_t         toolbar_proc;
  const ribbon_def_t *ribbon;   // menubar_proc is then the ribbon's procedure
} app_chrome_create_t;

static void app_chrome_resize_children(window_t *win) {
  app_chrome_state_t *st = (app_chrome_state_t *)win->userdata;
  if (!st) return;
  st->menubar = app_chrome_menubar(win);
  int menu_h = st->ribbon && st->menubar ? ribbon_tabs_height(st->menubar) : ui_px("MenuBar", "height");
  window_t *bar = app_chrome_toolbar(win);
  if (bar && bar->dock && bar->dock->side == DOCK_TOP && st->presentation == TOOLBAR_PRESENTATION_COMPACT) {
    int padding = ui_px("Toolbar.compact", "padding");
    send_message(bar, tbModifyStyle, TOOLBAR_STYLE_COMPACT | TOOLBAR_STYLE_GRIP, (void *)(uintptr_t)(TOOLBAR_STYLE_COMPACT | TOOLBAR_STYLE_GRIP));
    send_message(bar, tbSetButtonSize, menu_h - 2 * padding, NULL);
    isize16_t ideal = {2 * padding, 0};
    send_message(bar, tbGetIdealSize, 0, &ideal);
    int width = ideal.w;
    int menu_width = st->menubar ? send_message(st->menubar, kMenuBarMessageGetContentWidth, 0, NULL) : win->frame.w;
    // Restore occupies the last square of the row. The toolbar already includes its own end padding.
    int restore_slot = menu_h + ui_px("Toolbar.compact", "--restore-gap") - padding;
    bool compact = st->menubar && st->menubar->dock && st->menubar->dock->side == DOCK_TOP &&
                   width + menu_width + restore_slot + ui_px("Toolbar.compact", "margin-left") <= win->frame.w;
    toolbar_dock_t dock = compact ? TOOLBAR_DOCK_MENU : TOOLBAR_DOCK_TOP;
    toolbar_set_dock_hint(bar, dock);
    if (compact) {
      irect16_t row = rect_split_top(get_client_rect(win), menu_h);
      bar->frame = rect_split_right(rect_trim_right(row, restore_slot), width);
      invalidate_window(bar);
    } else {
      send_message(bar, tbModifyStyle, TOOLBAR_STYLE_COMPACT | TOOLBAR_STYLE_GRIP, (void *)(uintptr_t)TOOLBAR_STYLE_GRIP);
      send_message(bar, tbSetButtonSize, 0, NULL);
    }
  }
  irect16_t area = dock_layout(win, get_client_rect(win));
  area = rect_offset(area, window_screen_x(win), window_screen_y(win));
  if (area.w > 0 && area.h > 0) set_application_workspace(win, &area);
}

static result_t win_app_chrome(window_t *win, uint32_t msg,
                               uint32_t wparam, void *lparam) {
  app_chrome_state_t *st = (app_chrome_state_t *)win->userdata;
  switch (msg) {
    case evCreate: {
      app_chrome_create_t *cfg = (app_chrome_create_t *)lparam;
      st = allocate_window_data(win, sizeof(*st));
      if (!st || !cfg) {
        fprintf(stderr, "[chrome] creation failed win=%u state=%p config=%p\n", win->id, (void *)st, (void *)cfg);
        fflush(stderr);
        return false;
      }
      st->ribbon = cfg->ribbon != NULL;
      if (cfg->ribbon) {
        st->menubar = create_window("ribbon", WINDOW_NOTITLE | WINDOW_NORESIZE,
                                    MAKERECT(0, 0, win->frame.w, ui_px("Ribbon::tabs", "height")),
                                    win, cfg->menubar_proc, 0, (void *)cfg->ribbon);
        if (st->menubar) dock_window(st->menubar, DOCK_TOP, DOCK_EDGE(DOCK_TOP), DOCK_MENU | DOCK_NOFLOAT, 0, 0);
      } else if (cfg->menubar_proc)
        st->menubar = create_window("menubar", WINDOW_NOTITLE | WINDOW_NORESIZE,
                                    MAKERECT(0, 0, win->frame.w, ui_px("MenuBar", "height")),
                                    win, cfg->menubar_proc, 0, NULL);
      if (st->menubar && !cfg->ribbon) {
        send_message(st->menubar, kMenuBarMessageSetMenus, cfg->menu_count, (void *)cfg->menus);
        dock_window(st->menubar, DOCK_TOP, DOCK_ALL_EDGES, DOCK_MENU, 0, 0);
      }
      window_t *toolbar = cfg->toolbar_proc ? create_docked_toolbar(win, TOOLBAR_DOCK_TOP, cfg->toolbar_proc) : NULL;
      st->toolbar = toolbar;
      app_chrome_resize_children(win);
      return (!cfg->menubar_proc || st->menubar) && (!cfg->toolbar_proc || toolbar);
    }
    case evHitTest: {
      ipoint16_t point = {(int16_t)LOWORD(wparam), (int16_t)HIWORD(wparam)};
      if (!lparam) return false;
      *(window_t **)lparam = NULL;
      for (window_t *c = win->children; c; c = c->next)
        if (c->dock && window_has_state(c, WINDOW_STATE_VISIBLE) && rect_contains_point(c->dock->splitter, point))
          *(window_t **)lparam = win;
      window_t *floating = dock_hit_test(win, point);
      if (floating) {
        *(window_t **)lparam = floating;
        send_message(floating, evHitTest, MAKEDWORD(point.x - floating->frame.x, point.y - floating->frame.y - titlebar_height(floating)), lparam);
        return true;
      }
      window_t *bar = app_chrome_toolbar(win);
      if (bar && toolbar_dock_hint(bar) == TOOLBAR_DOCK_MENU && window_has_state(bar, WINDOW_STATE_VISIBLE) &&
          rect_contains_point(bar->frame, point)) {
        *(window_t **)lparam = bar;
        return true;
      }
      for (window_t *child = win->children; child; child = child->next) {
        if (!window_has_state(child, WINDOW_STATE_VISIBLE) || !rect_contains_point(child->frame, point)) continue;
        *(window_t **)lparam = child;
        send_message(child, evHitTest, MAKEDWORD(point.x - child->frame.x, point.y - child->frame.y - titlebar_height(child)), lparam);
        break;
      }
      return true;
    }
    case evPaint:
      return false;
    case evCommand: {
      // Some controls deliver notifications directly to their root. The dock
      // host passes those notifications to the pane that owns the control.
      window_t *pane = lparam;
      if (!is_window(pane)) return false;
      while (pane->parent && pane->parent != win) pane = pane->parent;
      return pane->parent == win && pane->dock && pane != lparam &&
        send_message(pane, msg, wparam, lparam);
    }
    case evClose:
      return st && st->menubar ? send_message(st->menubar, msg, wparam, lparam) : false;
    case evDockChanged:
    case evResize:
      app_chrome_resize_children(win);
      return true;
    case evThemeChanged:
      app_chrome_resize_children(win);
      return true;
    case evDisplayChange: {
      resize_window(win, LOWORD(wparam), MAX(1, (int)HIWORD(wparam) - win->frame.y));
      return true;
    }
    case evDestroy:
      free(win->userdata);
      win->userdata = NULL;
      return false;
    default:
      return false;
  }
}

int ribbon_quick_access_limit(const window_t *ribbon, int right) {
  window_t *chrome = ribbon->parent;
  if (!chrome || chrome->proc != win_app_chrome || app_chrome_ribbon(chrome) != ribbon) return right;
  window_t *bar = app_chrome_toolbar(chrome);
  if (!bar || toolbar_dock_hint(bar) != TOOLBAR_DOCK_MENU || !window_has_state(bar, WINDOW_STATE_VISIBLE)) return right;
  return MIN(right, bar->frame.x - ribbon->frame.x - ui_px("Toolbar.compact", "margin-left"));
}

static window_t *app_chrome_create(const char *title, app_chrome_create_t *cfg, hinstance_t hinstance) {
  int sw = ui_get_system_metrics(kSystemMetricScreenWidth);
  int menu_h = ui_px("MenuBar", "height");
  int sh = MAX(menu_h + theme_toolbar_band_height(), ui_get_system_metrics(kSystemMetricScreenHeight));
  window_t *win = create_window(title ? title : "Application Chrome",
      WINDOW_NOTITLE | WINDOW_TRANSPARENT | WINDOW_NOFILL | WINDOW_ALWAYSONTOP |
      WINDOW_NOTRAYBUTTON | WINDOW_NORESIZE | WINDOW_NODRAG,
      MAKERECT(0, cfg->menubar_proc ? 0 : menu_h, sw, sh - (cfg->menubar_proc ? 0 : menu_h)),
      NULL, win_app_chrome, hinstance, cfg);
  if (win) show_window(win, true);
  return win;
}

window_t *create_app_chrome(const char *title, winproc_t menubar_proc,
                            const menu_def_t *menus, int menu_count,
                            winproc_t toolbar_proc, hinstance_t hinstance) {
  app_chrome_create_t cfg = {menubar_proc, menus, menu_count, toolbar_proc, NULL};
  return app_chrome_create(title, &cfg, hinstance);
}

window_t *create_ribbon_chrome(const char *title, winproc_t ribbon_proc, const ribbon_def_t *ribbon,
                               winproc_t toolbar_proc, hinstance_t hinstance) {
  const application_toolbar_t *quick = ribbon ? ribbon->quick_access : NULL;
  if (!ribbon_proc || !ribbon || (quick && (!toolbar_proc || quick->count <= 0 || !quick->items))) {
    fprintf(stderr, "[chrome] invalid ribbon definition=%p has_proc=%d quick_access=%p has_toolbar_proc=%d\n",
            (void *)ribbon, ribbon_proc != NULL, (void *)quick, toolbar_proc != NULL);
    fflush(stderr);
    return NULL;
  }
  app_chrome_create_t cfg = {ribbon_proc, NULL, 0, quick ? toolbar_proc : NULL, ribbon};
  // The process's own ribbon takes the title bar's place where the OS lets the content reach it.
  if (!hinstance) ui_set_native_titlebar_hidden(true);
  window_t *chrome = app_chrome_create(title, &cfg, hinstance);
  if (!chrome || !quick) return chrome;
  app_chrome_state_t *st = chrome->userdata;
  st->presentation = TOOLBAR_PRESENTATION_COMPACT;
  window_set_style(app_chrome_toolbar(chrome), NULL, "ribbon");   // it sits in the ribbon's tab row and takes its colours
  send_message(app_chrome_toolbar(chrome), tbSetItems, quick->count, (void *)quick->items);
  app_chrome_resize_children(chrome);
  return chrome;
}

window_t *app_chrome_ribbon(window_t *chrome) {
  app_chrome_state_t *st = chrome ? (app_chrome_state_t *)chrome->userdata : NULL;
  return st && st->ribbon ? app_chrome_menubar(chrome) : NULL;
}

window_t *app_chrome_menubar(window_t *chrome) {
  app_chrome_state_t *st = chrome ? (app_chrome_state_t *)chrome->userdata : NULL;
  for (window_t *c = chrome ? chrome->children : NULL; c; c = c->next)
    if (st && c == st->menubar) return c;
  return NULL;
}

window_t *app_chrome_toolbar(window_t *chrome) {
  app_chrome_state_t *st = chrome ? chrome->userdata : NULL;
  for (window_t *c = chrome ? chrome->children : NULL; c; c = c->next)
    if (st && c == st->toolbar) return c;
  for (window_t *c = chrome ? chrome->children : NULL; c; c = c->next)
    if (c->dock && (c->dock->flags & DOCK_TOOLBAR) && c->dock->side == DOCK_TOP) return c;
  return NULL;
}

window_t *create_application_chrome(const char *title, winproc_t menubar_proc,
                                    const menu_def_t *menus, int menu_count,
                                    winproc_t toolbar_proc, const application_toolbar_t *toolbar,
                                    hinstance_t hinstance) {
  if (!toolbar || toolbar->count < 0 || (toolbar->count && !toolbar->items) ||
      (toolbar->presentation != TOOLBAR_PRESENTATION_NORMAL && toolbar->presentation != TOOLBAR_PRESENTATION_COMPACT)) {
    fprintf(stderr, "[chrome] invalid application toolbar definition=%p\n", (void *)toolbar);
    fflush(stderr);
    return NULL;
  }
  window_t *chrome = create_app_chrome(title, menubar_proc, menus, menu_count, toolbar_proc, hinstance);
  if (!chrome) return NULL;
  app_chrome_state_t *st = chrome->userdata;
  st->presentation = toolbar->presentation;
  send_message(app_chrome_toolbar(chrome), tbSetItems, toolbar->count, (void *)toolbar->items);
  app_chrome_resize_children(chrome);
  return chrome;
}

window_t *app_chrome_add_toolbar(window_t *chrome, toolbar_dock_t dock, winproc_t proc) {
  window_t *bar = create_docked_toolbar(chrome, dock, proc);
  if (bar) app_chrome_resize_children(chrome);
  return bar;
}
