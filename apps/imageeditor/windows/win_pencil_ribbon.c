// Pencil Test's ribbon: the standalone application's whole command surface.
// The markup is <ribbon> in imageeditor.orion; this module keeps its buttons, sliders,
// swatches and readouts in step with the document, and turns their notifications into commands.

#include "imageeditor.h"

#if IMAGEEDITOR_RIBBON
typedef struct {
  canvas_doc_t *doc;
  uint64_t      palette_key;
  int           indices[256], count;   // the palette entries the swatch grid shows, in order
  bool          busy;                  // the ribbon is being brought up to date: its controls' echoes are not commands
} pencil_ribbon_state_t;
static pencil_ribbon_state_t s_ribbon;

static const struct { uint16_t command; int layer, size, swatches; } kEditModes[] = {
  {ID_MODE_PENCIL,     IE_LAYER_PENCIL, ID_RIBBON_SIZE,            0},
  {ID_MODE_INK,        IE_LAYER_COLOR,  ID_RIBBON_SIZE_INK,        ID_RIBBON_COLORS},
  {ID_MODE_EFFECTS,    IE_LAYER_FX,     ID_RIBBON_SIZE_EFFECTS,    ID_RIBBON_COLORS_EFFECTS},
  {ID_MODE_BACKGROUND, IE_LAYER_BG,     ID_RIBBON_SIZE_BACKGROUND, ID_RIBBON_COLORS_BACKGROUND},
};

static int ribbon_mode_tab(uint16_t command) {
  for (int i = 0; i < imageeditor_ribbon.tab_count; i++)
    if (imageeditor_ribbon.tabs[i].command == command) return i;
  return -1;
}

bool pencil_ribbon_animation(void) {
  return g_app && g_app->ribbon_win &&
         send_message(g_app->ribbon_win, rbGetActiveTab, 0, NULL) == ribbon_mode_tab(ID_MODE_ANIMATION);
}

bool pencil_ribbon_select_mode(canvas_doc_t *doc, uint16_t command) {
  window_t *rb = g_app ? g_app->ribbon_win : NULL;
  int tab = ribbon_mode_tab(command);
  if (!rb || tab < 0 || !pencil_has_layers(doc)) return false;
  if (command == ID_MODE_ANIMATION) {
    imageeditor_finish_canvas_interaction(doc, g_app->current_tool);
    if (doc->sel.move.active) return false;
  } else {
    for (int i = 0; i < ARRAY_LEN(kEditModes); i++) {
      if (kEditModes[i].command != command) continue;
      if (doc->layer.active != kEditModes[i].layer && !cmd_pencil_layer(doc, kEditModes[i].layer)) return false;
      break;
    }
  }
  send_message(rb, rbSetActiveTab, (uint32_t)tab, NULL);
  ie_doc_invalidate_all(doc);
  pencil_ribbon_sync();
  return true;
}

static void ribbon_state(window_t *rb, int ident, bool checked, bool disabled) {
  send_message(rb, rbSetState, ident, (void *)(uintptr_t)((checked ? TBSTATE_CHECKED : 0) | (disabled ? TBSTATE_DISABLED : 0)));
}

static void ribbon_slider(window_t *rb, int ident, int min, int max, int pos, bool disabled, const char *readout) {
  window_t *slider = (window_t *)send_message(rb, rbGetControl, ident, NULL);
  slider_range_t range = {min, max};
  if (slider) {
    send_message(slider, slSetRange, 0, &range);
    send_message(slider, slSetPos, 0, (void *)(intptr_t)pos);
  }
  ribbon_state(rb, ident, false, disabled);
  send_message(rb, rbSetValue, ident, (void *)readout);
}

// The swatches are the palette's visible colours; the grid is told only when they change, so its page stays put.
static void ribbon_colors(window_t *rb, canvas_doc_t *doc, int mode) {
  uint64_t key = 1469598103934665603ull;
  for (int i = 0; doc && i < 256; i++) key = (key ^ doc->ipal.entries[i]) * 1099511628211ull;
  if (doc) key = (key ^ (uint32_t)doc->ipal.count ^ ((uint64_t)doc->ipal.transparent << 32)) * 1099511628211ull;
  if (doc != s_ribbon.doc || key != s_ribbon.palette_key) {
    uint32_t colors[256];
    s_ribbon.count = 0;
    for (int i = 0; doc && i < MIN(256, doc->ipal.count); i++)
      if (i != doc->ipal.transparent && COLOR_A(doc->ipal.entries[i])) {
        colors[s_ribbon.count] = doc->ipal.entries[i];
        s_ribbon.indices[s_ribbon.count++] = i;
      }
    for (int i = 0; i < ARRAY_LEN(kEditModes); i++) {
      if (!kEditModes[i].swatches) continue;
      window_t *grid = (window_t *)send_message(rb, rbGetControl, kEditModes[i].swatches, NULL);
      if (grid) send_message(grid, swSetColors, s_ribbon.count, colors);
    }
    send_message(rb, rbUpdateLayout, 0, NULL);
    // A new film or palette: the layer takes up the colour it last used.
    if (doc && kEditModes[mode].swatches && !cmd_pencil_color(doc, doc->pencil_color_index[doc->layer.active]))
      for (int i = 0; i < s_ribbon.count; i++) if (cmd_pencil_color(doc, s_ribbon.indices[i])) break;
    s_ribbon.doc = doc; s_ribbon.palette_key = key;
  }
  if (!kEditModes[mode].swatches) return;
  window_t *grid = (window_t *)send_message(rb, rbGetControl, kEditModes[mode].swatches, NULL);
  if (!grid) return;
  int selected = -1;
  for (int i = 0; i < s_ribbon.count; i++) if (s_ribbon.indices[i] == g_app->fg_palette_idx) selected = i;
  if ((int)send_message(grid, swGetSel, 0, NULL) != selected) send_message(grid, swSetSel, (uint32_t)selected, NULL);
}

void pencil_ribbon_sync(void) {
  window_t *rb = g_app ? g_app->ribbon_win : NULL;
  if (!rb || s_ribbon.busy) return;
  s_ribbon.busy = true;
  canvas_doc_t *doc = g_app->active_doc;
  anim_timeline_t *anim = doc ? doc->anim : NULL;
  bool layered = pencil_has_layers(doc), ready = anim && anim->frame_count > 0;
  int layer = layered ? doc->layer.active : IE_LAYER_PENCIL;
  int mode = 0;
  for (int i = 0; i < ARRAY_LEN(kEditModes); i++) if (kEditModes[i].layer == layer) mode = i;
  int tab = ribbon_mode_tab(kEditModes[mode].command);
  if (!pencil_ribbon_animation() && send_message(rb, rbGetActiveTab, 0, NULL) != tab)
    send_message(rb, rbSetActiveTab, (uint32_t)tab, NULL);
  int tool = imageeditor_layer_tool(g_app->current_tool);
  if (tool != g_app->current_tool) handle_menu_command((uint16_t)tool);

  char a[16], b[16], text[40];
  ui_format_number(2 * kBrushSizes[CLAMP(g_app->brush_size, 0, NUM_BRUSH_SIZES - 1)] + 1, 0, a, sizeof(a));
  snprintf(text, sizeof(text), ui_tr("%spx"), a);
  for (int i = 0; i < ARRAY_LEN(kEditModes); i++)
    ribbon_slider(rb, kEditModes[i].size, 0, NUM_BRUSH_SIZES - 1, g_app->brush_size, !doc, text);
  ui_format_number((pencil_opacity() * 100 + 127) / 255, 0, a, sizeof(a));
  snprintf(text, sizeof(text), ui_tr("%s%%"), a);
  ribbon_slider(rb, ID_RIBBON_OPACITY, 1, 255, pencil_opacity(), !doc, text);
  ribbon_colors(rb, doc, mode);

  const int frame_commands[] = {ID_ANIM_NEW_FRAME, ID_ANIM_DUPLICATE_FRAME, ID_ANIM_DELETE_FRAME,
                                ID_ANIM_PREV_FRAME, ID_ANIM_NEXT_FRAME, ID_ANIM_PLAY, ID_ANIM_EXPORT_GIF};
  for (int i = 0; i < ARRAY_LEN(frame_commands); i++) {
    int id = frame_commands[i];
    bool enabled = ready, checked = false;
    if (ready && id == ID_ANIM_PREV_FRAME) enabled = anim->active_frame > 0 || anim->playing;
    if (ready && id == ID_ANIM_NEXT_FRAME) enabled = anim->active_frame < anim->frame_count - 1 || anim->playing;
    if (ready && id == ID_ANIM_DELETE_FRAME) enabled = anim->frame_count > 1;
    if (ready && id == ID_ANIM_PLAY) checked = anim->playing;
    ribbon_state(rb, id, checked, !enabled);
    if (g_app->main_toolbar_win &&
        (id == ID_ANIM_NEW_FRAME || id == ID_ANIM_PREV_FRAME || id == ID_ANIM_NEXT_FRAME || id == ID_ANIM_PLAY)) {
      send_message(g_app->main_toolbar_win, tbEnableItem, id, (void *)(intptr_t)enabled);
      if (id == ID_ANIM_PLAY) send_message(g_app->main_toolbar_win, tbCheckButton, id, (void *)(intptr_t)checked);
    }
  }
  bool mini_visible = g_app->timeline_win && window_has_state(g_app->timeline_win, WINDOW_STATE_VISIBLE);
  ribbon_state(rb, ID_ANIM_TRACE, g_app->anim_trace_enabled, false);
  ribbon_state(rb, ID_ANIM_FLIPBOOK_MINI, mini_visible, false);
  if (g_app->main_toolbar_win) {
    send_message(g_app->main_toolbar_win, tbCheckButton, ID_ANIM_TRACE, (void *)(intptr_t)g_app->anim_trace_enabled);
    send_message(g_app->main_toolbar_win, tbCheckButton, ID_ANIM_FLIPBOOK_MINI, (void *)(intptr_t)mini_visible);
  }
  ui_format_number(ready ? anim->active_frame + 1 : 0, 0, a, sizeof(a));
  ui_format_number(ready ? anim->frame_count : 0, 0, b, sizeof(b));
  snprintf(text, sizeof(text), ui_tr("%s/%s"), a, b);
  send_message(rb, rbSetValue, ID_RIBBON_FRAME, ready ? text : "—");
  ui_format_number(ready ? anim->fps : 0, 0, a, sizeof(a));
  snprintf(text, sizeof(text), ui_tr("%sfps"), a);
  send_message(rb, rbSetValue, ID_RIBBON_SPEED, ready ? text : "—");

  ribbon_state(rb, ID_VIEW_SHOW_BACKGROUND, !doc || doc->background.show, !doc);
  s_ribbon.busy = false;
}

result_t pencil_ribbon_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  if (msg == evTimer) {   // playback ticks here: the ribbon is the window that is always there
    if (g_app && g_app->active_doc) anim_tick(g_app->active_doc);
    return true;
  }
  if (msg == evDestroy && g_app && g_app->ribbon_win == win) {
    g_app->ribbon_win = NULL;
    s_ribbon = (pencil_ribbon_state_t){0};
  }
  if (msg == evCommand && g_app) {
    uint16_t id = LOWORD(wparam), code = HIWORD(wparam);
    if (code == sliderValueChanged && lparam) {
      int value = (int)send_message(lparam, slGetPos, 0, NULL);
      if (s_ribbon.busy) return true;
      for (int i = 0; i < ARRAY_LEN(kEditModes); i++)
        if (id == kEditModes[i].size) g_app->brush_size = CLAMP(value, 0, NUM_BRUSH_SIZES - 1);
      if (id == ID_RIBBON_OPACITY) g_app->pencil_opacity = CLAMP(value, 1, 255);
      pencil_ribbon_sync();
      return true;
    }
    if (code == swnSelChange && lparam) {
      int chosen = (int)send_message(lparam, swGetSel, 0, NULL);
      if (!s_ribbon.busy && chosen >= 0 && chosen < s_ribbon.count) cmd_pencil_color(g_app->active_doc, s_ribbon.indices[chosen]);
      return true;
    }
    if (code == btnClicked || code == kMenuBarNotificationItemClick || code == kAcceleratorNotification) {
      handle_menu_command(id);
      pencil_ribbon_sync();
      return true;
    }
  }
  return win_ribbon(win, msg, wparam, lparam);
}

window_t *create_pencil_ribbon(hinstance_t hinstance) {
  if (!g_app || g_app->chrome_win) return g_app ? g_app->ribbon_win : NULL;
  static ribbon_def_t ribbon;
  static menu_item_t menu[ARRAY_LEN(imageeditor_ribbon_app_menu_ITEMS)];
  static menu_item_t examples[ARRAY_LEN(imageeditor_ribbon_app_menu_EXAMPLES_ITEMS)];
  imageeditor_configure_coloring_menu();
  ribbon = imageeditor_ribbon;
  ribbon.menu_items = menu;
  ribbon.menu_count = imageeditor_filter_coloring_menu(imageeditor_ribbon.menu_items, imageeditor_ribbon.menu_count,
                                                      menu, examples);
  g_app->chrome_win = create_ribbon_chrome("Pencil Test Chrome", pencil_ribbon_proc, &ribbon,
                                           main_toolbar_proc, hinstance);
  g_app->ribbon_win = g_app->menubar_win = app_chrome_ribbon(g_app->chrome_win);
  g_app->main_toolbar_win = app_chrome_toolbar(g_app->chrome_win);
#ifdef AX_PLATFORM_TOUCH
  if (g_app->chrome_win) {
    window_set_style(g_app->ribbon_win, NULL, "touch");
    window_set_style(g_app->main_toolbar_win, NULL, "ribbon touch");
    send_message(g_app->chrome_win, evDockChanged, 0, NULL);
  }
#endif
  imageeditor_sync_main_toolbar();   // publishes the menus and brings the ribbon up to date
  create_timeline_window();          // floating playback mini and bottom progress indicator
  return g_app->ribbon_win;
}
#endif
