#include "test_framework.h"
#include "test_env.h"
#include <orion/user/dock.h>
#include <orion/user/toolbar.h>
#include <orion/commctl/commctl.h>

static int dock_clicks;
static ipoint16_t dock_point;
static result_t dock_test_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  switch (msg) {
    case evCreate: case evDestroy: return true;
    case evPaint: return false;
    case evCommand: if (HIWORD(wparam) != btnClicked) return false; dock_clicks++; return true;
    case evLeftButtonDown:
      dock_point = (ipoint16_t){(int16_t)LOWORD(wparam), (int16_t)HIWORD(wparam)};
      return true;
    default: return false;
  }
}

static window_t *dock_test_host(void) {
  return create_window("Workspace", 0, MAKERECT(40, 50, 900, 700), NULL, dock_test_proc, 0, NULL);
}

static window_t *dock_test_pane(window_t *host, dock_side_t side, int extent) {
  window_t *pane = create_window("Library", WINDOW_TOOLBAR | WINDOW_TITLETOOLBAR | WINDOW_NORESIZE,
                                  MAKERECT(10, 10, 500, 240), host, dock_test_proc, 0, NULL);
  toolbar_item_t items[] = {
    {.type = TOOLBAR_ITEM_BUTTON, .ident = 41, .icon = "play"},
    {.type = TOOLBAR_ITEM_SPACER, .style = TOOLBAR_ITEM_FLAG_FLEXSPACE},
    {.type = TOOLBAR_ITEM_TEXTEDIT, .ident = 42, .w = 160},
  };
  send_message(pane, tbSetItems, ARRAY_LEN(items), items);
  dock_window(pane, side, DOCK_ALL_EDGES, DOCK_RESIZABLE, extent, 90);
  return pane;
}

// A point on the caption with no item under it: the middle of the flexible spacer.
static ipoint16_t dock_caption_point(window_t *pane) {
  irect16_t gap = toolbar_get_state(pane)->item_rects[1];
  return (ipoint16_t){ (int16_t)(window_screen_x(pane) + gap.x + gap.w / 2), (int16_t)(window_screen_y(pane) + gap.y + gap.h / 2) };
}

static void dock_mouse(int msg, int x, int y) {
  ui_event_t e = {.message = msg, .x = x * UI_WINDOW_SCALE, .y = y * UI_WINDOW_SCALE};
  dispatch_message(&e);
}

static void test_dock_ownership_and_layout(void) {
  TEST("dock edges reserve space, floating preserves identity, and hidden panes release space");
  test_env_init();
  window_t *host = dock_test_host();
  window_t *pane = dock_test_pane(host, DOCK_BOTTOM, 240);
  window_t *doc = create_window("Document", WINDOW_NOTITLE, MAKERECT(0, 0, 1, 1), host, dock_test_proc, 0, NULL);
  ASSERT_TRUE(dock_window(doc, DOCK_FILL, 0, DOCK_NOFLOAT, 0, 0));
  window_t *field = get_window_item(pane, 42);
  send_message(field, edSetText, 0, "retained query");
  irect16_t full = get_client_rect(host);
  ASSERT_EQUAL(doc->frame.h, full.h - 240 - DOCK_SPLITTER);
  for (int side = DOCK_TOP; side <= DOCK_RIGHT; side++) {
    ASSERT_TRUE(dock_set_side(pane, side));
    ASSERT_TRUE(pane->parent == host && get_window_item(pane, 42) == field);
    ASSERT_TRUE(doc->frame.w >= 0 && doc->frame.h >= 0);
  }
  ASSERT_TRUE(dock_float(pane, R(100, 100, 500, 240)));
  ASSERT_EQUAL(doc->frame.h, full.h);
  ASSERT_EQUAL(doc->frame.w, full.w);
  char text[32]; send_message(field, edGetText, sizeof(text), text);
  ASSERT_STR_EQUAL(text, "retained query");
  ASSERT_TRUE(dock_set_side(pane, DOCK_BOTTOM));
  show_window(pane, false);
  ASSERT_EQUAL(doc->frame.h, full.h);
  show_window(pane, true);
  ASSERT_EQUAL(doc->frame.h, full.h - 240 - DOCK_SPLITTER);
  destroy_window(pane);
  ASSERT_EQUAL(doc->frame.h, full.h);
  test_env_shutdown();
  PASS();
}

static void test_dock_floating_alignment(void) {
  TEST("floating alignment shares edge spacing, follows dock content, and releases on manual placement");
  test_env_init();
  window_t *host = dock_test_host();
  window_t *bottom = create_window("Bottom", WINDOW_NOTITLE, MAKERECT(0, 0, 280, 40), host, dock_test_proc, 0, NULL);
  window_t *options = create_window("Options", WINDOW_NOTITLE, MAKERECT(0, 120, 40, 180), host, dock_test_proc, 0, NULL);
  ASSERT_TRUE(dock_window(bottom, DOCK_FLOAT, DOCK_ALL_EDGES, 0, 0, 0));
  ASSERT_TRUE(dock_window(options, DOCK_FLOAT, DOCK_ALL_EDGES, 0, 0, 0));
  ASSERT_TRUE(dock_float_aligned(bottom, DOCK_ALIGN_CENTER, DOCK_ALIGN_END));
  ASSERT_TRUE(dock_float_aligned(options, DOCK_ALIGN_START, DOCK_ALIGN_NONE));
  window_t *sidebar = create_window("Sidebar", WINDOW_NOTITLE, MAKERECT(0, 0, 60, 200), host, dock_test_proc, 0, NULL);
  ASSERT_TRUE(dock_window(sidebar, DOCK_LEFT, DOCK_ALL_EDGES, 0, 60, 0));
  for (int width = 900; width >= 500; width -= 200) {
    resize_window(host, width, width - 200);
    irect16_t area = dock_content_rect(host);
    ASSERT_EQUAL(options->frame.x - (sidebar->frame.x + sidebar->frame.w), DOCK_FLOAT_GAP);
    ASSERT_EQUAL(options->frame.y, MIN(120, get_client_rect(host).h - options->frame.h));
    ASSERT_EQUAL(bottom->frame.x, rect_center(area, bottom->frame.w, bottom->frame.h).x);
    ASSERT_EQUAL(area.y + area.h - (bottom->frame.y + bottom->frame.h), DOCK_FLOAT_GAP);
    ASSERT_EQUAL(bottom->frame.w, 280);
  }
  ASSERT_TRUE(dock_resize_float(bottom, 200, 50));
  ASSERT_TRUE(dock_resize_float(options, 40, 100));
  irect16_t area = dock_content_rect(host);
  ASSERT_EQUAL(bottom->frame.x, rect_center(area, 200, 50).x);
  ASSERT_EQUAL(area.y + area.h - (bottom->frame.y + bottom->frame.h), DOCK_FLOAT_GAP);
  show_window(sidebar, false);
  ASSERT_EQUAL(options->frame.x, DOCK_FLOAT_GAP);
  show_window(sidebar, true);
  ASSERT_EQUAL(options->frame.x, sidebar->frame.w + DOCK_FLOAT_GAP);
  ASSERT_FALSE(dock_float_aligned(bottom, (dock_align_t)99, DOCK_ALIGN_END));
  ASSERT_FALSE(dock_resize_float(bottom, -1, 40));
  ASSERT_EQUAL(bottom->dock->horizontal, DOCK_ALIGN_CENTER);
  ASSERT_EQUAL(bottom->dock->floating.w, 200);
  resize_window(host, 30, 50);
  ASSERT_TRUE(bottom->frame.w >= 0 && bottom->frame.h >= 0);
  resize_window(host, 900, 700);
  ASSERT_EQUAL(bottom->frame.w, 200);
  ASSERT_TRUE(dock_float(bottom, R(100, 100, 200, 50)));
  resize_window(host, 800, 600);
  ASSERT_EQUAL(bottom->frame.x, 100);
  ASSERT_EQUAL(bottom->frame.y, 100);
  ASSERT_TRUE(dock_set_side(options, DOCK_RIGHT));
  ASSERT_EQUAL(options->dock->horizontal, DOCK_ALIGN_NONE);
  test_env_shutdown();
  PASS();
}

static void dock_drag_grip(window_t *pane, int x, int y) {
  irect16_t grip = toolbar_grip_rect(pane);
  dock_mouse(kEventLeftButtonDown, window_screen_x(pane) + grip.x + grip.w / 2,
             window_screen_y(pane) + grip.y + grip.h / 2);
  dock_mouse(kEventLeftButtonDragged, x, y);
  dock_mouse(kEventLeftButtonUp, x, y);
}

static void test_floating_toolbar_snap(void) {
  TEST("floating snap toolbars rotate and align inside the workspace without reserving a dock band");
  test_env_init();
  window_t *host = dock_test_host();
  window_t *header = create_window("Header", WINDOW_NOTITLE, MAKERECT(0, 0, 1, 40), host, dock_test_proc, 0, NULL);
  window_t *pane = create_window("Tools", WINDOW_TOOLBAR | WINDOW_NOTITLE | WINDOW_NORESIZE,
                                  MAKERECT(0, 0, 1, 1), host, dock_test_proc, 0, NULL);
  ASSERT_TRUE(dock_window(header, DOCK_TOP, DOCK_EDGE(DOCK_TOP), DOCK_NOFLOAT, 40, 40));
  show_window(header, true);
  toolbar_item_t items[] = {
    {.type = TOOLBAR_ITEM_BUTTON, .ident = 41, .icon = "play"},
    {.type = TOOLBAR_ITEM_SLIDER, .ident = 42, .w = 100, .style = SLIDER_JOG},
  };
  send_message(pane, tbSetStyle, TOOLBAR_STYLE_GRIP, NULL);
  send_message(pane, tbSetOrientation, TOOLBAR_VERTICAL, NULL);
  send_message(pane, tbSetItems, ARRAY_LEN(items), items);
  isize16_t ideal = {0};
  ASSERT_TRUE(send_message(pane, tbGetIdealSize, 0, &ideal));
  resize_window(pane, ideal.w, ideal.h);
  ASSERT_TRUE(dock_window(pane, DOCK_FLOAT, DOCK_EDGE(DOCK_LEFT) | DOCK_EDGE(DOCK_RIGHT) | DOCK_EDGE(DOCK_TOP),
                          DOCK_TOOLBAR | DOCK_FLOAT_SNAP, 0, 0));
  show_window(host, true); show_window(pane, true);
  ASSERT_TRUE(dock_float_aligned(pane, DOCK_ALIGN_START, DOCK_ALIGN_CENTER));
  irect16_t content = dock_content_rect(host);
  ASSERT_EQUAL(pane->frame.x, content.x + DOCK_FLOAT_GAP);
  ASSERT_EQUAL(pane->frame.y + pane->frame.h / 2, content.y + content.h / 2);
  window_t *slider = get_window_item(pane, 42);
  ASSERT_NOT_NULL(slider);
  send_message(slider, slSetPos, 0, (void *)(intptr_t)37);
  int hx = window_screen_x(host), hy = window_screen_y(host) + titlebar_height(host);
  dock_drag_grip(pane, hx + content.w / 2, hy + content.y + 110);
  ASSERT_TRUE(dock_is_floating(pane));
  ASSERT_EQUAL(pane->dock->horizontal, DOCK_ALIGN_NONE);
  ASSERT_TRUE(slider->flags & SLIDER_VERTICAL);
  dock_drag_grip(pane, hx + content.x + content.w - 8, hy + content.y + 110);
  ASSERT_TRUE(dock_is_floating(pane));
  ASSERT_EQUAL(pane->frame.x + pane->frame.w, content.x + content.w - DOCK_FLOAT_GAP);
  ASSERT_EQUAL(pane->dock->horizontal, DOCK_ALIGN_END);
  dock_drag_grip(pane, hx + content.x + 150, hy + content.y + 8);
  ASSERT_TRUE(dock_is_floating(pane));
  ASSERT_EQUAL(pane->dock->vertical, DOCK_ALIGN_START);
  ASSERT_EQUAL(pane->frame.y, content.y + DOCK_FLOAT_GAP);
  ASSERT_FALSE(slider->flags & SLIDER_VERTICAL);
  ASSERT_TRUE(pane->frame.w > pane->frame.h);
  ASSERT_TRUE(get_window_item(pane, 42) == slider);
  ASSERT_EQUAL(send_message(slider, slGetPos, 0, NULL), 37);
  dock_drag_grip(pane, hx + content.w / 2, hy + content.y + 110);
  ASSERT_EQUAL(pane->dock->vertical, DOCK_ALIGN_NONE);
  ASSERT_FALSE(slider->flags & SLIDER_VERTICAL);
  ASSERT_TRUE(dock_set_side(pane, DOCK_LEFT));
  ASSERT_TRUE(slider->flags & SLIDER_VERTICAL);
  ASSERT_EQUAL(pane->frame.x, content.x + DOCK_FLOAT_GAP);
  irect16_t after = dock_content_rect(host);
  ASSERT_EQUAL(memcmp(&content, &after, sizeof(content)), 0);
  test_env_shutdown();
  PASS();
}

static void test_dock_form_resize(void) {
  TEST("docked forms reflow their content across the full pane after resize and floating");
  test_env_init();
  window_t *host = dock_test_host();
  form_ctrl_def_t child = { .class_name = "Space", .id = 51, .size = {800, 200},
                            .flags = WINDOW_FLEXSPACE | WINDOW_VSCROLL };
  form_def_t form = { .name = "Library", .width = 800, .height = 280,
                     .flags = WINDOW_AUTO_LAYOUT | WINDOW_TOOLBAR | WINDOW_TITLETOOLBAR,
                     .children = &child, .child_count = 1 };
  window_t *pane = create_window_from_form(&form, 0, 0, host, dock_test_proc, 0, NULL);
  ASSERT_NOT_NULL(pane);
  window_t *content = get_window_item(pane, 51);
  ASSERT_NOT_NULL(content);
  ASSERT_TRUE(dock_window(pane, DOCK_BOTTOM, DOCK_ALL_EDGES, DOCK_RESIZABLE, 280, 90));
  for (int width = 1180; width >= 700; width -= 240) {
    resize_window(host, width, 700);
    irect16_t client = get_client_rect(pane);
    ASSERT_EQUAL(pane->frame.w, get_client_rect(host).w);
    ASSERT_EQUAL(content->frame.w, client.w);
    ASSERT_EQUAL(content->frame.h, client.h);
    ASSERT_EQUAL(content->frame.x, 0);
  }
  ASSERT_TRUE(dock_float(pane, R(20, 20, 500, 300)));
  ASSERT_EQUAL(content->frame.w, get_client_rect(pane).w);
  ASSERT_EQUAL(content->frame.h, get_client_rect(pane).h);
  test_env_shutdown();
  PASS();
}

static void test_dock_pointer_and_caption(void) {
  TEST("merged title toolbar routes buttons and nested scrolled content without dragging");
  test_env_init(); dock_clicks = 0;
  window_t *host = dock_test_host(), *pane = dock_test_pane(host, DOCK_BOTTOM, 240);
  toolbar_state_t *tb = toolbar_get_state(pane);
  ASSERT_TRUE(toolbar_merged_title(pane));
  ASSERT_EQUAL(titlebar_height(pane), toolbar_effective_item_height(pane) + 2 * toolbar_effective_padding(pane));
  irect16_t button = tb->item_rects[0];
  int x = window_screen_x(pane) + button.x + button.w / 2;
  int y = window_screen_y(pane) + button.y + button.h / 2;
  dock_mouse(kEventMouseMoved, x, y);
  ASSERT_EQUAL(tb->hot_item, 0);
  dock_mouse(kEventLeftButtonDown, x, y);
  dock_mouse(kEventLeftButtonUp, x, y);
  ASSERT_EQUAL(dock_clicks, 1);
  ASSERT_EQUAL(pane->dock->side, DOCK_BOTTOM);
  dock_mouse(kEventLeftButtonDown, x, y);
  dock_mouse(kEventLeftButtonUp, 5, 5);
  ASSERT_EQUAL(dock_clicks, 1);
  ASSERT_EQUAL(tb->pressed_item, -1);
  ASSERT_NULL(g_ui_runtime.captured);
  dock_mouse(kEventLeftButtonDown, x, y);
  show_window(pane, false);
  ASSERT_NULL(g_ui_runtime.captured);
  ASSERT_EQUAL(tb->pressed_item, -1);
  show_window(pane, true);
  window_t *content = create_window("Content", WINDOW_NOTITLE | WINDOW_VSCROLL, MAKERECT(0, 0, 1, 1), pane, dock_test_proc, 0, NULL);
  dock_window(content, DOCK_FILL, 0, DOCK_NOFLOAT, 0, 0);
  content->vscroll.pos = 37;
  x = window_screen_x(content) + 20; y = window_screen_y(content) + 25;
  dock_mouse(kEventLeftButtonDown, x, y);
  ASSERT_EQUAL(dock_point.x, 20);
  ASSERT_EQUAL(dock_point.y, 62);
  test_env_shutdown();
  PASS();
}

static void test_dock_drag_and_resize(void) {
  TEST("caption drag floats and redocks; splitters resize and pointer cancellation restores extent");
  test_env_init();
  window_t *host = dock_test_host(), *pane = dock_test_pane(host, DOCK_BOTTOM, 240);
  ipoint16_t grab = dock_caption_point(pane);
  int x = grab.x, y = grab.y;
  dock_mouse(kEventLeftButtonDown, x, y);
  dock_mouse(kEventLeftButtonDragged, x + 150, y - 100);
  ASSERT_TRUE(window_is_lifted(pane));
  dock_mouse(kEventLeftButtonUp, x + 150, y - 100);
  ASSERT_TRUE(dock_is_floating(pane));
  ASSERT_FALSE(window_is_lifted(pane));
  grab = dock_caption_point(pane);
  x = grab.x; y = grab.y;
  dock_mouse(kEventLeftButtonDown, x, y);
  int top = window_screen_y(host) + titlebar_height(host) + 2;
  dock_mouse(kEventLeftButtonDragged, x, top);
  dock_mouse(kEventLeftButtonUp, x, top);
  ASSERT_EQUAL(pane->dock->side, DOCK_TOP);
  irect16_t split = pane->dock->splitter;
  x = window_screen_x(host) + split.x + 20;
  y = window_screen_y(host) + titlebar_height(host) + split.y + 2;
  dock_mouse(kEventLeftButtonDown, x, y);
  dock_mouse(kEventLeftButtonDragged, x, y + 50);
  ASSERT_EQUAL(pane->frame.h, 290);
  dock_mouse(kEventPointerCancel, x, y + 50);
  ASSERT_EQUAL(pane->frame.h, 240);
  dock_mouse(kEventLeftButtonDown, x, y);
  dock_mouse(kEventLeftButtonUp, x, y + 40);
  ASSERT_EQUAL(pane->frame.h, 280);
  test_env_shutdown();
  PASS();
}

static void test_dock_fill_maximum(void) {
  TEST("a fill pane's largest client size hands the surplus to the resizable pane beside it");
  test_env_init();
  window_t *host = dock_test_host(), *pane = dock_test_pane(host, DOCK_BOTTOM, 240);
  window_t *doc = create_window("Document", WINDOW_NOTITLE, MAKERECT(0, 0, 1, 1), host, dock_test_proc, 0, NULL);
  ASSERT_TRUE(dock_window(doc, DOCK_FILL, 0, DOCK_NOFLOAT, 0, 0));
  irect16_t full = get_client_rect(host);
  ASSERT_FALSE(dock_set_maximum(pane, 0, 200));
  ASSERT_FALSE(dock_set_maximum(doc, 0, -1));
  ASSERT_EQUAL(pane->frame.h, 240);
  ASSERT_TRUE(dock_set_maximum(doc, 0, 200));
  ASSERT_EQUAL(get_client_rect(doc).h, 200);
  ASSERT_EQUAL(pane->frame.h, full.h - DOCK_SPLITTER - doc->frame.h);
  ASSERT_EQUAL(pane->dock->extent, 240);
  int grown = pane->frame.h;
  irect16_t split = pane->dock->splitter;
  int x = window_screen_x(host) + split.x + 20, y = window_screen_y(host) + titlebar_height(host) + split.y + 2;
  dock_mouse(kEventLeftButtonDown, x, y);
  dock_mouse(kEventLeftButtonDragged, x, y - 30);
  ASSERT_EQUAL(pane->frame.h, grown + 30);
  dock_mouse(kEventPointerCancel, x, y - 30);
  ASSERT_EQUAL(pane->frame.h, grown);
  ASSERT_EQUAL(pane->dock->extent, 240);
  dock_mouse(kEventLeftButtonDown, x, y);
  dock_mouse(kEventLeftButtonUp, x, y + 60);
  ASSERT_EQUAL(pane->frame.h, grown);
  ASSERT_TRUE(dock_set_maximum(doc, 0, full.h));
  ASSERT_EQUAL(pane->frame.h, grown - 60);
  ASSERT_TRUE(dock_set_maximum(doc, 0, 0));
  ASSERT_TRUE(dock_collapse(pane, true));
  ASSERT_TRUE(dock_set_maximum(doc, 0, 200));
  ASSERT_EQUAL(pane->frame.h, titlebar_height(pane));
  test_env_shutdown();
  PASS();
}

static void test_dock_collapse_and_limits(void) {
  TEST("collapse keeps caption, restores size, and rejects disallowed transitions without mutation");
  test_env_init();
  window_t *host = dock_test_host(), *pane = dock_test_pane(host, DOCK_BOTTOM, 240);
  ASSERT_TRUE(dock_collapse(pane, true));
  ASSERT_EQUAL(pane->frame.h, titlebar_height(pane));
  ASSERT_TRUE(dock_collapse(pane, false));
  ASSERT_EQUAL(pane->frame.h, 240);
  pane->dock->allowed = DOCK_EDGE(DOCK_BOTTOM);
  ASSERT_FALSE(dock_set_side(pane, DOCK_LEFT));
  ASSERT_EQUAL(pane->dock->side, DOCK_BOTTOM);
  ASSERT_FALSE(dock_window(pane, DOCK_BOTTOM, DOCK_ALL_EDGES, 0, 100, 0));
  resize_window(host, 30, 50);
  ASSERT_TRUE(pane->frame.w >= 0 && pane->frame.h >= 0);
  ASSERT_TRUE(host->dock_host->content.w >= 0 && host->dock_host->content.h >= 0);
  test_env_shutdown();
  PASS();
}

static void test_dock_overlay_splitter(void) {
  TEST("overlay splitters preserve resizing on every edge without reserving a gap");
  test_env_init();
  window_t *host = dock_test_host();
  window_t *pane = create_window("Library", WINDOW_NOTITLE, MAKERECT(0, 0, 1, 1), host, dock_test_proc, 0, NULL);
  window_t *doc = create_window("Document", WINDOW_NOTITLE, MAKERECT(0, 0, 1, 1), host, dock_test_proc, 0, NULL);
  ASSERT_TRUE(dock_window(pane, DOCK_BOTTOM, DOCK_ALL_EDGES, DOCK_RESIZABLE | DOCK_OVERLAY_SPLITTER, 200, 90));
  ASSERT_TRUE(dock_window(doc, DOCK_FILL, 0, DOCK_NOFLOAT, 0, 0));
  show_window(host, true); show_window(pane, true); show_window(doc, true);
  for (int side = DOCK_TOP; side <= DOCK_RIGHT; side++) {
    ASSERT_TRUE(dock_set_side(pane, (dock_side_t)side));
    irect16_t p = pane->frame, d = doc->frame, hit = pane->dock->splitter;
    if (side == DOCK_TOP)    ASSERT_EQUAL(p.y + p.h, d.y);
    if (side == DOCK_BOTTOM) ASSERT_EQUAL(d.y + d.h, p.y);
    if (side == DOCK_LEFT)   ASSERT_EQUAL(p.x + p.w, d.x);
    if (side == DOCK_RIGHT)  ASSERT_EQUAL(d.x + d.w, p.x);
    ASSERT(hit.x >= p.x && hit.y >= p.y && hit.x + hit.w <= p.x + p.w && hit.y + hit.h <= p.y + p.h, "resize band stays inside its pane");
    int x = window_screen_x(host) + hit.x + hit.w / 2;
    int y = window_screen_y(host) + titlebar_height(host) + hit.y + hit.h / 2;
    ASSERT_EQUAL(dock_cursor(host, (ipoint16_t){x, y}), side == DOCK_LEFT || side == DOCK_RIGHT ? curResizeH : curResizeV);
    dock_mouse(kEventLeftButtonDown, x, y);
    dock_mouse(kEventLeftButtonDragged, x + (side == DOCK_LEFT ? 30 : side == DOCK_RIGHT ? -30 : 0),
               y + (side == DOCK_TOP ? 30 : side == DOCK_BOTTOM ? -30 : 0));
    ASSERT_EQUAL(pane->dock->extent, 230);
    dock_mouse(kEventPointerCancel, x, y);
    ASSERT_EQUAL(pane->dock->extent, 200);
  }
  test_env_shutdown(); PASS();
}

static void test_dock_menu(void) {
  TEST("floating menus stack vertically and open their popup beside the selected row");
  test_env_init();
  window_t *host = dock_test_host();
  menu_item_t item = {.label = "Open", .id = 44};
  menu_def_t menus[] = {{"File", &item, 1}, {"Edit", &item, 1}, {"Help", &item, 1}};
  window_t *menu = create_window("Menu", WINDOW_NOTITLE | WINDOW_NORESIZE, MAKERECT(0, 0, 200, 30), host, win_menubar, 0, NULL);
  send_message(menu, kMenuBarMessageSetMenus, ARRAY_LEN(menus), menus);
  ASSERT_TRUE(dock_window(menu, DOCK_TOP, DOCK_ALL_EDGES, DOCK_MENU, 0, 0));
  ASSERT_TRUE(dock_float(menu, R(100, 100, 120, 100)));
  ASSERT_EQUAL(menu->frame.h, ui_px("Toolbar::grip", "width") + 3 * ui_px("MenuBar", "height"));
  int x = window_screen_x(menu) + menu->frame.w / 2;
  int y = window_screen_y(menu) + ui_px("Toolbar::grip", "width") + ui_px("MenuBar", "height") + 4;
  dock_mouse(kEventLeftButtonDown, x, y);
  window_t *popup = g_ui_runtime.captured;
  ASSERT_NOT_NULL(popup);
  ASSERT_EQUAL(popup->frame.x, window_screen_x(menu) + menu->frame.w);
  ASSERT_EQUAL(popup->frame.y, window_screen_y(menu) + ui_px("Toolbar::grip", "width") + ui_px("MenuBar", "height"));
  ASSERT_TRUE(dock_set_side(menu, DOCK_TOP));
  ASSERT_FALSE(is_window(popup));
  ASSERT_NULL(g_ui_runtime.captured);
  ASSERT_EQUAL(menu->frame.h, ui_px("MenuBar", "height"));
  test_env_shutdown();
  PASS();
}

static void test_dock_floating_resize_and_close(void) {
  TEST("floating resize cancels, double-click redocks, and caption controls collapse and hide");
  test_env_init();
  window_t *host = dock_test_host(), *pane = dock_test_pane(host, DOCK_BOTTOM, 240);
  ASSERT_NULL(find_default_button(host));
  ASSERT_TRUE(dock_float(pane, R(100, 100, 500, 240)));
  int x = window_screen_x(pane) + pane->frame.w - 3;
  int y = window_screen_y(pane) + pane->frame.h - 3;
  ASSERT_EQUAL(dock_cursor(pane, (ipoint16_t){x, y}), curResizeNWSE);
  dock_mouse(kEventLeftButtonDown, x, y);
  dock_mouse(kEventLeftButtonDragged, x - 100, y + 50);
  ASSERT_EQUAL(pane->frame.w, 400);
  ASSERT_EQUAL(pane->frame.h, 290);
  dock_mouse(kEventPointerCancel, x, y);
  ASSERT_EQUAL(pane->frame.w, 500);
  ASSERT_EQUAL(pane->frame.h, 240);
  ipoint16_t grab = dock_caption_point(pane);
  dock_mouse(kEventLeftDoubleClick, grab.x, grab.y);
  ASSERT_EQUAL(pane->dock->side, DOCK_BOTTOM);
  toolbar_state_t *tb = toolbar_get_state(pane);
  irect16_t button = tb->item_rects[tb->item_count - 2];
  x = window_screen_x(pane) + button.x + button.w / 2;
  y = window_screen_y(pane) + button.y + button.h / 2;
  dock_mouse(kEventLeftButtonDown, x, y);
  dock_mouse(kEventLeftButtonUp, x, y);
  ASSERT_TRUE(pane->dock->collapsed);
  button = tb->item_rects[tb->item_count - 1];
  x = window_screen_x(pane) + button.x + button.w / 2;
  y = window_screen_y(pane) + button.y + button.h / 2;
  dock_mouse(kEventLeftButtonDown, x, y);
  dock_mouse(kEventLeftButtonUp, x, y);
  ASSERT_TRUE(is_window(pane));
  ASSERT_FALSE(window_has_state(pane, WINDOW_STATE_VISIBLE));
  test_env_shutdown();
  PASS();
}

static void test_dock_fixed_pane(void) {
  TEST("WINDOW_NOCLOSE | WINDOW_NOCOLLAPSE with DOCK_NOFLOAT: no caption buttons, no collapse, no floating");
  test_env_init();
  window_t *host = dock_test_host();
  window_t *pane = create_window("Library", WINDOW_TOOLBAR | WINDOW_TITLETOOLBAR | WINDOW_NORESIZE | WINDOW_NOCLOSE | WINDOW_NOCOLLAPSE,
                                 MAKERECT(10, 10, 500, 240), host, dock_test_proc, 0, NULL);
  toolbar_item_t items[] = {{.type = TOOLBAR_ITEM_BUTTON, .ident = 41, .icon = "play"}};
  send_message(pane, tbSetItems, ARRAY_LEN(items), items);
  ASSERT_TRUE(dock_window(pane, DOCK_BOTTOM, DOCK_EDGE(DOCK_BOTTOM), DOCK_RESIZABLE | DOCK_NOFLOAT, 240, 90));
  toolbar_state_t *tb = toolbar_get_state(pane);
  ASSERT(tb->item_count == 2 && tb->items[0].ident == 41 && tb->items[1].type == TOOLBAR_ITEM_SPACER, "only the app items and a flexible spacer");
  ASSERT_FALSE(dock_collapse(pane, true));
  ASSERT_FALSE(pane->dock->collapsed);
  ASSERT_TRUE(dock_collapse(pane, false));
  ASSERT_FALSE(dock_float(pane, R(20, 20, 300, 200)));
  ASSERT_FALSE(dock_float_aligned(pane, DOCK_ALIGN_CENTER, DOCK_ALIGN_END));
  ASSERT_FALSE(dock_resize_float(pane, 300, 200));
  ASSERT_FALSE(dock_set_side(pane, DOCK_TOP));
  irect16_t gap = tb->item_rects[1];
  int x = window_screen_x(pane) + gap.x + gap.w / 2, y = window_screen_y(pane) + gap.y + gap.h / 2;
  dock_mouse(kEventLeftDoubleClick, x, y);
  dock_mouse(kEventLeftButtonDown, x, y);
  dock_mouse(kEventLeftButtonDragged, x, y - 200);
  dock_mouse(kEventLeftButtonUp, x, y - 200);
  ASSERT(pane->dock->side == DOCK_BOTTOM, "the caption neither floats nor moves the pane");
  destroy_window(host);
  test_env_shutdown();
  PASS();
}

static void test_toolbar_undock_size(void) {
  TEST("toolbar drags and double clicks float at content size without changing the sidebar");
  test_env_init();
  window_t *host = dock_test_host();
  toolbar_item_t items[] = {
    {.type = TOOLBAR_ITEM_BUTTON, .ident = 51},
    {.type = TOOLBAR_ITEM_BUTTON, .ident = 52},
    {.type = TOOLBAR_ITEM_SLIDER, .ident = 53},
  };
  window_t *sidebar = create_docked_toolbar(host, TOOLBAR_DOCK_LEFT, dock_test_proc);
  send_message(sidebar, tbSetItems, 2, items);
  window_t *options = create_docked_toolbar(host, TOOLBAR_DOCK_LEFT, dock_test_proc);
  send_message(options, tbSetItems, ARRAY_LEN(items), items);
  dock_content_rect(host);
  int sidebar_width = sidebar->frame.w;
  window_t *slider = get_window_item(options, 53);
  send_message(slider, slSetPos, 0, (void *)(intptr_t)37);
  isize16_t ideal = {0};
  ASSERT_TRUE(send_message(options, tbGetIdealSize, 0, &ideal));
  ASSERT_TRUE(ideal.h < options->frame.h);
  irect16_t docked = options->frame, content = dock_content_rect(host);
  int grab_x = window_screen_x(options) + options->frame.w / 2, grab_y = window_screen_y(options) + 1;
  dock_mouse(kEventLeftButtonDown, grab_x, grab_y);
  dock_mouse(kEventLeftButtonDragged, grab_x + 200, grab_y + 100);
  ASSERT_EQUAL(options->frame.w, ideal.w);
  ASSERT_EQUAL(options->frame.h, ideal.h);
  irect16_t during = dock_content_rect(host);
  ASSERT_EQUAL(memcmp(&content, &during, sizeof(content)), 0);
  ASSERT_EQUAL(options->frame.h, ideal.h);
  dock_mouse(kEventPointerCancel, grab_x + 200, grab_y + 100);
  ASSERT_FALSE(window_is_lifted(options));
  ASSERT_EQUAL(memcmp(&docked, &options->frame, sizeof(docked)), 0);
  for (int i = 0; i < 3; i++) {
    int x = window_screen_x(options) + options->frame.w / 2;
    int y = window_screen_y(options) + 1;
    dock_mouse(kEventLeftButtonDown, x, y);
    dock_mouse(kEventLeftButtonDragged, x + 200, y + 100);
    ASSERT_EQUAL(options->frame.w, ideal.w);
    ASSERT_EQUAL(options->frame.h, ideal.h);
    dock_mouse(kEventLeftButtonUp, x + 200, y + 100);
    ASSERT_TRUE(dock_is_floating(options));
    ASSERT_EQUAL(options->frame.w, ideal.w);
    ASSERT_EQUAL(options->frame.h, ideal.h);
    ASSERT_EQUAL(sidebar->frame.w, sidebar_width);
    ASSERT_TRUE(get_window_item(options, 53) == slider);
    ASSERT_EQUAL(send_message(slider, slGetPos, 0, NULL), 37);
    ASSERT_TRUE(dock_set_side(options, DOCK_LEFT));
  }
  dock_mouse(kEventLeftDoubleClick, window_screen_x(options) + options->frame.w / 2, window_screen_y(options) + 1);
  ASSERT_TRUE(dock_is_floating(options));
  ASSERT_EQUAL(options->frame.w, ideal.w);
  ASSERT_EQUAL(options->frame.h, ideal.h);
  toolbar_item_t flex_items[] = {
    {.type = TOOLBAR_ITEM_BUTTON, .ident = 61},
    {.type = TOOLBAR_ITEM_SPACER, .style = TOOLBAR_ITEM_FLAG_FLEXSPACE},
    {.type = TOOLBAR_ITEM_BUTTON, .ident = 62},
  };
  send_message(options, tbSetItems, ARRAY_LEN(flex_items), flex_items);
  ASSERT_TRUE(dock_set_side(options, DOCK_TOP));
  ASSERT_TRUE(send_message(options, tbGetIdealSize, 0, &ideal));
  ASSERT_TRUE(ideal.w < options->frame.w);
  grab_x = window_screen_x(options) + 1; grab_y = window_screen_y(options) + options->frame.h / 2;
  dock_mouse(kEventLeftButtonDown, grab_x, grab_y);
  dock_mouse(kEventLeftButtonDragged, grab_x + 200, grab_y + 100);
  ASSERT_EQUAL(options->frame.w, ideal.w);
  ASSERT_EQUAL(options->frame.h, ideal.h);
  dock_mouse(kEventPointerCancel, grab_x + 200, grab_y + 100);
  ASSERT_EQUAL(options->dock->side, DOCK_TOP);
  dock_mouse(kEventLeftDoubleClick, window_screen_x(options) + 1, window_screen_y(options) + options->frame.h / 2);
  ASSERT_TRUE(dock_is_floating(options));
  ASSERT_EQUAL(options->frame.w, ideal.w);
  ASSERT_EQUAL(options->frame.h, ideal.h);
  test_env_shutdown(); PASS();
}

static void test_merged_title(void) {
  TEST("TOOLBAR_ITEM_TITLE: the merged row shows the title past a left source list; items after a flexible gap");
  test_env_init();
  window_t *win = create_window("ACME Ltd", WINDOW_TOOLBAR | WINDOW_TITLETOOLBAR | WINDOW_NOCOLLAPSE,
                                MAKERECT(40, 50, 800, 500), NULL, dock_test_proc, 0, NULL);
  window_t *list = create_window("", WINDOW_NOTITLE, MAKERECT(0, 0, 150, 100), win, dock_test_proc, 0, NULL);
  ASSERT_TRUE(dock_window(list, DOCK_LEFT, DOCK_EDGE(DOCK_LEFT), DOCK_NOFLOAT, 150, 0));
  toolbar_item_t items[] = { {.type = TOOLBAR_ITEM_TITLE}, {.type = TOOLBAR_ITEM_SPACER, .style = TOOLBAR_ITEM_FLAG_FLEXSPACE},
                             {.type = TOOLBAR_ITEM_BUTTON, .ident = 41, .icon = "play"} };
  send_message(win, tbSetItems, ARRAY_LEN(items), items);
  toolbar_state_t *tb = toolbar_get_state(win);
  ASSERT_FALSE(toolbar_hit_action(tb, tb->item_rects[0].x + 2, tb->item_rects[0].y + 2));  // the title drags the window
  irect16_t title = tb->item_rects[0], play = tb->item_rects[2], close = tb->item_rects[3];
  int top = title.y + (title.h - text_char_height("Title")) / 2;  // the text's distance from the window top
  ASSERT_EQUAL(title.x, list->frame.x + list->frame.w + top);       // equals its distance from the content's edge
  ASSERT_TRUE(title.w >= text_strwidth("Title", "ACME Ltd"));
  ASSERT_TRUE(play.x > win->frame.w / 2);              // pushed to the far side
  ASSERT_TRUE(play.x + play.w <= close.x);
  set_window_title(win, "ACME Holdings International Ltd");
  ASSERT_STR_EQUAL(win->title, "ACME Holdings International Ltd");
  ASSERT_TRUE(tb->item_rects[0].w > title.w);           // the row is laid out again
  destroy_window(win);
  test_env_shutdown();
  PASS();
}

static int menu_chrome_closes;
static result_t menu_chrome_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  if (msg == evClose) { menu_chrome_closes++; return true; }
  return win_menubar(win, msg, wparam, lparam);
}

static void test_menu_only_chrome(void) {
  TEST("menu-only chrome docks a square top band, reserves only its height and routes close");
  test_env_init();
  theme_style_t saved = get_theme()->style;
  set_theme(THEME_PORCELAIN);
  ui_update_screen_size(800 * UI_WINDOW_SCALE, 600 * UI_WINDOW_SCALE);
  const menu_item_t item = {.label = "Open", .id = 44};
  const menu_def_t menu = {"File", &item, 1};
  window_t *chrome = create_app_chrome("Menu chrome", menu_chrome_proc, &menu, 1, NULL, 1);
  ASSERT_NOT_NULL(chrome);
  window_t *bar = app_chrome_menubar(chrome);
  ASSERT_NOT_NULL(bar);
  ASSERT(bar->parent == chrome && bar->dock && bar->dock->side == DOCK_TOP, "menu belongs to the dock host");
  ASSERT_NULL(app_chrome_toolbar(chrome));
  ASSERT_EQUAL(bar->frame.x, 0);
  ASSERT_EQUAL(bar->frame.y, 0);
  ASSERT_EQUAL(bar->frame.w, 800);
  ASSERT_EQUAL(bar->frame.h, ui_px("MenuBar", "height"));
  ASSERT_EQUAL(window_composition_attr(chrome, WCA_CORNERS), 0);
  ASSERT_EQUAL(window_composition_attr(chrome, WCA_SHADOW), 0);
  ASSERT_EQUAL(window_composition_attr(chrome, WCA_BORDER), 0);
  window_t *doc = create_window("Document", 0, MAKERECT(20, 60, 500, 400), NULL, dock_test_proc, 1, NULL);
  ASSERT_TRUE(maximize_window(doc));
  ASSERT_EQUAL(doc->frame.y, bar->frame.h);
  ASSERT_EQUAL(doc->frame.h, 600 - bar->frame.h);
  ui_update_screen_size(960 * UI_WINDOW_SCALE, 700 * UI_WINDOW_SCALE);
  send_message(chrome, evDisplayChange, MAKEDWORD(960, 700), NULL);
  ASSERT_EQUAL(bar->frame.w, 960);
  ASSERT_EQUAL(bar->frame.y, 0);
  ASSERT_EQUAL(doc->frame.w, 960);
  ASSERT_EQUAL(doc->frame.h, 700 - bar->frame.h);
  set_theme(THEME_PORCELAIN_DARK);
  send_message(chrome, evThemeChanged, 0, NULL);
  ASSERT_EQUAL(window_composition_attr(chrome, WCA_CORNERS), 0);
  ASSERT_EQUAL(window_composition_attr(chrome, WCA_SHADOW), 0);
  menu_chrome_closes = 0;
  ASSERT_TRUE(send_message(chrome, evClose, 0, NULL));
  ASSERT_EQUAL(menu_chrome_closes, 1);
  destroy_window(chrome);
  ASSERT_FALSE(is_window(bar));
  set_theme(saved);
  test_env_shutdown();
  PASS();
}

int main(void) {
  TEST_START("Workspace docking");
  test_dock_ownership_and_layout();
  test_dock_floating_alignment();
  test_floating_toolbar_snap();
  test_dock_form_resize();
  test_dock_pointer_and_caption();
  test_dock_drag_and_resize();
  test_dock_overlay_splitter();
  test_dock_collapse_and_limits();
  test_dock_fill_maximum();
  test_dock_menu();
  test_menu_only_chrome();
  test_dock_floating_resize_and_close();
  test_dock_fixed_pane();
  test_toolbar_undock_size();
  test_merged_title();
  TEST_END();
}
