#include <editor/editor.h>
#include <editor/workspace.h>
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

bool save_world_dialog(game_t *game, bool save_as) {
  window_t *owner = game->state.window;
  if (game->playing) stop_play(game);
  char path[1024] = "World.orworld", error[256] = {0};
  bool choose = save_as || !game->world_path;
  if (choose) {
    if (!choose_world(owner, path, sizeof(path), true)) return false;
    const char *name = world_title(path);
    if (!strchr(name, '.') && strlen(path) + sizeof(".orworld") <= sizeof(path)) {
      strcat(path, ".orworld");
      if (axPathExists(path) &&
          message_box(owner, "Replace the existing .orworld file?", "Save world", MB_YESNO) != IDYES)
        return false;
    }
    const char *ext = strrchr(name, '.');
    if (!ext || strcmp(ext, ".orworld")) {
      message_box(owner, "Choose a filename ending in .orworld.", "Save world", MB_OK);
      return false;
    }
  }
  char *destination = choose ? strdup(path) : game->world_path;
  if (!destination || !world_save(destination, thing_catalog_name(), game, error, sizeof(error))) {
    if (choose) free(destination);
    message_box(owner, *error ? error : "Could not save this world.", "Save world", MB_OK);
    return false;
  }
  if (choose) {
    free(game->world_path);
    game->world_path = destination;
  }
  mark_saved(game);
  set_window_title(game->state.window, world_title(destination));
  sync_workspace();
  return true;
}

static void collect_map(const char *name, void *context) {
  db_map_t map = {0};
  snprintf(map.marker, sizeof(map.marker), "%s", name);
  send_db_message(context, dbInsert, TABLE_MAPS, &map);
}

bool is_world_window(const window_t *win) {
  return win->proc == win_editor || win->proc == win_game;
}

static result_t win_maps(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  if (msg == evCreate) {
    win->userdata = lparam;
    return true;
  }
  if (msg != evCommand) return false;
  if (HIWORD(wparam) == RVN_DBLCLK) {
    window_t *table = get_window_item(win, ID_GAME_MAPS_MAPS);
    const db_map_t *map = (const db_map_t *)send_message(table, tvGetRecord, LOWORD(wparam), NULL);
    if (!map) return true;
    snprintf(win->userdata, sizeof(map->marker), "%s", map->marker);
    end_dialog(win, 1);
  } else if (wparam == MAKEDWORD(ID_GAME_MAPS_CLOSE, btnClicked)) {
    end_dialog(win, 0);
  }
  return true;
}

// Reopening a map that is still open returns to it, with its changes.
static void open_or_show(const char *name) {
  for (window_t *w = g_ui_runtime.windows; w; w = w->next) {
    game_t *game = is_world_window(w) ? w->userdata : NULL;
    if (!game || game->world_path || strcmp(w->title, name)) continue;
    show_map(game);
    return;
  }
  open_map(name);
}

void open_map_dialog(window_t *owner) {
  char name[sizeof(((db_map_t *)0)->marker)] = "";
  if (show_dialog_from_form_ex(&project_game_maps_form, NULL, owner, WINDOW_DIALOG | WINDOW_NOTRAYBUTTON, win_maps, name) == 1)
    open_or_show(name);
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
