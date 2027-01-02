#include <mapview/game_script.h>
#include <editor/resident.h>
#include <mapview/world_file.h>
#include <mapview/map.h>
#include <mapview/sprites.h>
#include <mapview/console.h>
#include <editor/editor.h>
#include <editor/items.h>
#include <editor/workspace.h>
#include <orion/user/svg_icon_loader.h>
#include <mapview/gamefont.h>
#include <orion/kernel/kernel.h>
#include <orion/gem.h>

#ifdef DOOM_ED_LUA
static const char *startup_script;
#endif

#define SCREEN_WIDTH 1080
#define SCREEN_HEIGHT 720

void init_sky_geometry(void);
bool init_radial_menu(void);

result_t win_statbar(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
result_t win_console(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
result_t win_game(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
database_t *create_project(void);
static database_t *project_db;

result_t win_sprite(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);

result_t win_item_grid(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
result_t win_hotbar(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
result_t win_overview(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);

static const char *startup_world;
static const char *startup_map = "MAP01";
static bool startup_plan;

static bool init_windows(hinstance_t hinstance) {
  register_commctl_classes();
  static const fe_component_desc_t controls[] = {
    {.class_name = "win_sprite", .name_prefix = "SPRITE", .default_size = {64, 64}, .proc = win_sprite},
    {.class_name = "win_item_grid", .name_prefix = "ITEM_GRID", .default_size = {600, 360}, .proc = win_item_grid},
    {.class_name = "win_hotbar", .name_prefix = "HOTBAR", .default_size = {504, 52}, .proc = win_hotbar},
    {.class_name = "win_overview", .name_prefix = "OVERVIEW", .default_size = {208, 168}, .proc = win_overview},
  };
  for (size_t i = 0; i < ARRAY_LEN(controls); i++) {
    fe_component_desc_t control = controls[i];
    control.toolbar_icon = "cube";
    control.capabilities = FE_COMPONENT_PLACEABLE;
    register_window_class(&control);
  }
  project_db = create_project();
  if (!project_db) return false;
  char icons[4096];
  int length = snprintf(icons, sizeof(icons), "%s/../share/doom-ed/icons", ui_get_exe_dir());
  if (length > 0 && (size_t)length < sizeof(icons)) svg_add_icons_dir(hinstance, icons);
  init_hotbar();
  return create_workspace(hinstance);
}

bool gem_init(int argc, char *argv[], hinstance_t hinstance) {
  if (argc < 2) {
    printf("Usage: doom-ed <wad_file> [--world file.orworld] [--plan] or doom-ed file.orworld\n");
    return false;
  }

  const char *filename = argv[1];

  const char *extension = strrchr(filename, '.');
  if (extension && !strcmp(extension, ".orworld")) {
    if (startup_world) return false;
    startup_world = filename;
    char profile[8];
    if (!world_profile(startup_world, profile, sizeof(profile))) {
      fprintf(stderr, "Invalid world header: %s\n", startup_world);
      return false;
    }
    filename = !strcmp(profile, "Strife") ? "apps/doom-ed/local/discs/STRIFE1.WAD"
        : !strcmp(profile, "Hexen") ? "apps/doom-ed/local/discs/HEXEN.WAD"
        : "apps/doom-ed/local/discs/DOOM2.WAD";
    if (!axPathExists(filename)) {
      fprintf(stderr, "Run doom-ed with your %s WAD followed by --world \"%s\"\n", profile, startup_world);
      return false;
    }
  }

  if (!init_wad(filename)) {
    printf("Error: Could not open file %s\n", filename);
    return false;
  }

  if (!cache_lump("PLAYPAL")) {
    printf("Error: Required lump not found (PLAYPAL)\n");
    return false;
  }
  extern palette_entry_t *palette;
  palette = cache_lump("PLAYPAL");

  select_thing_catalog();
  ui_joystick_init();
  init_resources();
  init_sky_geometry();
  init_radial_menu();
  init_gamefont();
  load_console_font();
  init_sprites();
  init_things();
  init_intermission();
  allocate_mapside_textures();
  allocate_flat_textures();
  if (!init_windows(hinstance)) return false;

  if (startup_world) {
    char error[256] = {0};
    if (!open_world(startup_world, error, sizeof(error))) {
      fprintf(stderr, "%s: %s\n", startup_world, error);
      return false;
    }
  } else {
    open_map(startup_map);
  }
  if (!g_game) return false;
#ifdef DOOM_ED_LUA
  if (startup_script) {
    if (!g_game || !(g_game->script = game_script_load(startup_script))) {
      fprintf(stderr, "Cannot load game script %s\n", startup_script);
      return false;
    }
    g_game->script_sector = -1;
  }
#endif
  if (startup_plan) show_plan(g_game);
  return true;
}

void gem_shutdown(void) {
#ifdef DOOM_ED_LUA
  cleanup_inventory();
#endif
  cleanup_items();
  cleanup_things();
  cleanup_sprites();
  if (project_db) {
    unregister_database("wad");
    destroy_database(project_db);
    project_db = NULL;
  }
  shutdown_wad();
  ui_joystick_shutdown();
}

static int doom_ed_graphics_flags = UI_INIT_DESKTOP;
#define main doom_ed_graphics_main
GEM_STANDALONE_MAIN("Doom Editor", doom_ed_graphics_flags,
                    SCREEN_WIDTH, SCREEN_HEIGHT, workspace_menubar(), workspace_accelerators())

#undef main
#ifndef BUILD_AS_GEM
static void check_map(const char *name, void *context) {
  int *failures = context;
  map_data_t map = load_map(name);
  if (!map.vertices || !map.linedefs || !map.sectors || !build_sector_surfaces(&map)) {
    fprintf(stderr, "%s: invalid map or sector geometry\n", name);
    (*failures)++;
  }
  printf("%s: vertices=%d lines=%d sectors=%d things=%d game=%s format=%s\n", name,
         map.num_vertices, map.num_linedefs, map.num_sectors, map.num_things, thing_catalog_name(),
         map.format == MAP_FORMAT_HEXEN ? "Hexen" : "Doom");
  free_map_data(&map);
}
int main(int argc, char **argv) {
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--script")) {
#ifdef DOOM_ED_LUA
      if (i + 1 == argc) return 1;
      startup_script = argv[i+1];
      memmove(argv+i, argv+i+2, (size_t)(argc-i-1) * sizeof(*argv));
      argc -= 2;
      i--;
      continue;
#else
      fprintf(stderr, "Doom Ed was built without gameplay Lua\n");
      return 1;
#endif
    }
    if (!strcmp(argv[i], "--map") || !strcmp(argv[i], "--world")) {
      if (i + 1 >= argc) return 1;
      if (!strcmp(argv[i], "--world")) startup_world = argv[i+1];
      else startup_map = argv[i+1];
      memmove(argv + i, argv + i + 2, (size_t)(argc - i - 1) * sizeof(*argv));
      argc -= 2;
      i--;
      continue;
    }
    if (!strcmp(argv[i], "--plan")) startup_plan = true;
    else if (strcmp(argv[i], "--offscreen")) continue;
    if (!strcmp(argv[i], "--offscreen")) doom_ed_graphics_flags |= UI_INIT_HIDDEN;
    memmove(argv + i, argv + i + 1, (size_t)(argc - i) * sizeof(*argv));
    argc--;
    i--;
  }
  if (argc == 3 && !strcmp(argv[1], "--check-wad")) {
    int failures = 0;
    if (!init_wad(argv[2])) return 1;
    select_thing_catalog();
    if (!find_all_maps(check_map, &failures)) {
      fprintf(stderr, "%s: no maps found\n", argv[2]);
      failures++;
    }
    shutdown_wad();
    return failures ? 1 : 0;
  }
  return doom_ed_graphics_main(argc, argv);
}
#endif
