#include <mapview/game_script.h>
#include <assert.h>
#include <editor/resident.h>

static void proximity_tests(void) {
  mapthing_t things[] = {{.x=64}, {.x=100}};
  mapsector_t rooms[] = {{.ceilingheight=128}, {.ceilingheight=128}};
  mapvertex_t vertices[] = {{80,-16}, {80,16}};
  mapsidedef_t sides[] = {{.sector=0}, {.sector=1}};
  maplinedef_t line = {.start=0, .end=1, .sidenum={0, UINT16_MAX}};
  resident_t far = {.index=1}, near = {.index=0, .next=&far};
  game_t game = {.player={.angle=180, .z=48}, .residents=&near,
    .map={.things=things, .num_things=2, .sectors=rooms, .num_sectors=2,
          .vertices=vertices, .sidedefs=sides, .linedefs=&line, .num_linedefs=1}};
  assert(nearby_resident(&game) == &near);
  things[0].x = -20;
  assert(!nearby_resident(&game)); // wall blocks the farther resident
  line.sidenum[1] = 1;
  assert(nearby_resident(&game) == &far);
  things[0].x = 64;
  things[0].y = 24;
  assert(nearby_resident(&game) == &far);
  things[0].y = 0;
  assert(nearby_resident(&game) == &near);
  things[0].x = -20;
  rooms[1].floorheight = 64;
  assert(!nearby_resident(&game));
  rooms[1].floorheight = 0;
  things[1].x = 129;
  assert(!nearby_resident(&game));
  things[1].x = 32;
  things[1].y = 60;
  assert(!nearby_resident(&game));
  things[1].y = 0;
  things[1].sector_index = -1;
  assert(!nearby_resident(&game));
  puts("Doom Ed resident proximity: OK");
}

#define COMPILE(text) game_script_compile(text, sizeof(text) - 1)

static void rejected(map_data_t *map, const char *code) {
  game_script_t *script = game_script_compile(code, strlen(code));
  assert(script);
  assert(!game_script_enter_sector(script, map, 0));
  assert(map->sectors[0].lightlevel == 144 && map->sectors[1].lightlevel == 240);
  game_script_free(script);
}

static void dialog_tests(const char *path) {
  char source[4096], error[128];
  FILE *file = fopen(path, "rb");
  assert(file);
  size_t size = fread(source, 1, sizeof(source), file);
  assert(feof(file) && !ferror(file));
  fclose(file);
  game_script_t *script = dialog_compile(source, size, error, sizeof(error));
  assert(script && !*error);
  dialog_page_t page = {0};
  assert(!dialog_step(script, 1, &page, NULL));
  assert(dialog_step(script, 0, &page, NULL) && page.count == 3);
  assert(strstr(page.text, "Миша") && !strcmp(page.answers[1], "Тебе помочь?"));
  assert(!dialog_step(script, 4, &page, NULL));
  assert(dialog_step(script, 2, &page, NULL) && page.count == 2);
  assert(dialog_step(script, 2, &page, NULL) && !page.count && strstr(page.text, "скамейку"));
  assert(!dialog_step(script, 1, &page, NULL));
  assert(dialog_step(script, 0, &page, NULL) && strstr(page.text, "снова"));
  assert(dialog_step(script, 1, &page, NULL) && !page.count && strstr(page.text, "площадь"));
  game_script_free(script);

  assert(!dialog_compile("x =", 3, error, sizeof(error)) && *error);
  assert(!dialog_compile("return", 6, error, sizeof(error)) && strstr(error, "talk"));
  const char *valid = "function talk(i) return '🌱','1','2','3','4' end";
  script = dialog_compile(valid, strlen(valid), NULL, 0);
  assert(script && dialog_step(script, 0, &page, NULL) && page.count == 4);
  assert(!strcmp(page.text, "🌱") && !strcmp(page.answers[3], "4"));
  game_script_free(script);

  const char *bad[] = {
    "function talk(i) return end",
    "function talk(i) return 'text', '1','2','3','4','5' end",
    "function talk(i) return 'text', 1 end",
    "function talk(i) return 'text', '' end",
    "function talk(i) return 'x\\0y' end",
    "function talk(i) return '\\255' end",
    "function talk(i) local s='x' for j=1,9 do s=s..s end return s end",
    "function talk(i) local s='x' for j=1,7 do s=s..s end return 'ok',s end",
    "function talk(i) while true do end end",
    "function talk(i) if set_sector_light then return 'unexpected access' end end"
  };
  for (size_t i = 0; i < ARRAY_LEN(bad); i++) {
    script = dialog_compile(bad[i], strlen(bad[i]), NULL, 0);
    assert(script && !dialog_step(script, 0, &page, NULL));
    assert(!strcmp(page.text, "🌱") && page.count == 4);
    game_script_free(script);
  }
  puts("Doom Ed Lua dialogue: OK");
}

int main(int argc, char **argv) {
  mapsector_t sectors[2] = {{.lightlevel = 80}, {.lightlevel = 120}};
  map_data_t map = {.sectors = sectors, .num_sectors = 2};
  game_script_t *script = game_script_load(argc > 1 ? argv[1] : "apps/doom-ed/scripts/room.lua");
  assert(script);
  assert(!game_script_enter_sector(script, &map, -1));
  assert(!game_script_enter_sector(script, &map, 2));
  assert(game_script_enter_sector(script, &map, 0));
  assert(sectors[0].lightlevel == 240 && sectors[1].lightlevel == 120);
  assert(game_script_enter_sector(script, &map, 1));
  assert(game_script_enter_sector(script, &map, 0));
  assert(sectors[0].lightlevel == 144 && sectors[1].lightlevel == 240);
  game_script_free(script);

  assert(!COMPILE("function missing() end"));
  assert(!COMPILE("function enter_sector("));
  assert(!COMPILE("\033Lua"));
  assert(!COMPILE("while true do end"));
  assert(!COMPILE("set_sector_light(-1, 0)"));
  assert(!COMPILE("local x='x' for i=1,20 do x=x..x end function enter_sector() end"));
  rejected(&map, "function enter_sector(i) set_sector_light(1, 255) end");
  rejected(&map, "function enter_sector(i) set_sector_light(i, 256) end");
  rejected(&map, "function enter_sector(i) set_sector_light(i, 2.5) end");
  rejected(&map, "function enter_sector(i) set_sector_light(i, 0) while true do end end");
  rejected(&map, "function enter_sector(i) local x='x' for j=1,20 do x=x..x end end");
  rejected(&map, "function enter_sector(i) if not (os or io or package or debug or require "
                 "or load or dofile or loadfile or pcall) then missing() end end");
  puts("Doom Ed Lua sector events: OK");
  proximity_tests();
  dialog_tests(argc > 2 ? argv[2] : "apps/doom-ed/scripts/resident.lua");
  return 0;
}
