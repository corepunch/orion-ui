#include <assert.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <unistd.h>
#endif

#include <editor/resident.h>
#include <mapview/world_file.h>

static const char profile[] = "Hexen";
static char source[] =
  "function talk(choice)\n"
  "  if choice == 0 then return 'Привет!', 'Продолжить' end\n"
  "  return 'До встречи!'\n"
  "end\n";

static game_t original, loaded;
static mapvertex_t vertices[] = {{-128, -64}, {-128, 64}, {128, 64}, {128, -64}};
static maplinedef_t lines[] = {
  {.start = 0, .end = 1, .flags = 1, .special = 80, .args = {2, 4}, .sidenum = {0, UINT16_MAX}},
  {.start = 1, .end = 2, .flags = 1, .sidenum = {0, UINT16_MAX}},
  {.start = 2, .end = 3, .flags = 1, .sidenum = {0, UINT16_MAX}},
  {.start = 3, .end = 0, .flags = 1, .sidenum = {0, UINT16_MAX}},
};
static mapsidedef_t sides[] = {
  {.textureoffset = -16, .rowoffset = 8, .midtexture = {'S','T','A','R','T','A','N','3'}, .sector = 0},
};
static mapsector_t sectors[] = {
  {.floorheight = -16, .ceilingheight = 144, .floorpic = {'F','L','O','O','R','4','_','8'},
   .ceilingpic = "CEIL3_5",
   .lightlevel = 176, .special = 9, .tag = 11},
};
static mapthing_t things[] = {
  {.x = -32, .y = 24, .angle = 90, .type = 1, .options = 7, .sector_index = 0},
  {.tid = 73, .x = 48, .y = -4, .height = 8, .angle = 270, .type = 3004,
   .options = 5, .special = 13, .args = {3, 5, 7, 9, 11}, .sector_index = 0},
};
static resident_t resident = {.index = 1, .source = source};

static void check_roundtrip(void) {
  const map_data_t *map = &loaded.map;
  assert(map->format == MAP_FORMAT_HEXEN);
  assert(map->num_vertices == 4 && map->num_linedefs == 4 && map->num_sidedefs == 1);
  assert(map->num_sectors == 1 && map->num_things == 2);
  for (int i = 0; i < 4; i++) {
    assert(map->vertices[i].x == vertices[i].x && map->vertices[i].y == vertices[i].y);
    assert(map->linedefs[i].start == lines[i].start && map->linedefs[i].end == lines[i].end);
    assert(map->linedefs[i].flags == 1 && map->linedefs[i].sidenum[0] == 0);
    assert(map->linedefs[i].sidenum[1] == UINT16_MAX);
  }
  assert(map->linedefs[0].special == 80 && map->linedefs[0].args[1] == 4);
  assert(map->sidedefs[0].sector == 0 && map->sidedefs[0].textureoffset == -16);
  assert(memcmp(map->sidedefs[0].midtexture, "STARTAN3", sizeof(texname_t)) == 0);
  assert(map->sectors[0].floorheight == -16 && map->sectors[0].ceilingheight == 144);
  assert(map->sectors[0].lightlevel == 176 && map->sectors[0].tag == 11);
  assert(memcmp(map->sectors[0].floorpic, "FLOOR4_8", sizeof(texname_t)) == 0);

  assert(loaded.player.x == -32.5f && loaded.player.y == 24.25f && loaded.player.angle == 90);
  assert(loaded.player.vel_x == 0);
  assert(map->things[0].type == 1 && map->things[0].x == -32 && map->things[0].y == 24);
  assert(map->things[1].tid == 73 && map->things[1].x == 48 && map->things[1].y == -4);
  assert(map->things[1].height == 8 && map->things[1].special == 13 && map->things[1].args[4] == 11);
  assert(map->things[1].sector_index == -1);

  resident_t *saved = loaded.residents;
  assert(saved && !saved->next && saved->index == 1 && !saved->script);
  assert(strcmp(saved->source, source) == 0);
  char error[128];
  game_script_t *script = dialog_compile(saved->source, strlen(saved->source), error, sizeof(error));
  dialog_page_t page = {0};
  assert(script);
  assert(dialog_step(script, 0, &page, NULL) && page.count == 1);
  assert(strcmp(page.text, "Привет!") == 0 && strcmp(page.answers[0], "Продолжить") == 0);
  assert(dialog_step(script, 1, &page, NULL) && page.count == 0);
  assert(strcmp(page.text, "До встречи!") == 0);
  game_script_free(script);
}

static void clear_loaded(void) {
  free(loaded.inventory_source);
  free(loaded.residents->source);
  free(loaded.residents);
  free(loaded.map.vertices);
  free(loaded.map.linedefs);
  free(loaded.map.sidedefs);
  free(loaded.map.sectors);
  free(loaded.map.things);
  memset(&loaded, 0, sizeof(loaded));
}

static void check_planting(const char *path) {
  dialog_world_t world = {&loaded, 1};
  dialog_page_t page = {0};
  loaded.map.things[1].sector_index = 0;
  const char *bad[] = {
    "plant_tree('apple',32,-48); return 42",
    "plant_tree('apple',32,-48); return 'ok', false",
    "plant_tree('apple',32,-48); missing()",
    "plant_tree('apple',32,-48); plant_tree('cherry',32,48); return 'ok'",
    "plant_tree('pine',32,-48); return 'ok'",
    "plant_tree('apple',1.5,32); return 'ok'",
    "plant_tree('apple',257,32); return 'ok'",
  };
  char code[256];
  for (size_t i = 0; i < ARRAY_LEN(bad); i++) {
    snprintf(code, sizeof(code), "function talk(i) if i==0 then return 'hi','yes' end %s end", bad[i]);
    game_script_t *script = dialog_compile(code, strlen(code), NULL, 0);
    assert(script && dialog_step(script, 0, &page, &world));
    assert(!dialog_step(script, 1, &page, &world));
    assert(loaded.map.num_things == 2);
    game_script_free(script);
  }
  const char *opening = "function talk(i) plant_tree('apple',32,-48); return 'hi' end";
  game_script_t *script = dialog_compile(opening, strlen(opening), NULL, 0);
  assert(script && !dialog_step(script, 0, &page, &world) && loaded.map.num_things == 2);
  game_script_free(script);

  mapthing_t candidate;
  assert(!prepare_tree(&loaded, 1, THING_APPLE_TREE, 0, 0, &candidate));
  assert(!prepare_tree(&loaded, 1, THING_APPLE_TREE, 100, 0, &candidate));
  loaded.map.sectors[0].ceilingheight = 40;
  assert(!prepare_tree(&loaded, 1, THING_APPLE_TREE, 32, -48, &candidate));
  loaded.map.sectors[0].ceilingheight = 144;

  FILE *example = fopen("apps/doom-ed/scripts/orchard.lua", "rb");
  assert(example);
  char text[2048];
  size_t n = fread(text, 1, sizeof(text), example);
  assert(feof(example) && !ferror(example));
  fclose(example);
  script = dialog_compile(text, n, NULL, 0);
  assert(script && dialog_step(script, 0, &page, &world) && page.count == 3);
  assert(dialog_step(script, 1, &page, &world) && loaded.map.num_things == 3);
  assert(loaded.map.things[2].sector_index == 0);
  assert(dialog_step(script, 0, &page, &world));
  assert(dialog_step(script, 1, &page, &world) && loaded.map.num_things == 3);
  assert(dialog_step(script, 0, &page, &world));
  assert(dialog_step(script, 2, &page, &world) && loaded.map.num_things == 4);
  game_script_free(script);
  assert(world_save(path, profile, &loaded, NULL, 0));
  clear_loaded();
  assert(world_load(path, profile, &loaded, NULL, 0));
  assert(loaded.map.num_things == 4 && loaded.residents->index == 1);
  assert(loaded.map.things[2].type == THING_APPLE_TREE && loaded.map.things[2].x == 80 &&
         loaded.map.things[2].y == -52 && loaded.map.things[3].type == THING_CHERRY_TREE);
  puts("Doom Ed Lua planting and persistence: OK");
  assert(!loaded.inventory.apples && !loaded.inventory.pies);
  dialog_world_t tree = {&loaded, 2};
  game_script_t *baker = dialog_compile(text, n, NULL, 0);
  assert(baker && dialog_step(baker, 0, &page, &world));
  assert(dialog_step(baker, 3, &page, &world) && !loaded.inventory.pies);
  const char *invalid[] = {
    "harvest(3); return false",
    "harvest(3); missing()",
    "harvest(-1); return 'bad'",
    "harvest(3); exchange('apple',3,'pie',1); return 'ok', false",
    "exchange('apple',0,'pie',1); return 'bad'",
    "exchange('apple',1,'unknown',1); return 'bad'",
  };
  for (size_t i = 0; i < ARRAY_LEN(invalid); i++) {
    snprintf(code, sizeof(code), "function talk(i) if i==0 then return 'hi','yes' end %s end", invalid[i]);
    script = dialog_compile(code, strlen(code), NULL, 0);
    assert(script && dialog_step(script, 0, &page, &tree));
    assert(!dialog_step(script, 1, &page, &tree));
    assert(!loaded.inventory.apples && !loaded.inventory.pies);
    assert(loaded.map.things[2].type == THING_APPLE_TREE);
    game_script_free(script);
  }
  example = fopen("apps/doom-ed/scripts/harvest.lua", "rb");
  assert(example);
  n = fread(text, 1, sizeof(text), example);
  assert(feof(example) && !ferror(example));
  fclose(example);
  script = dialog_compile(text, n, NULL, 0);
  assert(script && dialog_step(script, 0, &page, &tree) && page.count == 1);
  assert(dialog_step(script, 1, &page, &tree));
  assert(loaded.inventory.apples == 3 && loaded.map.things[2].type == THING_PICKED_TREE);
  assert(world_save(path, profile, &loaded, NULL, 0));
  clear_loaded();
  assert(world_load(path, profile, &loaded, NULL, 0));
  assert(dialog_step(script, 0, &page, &tree) && !page.count);
  assert(loaded.inventory.apples == 3 && loaded.map.things[2].type == THING_PICKED_TREE);
  assert(dialog_step(baker, 0, &page, &world) && strstr(page.answers[2], "3/3"));
  assert(dialog_step(baker, 3, &page, &world));
  assert(!loaded.inventory.apples && loaded.inventory.pies == 1);
  assert(dialog_step(baker, 0, &page, &world) && dialog_step(baker, 3, &page, &world));
  assert(!loaded.inventory.apples && loaded.inventory.pies == 1);
  game_script_free(script);
  game_script_free(baker);
  puts("Doom Ed harvest, inventory and pie exchange: OK");
}

static void check_food(const char *path) {
  FILE *example = fopen("apps/doom-ed/scripts/inventory.lua", "rb");
  assert(example);
  char text[1024], message[128];
  size_t n = fread(text, 1, sizeof(text) - 1, example);
  assert(feof(example) && !ferror(example));
  fclose(example);
  text[n] = 0;
  loaded.inventory_source = malloc(n + 1);
  assert(loaded.inventory_source);
  memcpy(loaded.inventory_source, text, n + 1);
  loaded.inventory = (inventory_t){.apples=2, .pies=1, .selected=1};
  assert(world_save(path, profile, &loaded, NULL, 0));
  clear_loaded();
  assert(world_load(path, profile, &loaded, NULL, 0));
  assert(loaded.inventory_source && !strcmp(loaded.inventory_source, text));
  game_script_t *script = inventory_compile(loaded.inventory_source, n, NULL, 0);
  inventory_t *bag = &loaded.inventory;
  assert(script && bag->selected == 1);
  assert(inventory_use(script, bag, message, sizeof(message)));
  assert(bag->pies == 0 && bag->apples == 2 && bag->fullness == 6);
  assert(!inventory_use(script, bag, message, sizeof(message)));
  bag->selected = 0;
  assert(inventory_use(script, bag, message, sizeof(message)));
  assert(bag->apples == 1 && bag->fullness == 8);
  assert(world_save(path, profile, &loaded, NULL, 0));
  clear_loaded();
  assert(world_load(path, profile, &loaded, NULL, 0));
  assert(bag->selected == 0 && bag->apples == 1 && !bag->pies && bag->fullness == 8);
  bag->fullness = 10;
  assert(inventory_use(script, bag, message, sizeof(message)) && bag->apples == 1);
  bag->fullness = 9;
  assert(inventory_use(script, bag, message, sizeof(message)) && !bag->apples && bag->fullness == 10);
  game_script_free(script);
  bag->apples = 1;
  bag->fullness = 0;
  const char *invalid[] = {
    "return 11,'bad'", "return 1.5,'bad'", "return 6,false", "return 6,''",
    "return -1,'bad'", "return 1,'ok',2", "return exchange('apple',1,'pie',1)",
    "while true do end"
  };
  for (size_t i = 0; i < ARRAY_LEN(invalid); i++) {
    snprintf(text, sizeof(text), "function use(item, fullness) %s end", invalid[i]);
    script = inventory_compile(text, strlen(text), NULL, 0);
    assert(script && !inventory_use(script, bag, message, sizeof(message)));
    assert(bag->apples == 1 && bag->fullness == 0);
    game_script_free(script);
  }
  const char *custom = "function use(item, fullness) return item_count(item)+3, 'custom' end";
  script = inventory_compile(custom, strlen(custom), NULL, 0);
  assert(script && inventory_use(script, bag, message, sizeof(message)));
  assert(!bag->apples && bag->fullness == 4 && !strcmp(message, "custom"));
  game_script_free(script);
  puts("Doom Ed inventory Lua, slots, fullness and persistence: OK");
}

static void check_time(const char *path) {
  const char *invalid[] = {"hunger_seconds=-1", "regrow_seconds=0.5", "regrow_seconds=86401"};
  char text[128];
  for (size_t i = 0; i < ARRAY_LEN(invalid); ++i) {
    snprintf(text, sizeof(text), "%s; function use() return 1,'ok' end", invalid[i]);
    assert(!inventory_compile(text, strlen(text), NULL, 0));
  }
  assert(world_save(path, profile, &original, NULL, 0));
  assert(world_load(path, profile, &loaded, NULL, 0));
  loaded.map.things[1].type = THING_PICKED_TREE;
  loaded.inventory.fullness = 6;
  const char rules[] = "hunger_seconds=3; regrow_seconds=8; function use() return 1,'ok' end";
  loaded.inventory_source = malloc(sizeof(rules));
  assert(loaded.inventory_source);
  memcpy(loaded.inventory_source, rules, sizeof(rules));
  game_script_t *script = inventory_compile(rules, sizeof(rules)-1, NULL, 0);
  assert(script);
  loaded.item_script = script;
  refresh_growth(&loaded);
  advance_world_time(&loaded, 3250);
  loaded.talking = true;
  advance_world_time(&loaded, 50000);
  loaded.talking = false;
  assert(loaded.inventory.fullness == 5 && loaded.hunger_elapsed_ms == 250);
  assert(growth_remaining(&loaded, loaded.residents) == 4750);
  for (int i = 0; i < 2; ++i) {
    assert(world_save(path, profile, &loaded, NULL, 0));
    clear_loaded();
    assert(world_load(path, profile, &loaded, NULL, 0));
    assert(loaded.hunger_elapsed_ms == (i ? 0 : 250));
    loaded.item_script = script;
    refresh_growth(&loaded);
    assert(loaded.growth_wait_ms == 4750);
    loaded.hunger_elapsed_ms = 0;
  }
  const char pause[] = "hunger_seconds=0; regrow_seconds=0; function use() return 1,'ok' end";
  loaded.item_script = inventory_compile(pause, sizeof(pause)-1, NULL, 0);
  assert(loaded.item_script);
  refresh_growth(&loaded);
  advance_world_time(&loaded, 100000);
  assert(loaded.inventory.fullness == 5);
  game_script_free(loaded.item_script);
  loaded.item_script = script;
  resident_t second = {.index=0, .next=loaded.residents};
  loaded.residents = &second;
  loaded.map.things[0].type = THING_PICKED_TREE;
  refresh_growth(&loaded);
  advance_world_time(&loaded, 4749);
  assert(loaded.map.things[1].type == THING_PICKED_TREE);
  advance_world_time(&loaded, 1);
  assert(loaded.map.things[1].type == THING_APPLE_TREE);
  assert(loaded.map.things[0].type == THING_PICKED_TREE && loaded.growth_wait_ms == 3250);
  advance_world_time(&loaded, 30000);
  assert(loaded.map.things[0].type == THING_APPLE_TREE && !loaded.growth_wait_ms);
  assert(!loaded.inventory.fullness && !loaded.inventory.apples);
  loaded.residents = second.next;
  game_script_free(script);
  clear_loaded();
  puts("Doom Ed hunger, staggered harvests, pauses and timer persistence: OK");
}

static void reject_world(const char *path, const char *profile_id) {
  char error[128] = {0};
  assert(!world_load(path, profile_id, &loaded, error, sizeof(error)) && *error);
  assert(!loaded.map.vertices && !loaded.map.linedefs && !loaded.map.sidedefs &&
         !loaded.map.sectors && !loaded.map.things && !loaded.residents);
}

static void write_world_bytes(const char *path, const uint8_t *bytes, size_t count) {
  FILE *file = fopen(path, "wb");
  assert(file);
  assert(fwrite(bytes, 1, count, file) == count);
  assert(fclose(file) == 0);
}

static void check_malformed(const char *path) {
  reject_world(path, "Doom II");
  uint8_t bytes[1024];
  FILE *file = fopen(path, "rb");
  assert(file);
  size_t size = fread(bytes, 1, sizeof(bytes), file);
  assert(feof(file) && !ferror(file) && size > 4);
  assert(fclose(file) == 0);

  write_world_bytes(path, bytes, size - 1);
  reject_world(path, profile);
  bytes[size - 1] ^= 0x80;
  write_world_bytes(path, bytes, size);
  reject_world(path, profile);

  // Recompute the checksum after corrupting the first linedef's vertex reference.
  enum { HEADER_BYTES = 36, VERTEX_BYTES = 4 };
  assert(bytes[8] >= 1 && bytes[8] <= 4);
  size_t inventory_bytes = bytes[8] >= 2 ? 4 : 0;
  if (bytes[8] >= 3) {
    size_t off = HEADER_BYTES + strlen(profile) + inventory_bytes;
    inventory_bytes += 4 + bytes[off] + 256 * bytes[off + 1];
  }
  if (bytes[8] >= 4) inventory_bytes += 4;
  size_t first_line = HEADER_BYTES + strlen(profile) + inventory_bytes + original.map.num_vertices * VERTEX_BYTES;
  bytes[first_line] = bytes[first_line + 1] = UINT8_MAX;
  uint32_t checksum = UINT32_C(2166136261);
  for (size_t i = 0; i < size - 4; i++) checksum = (checksum ^ bytes[i]) * UINT32_C(16777619);
  for (int i = 0; i < 4; i++) bytes[size - 4 + i] = checksum >> (8 * i);
  write_world_bytes(path, bytes, size);
  reject_world(path, profile);
}

int main(void) {
#ifdef _WIN32
  char directory[MAX_PATH], path[MAX_PATH];
  DWORD length = GetTempPathA(MAX_PATH, directory);
  assert(length > 0 && length < MAX_PATH);
  assert(GetTempFileNameA(directory, "orw", 0, path));
#else
  char path[] = "/tmp/doom-ed-world-XXXXXX";
  int fd = mkstemp(path);
  assert(fd >= 0);
  assert(close(fd) == 0);
#endif

  original.map.format = MAP_FORMAT_HEXEN;
  original.map.vertices = vertices;
  original.map.num_vertices = 4;
  original.map.linedefs = lines;
  original.map.num_linedefs = 4;
  original.map.sidedefs = sides;
  original.map.num_sidedefs = 1;
  original.map.sectors = sectors;
  original.map.num_sectors = 1;
  original.map.things = things;
  original.map.num_things = 2;
  original.player = (player_t){.x = -32.5f, .y = 24.25f, .angle = 90, .vel_x = 25};
  original.residents = &resident;

  char error[128] = {0};
  assert(world_save(path, profile, &original, error, sizeof(error)));
  char saved_profile[32];
  assert(world_profile(path, saved_profile, sizeof(saved_profile)));
  assert(strcmp(saved_profile, profile) == 0);
  assert(world_load(path, profile, &loaded, error, sizeof(error)));
  check_roundtrip();
  check_planting(path);
  clear_loaded();
  check_malformed(path);
  assert(world_save(path, profile, &original, error, sizeof(error)));
  assert(world_load(path, profile, &loaded, error, sizeof(error)));
  check_food(path);
  clear_loaded();
  check_malformed(path);
  check_time(path);
  check_malformed(path);
  assert(world_save(path, profile, &original, error, sizeof(error)));
  check_malformed(path);
  assert(remove(path) == 0);
  puts("Doom Ed world files: OK");
  return 0;
}
