#include <editor/editor.h>
#include <editor/items.h>
#include <apps/doom-ed/hud.h>

enum { BAR_HEIGHT = 40, EDGE = 10, SLOT_WIDTH = 56 };

static window_t *bar, *hotbar, *overview;

// What the controls show now. They repaint only when it changes.
typedef struct {
  const game_t *game;
  int view, held;
  bool undo, redo;
  item_t slots[HOTBAR_SIZE];
  char world[300];
} hud_state_t;
static hud_state_t shown;

irect16_t map_frame(void) {
  return R(0, BAR_HEIGHT, ui_get_system_metrics(kSystemMetricScreenWidth),
           ui_get_system_metrics(kSystemMetricScreenHeight) - BAR_HEIGHT);
}

static void place_hud(void) {
  irect16_t map = map_frame();
  move_window(bar, 0, 0);
  resize_window(bar, map.w, BAR_HEIGHT);
  move_window(hotbar, (map.w - hotbar->frame.w) / 2, map.y + map.h - hotbar->frame.h - EDGE);
  move_window(overview, map.w - overview->frame.w - EDGE, map.y + EDGE);
}

static int current_view(const game_t *game) {
  return game->playing ? 2 : game->state.window->proc == win_editor;
}

static void choose_view(game_t *game, int view) {
  if (view == current_view(game)) return;
  if (view == 2) { start_play(game); return; }
  if (game->playing) stop_play(game);
  if (view) show_plan(game);
  else show_build(game);
}

void attach_hud(game_t *game) {
  window_t *const windows[] = {bar, hotbar, overview};
  for (size_t i = 0; i < ARRAY_LEN(windows); i++)
    if (is_window(windows[i])) window_set_owner(windows[i], game ? game->state.window : NULL);
}

void sync_hud(game_t *game) {
  if (!is_window(bar) || !game || game != g_game) return;
  hud_state_t now;
  memset(&now, 0, sizeof(now));
  now.game = game;
  now.view = current_view(game);
  now.held = g_hotbar.held;
  now.undo = !game->playing && can_undo(game);
  now.redo = !game->playing && can_redo(game);
  memcpy(now.slots, g_hotbar.slots, sizeof(now.slots));
  const char *name = game->state.window->title;
  snprintf(now.world, sizeof(now.world), world_changed(game) ? ui_tr("%s, not saved") :
           game->world_path ? ui_tr("%s, saved") : "%s", name);
  if (!memcmp(&now, &shown, sizeof(now))) return;
  bool moved = now.view != shown.view || now.game != shown.game;
  shown = now;

  set_window_item_text(bar, ID_BAR_WORLD, "%s", now.world);
  send_message(get_window_item(bar, ID_BAR_VIEW), sgSetSelection, now.view, NULL);
  enable_window(get_window_item(bar, ID_BAR_UNDO), now.undo);
  enable_window(get_window_item(bar, ID_BAR_REDO), now.redo);
  char label[64];
  set_window_item_text(hotbar, ID_HOTBAR_ITEM, "%s", now.held < 0 ? ui_tr("Nothing in hand. Click something to change it.") :
                       item_label(held_item(), label, sizeof(label)));
  if (moved) {
    window_t *focus = g_ui_runtime.focused;
    show_window(hotbar, now.view != 2);
    show_window(overview, now.view == 0);
    if (is_window(focus)) set_focus(focus);
  }
  invalidate_window(bar);
  invalidate_window(hotbar);
  invalidate_window(overview);
}

// Nine numbered slots.
result_t win_hotbar(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  (void)lparam;
  irect16_t client = get_client_rect(win);
  switch (msg) {
    case evPaint:
      for (int i = 0; i < HOTBAR_SIZE; i++) {
        irect16_t slot = R(i * SLOT_WIDTH, 0, SLOT_WIDTH - 4, client.h);
        bool held = i == g_hotbar.held;
        ctrl_state_t state = held ? CTRL_SELECTED : CTRL_NORMAL;
        fill_rect(get_sys_color(brWindowDarkBg), slot);
        if (held) theme_draw_in(win, THEME_PART_ICON_CELL, slot, state);
        uint32_t ink = held ? theme_foreground_in(win, THEME_PART_ICON_CELL, state) : get_sys_color(brTextNormal);
        draw_item(&g_hotbar.slots[i], R(slot.x + 10, 4, slot.w - 14, slot.h - 8), ink);
        char number[2] = {'1' + i, 0};
        draw_text("Caption", number, slot.x + 3, 2, ink);
      }
      return true;
    case evLeftButtonUp: {
      int slot = (int16_t)LOWORD(wparam) / SLOT_WIDTH;
      if (!g_game || slot < 0 || slot >= HOTBAR_SIZE) return false;
      hold_slot(g_game, slot);
      set_focus(g_game->state.window);
      return true;
    }
  }
  return false;
}

// The rooms around the player, drawn like the Plan view.
result_t win_overview(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  (void)wparam; (void)lparam;
  if (msg == evLeftButtonUp && g_game) {
    show_plan(g_game);
    return true;
  }
  if (msg != evPaint || !g_game) return false;
  R_GpuSceneState scene;
  R_GpuBeginScene(&scene);
  draw_overview(win, g_game);
  R_GpuEndScene(&scene);
  return true;
}

void update_overview(const game_t *game) {
  static float x, y, angle;
  if (game != g_game || !is_window(overview)) return;
  const player_t *p = &game->player;
  if (x == p->x && y == p->y && angle == p->angle) return;
  x = p->x;
  y = p->y;
  angle = p->angle;
  invalidate_window(overview);
}

static result_t win_hud(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  game_t *game = g_game;
  if (msg == evDisplayChange) {
    if (win == bar) place_hud();
    return true;
  }
  // The world keeps the keyboard while the mouse uses the controls.
  if (msg == evKeyDown && game) return send_message(game->state.window, msg, wparam, lparam);
  if (msg != evCommand || !game) return false;
  switch (wparam) {
    case MAKEDWORD(ID_BAR_MENU, btnClicked): show_menu(game); break;
    case MAKEDWORD(ID_BAR_UNDO, btnClicked): editor_command(game, CommandUndo); break;
    case MAKEDWORD(ID_BAR_REDO, btnClicked): editor_command(game, CommandRedo); break;
    case MAKEDWORD(ID_BAR_VIEW, sgnSelChange): choose_view(game, send_message(lparam, sgGetSelection, 0, NULL)); break;
    case MAKEDWORD(ID_HOTBAR_ALL, btnClicked): show_all_items(game); break;
    default: return false;
  }
  // A refused Play leaves the old view selected.
  shown.game = NULL;
  sync_hud(g_game);
  if (g_game) set_focus(g_game->state.window);
  return true;
}

void create_hud(hinstance_t instance) {
  bar = create_window_from_form(&hud_bar_form, 0, 0, NULL, win_hud, instance, NULL);
  hotbar = create_window_from_form(&hud_hotbar_form, 0, 0, NULL, win_hud, instance, NULL);
  overview = create_window_from_form(&hud_overview_form, 0, 0, NULL, win_hud, instance, NULL);
  place_hud();
  show_window(bar, true);
}
