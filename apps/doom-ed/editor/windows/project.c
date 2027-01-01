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
  game_t snapshot = *game;
  if (game->state.window->proc == win_game) snapshot.player = game->spawn;
  if (!destination || !world_save(destination, thing_catalog_name(), &snapshot, error, sizeof(error))) {
    if (choose) free(destination);
    message_box(owner, *error ? error : "Could not save this world.", "Save world", MB_OK);
    return;
  }
  if (choose) {
    free(game->world_path);
    game->world_path = destination;
  }
  set_window_title(game->state.window, world_title(destination));
  set_focus(game->state.window);
}


static void collect_map(const char *name, void *context) {
  db_map_t map = {0};
  snprintf(map.marker, sizeof(map.marker), "%s", name);
  send_db_message(context, dbInsert, TABLE_MAPS, &map);
}

static result_t win_project(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
#ifndef DOOM_ED_LUA
  if (msg == evCreate) show_window(get_window_item(win, ID_BROWSER_INVENTORY), false);
#endif
  if (msg == evCommand && HIWORD(wparam) == btnClicked) {
    switch (LOWORD(wparam)) {
#ifdef DOOM_ED_LUA
      case ID_BROWSER_INVENTORY:
        if (g_game) edit_inventory_script(g_game);
        else message_box(win, "Create or open a world first.", "Inventory Lua", MB_OK);
        return true;
#endif
      case ID_BROWSER_NEW_WORLD: new_map(); return true;
      case ID_BROWSER_OPEN_WORLD: open_world_dialog(win); return true;
      case ID_BROWSER_SAVE_WORLD: save_world_dialog(win, false); return true;
      case ID_BROWSER_SAVE_AS: save_world_dialog(win, true); return true;
    }
  }
  if (msg == evCommand && HIWORD(wparam) == RVN_DBLCLK) {
    window_t *table = get_window_item(win, ID_BROWSER_MAPS);
    const db_map_t *map = (const db_map_t *)send_message(table, tvGetRecord, LOWORD(wparam), NULL);
    if (map) open_map(map->marker);
    return true;
  }
  return false;
}

database_t *create_project(hinstance_t instance) {
  DB_CLASS(db_schema_xml);
  database_t *db = create_database_with_schema("wad", "db_schema_xml", &project_wad_schema, NULL);
  if (!db) return NULL;
  if (!register_database("wad", db)) {
    destroy_database(db);
    return NULL;
  }
  find_all_maps(collect_map, db);
  window_t *project = create_window_from_form(&project_browser_form, 8, 8, NULL, win_project, instance, NULL);
  if (!project) {
    unregister_database("wad");
    destroy_database(db);
    return NULL;
  }
  show_window(project, true);
  return db;
}
