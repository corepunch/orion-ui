#define IMAGEEDITOR_BW 1
#define IMAGEEDITOR_BW_RETINA
#define SHAREDIR "../share/imageeditor"
#include "test_framework.h"
#include "test_env.h"
#include "apps/imageeditor/imageeditor.h"
#include "apps/imageeditor/tools/tools.h"
#include <orion/user/toolbar.h>

// Pencil Test as its own application: ribbon plus floating playback mini.

app_state_t *g_app;
int g_bw_retina_scale = 1;

static canvas_doc_t *ribbon_setup(void) {
  test_env_init();
  ui_update_screen_size(1080 * UI_WINDOW_SCALE, 758 * UI_WINDOW_SCALE);
  register_commctl_classes();
  g_app = calloc(1, sizeof(*g_app));
  g_app->current_tool = ID_TOOL_PENCIL;
  g_app->fg_color = IE_INK_COLOR;
  g_app->brush_size = 2;
  g_app->fill.gap = IE_FILL_GAP_SMALL;
  g_app->accel = load_accelerators(imageeditor_default_accels, imageeditor_default_accel_count);
  create_pencil_ribbon(0);
  return create_document(NULL, 32, 32);
}

static void ribbon_teardown(void) {
  while (g_app->docs) close_document(g_app->docs);
  free_accelerators(g_app->accel);
  test_env_shutdown(); free(g_app); g_app = NULL;
}

static int state(int ident) { return (int)send_message(g_app->ribbon_win, rbGetState, ident, NULL); }
static window_t *hosted(int ident) { return (window_t *)send_message(g_app->ribbon_win, rbGetControl, ident, NULL); }

static void click_item(int ident) {
  irect16_t r = {0};
  window_t *rb = g_app->ribbon_win;
  if (!send_message(rb, rbGetItemRect, ident, &r)) return;
  ui_event_t ev = {.message = kEventLeftButtonDown, .x = (window_screen_x(rb) + r.x + r.w / 2) * UI_WINDOW_SCALE,
                   .y = (window_screen_y(rb) + r.y + r.h / 2) * UI_WINDOW_SCALE};
  dispatch_message(&ev);
  ev.message = kEventLeftButtonUp;
  dispatch_message(&ev);
}

static void test_ribbon_and_timeline_chrome(void) {
  TEST("the ribbon and read-only bottom progress leave an edge-to-edge workspace behind the floating mini");
  canvas_doc_t *doc = ribbon_setup();
  ASSERT_NOT_NULL(doc);
  window_t *rb = g_app->ribbon_win;
  ASSERT_NOT_NULL(rb);
  ASSERT(app_chrome_ribbon(g_app->chrome_win) == rb && g_app->menubar_win == rb, "the ribbon stands where the menu bar did");
  ASSERT(!g_app->tool_win && !g_app->color_win && !g_app->tool_options_win, "no rail, colour strip or options strip");
  window_t *timeline = g_app->timeline_win;
  ASSERT_NOT_NULL(timeline);
  ASSERT_FALSE(window_has_state(timeline, WINDOW_STATE_VISIBLE));
  ASSERT_EQUAL(state(ID_ANIM_FLIPBOOK_MINI), 0);
  ASSERT_EQUAL(send_message(g_app->main_toolbar_win, tbGetState, ID_ANIM_FLIPBOOK_MINI, NULL), 0);
  send_message(g_app->main_toolbar_win, evCommand, MAKEDWORD(ID_ANIM_FLIPBOOK_MINI, btnClicked), NULL);
  ASSERT_TRUE(window_has_state(timeline, WINDOW_STATE_VISIBLE));
  ASSERT_EQUAL(state(ID_ANIM_FLIPBOOK_MINI), TBSTATE_CHECKED);
  ASSERT_EQUAL(send_message(g_app->main_toolbar_win, tbGetState, ID_ANIM_FLIPBOOK_MINI, NULL), TBSTATE_CHECKED);
  ASSERT_TRUE(dock_is_floating(timeline));
  ASSERT_TRUE(timeline->frame.w < timeline->frame.h);
  toolbar_state_t *timeline_state = window_toolbar_state(timeline);
  ASSERT_EQUAL(timeline_state->orientation, TOOLBAR_VERTICAL);
  ASSERT_EQUAL(timeline_state->btn_size, 0); // default themed square cells, not app dimensions
  for (int i = 0; i < timeline_state->item_count; i++) ASSERT_EQUAL(timeline_state->items[i].w, 0);
  int normal_band = MAX(ui_px("Toolbar::button", "height"), ui_px("Toolbar::button", "min-height"))
                  + 2 * ui_px("Toolbar", "padding");
  ASSERT_EQUAL(timeline->frame.w, normal_band); // desktop 44px, touch 48px
  ASSERT_TRUE(timeline->dock->flags & DOCK_FLOAT_SNAP);
  ASSERT_EQUAL(timeline->dock->horizontal, DOCK_ALIGN_START);
  ASSERT_EQUAL(timeline->dock->vertical, DOCK_ALIGN_CENTER);
  window_t *progress = g_app->timeline_progress_win;
  ASSERT_NOT_NULL(progress);
  ASSERT_EQUAL(progress->dock->side, DOCK_BOTTOM);
  ASSERT_EQUAL(progress->frame.w, 1080);
  ASSERT_EQUAL(progress->frame.h, 4);
  ASSERT_TRUE(progress->flags & WINDOW_NOFOCUS);
  ASSERT_NOT_NULL(g_app->main_toolbar_win);   // the Quick Access Toolbar
  irect16_t area = imageeditor_document_workspace_rect();
  ASSERT_EQUAL(area.x, 0);
  ASSERT_EQUAL(area.w, 1080);
  ASSERT_EQUAL(area.y, rb->frame.y + rb->frame.h);
  ASSERT_EQUAL(area.y + area.h, progress->frame.y);
  ASSERT_EQUAL(timeline->frame.x, area.x + DOCK_FLOAT_GAP);
  ASSERT_EQUAL(timeline->frame.y + timeline->frame.h / 2, area.y + area.h / 2);
  ASSERT_EQUAL(progress->frame.y + progress->frame.h, 758);
  ASSERT_TRUE(timeline->frame.y + timeline->frame.h <= progress->frame.y);
  click_item(ID_MODE_ANIMATION);
  click_item(ID_ANIM_FLIPBOOK_MINI);
  ASSERT_FALSE(window_has_state(timeline, WINDOW_STATE_VISIBLE));
  ASSERT_EQUAL(state(ID_ANIM_FLIPBOOK_MINI), 0);
  ASSERT_EQUAL(send_message(g_app->main_toolbar_win, tbGetState, ID_ANIM_FLIPBOOK_MINI, NULL), 0);
  ASSERT_TRUE(window_has_state(progress, WINDOW_STATE_VISIBLE));
  irect16_t hidden_area = imageeditor_document_workspace_rect();
  ASSERT_EQUAL(memcmp(&area, &hidden_area, sizeof(area)), 0);
  click_item(ID_ANIM_FLIPBOOK_MINI);
  ASSERT_TRUE(window_has_state(timeline, WINDOW_STATE_VISIBLE));
  ASSERT_EQUAL(state(ID_ANIM_FLIPBOOK_MINI), TBSTATE_CHECKED);
  ASSERT_EQUAL(send_message(g_app->main_toolbar_win, tbGetState, ID_ANIM_FLIPBOOK_MINI, NULL), TBSTATE_CHECKED);
  click_item(ID_MODE_PENCIL);
  // One row by default; three rows and the fold are a click away, and the drawing follows.
  ASSERT_EQUAL(send_message(rb, rbGetLayout, 0, NULL), RIBBON_LAYOUT_SIMPLIFIED);
  int one_row = area.y;
  send_message(rb, rbSetLayout, RIBBON_LAYOUT_CLASSIC, NULL);
  ASSERT(imageeditor_document_workspace_rect().y > one_row, "three rows take more of the window");
  send_message(rb, rbSetMinimized, 1, NULL);
  ASSERT(imageeditor_document_workspace_rect().y < one_row, "folded, only the tab row stays");
  ASSERT_FALSE(window_has_state(hosted(ID_RIBBON_SIZE), WINDOW_STATE_VISIBLE));
  // The windows the rail build opens from its Window menu stay away.
  handle_menu_command(ID_WINDOW_TOOLS);
  handle_menu_command(ID_WINDOW_COLORS);
  ASSERT(!g_app->tool_win && !g_app->color_win, "the ribbon holds the tools and colours");
  ribbon_teardown();
  PASS();
}

static void test_modes_and_tools(void) {
  TEST("named modes select the working layer and show the settings it uses");
  canvas_doc_t *doc = ribbon_setup();
  window_t *grid = hosted(ID_RIBBON_COLORS);
  ASSERT_NOT_NULL(grid);
  ASSERT_EQUAL(doc->layer.active, IE_LAYER_PENCIL);
  ASSERT_TRUE(window_has_state(hosted(ID_RIBBON_OPACITY), WINDOW_STATE_VISIBLE));
  ASSERT_FALSE(window_has_state(grid, WINDOW_STATE_VISIBLE));
  ASSERT_EQUAL(g_app->current_tool, ID_TOOL_PENCIL);

  click_item(ID_MODE_INK);
  ASSERT_EQUAL(doc->layer.active, IE_LAYER_COLOR);
  ASSERT_EQUAL(g_app->current_tool, ID_TOOL_BRUSH);
  ASSERT_FALSE(window_has_state(hosted(ID_RIBBON_OPACITY), WINDOW_STATE_VISIBLE));
  ASSERT_TRUE(window_has_state(grid, WINDOW_STATE_VISIBLE));
  int chosen = (int)send_message(grid, swGetSel, 0, NULL);
  ASSERT(chosen >= 0 && g_app->fg_color == doc->ipal.entries[g_app->fg_palette_idx], "the grid shows the colour in hand");
  int other = chosen == 3 ? 4 : 3;
  send_message(grid, swSetSel, (uint32_t)other, NULL);
  send_message(g_app->ribbon_win, evCommand, MAKEDWORD(ID_RIBBON_COLORS, swnSelChange), grid);
  int picked = g_app->fg_palette_idx;
  ASSERT_EQUAL(doc->pencil_color_index[IE_LAYER_COLOR], picked);
  for (int i = 0; i < doc->ipal.count; i++)
    if (i != picked && cmd_pencil_color(doc, i)) break;
  ASSERT(g_app->fg_palette_idx != picked && (int)send_message(grid, swGetSel, 0, NULL) != other, "the grid follows a colour picked elsewhere");

  int color = g_app->fg_palette_idx;
  click_item(ID_MODE_EFFECTS);
  ASSERT_EQUAL(doc->layer.active, IE_LAYER_FX);
  click_item(ID_MODE_INK);
  ASSERT_EQUAL(g_app->fg_palette_idx, color);
  ASSERT_TRUE(cmd_pencil_layer(doc, IE_LAYER_BG));
  ASSERT_TRUE(window_has_state(hosted(ID_RIBBON_COLORS_BACKGROUND), WINDOW_STATE_VISIBLE));
  click_item(ID_MODE_ANIMATION);
  ASSERT_TRUE(pencil_ribbon_animation());
  ASSERT_EQUAL(doc->layer.active, IE_LAYER_BG);
  send_message(doc->canvas_win, evLeftButtonDown, MAKEDWORD(10, 10), NULL);
  ASSERT_FALSE(doc->drawing);
  click_item(ID_MODE_PENCIL);
  ASSERT_FALSE(pencil_ribbon_animation());
  ASSERT_EQUAL(doc->layer.active, IE_LAYER_PENCIL);
  ASSERT_TRUE(doc->layer.stack[IE_LAYER_COLOR]->visible);
  ribbon_teardown();
  PASS();
}

static void test_touch_palette_rows(void) {
  TEST("iPad ribbon palettes are two rows of larger squares and narrow layouts can reach every colour");
  canvas_doc_t *doc = ribbon_setup();
  ASSERT_NOT_NULL(doc);
  window_t *rb = g_app->ribbon_win;
  ASSERT_TRUE(pencil_ribbon_select_mode(doc, ID_MODE_INK));
  window_t *desktop_grid = hosted(ID_RIBBON_COLORS);
  ASSERT_NOT_NULL(desktop_grid);
  ASSERT_EQUAL(ui_px(ui_selector(desktop_grid, "SwatchGrid::swatch"), "width"), 12);
  ASSERT_EQUAL(ui_px(ui_selector(desktop_grid, "SwatchGrid::swatch"), "height"), 12);
  ASSERT_EQUAL(desktop_grid->frame.h, 26);
  ASSERT_EQUAL(desktop_grid->frame.w, 222);
  window_set_style(rb, NULL, "touch");
  window_set_style(g_app->main_toolbar_win, NULL, "ribbon touch");
  send_message(g_app->chrome_win, evDockChanged, 0, NULL);
  const int widths[] = {768, 1024, 834, 1194, 390};
  const int heights[] = {1024, 768, 1194, 834, 844};
  const int modes[] = {ID_MODE_INK, ID_MODE_EFFECTS, ID_MODE_BACKGROUND};
  const int grids[] = {ID_RIBBON_COLORS, ID_RIBBON_COLORS_EFFECTS, ID_RIBBON_COLORS_BACKGROUND};
  const int sizes[] = {ID_RIBBON_SIZE_INK, ID_RIBBON_SIZE_EFFECTS, ID_RIBBON_SIZE_BACKGROUND};
  int indices[256], count = 0;
  for (int i = 0; i < doc->ipal.count; i++)
    if (i != doc->ipal.transparent && COLOR_A(doc->ipal.entries[i])) indices[count++] = i;
  ASSERT_EQUAL(count, 32);
  for (int d = 0; d < ARRAY_LEN(widths); d++) {
    ui_update_screen_size(widths[d] * UI_WINDOW_SCALE, heights[d] * UI_WINDOW_SCALE);
    send_message(g_app->chrome_win, evDisplayChange, MAKEDWORD(widths[d], heights[d]), NULL);
    if (d < 4) {
      ASSERT_TRUE(pencil_ribbon_select_mode(doc, ID_MODE_PENCIL));
      ASSERT_TRUE(window_has_state(hosted(ID_RIBBON_SIZE), WINDOW_STATE_VISIBLE));
      ASSERT_TRUE(window_has_state(hosted(ID_RIBBON_OPACITY), WINDOW_STATE_VISIBLE));
      ASSERT_EQUAL(hosted(ID_RIBBON_SIZE)->frame.w, PENCILTEST_RIBBON_SLIDER_W);
      ASSERT_EQUAL(hosted(ID_RIBBON_OPACITY)->frame.w, PENCILTEST_RIBBON_SLIDER_W);
    }
    for (int m = 0; m < (d == 4 ? 2 : ARRAY_LEN(modes)); m++) {
      ASSERT_TRUE(pencil_ribbon_select_mode(doc, modes[m]));
      ASSERT_TRUE(window_has_state(hosted(sizes[m]), WINDOW_STATE_VISIBLE));
      ASSERT_EQUAL(hosted(sizes[m])->frame.w, PENCILTEST_RIBBON_SLIDER_W);
      window_t *grid = hosted(grids[m]);
      ASSERT_NOT_NULL(grid);
      ASSERT_TRUE(window_has_state(grid, WINDOW_STATE_VISIBLE));
      int cell = ui_px(ui_selector(grid, "SwatchGrid::swatch"), "width");
      int gap = ui_px(ui_selector(grid, "SwatchGrid"), "gap");
      ASSERT(cell > ui_px("SwatchGrid::swatch", "width"), "touch squares grow rather than add rows");
      ASSERT_EQUAL(cell, ui_px(ui_selector(grid, "SwatchGrid::swatch"), "height"));
      ASSERT_EQUAL(grid->frame.h, 2 * cell + gap);
      ASSERT(grid->frame.x >= 0 && grid->frame.x + grid->frame.w <= rb->frame.w, "palette fits ribbon");
      int columns = 16;
      if (grid->frame.w < 16 * (cell + gap) - gap) {
        ASSERT_TRUE(d == 4 || m == 2); // narrow phones and the longer Background group may page
        columns = (grid->frame.w - ui_px(ui_selector(grid, "SwatchGrid::pager"), "width")) / (cell + gap);
        ASSERT(columns > 0, "at least one touch-sized column and pager fit");
      }
      ASSERT_TRUE(cmd_pencil_color(doc, indices[0]));
      // Click each colour in both rows and use the actual pager to reach further pages.
      for (int i = 0; i < count; i++) {
        int slot = i % (2 * columns);
        if (i && !slot) send_message(grid, evLeftButtonDown, MAKEDWORD(grid->frame.w - 3, grid->frame.h - 3), NULL);
        int x = (slot % columns) * (cell + gap) + cell / 2;
        int y = (slot / columns) * (cell + gap) + cell / 2;
        send_message(grid, evLeftButtonDown, MAKEDWORD(x, y), NULL);
        ASSERT_EQUAL(send_message(grid, swGetSel, 0, NULL), i);
        ASSERT_EQUAL(g_app->fg_palette_idx, indices[i]);
      }
      printf("\n    %dx%d mode %d: %dx%d, %d columns per page, %dpx squares; 32/32 reachable\n",
             widths[d], heights[d], m, grid->frame.w, grid->frame.h, columns, cell);
    }
  }
  ribbon_teardown();
  PASS();
}

static void test_sliders(void) {
  TEST("size and opacity use their own mode controls and Fill Gaps stays available in Tools");
  canvas_doc_t *doc = ribbon_setup();
  window_t *rb = g_app->ribbon_win, *size = hosted(ID_RIBBON_SIZE), *opacity = hosted(ID_RIBBON_OPACITY);
  ASSERT(size && opacity, "Pencil has only size and opacity sliders");
  ASSERT_EQUAL(size->frame.w, PENCILTEST_RIBBON_SLIDER_W);
  ASSERT_EQUAL(opacity->frame.w, PENCILTEST_RIBBON_SLIDER_W);
  ASSERT_EQUAL(send_message(size, slGetPos, 0, NULL), 2);
  send_message(size, slSetPos, 0, (void *)(intptr_t)4);
  send_message(rb, evCommand, MAKEDWORD(ID_RIBBON_SIZE, sliderValueChanged), size);
  ASSERT_EQUAL(g_app->brush_size, 4);
  send_message(opacity, slSetPos, 0, (void *)(intptr_t)200);
  send_message(rb, evCommand, MAKEDWORD(ID_RIBBON_OPACITY, sliderValueChanged), opacity);
  ASSERT_EQUAL(pencil_opacity(), 200);
  ASSERT_TRUE(cmd_pencil_layer(doc, IE_LAYER_COLOR));
  handle_menu_command(ID_TOOL_GAPS_LARGE);
  ASSERT_EQUAL(g_app->fill.gap, IE_FILL_GAP_LARGE);
  ASSERT_EQUAL(send_message(hosted(ID_RIBBON_SIZE_INK), slGetPos, 0, NULL), 4);
  const int modes[] = {ID_MODE_INK, ID_MODE_EFFECTS, ID_MODE_BACKGROUND};
  const int sliders[] = {ID_RIBBON_SIZE_INK, ID_RIBBON_SIZE_EFFECTS, ID_RIBBON_SIZE_BACKGROUND};
  for (int i = 0; i < ARRAY_LEN(modes); i++) {
    ASSERT_TRUE(pencil_ribbon_select_mode(doc, modes[i]));
    ASSERT_TRUE(window_has_state(hosted(sliders[i]), WINDOW_STATE_VISIBLE));
    ASSERT_EQUAL(hosted(sliders[i])->frame.w, size->frame.w);
  }
  ribbon_teardown();
  PASS();
}

static void test_frames(void) {
  TEST("frame commands follow the film, on the ribbon and on the Quick Access Toolbar; playback ticks on the ribbon");
  canvas_doc_t *doc = ribbon_setup();
  ASSERT_NOT_NULL(doc->anim);
  ASSERT(state(ID_ANIM_PREV_FRAME) == TBSTATE_DISABLED && state(ID_ANIM_NEXT_FRAME) == TBSTATE_DISABLED && state(ID_ANIM_DELETE_FRAME) == TBSTATE_DISABLED,
         "one frame: nowhere to step, nothing to delete");
  window_t *quick_bar = g_app->main_toolbar_win;
  ASSERT_EQUAL(send_message(quick_bar, tbGetState, ID_ANIM_NEW_FRAME, NULL), 0);
  send_message(quick_bar, evCommand, MAKEDWORD(ID_ANIM_NEW_FRAME, btnClicked), NULL);
  ASSERT_EQUAL(doc->anim->frame_count, 2);
  ASSERT_EQUAL(doc->anim->active_frame, 1);
  ASSERT_FALSE(pencil_ribbon_animation());
  click_item(ID_MODE_ANIMATION);
  ASSERT(state(ID_ANIM_PREV_FRAME) == 0 && state(ID_ANIM_NEXT_FRAME) == TBSTATE_DISABLED && state(ID_ANIM_DELETE_FRAME) == 0, "the last of two frames");
  // The Quick Access Toolbar's transport is the same commands.
  toolbar_state_t *quick = window_toolbar_state(g_app->main_toolbar_win);
  ASSERT_NOT_NULL(quick);
  for (int i = 0; i < quick->item_count; i++) {
    if (quick->items[i].ident == ID_ANIM_PREV_FRAME) ASSERT_FALSE(quick->items[i].state & TBSTATE_DISABLED);
    if (quick->items[i].ident == ID_ANIM_NEXT_FRAME) ASSERT_TRUE(quick->items[i].state & TBSTATE_DISABLED);
    if (quick->items[i].ident == ID_ANIM_PLAY) {
      ASSERT_TRUE(!strcmp(quick->items[i].icon, "phosphor-play-fill"));
      ASSERT_TRUE(!strcmp(quick->items[i].checked_icon, "phosphor-pause-fill"));
    }
  }
  send_message(g_app->main_toolbar_win, evCommand, MAKEDWORD(ID_ANIM_PREV_FRAME, btnClicked), NULL);
  ASSERT_EQUAL(doc->anim->active_frame, 0);
  ASSERT(state(ID_ANIM_PREV_FRAME) == TBSTATE_DISABLED && state(ID_ANIM_NEXT_FRAME) == 0, "back on the first frame");

  ASSERT(imageeditor_animation_timer_window() == g_app->ribbon_win, "the ribbon is the window playback ticks on");
  handle_menu_command(ID_ANIM_PLAY);
  ASSERT_TRUE(doc->anim->playing);
  ASSERT_NULL(g_app->tool_win);   // playing no longer needs the rail
  ASSERT_EQUAL(state(ID_ANIM_PLAY), TBSTATE_CHECKED);
  send_message(g_app->ribbon_win, evTimer, 0, NULL);
  ASSERT_EQUAL(doc->anim->active_frame, 1);
  handle_menu_command(ID_ANIM_PLAY);
  ASSERT(!doc->anim->playing && state(ID_ANIM_PLAY) == 0, "and stops");

  handle_menu_command(ID_ANIM_TRACE);
  ASSERT_EQUAL(state(ID_ANIM_TRACE), g_app->anim_trace_enabled ? TBSTATE_CHECKED : 0);
  // Quick Access toggles the onion skin, and both buttons show it.
  bool trace = g_app->anim_trace_enabled;
  for (int i = 0; i < 2; i++) {
    send_message(quick_bar, evCommand, MAKEDWORD(ID_ANIM_TRACE, btnClicked), NULL);
    trace = !trace;
    ASSERT_EQUAL(g_app->anim_trace_enabled, trace);
    ASSERT_EQUAL(state(ID_ANIM_TRACE), trace ? TBSTATE_CHECKED : 0);
    ASSERT_EQUAL(send_message(quick_bar, tbGetState, ID_ANIM_TRACE, NULL), trace ? TBSTATE_CHECKED : 0);
  }
  ribbon_teardown();
  PASS();
}

static void drag_flipbook(window_t *mini, int x, int y) {
  irect16_t grip = toolbar_grip_rect(mini);
  ui_event_t ev = {.message = kEventLeftButtonDown,
    .x = (window_screen_x(mini) + grip.x + grip.w / 2) * UI_WINDOW_SCALE,
    .y = (window_screen_y(mini) + grip.y + grip.h / 2) * UI_WINDOW_SCALE};
  dispatch_message(&ev);
  ev.message = kEventLeftButtonDragged; ev.x = x * UI_WINDOW_SCALE; ev.y = y * UI_WINDOW_SCALE;
  dispatch_message(&ev);
  ev.message = kEventLeftButtonUp; dispatch_message(&ev);
}

static void test_timeline_scrub(void) {
  TEST("floating mini uses relative notches and playback controls; progress cannot scrub or paint");
  canvas_doc_t *doc = ribbon_setup();
  ASSERT_NOT_NULL(doc);
  window_t *mini = g_app->timeline_win, *progress = g_app->timeline_progress_win;
  ASSERT_NOT_NULL(mini); ASSERT_NOT_NULL(progress);
  ASSERT_FALSE(window_has_state(mini, WINDOW_STATE_VISIBLE));
  send_message(g_app->main_toolbar_win, evCommand, MAKEDWORD(ID_ANIM_FLIPBOOK_MINI, btnClicked), NULL);
  ASSERT_TRUE(window_has_state(mini, WINDOW_STATE_VISIBLE));
  for (int i = 0; i < 30; ++i) handle_menu_command(ID_ANIM_NEW_FRAME);
  ASSERT_EQUAL(doc->anim->frame_count, 31);
  toolbar_state_t *tb = window_toolbar_state(mini);
  ASSERT_NOT_NULL(tb);
  ASSERT_EQUAL(tb->item_count, 4);
  ASSERT_EQUAL(tb->items[0].ident, ID_ANIM_PLAY);
  ASSERT_TRUE(!strcmp(tb->items[0].icon, "phosphor-play-fill"));
  ASSERT_TRUE(!strcmp(tb->items[0].checked_icon, "phosphor-pause-fill"));
  ASSERT_EQUAL(tb->items[1].type, TOOLBAR_ITEM_SLIDER);
  ASSERT_EQUAL(tb->items[2].ident, ID_ANIM_PREV_FRAME);
  ASSERT_EQUAL(tb->items[3].ident, ID_ANIM_NEXT_FRAME);
  ASSERT_TRUE(!strcmp(tb->items[0].tooltip, ui_tr("Play / Pause")));
  ASSERT_TRUE(!strcmp(tb->items[1].tooltip, ui_tr("Scrub frames")));
  ASSERT_TRUE(!strcmp(tb->items[2].tooltip, ui_tr("Previous Frame")));
  ASSERT_TRUE(!strcmp(tb->items[3].tooltip, ui_tr("Next Frame")));
  int slider_ident = tb->items[1].ident;
  window_t *jog = get_window_item(mini, slider_ident);
  ASSERT_NOT_NULL(jog); ASSERT_TRUE(jog->flags & SLIDER_JOG);
  ASSERT_TRUE(jog->flags & SLIDER_VERTICAL);
  ASSERT_EQUAL(send_message(jog, slGetPos, 0, NULL), 30);
  slider_range_t range;
  ASSERT_TRUE(send_message(jog, slGetRange, 0, &range));
  ASSERT_EQUAL(range.min_val, 0); ASSERT_EQUAL(range.max_val, 30);
  ASSERT_TRUE(cmd_frame_select(doc, 10));
  timeline_win_refresh();
  int x = jog->frame.w / 2, y = jog->frame.h / 2;
  int step = MAX(1, ui_px("Slider::trough", "--jog-step"));
  send_message(jog, evLeftButtonDown, MAKEDWORD(x, y), NULL);
  ASSERT_EQUAL(doc->anim->active_frame, 10); // no jump to the touch position
  send_message(jog, evMouseMove, MAKEDWORD(x, y - 2 * step), NULL);
  ASSERT_EQUAL(doc->anim->active_frame, 12);
  ASSERT_TRUE(get_window_item(mini, slider_ident) == jog && g_ui_runtime.captured == jog);
  send_message(jog, evMouseMove, MAKEDWORD(x, y - step), NULL);
  ASSERT_EQUAL(doc->anim->active_frame, 11);
  send_message(jog, evPointerCancel, 0, NULL);
  ASSERT_NULL(g_ui_runtime.captured);
  send_message(jog, evMouseMove, MAKEDWORD(x, y), NULL);
  ASSERT_EQUAL(doc->anim->active_frame, 11);
  send_message(mini, evCommand, MAKEDWORD(ID_ANIM_PREV_FRAME, btnClicked), NULL);
  ASSERT_EQUAL(doc->anim->active_frame, 10);
  send_message(mini, evCommand, MAKEDWORD(ID_ANIM_NEXT_FRAME, btnClicked), NULL);
  ASSERT_EQUAL(doc->anim->active_frame, 11);
  ASSERT_NULL(g_ui_runtime.modal_window);
  int before = doc->anim->active_frame, undo = doc->undo.count;
  ui_event_t ev = {.message = kEventLeftButtonDown, .x = (window_screen_x(progress) + progress->frame.w / 2) * UI_WINDOW_SCALE,
    .y = (window_screen_y(progress) + 2) * UI_WINDOW_SCALE};
  dispatch_message(&ev); ev.message = kEventLeftButtonDragged;
  ev.y -= 90 * UI_WINDOW_SCALE; dispatch_message(&ev);
  ev.message = kEventLeftButtonUp; dispatch_message(&ev);
  ASSERT_NULL(g_ui_runtime.modal_window);
  ASSERT_TRUE(dock_is_floating(mini)); ASSERT_EQUAL(progress->frame.h, 4);
  ASSERT_EQUAL(doc->anim->active_frame, before);
  ASSERT_EQUAL(doc->undo.count, undo); ASSERT_FALSE(doc->drawing);
  ASSERT_NULL(g_ui_runtime.captured);
  ASSERT_TRUE(doc->anim->frames[0].cel->data == NULL);
  // Drag the native shared gripper. The overlay never reserves workspace.
  window_t *host = g_app->chrome_win;
  irect16_t area = dock_content_rect(host);
  int hx = window_screen_x(host), hy = window_screen_y(host) + titlebar_height(host);
  drag_flipbook(mini, hx + area.w / 2, hy + area.y + 110);
  ASSERT_TRUE(dock_is_floating(mini));
  ASSERT_EQUAL(mini->dock->horizontal, DOCK_ALIGN_NONE);
  ASSERT_EQUAL(window_toolbar_state(mini)->orientation, TOOLBAR_VERTICAL);
  ASSERT_TRUE(mini->frame.x > area.x + 100);
  drag_flipbook(mini, hx + area.x + area.w - 8, hy + area.y + 130);
  ASSERT_TRUE(dock_is_floating(mini));
  ASSERT_EQUAL(mini->dock->horizontal, DOCK_ALIGN_END);
  ASSERT_EQUAL(mini->frame.x + mini->frame.w, area.x + area.w - DOCK_FLOAT_GAP);
  ASSERT_TRUE(jog->flags & SLIDER_VERTICAL);
  drag_flipbook(mini, hx + area.x + area.w / 2, hy + area.y + 8);
  ASSERT_TRUE(dock_is_floating(mini));
  ASSERT_EQUAL(mini->dock->vertical, DOCK_ALIGN_START);
  ASSERT_EQUAL(mini->frame.y, area.y + DOCK_FLOAT_GAP);
  ASSERT_EQUAL(window_toolbar_state(mini)->orientation, TOOLBAR_HORIZONTAL);
  int normal_band = toolbar_effective_bsz(mini) + 2 * toolbar_effective_padding(mini);
  ASSERT_EQUAL(mini->frame.h, normal_band);
  irect16_t snapped = mini->frame;
  send_message(g_app->main_toolbar_win, evCommand, MAKEDWORD(ID_ANIM_FLIPBOOK_MINI, btnClicked), NULL);
  ASSERT_FALSE(window_has_state(mini, WINDOW_STATE_VISIBLE));
  ASSERT_TRUE(window_has_state(progress, WINDOW_STATE_VISIBLE));
  send_message(g_app->main_toolbar_win, evCommand, MAKEDWORD(ID_ANIM_FLIPBOOK_MINI, btnClicked), NULL);
  ASSERT_TRUE(window_has_state(mini, WINDOW_STATE_VISIBLE));
  ASSERT_EQUAL(memcmp(&snapped, &mini->frame, sizeof(snapped)), 0);
  ASSERT_EQUAL(window_toolbar_state(mini)->orientation, TOOLBAR_HORIZONTAL);
  ASSERT_FALSE(jog->flags & SLIDER_VERTICAL);
  ASSERT_TRUE(!strcmp(window_toolbar_state(mini)->items[1].tooltip, ui_tr("Scrub frames")));
  ASSERT_TRUE(get_window_item(mini, slider_ident) == jog);
  ASSERT_EQUAL(send_message(jog, slGetPos, 0, NULL), 11);
  x = jog->frame.w / 2; y = jog->frame.h / 2;
  ASSERT_TRUE(send_message(jog, evLeftButtonDown, MAKEDWORD(x, y), NULL));
  send_message(jog, evMouseMove, MAKEDWORD(x - step, y), NULL);
  ASSERT_EQUAL(doc->anim->active_frame, 12);
  send_message(jog, evMouseMove, MAKEDWORD(x, y), NULL);
  ASSERT_EQUAL(doc->anim->active_frame, 11);
  send_message(jog, evPointerCancel, 0, NULL);
  drag_flipbook(mini, hx + area.x + 150, hy + area.y + 130);
  ASSERT_EQUAL(window_toolbar_state(mini)->orientation, TOOLBAR_HORIZONTAL);
  ASSERT_EQUAL(mini->dock->vertical, DOCK_ALIGN_NONE);
  drag_flipbook(mini, hx + area.x + 8, hy + area.y + 170);
  ASSERT_EQUAL(mini->dock->horizontal, DOCK_ALIGN_START);
  ASSERT_TRUE(jog->flags & SLIDER_VERTICAL);
  ASSERT_EQUAL(mini->frame.x, area.x + DOCK_FLOAT_GAP);
  ASSERT_EQUAL(mini->frame.w, normal_band);
  irect16_t unchanged = dock_content_rect(host);
  ASSERT_EQUAL(memcmp(&area, &unchanged, sizeof(area)), 0);
  click_item(ID_MODE_INK);
  ASSERT_TRUE(window_has_state(mini, WINDOW_STATE_VISIBLE));
  const isize16_t sizes[] = {{390,844}, {1024,768}};
  for (int i = 0; i < ARRAY_LEN(sizes); ++i) {
    int w = sizes[i].w, h = sizes[i].h;
    ui_update_screen_size(w * UI_WINDOW_SCALE, h * UI_WINDOW_SCALE);
    send_message(host, evDisplayChange, MAKEDWORD(w, h), NULL);
    irect16_t content = dock_content_rect(host);
    ASSERT_EQUAL(mini->frame.x, content.x + DOCK_FLOAT_GAP);
    ASSERT_TRUE(mini->frame.y >= content.y && mini->frame.y + mini->frame.h <= content.y + content.h);
    ASSERT_TRUE(mini->frame.x + mini->frame.w <= w);
    ASSERT_EQUAL(progress->frame.w, w); ASSERT_EQUAL(progress->frame.y + 4, h);
    tb = window_toolbar_state(mini);
    for (int n = 0; n < tb->item_count; ++n) {
      ASSERT_TRUE(tb->item_rects[n].x + tb->item_rects[n].w <= mini->frame.w);
      ASSERT_TRUE(tb->item_rects[n].y + tb->item_rects[n].h <= mini->frame.h);
    }
    ASSERT_EQUAL(send_message(jog, slGetPos, 0, NULL), 11);
    ASSERT_EQUAL(imageeditor_document_workspace_rect().y + imageeditor_document_workspace_rect().h, progress->frame.y);
  }
  ribbon_teardown();
  PASS();
}

static void test_mode_tutorial(void) {
  TEST("the tutorial follows mode tabs and finishes when a frame is added");
  canvas_doc_t *doc = ribbon_setup();
  ASSERT_NOT_NULL(doc);
  tutorial_def_t tutorial = imageeditor_first_animation_tutorial;
  tutorial.name = "orion_test.penciltest_modes";
  ASSERT_TRUE(tutorial_start(g_app->ribbon_win, &tutorial));
  const int targets[] = {ID_MODE_PENCIL, ID_MODE_INK, ID_MODE_EFFECTS, ID_MODE_BACKGROUND, ID_MODE_ANIMATION,
                         ID_ANIM_NEW_FRAME};
  for (int i = 0; i < ARRAY_LEN(targets); i++) {
    ASSERT_EQUAL(tutorial_current_step(), i);
    tutorial_anchor_t anchor = {.command = targets[i]};
    ASSERT_TRUE(send_message(g_app->ribbon_win, evGetTutorialAnchor, (uint32_t)i, &anchor));
    ASSERT(anchor.rect.w > 0 && anchor.rect.h > 0, "the current step has a visible command");
    click_item(targets[i]);
  }
  ASSERT_EQUAL(doc->anim->frame_count, 2);
  ASSERT_FALSE(tutorial_is_running(&tutorial));
  tutorial_set_seen(tutorial.name, false);
  ribbon_teardown();
  PASS();
}

static void test_mode_labels_fit(void) {
  TEST("the expanded mode labels fit a compact ribbon with the quick access toolbar");
  ASSERT_TRUE(ui_set_language(UI_PSEUDO_LANGUAGE));
  ASSERT_NOT_NULL(ribbon_setup());
  ui_update_screen_size(880 * UI_WINDOW_SCALE, 680 * UI_WINDOW_SCALE);
  window_t *rb = g_app->ribbon_win;
  const int targets[] = {ID_MODE_PENCIL, ID_MODE_INK, ID_MODE_EFFECTS, ID_MODE_BACKGROUND, ID_MODE_ANIMATION};
  int end = 0;
  for (int i = 0; i < ARRAY_LEN(targets); i++) {
    irect16_t rect;
    ASSERT_TRUE(send_message(rb, rbGetItemRect, targets[i], &rect));
    ASSERT(rect.x >= end && rect.w > 0, "tabs have separate hit areas");
    end = rect.x + rect.w;
  }
  ASSERT(end <= rb->frame.w, "the last tab fits");
  if (toolbar_dock_hint(g_app->main_toolbar_win) == TOOLBAR_DOCK_MENU)
    ASSERT(end <= g_app->main_toolbar_win->frame.x, "quick access does not overlap the tabs");
  ribbon_teardown();
  ASSERT_TRUE(ui_set_language("en"));
  PASS();
}

static bool coloring_example_parts_are_separate(canvas_doc_t *doc, const ipoint16_t *parts,
                                                size_t count, uint32_t swatch) {
  uint32_t paper = canvas_get_pixel(doc, 0, 0);
  for (size_t i = 0; i < count; i++) {
    ipoint16_t p = parts[i];
    if (canvas_get_pixel(doc, p.x, p.y) != paper || !pencil_color_fill(doc, p.x, p.y, swatch, 0) ||
        canvas_get_pixel(doc, p.x, p.y) != swatch || canvas_get_pixel(doc, 0, 0) != paper) return false;
  }
  return true;
}

static void test_optional_example_menu(void) {
  TEST("both app menus show exactly the staged coloring examples");
  ASSERT_NOT_NULL(ribbon_setup());
  const menu_item_t *sources[] = { MENU_FILE_ITEMS, imageeditor_ribbon_app_menu_ITEMS };
  const int counts[] = { ARRAY_LEN(MENU_FILE_ITEMS), ARRAY_LEN(imageeditor_ribbon_app_menu_ITEMS) };
  const int selected[] = {ID_FILE_BOUNCING_BALL, ID_FILE_RABBIT_DOOR, ID_FILE_EXPRESSIVE_MAN,
                          ID_FILE_MAN_AND_RABBIT, ID_FILE_GREMLIN_ALARM, ID_FILE_MOON_MOTH};
  ASSERT_EQUAL(ARRAY_LEN(MENU_FILE_EXAMPLES_ITEMS), ARRAY_LEN(selected));
  ASSERT_EQUAL(ARRAY_LEN(imageeditor_ribbon_app_menu_EXAMPLES_ITEMS), ARRAY_LEN(selected));
  for (int i = 0; i < ARRAY_LEN(selected); i++) {
    ASSERT_EQUAL(MENU_FILE_EXAMPLES_ITEMS[i].id, selected[i]);
    ASSERT_EQUAL(imageeditor_ribbon_app_menu_EXAMPLES_ITEMS[i].id, selected[i]);
  }
  int available = 0;
  for (int i = 0; i < ARRAY_LEN(MENU_FILE_EXAMPLES_ITEMS); i++)
    available += imageeditor_coloring_example_available(MENU_FILE_EXAMPLES_ITEMS[i].id);
  const char *expected = getenv("PENCILTEST_EXPECT_EXAMPLES");
  if (expected) ASSERT_EQUAL(available, atoi(expected));
  const char *pack = getenv("PENCILTEST_EXAMPLE_DIR");
  if (pack && *pack) ASSERT_EQUAL(available, ARRAY_LEN(MENU_FILE_EXAMPLES_ITEMS));
  ASSERT_EQUAL(kMenus[0].item_count, ARRAY_LEN(MENU_FILE_ITEMS) - (available ? 0 : 1));
  for (int m = 0; m < ARRAY_LEN(sources); m++) {
    menu_item_t items[ARRAY_LEN(imageeditor_ribbon_app_menu_ITEMS)];
    menu_item_t examples[ARRAY_LEN(MENU_FILE_EXAMPLES_ITEMS)];
    int count = imageeditor_filter_coloring_menu(sources[m], counts[m], items, examples);
    ASSERT_EQUAL(count, counts[m] - (available ? 0 : 1));
    int submenus = 0;
    for (int i = 0; i < count; i++) {
      if (!items[i].label || strcmp(items[i].label, "Coloring Examples")) continue;
      submenus++;
      ASSERT_EQUAL(items[i].submenu_count, available);
      for (int j = 0; j < available; j++)
        ASSERT_TRUE(imageeditor_coloring_example_available(items[i].submenu_items[j].id));
    }
    ASSERT_EQUAL(submenus, available ? 1 : 0);
  }
  ribbon_teardown();
  PASS();
}

static void test_generated_ptf(void) {
  TEST("a generated PTF opens and fits even without an external coloring pack");
  canvas_doc_t *doc = ribbon_setup();
  ASSERT_NOT_NULL(doc);
  ASSERT_TRUE(cmd_pencil_layer(doc, IE_LAYER_COLOR));
  doc->pixels[4] = 2;
  cmd_frame_add(doc, true);
  ASSERT_EQUAL(doc->anim->frame_count, 2);
  doc->pixels[5] = 3;
  const char *temp = getenv("TMPDIR");
  if (!temp) temp = getenv("TEMP");
  if (!temp) temp = getenv("TMP");
  if (!temp) temp = "/tmp";
  char directory[MAX_FILENAME], path[MAX_FILENAME];
  snprintf(directory, sizeof(directory), "%s/orion-ribbon-XXXXXX", temp);
  ASSERT_NOT_NULL(mkdtemp(directory));
  snprintf(path, sizeof(path), "%s/generated.ptf", directory);
  ASSERT_TRUE(image_io_save(path, doc));
  ASSERT_TRUE(imageeditor_open_file_path(path));
  canvas_doc_t *reopened = g_app->active_doc;
  remove(path);
  rmdir(directory);
  ASSERT(reopened != doc, "opens a new document");
  ASSERT_EQUAL(reopened->anim->frame_count, 2);
  ASSERT_TRUE(doc_anim_load(reopened, 0));
  ASSERT_EQUAL(reopened->pixels[4], 2);
  ASSERT_TRUE(doc_anim_load(reopened, 1));
  ASSERT_EQUAL(reopened->pixels[5], 3);
  irect16_t viewport = get_client_rect(reopened->canvas_win);
  frect_t bounds = window_view_bounds(reopened->canvas_win);
  ASSERT_TRUE(bounds.w <= viewport.w + 0.01f && bounds.h <= viewport.h + 0.01f);
  ASSERT_TRUE(fminf(fabsf(viewport.w - bounds.w), fabsf(viewport.h - bounds.h)) < 0.01f);
  ribbon_teardown();
  PASS();
}

static void test_coloring_examples(void) {
  TEST("retained creature coloring examples keep neighboring parts independently fillable");
  ASSERT_NOT_NULL(ribbon_setup());
  register_builtin_tools();
  const tool_handler_t *fill = get_tool_handler(ID_TOOL_FILL);
  ASSERT_NOT_NULL(fill);
  const struct { int id; ipoint16_t parts[5]; } examples[] = {
    {ID_FILE_GREMLIN_ALARM, {{245, 169}, {213, 315}, {229, 380}, {156, 398}, {371, 243}}},
    {ID_FILE_MOON_MOTH,     {{344, 242}, {302, 307}, {249, 329}, {191, 254}, {186, 225}}},
  };
  int checked = 0;
  for (int i = 0; i < ARRAY_LEN(examples); i++) {
    if (!imageeditor_coloring_example_available(examples[i].id)) continue;
    checked++;
    canvas_doc_t *before = g_app->active_doc;
    send_message(g_app->ribbon_win, evCommand, MAKEDWORD(examples[i].id, kMenuBarNotificationItemClick), NULL);
    canvas_doc_t *doc = g_app->active_doc;
    ASSERT(doc && doc != before, "opens a new document");
    ASSERT_EQUAL(doc->filename[0], 0);
    ASSERT_EQUAL(doc->layer.active, IE_LAYER_COLOR);
    ASSERT_EQUAL(doc->anim->frame_count, 24);
    ASSERT_TRUE(doc->anim->loop);
    ASSERT_TRUE(cmd_pencil_color(doc, 4));
    for (int frame = 0; frame < doc->anim->frame_count; frame++) {
      ASSERT_TRUE(doc_anim_load(doc, frame));
      ASSERT(doc->pixels[0] == doc->ipal.transparent, "paper exposes the onion skin beneath the Color cel");
      ASSERT(coloring_example_parts_are_separate(doc, examples[i].parts, ARRAY_LEN(examples[i].parts),
                                                 g_app->fg_color), "adjacent parts stay editable separately");
    }
    ASSERT_TRUE(doc_anim_load(doc, 0));
    handle_menu_command(ID_TOOL_FILL);
    ASSERT_EQUAL(g_app->current_tool, ID_TOOL_FILL);
    ipoint16_t seed = examples[i].parts[0];
    uint32_t paper = canvas_get_pixel(doc, 0, 0);
    ASSERT_EQUAL(canvas_get_pixel(doc, seed.x, seed.y), paper);
    ASSERT(g_app->fg_color != paper, "the fill swatch differs from paper");
    g_app->fill.gap = 0;
    fill->begin(doc, NULL, seed);
    ASSERT_EQUAL(canvas_get_pixel(doc, seed.x, seed.y), g_app->fg_color);
    ASSERT_EQUAL(canvas_get_pixel(doc, 0, 0), paper);
    close_document(doc);
  }
  ribbon_teardown();
  if (!checked) SKIP("external coloring example pack not staged");
  PASS();
}

static void test_new_ink_examples(void) {
  TEST("the three selected ink projects open unsaved, fit, color independently and play at 12 FPS");
  ASSERT_NOT_NULL(ribbon_setup());
  const struct { int id, frames, width, height, review_frame; ipoint16_t parts[2]; } examples[] = {
    {ID_FILE_RABBIT_DOOR,    121, 1152, 768,  75, {{480, 278}, {655, 275}}},
    {ID_FILE_EXPRESSIVE_MAN,  52, 1168, 784,   0, {{489, 105}, {534, 100}}},
    {ID_FILE_MAN_AND_RABBIT, 121, 1152, 768,  70, {{893, 460}, {337, 249}}},
  };
  int checked = 0;
  for (int i = 0; i < ARRAY_LEN(examples); i++) {
    if (!imageeditor_coloring_example_available(examples[i].id)) continue;
    checked++;
    canvas_doc_t *before = g_app->active_doc;
    send_message(g_app->ribbon_win, evCommand, MAKEDWORD(examples[i].id, kMenuBarNotificationItemClick), NULL);
    canvas_doc_t *doc = g_app->active_doc;
    ASSERT(doc && doc != before, "opens a new document");
    ASSERT_EQUAL(doc->filename[0], 0);
    ASSERT_EQUAL(doc->layer.active, IE_LAYER_COLOR);
    ASSERT_EQUAL(doc->anim->frame_count, examples[i].frames);
    ASSERT_EQUAL(doc->anim->fps, 12);
    ASSERT_EQUAL(doc->canvas_w, examples[i].width);
    ASSERT_EQUAL(doc->canvas_h, examples[i].height);
    irect16_t viewport = get_client_rect(doc->canvas_win);
    frect_t bounds = window_view_bounds(doc->canvas_win);
    ASSERT_TRUE(bounds.w <= viewport.w + 0.01f && bounds.h <= viewport.h + 0.01f);
    ASSERT_TRUE(fminf(fabsf(viewport.w - bounds.w), fabsf(viewport.h - bounds.h)) < 0.01f);
    for (int frame = 0; frame < doc->anim->frame_count; frame++)
      ASSERT_TRUE(doc_anim_load(doc, frame));
    ASSERT_TRUE(doc_anim_load(doc, examples[i].review_frame));
    ASSERT_TRUE(cmd_pencil_color(doc, 4));
    ASSERT(coloring_example_parts_are_separate(doc, examples[i].parts, ARRAY_LEN(examples[i].parts),
                                               g_app->fg_color), "distinct white regions stay editable separately");
    close_document(doc);
  }
  ribbon_teardown();
  if (!checked) SKIP("selected external ink projects not staged");
  PASS();
}

static void test_bouncing_ball_example(void) {
  TEST("the bouncing ball opens as an editable loop with independently fillable panels");
  canvas_doc_t *before = ribbon_setup();
  ASSERT_NOT_NULL(before);
  if (!imageeditor_coloring_example_available(ID_FILE_BOUNCING_BALL)) {
    ribbon_teardown();
    SKIP("external bouncing-ball example not staged");
  }
  send_message(g_app->ribbon_win, evCommand, MAKEDWORD(ID_FILE_BOUNCING_BALL, kMenuBarNotificationItemClick), NULL);
  canvas_doc_t *doc = g_app->active_doc;
  ASSERT(doc && doc != before, "opens a new document");
  ASSERT_EQUAL(doc->filename[0], 0);
  ASSERT_EQUAL(doc->layer.active, IE_LAYER_COLOR);
  ASSERT_EQUAL(doc->anim->frame_count, 24);
  ASSERT_EQUAL(doc->anim->fps, 12);
  ASSERT_TRUE(doc->anim->loop);
  // File opening must fit after the ribbon and bottom progress reserve space.
  irect16_t viewport = get_client_rect(doc->canvas_win);
  frect_t bounds = window_view_bounds(doc->canvas_win);
  ASSERT_TRUE(!doc->win->vscroll.visible && !doc->win->hscroll.visible);
  ASSERT_TRUE(bounds.w <= viewport.w + 0.01f && bounds.h <= viewport.h + 0.01f);
  ASSERT_TRUE(fminf(fabsf(viewport.w - bounds.w), fabsf(viewport.h - bounds.h)) < 0.01f);
  ASSERT_EQUAL(window_screen_y(doc->canvas_win) + viewport.h, window_screen_y(g_app->timeline_progress_win));
  ASSERT_TRUE(cmd_pencil_color(doc, 4));
  const struct { int frame; ipoint16_t panels[3]; } poses[] = {
    { 0, {{272,  75}, {302, 131}, {221, 131}}},
    {10, {{278, 188}, {304, 265}, {233, 265}}},
    {11, {{275, 305}, {314, 347}, {205, 347}}},
    {13, {{269, 188}, {295, 265}, {224, 265}}},
  };
  for (int i = 0; i < ARRAY_LEN(poses); i++) {
    ASSERT_TRUE(doc_anim_load(doc, poses[i].frame));
    ASSERT_EQUAL(doc->pixels[0], doc->ipal.transparent);
    ASSERT(coloring_example_parts_are_separate(doc, poses[i].panels, ARRAY_LEN(poses[i].panels),
                                               g_app->fg_color), "ball panels stay editable separately");
  }
  ribbon_teardown();
  PASS();
}

static void test_localized_playback_tooltips(void) {
  TEST("all nine app languages populate real Quick Access and Flipbook Mini tooltips");
  const char *languages[] = {"de", "es", "fr", "it", "ja", "ko", "pt-BR", "ru", "zh-Hans"};
  const char *mini_keys[] = {"Play / Pause", "Scrub frames", "Previous Frame", "Next Frame"};
  const struct { int ident; const char *key; } quick_keys[] = {
    {ID_FILE_SAVE, "Save"}, {ID_EDIT_UNDO, "Undo"}, {ID_EDIT_REDO, "Redo"},
    {ID_ANIM_PREV_FRAME, "Previous Frame"}, {ID_ANIM_PLAY, "Play / Pause"},
    {ID_ANIM_NEXT_FRAME, "Next Frame"}, {ID_ANIM_NEW_FRAME, "New Frame"},
    {ID_ANIM_TRACE, "Onion skin"}, {ID_ANIM_FLIPBOOK_MINI, "Flipbook Mini"}
  };
  for (int l = 0; l < ARRAY_LEN(languages); l++) {
    ASSERT_TRUE(ui_set_language(languages[l]));
    ASSERT_TRUE(ui_add_string_catalog_dir("share/locale"));
    ASSERT_TRUE(ui_add_string_catalog_dir("apps/imageeditor/penciltest/share/locale"));
    ASSERT_NOT_NULL(ribbon_setup());
    window_t *quick = g_app->main_toolbar_win;
    for (int i = 0; i < ARRAY_LEN(quick_keys); i++) {
      toolbar_button_info_t info = {.ident = quick_keys[i].ident, .mask = TBIF_TOOLTIP};
      ASSERT_TRUE(send_message(quick, tbGetButtonInfo, 0, &info));
      const char *translated = ui_tr(quick_keys[i].key);
      ASSERT_TRUE(translated != quick_keys[i].key);
      ASSERT_NOT_NULL(info.tooltip);
      ASSERT_STR_EQUAL(info.tooltip, translated);
    }
    send_message(quick, evCommand, MAKEDWORD(ID_ANIM_FLIPBOOK_MINI, btnClicked), NULL);
    toolbar_state_t *mini = window_toolbar_state(g_app->timeline_win);
    ASSERT_EQUAL(mini->item_count, ARRAY_LEN(mini_keys));
    for (int i = 0; i < ARRAY_LEN(mini_keys); i++) {
      const char *translated = ui_tr(mini_keys[i]);
      ASSERT_TRUE(translated != mini_keys[i]);
      ASSERT_STR_EQUAL(mini->items[i].tooltip, translated);
    }
    ribbon_teardown();
  }
  ASSERT_TRUE(ui_set_language("en"));
  PASS();
}

int main(void) {
  TEST_START("Pencil Test ribbon");
  test_localized_playback_tooltips();
  test_ribbon_and_timeline_chrome();
  test_modes_and_tools();
  test_touch_palette_rows();
  test_mode_tutorial();
  test_mode_labels_fit();
  test_sliders();
  test_frames();
  test_timeline_scrub();
  test_optional_example_menu();
  test_generated_ptf();
  test_coloring_examples();
  test_new_ink_examples();
  test_bouncing_ball_example();
  TEST_END();
}
