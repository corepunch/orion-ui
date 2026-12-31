#include "test_framework.h"
#include "test_env.h"
#include <orion/ui.h>
#include <orion/user/theme.h>
#include <orion/user/toolbar.h>
#include <orion/user/dock.h>

static theme_part_t recorded_part;
static ctrl_state_t recorded_state;
static int draw_count;

static void record_part(theme_part_t part, irect16_t r, ctrl_state_t state) {
  recorded_part = part;
  recorded_state = state;
  draw_count++;
}

static void test_switch_validation(void) {
  TEST("theme switching rejects invalid styles, callbacks and sheets without changing palette");
  test_env_init();
  set_theme(THEME_CLASSIC);
  uint32_t classic_color = get_sys_color(brControlBg);
  ASSERT_TRUE(set_theme(THEME_LIGHT));
  ASSERT_NOT_EQUAL(classic_color, get_sys_color(brControlBg));
  theme_t *light = get_theme(), *classic = theme_classic_instance();
  uint32_t light_color = get_sys_color(brControlBg);
  ASSERT_FALSE(set_theme((theme_style_t)-1));
  ASSERT_FALSE(set_theme((theme_style_t)255));
  ASSERT_TRUE(get_theme() == light);
  ASSERT_EQUAL(light_color, get_sys_color(brControlBg));

  bool result;
  // A theme whose style sheet does not load is rejected.
  const char *origin = classic->css_origin;
  style_sheet_t *sheet = classic->sheet;
  classic->css_origin = "orion/themes/missing.css"; classic->sheet = NULL;
  result = set_theme(THEME_CLASSIC);
  classic->css_origin = origin; classic->sheet = sheet;
  ASSERT_FALSE(result);
  ASSERT_TRUE(get_theme() == light);
  ASSERT_EQUAL(light_color, get_sys_color(brControlBg));
  ASSERT_FALSE(ui_flag("Scrollbar", "--overlay"));
  ASSERT_EQUAL(ui_px("Scrollbar", "width"), SCROLLBAR_WIDTH);
  ASSERT_TRUE(set_theme(THEME_CLASSIC));
  ASSERT_EQUAL(get_sys_color(brControlBg), classic_color);
  ASSERT_EQUAL(ui_px("Scrollbar", "width"), 13);
  int color_id = brControlBg;
  uint32_t override = 0xff123456;
  set_sys_colors(1, &color_id, &override);
  ASSERT_FALSE(set_theme(THEME_CLASSIC));
  ASSERT_EQUAL(get_sys_color(brControlBg), override);
  set_theme(THEME_LIGHT);
  set_theme(THEME_CLASSIC);
  ASSERT_EQUAL(get_sys_color(brControlBg), classic_color);
  test_env_shutdown();
  PASS();
}

static void test_navy_theme_palette(void) {
  TEST("Classic keeps its historical colors; Modern, Light and Navy use their palettes");
  test_env_init();
  if (get_theme()->style != THEME_MODERN) ASSERT_TRUE(set_theme(THEME_MODERN));
  ASSERT_EQUAL(get_theme()->style, THEME_MODERN);
  ASSERT_EQUAL(get_sys_color(brControlBg), WEB(0x303230));
  ASSERT_EQUAL(get_sys_color(brAccent), WEB(0x3073C5));
  ASSERT_TRUE(set_theme(THEME_LIGHT));
  ASSERT_EQUAL(get_sys_color(brControlBg), 0xffF3F3F3);
  ASSERT_TRUE(set_theme(THEME_NAVY));
  ASSERT_EQUAL(get_theme()->style, THEME_NAVY);
  ASSERT_EQUAL(get_sys_color(brControlBg), WEB(0x243D60));
  ASSERT_EQUAL(get_sys_color(brAccent), WEB(0x168CFA));
  ASSERT_EQUAL(get_sys_color(brWindowDarkBg), get_sys_color(brPanelDarker));
  ASSERT_EQUAL(get_sys_color(brStatusbarBg), get_sys_color(brPanelDarker));
  ASSERT_EQUAL(get_sys_color(brWorkspaceBg), get_sys_color(brPanelDarker));
  ASSERT_EQUAL(get_sys_color(brButtonInner), get_sys_color(brInactiveTitlebar));
  ASSERT_EQUAL(get_sys_color(brColumnViewBg), get_sys_color(brInactiveTitlebar));
  ASSERT_EQUAL(get_sys_color(brTextDisabled), get_sys_color(brInactiveTitlebarText));
  ASSERT_EQUAL(get_sys_color(brTextNormal), get_sys_color(brToolbarForeground));
  ASSERT_NOT_EQUAL(get_sys_color(brPanelDark), get_sys_color(brPanelDarker));
  ASSERT_NOT_EQUAL(get_sys_color(brPanelDark), get_sys_color(brControlBg));
  ASSERT_FALSE(set_theme(THEME_NAVY));
  ASSERT_FALSE(set_theme((theme_style_t)255));
  ASSERT_EQUAL(get_sys_color(brControlBg), WEB(0x243D60));
  ASSERT_TRUE(set_theme(THEME_CLASSIC));
  ASSERT_EQUAL(get_sys_color(brControlBg), 0xff3c3c3c);
  ASSERT_EQUAL(get_sys_color(brActiveTitlebar), 0xffa05a1e);
  ASSERT_EQUAL(get_sys_color(brStatusbarBg), 0xff2c2c2c);
  ASSERT_EQUAL(get_sys_color(brAccent), 0xff5ec4f3);
  ASSERT_TRUE(set_theme(THEME_NAVY));
  ASSERT_EQUAL(get_sys_color(brControlBg), WEB(0x243D60));
  ASSERT_TRUE(set_theme(THEME_MODERN));
  ASSERT_EQUAL(get_sys_color(brControlBg), WEB(0x303230));
  ASSERT_TRUE(set_theme(THEME_METRO));
  ASSERT_EQUAL(get_sys_color(brAccent), WEB(0x0078D7));
  ASSERT_EQUAL(ui_radius("Card"), 0);
  char bg[96];
  ASSERT_TRUE(ui_string("Card::plastic", "background", bg, sizeof(bg)) && strncmp(bg, "plastic(", 8));
  ASSERT_EQUAL(theme_foreground(THEME_PART_TOOLBAR_BUTTON, CTRL_DEFAULT), get_sys_color(brAccentText));
  ASSERT_TRUE(set_theme(THEME_MODERN));
  ASSERT_TRUE(ui_string("Card::plastic", "background", bg, sizeof(bg)) && !strncmp(bg, "plastic(", 8));
  test_env_shutdown();
  PASS();
}

static void test_classic_geometry(void) {
  TEST("Classic owns compact menu, caption, toolbar and scrollbar dimensions");
  test_env_init();
  if (get_theme()->style != THEME_CLASSIC) ASSERT_TRUE(set_theme(THEME_CLASSIC));
  ASSERT_EQUAL(ui_px("MenuBar", "height"), FONT_SIZE + 5);
  ASSERT_EQUAL(ui_px("Window::titlebar", "height"), FONT_SIZE + 5);
  ASSERT_EQUAL(ui_px("Toolbar::button", "height"), SYSICON_SIZE + 4);
  ASSERT_EQUAL(theme_toolbar_band_height(), SYSICON_SIZE + 10);
  ASSERT_EQUAL(ui_px("Scrollbar", "width"), 13);
  window_t *win = test_env_create_window("classic", 0, 0, 200, 120, win_button, NULL);
  ASSERT_NOT_NULL(win);
  ASSERT_EQUAL(window_caption_height(win), ui_px("Window::titlebar", "height"));
  ASSERT_TRUE(set_theme(THEME_MODERN));
  ASSERT_EQUAL(ui_px("Window::titlebar", "height"), TITLEBAR_HEIGHT);
  ASSERT_EQUAL(ui_px("Toolbar::button", "height"), TB_SPACING);
  ASSERT_EQUAL(ui_px("Scrollbar", "width"), SCROLLBAR_WIDTH);
  destroy_window(win);
  test_env_shutdown();
  PASS();
}

static result_t floating_theme_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  return msg == evCreate || msg == evDestroy;
}

static void test_floating_toolbar_surface(void) {
  TEST("captionless floating toolbars share the window corner radius; docked bands do not use that surface");
  test_env_init();
  window_t *host = create_window("Workspace", 0, MAKERECT(0, 0, 600, 400), NULL, floating_theme_proc, 0, NULL);
  window_t *bar = create_window("Tools", WINDOW_TOOLBAR | WINDOW_NOTITLE | WINDOW_NORESIZE,
                               MAKERECT(0, 0, 1, 1), host, floating_theme_proc, 0, NULL);
  toolbar_item_t item = {.type = TOOLBAR_ITEM_BUTTON, .ident = 7, .icon = "play"};
  send_message(bar, tbSetStyle, TOOLBAR_STYLE_GRIP, NULL);
  send_message(bar, tbSetItems, 1, &item);
  isize16_t ideal = {0};
  ASSERT_TRUE(send_message(bar, tbGetIdealSize, 0, &ideal));
  resize_window(bar, ideal.w, ideal.h);
  ASSERT_TRUE(dock_window(bar, DOCK_FLOAT, DOCK_ALL_EDGES, DOCK_TOOLBAR, 0, 0));
  ASSERT_TRUE(toolbar_owns_floating_chrome(bar));
  const theme_style_t themes[] = {THEME_MODERN, THEME_LIGHT, THEME_CLASSIC, THEME_METRO, THEME_SILVER};
  for (size_t i = 0; i < ARRAY_LEN(themes); i++) {
    if (get_theme()->style != themes[i]) ASSERT_TRUE(set_theme(themes[i]));
    ASSERT_EQUAL(ui_radius("Toolbar::floating"), ui_radius("Window"));
  }
  ASSERT_TRUE(dock_set_side(bar, DOCK_TOP));
  ASSERT_FALSE(toolbar_owns_floating_chrome(bar));
  test_env_shutdown();
  PASS();
}

static void test_semantic_dispatch(void) {
  TEST("semantic dispatch preserves selection/focus, suppresses disabled transients and rejects invalid parts");
  theme_set_paint_recorder(&(theme_paint_recorder_t){ .part = record_part });
  draw_count = 0;
  theme_draw(THEME_PART_BUTTON, R(10, 20, 60, 24),
             CTRL_DISABLED | CTRL_SELECTED | CTRL_FOCUSED | CTRL_HOVER | CTRL_PRESSED);
  ctrl_state_t state = recorded_state;
  theme_draw((theme_part_t)-1, R(0, 0, 10, 10), CTRL_NORMAL);
  theme_draw(THEME_PART_COUNT, R(0, 0, 10, 10), CTRL_NORMAL);
  theme_draw(THEME_PART_BUTTON, R(0, 0, 0, 10), CTRL_NORMAL);
  theme_set_paint_recorder(NULL);
  ASSERT_EQUAL(draw_count, 1);
  ASSERT_EQUAL(recorded_part, THEME_PART_BUTTON);
  ASSERT_EQUAL(state, CTRL_DISABLED | CTRL_SELECTED | CTRL_FOCUSED);
  PASS();
}

static void test_control_parts(void) {
  TEST("fields and checked buttons send distinct semantic parts and state");
  test_env_init();
  window_t *field = test_env_create_window("field", 0, 0, 100, 24, win_textedit, NULL);
  window_t *button = test_env_create_window("toggle", 0, 0, 100, 24, win_button, NULL);
  ASSERT_NOT_NULL(field);
  ASSERT_NOT_NULL(button);
  button->flags |= BUTTON_PUSHLIKE;
  button->value = 1;
  g_ui_runtime.focused = field;
  theme_set_paint_recorder(&(theme_paint_recorder_t){ .part = record_part });
  send_message(field, evPaint, 0, NULL);
  theme_part_t field_part = recorded_part;
  ctrl_state_t field_state = recorded_state;
  send_message(button, evPaint, 0, NULL);
  theme_set_paint_recorder(NULL);
  ASSERT_EQUAL(field_part, THEME_PART_FIELD);
  ASSERT_TRUE(field_state & CTRL_FOCUSED);
  ASSERT_EQUAL(recorded_part, THEME_PART_BUTTON);
  ASSERT_TRUE(recorded_state & CTRL_SELECTED);
  ASSERT_FALSE(recorded_state & CTRL_PRESSED);
  test_env_shutdown();
  PASS();
}

static void test_all_parts(void) {
  TEST("both themes implement every part/state combination and selection foreground policy");
  test_env_init();
  for (int style = THEME_CLASSIC; style <= THEME_LAST; style++) {
    set_theme((theme_style_t)style);
    for (int part = 0; part < THEME_PART_COUNT; part++)
      for (int state = 0; state < 64; state++)
        theme_draw((theme_part_t)part, R(5, 7, 60, 24), (ctrl_state_t)state);
    ASSERT_EQUAL(theme_foreground(THEME_PART_LIST_ITEM, CTRL_SELECTED),
                 get_sys_color(style == THEME_CLASSIC ? brWindowDarkBg : brAccentText));
    ASSERT_EQUAL(theme_foreground(THEME_PART_BUTTON, CTRL_DISABLED | CTRL_DEFAULT),
                 get_sys_color(get_theme()->appearance.dark ? brTextDisabled : brTextSecondary));
  }
  test_env_shutdown();
  PASS();
}

extern void draw_window_controls(window_t *win);
static irect16_t recorded_titlebar, recorded_caption;
static void record_chrome(irect16_t titlebar, irect16_t caption, const char *title, ctrl_state_t state, bool maximizable) {
  recorded_titlebar = titlebar;
  recorded_caption = caption;
}

static void test_titlebar_bounds(void) {
  TEST("titlebar paint excludes the toolbar band");
  test_env_init();
  window_t win = {0};
  win.frame = R(0, 0, 300, 200);
  win.flags = WINDOW_TOOLBAR;
  theme_set_paint_recorder(&(theme_paint_recorder_t){ .chrome = record_chrome });
  draw_window_controls(&win);
  theme_set_paint_recorder(NULL);
  ASSERT_EQUAL(recorded_titlebar.h, ui_px("Window::titlebar", "height"));
  ASSERT_EQUAL(recorded_titlebar.w, 300);
  ASSERT_EQUAL(recorded_caption.h, ui_px("Window::titlebar", "height"));
  test_env_shutdown();
  PASS();
}

static result_t caption_test_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  return msg == evCreate || msg == evPaint || msg == evDestroy;
}

static void test_caption_layout(void) {
  TEST("caption buttons follow Window::titlebar's flex-direction in painting and hit-testing");
  test_env_init();
  irect16_t row = R(0, 0, 300, 24);
  set_theme(THEME_MODERN);   // row: title, maximize, close
  caption_layout_t at = caption_layout(row, true, true);
  ASSERT_EQUAL(at.close.x, 276);
  ASSERT_EQUAL(at.maximize.x, 252);
  ASSERT_EQUAL(at.title.x, 8);
  ASSERT_EQUAL(at.title.x + at.title.w, 252);
  at = caption_layout(row, false, false);
  ASSERT_EQUAL(at.close.w, 0);
  ASSERT_EQUAL(at.title.x + at.title.w, 300);
  set_theme(THEME_SILVER);   // row-reverse: close, maximize, then a title centred on the window
  at = caption_layout(row, true, true);
  ASSERT_EQUAL(at.close.x, 0);
  ASSERT_EQUAL(at.maximize.x, 24);
  ASSERT_EQUAL(at.title.x, 56);
  ASSERT_EQUAL(at.title.x + at.title.w, 252);

  window_t *win = test_env_create_window("Prefs", 40, 30, 300, 200, caption_test_proc, NULL);
  ASSERT_NOT_NULL(win);
  win->flags |= WINDOW_MAXIMIZEBOX;
  int mid = win->frame.y + caption_extent(win->flags) / 2;
  ASSERT_EQUAL(window_nc_hit_test(win, win->frame.x + 4, mid), HT_CLOSE);
  ASSERT_EQUAL(window_nc_hit_test(win, win->frame.x + caption_extent(win->flags) + 4, mid), HT_MAXBUTTON);
  ASSERT_EQUAL(window_nc_hit_test(win, win->frame.x + win->frame.w - 4, mid), HT_CAPTION);
  set_theme(THEME_MODERN);
  ASSERT_EQUAL(window_nc_hit_test(win, win->frame.x + 4, mid), HT_CAPTION);
  ASSERT_EQUAL(window_nc_hit_test(win, win->frame.x + win->frame.w - 4, mid), HT_CLOSE);
  destroy_window(win);
  test_env_shutdown();
  PASS();
}

static void test_appearance_follows_system(void) {
  TEST("APPEARANCE_SYSTEM switches a theme to its counterpart; pinned appearances and themes without one stay");
  test_env_init();
  set_theme(THEME_PORCELAIN);
  theme_system_appearance_changed(true);
  ASSERT_EQUAL(get_theme()->style, THEME_PORCELAIN_DARK);
  ASSERT_TRUE(get_theme()->appearance.dark);
  theme_system_appearance_changed(false);
  ASSERT_EQUAL(get_theme()->style, THEME_PORCELAIN);
  set_appearance(APPEARANCE_DARK);
  ASSERT_EQUAL(get_theme()->style, THEME_PORCELAIN_DARK);
  theme_system_appearance_changed(false);   // pinned: the OS change is ignored
  ASSERT_EQUAL(get_theme()->style, THEME_PORCELAIN_DARK);
  set_appearance(APPEARANCE_SYSTEM);        // back to the OS, which is light
  ASSERT_EQUAL(get_theme()->style, THEME_PORCELAIN);
  set_theme(THEME_MODERN);
  theme_system_appearance_changed(false);
  ASSERT_EQUAL(get_theme()->style, THEME_LIGHT);
  set_theme(THEME_NAVY);                    // no counterpart
  theme_system_appearance_changed(false);
  ASSERT_EQUAL(get_theme()->style, THEME_NAVY);
  set_appearance((appearance_t)7);          // rejected, preference unchanged
  ASSERT_EQUAL(get_appearance(), APPEARANCE_SYSTEM);
  for (int style = THEME_CLASSIC; style <= THEME_LAST; style++) {
    set_theme((theme_style_t)style);
    theme_t *theme = get_theme();
    if (theme->appearance.counterpart == theme->style) continue;
    set_theme(theme->appearance.counterpart);
    ASSERT_EQUAL(get_theme()->appearance.counterpart, (theme_style_t)style);
    ASSERT_NOT_EQUAL(get_theme()->appearance.dark, theme->appearance.dark);
  }
  set_theme(THEME_MODERN);
  test_env_shutdown();
  PASS();
}

int main(void) {
  TEST_START("theme semantic API");
  test_switch_validation();
  test_navy_theme_palette();
  test_classic_geometry();
  test_floating_toolbar_surface();
  test_semantic_dispatch();
  test_control_parts();
  test_all_parts();
  test_titlebar_bounds();
  test_caption_layout();
  test_appearance_follows_system();
  TEST_END();
}
