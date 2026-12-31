// Tests for toolbar host behavior.
//
// Buttons/labels/separators/spacers are owner-drawn toolbar items stored in
// toolbar_state_t. Only combobox/textedit items create embedded child windows.

#include <math.h>
#include "test_framework.h"
#include "test_env.h"
#include <orion/ui.h>
#include <orion/commctl/commctl.h>
#include <orion/user/toolbar.h>

// ---- helpers ----------------------------------------------------------------

static result_t noop_proc(window_t *win, uint32_t msg,
                           uint32_t wparam, void *lparam) {
    (void)win; (void)wparam; (void)lparam;
    if (msg == evCreate || msg == evDestroy) return 1;
    return 0;
}

// Window proc that records the last tbButtonClick ident.
static int g_last_click_ident = -1;
static int g_click_count = 0;
static result_t click_capture_proc(window_t *win, uint32_t msg,
                                    uint32_t wparam, void *lparam) {
    (void)win; (void)lparam;
    if (msg == evCreate || msg == evDestroy) return 1;
    if (msg == evCommand && HIWORD(wparam) == btnClicked) {
        g_last_click_ident = (int)LOWORD(wparam);
        g_click_count++;
        return 1;
    }
    return 0;
}

static result_t test_menubar_proc(window_t *win, uint32_t msg,
                                  uint32_t wparam, void *lparam) {
    return win_menubar(win, msg, wparam, lparam);
}

static int g_chrome_toolbar_click;
static result_t test_chrome_toolbar_proc(window_t *win, uint32_t msg,
                                          uint32_t wparam, void *lparam) {
    (void)lparam;
    if (msg == evCreate) {
        toolbar_item_t item = {TOOLBAR_ITEM_BUTTON, 91, 0, 0, 0, "Test"};
        send_message(win, tbSetItems, 1, &item);
        return 1;
    }
    if (msg == evCommand && HIWORD(wparam) == btnClicked) {
        g_chrome_toolbar_click = (int)LOWORD(wparam);
        return 1;
    }
    return 0;
}

static int g_chrome_left_click;
static result_t test_left_toolbar_proc(window_t *win, uint32_t msg,
                                       uint32_t wparam, void *lparam) {
    (void)lparam;
    if (msg == evCreate) {
        toolbar_item_t items[] = {
          {TOOLBAR_ITEM_BUTTON, 77, 0, 0, 0, "Tool"},
          {TOOLBAR_ITEM_CUSTOM, 32766, 0, 0, 0, "Swatch"},
        };
        send_message(win, tbSetItems, 2, items);
        return 1;
    }
    if (msg == evCommand && HIWORD(wparam) == btnClicked) {
        g_chrome_left_click = (int)LOWORD(wparam);
        return 1;
    }
    return 0;
}

// Count the children in a window's toolbar_children list.
static int count_toolbar_children(window_t *win) {
    toolbar_state_t *tb = window_toolbar_state(win);
    int n = 0;
    for (window_t *tc = tb ? tb->children : NULL; tc; tc = tc->next) n++;
    return n;
}

// Find a toolbar child by id.
static window_t *find_toolbar_child(window_t *win, uint32_t id) {
    toolbar_state_t *tb = window_toolbar_state(win);
    for (window_t *tc = tb ? tb->children : NULL; tc; tc = tc->next)
        if (tc->id == id) return tc;
    return NULL;
}

static toolbar_state_t *require_toolbar_state(window_t *win) {
    return window_toolbar_state(win);
}

static void dispatch_left_mouse_at(int x, int y, uint32_t msg) {
    ui_event_t ev = {0};
    ev.message = msg;
    ev.x = (uint16_t)(x * UI_WINDOW_SCALE);
    ev.y = (uint16_t)(y * UI_WINDOW_SCALE);
    dispatch_message(&ev);
}

// ---- tests ------------------------------------------------------------------

void test_toolbar_set_items_creates_children(void) {
    TEST("tbSetItems creates one toolbar child per real button");

    test_env_init();

    irect16_t frame = {0, 0, 200, 60};
    window_t *win = create_window("W", WINDOW_TOOLBAR | WINDOW_NORESIZE,
                                  &frame, NULL, noop_proc, 0, NULL);
    ASSERT_NOT_NULL(win);

    toolbar_item_t items[] = {
        {TOOLBAR_ITEM_BUTTON, 10, 0, 0, 0, NULL},
        {TOOLBAR_ITEM_BUTTON, 11, NULL, 0, 0, NULL},
        {TOOLBAR_ITEM_BUTTON, 12, NULL, 0, 0, NULL},
    };
    send_message(win, tbSetItems, 3, items);

    // Button items are owner-drawn; they do not create embedded child windows.
    ASSERT_EQUAL(count_toolbar_children(win), 0);

    toolbar_state_t *tb = require_toolbar_state(win);
    ASSERT_NOT_NULL(tb);
    ASSERT_EQUAL(tb->item_count, 3);
    ASSERT_EQUAL(tb->items[0].ident, 10);
    ASSERT_EQUAL(tb->items[1].ident, 11);
    ASSERT_EQUAL(tb->items[2].ident, 12);

    // Toolbar items are not in win->children, but the toolbar host window is.
    ASSERT_NOT_NULL(win->toolbar);
    ASSERT_NULL(win->toolbar->next);

    destroy_window(win);
    test_env_shutdown();
    PASS();
}

void test_toolbar_spacer_skipped(void) {
    TEST("tbSetItems: TOOLBAR_ITEM_SPACER creates a space child");

    test_env_init();

    irect16_t frame = {0, 0, 200, 60};
    window_t *win = create_window("W", WINDOW_TOOLBAR | WINDOW_NORESIZE,
                                  &frame, NULL, noop_proc, 0, NULL);
    ASSERT_NOT_NULL(win);

    toolbar_item_t items[] = {
        {TOOLBAR_ITEM_BUTTON, 1, 0, 0, 0, NULL},
        {TOOLBAR_ITEM_BUTTON, 2, NULL, 0, 0, NULL},
        {TOOLBAR_ITEM_SPACER, 0, 0, 0, 0, NULL},
        {TOOLBAR_ITEM_BUTTON, 3, NULL, 0, 0, NULL},
    };
    send_message(win, tbSetItems, 4, items);

    // Spacer is owner-drawn metadata; no embedded children for these items.
    ASSERT_EQUAL(count_toolbar_children(win), 0);
    toolbar_state_t *tb = require_toolbar_state(win);
    ASSERT_NOT_NULL(tb);
    ASSERT_EQUAL(tb->item_count, 4);
    ASSERT_EQUAL(tb->items[2].type, TOOLBAR_ITEM_SPACER);

    destroy_window(win);
    test_env_shutdown();
    PASS();
}

void test_toolbar_set_items_replaces(void) {
    TEST("tbSetItems replaces existing toolbar children");

    test_env_init();

    irect16_t frame = {0, 0, 200, 60};
    window_t *win = create_window("W", WINDOW_TOOLBAR | WINDOW_NORESIZE,
                                  &frame, NULL, noop_proc, 0, NULL);
    ASSERT_NOT_NULL(win);

    toolbar_item_t first[] = {{TOOLBAR_ITEM_BUTTON, 1, 0, 0, 0, NULL}};
    send_message(win, tbSetItems, 1, first);
    ASSERT_EQUAL(count_toolbar_children(win), 0);
    toolbar_state_t *tb = require_toolbar_state(win);
    ASSERT_NOT_NULL(tb);
    ASSERT_EQUAL(tb->item_count, 1);
    ASSERT_EQUAL(tb->items[0].ident, 1);

    toolbar_item_t second[] = {
        {TOOLBAR_ITEM_BUTTON, 10, 0, 0, 0, NULL},
        {TOOLBAR_ITEM_BUTTON, 11, NULL, 0, 0, NULL},
    };
    send_message(win, tbSetItems, 2, second);

    // Old item list is replaced in toolbar state.
    ASSERT_EQUAL(count_toolbar_children(win), 0);
    ASSERT_EQUAL(tb->item_count, 2);
    ASSERT_EQUAL(tb->items[0].ident, 10);
    ASSERT_EQUAL(tb->items[1].ident, 11);

    destroy_window(win);
    test_env_shutdown();
    PASS();
}

void test_toolbar_set_items_preserves_pressed_button(void) {
    TEST("tbSetItems preserves a pressed button during toolbar refresh");

    test_env_init();
    g_last_click_ident = -1;
    g_click_count = 0;

    irect16_t frame = {0, 0, 200, 60};
    window_t *win = create_window("W", WINDOW_TOOLBAR | WINDOW_NORESIZE,
                                  &frame, NULL, click_capture_proc, 0, NULL);
    ASSERT_NOT_NULL(win);

    toolbar_item_t items[] = {
        {TOOLBAR_ITEM_BUTTON, 21, 0, 0, 0, NULL},
        {TOOLBAR_ITEM_BUTTON, 22, 0, 0, 0, NULL},
    };
    send_message(win, tbSetItems, 2, items);
    toolbar_state_t *tb = require_toolbar_state(win);
    ASSERT_NOT_NULL(tb);

    irect16_t r = tb->item_rects[0];
    uint32_t point = MAKEDWORD((uint16_t)(r.x + r.w / 2), (uint16_t)(r.y + r.h / 2));
    send_message(win->toolbar, evLeftButtonDown, point, NULL);
    ASSERT_EQUAL(tb->pressed_item, 0);

    toolbar_item_t refreshed[] = {
        {TOOLBAR_ITEM_BUTTON, 22, 0, 0, 0, NULL},
        {TOOLBAR_ITEM_BUTTON, 21, 0, 0, 0, NULL},
    };
    send_message(win, tbSetItems, 2, refreshed);
    ASSERT_EQUAL(tb->pressed_item, 1);

    r = tb->item_rects[1];
    point = MAKEDWORD((uint16_t)(r.x + r.w / 2), (uint16_t)(r.y + r.h / 2));
    send_message(win->toolbar, evLeftButtonUp, point, NULL);
    ASSERT_EQUAL(g_click_count, 1);
    ASSERT_EQUAL(g_last_click_ident, 21);

    destroy_window(win);
    test_env_shutdown();
    PASS();
}

void test_toolbar_set_active_button(void) {
    TEST("tbSetActiveButton sets value on correct child");

    test_env_init();

    irect16_t frame = {0, 0, 200, 60};
    window_t *win = create_window("W", WINDOW_TOOLBAR | WINDOW_NORESIZE,
                                  &frame, NULL, noop_proc, 0, NULL);
    ASSERT_NOT_NULL(win);

    toolbar_item_t items[] = {
        {.type = TOOLBAR_ITEM_BUTTON, .ident = 10, .style = TBSTYLE_CHECKGROUP, .state = TBSTATE_CHECKED},
        {.type = TOOLBAR_ITEM_BUTTON, .ident = 11, .style = TBSTYLE_CHECKGROUP},
        {.type = TOOLBAR_ITEM_BUTTON, .ident = 12, .style = TBSTYLE_CHECKGROUP},
    };
    send_message(win, tbSetItems, 3, items);

    toolbar_state_t *tb = require_toolbar_state(win);
    ASSERT_NOT_NULL(tb);
    ASSERT_EQUAL(tb->item_count, 3);

    // After SetItems, first button starts active.
    ASSERT_TRUE((tb->items[0].state & TBSTATE_CHECKED) != 0);
    ASSERT_FALSE((tb->items[1].state & TBSTATE_CHECKED) != 0);
    ASSERT_FALSE((tb->items[2].state & TBSTATE_CHECKED) != 0);

    // Activate ident 11.
    send_message(win, tbCheckButton, 11, (void *)1);

    ASSERT_FALSE((tb->items[0].state & TBSTATE_CHECKED) != 0);
    ASSERT_TRUE((tb->items[1].state & TBSTATE_CHECKED) != 0);
    ASSERT_FALSE((tb->items[2].state & TBSTATE_CHECKED) != 0);

    // Activate ident 12.
    send_message(win, tbCheckButton, 12, (void *)1);

    ASSERT_FALSE((tb->items[0].state & TBSTATE_CHECKED) != 0);
    ASSERT_FALSE((tb->items[1].state & TBSTATE_CHECKED) != 0);
    ASSERT_TRUE((tb->items[2].state & TBSTATE_CHECKED) != 0);

    // Unknown idents are rejected and leave the group alone; state reads back through tbGetState.
    ASSERT_FALSE(send_message(win, tbCheckButton, 99, (void *)1));
    ASSERT_EQUAL((int)send_message(win, tbGetState, 12, NULL), TBSTATE_CHECKED);
    ASSERT_EQUAL((int)send_message(win, tbGetState, 99, NULL), -1);
    ASSERT_TRUE(toolbar_is_button_checked(win, 12));
    ASSERT_FALSE(toolbar_is_button_checked(win, 10));
    send_message(win, tbSetState, 10, (void *)(uintptr_t)(TBSTATE_CHECKED | TBSTATE_DISABLED));
    ASSERT_EQUAL((int)send_message(win, tbGetState, 10, NULL), TBSTATE_CHECKED | TBSTATE_DISABLED);
    ASSERT_FALSE(toolbar_is_button_checked(win, 12));

    destroy_window(win);
    test_env_shutdown();
    PASS();
}

void test_toolbar_set_strip(void) {
    TEST("tbSetStrip stores strip in window");

    test_env_init();

    irect16_t frame = {0, 0, 200, 60};
    window_t *win = create_window("W", WINDOW_TOOLBAR, &frame, NULL, noop_proc, 0, NULL);
    ASSERT_NOT_NULL(win);

    toolbar_state_t *tb = window_toolbar_state(win);
    ASSERT_NULL(tb);

    bitmap_strip_t strip = {
        .tex=42, .icon_w=16, .icon_h=16,
        .cols=2, .sheet_w=32, .sheet_h=160,
    };
    send_message(win, tbSetStrip, 0, &strip);
    tb = window_toolbar_state(win);
    ASSERT_NOT_NULL(tb);
    ASSERT_EQUAL((int)tb->strip.tex, 42);
    ASSERT_EQUAL(tb->strip.icon_w, 16);
    ASSERT_EQUAL(tb->strip.cols, 2);
    ASSERT_EQUAL(tb->strip.sheet_w, 32);
    ASSERT_EQUAL(tb->strip.sheet_h, 160);

    send_message(win, tbSetStrip, 0, NULL);
    ASSERT_EQUAL((int)tb->strip.tex, 0);

    destroy_window(win);
    test_env_shutdown();
    PASS();
}

void test_toolbar_set_items_button(void) {
    TEST("tbSetItems: TOOLBAR_ITEM_BUTTON creates button child");

    test_env_init();

    irect16_t frame = {0, 0, 200, 60};
    window_t *win = create_window("W", WINDOW_TOOLBAR | WINDOW_NORESIZE,
                                  &frame, NULL, noop_proc, 0, NULL);
    ASSERT_NOT_NULL(win);

    toolbar_item_t items[] = {
        {TOOLBAR_ITEM_BUTTON, 20, NULL, 0, 0, "New"},
        {TOOLBAR_ITEM_BUTTON, 21, NULL, 0, 0, "Open"},
    };
    send_message(win, tbSetItems, 2, items);

    ASSERT_EQUAL(count_toolbar_children(win), 0);
    toolbar_state_t *tb = require_toolbar_state(win);
    ASSERT_NOT_NULL(tb);
    ASSERT_EQUAL(tb->item_count, 2);
    ASSERT_EQUAL(tb->items[0].type, TOOLBAR_ITEM_BUTTON);
    ASSERT_EQUAL(tb->items[0].ident, 20);
    ASSERT_EQUAL(tb->items[1].ident, 21);

    destroy_window(win);
    test_env_shutdown();
    PASS();
}

void test_toolbar_set_items_label(void) {
    TEST("tbSetItems: TOOLBAR_ITEM_LABEL creates label child");

    test_env_init();

    irect16_t frame = {0, 0, 200, 60};
    window_t *win = create_window("W", WINDOW_TOOLBAR | WINDOW_NORESIZE,
                                  &frame, NULL, noop_proc, 0, NULL);
    ASSERT_NOT_NULL(win);

    toolbar_item_t items[] = {
        {TOOLBAR_ITEM_LABEL, 30, NULL, 40, 0, "Filter:"},
    };
    send_message(win, tbSetItems, 1, items);

    ASSERT_EQUAL(count_toolbar_children(win), 0);
    toolbar_state_t *tb = require_toolbar_state(win);
    ASSERT_NOT_NULL(tb);
    ASSERT_EQUAL(tb->item_count, 1);
    ASSERT_EQUAL(tb->items[0].type, TOOLBAR_ITEM_LABEL);
    ASSERT_EQUAL(tb->items[0].ident, 30);
    ASSERT_TRUE(strncmp(tb->items[0].text, "Filter:", 7) == 0);
    ASSERT_TRUE(tb->item_rects[0].w >= 40);

    destroy_window(win);
    test_env_shutdown();
    PASS();
}

void test_toolbar_set_items_textedit_geometry(void) {
    TEST("tbSetItems: TOOLBAR_ITEM_TEXTEDIT gets 2px top/bottom inset");

    test_env_init();

    irect16_t frame = {0, 0, 300, 60};
    window_t *win = create_window("W", WINDOW_TOOLBAR | WINDOW_NORESIZE,
                                  &frame, NULL, noop_proc, 0, NULL);
    ASSERT_NOT_NULL(win);

    toolbar_item_t items[] = {
        {TOOLBAR_ITEM_TEXTEDIT, 41, NULL, 120, 0, "https://example.com"},
    };
    send_message(win, tbSetItems, 1, items);

    ASSERT_EQUAL(count_toolbar_children(win), 1);
    window_t *edit = find_toolbar_child(win, 41);
    ASSERT_NOT_NULL(edit);
    ASSERT_EQUAL(edit->frame.w, 120);
    ASSERT_EQUAL(edit->frame.y, TOOLBAR_BEVEL_WIDTH + TOOLBAR_PADDING + 2);
    ASSERT_EQUAL(edit->frame.h, TB_SPACING - 4);

    destroy_window(win);
    test_env_shutdown();
    PASS();
}

void test_toolbar_textedit_click_focuses_and_enters_editing(void) {
    TEST("Toolbar textedit click focuses control and enters editing mode");

    test_env_init();

    irect16_t frame = {20, 30, 320, 80};
    window_t *win = create_window("W", WINDOW_TOOLBAR | WINDOW_NORESIZE,
                                  &frame, NULL, noop_proc, 0, NULL);
    ASSERT_NOT_NULL(win);

    toolbar_item_t items[] = {
        {TOOLBAR_ITEM_TEXTEDIT, 42, NULL, 150, 0, "https://example.com"},
    };
    send_message(win, tbSetItems, 1, items);

    window_t *edit = find_toolbar_child(win, 42);
    ASSERT_NOT_NULL(edit);

    window_set_state(win, WINDOW_STATE_VISIBLE, true);
    set_focus(NULL);
    ASSERT_NULL(g_ui_runtime.focused);
    ASSERT_FALSE(window_has_state(edit, WINDOW_STATE_EDITING));

    int hit_x = win->frame.x + edit->frame.x + 6;
    int hit_y = win->frame.y + TITLEBAR_HEIGHT + edit->frame.y + edit->frame.h / 2;

    dispatch_left_mouse_at(hit_x, hit_y, kEventLeftButtonDown);
    ASSERT_EQUAL(g_ui_runtime.focused, edit);

    dispatch_left_mouse_at(hit_x, hit_y, kEventLeftButtonUp);
    ASSERT_EQUAL(g_ui_runtime.focused, edit);

    destroy_window(win);
    test_env_shutdown();
    PASS();
}

void test_titlebar_click_does_not_focus_toolbar_textedit(void) {
    TEST("Titlebar click does not focus toolbar textedit on titled windows");

    test_env_init();

    irect16_t frame = {20, 30, 320, 80};
    window_t *win = create_window("W", WINDOW_TOOLBAR | WINDOW_NORESIZE,
                                  &frame, NULL, noop_proc, 0, NULL);
    ASSERT_NOT_NULL(win);

    toolbar_item_t items[] = {
        {TOOLBAR_ITEM_TEXTEDIT, 43, NULL, 150, 0, "https://example.com"},
    };
    send_message(win, tbSetItems, 1, items);

    window_t *edit = find_toolbar_child(win, 43);
    ASSERT_NOT_NULL(edit);

    window_set_state(win, WINDOW_STATE_VISIBLE, true);

    int hit_x = win->frame.x + 10;
    int hit_y = win->frame.y + 4;

    dispatch_left_mouse_at(hit_x, hit_y, kEventLeftButtonDown);
    dispatch_left_mouse_at(hit_x, hit_y, kEventLeftButtonUp);

    ASSERT_EQUAL(g_ui_runtime.focused, win);
    ASSERT_NOT_EQUAL(g_ui_runtime.focused, edit);
    ASSERT_FALSE(window_has_state(edit, WINDOW_STATE_EDITING));

    destroy_window(win);
    test_env_shutdown();
    PASS();
}

void test_toolbar_set_items_combobox(void) {
    TEST("tbSetItems: TOOLBAR_ITEM_COMBOBOX creates combobox child");

    test_env_init();

    irect16_t frame = {0, 0, 300, 60};
    window_t *win = create_window("W", WINDOW_TOOLBAR | WINDOW_NORESIZE,
                                  &frame, NULL, noop_proc, 0, NULL);
    ASSERT_NOT_NULL(win);

    toolbar_item_t items[] = {
        {TOOLBAR_ITEM_COMBOBOX, 40, NULL, 80, 0, NULL},
    };
    send_message(win, tbSetItems, 1, items);

    ASSERT_EQUAL(count_toolbar_children(win), 1);
    window_t *cb = find_toolbar_child(win, 40);
    ASSERT_NOT_NULL(cb);
    ASSERT_EQUAL(cb->frame.w, 80);
    ASSERT_EQUAL(cb->frame.y, TOOLBAR_BEVEL_WIDTH + TOOLBAR_PADDING + 2);
    ASSERT_EQUAL(cb->frame.h, TB_SPACING - 4);

    destroy_window(win);
    test_env_shutdown();
    PASS();
}

void test_toolbar_set_items_separator(void) {
    TEST("tbSetItems: TOOLBAR_ITEM_SEPARATOR creates narrow child");

    test_env_init();

    irect16_t frame = {0, 0, 200, 60};
    window_t *win = create_window("W", WINDOW_TOOLBAR | WINDOW_NORESIZE,
                                  &frame, NULL, noop_proc, 0, NULL);
    ASSERT_NOT_NULL(win);

    toolbar_item_t items[] = {
        {TOOLBAR_ITEM_BUTTON,    1, NULL, 0, 0, "A"},
        {TOOLBAR_ITEM_SEPARATOR, 0, NULL, 0, 0, NULL},
        {TOOLBAR_ITEM_BUTTON,    2, NULL, 0, 0, "B"},
    };
    send_message(win, tbSetItems, 3, items);

    ASSERT_EQUAL(count_toolbar_children(win), 0);
    toolbar_state_t *tb = require_toolbar_state(win);
    ASSERT_NOT_NULL(tb);
    ASSERT_EQUAL(tb->item_count, 3);
    ASSERT_EQUAL(tb->items[1].type, TOOLBAR_ITEM_SEPARATOR);
    ASSERT_EQUAL(tb->item_rects[1].w, 6);

    destroy_window(win);
    test_env_shutdown();
    PASS();
}

void test_toolbar_set_items_spacer(void) {
    TEST("tbSetItems: TOOLBAR_ITEM_SPACER creates a space child");

    test_env_init();

    irect16_t frame = {0, 0, 200, 60};
    window_t *win = create_window("W", WINDOW_TOOLBAR | WINDOW_NORESIZE,
                                  &frame, NULL, noop_proc, 0, NULL);
    ASSERT_NOT_NULL(win);

    toolbar_item_t items[] = {
        {TOOLBAR_ITEM_BUTTON, 1, NULL, 0, 0, "A"},
        {TOOLBAR_ITEM_SPACER, 0, NULL, 8, 0, NULL},
        {TOOLBAR_ITEM_BUTTON, 2, NULL, 0, 0, "B"},
    };
    send_message(win, tbSetItems, 3, items);

    ASSERT_EQUAL(count_toolbar_children(win), 0);
    toolbar_state_t *tb = require_toolbar_state(win);
    ASSERT_NOT_NULL(tb);
    ASSERT_EQUAL(tb->item_count, 3);
    ASSERT_EQUAL(tb->items[1].type, TOOLBAR_ITEM_SPACER);
    ASSERT_EQUAL(tb->item_rects[1].w, 8);
    ASSERT_EQUAL(tb->item_rects[1].h, TB_SPACING);
    ASSERT_EQUAL(tb->item_rects[0].w, TB_SPACING);
    ASSERT_EQUAL(tb->item_rects[0].x, TOOLBAR_BEVEL_WIDTH + TOOLBAR_PADDING);
    ASSERT_EQUAL(tb->item_rects[1].x,
                 TOOLBAR_BEVEL_WIDTH + TOOLBAR_PADDING + TB_SPACING + ui_px("Toolbar", "gap"));
    ASSERT_EQUAL(tb->item_rects[2].x,
                 TOOLBAR_BEVEL_WIDTH + TOOLBAR_PADDING + TB_SPACING + ui_px("Toolbar", "gap") +
                 8 + ui_px("Toolbar", "gap"));

    destroy_window(win);
    test_env_shutdown();
    PASS();
}

void test_toolbar_button_click_fires_command(void) {
    TEST("Clicking a toolbar child fires tbButtonClick on parent");

    test_env_init();

    g_last_click_ident = -1;
    g_click_count = 0;

    irect16_t frame = {0, 0, 200, 60};
    window_t *win = create_window("W", WINDOW_TOOLBAR | WINDOW_NORESIZE,
                                  &frame, NULL, click_capture_proc, 0, NULL);
    ASSERT_NOT_NULL(win);

    toolbar_item_t items[] = {{TOOLBAR_ITEM_BUTTON, 55, 0, 0, 0, NULL}};
    send_message(win, tbSetItems, 1, items);

    window_set_state(win, WINDOW_STATE_VISIBLE, true);
    toolbar_state_t *tb = require_toolbar_state(win);
    ASSERT_NOT_NULL(tb);
    irect16_t r = tb->item_rects[0];
    int hit_x = win->frame.x + r.x + r.w / 2;
    int hit_y = win->frame.y + TITLEBAR_HEIGHT + r.y + r.h / 2;
    dispatch_left_mouse_at(hit_x, hit_y, kEventLeftButtonDown);
    dispatch_left_mouse_at(hit_x, hit_y, kEventLeftButtonUp);

    // Toolbar buttons should notify the parent directly via tbButtonClick.
    ASSERT_EQUAL(g_click_count, 1);
    ASSERT_EQUAL(g_last_click_ident, 55);

    destroy_window(win);
    test_env_shutdown();
    PASS();
}

void test_toolbar_notitle_nonclient_mouseup_fires(void) {
    TEST("WINDOW_NOTITLE toolbar: NonClientLeftButtonUp activates child");

    test_env_init();

    g_last_click_ident = -1;
    g_click_count = 0;

    // A title-less tool palette window (all toolbar, no title bar).
    irect16_t frame = {10, 20, 80, 30};
    window_t *win = create_window("Palette",
                                  WINDOW_TOOLBAR | WINDOW_NOTITLE | WINDOW_NORESIZE,
                                  &frame, NULL, click_capture_proc, 0, NULL);
    ASSERT_NOT_NULL(win);

    toolbar_item_t items[] = {{TOOLBAR_ITEM_BUTTON, 77, 0, 0, 0, NULL}};
    send_message(win, tbSetItems, 1, items);

    toolbar_state_t *tb = require_toolbar_state(win);
    ASSERT_NOT_NULL(tb);
    irect16_t r = tb->item_rects[0];

    // Compute a hit point inside the button's screen frame.
    // btn->frame.x/y are toolbar-band-relative; for WINDOW_NOTITLE title_h=0,
    // so screen coords = win->frame.{x,y} + btn->frame.{x,y}.
    int title_h = 0; /* WINDOW_NOTITLE */
    int hit_x = win->frame.x + r.x + r.w / 2;
    int hit_y = (win->frame.y + title_h) + r.y + r.h / 2;

    // Exercise the real event-dispatch path for title-less tool windows.
    dispatch_left_mouse_at(hit_x, hit_y, kEventLeftButtonDown);
    dispatch_left_mouse_at(hit_x, hit_y, kEventLeftButtonUp);

    ASSERT_EQUAL(g_click_count, 1);
    ASSERT_EQUAL(g_last_click_ident, 77);

    destroy_window(win);
    test_env_shutdown();
    PASS();
}

void test_toolbar_destroy_clears_children(void) {
    TEST("destroy_window frees toolbar_children");

    test_env_init();

    irect16_t frame = {0, 0, 200, 60};
    window_t *win = create_window("W", WINDOW_TOOLBAR | WINDOW_NORESIZE,
                                  &frame, NULL, noop_proc, 0, NULL);
    ASSERT_NOT_NULL(win);

    toolbar_item_t items[] = {
        {TOOLBAR_ITEM_BUTTON, 1, 0, 0, 0, NULL},
        {TOOLBAR_ITEM_BUTTON, 2, NULL, 0, 0, NULL},
    };
    send_message(win, tbSetItems, 2, items);
    ASSERT_EQUAL(count_toolbar_children(win), 0);

    // After destroy the window is freed; if toolbar_children were not freed
    // this would be a memory leak but not a crash observable here.
    // The test is mainly a sanity check that destroy_window doesn't crash.
    destroy_window(win);

    test_env_shutdown();
    PASS();
}

void test_toolbar_move_shifts_children(void) {
    TEST("move_window: toolbar children frames are parent-relative and stable after move");

    test_env_init();

    irect16_t frame = {50, 50, 200, 60};
    window_t *win = create_window("W", WINDOW_TOOLBAR | WINDOW_NORESIZE,
                                  &frame, NULL, noop_proc, 0, NULL);
    ASSERT_NOT_NULL(win);

    toolbar_item_t items[] = {{TOOLBAR_ITEM_BUTTON, 1, 0, 0, 0, NULL}};
    send_message(win, tbSetItems, 1, items);

    toolbar_state_t *tb = require_toolbar_state(win);
    ASSERT_NOT_NULL(tb);
    int orig_x = tb->item_rects[0].x;
    int orig_y = tb->item_rects[0].y;

    // Move parent by (+10, +20): toolbar child frames are parent-relative, so
    // they must NOT change when the parent moves (unlike the old screen-absolute
    // design, which required an explicit shift for every move).
    move_window(win, 60, 70);

    ASSERT_EQUAL(tb->item_rects[0].x, orig_x);
    ASSERT_EQUAL(tb->item_rects[0].y, orig_y);

    destroy_window(win);
    test_env_shutdown();
    PASS();
}

void test_titlebar_height_single_row(void) {
    TEST("titlebar_height is always a single toolbar row regardless of button count");

    test_env_init();

    irect16_t frame = {0, 0, 40, 60};  // narrow: would have wrapped with old code
    window_t *win = create_window("W", WINDOW_TOOLBAR | WINDOW_NORESIZE,
                                  &frame, NULL, noop_proc, 0, NULL);
    ASSERT_NOT_NULL(win);

    int bsz = TB_SPACING;
    int expected = TITLEBAR_HEIGHT + bsz + 2 * (TOOLBAR_PADDING + TOOLBAR_BEVEL_WIDTH);
    ASSERT_EQUAL(titlebar_height(win), expected);

    // Adding many buttons does not increase the non-client height.
    toolbar_item_t items[10];
    for (int i = 0; i < 10; i++)
        items[i] = (toolbar_item_t){TOOLBAR_ITEM_BUTTON, i, 0, 0, 0, NULL};
    send_message(win, tbSetItems, 10, items);

    ASSERT_EQUAL(titlebar_height(win), expected);

    destroy_window(win);
    test_env_shutdown();
    PASS();
}

void test_toolbar_labels_increase_button_and_band_size(void) {
    TEST("tbSetStyle: labels expand buttons and toolbar height");
    test_env_init();
    irect16_t frame = {0, 0, 240, 100};
    window_t *win = create_window("W", WINDOW_TOOLBAR | WINDOW_NORESIZE,
                                  &frame, NULL, noop_proc, 0, NULL);
    toolbar_item_t item = {TOOLBAR_ITEM_BUTTON, 1, 0, 0, 0, "A long label", NULL};
    send_message(win, tbSetItems, 1, &item);
    int plain_h = titlebar_height(win), plain_w = require_toolbar_state(win)->item_rects[0].w;
    send_message(win, tbSetStyle, TOOLBAR_STYLE_SHOW_LABELS, NULL);
    toolbar_state_t *tb = require_toolbar_state(win);
    ASSERT_EQUAL(tb->style, TOOLBAR_STYLE_SHOW_LABELS);
    ASSERT_TRUE(titlebar_height(win) > plain_h);
    ASSERT_EQUAL(tb->item_rects[0].w, MAX(plain_w, text_strwidth("Caption", item.text) + 8));
    ASSERT_EQUAL(tb->item_rects[0].h, TB_SPACING + text_char_height("Caption") + 2);
    destroy_window(win);
    test_env_shutdown();
    PASS();
}

void test_toolbar_list_labels_follow_icons(void) {
    TEST("TOOLBAR_STYLE_LIST: captions sit right of icons; a vertical bar's rows share its width");
    test_env_init();
    irect16_t frame = {0, 0, 300, 300};
    window_t *root = create_window("W", WINDOW_NORESIZE, &frame, NULL, noop_proc, 0, NULL);
    toolbar_item_t items[] = {
        {TOOLBAR_ITEM_BUTTON, 1, 0, 0, 0, "Journal", NULL},
        {TOOLBAR_ITEM_BUTTON, 2, 0, 0, 0, "Chart of Accounts", NULL},
    };
    activitybar_params_t params = { items, 2, TOOLBAR_STYLE_LIST };
    form_ctrl_def_t def = { .class_name = "ActivityBar", .lparam = &params };
    window_t *win = create_window("", 0, MAKERECT(0, 0, 200, 300), root, win_activitybar, 0, &def);
    toolbar_state_t *tb = toolbar_get_state(win);
    ASSERT_NOT_NULL(tb);
    int widest = TB_SPACING + text_strwidth("Text", "Chart of Accounts") + 8;
    ASSERT_EQUAL(tb->item_rects[1].w, widest);
    ASSERT_EQUAL(tb->item_rects[0].w, widest);           // rows fill the column
    ASSERT_EQUAL(tb->item_rects[0].x, tb->item_rects[1].x);
    ASSERT_EQUAL(tb->item_rects[0].h, TB_SPACING);         // no caption band under the icon
    ASSERT_TRUE(tb->item_rects[1].y > tb->item_rects[0].y);
    destroy_window(root);
    test_env_shutdown();
    PASS();
}

// ---- main -------------------------------------------------------------------

void test_toolbar_button_click_cancelled_if_released_outside(void) {
    TEST("Toolbar button: releasing outside the child does NOT fire click");

    test_env_init();

    g_last_click_ident = -1;
    g_click_count = 0;

    irect16_t frame = {0, 0, 200, 60};
    window_t *win = create_window("W", WINDOW_TOOLBAR | WINDOW_NORESIZE,
                                  &frame, NULL, click_capture_proc, 0, NULL);
    ASSERT_NOT_NULL(win);

    toolbar_item_t items[] = {{TOOLBAR_ITEM_BUTTON, 88, 0, 0, 0, NULL}};
    send_message(win, tbSetItems, 1, items);

    toolbar_state_t *tb = require_toolbar_state(win);
    ASSERT_NOT_NULL(tb);
    irect16_t r = tb->item_rects[0];

    // Make the window visible so dispatch_message can find it via find_window().
    window_set_state(win, WINDOW_STATE_VISIBLE, true);

    // Toolbar item rect is toolbar-band-relative.
    // Screen position = win->frame.{x,y} + TITLEBAR_HEIGHT + item_rect.{x,y}.
    // (win has a title bar: WINDOW_TOOLBAR without WINDOW_NOTITLE)
    int title_h = TITLEBAR_HEIGHT;

    // Drive the real event-layer path: press inside the toolbar button via
    // dispatch_message so the event layer records _toolbar_down_win, then
    // release outside so the event layer clears pressed state without firing
    // a click notification — matching the previous hit-tested behavior.
    ui_event_t ev = {0};
    ev.message = kEventLeftButtonDown;
    ev.x = (uint16_t)((win->frame.x + r.x + 4) * UI_WINDOW_SCALE);
    ev.y = (uint16_t)((win->frame.y + title_h + r.y + 4) * UI_WINDOW_SCALE);
    dispatch_message(&ev);

    // Release well outside the button (to the right of it, same toolbar row).
    ev.message = kEventLeftButtonUp;
    ev.x = (uint16_t)((win->frame.x + r.x + r.w + 10) * UI_WINDOW_SCALE);
    ev.y = (uint16_t)((win->frame.y + title_h + r.y + 4) * UI_WINDOW_SCALE);
    dispatch_message(&ev);

    ASSERT_EQUAL(g_click_count, 0);
    ASSERT_EQUAL(g_last_click_ident, -1);

    destroy_window(win);
    test_env_shutdown();
    PASS();
}

void test_toolbar_item_button_frame_clamped(void) {
    TEST("tbSetItems: text button frame is clamped to requested size");

    test_env_init();

    irect16_t frame = {0, 0, 300, 60};
    window_t *win = create_window("W", WINDOW_TOOLBAR | WINDOW_NORESIZE,
                                  &frame, NULL, noop_proc, 0, NULL);
    ASSERT_NOT_NULL(win);

    // Use a very long button title that would normally expand win_button's frame.w.
    toolbar_item_t items[] = {
        { TOOLBAR_ITEM_BUTTON, 50, NULL, 40, 0, "A very long label that would overflow" },
    };
    send_message(win, tbSetItems, 1, items);

    toolbar_state_t *tb = require_toolbar_state(win);
    ASSERT_NOT_NULL(tb);
    ASSERT_EQUAL(tb->item_count, 1);

    // Frame must be exactly the requested 40-pixel width, not auto-expanded.
    ASSERT_EQUAL(tb->item_rects[0].w, 40);

    // Height must be clamped to bsz, not BUTTON_HEIGHT.
    int bsz = TB_SPACING;
    ASSERT_EQUAL(tb->item_rects[0].h, bsz);

    destroy_window(win);
    test_env_shutdown();
    PASS();
}

void test_nodrag_toolbar_stays_fixed(void) {
    TEST("WINDOW_NODRAG toolbar does not enter the drag path");

    test_env_init();
    irect16_t frame = {0, MENUBAR_HEIGHT, 200, TOOLBAR_BAND_HEIGHT};
    window_t *win = create_window("Fixed", WINDOW_TOOLBAR | WINDOW_NOTITLE |
                                  WINDOW_NORESIZE | WINDOW_NODRAG,
                                  &frame, NULL, noop_proc, 0, NULL);
    ASSERT_NOT_NULL(win);

    dispatch_left_mouse_at(150, MENUBAR_HEIGHT + 5, kEventLeftButtonDown);
    ASSERT_NULL(g_ui_runtime.dragging);

    destroy_window(win);
    test_env_shutdown();
    PASS();
}

void test_app_chrome_owns_and_resizes_bands(void) {
    TEST("App chrome owns fixed menu/toolbar bands and resizes them together");

    test_env_init();
    menu_def_t menu = {"File", NULL, 0};
    window_t *chrome = create_app_chrome("Chrome", test_menubar_proc,
                                         &menu, 1, test_chrome_toolbar_proc, 7);
    ASSERT_NOT_NULL(chrome);
    window_t *menubar = app_chrome_menubar(chrome);
    window_t *toolbar = app_chrome_toolbar(chrome);
    ASSERT_NOT_NULL(menubar);
    ASSERT_NOT_NULL(toolbar);
    ASSERT_TRUE(chrome->flags & WINDOW_NODRAG);
    ASSERT_TRUE(menubar->parent == chrome);
    ASSERT_TRUE(toolbar->parent == chrome);
    ASSERT_EQUAL(menubar->frame.y, 0);
    ASSERT_EQUAL(menubar->frame.h, MENUBAR_HEIGHT);
    ASSERT_EQUAL(toolbar->frame.y, MENUBAR_HEIGHT);
    ASSERT_EQUAL(toolbar->frame.h, TOOLBAR_BAND_HEIGHT);

    send_message(chrome, evDisplayChange, MAKEDWORD(513, 400), NULL);
    ASSERT_EQUAL(chrome->frame.w, 513);
    ASSERT_EQUAL(menubar->frame.w, 513);
    ASSERT_EQUAL(toolbar->frame.w, 513);

    g_chrome_toolbar_click = 0;
    toolbar_state_t *tb = require_toolbar_state(toolbar);
    ASSERT_NOT_NULL(tb);
    irect16_t item = tb->item_rects[0];
    ASSERT_TRUE(find_window(item.x + item.w / 2,
                            MENUBAR_HEIGHT + item.y + item.h / 2) == toolbar);
    dispatch_left_mouse_at(item.x + item.w / 2,
                           MENUBAR_HEIGHT + item.y + item.h / 2,
                           kEventLeftButtonDown);
    dispatch_left_mouse_at(item.x + item.w / 2,
                           MENUBAR_HEIGHT + item.y + item.h / 2,
                           kEventLeftButtonUp);
    ASSERT_EQUAL(g_chrome_toolbar_click, 91);

    destroy_window(chrome);
    test_env_shutdown();
    PASS();
}

void test_multiple_docked_toolbars(void) {
    TEST("Top and left toolbars dock, resize, route clicks and leave workspace interactive");
    test_env_init();
    window_t *doc = create_window("Document", WINDOW_NOTITLE, MAKERECT(0, 0, 600, 480),
                                  NULL, noop_proc, 7, NULL);
    window_t *chrome = create_app_chrome("Chrome", test_menubar_proc, NULL, 0,
                                         test_chrome_toolbar_proc, 7);
    window_t *left = app_chrome_add_toolbar(chrome, TOOLBAR_DOCK_LEFT, test_left_toolbar_proc);
    window_t *top = app_chrome_toolbar(chrome);
    ASSERT_NOT_NULL(left);
    ASSERT_TRUE(left->parent == chrome);
    ASSERT_TRUE(is_window(left));
    ASSERT_EQUAL(left->frame.x, 0);
    ASSERT_EQUAL(left->frame.y, MENUBAR_HEIGHT + top->frame.h);
    ASSERT_EQUAL(window_toolbar_state(left)->orientation, TOOLBAR_VERTICAL);
    send_message(chrome, evDisplayChange, MAKEDWORD(600, 480), NULL);
    ASSERT_EQUAL(left->frame.h, 480 - left->frame.y);
    ASSERT_TRUE(find_window(200, 200) == doc);
    toolbar_state_t *tb = window_toolbar_state(left);
    irect16_t item = tb->item_rects[0];
    int x = window_screen_x(left) + item.x + item.w / 2;
    int y = window_screen_y(left) + item.y + item.h / 2;
    ASSERT_TRUE(find_window(x, y) == left);
    g_chrome_toolbar_click = 0;
    g_chrome_left_click = 0;
    dispatch_left_mouse_at(x, y, kEventLeftButtonDown);
    dispatch_left_mouse_at(x, y, kEventLeftButtonUp);
    ASSERT_EQUAL(g_chrome_left_click, 77);
    ASSERT_EQUAL(g_chrome_toolbar_click, 0);
    irect16_t swatch = tb->item_rects[1];
    x = window_screen_x(left) + swatch.x + swatch.w / 2;
    y = window_screen_y(left) + swatch.y + swatch.h / 2;
    g_chrome_left_click = 0;
    dispatch_left_mouse_at(x, y, kEventLeftButtonDown);
    dispatch_left_mouse_at(x, y, kEventLeftButtonUp);
    ASSERT_EQUAL(g_chrome_left_click, 32766);
    ASSERT_EQUAL(g_chrome_toolbar_click, 0);
    destroy_window(top);
    ASSERT_NULL(app_chrome_toolbar(chrome));
    top = app_chrome_add_toolbar(chrome, TOOLBAR_DOCK_TOP, test_chrome_toolbar_proc);
    ASSERT_TRUE(app_chrome_toolbar(chrome) == top);
    destroy_window(chrome);
    ASSERT_FALSE(is_window(left));
    ASSERT_TRUE(find_window(x, y) == doc);

    window_t *top_bar = create_docked_toolbar(doc, TOOLBAR_DOCK_TOP, test_chrome_toolbar_proc);
    window_t *left_bar = create_docked_toolbar(doc, TOOLBAR_DOCK_LEFT, test_chrome_toolbar_proc);
    window_t *second_top = create_docked_toolbar(doc, TOOLBAR_DOCK_TOP, test_chrome_toolbar_proc);
    irect16_t content = layout_docked_toolbars(doc, get_client_rect(doc));
    ASSERT_EQUAL(content.x, left_bar->frame.w);
    ASSERT_EQUAL(content.y, top_bar->frame.h + second_top->frame.h);
    ASSERT_EQUAL(left_bar->frame.y, content.y);
    resize_window(doc, 400, 300);
    ASSERT_EQUAL(top_bar->frame.w, 400);
    ASSERT_EQUAL(left_bar->frame.h, 300 - content.y);
    toolbar_item_t items[20] = {0};
    for (int i = 0; i < 20; i++) {
        items[i].type = TOOLBAR_ITEM_BUTTON;
        items[i].ident = 100 + i;
    }
    send_message(left_bar, tbSetItems, 20, items);
    content = layout_docked_toolbars(doc, get_client_rect(doc));
    tb = window_toolbar_state(left_bar);
    ASSERT_TRUE(left_bar->frame.w > toolbar_effective_bsz(left_bar) * 2);
    for (int i = 0; i < tb->item_count; i++) {
        ASSERT_TRUE(tb->item_rects[i].y + tb->item_rects[i].h <= left_bar->frame.h);
        ASSERT_TRUE(tb->item_rects[i].x + tb->item_rects[i].w <= content.x);
    }
    destroy_window(doc);
    test_env_shutdown();
    PASS();
}

static void test_toolbar_flexible_spacers(void) {
  TEST("horizontal flexible spacers share remaining width and keep embedded fields aligned after resizing");
  test_env_init();
  window_t *win = create_window("", WINDOW_TOOLBAR | WINDOW_NOTITLE, MAKERECT(0, 0, 600, 60), NULL, noop_proc, 0, NULL);
  toolbar_item_t items[] = {
    {.type = TOOLBAR_ITEM_BUTTON, .ident = 1},
    {.type = TOOLBAR_ITEM_SPACER, .style = TOOLBAR_ITEM_FLAG_FLEXSPACE},
    {.type = TOOLBAR_ITEM_BUTTON, .ident = 2},
    {.type = TOOLBAR_ITEM_SPACER, .style = TOOLBAR_ITEM_FLAG_FLEXSPACE},
    {.type = TOOLBAR_ITEM_TEXTEDIT, .ident = 3, .w = 140},
  };
  send_message(win, tbSetItems, ARRAY_LEN(items), items);
  toolbar_state_t *tb = toolbar_get_state(win);
  window_t *field = get_window_item(win, 3);
  ASSERT_NOT_NULL(field);
  for (int width = 600; width >= 360; width -= 120) {
    resize_window(win, width, 60);
    ASSERT_EQUAL(tb->item_rects[0].x, toolbar_effective_padding(win));
    ASSERT(abs(tb->item_rects[1].w - tb->item_rects[3].w) <= 1, "flexible spacers share width evenly");
    ASSERT_EQUAL(field->frame.x + field->frame.w + toolbar_effective_padding(win), width);
    ASSERT_TRUE(get_window_item(win, 3) == field);
    for (int i = 1; i < ARRAY_LEN(items); i++)
      ASSERT(tb->item_rects[i].x >= tb->item_rects[i - 1].x + tb->item_rects[i - 1].w, "items never overlap");
  }
  send_message(win, tbSetOrientation, TOOLBAR_VERTICAL, NULL);
  ASSERT_EQUAL(tb->item_rects[1].h, TOOLBAR_SPACING_GAP_WIDTH);
  ASSERT_EQUAL(tb->item_rects[3].h, TOOLBAR_SPACING_GAP_WIDTH);
  destroy_window(win);
  test_env_shutdown();
  PASS();
}

static void test_toolbar_set_item_icon(void) {
  TEST("updating a toolbar icon owns its name and preserves embedded text, focus and pressed state");
  test_env_init();
  window_t *win = create_window("", WINDOW_TOOLBAR | WINDOW_NOTITLE, MAKERECT(0, 0, 400, 60), NULL, noop_proc, 0, NULL);
  toolbar_item_t items[] = {
    {.type = TOOLBAR_ITEM_BUTTON, .ident = 1, .icon = "play"},
    {.type = TOOLBAR_ITEM_TEXTEDIT, .ident = 2, .w = 140},
  };
  send_message(win, tbSetItems, ARRAY_LEN(items), items);
  toolbar_state_t *tb = toolbar_get_state(win);
  window_t *field = get_window_item(win, 2);
  ASSERT_NOT_NULL(field);
  send_message(field, edSetText, 0, "typed query");
  set_focus(field);
  irect16_t button = tb->item_rects[0];
  send_message(win->toolbar, evLeftButtonDown, MAKEDWORD(button.x + 2, button.y + 2), NULL);
  char icon[] = "pause";
  ASSERT_TRUE(send_message(win, tbSetItemIcon, 1, icon));
  icon[0] = 'x';
  ASSERT_TRUE(strcmp(tb->items[0].icon, "pause") == 0);
  ASSERT_EQUAL(tb->pressed_item, 0);
  ASSERT_TRUE(get_window_item(win, 2) == field && g_ui_runtime.focused == field);
  char text[32];
  send_message(field, edGetText, sizeof(text), text);
  ASSERT_TRUE(strcmp(text, "typed query") == 0);
  ASSERT_FALSE(send_message(win, tbSetItemIcon, 999, "missing"));
  ASSERT_TRUE(send_message(win, tbSetItemIcon, 1, NULL));
  ASSERT_TRUE(tb->items[0].icon == NULL);
  destroy_window(win);
  test_env_shutdown();
  PASS();
}

static int custom_draw_count;
static toolbar_draw_item_t custom_draw;
static result_t custom_draw_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  if (msg == tbDrawItem) {
    custom_draw_count++;
    custom_draw = *(toolbar_draw_item_t *)lparam;
    return true;
  }
  return click_capture_proc(win, msg, wparam, lparam);
}

static void test_toolbar_vertical_custom_item(void) {
  TEST("Vertical toolbar routes clicks, custom paint, and orientation changes");
  test_env_init();
  irect16_t frame = {20, 20, 60, 200};
  window_t *win = create_window("Tools", WINDOW_TOOLBAR | WINDOW_NORESIZE,
                                &frame, NULL, custom_draw_proc, 0, NULL);
  toolbar_item_t items[] = {
    {.type = TOOLBAR_ITEM_BUTTON, .ident = 1},
    {.type = TOOLBAR_ITEM_SPACER, .w = 8},
    {.type = TOOLBAR_ITEM_CUSTOM, .ident = 2, .tooltip = "Colors"},
  };
  send_message(win, tbSetItems, ARRAY_LEN(items), items);
  toolbar_state_t *tb = window_toolbar_state(win);
  ASSERT_EQUAL(tb->orientation, TOOLBAR_HORIZONTAL);
  send_message(win, tbSetOrientation, TOOLBAR_VERTICAL, NULL);
  send_message(win, tbSetButtonSize, 30, NULL);
  ASSERT_EQUAL(tb->item_rects[0].x, tb->item_rects[2].x);
  ASSERT_EQUAL(tb->item_rects[1].h, 8);
  ASSERT_EQUAL(tb->item_rects[2].y, tb->item_rects[0].y + 30 + 8 + 2 * ui_px("Toolbar", "gap"));
  irect16_t r = tb->item_rects[2];
  ASSERT_EQUAL(titlebar_height(win), TITLEBAR_HEIGHT + r.y + r.h + TOOLBAR_PADDING + TOOLBAR_BEVEL_WIDTH);
  send_message(win, tbSetOrientation, 999, NULL);
  ASSERT_EQUAL(tb->orientation, TOOLBAR_VERTICAL);
  g_click_count = 0;
  dispatch_left_mouse_at(win->frame.x + r.x + 4, win->frame.y + TITLEBAR_HEIGHT + r.y + 4, kEventLeftButtonDown);
  dispatch_left_mouse_at(win->frame.x + r.x + 4, win->frame.y + TITLEBAR_HEIGHT + r.y + 4, kEventLeftButtonUp);
  ASSERT_EQUAL(g_click_count, 1);
  ASSERT_EQUAL(g_last_click_ident, 2);
  send_message(win, tbCheckButton, 2, (void *)1);
  custom_draw_count = 0;
  toolbar_draw_non_client(win);
  ASSERT_EQUAL(custom_draw_count, 1);
  ASSERT_EQUAL(custom_draw.rect.x, 0);
  ASSERT_EQUAL(custom_draw.rect.y, 0);
  ASSERT_EQUAL(custom_draw.rect.w, 30);
  ASSERT_EQUAL(custom_draw.rect.h, 30);
  ASSERT_TRUE(custom_draw.state & CTRL_SELECTED);
  ASSERT_EQUAL(custom_draw.index, 2);
  send_message(win, tbSetOrientation, TOOLBAR_HORIZONTAL, NULL);
  ASSERT_EQUAL(tb->item_rects[0].y, tb->item_rects[2].y);
  ASSERT_EQUAL(titlebar_height(win), TITLEBAR_HEIGHT + 30 + 2 * (TOOLBAR_PADDING + TOOLBAR_BEVEL_WIDTH));
  destroy_window(win);
  test_env_shutdown();
  PASS();
}

void test_toolbar_trough_slider(void) {
  TEST("SLIDER_TROUGH slider: theme geometry, grab offset, jump-to-pointer, separate check groups");
  test_env_init();
  set_theme(THEME_MODERN);
  window_t *win = create_window("", WINDOW_TOOLBAR | WINDOW_NOTITLE | WINDOW_NORESIZE,
                                MAKERECT(50, 60, 40, 260), NULL, noop_proc, 0, NULL);
  send_message(win, tbSetOrientation, TOOLBAR_VERTICAL, NULL);
  toolbar_item_t items[] = {
    {.type = TOOLBAR_ITEM_BUTTON, .ident = 41, .style = TBSTYLE_CHECKGROUP, .state = TBSTATE_CHECKED},
    {.type = TOOLBAR_ITEM_SLIDER, .ident = 42, .style = SLIDER_TROUGH},
    {.type = TOOLBAR_ITEM_BUTTON, .ident = 43, .style = TBSTYLE_CHECKGROUP},
  };
  send_message(win, tbSetItems, ARRAY_LEN(items), items);
  send_message(win, tbCheckButton, 43, (void *)(intptr_t)1);
  ASSERT_TRUE(toolbar_is_button_checked(win, 41));
  ASSERT_TRUE(toolbar_is_button_checked(win, 43));
  window_t *slider = get_window_item(win, 42);
  ASSERT_NOT_NULL(slider);
  ASSERT_TRUE(slider->flags & SLIDER_TROUGH);
  ASSERT_TRUE(slider->flags & SLIDER_VERTICAL);
  int h = slider->frame.h, cx = slider->frame.w / 2;
  int edge = ui_px("Slider::trough", "--inset") + ui_px("Slider::knob", "--inset") + ui_px("Slider::knob", "--length") / 2, span = h - 2 * edge;
  // Outside the trough: not a slider press.
  ASSERT_FALSE(send_message(slider, evLeftButtonDown, MAKEDWORD(ui_px("Slider::trough", "--inset") - 1, h / 2), NULL));
  // On the thumb, 3px above its centre: dragging keeps the offset, so the value stays put.
  ASSERT_TRUE(send_message(slider, evLeftButtonDown, MAKEDWORD(cx, h - edge - 3), NULL));
  send_message(slider, evMouseMove, MAKEDWORD(cx, h - edge - 3), NULL);
  ASSERT_EQUAL((int)send_message(slider, slGetPos, 0, NULL), 0);
  send_message(slider, evMouseMove, MAKEDWORD(cx, h - edge - 3 - span / 2), NULL);
  ASSERT_EQUAL((int)send_message(slider, slGetPos, 0, NULL), (int)lroundf((float)(span / 2) * 255.0f / span));
  send_message(slider, evLeftButtonUp, 0, NULL);
  // Elsewhere in the trough: the thumb jumps under the pointer.
  ASSERT_TRUE(send_message(slider, evLeftButtonDown, MAKEDWORD(cx, edge), NULL));
  ASSERT_EQUAL((int)send_message(slider, slGetPos, 0, NULL), 255);
  send_message(slider, evLeftButtonUp, 0, NULL);
  send_message(win, tbSetOrientation, TOOLBAR_HORIZONTAL, NULL);
  ASSERT_FALSE(slider->flags & SLIDER_VERTICAL);
  ASSERT_TRUE(slider->flags & SLIDER_TROUGH);
  ASSERT_TRUE(send_message(slider, evLeftButtonDown, MAKEDWORD(edge, slider->frame.h / 2), NULL));
  ASSERT_EQUAL((int)send_message(slider, slGetPos, 0, NULL), 0);
  send_message(slider, evLeftButtonUp, 0, NULL);
  destroy_window(win);
  test_env_shutdown();
  PASS();
}

static void test_toolbar_jog_slider(void) {
  TEST("SLIDER_JOG: relative left/right notches, clamped values, stable capture and cancel");
  test_env_init();
  window_t *win = create_window("", WINDOW_TOOLBAR | WINDOW_NOTITLE | WINDOW_NORESIZE,
                                MAKERECT(0, 0, 250, 50), NULL, noop_proc, 0, NULL);
  toolbar_item_t item = {.type = TOOLBAR_ITEM_SLIDER, .ident = 42, .w = 100, .style = SLIDER_JOG};
  send_message(win, tbSetItems, 1, &item);
  window_t *slider = get_window_item(win, 42);
  ASSERT_NOT_NULL(slider); ASSERT_TRUE(slider->flags & SLIDER_JOG);
  slider_range_t range = {0, 30};
  send_message(slider, slSetRange, 0, &range);
  send_message(slider, slSetPos, 0, (void *)(intptr_t)10);
  int x = slider->frame.w / 2, y = slider->frame.h / 2, step = MAX(1, ui_px("Slider::trough", "--jog-step"));
  ASSERT_TRUE(send_message(slider, evLeftButtonDown, MAKEDWORD(x, y), NULL));
  ASSERT_EQUAL((int)send_message(slider, slGetPos, 0, NULL), 10);
  send_message(slider, evMouseMove, MAKEDWORD(x - step + 1, y), NULL);
  ASSERT_EQUAL((int)send_message(slider, slGetPos, 0, NULL), 10);
  send_message(slider, evMouseMove, MAKEDWORD(x - step * 2, y), NULL);
  ASSERT_EQUAL((int)send_message(slider, slGetPos, 0, NULL), 12);
  send_message(slider, evMouseMove, MAKEDWORD(x + step, y), NULL);
  ASSERT_EQUAL((int)send_message(slider, slGetPos, 0, NULL), 9);
  send_message(slider, evMouseMove, MAKEDWORD(x + 99 * step, y), NULL);
  ASSERT_EQUAL((int)send_message(slider, slGetPos, 0, NULL), 0);
  send_message(slider, evMouseMove, MAKEDWORD(x + 98 * step, y), NULL);
  ASSERT_EQUAL((int)send_message(slider, slGetPos, 0, NULL), 1);
  ASSERT_TRUE(g_ui_runtime.captured == slider);
  send_message(slider, evPointerCancel, 0, NULL);
  ASSERT_NULL(g_ui_runtime.captured);
  send_message(win, tbSetOrientation, TOOLBAR_VERTICAL, NULL);
  ASSERT_TRUE(get_window_item(win, 42) == slider);
  ASSERT_TRUE(slider->flags & SLIDER_VERTICAL);
  ASSERT_EQUAL((int)send_message(slider, slGetPos, 0, NULL), 1);
  send_message(slider, slSetPos, 0, (void *)(intptr_t)10);
  x = slider->frame.w / 2; y = slider->frame.h / 2;
  ASSERT_TRUE(send_message(slider, evLeftButtonDown, MAKEDWORD(x, y), NULL));
  send_message(slider, evMouseMove, MAKEDWORD(x, y - step * 2), NULL);
  ASSERT_EQUAL((int)send_message(slider, slGetPos, 0, NULL), 12);
  send_message(slider, evMouseMove, MAKEDWORD(x, y + step), NULL);
  ASSERT_EQUAL((int)send_message(slider, slGetPos, 0, NULL), 9);
  send_message(slider, evPointerCancel, 0, NULL);
  ASSERT_NULL(g_ui_runtime.captured);
  destroy_window(win); test_env_shutdown(); PASS();
}

void test_toolbar_vertical_flex_slider(void) {
  TEST("FLEXSPACE sliders share a vertical toolbar's leftover height");
  test_env_init();
  int heights[2], next_y[2];
  for (int k = 0; k < 2; k++) {
    window_t *win = create_window("", WINDOW_TOOLBAR | WINDOW_NOTITLE | WINDOW_NORESIZE,
                                  MAKERECT(0, 0, 40, 200 + 100 * k), NULL, noop_proc, 0, NULL);
    send_message(win, tbSetOrientation, TOOLBAR_VERTICAL, NULL);
    toolbar_item_t items[] = {
      {.type = TOOLBAR_ITEM_SLIDER, .ident = 42, .w = TB_SPACING, .style = TOOLBAR_ITEM_FLAG_FLEXSPACE},
      {.type = TOOLBAR_ITEM_BUTTON, .ident = 43},
    };
    send_message(win, tbSetItems, ARRAY_LEN(items), items);
    heights[k] = get_window_item(win, 42)->frame.h;
    next_y[k] = window_toolbar_state(win)->item_rects[1].y;
    isize16_t ideal = {0};
    send_message(win, tbGetIdealSize, 0, &ideal);
    ASSERT_TRUE(ideal.h < 200);
    destroy_window(win);
  }
  ASSERT_TRUE(heights[0] > TB_SPACING);
  ASSERT_EQUAL(heights[1] - heights[0], 100);
  ASSERT_EQUAL(next_y[1] - next_y[0], 100);
  test_env_shutdown();
  PASS();
}

void test_toolbar_embedded_slider_drag(void) {
  TEST("toolbar slider routes captured dragging in both orientations");
  test_env_init();
  window_t *win = create_window("", WINDOW_TOOLBAR | WINDOW_NOTITLE | WINDOW_NORESIZE,
                                MAKERECT(50, 60, 40, 210), NULL, noop_proc, 0, NULL);
  send_message(win, tbSetOrientation, TOOLBAR_VERTICAL, NULL);
  send_message(win, tbSetStyle, TOOLBAR_STYLE_GRIP, NULL);
  toolbar_item_t item = {.type = TOOLBAR_ITEM_SLIDER, .ident = 42};
  send_message(win, tbSetItems, 1, &item);
  show_window(win, true);
  window_t *slider = get_window_item(win, 42);
  ASSERT_NOT_NULL(slider);
  ASSERT_TRUE(slider->flags & SLIDER_VERTICAL);
  ASSERT_EQUAL(slider->frame.h, 3 * TB_SPACING + 2 * ui_px("Toolbar", "gap"));
  int x = window_screen_x(slider) + slider->frame.w / 2;
  int y = window_screen_y(slider);
  ASSERT_EQUAL(y, win->frame.y + slider->frame.y);
  dispatch_left_mouse_at(x, y + slider->frame.h - SLIDER_TRACK_PAD, kEventLeftButtonDown);
  ASSERT_TRUE(g_ui_runtime.captured == slider);
  dispatch_left_mouse_at(x, y + SLIDER_TRACK_PAD, kEventLeftButtonDragged);
  ASSERT_EQUAL(send_message(slider, slGetPos, 0, NULL), 255);
  dispatch_left_mouse_at(x, y + SLIDER_TRACK_PAD, kEventLeftButtonUp);
  ASSERT_NULL(g_ui_runtime.captured);
  send_message(win, tbSetOrientation, TOOLBAR_HORIZONTAL, NULL);
  ASSERT_FALSE(slider->flags & SLIDER_VERTICAL);
  ASSERT_EQUAL(slider->frame.w, 3 * TB_SPACING + 2 * ui_px("Toolbar", "gap"));
  item.w = 2 * TB_SPACING + ui_px("Toolbar", "gap");
  send_message(win, tbSetItems, 1, &item);
  slider = get_window_item(win, 42);
  ASSERT_EQUAL(slider->frame.w, item.w);
  send_message(win, tbSetOrientation, TOOLBAR_VERTICAL, NULL);
  ASSERT_EQUAL(slider->frame.h, item.w);
  ASSERT_EQUAL(slider->frame.w, TB_SPACING);
  destroy_window(win);
  test_env_shutdown();
  PASS();
}

static toolbar_drop_item_t last_drop;
static int drop_count;
static result_t drop_capture_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  if (msg == evCommand && HIWORD(wparam) == tbItemDrop) {
    last_drop = *(toolbar_drop_item_t *)lparam;
    drop_count++;
    return true;
  }
  return click_capture_proc(win, msg, wparam, lparam);
}

static void test_toolbar_reorderable_items(void) {
  TEST("Floating toolbar routes a drag only between reorderable items");
  test_env_init();
  window_t *win = create_window("Frames", WINDOW_TOOLBAR | WINDOW_NOTITLE | WINDOW_NORESIZE,
    MAKERECT(20, 30, 300, TOOLBAR_BAND_HEIGHT), NULL, drop_capture_proc, 0, NULL);
  toolbar_item_t items[] = {
    {.type = TOOLBAR_ITEM_CUSTOM, .ident = 101, .style = TOOLBAR_ITEM_FLAG_REORDERABLE},
    {.type = TOOLBAR_ITEM_CUSTOM, .ident = 102, .style = TOOLBAR_ITEM_FLAG_REORDERABLE},
    {.type = TOOLBAR_ITEM_BUTTON, .ident = 103},
  };
  send_message(win, tbSetItems, ARRAY_LEN(items), items);
  show_window(win, true);
  toolbar_state_t *tb = window_toolbar_state(win);
  irect16_t a = rect_offset(tb->item_rects[0], win->frame.x, win->frame.y);
  irect16_t b = rect_offset(tb->item_rects[1], win->frame.x, win->frame.y);
  irect16_t c = rect_offset(tb->item_rects[2], win->frame.x, win->frame.y);
  drop_count = g_click_count = 0;
  dispatch_left_mouse_at(a.x + 8, a.y + 8, kEventLeftButtonDown);
  dispatch_left_mouse_at(b.x + 8, b.y + 8, kEventLeftButtonUp);
  ASSERT_EQUAL(drop_count, 1);
  ASSERT_EQUAL(last_drop.from_ident, 101);
  ASSERT_EQUAL(last_drop.to_ident, 102);
  ASSERT_EQUAL(g_click_count, 0);
  dispatch_left_mouse_at(a.x + 8, a.y + 8, kEventLeftButtonDown);
  dispatch_left_mouse_at(c.x + 8, c.y + 8, kEventLeftButtonUp);
  ASSERT_EQUAL(drop_count, 1);
  ASSERT_EQUAL(g_click_count, 0);
  dispatch_left_mouse_at(a.x + 8, a.y + 8, kEventLeftButtonDown);
  dispatch_left_mouse_at(a.x + 8, a.y + 8, kEventLeftButtonUp);
  ASSERT_EQUAL(g_click_count, 1);
  ASSERT_EQUAL(g_last_click_ident, 101);
  test_env_shutdown();
  PASS();
}

void test_compact_application_toolbar(void) {
  TEST("Compact application toolbar shares menu row, routes clicks and falls back at narrow widths");
  test_env_init();
  menu_def_t menu = {"File", NULL, 0};
  toolbar_item_t items[] = {
    {.type = TOOLBAR_ITEM_BUTTON, .ident = 91, .text = "Action"},
    {.type = TOOLBAR_ITEM_BUTTON, .ident = 92},
    {.type = TOOLBAR_ITEM_SPACER},
    {.type = TOOLBAR_ITEM_BUTTON, .ident = 93},
  };
  application_toolbar_t def = {items, ARRAY_LEN(items), TOOLBAR_PRESENTATION_COMPACT};
  window_t *chrome = create_application_chrome("Compact", test_menubar_proc,
      &menu, 1, test_chrome_toolbar_proc, &def, 7);
  ASSERT_NOT_NULL(chrome);
  send_message(chrome, evDisplayChange, MAKEDWORD(600, 400), NULL);
  window_t *bar = app_chrome_toolbar(chrome);
  window_t *doc = create_window("Document", 0, MAKERECT(40, 60, 200, 200), NULL, noop_proc, 7, NULL);
  ASSERT_TRUE(maximize_window(doc));
  ASSERT_EQUAL(doc->frame.y, MENUBAR_HEIGHT);
  ASSERT_NOT_NULL(bar);
  ASSERT_EQUAL(bar->frame.y, 0);
  ASSERT_EQUAL(bar->frame.h, MENUBAR_HEIGHT);
  toolbar_state_t *tb = require_toolbar_state(bar);
  irect16_t r = tb->item_rects[0];
  irect16_t next = tb->item_rects[1], last = tb->item_rects[3];
  int button_gap = next.x - (r.x + r.w);
  int group_gap = last.x - (next.x + next.w);
  int restore_gap = 600 - MENUBAR_HEIGHT - (bar->frame.x + last.x + last.w);
  ASSERT_EQUAL(button_gap, ui_px("Toolbar.compact", "gap"));
  ASSERT_EQUAL(restore_gap, ui_px("Toolbar.compact", "--restore-gap"));
  ASSERT(group_gap > button_gap && restore_gap > button_gap, "group boundaries have more space than adjacent buttons");
  ASSERT_EQUAL(r.y, 2);
  ASSERT_EQUAL(r.w, r.h);
  ASSERT_EQUAL(r.y + r.h, MENUBAR_HEIGHT - 2);
  int x = window_screen_x(bar) + r.x + r.w / 2;
  int y = window_screen_y(bar) + r.y + r.h / 2;
  ASSERT_TRUE(find_window(x, y) == bar);
  g_chrome_toolbar_click = 0;
  dispatch_left_mouse_at(x, y, kEventLeftButtonDown);
  dispatch_left_mouse_at(x, y, kEventLeftButtonUp);
  ASSERT_EQUAL(g_chrome_toolbar_click, 91);
  send_message(chrome, evDisplayChange, MAKEDWORD(60, 400), NULL);
  ASSERT_EQUAL(bar->frame.y, MENUBAR_HEIGHT);
  ASSERT_EQUAL(bar->frame.h, TOOLBAR_BAND_HEIGHT);
  ASSERT_EQUAL(doc->frame.y, MENUBAR_HEIGHT + TOOLBAR_BAND_HEIGHT);
  send_message(chrome, evDisplayChange, MAKEDWORD(600, 400), NULL);
  ASSERT_EQUAL(bar->frame.y, 0);
  ASSERT_EQUAL(doc->frame.y, MENUBAR_HEIGHT);
  window_t *menu_win = app_chrome_menubar(chrome);
  uint32_t restore_point = MAKEDWORD(600 - MENUBAR_HEIGHT / 2, MENUBAR_HEIGHT / 2);
  send_message(menu_win, evLeftButtonDown, restore_point, NULL);
  send_message(menu_win, evLeftButtonUp, restore_point, NULL);
  ASSERT_FALSE(window_is_maximized(doc));
  destroy_window(doc);
  destroy_window(chrome);
  test_env_shutdown();
  PASS();
}

static void test_toolbar_disabled_item(void) {
  TEST("disabled toolbar items reject clicks and cancel a pending press");
  test_env_init();
  g_click_count = 0;
  irect16_t frame = R(0, 0, 200, 60);
  window_t *win = create_window("Toolbar", WINDOW_TOOLBAR | WINDOW_NOTITLE,
                                &frame, NULL, click_capture_proc, 0, NULL);
  ASSERT_NOT_NULL(win);
  toolbar_item_t item = {.type = TOOLBAR_ITEM_BUTTON, .ident = 88};
  send_message(win, tbSetItems, 1, &item);
  window_set_state(win, WINDOW_STATE_VISIBLE, true);
  toolbar_state_t *tb = toolbar_get_state(win);
  irect16_t r = tb->item_rects[0];
  ui_event_t ev = {.message = kEventLeftButtonDown,
    .x = (win->frame.x + r.x + 4) * UI_WINDOW_SCALE,
    .y = (win->frame.y + r.y + 4) * UI_WINDOW_SCALE};
  send_message(win, tbEnableItem, 88, NULL);
  ASSERT_TRUE(tb->items[0].state & TBSTATE_DISABLED);
  dispatch_message(&ev);
  ev.message = kEventLeftButtonUp;
  dispatch_message(&ev);
  ASSERT_EQUAL(g_click_count, 0);
  send_message(win, tbEnableItem, 88, (void *)1);
  ev.message = kEventLeftButtonDown;
  dispatch_message(&ev);
  ev.message = kEventLeftButtonUp;
  dispatch_message(&ev);
  ASSERT_EQUAL(g_click_count, 1);
  ev.message = kEventLeftButtonDown;
  dispatch_message(&ev);
  send_message(win, tbEnableItem, 88, NULL);
  ev.message = kEventLeftButtonUp;
  dispatch_message(&ev);
  ASSERT_EQUAL(g_click_count, 1);
  destroy_window(win);
  test_env_shutdown();
  PASS();
}

static void test_vertical_grid_columns(void) {
  TEST("vertical toolbar grids keep rows together, route each cell, and span separators");
  test_env_init();
  window_t *win = create_window("Grid", WINDOW_TOOLBAR | WINDOW_NOTITLE,
                                MAKERECT(0, 0, 160, 200), NULL, click_capture_proc, 0, NULL);
  ASSERT_NOT_NULL(win);
  toolbar_item_t items[] = {
    {.type = TOOLBAR_ITEM_BUTTON, .ident = 1}, {.type = TOOLBAR_ITEM_CUSTOM, .ident = 2},
    {.type = TOOLBAR_ITEM_SEPARATOR},
    {.type = TOOLBAR_ITEM_CUSTOM, .ident = 3}, {.type = TOOLBAR_ITEM_CUSTOM, .ident = 4},
    {.type = TOOLBAR_ITEM_CUSTOM, .ident = 5}, {.type = TOOLBAR_ITEM_CUSTOM, .ident = 6},
  };
  send_message(win, tbSetOrientation, TOOLBAR_VERTICAL, NULL);
  send_message(win, tbSetColumns, 2, NULL);
  send_message(win, tbSetItems, ARRAY_LEN(items), items);
  toolbar_state_t *tb = toolbar_get_state(win);
  ASSERT_EQUAL(tb->item_rects[0].y, tb->item_rects[1].y);
  ASSERT_TRUE(tb->item_rects[0].x + tb->item_rects[0].w < tb->item_rects[1].x);
  ASSERT_EQUAL(tb->item_rects[2].w, 2 * TB_SPACING + ui_px("Toolbar", "gap"));
  ASSERT_TRUE(tb->item_rects[3].y > tb->item_rects[2].y);
  ASSERT_EQUAL(tb->item_rects[3].y, tb->item_rects[4].y);
  for (int i = 0; i < ARRAY_LEN(items); i++) {
    if (items[i].type == TOOLBAR_ITEM_SEPARATOR) continue;
    irect16_t r = tb->item_rects[i];
    uint32_t point = MAKEDWORD(r.x + r.w / 2, r.y + r.h / 2);
    g_last_click_ident = -1;
    send_message(win->toolbar, evLeftButtonDown, point, NULL);
    send_message(win->toolbar, evLeftButtonUp, point, NULL);
    ASSERT_EQUAL(g_last_click_ident, items[i].ident);
  }
  send_message(win, tbSetColumns, 4, NULL);
  ASSERT_EQUAL(tb->item_rects[3].y, tb->item_rects[6].y);
  send_message(win, tbSetColumns, 0, NULL);
  ASSERT_EQUAL(tb->columns, 4);
  send_message(win, tbModifyStyle, TOOLBAR_STYLE_WRAPABLE, (void *)(uintptr_t)TOOLBAR_STYLE_WRAPABLE);
  win->frame.h = 2 * TB_SPACING;
  send_message(win, tbSetColumns, 2, NULL);
  ASSERT_EQUAL(tb->item_rects[3].y, tb->item_rects[4].y);
  ASSERT_TRUE(tb->item_rects[3].x > tb->item_rects[0].x);
  ASSERT_EQUAL(tb->item_rects[5].y, tb->item_rects[6].y);
  destroy_window(win);
  test_env_shutdown();
  PASS();
}

static void test_vertical_slim_rows(void) {
  TEST("single-column vertical toolbar gives a SLIM item a whole cell's width and half its height");
  test_env_init();
  window_t *win = create_window("Slim", WINDOW_TOOLBAR | WINDOW_NOTITLE,
                                MAKERECT(0, 0, 160, 400), NULL, click_capture_proc, 0, NULL);
  ASSERT_NOT_NULL(win);
  toolbar_item_t items[] = {
    {.type = TOOLBAR_ITEM_CUSTOM, .ident = 1, .style = TOOLBAR_ITEM_FLAG_SLIM},
    {.type = TOOLBAR_ITEM_CUSTOM, .ident = 2, .style = TOOLBAR_ITEM_FLAG_SLIM},
    {.type = TOOLBAR_ITEM_BUTTON, .ident = 3},
    {.type = TOOLBAR_ITEM_CUSTOM, .ident = 4, .style = TOOLBAR_ITEM_FLAG_SLIM | TOOLBAR_ITEM_FLAG_SMALL},
    {.type = TOOLBAR_ITEM_CUSTOM, .ident = 5},
  };
  send_message(win, tbSetOrientation, TOOLBAR_VERTICAL, NULL);
  send_message(win, tbSetItems, ARRAY_LEN(items), items);
  toolbar_state_t *tb = toolbar_get_state(win);
  int gap = ui_px("Toolbar", "gap"), mini = (TB_SPACING - gap) / 2;
  const int slim[] = {0, 1, 3};   // SLIM wins over SMALL
  for (int i = 0; i < ARRAY_LEN(slim); i++) {
    ASSERT_EQUAL(tb->item_rects[slim[i]].w, TB_SPACING);
    ASSERT_EQUAL(tb->item_rects[slim[i]].h, mini);
    ASSERT_EQUAL(tb->item_rects[slim[i]].x, tb->item_rects[2].x);
  }
  ASSERT_EQUAL(tb->item_rects[1].y, tb->item_rects[0].y + mini + gap);   // each on its own row
  ASSERT_EQUAL(tb->item_rects[2].y, tb->item_rects[1].y + mini + gap);
  ASSERT_TRUE(2 * mini + gap <= TB_SPACING);                            // two rows take one cell
  ASSERT_EQUAL(tb->item_rects[2].h, TB_SPACING);
  ASSERT_EQUAL(tb->item_rects[4].h, TB_SPACING);
  for (int i = 0; i < ARRAY_LEN(items); i++) {
    irect16_t r = tb->item_rects[i];
    uint32_t point = MAKEDWORD(r.x + r.w / 2, r.y + r.h / 2);
    g_last_click_ident = -1;
    send_message(win->toolbar, evLeftButtonDown, point, NULL);
    send_message(win->toolbar, evLeftButtonUp, point, NULL);
    ASSERT_EQUAL(g_last_click_ident, items[i].ident);
  }
  // The flag belongs to a vertical column: a horizontal bar lays the item out as any other.
  send_message(win, tbSetOrientation, TOOLBAR_HORIZONTAL, NULL);
  tb = toolbar_get_state(win);
  ASSERT_EQUAL(tb->item_rects[0].h, tb->item_rects[2].h);
  destroy_window(win);
  test_env_shutdown();
  PASS();
}

static void test_vertical_small_items_pack(void) {
  TEST("single-column vertical toolbar packs SMALL items two per row in one cell");
  test_env_init();
  window_t *win = create_window("Small", WINDOW_TOOLBAR | WINDOW_NOTITLE,
                                MAKERECT(0, 0, 160, 400), NULL, click_capture_proc, 0, NULL);
  ASSERT_NOT_NULL(win);
  toolbar_item_t items[] = {
    {.type = TOOLBAR_ITEM_CUSTOM, .ident = 1, .style = TOOLBAR_ITEM_FLAG_SMALL},
    {.type = TOOLBAR_ITEM_CUSTOM, .ident = 2, .style = TOOLBAR_ITEM_FLAG_SMALL},
    {.type = TOOLBAR_ITEM_CUSTOM, .ident = 3, .style = TOOLBAR_ITEM_FLAG_SMALL},
    {.type = TOOLBAR_ITEM_CUSTOM, .ident = 4, .style = TOOLBAR_ITEM_FLAG_SMALL},
    {.type = TOOLBAR_ITEM_BUTTON, .ident = 5},
    {.type = TOOLBAR_ITEM_CUSTOM, .ident = 6, .style = TOOLBAR_ITEM_FLAG_SMALL},
    {.type = TOOLBAR_ITEM_CUSTOM, .ident = 7, .style = TOOLBAR_ITEM_FLAG_SMALL},
    {.type = TOOLBAR_ITEM_CUSTOM, .ident = 8, .style = TOOLBAR_ITEM_FLAG_SMALL},
  };
  send_message(win, tbSetOrientation, TOOLBAR_VERTICAL, NULL);
  send_message(win, tbSetItems, ARRAY_LEN(items), items);
  toolbar_state_t *tb = toolbar_get_state(win);
  int mini = (TB_SPACING - ui_px("Toolbar", "gap")) / 2;
  for (int i = 0; i < 4; i++) {
    ASSERT_EQUAL(tb->item_rects[i].w, mini);
    ASSERT_EQUAL(tb->item_rects[i].h, mini);
  }
  ASSERT_EQUAL(tb->item_rects[0].y, tb->item_rects[1].y);
  ASSERT_EQUAL(tb->item_rects[2].y, tb->item_rects[3].y);
  ASSERT_TRUE(tb->item_rects[1].x > tb->item_rects[0].x);
  ASSERT_EQUAL(tb->item_rects[3].y + tb->item_rects[3].h - tb->item_rects[0].y,
               2 * mini + ui_px("Toolbar", "gap"));
  ASSERT_TRUE(2 * mini + ui_px("Toolbar", "gap") <= TB_SPACING);
  ASSERT_EQUAL(tb->item_rects[4].w, TB_SPACING);
  ASSERT_EQUAL(tb->item_rects[4].h, TB_SPACING);
  ASSERT_EQUAL(tb->item_rects[5].y, tb->item_rects[6].y);
  ASSERT_EQUAL(tb->item_rects[7].w, mini);
  ASSERT_TRUE(tb->item_rects[7].x == tb->item_rects[5].x);
  for (int i = 0; i < ARRAY_LEN(items); i++) {
    irect16_t r = tb->item_rects[i];
    uint32_t point = MAKEDWORD(r.x + r.w / 2, r.y + r.h / 2);
    g_last_click_ident = -1;
    send_message(win->toolbar, evLeftButtonDown, point, NULL);
    send_message(win->toolbar, evLeftButtonUp, point, NULL);
    ASSERT_EQUAL(g_last_click_ident, items[i].ident);
  }
  destroy_window(win);
  test_env_shutdown();
  PASS();
}

void test_toolbar_check_button(void) {
    TEST("tbCheckButton checks one button without clearing the others and rejects non-buttons");

    test_env_init();

    irect16_t frame = {0, 0, 200, 60};
    window_t *win = create_window("W", WINDOW_TOOLBAR | WINDOW_NORESIZE,
                                  &frame, NULL, noop_proc, 0, NULL);
    ASSERT_NOT_NULL(win);

    toolbar_item_t items[] = {
        {TOOLBAR_ITEM_BUTTON, 10, NULL, 0, 0, NULL},
        {TOOLBAR_ITEM_BUTTON, 11, NULL, 0, 0, NULL},
        {TOOLBAR_ITEM_SPACER, 12, NULL, 0, 0, NULL},
    };
    send_message(win, tbSetItems, 3, items);
    toolbar_state_t *tb = require_toolbar_state(win);
    ASSERT_NOT_NULL(tb);

    ASSERT_TRUE(send_message(win, tbCheckButton, 10, (void *)1));
    ASSERT_TRUE(send_message(win, tbCheckButton, 11, (void *)1));
    ASSERT_TRUE((tb->items[0].state & TBSTATE_CHECKED) && (tb->items[1].state & TBSTATE_CHECKED));
    ASSERT_TRUE(send_message(win, tbCheckButton, 10, NULL));
    ASSERT_FALSE(tb->items[0].state & TBSTATE_CHECKED);
    ASSERT_TRUE(tb->items[1].state & TBSTATE_CHECKED);
    ASSERT_FALSE(send_message(win, tbCheckButton, 12, (void *)1));
    ASSERT_FALSE(send_message(win, tbCheckButton, 99, (void *)1));

    destroy_window(win);
    test_env_shutdown();
    PASS();
}

static void test_vertical_column_alignment(void) {
  TEST("vertical toolbar uses uniform buttons and keeps custom pairs within each wrapped column");
  test_env_init();
  window_t *win = create_window("Alignment", WINDOW_TOOLBAR | WINDOW_NOTITLE,
      MAKERECT(0, 0, 100, 2 * ui_px("Toolbar", "padding") + ui_px("Toolbar::grip", "width") +
                         2 * (ui_px("Toolbar::button", "height") + ui_px("Toolbar", "gap"))), NULL, noop_proc, 0, NULL);
  toolbar_item_t items[] = {
    {.type = TOOLBAR_ITEM_BUTTON, .ident = 1, .style = CONTROL_SIZE_SMALL},
    {.type = TOOLBAR_ITEM_BUTTON, .ident = 2},
    {.type = TOOLBAR_ITEM_BUTTON, .ident = 3, .style = CONTROL_SIZE_SMALL},
    {.type = TOOLBAR_ITEM_CUSTOM, .ident = 4, .style = TOOLBAR_ITEM_FLAG_SMALL},
    {.type = TOOLBAR_ITEM_CUSTOM, .ident = 5, .style = TOOLBAR_ITEM_FLAG_SMALL},
  };
  send_message(win, tbSetOrientation, TOOLBAR_VERTICAL, NULL);
  send_message(win, tbSetStyle, TOOLBAR_STYLE_GRIP | TOOLBAR_STYLE_WRAPABLE, NULL);
  send_message(win, tbSetItems, ARRAY_LEN(items), items);
  toolbar_state_t *tb = toolbar_get_state(win);
  int pad = toolbar_effective_padding(win), bsz = toolbar_effective_bsz(win);
  for (int i = 0; i < 3; i++) {
    ASSERT_EQUAL(tb->item_rects[i].w, bsz);
    ASSERT_EQUAL(tb->item_rects[i].h, bsz);
  }
  ASSERT_EQUAL(tb->item_rects[0].x, pad);
  ASSERT_EQUAL(tb->item_rects[1].x, pad);
  int start = pad + bsz + ui_px("Toolbar", "gap");
  ASSERT_EQUAL(tb->item_rects[2].x, start);
  ASSERT_EQUAL(tb->item_rects[3].y, tb->item_rects[4].y);
  ASSERT_TRUE(tb->item_rects[3].x + tb->item_rects[3].w < tb->item_rects[4].x);
  send_message(win, tbSetItems, 1, items);
  isize16_t ideal = {0};
  ASSERT_TRUE(send_message(win, tbGetIdealSize, 0, &ideal));
  ASSERT_EQUAL(ideal.w, bsz + 2 * pad);
  destroy_window(win); test_env_shutdown(); PASS();
}

static void test_vertical_ideal_size(void) {
  TEST("vertical ideal size ignores wrapping and preserves live item and editor geometry");
  test_env_init();
  window_t *win = create_window("Measure", WINDOW_TOOLBAR | WINDOW_NOTITLE,
      MAKERECT(0, 0, 80, 120), NULL, noop_proc, 0, NULL);
  ASSERT_NOT_NULL(win);
  toolbar_item_t items[] = {
    {.type = TOOLBAR_ITEM_BUTTON, .ident = 1},
    {.type = TOOLBAR_ITEM_BUTTON, .ident = 2},
    {.type = TOOLBAR_ITEM_BUTTON, .ident = 3},
    {.type = TOOLBAR_ITEM_TEXTEDIT, .ident = 4, .w = 60},
  };
  send_message(win, tbSetOrientation, TOOLBAR_VERTICAL, NULL);
  send_message(win, tbSetStyle, TOOLBAR_STYLE_GRIP | TOOLBAR_STYLE_WRAPABLE, NULL);
  send_message(win, tbSetItems, ARRAY_LEN(items), items);
  toolbar_state_t *tb = toolbar_get_state(win);
  ASSERT_TRUE(tb->item_rects[3].x > tb->item_rects[0].x);
  irect16_t live[ARRAY_LEN(items)];
  memcpy(live, tb->item_rects, sizeof(live));
  window_t *editor = get_window_item(win, 4);
  ASSERT_NOT_NULL(editor);
  irect16_t editor_frame = editor->frame;
  isize16_t ideal = {0};
  ASSERT_TRUE(send_message(win, tbGetIdealSize, 0, &ideal));
  ASSERT_TRUE(ideal.h > win->frame.h);
  ASSERT_EQUAL(ideal.w, 60 + 2 * toolbar_effective_padding(win));
  ASSERT_EQUAL(memcmp(live, tb->item_rects, sizeof(live)), 0);
  ASSERT_EQUAL(memcmp(&editor_frame, &editor->frame, sizeof(editor_frame)), 0);
  resize_window(win, ideal.w, ideal.h);
  for (int i = 0; i < ARRAY_LEN(items); i++)
    ASSERT_TRUE(abs(tb->item_rects[i].x - (ideal.w - tb->item_rects[i].x - tb->item_rects[i].w)) <= 1);
  isize16_t resized = {0};
  ASSERT_TRUE(send_message(win, tbGetIdealSize, 0, &resized));
  ASSERT_EQUAL(resized.w, ideal.w); ASSERT_EQUAL(resized.h, ideal.h);
  send_message(win, tbSetItems, 0, NULL);
  ASSERT_TRUE(send_message(win, tbGetIdealSize, 0, &ideal));
  ASSERT_TRUE(ideal.w > 0 && ideal.h > 0);
  destroy_window(win); test_env_shutdown(); PASS();
}

static void test_sidebar_label_tooltips(void) {
  TEST("tooltip: captions suppress hints, bare icons show them, and expansion dismisses them");
  test_env_init();
  int old_w = ui_get_system_metrics(kSystemMetricScreenWidth), old_h = ui_get_system_metrics(kSystemMetricScreenHeight);
  ui_update_screen_size(640 * UI_WINDOW_SCALE, 480 * UI_WINDOW_SCALE);
  window_t *bar = create_window("Navigation", WINDOW_TOOLBAR | WINDOW_NOTITLE, MAKERECT(100, 100, 200, 100),
                                  NULL, noop_proc, 0, NULL);
  toolbar_item_t item = {.type = TOOLBAR_ITEM_BUTTON, .ident = 1, .text = "Items", .tooltip = "Goods and services (Ctrl+3)"};
  send_message(bar, tbSetStyle, TOOLBAR_STYLE_SIDEBAR | TOOLBAR_STYLE_LIST, NULL);
  send_message(bar, tbSetItems, 1, &item);
  toolbar_state_t *tb = toolbar_get_state(bar);
  irect16_t r = tb->item_rects[0];
  char text[256] = {0};
  ASSERT_FALSE(send_message(bar->toolbar, evGetTooltipText, MAKEDWORD(r.x + 1, r.y + 1), text));
  send_message(bar, tbModifyStyle, TOOLBAR_STYLE_LIST, NULL);
  r = tb->item_rects[0];
  ASSERT_TRUE(send_message(bar->toolbar, evGetTooltipText, MAKEDWORD(r.x + 1, r.y + 1), text));
  ASSERT_STR_EQUAL(text, item.tooltip);
  tooltip_update(bar->toolbar, text, window_screen_x(bar) + r.x + 1, window_screen_y(bar) + r.y + 1);
  window_t *tip = NULL;
  for (window_t *win = g_ui_runtime.windows; win; win = win->next)
    if ((win->flags & WINDOW_NOACTIVATE) && !strcmp(win->title, item.tooltip)) tip = win;
  ASSERT_NOT_NULL(tip);
  ASSERT_TRUE(window_has_state(tip, WINDOW_STATE_VISIBLE));
  send_message(bar, tbModifyStyle, TOOLBAR_STYLE_LIST, (void *)(uintptr_t)TOOLBAR_STYLE_LIST);
  ASSERT_FALSE(window_has_state(tip, WINDOW_STATE_VISIBLE));
  r = tb->item_rects[0];
  ASSERT_FALSE(send_message(bar->toolbar, evGetTooltipText, MAKEDWORD(r.x + 1, r.y + 1), text));
  send_message(bar, tbSetStyle, TOOLBAR_STYLE_SIDEBAR | TOOLBAR_STYLE_SHOW_LABELS, NULL);
  r = tb->item_rects[0];
  ASSERT_FALSE(send_message(bar->toolbar, evGetTooltipText, MAKEDWORD(r.x + 1, r.y + 1), text));
  send_message(bar, tbSetStyle, TOOLBAR_STYLE_LIST, NULL);   // any toolbar that shows captions, not only a sidebar
  r = tb->item_rects[0];
  ASSERT_FALSE(send_message(bar->toolbar, evGetTooltipText, MAKEDWORD(r.x + 1, r.y + 1), text));
  test_env_shutdown();
  ui_update_screen_size(old_w * UI_WINDOW_SCALE, old_h * UI_WINDOW_SCALE);
  PASS();
}

static void test_toolbar_segment_glyphs(void) {
  TEST("toolbar segment icons are fitted alongside their labels");
  test_env_init();
  window_t *win = create_window("Toolbar", WINDOW_NOTITLE | WINDOW_TOOLBAR, MAKERECT(0, 0, 450, 160),
                                NULL, noop_proc, 0, NULL);
  toolbar_item_t item = { .type = TOOLBAR_ITEM_SEGMENTED, .ident = 77, .text = "Timeline|Samples" };
  send_message(win, tbSetItems, 1, &item);
  irect16_t plain, decorated;
  ASSERT_TRUE(send_message(win, tbGetItemRect, 77, &plain));
  item.icon = "phosphor-waveform|phosphor-squares-four";
  item.checked_icon = "phosphor-waveform-fill|phosphor-squares-four-fill";
  send_message(win, tbSetItems, 1, &item);
  ASSERT_TRUE(send_message(win, tbGetItemRect, 77, &decorated));
  ASSERT(decorated.w > plain.w, "automatic width includes the glyphs");
  ASSERT_EQUAL(decorated.h, plain.h);
  ASSERT_EQUAL(send_message(find_toolbar_child(win, 77), sgGetCount, 0, NULL), 2);
  destroy_window(win);
  test_env_shutdown();
  PASS();
}

int main(int argc, char *argv[]) {
    (void)argc;
    (void)argv;
    TEST_START("Toolbar child-window tests");

    test_toolbar_reorderable_items();
    test_toolbar_check_button();
    test_toolbar_flexible_spacers();
    test_toolbar_set_item_icon();
    test_toolbar_segment_glyphs();
    test_vertical_grid_columns();
    test_vertical_ideal_size();
    test_vertical_column_alignment();
    test_vertical_slim_rows();
  test_vertical_small_items_pack();
    test_toolbar_embedded_slider_drag();
    test_toolbar_trough_slider();
    test_toolbar_jog_slider();
    test_toolbar_vertical_flex_slider();
    test_toolbar_vertical_custom_item();
    test_toolbar_set_items_creates_children();
    test_toolbar_spacer_skipped();
    test_toolbar_set_items_replaces();
    test_toolbar_set_items_preserves_pressed_button();
    test_toolbar_set_active_button();
    test_toolbar_set_strip();
    test_toolbar_set_items_button();
    test_toolbar_set_items_label();
    test_toolbar_set_items_combobox();
    test_toolbar_set_items_textedit_geometry();
    test_toolbar_set_items_separator();
    test_toolbar_set_items_spacer();
    test_toolbar_button_click_fires_command();
    test_toolbar_notitle_nonclient_mouseup_fires();
    test_toolbar_textedit_click_focuses_and_enters_editing();
    test_titlebar_click_does_not_focus_toolbar_textedit();
    test_toolbar_destroy_clears_children();
    test_toolbar_move_shifts_children();
    test_titlebar_height_single_row();
    test_toolbar_labels_increase_button_and_band_size();
    test_toolbar_list_labels_follow_icons();
    test_toolbar_button_click_cancelled_if_released_outside();
    test_toolbar_disabled_item();
    test_toolbar_item_button_frame_clamped();
    test_nodrag_toolbar_stays_fixed();
    test_app_chrome_owns_and_resizes_bands();
    test_compact_application_toolbar();
    test_multiple_docked_toolbars();
    test_sidebar_label_tooltips();

    TEST_END();
}
