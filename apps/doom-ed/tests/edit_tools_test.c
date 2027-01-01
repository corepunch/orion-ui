#include <assert.h>
#include <math.h>

#include <editor/editor.h>
#include <editor/resident.h>
#include <mapview/sprites.h>

void draw_floors(const map_data_t *data, const mapsector_t *sector, const viewdef_t *view) {
  (void)data; (void)sector; (void)view;
  assert(false);
}

const char *get_selected_texture(void) { return "STARTAN3"; }
const char *get_selected_flat_texture(void) { return "FLOOR4_8"; }

const mapside_texture_t *get_texture(const char *name) {
  static const mapside_texture_t texture = {0};
  return name[0] && name[0] != '-' ? &texture : NULL;
}

sprite_t *get_thing_sprite_name(uint16_t type, uint16_t angle) {
  static sprite_t sprite = {.width = 40, .height = 56, .offsety = 56};
  (void)type; (void)angle;
  return &sprite;
}

#ifdef DOOM_ED_LUA
void free_residents(game_t *game) {
  while (game->residents) {
    resident_t *next = game->residents->next;
    free(game->residents->source);
    free(game->residents);
    game->residents = next;
  }
}
#endif

void build_wall_vertex_buffer(map_data_t *map) {
  for (int i = 0; i < map->num_linedefs; i++) {
    const maplinedef_t *line = &map->linedefs[i];
    assert(line->start < map->num_vertices && line->end < map->num_vertices && line->start != line->end);
    assert(line->sidenum[1] == UINT16_MAX || line->sidenum[0] != UINT16_MAX);
    for (int side = 0; side < 2; side++)
      assert(line->sidenum[side] == UINT16_MAX || (line->sidenum[side] < map->num_sidedefs &&
             map->sidedefs[line->sidenum[side]].sector < map->num_sectors));
  }
}

void build_floor_vertex_buffer(map_data_t *map) {
  assert(build_sector_index(map) && build_sector_surfaces(map));
}

static double area(const map_data_t *map, int sector) {
  const mapsector2_t *cell = &map->floors.sectors[sector];
  double twice = 0;
  for (uint32_t i = 0; i < cell->floor.vertex_count; i += 3) {
    const wall_vertex_t *v = map->floors.vertices + cell->floor.vertex_start + i;
    twice += fabs((double)(v[1].x - v[0].x) * (v[2].y - v[0].y) - (double)(v[1].y - v[0].y) * (v[2].x - v[0].x));
  }
  return twice / 2;
}

static int sector_at(const map_data_t *map, int x, int y) {
  const mapsector_t *sector = find_player_sector(map, x, y);
  return sector ? (int)(sector - map->sectors) : -1;
}

static int room(game_t *game, int x0, int y0, int x1, int y1) {
  const char *reason = NULL;
  edit_begin(game);
  int index = add_room(&game->map, (mapvertex_t){x0, y0}, (mapvertex_t){x1, y1}, &reason);
  if (index < 0) edit_cancel(game);
  else edit_commit(game, 0);
  assert((index < 0) == (reason != NULL));
  return index;
}

static int line_at(const map_data_t *map, int x, int y) {
  for (int i = 0; i < map->num_linedefs; i++) {
    mapvertex_t a = map->vertices[map->linedefs[i].start], b = map->vertices[map->linedefs[i].end];
    float cx, cy, t;
    if (closest_point_on_line(x, y, a.x, a.y, b.x, b.y, &cx, &cy, &t) < 0.01f) return i;
  }
  return -1;
}

static int door(game_t *game, int x, int y) {
  static const door_style_t style = {"DOOR3", "DOORTRAK"};
  const char *reason = NULL;
  edit_begin(game);
  int index = add_door(&game->map, line_at(&game->map, x, y), x, y, &style, &reason);
  if (index < 0) edit_cancel(game);
  else edit_commit(game, 0);
  assert((index < 0) == (reason != NULL));
  return index;
}

static bool erase(game_t *game, objtype_t type, int index) {
  const char *reason = NULL;
  edit_begin(game);
  bool ok = delete_object(game, (editor_selection_t){type, index}, &reason);
  if (ok) edit_commit(game, 0);
  else edit_cancel(game);
  return ok;
}

static void finish(game_t *game) {
#ifdef DOOM_ED_LUA
  free_residents(game);
#endif
  free_doors(game);
  free_history(game);
  map_data_t *map = &game->map;
  free(map->vertices); free(map->linedefs); free(map->sidedefs); free(map->sectors); free(map->things);
  free(map->floors.sectors); free(map->floors.lines); free(map->floors.visible); free(map->floors.vertices);
  memset(game, 0, sizeof(*game));
}

static void test_rooms(void) {
  game_t game = {0};
  map_data_t *map = &game.map;
  assert(room(&game, 0, 0, 4, 4) < 0 && !map->num_vertices);
  assert(room(&game, 256, 256, 0, 0) == 0);
  assert(area(map, 0) == 65536 && map->num_linedefs == 4);

  // A neighbour shares part of the wall, which opens between the two.
  assert(room(&game, 256, 64, 384, 192) == 1);
  assert(area(map, 0) == 65536 && area(map, 1) == 128 * 128);
  const maplinedef_t *shared = &map->linedefs[line_at(map, 256, 128)];
  assert(shared->sidenum[0] != UINT16_MAX && shared->sidenum[1] != UINT16_MAX && !(shared->flags & 1));
  assert(map->linedefs[line_at(map, 256, 32)].sidenum[1] == UINT16_MAX);

  // Rooms inside a room, free-standing and along a wall, take their space from it.
  map->sectors[0].lightlevel = 99;
  assert(room(&game, 64, 64, 128, 128) == 2);
  assert(area(map, 2) == 4096 && area(map, 0) == 65536 - 4096 && map->sectors[2].lightlevel == 99);
  assert(room(&game, 0, 192, 64, 256) == 3);
  assert(area(map, 3) == 4096 && area(map, 0) == 65536 - 2 * 4096);
  assert(map->linedefs[line_at(map, 0, 224)].sidenum[1] == UINT16_MAX);

  // Overlaps leave the map alone.
  int lines = map->num_linedefs, vertices = map->num_vertices;
  assert(room(&game, 192, 0, 320, 128) < 0);
  assert(room(&game, 0, 0, 256, 256) < 0);
  assert(room(&game, 64, 64, 128, 128) < 0);
  assert(map->num_linedefs == lines && map->num_vertices == vertices);
  for (int i = 0; i < 4; i++) assert(undo_edit(&game));
  assert(!map->num_linedefs && !map->num_sectors && !can_undo(&game));
  for (int i = 0; i < 4; i++) assert(redo_edit(&game));
  assert(!can_redo(&game) && map->num_sectors == 4 && map->num_linedefs == lines);
  assert(area(map, 0) == 65536 - 2 * 4096 && map->sectors[2].lightlevel == 99);
  finish(&game);
}

static void check_door(const map_data_t *map, int sector, int faces) {
  assert(map->sectors[sector].ceilingheight == map->sectors[sector].floorheight);
  int found = 0;
  for (int i = 0; i < map->num_linedefs; i++) {
    const maplinedef_t *line = &map->linedefs[i];
    if (!is_door_line(map, line)) continue;
    assert(map->sidedefs[line->sidenum[1]].sector == sector);
    assert(!strncmp(map->sidedefs[line->sidenum[0]].toptexture, "DOOR3", 8));
    found++;
  }
  assert(found == faces);
}

static void test_doors(void) {
  game_t game = {0};
  map_data_t *map = &game.map;
  room(&game, 0, 0, 256, 256);
  assert(door(&game, 256, 128) < 0);
  // Solid space between two rooms.
  room(&game, 272, 0, 512, 256);
  int lines = map->num_linedefs;
  int sector = door(&game, 256, 100);
  assert(sector == 2 && area(map, sector) == 64 * 16);
  check_door(map, sector, 2);
  assert(door(&game, 256, 100) < 0);
  assert(undo_edit(&game) && map->num_linedefs == lines && map->num_sectors == 2);
  finish(&game);

  // A narrow opening becomes one door.
  room(&game, 0, 0, 256, 256);
  room(&game, 256, 64, 384, 128);
  sector = door(&game, 256, 90);
  assert(sector == 2 && area(map, sector) == 64 * 16);
  check_door(map, sector, 2);
  assert(area(map, 0) + area(map, 1) + area(map, 2) == 65536 + 128 * 64);
  finish(&game);

  // The rest of a wide opening is filled with wall, for both map formats.
  for (int format = MAP_FORMAT_DOOM; format <= MAP_FORMAT_HEXEN; format++) {
    map->format = format;
    room(&game, 0, 0, 256, 256);
    room(&game, 256, 0, 512, 256);
    sector = door(&game, 256, 128);
    assert(sector == 2 && map->num_sectors == 3);
    check_door(map, sector, 2);
    assert(area(map, sector) == 64 * 16);
    assert(area(map, 0) + area(map, 1) + area(map, 2) == 2 * 65536 - 192 * 16);
    assert(sector_at(map, 264, 20) < 0 || sector_at(map, 248, 20) < 0);

    // It opens in Play and lets the player through.
    game.player = (player_t){.x = 200, .y = 128, .angle = 180, .sector = -1};
    assert(begin_play(&game) && use_door(&game));
    for (int i = 0; i < 20; i++) play_tick(&game, 0.1f, 0, 0);
    assert(map->sectors[sector].ceilingheight == 124);
    for (int i = 0; i < 20; i++) play_tick(&game, 0.1f, 10, 0);
    assert(game.player.x > 390);
    end_play(&game, false);
    check_door(map, sector, 2);
    finish(&game);
  }
}

static int thing(game_t *game, int x, int y) {
  map_data_t *map = &game->map;
  map->things = realloc(map->things, (map->num_things + 1) * sizeof(*map->things));
  assert(map->things);
  map->things[map->num_things] = (mapthing_t){.x = x, .y = y, .type = 1};
  return map->num_things++;
}

static void test_delete(void) {
  game_t game = {0};
  map_data_t *map = &game.map;
  room(&game, 0, 0, 256, 256);
  room(&game, 256, 64, 384, 192);
  thing(&game, 300, 100);
  thing(&game, 30, 30);
  thing(&game, 60, 60);
#ifdef DOOM_ED_LUA
  for (int i = 0; i < 3; i++) {
    resident_t *r = calloc(1, sizeof(*r));
    assert(r);
    *r = (resident_t){.index = i, .source = strdup(i == 2 ? "last" : "other"), .next = game.residents};
    game.residents = r;
  }
#endif
  // Scripts follow their characters.
  assert(erase(&game, ObjTypeThing, 1) && map->num_things == 2 && map->things[1].x == 60);
#ifdef DOOM_ED_LUA
  assert(game.residents->index == 1 && !strcmp(game.residents->source, "last"));
  assert(game.residents->next->index == 0 && !game.residents->next->next);
#endif
  assert(undo_edit(&game) && map->num_things == 3 && map->things[1].x == 30);
#ifdef DOOM_ED_LUA
  assert(game.residents->index == 2 && !strcmp(game.residents->source, "last"));
#endif

  // Removing the wall joins rooms. An outside wall has to stay.
  assert(!erase(&game, ObjTypeLine, line_at(map, 0, 128)) && map->num_linedefs == 9);
  assert(erase(&game, ObjTypeLine, line_at(map, 256, 128)));
  assert(map->num_sectors == 1 && map->num_linedefs == 8 && area(map, 0) == 65536 + 128 * 128);
  assert(undo_edit(&game) && map->num_sectors == 2);

  // Removing a room takes its contents and closes the opening.
  assert(erase(&game, ObjTypeSector, sector_at(map, 300, 100)));
  assert(map->num_sectors == 1 && map->num_things == 2 && area(map, 0) == 65536);
  const maplinedef_t *wall = &map->linedefs[line_at(map, 256, 128)];
  assert(wall->sidenum[1] == UINT16_MAX && (wall->flags & 1));
  assert(!strncmp(map->sidedefs[wall->sidenum[0]].midtexture, "STARTAN3", 8));
  assert(undo_edit(&game) && map->num_things == 3);

  // The last room leaves an empty map.
  finish(&game);
  room(&game, 0, 0, 64, 64);
  assert(erase(&game, ObjTypeSector, 0) && !map->num_linedefs && !map->num_vertices && !map->num_sidedefs);
  assert(undo_edit(&game) && area(map, 0) == 4096);

  // A corner goes only where the outline stays closed.
  assert(erase(&game, ObjTypePoint, 0) && map->num_linedefs == 3 && area(map, 0) == 2048);
  assert(!erase(&game, ObjTypePoint, 0) && map->num_linedefs == 3);
  finish(&game);
}

static void test_history(void) {
  game_t game = {0};
  map_data_t *map = &game.map;
  room(&game, 0, 0, 64, 64);
  edit_begin(&game);
  assert(!edit_commit(&game, 0));
  for (int i = 0; i < 5; i++) {
    edit_begin(&game);
    map->sectors[0].floorheight += 8;
    edit_commit(&game, 7);
  }
  edit_end_merge(&game);
  edit_begin(&game);
  map->sectors[0].floorheight += 8;
  edit_commit(&game, 7);
  assert(map->sectors[0].floorheight == 48);
  assert(undo_edit(&game) && map->sectors[0].floorheight == 40);
  assert(undo_edit(&game) && map->sectors[0].floorheight == 0);
  edit_begin(&game);
  map->sectors[0].lightlevel = 1;
  edit_commit(&game, 0);
  assert(!can_redo(&game));
  for (int i = 0; i < 300; i++) {
    edit_begin(&game);
    map->sectors[0].lightlevel++;
    edit_commit(&game, 0);
  }
  int steps = 0;
  while (undo_edit(&game)) steps++;
  assert(steps == 100 && map->sectors[0].lightlevel == 201);
  finish(&game);
}

static void walk(game_t *game, float seconds, float dx, float dy) {
  for (float t = 0; t < seconds; t += 0.05f) play_tick(game, 0.05f, dx * 0.05f, dy * 0.05f);
}

static void test_play(void) {
  game_t game = {0};
  map_data_t *map = &game.map;
  assert(!begin_play(&game));
  room(&game, 0, 0, 256, 256);
  room(&game, 272, 0, 512, 256);
  int sector = door(&game, 256, 128);
  game.player = (player_t){.x = 128, .y = 128, .angle = 180, .sector = -1};
  game.state.selected = (editor_selection_t){ObjTypeSector, 1};
  assert(begin_play(&game) && !begin_play(&game));
  assert(!can_undo(&game) && !undo_edit(&game));

  // The closed door stops the player. Walls let the player slide.
  walk(&game, 2, 300, 0);
  assert(game.player.x > 240 && game.player.x < 245);
  walk(&game, 2, -300, 100);
  assert(game.player.x > 11 && game.player.x < 14 && game.player.y > 240 && game.player.y < 245);
  walk(&game, 1, 0, -116);
  walk(&game, 2, 300, 0);
  game.player.angle = 0;
  assert(!facing_door(&game) && !use_door(&game));
  game.player.angle = 180;
  game.player.y = 128;
  assert(facing_door(&game) && use_door(&game));
  walk(&game, 2, 0, 0);
  assert(map->sectors[sector].ceilingheight > map->sectors[sector].floorheight + 56);
  // It waits for someone in the doorway, then closes behind them.
  game.player.x = 264;
  walk(&game, 10, 0, 0);
  assert(map->sectors[sector].ceilingheight > map->sectors[sector].floorheight + 56);
  walk(&game, 1, 200, 0);
  assert(game.player.x > 400 && sector_at(map, game.player.x, game.player.y) == 1);
  walk(&game, 10, 0, 0);
  assert(map->sectors[sector].ceilingheight == map->sectors[sector].floorheight && !game.doors);

  // Stop puts back everything, without an undo step.
  use_door(&game);
  map->sectors[0].lightlevel = 3;
  game.inventory = (inventory_t){.apples = 9, .selected = 1, .fullness = 4};
#ifdef DOOM_ED_LUA
  game.hunger_elapsed_ms = game.growth_clock_ms = game.growth_wait_ms = 250;
#endif
  end_play(&game, false);
#ifdef DOOM_ED_LUA
  assert(!game.hunger_elapsed_ms && !game.growth_clock_ms && !game.growth_wait_ms);
#endif
  assert(map->sectors[0].lightlevel == 160 && !game.inventory.apples && !game.inventory.selected &&
         !game.inventory.fullness && game.player.x == 128);
  assert(map->sectors[sector].ceilingheight == map->sectors[sector].floorheight);
  assert(game.state.selected.type == ObjTypeSector && !can_redo(&game));
  assert(undo_edit(&game) && map->num_sectors == 2);

  // A high step blocks from below but not from above. A low step does not block.
  finish(&game);
  room(&game, 0, 0, 256, 256);
  room(&game, 256, 0, 512, 256);
  map->sectors[1].floorheight = 40;
  game.player = (player_t){.x = 200, .y = 128, .sector = -1};
  assert(begin_play(&game));
  walk(&game, 1, 200, 0);
  assert(game.player.x < 245);
  end_play(&game, false);
  game.player.x = 400;
  assert(begin_play(&game));
  walk(&game, 1, -250, 0);
  assert(game.player.x < 200 && game.feet == 0);
  end_play(&game, false);
  map->sectors[1].floorheight = 24;
  game.player.x = 200;
  assert(begin_play(&game));
  walk(&game, 1, 200, 0);
  assert(game.player.x > 380 && game.feet == 24);
  end_play(&game, false);
  finish(&game);
}

static void test_aim(void) {
  game_t game = {0};
  map_data_t *map = &game.map;
  aim_t aim;
  room(&game, 0, 0, 256, 256);
  room(&game, 256, 0, 512, 256);
  map->sectors[1].floorheight = 16;
  map->sectors[1].ceilingheight = map->sectors[0].ceilingheight - 32;
  rebuild_map(&game);
  int ceiling = map->sectors[0].ceilingheight;
  player_t player = {.x = 128, .y = 128, .z = 40, .angle = 180, .pitch = -80};

  assert(find_aim(map, &player, &aim) && aim.surface == (PIXEL_FLOOR | 0) && aim.line < 0 && aim.thing < 0);
  assert(aim.point.x > 128 && aim.point.x < 150 && fabsf(aim.point.z) < 0.01f);
  player.pitch = 80;
  assert(find_aim(map, &player, &aim) && aim.surface == (PIXEL_CEILING | 0) && aim.point.z == ceiling);

  // Level: through the opening to the far wall.
  player.pitch = 0;
  assert(find_aim(map, &player, &aim) && (aim.surface & PIXEL_MASK) == PIXEL_MID);
  assert(aim.line == line_at(map, 512, 128) && fabsf(aim.point.x - 512) < 0.01f);
  // The step up and the wall above the opening belong to the near room.
  player.z = 8;
  assert(find_aim(map, &player, &aim) && (aim.surface & PIXEL_MASK) == PIXEL_BOTTOM && aim.low == 0 && aim.high == 16);
  assert(map->sidedefs[aim.surface & ~PIXEL_MASK].sector == 0);
  player.z = ceiling - 8;
  assert(find_aim(map, &player, &aim) && (aim.surface & PIXEL_MASK) == PIXEL_TOP && aim.high == ceiling);

  // An object in front hides the wall, one behind the wall does not.
  player.z = 40;
  int near = thing(&game, 200, 128);
  rebuild_map(&game);
  map->things[near].type = 3001;
  map->things[near].sector_index = 0;
  assert(find_aim(map, &player, &aim) && aim.thing == near && aim.surface == PIXEL_NONE);
  player.angle = 0;
  assert(find_aim(map, &player, &aim) && aim.thing < 0 && aim.line == line_at(map, 0, 128));
  player.x = 1000;
  assert(!find_aim(map, &player, &aim) && aim.surface == PIXEL_NONE);

  // Heights never cross. Walls keep their shape.
  move_surface(map, PIXEL_FLOOR | 0, 0, 8);
  assert(map->sectors[0].floorheight == 8);
  move_surface(map, PIXEL_FLOOR | 0, 0, 1000);
  assert(map->sectors[0].floorheight == ceiling);
  move_surface(map, PIXEL_CEILING | 1, 0, -1000);
  assert(map->sectors[1].ceilingheight == 16);
  move_surface(map, PIXEL_MID | 0, 3, -5);
  assert(map->sidedefs[0].textureoffset == 3 && map->sidedefs[0].rowoffset == -5);
  move_surface(map, PIXEL_NONE, 1, 1);
  finish(&game);
}

static void test_saved(void) {
  game_t game = {0};
  assert(!world_changed(&game));
  room(&game, 0, 0, 256, 256);
  assert(world_changed(&game));
  mark_saved(&game);
  assert(!world_changed(&game));
  for (int i = 0; i < 2; i++) {
    edit_begin(&game);
    game.map.sectors[0].lightlevel += 8;
    edit_commit(&game, 7);
  }
  assert(world_changed(&game) && undo_edit(&game) && !world_changed(&game));
  assert(redo_edit(&game) && world_changed(&game));
  // Saving in the middle of a merged edit leaves a step back to the saved state.
  edit_begin(&game);
  game.map.sectors[0].lightlevel += 8;
  edit_commit(&game, 7);
  mark_saved(&game);
  edit_begin(&game);
  game.map.sectors[0].lightlevel += 8;
  edit_commit(&game, 7);
  assert(world_changed(&game) && undo_edit(&game) && !world_changed(&game));
  finish(&game);
}

static void test_gathering(void) {
  game_t game = {0};
  room(&game, 0, 0, 256, 256);
  game.player = (player_t){.x = 128, .y = 128, .sector = -1};
  int light = game.map.sectors[0].lightlevel;
  game.inventory.fullness = 3;
  for (int keep = 0; keep < 2; keep++) {
    assert(begin_play(&game));
    game.inventory.selected = 1;
    game.map.sectors[0].lightlevel = 3;
    game.inventory.fullness = 2;   // Hunger alone is not worth a question.
    assert(!play_gathered(&game));
    game.inventory.apples = 3;
    assert(play_gathered(&game));
    end_play(&game, keep);
    assert(game.inventory.apples == (keep ? 3 : 0) && game.map.sectors[0].lightlevel == light && !game.playing);
  }
  assert(undo_edit(&game) && !game.inventory.apples && game.map.num_sectors == 1);
  finish(&game);
}

int main(void) {
  test_rooms();
  test_doors();
  test_delete();
  test_history();
  test_play();
  test_aim();
  test_saved();
  test_gathering();
  puts("edit_tools_test: passed");
  return 0;
}
