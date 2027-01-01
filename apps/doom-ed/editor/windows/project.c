#include <editor/editor.h>
#include <apps/doom-ed/project.h>

static void collect_map(const char *name, void *context) {
  db_map_t map = {0};
  snprintf(map.marker, sizeof(map.marker), "%s", name);
  send_db_message(context, dbInsert, TABLE_MAPS, &map);
}

static result_t win_project(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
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
