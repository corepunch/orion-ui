#include <editor/editor.h>
#include <editor/items.h>
#include <editor/resident.h>
#include <editor/workspace.h>
#include <apps/doom-ed/workspace.h>
#include <orion/commdlg/commdlg.h>
#include <orion/user/dock.h>

enum { HOTBAR_HEIGHT = 88, SLOT_WIDTH = 56, MENU_ITEMS = 32, FIRST_WORLD = 60000, WORKSPACE_SYNC = evUser + 700 };
enum { ViewBuild, ViewPlan, ViewPlay };

static window_t *app_frame, *hotbar;
static accel_table_t *all_keys, *command_keys;
static menu_item_t menu_items[ARRAY_LEN(kMenus)][MENU_ITEMS];
static bool want_palette = true, want_inspector = true, want_overview = true;

// What the controls show now. They repaint only when it changes.
typedef struct {
  const game_t *game;
  int view, held, worlds;
  bool undo, redo, changed, palette, inspector, overview;
  uint32_t selection;
  item_t slots[HOTBAR_SIZE];
  char title[300], names[256];
} workspace_state_t;
static workspace_state_t shown;

window_t *workspace_frame(void) { return is_window(app_frame) ? app_frame : NULL; }
window_t *workspace_menubar(void) { return app_chrome_menubar(workspace_frame()); }

accel_table_t *workspace_accelerators(void) {
  bool building = g_game && !g_game->playing && g_ui_runtime.focused == g_game->state.window;
  return building ? all_keys : command_keys;
}

static int current_view(const game_t *game) {
  return game->playing ? ViewPlay : game->state.window->proc == win_editor ? ViewPlan : ViewBuild;
}

static void choose_view(game_t *game, int view) {
  if (view == current_view(game)) return;
  if (view == ViewPlay) { editor_command(game, CommandPlay); return; }
  if (game->playing) stop_play(game);
  if (view == ViewPlan) show_plan(game);
  else show_build(game);
}

static window_t *next_world(window_t *win) {
  for (win = win ? win->next : g_ui_runtime.windows; win; win = win->next)
    if (is_world_window(win)) return win;
  return NULL;
}

static menu_item_t *menu_item(uint16_t id) {
  for (int i = 0; i < kNumMenus; i++)
    for (int j = 0; j < kMenus[i].item_count; j++)
      if (menu_items[i][j].id == id) return &menu_items[i][j];
  return NULL;
}

static void sync_menus(const workspace_state_t *now) {
  bool world = now->game != NULL, edit = world && now->view != ViewPlay, plan = world && now->view == ViewPlan;
  const struct { uint16_t id; bool enabled; } states[] = {
    {ID_FILE_SAVE, world}, {ID_FILE_SAVE_AS, world}, {ID_FILE_CLOSE, world}, {ID_EDIT_UNDO, now->undo}, {ID_EDIT_REDO, now->redo},
    {ID_EDIT_DELETE, edit}, {ID_ITEM_ALL, edit}, {ID_WORLD_PLAY, world}, {ID_WORLD_START, plan},
#ifdef DOOM_ED_LUA
    {ID_WORLD_INVENTORY, world},
#endif
    {ID_VIEW_SWITCH, world}, {ID_VIEW_GRID, plan}, {ID_WINDOW_RESTORE, world},
  };
  for (size_t i = 0; i < ARRAY_LEN(states); i++) menu_item(states[i].id)->disabled = !states[i].enabled;
  for (int i = 0; i < HOTBAR_SIZE; i++) menu_item(ID_ITEM_SLOT_1 + i)->disabled = !edit;
  menu_item(ID_VIEW_ITEMS)->label = want_palette ? "[x] Item List in Plan" : "[ ] Item List in Plan";
  menu_item(ID_VIEW_INSPECTOR)->label = want_inspector ? "[x] Inspector in Plan" : "[ ] Inspector in Plan";
  menu_item(ID_VIEW_OVERVIEW)->label = want_overview ? "[x] Floor Plan in Build" : "[ ] Floor Plan in Build";

  int count = ARRAY_LEN(MENU_WINDOW_ITEMS), last = kNumMenus - 1, index = 0;
  for (window_t *w = next_world(NULL); w && count < MENU_ITEMS; w = next_world(w))
    menu_items[last][count++] = (menu_item_t){.label = w->title, .id = FIRST_WORLD + index++};
  kMenus[last].item_count = count;
  send_message(workspace_menubar(), kMenuBarMessageSetMenus, kNumMenus, kMenus);
}

static void sync_toolbar(const workspace_state_t *now) {
  window_t *bar = app_chrome_toolbar(app_frame);
  bool plan = now->game && now->view == ViewPlan;
  const struct { uint16_t id; uintptr_t state; } states[] = {
    {ID_FILE_SAVE, now->game ? 0 : TBSTATE_DISABLED},
    {ID_EDIT_UNDO, now->undo ? 0 : TBSTATE_DISABLED}, {ID_EDIT_REDO, now->redo ? 0 : TBSTATE_DISABLED},
    {ID_VIEW_ITEMS, (plan ? 0 : TBSTATE_DISABLED) | (want_palette ? TBSTATE_CHECKED : 0)},
    {ID_VIEW_INSPECTOR, (plan ? 0 : TBSTATE_DISABLED) | (want_inspector ? TBSTATE_CHECKED : 0)},
  };
  for (size_t i = 0; i < ARRAY_LEN(states); i++) send_message(bar, tbSetState, states[i].id, (void *)states[i].state);
  send_message(bar, tbEnableItem, ID_APPLICATION_MODE, (void *)(intptr_t)(now->game != NULL));
  send_message(get_window_item(bar, ID_APPLICATION_MODE), sgSetSelection, now->view, NULL);
  set_window_title(bar, now->title);
}

static void read_state(workspace_state_t *now) {
  game_t *game = g_game;
  memset(now, 0, sizeof(*now));
  now->held = g_hotbar.held;
  memcpy(now->slots, g_hotbar.slots, sizeof(now->slots));
  for (window_t *w = next_world(NULL); w; w = next_world(w)) {
    size_t used = strlen(now->names);
    snprintf(now->names + used, sizeof(now->names) - used, "%s\n", w->title);
    now->worlds++;
  }
  if (!game) {
    snprintf(now->title, sizeof(now->title), "%s", ui_tr("No world is open"));
    return;
  }
  now->game = game;
  now->view = current_view(game);
  now->undo = !game->playing && can_undo(game);
  now->redo = !game->playing && can_redo(game);
  now->changed = world_changed(game);
  now->palette = want_palette && now->view == ViewPlan;
  now->inspector = want_inspector && now->view == ViewPlan;
  now->overview = want_overview && now->view == ViewBuild;
  now->selection = now->inspector ? selection_state(game) : 0;
  snprintf(now->title, sizeof(now->title), now->changed ? ui_tr("%s, not saved") :
           game->world_path ? ui_tr("%s, saved") : "%s", game->state.window->title);
}

static void set_visible(window_t *win, bool visible) {
  if (window_has_state(win, WINDOW_STATE_VISIBLE) != visible) show_window(win, visible);
}

void sync_workspace(void) {
  workspace_state_t now;
  if (!is_window(app_frame)) return;
  read_state(&now);
  if (!memcmp(&now, &shown, sizeof(now))) return;
  shown = now;
  sync_menus(&now);
  sync_toolbar(&now);
  char label[64];
  set_window_item_text(hotbar, ID_HOTBAR_HELD, "%s",
                       now.held >= 0 ? item_label(held_item(), label, sizeof(label)) :
                       ui_tr(now.view == ViewPlan ? "Nothing in hand. Click something to select it." :
                                                    "Nothing in hand. Click something to change it."));
  set_visible(hotbar, now.game && now.view != ViewPlay);
  sync_palette(now.palette);
  sync_inspector(now.game, now.inspector);
  for (window_t *w = next_world(NULL); w; w = next_world(w)) {
    const game_t *game = w->userdata;
    if (is_window(game->overview)) set_visible(game->overview, want_overview && current_view(game) == ViewBuild);
  }
  // A pane that closed took the keyboard with it.
  if (now.game && !g_ui_runtime.focused) set_focus(now.game->state.window);
  invalidate_window(app_frame);
}

void post_workspace_sync(void) {
  workspace_state_t now;
  if (!is_window(app_frame)) return;
  read_state(&now);
  if (memcmp(&now, &shown, sizeof(now))) post_message(workspace_menubar(), WORKSPACE_SYNC, 0, NULL);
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
      sync_workspace();
      return true;
    }
  }
  return false;
}

static result_t win_hotbar_pane(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  (void)win; (void)lparam;
  if (msg != evCommand || wparam != MAKEDWORD(ID_HOTBAR_ALL, btnClicked) || !g_game) return false;
  show_all_items(g_game);
  return true;
}

// The rooms around the player, drawn like the Plan view.
result_t win_overview(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  (void)wparam; (void)lparam;
  game_t *game = get_root_window(win)->userdata;
  if (!game || !is_world_window(get_root_window(win))) return false;
  if (msg == evLeftButtonUp) {
    show_plan(game);
    return true;
  }
  if (msg != evPaint) return false;
  R_GpuSceneState scene;
  R_GpuBeginScene(&scene);
  // The scene fills this control, not the world window around it.
  window_t *root = get_root_window(win);
  set_viewport(R(window_screen_x(win) - window_screen_x(root), window_screen_y(win) - window_screen_y(root),
                 win->frame.w, win->frame.h));
  draw_overview(win, game);
  R_GpuEndScene(&scene);
  return true;
}

static result_t win_overview_pane(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  (void)wparam; (void)lparam;
  // The view behind it repaints every frame.
  if (msg == evPaint) fill_rect(get_sys_color(brControlBg), get_client_rect(win));
  return false;
}

void create_overview(window_t *world) {
  game_t *game = world->userdata;
  game->overview = create_window_from_form(&workspace_overview_form, 0, 0, world, win_overview_pane, world->hinstance, NULL);
  if (!game->overview) return;
  dock_window(game->overview, DOCK_FLOAT, 0, 0, game->overview->frame.w, 0);
  dock_float_aligned(game->overview, DOCK_ALIGN_END, DOCK_ALIGN_START);
  show_window(game->overview, false);
}

// Asks about unsaved changes. Returns false when the world stays open.
bool close_world(game_t *game) {
  window_t *win = game->state.window;
  show_map(game);
  if (game->playing) stop_play(game);
  free_mouse(game);
  if (world_changed(game)) {
    char text[400];
    snprintf(text, sizeof(text), ui_tr("Save the changes to %s?"), win->title);
    uint32_t answer = message_box(win, text, ui_tr("Close world"), MB_YESNOCANCEL);
    if (answer != IDNO && (answer != IDYES || !save_world_dialog(game, false))) return false;
  }
  destroy_window(win);
  sync_workspace();
  return true;
}

static bool quit(void) {
  for (window_t *w; (w = next_world(NULL));)
    if (!close_world(w->userdata)) return false;
  ui_request_quit();
  return true;
}

static void run_file_command(uint16_t id) {
  window_t *owner = g_game ? g_game->state.window : app_frame;
  game_t *game = g_game;
  bool captured = game && free_mouse(game);
  switch (id) {
    case ID_FILE_NEW: new_map(); break;
    case ID_FILE_OPEN: open_world_dialog(owner); break;
    case ID_FILE_OPEN_MAP: open_map_dialog(owner); break;
    case ID_FILE_SAVE: if (game) save_world_dialog(game, false); break;
    case ID_FILE_SAVE_AS: if (game) save_world_dialog(game, true); break;
#ifdef DOOM_ED_LUA
    case ID_WORLD_INVENTORY:
      if (game && game->playing) stop_play(game);
      if (game) edit_inventory_script(game);
      break;
#endif
  }
  if (game && g_game == game) grab_mouse(game, captured);
}

static void run_command(uint16_t id) {
  game_t *game = g_game;
  switch (id) {
    case ID_FILE_CLOSE: if (game) close_world(game); return;
    case ID_FILE_QUIT: quit(); return;
    case ID_VIEW_ITEMS: want_palette = !want_palette; break;
    case ID_VIEW_INSPECTOR: want_inspector = !want_inspector; break;
    case ID_VIEW_OVERVIEW: want_overview = !want_overview; break;
    case ID_EDIT_UNDO: editor_command(game, CommandUndo); break;
    case ID_EDIT_REDO: editor_command(game, CommandRedo); break;
    case ID_EDIT_DELETE: editor_command(game, CommandDelete); break;
    case ID_ITEM_ALL: if (game && !game->playing) show_all_items(game); break;
    case ID_WORLD_PLAY: editor_command(game, CommandPlay); break;
    case ID_WORLD_START: editor_command(game, CommandStart); break;
    case ID_VIEW_GRID: editor_command(game, CommandGrid); break;
    case ID_VIEW_SWITCH: if (game) choose_view(game, current_view(game) == ViewBuild ? ViewPlan : ViewBuild); break;
    case ID_WINDOW_RESTORE:
      if (game && window_is_maximized(game->state.window)) restore_window(game->state.window);
      else if (game) maximize_window(game->state.window);
      break;
    default:
      if (id >= ID_ITEM_SLOT_1 && id <= ID_ITEM_SLOT_9) {
        if (game && !game->playing) hold_slot(game, id - ID_ITEM_SLOT_1);
      } else if (id >= FIRST_WORLD) {
        window_t *w = next_world(NULL);
        for (int i = id - FIRST_WORLD; w && i; i--) w = next_world(w);
        if (game && game->playing) stop_play(game);
        if (w) show_map(w->userdata);
      } else {
        run_file_command(id);
      }
  }
  if (g_game) set_focus(g_game->state.window);
  // A refused Play and a clicked toggle leave the toolbar out of step.
  shown.game = NULL;
  shown.worlds = -1;
  sync_workspace();
}

static result_t win_workspace_menu(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  switch (msg) {
    case WORKSPACE_SYNC: sync_workspace(); return true;
    case evClose: return g_ui_runtime.modal_window || !quit();
    case evCommand:
      if (HIWORD(wparam) != kMenuBarNotificationItemClick && HIWORD(wparam) != kAcceleratorNotification) break;
      run_command(LOWORD(wparam));
      return true;
  }
  return win_menubar(win, msg, wparam, lparam);
}

static result_t win_workspace_toolbar(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  (void)win;
  if (msg != evCommand) return false;
  if (wparam == MAKEDWORD(ID_APPLICATION_MODE, sgnSelChange)) {
    if (!g_game) return true;
    choose_view(g_game, send_message(lparam, sgGetSelection, 0, NULL));
    shown.game = NULL;
    sync_workspace();
    set_focus(g_game->state.window);
    return true;
  }
  if (HIWORD(wparam) != btnClicked) return false;
  run_command(LOWORD(wparam));
  return true;
}

static bool load_keys(void) {
  accel_t commands[ARRAY_LEN(workspace_default_accels)];
  int count = 0;
  for (size_t i = 0; i < ARRAY_LEN(workspace_default_accels); i++) {
    const accel_t *key = &workspace_default_accels[i];
    if ((key->fVirt & (FCONTROL | FALT)) || (key->key >= AX_KEY_F1 && key->key <= AX_KEY_F12)) commands[count++] = *key;
  }
  all_keys = load_accelerators(workspace_default_accels, workspace_default_accel_count);
  command_keys = load_accelerators(commands, count);
  return all_keys && command_keys;
}

bool create_workspace(hinstance_t instance) {
  _Static_assert(ID_ITEM_SLOT_9 - ID_ITEM_SLOT_1 == HOTBAR_SIZE - 1, "the slot commands are consecutive");
  for (int i = 0; i < kNumMenus; i++) {
    memcpy(menu_items[i], kMenus[i].items, kMenus[i].item_count * sizeof(menu_item_t));
    kMenus[i].items = menu_items[i];
  }
  if (!load_keys()) return false;
  app_frame = create_application_chrome("Doom Editor", win_workspace_menu, kMenus, kNumMenus,
                                    win_workspace_toolbar, &workspace_application_toolbar, instance);
  if (!app_frame) return false;
  send_message(workspace_menubar(), kMenuBarMessageSetAccelerators, 0, all_keys);
  hotbar = create_window_from_form(&workspace_hotbar_form, 0, 0, app_frame, win_hotbar_pane, instance, NULL);
  if (!hotbar || !dock_window(hotbar, DOCK_BOTTOM, DOCK_EDGE(DOCK_BOTTOM), DOCK_NOFLOAT, HOTBAR_HEIGHT, HOTBAR_HEIGHT) ||
      !create_palette(app_frame) || !create_inspector(app_frame)) return false;
  sync_workspace();
  return true;
}
