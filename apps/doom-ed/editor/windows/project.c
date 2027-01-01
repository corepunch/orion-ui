#include <editor/editor.h>
#include <editor/resident.h>
#include <apps/doom-ed/project.h>
#include <mapview/world_file.h>
#include <orion/commdlg/commdlg.h>

static const char *world_title(const char *path) {
  const char *title = path;
  for (; *path; path++)
    if (*path == '/' || *path == '\\') title = path + 1;
  return title;
}

bool open_world(const char *path, char *error, size_t cap) {
  game_t *game = calloc(1, sizeof(*game));
  if (!game) {
    snprintf(error, cap, "Not enough memory to open the world.");
    return false;
  }
  if (!world_load(path, thing_catalog_name(), game, error, cap)) {
    free(game);
    return false;
  }
  game->world_path = strdup(path);
  if (!game->world_path || !build_sector_index(&game->map)) {
    destroy_world(game);
    snprintf(error, cap, "Could not index the world geometry.");
    return false;
  }
  for (int i = 0; i < game->map.num_things; i++)
    assign_thing_sector(&game->map, &game->map.things[i]);
  if (show_world(game, world_title(path))) return true;
  snprintf(error, cap, "Could not create the world window.");
  return false;
}

static bool choose_world(window_t *owner, char *path, size_t size, bool save) {
  openfilename_t file = {
    .lStructSize = sizeof(file), .hwndOwner = owner, .lpstrFile = path, .nMaxFile = size,
    .lpstrFilter = "Orion worlds\0*.orworld\0", .nFilterIndex = 1,
    .Flags = save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST,
  };
  return save ? get_save_filename(&file) : get_open_filename(&file);
}

void open_world_dialog(window_t *owner) {
  char path[1024] = {0}, error[256] = {0};
  if (choose_world(owner, path, sizeof(path), false) && !open_world(path, error, sizeof(error)))
    message_box(owner, error, "Open world", MB_OK);
}

void save_world_dialog(window_t *owner, bool save_as) {
  game_t *game = g_game;
  if (!game) {
    message_box(owner, "Create or open a world first.", "Save world", MB_OK);
    return;
  }
  if (game->playing) stop_play(game);
  char path[1024] = "World.orworld", error[256] = {0};
  bool choose = save_as || !game->world_path;
  if (choose) {
    if (!choose_world(owner, path, sizeof(path), true)) return;
    const char *name = world_title(path);
    if (!strchr(name, '.') && strlen(path) + sizeof(".orworld") <= sizeof(path)) {
      strcat(path, ".orworld");
      if (axPathExists(path) &&
          message_box(owner, "Replace the existing .orworld file?", "Save world", MB_YESNO) != IDYES)
        return;
    }
    const char *ext = strrchr(name, '.');
    if (!ext || strcmp(ext, ".orworld")) {
      message_box(owner, "Choose a filename ending in .orworld.", "Save world", MB_OK);
      return;
    }
  }
  char *destination = choose ? strdup(path) : game->world_path;
  if (!destination || !world_save(destination, thing_catalog_name(), game, error, sizeof(error))) {
    if (choose) free(destination);
    message_box(owner, *error ? error : "Could not save this world.", "Save world", MB_OK);
    return;
  }
  if (choose) {
    free(game->world_path);
    game->world_path = destination;
  }
  mark_saved(game);
  set_window_title(game->state.window, world_title(destination));
  invalidate_window(game->state.window);
  set_focus(game->state.window);
}


static void collect_map(const char *name, void *context) {
  db_map_t map = {0};
  snprintf(map.marker, sizeof(map.marker), "%s", name);
  send_db_message(context, dbInsert, TABLE_MAPS, &map);
}

typedef struct {
  game_t *world;
  char map[9];
} menu_choice_t;

static bool is_map_window(const window_t *win) {
  return win->proc == win_editor || win->proc == win_game;
}

static result_t win_menu(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  menu_choice_t *choice = win->userdata;
  window_t *worlds = get_window_item(win, ID_MENU_WORLDS);
  if (msg == evCreate) {
    win->userdata = lparam;
    int count = 0, current = 0;
    for (window_t *w = g_ui_runtime.windows; w; w = w->next) {
      if (!is_map_window(w)) continue;
      if (w->userdata == g_game) current = count;
      send_message(worlds, cbAddString, 0, w->title);
      count++;
    }
    send_message(worlds, cbSetCurrentSelection, current, NULL);
    show_window(worlds, count > 1);
#ifndef DOOM_ED_LUA
    show_window(get_window_item(win, ID_MENU_INVENTORY), false);
#endif
    return true;
  }
  if (msg != evCommand) return false;
  if (HIWORD(wparam) == RVN_DBLCLK) {
    window_t *table = get_window_item(win, ID_MENU_MAPS);
    const db_map_t *map = (const db_map_t *)send_message(table, tvGetRecord, LOWORD(wparam), NULL);
    if (!map) return true;
    snprintf(choice->map, sizeof(choice->map), "%s", map->marker);
    end_dialog(win, ID_MENU_MAPS);
    return true;
  }
  if (wparam == MAKEDWORD(ID_MENU_WORLDS, cbSelectionChange)) {
    int index = send_message(worlds, cbGetCurrentSelection, 0, NULL);
    for (window_t *w = g_ui_runtime.windows; w; w = w->next)
      if (is_map_window(w) && !index--) choice->world = w->userdata;
    end_dialog(win, ID_MENU_WORLDS);
    return true;
  }
  if (HIWORD(wparam) == btnClicked) end_dialog(win, LOWORD(wparam));
  return true;
}

// Reopening a map that is still open returns to it, with its changes.
static void open_or_show(const char *name) {
  for (window_t *w = g_ui_runtime.windows; w; w = w->next) {
    game_t *game = is_map_window(w) ? w->userdata : NULL;
    if (!game || game->world_path || strcmp(w->title, name)) continue;
    show_map(game);
    return;
  }
  open_map(name);
}

void show_menu(game_t *game) {
  window_t *owner = game->state.window;
  menu_choice_t choice = {0};
  if (game->playing) stop_play(game);
  free_mouse(game);
  switch (show_dialog_from_form_ex(&project_menu_form, NULL, owner, WINDOW_DIALOG | WINDOW_NOTRAYBUTTON, win_menu, &choice)) {
#ifdef DOOM_ED_LUA
    case ID_MENU_INVENTORY: edit_inventory_script(game); break;
#endif
    case ID_MENU_NEW_WORLD: new_map(); break;
    case ID_MENU_OPEN_WORLD: open_world_dialog(owner); break;
    case ID_MENU_SAVE_WORLD: save_world_dialog(owner, false); break;
    case ID_MENU_SAVE_AS: save_world_dialog(owner, true); break;
    case ID_MENU_MAPS: open_or_show(choice.map); break;
    case ID_MENU_WORLDS: if (choice.world) show_map(choice.world); break;
    default: break;
  }
}

database_t *create_project(void) {
  DB_CLASS(db_schema_xml);
  database_t *db = create_database_with_schema("wad", "db_schema_xml", &project_wad_schema, NULL);
  if (!db) return NULL;
  if (!register_database("wad", db)) {
    destroy_database(db);
    return NULL;
  }
  find_all_maps(collect_map, db);
  return db;
}
