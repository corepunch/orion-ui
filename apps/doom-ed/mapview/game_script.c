#include <mapview/game_script.h>

#ifdef DOOM_ED_LUA
#include <lua.h>
#include <lauxlib.h>

enum { HEAP_LIMIT = 256 * 1024, INSTRUCTION_LIMIT = 20000 };

typedef enum { ROOM, DIALOGUE, INVENTORY } script_kind_t;

struct game_script_s {
  lua_State *state;
  size_t used;
  int sector, light;
  script_kind_t kind;
  int choices;
  const dialog_world_t *world;
  mapthing_t pending;
  inventory_t inventory;
  world_intervals_t intervals;
  bool fruit, picked, attempted;
};

static void *script_alloc(void *context, void *ptr, size_t old, size_t size) {
  game_script_t *script = context;
  if (!ptr) old = 0; // For new allocations Lua passes a type tag.
  size_t remaining = script->used - old;
  if (size > HEAP_LIMIT - remaining) return NULL;
  if (!size) {
    free(ptr);
    script->used = remaining;
    return NULL;
  }
  void *next = realloc(ptr, size);
  if (next) script->used = remaining + size;
  return next;
}

static void stop_event(lua_State *L, lua_Debug *debug) {
  (void)debug;
  luaL_error(L, "instruction limit exceeded");
}

static int set_sector_light(lua_State *L) {
  void *context;
  lua_getallocf(L, &context);
  game_script_t *script = context;
  if (script->sector < 0 || !lua_isinteger(L, 1) || lua_tointeger(L, 1) != script->sector)
    return luaL_error(L, "expected the entered sector");
  lua_Integer level = lua_tointeger(L, 2);
  if (!lua_isinteger(L, 2) || level < 0 || level > 255)
    return luaL_error(L, "expected integer light level 0..255");
  script->light = (int)level;
  return 0;
}

static int plant_tree(lua_State *L) {
  void *context;
  lua_getallocf(L, &context);
  game_script_t *script = context;
  if (!script->world || script->attempted) return luaL_error(L, "plant_tree is available once per player reply");
  if (lua_gettop(L) != 3 || lua_type(L, 1) != LUA_TSTRING ||
      !lua_isinteger(L, 2) || !lua_isinteger(L, 3))
    return luaL_error(L, "expected plant_tree(species, dx, dy)");
  size_t len;
  const char *name = lua_tolstring(L, 1, &len);
  int type = len == 5 && !memcmp(name, "apple", 5) ? THING_APPLE_TREE :
             len == 6 && !memcmp(name, "cherry", 6) ? THING_CHERRY_TREE : 0;
  if (!type) return luaL_error(L, "expected apple or cherry");
  lua_Integer dx = lua_tointeger(L, 2), dy = lua_tointeger(L, 3);
  if (dx < -256 || dx > 256 || dy < -256 || dy > 256)
    return luaL_error(L, "tree offsets must be within -256..256");
  const dialog_world_t *world = script->world;
  script->attempted = true; // Bound native map queries even on failed placements.
  bool ok = prepare_tree(world->game, world->speaker, type, (int)dx, (int)dy, &script->pending);
  lua_pushboolean(L, ok);
  return 1;
}

static game_script_t *dialog_context(lua_State *L) {
  void *context;
  lua_getallocf(L, &context);
  return context;
}

static uint16_t *item(lua_State *L, int index) {
  inventory_t *bag = &dialog_context(L)->inventory;
  size_t n;
  const char *name = luaL_checklstring(L, index, &n);
  if (n == 5 && !memcmp(name, "apple", n)) return &bag->apples;
  if (n == 3 && !memcmp(name, "pie", n)) return &bag->pies;
  luaL_error(L, "expected apple or pie");
  return NULL;
}

static int amount(lua_State *L, int index) {
  lua_Integer value = lua_tointeger(L, index);
  if (!lua_isinteger(L, index) || value <= 0 || value > UINT16_MAX)
    return luaL_error(L, "expected a quantity in 1..65535");
  return (int)value;
}

static int item_count(lua_State *L) {
  lua_pushinteger(L, *item(L, 1));
  return 1;
}

static int has_fruit(lua_State *L) {
  game_script_t *s = dialog_context(L);
  lua_pushboolean(L, s->fruit && !s->picked);
  return 1;
}

static int harvest(lua_State *L) {
  game_script_t *s = dialog_context(L);
  if (!s->world || lua_gettop(L) != 1) return luaL_error(L, "use harvest(count) in a reply");
  int count = amount(L, 1);
  bool ok = s->fruit && !s->picked && count <= UINT16_MAX - s->inventory.apples;
  if (ok) {
    s->inventory.apples += count;
    s->picked = true;
  }
  lua_pushboolean(L, ok);
  return 1;
}

static int exchange(lua_State *L) {
  if (!dialog_context(L)->world || lua_gettop(L) != 4)
    return luaL_error(L, "use exchange(item, cost, reward, quantity) in a reply");
  uint16_t *from = item(L, 1), *to = item(L, 3);
  int cost = amount(L, 2), reward = amount(L, 4);
  bool ok = from != to && *from >= cost && reward <= UINT16_MAX - *to;
  if (ok) {
    *from -= cost;
    *to += reward;
  }
  lua_pushboolean(L, ok);
  return 1;
}

// Read settings once inside the protected Lua call. Older worlds omit both globals.
static const world_intervals_t defaults = {60000, 120000};

world_intervals_t inventory_intervals(const game_script_t *script) {
  return script ? script->intervals : defaults;
}

static uint32_t interval_ms(lua_State *L, const char *name, uint32_t fallback) {
  lua_getglobal(L, name);
  if (!lua_isnil(L, -1)) {
    lua_Integer seconds = lua_tointeger(L, -1);
    if (!lua_isinteger(L, -1) || seconds < 0 || seconds > MAX_INTERVAL_SECONDS)
      luaL_error(L, "%s must be an integer from 0 to %d", name, MAX_INTERVAL_SECONDS);
    fallback = (uint32_t)seconds * 1000;
  }
  lua_pop(L, 1);
  return fallback;
}

// No Lua libraries are opened. Resolve the callback inside the protected call
// so initialization can fail safely even at the heap limit.
static int initialize(lua_State *L) {
  void *context;
  lua_getallocf(L, &context);
  game_script_t *script = context;
  const char *entry = script->kind == DIALOGUE ? "talk" : script->kind == INVENTORY ? "use" : "enter_sector";
  if (script->kind == DIALOGUE) {
    lua_register(L, "plant_tree", plant_tree);
    lua_register(L, "item_count", item_count);
    lua_register(L, "has_fruit", has_fruit);
    lua_register(L, "harvest", harvest);
    lua_register(L, "exchange", exchange);
  } else if (script->kind == INVENTORY) {
    lua_register(L, "item_count", item_count);
  } else lua_register(L, "set_sector_light", set_sector_light);
  lua_call(L, 0, 0);
  lua_getglobal(L, entry);
  if (!lua_isfunction(L, -1)) return luaL_error(L, "missing function %s", entry);
  // Intern both item names inside the protected initialization call.
  if (script->kind == INVENTORY) {
    script->intervals.hunger_ms = interval_ms(L, "hunger_seconds", defaults.hunger_ms);
    script->intervals.regrow_ms = interval_ms(L, "regrow_seconds", defaults.regrow_ms);
    lua_pushliteral(L, "apple");
    lua_pushliteral(L, "pie");
    return 3;
  }
  return 1;
}

static game_script_t *compile(const char *source, size_t length, script_kind_t kind,
                              char *error, size_t cap) {
  if (!source || !length || length > GAME_SCRIPT_MAX_BYTES) {
    if (error && cap) snprintf(error, cap, "Expected 1..%d bytes of Lua source", GAME_SCRIPT_MAX_BYTES);
    return NULL;
  }
  game_script_t *script = calloc(1, sizeof(*script));
  if (!script) {
    if (error && cap) snprintf(error, cap, "Out of memory");
    return NULL;
  }
  script->kind = kind;
  script->sector = -1;
#if LUA_VERSION_NUM >= 505
  lua_State *L = lua_newstate(script_alloc, script, luaL_makeseed(NULL));
#else
  lua_State *L = lua_newstate(script_alloc, script);
#endif
  script->state = L;
  if (L) {
    lua_pushcfunction(L, initialize);
    lua_sethook(L, stop_event, LUA_MASKCOUNT, INSTRUCTION_LIMIT);
    if (luaL_loadbufferx(L, source, length, kind == DIALOGUE ? "dialog" : kind == INVENTORY ? "inventory" : "room", "t") == LUA_OK &&
        lua_pcall(L, 1, kind == INVENTORY ? 3 : 1, 0) == LUA_OK) return script;
  }
  if (error && cap) {
    const char *message = L && lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "Lua initialization failed";
    snprintf(error, cap, "%s", message);
  }
  game_script_free(script);
  return NULL;
}

game_script_t *game_script_compile(const char *source, size_t length) {
  return compile(source, length, ROOM, NULL, 0);
}

game_script_t *dialog_compile(const char *source, size_t length, char *error, size_t cap) {
  if (error && cap) error[0] = 0;
  return compile(source, length, DIALOGUE, error, cap);
}

static bool dialog_string(lua_State *L, int pos, char *dst, size_t cap) {
  if (lua_type(L, pos) != LUA_TSTRING) return false;
  size_t size;
  const unsigned char *text = (const unsigned char *)lua_tolstring(L, pos, &size);
  if (!size || size >= cap || memchr(text, 0, size)) return false;
  // Reject malformed UTF-8 rather than splitting a character in a UI buffer.
  for (size_t i = 0; i < size;) {
    unsigned c = text[i++];
    if (c < 0x80) continue;
    if (c < 0xc2 || c > 0xf4) return false;
    size_t tail = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
    if (size - i < tail) return false;
    if ((c == 0xe0 && text[i] < 0xa0) || (c == 0xed && text[i] >= 0xa0) ||
        (c == 0xf0 && text[i] < 0x90) || (c == 0xf4 && text[i] >= 0x90)) return false;
    while (tail--) if ((text[i++] & 0xc0) != 0x80) return false;
  }
  memcpy(dst, text, size + 1);
  return true;
}

game_script_t *inventory_compile(const char *source, size_t length, char *error, size_t cap) {
  return compile(source, length, INVENTORY, error, cap);
}

bool inventory_use(game_script_t *script, inventory_t *bag, char *message, size_t cap) {
  if (!script || script->kind != INVENTORY || !bag || bag->selected > 1 || !message || !cap) return false;
  uint16_t *stack = bag->selected ? &bag->pies : &bag->apples;
  if (!*stack) return false;
  lua_State *L = script->state;
  script->inventory = *bag;
  lua_sethook(L, stop_event, LUA_MASKCOUNT, INSTRUCTION_LIMIT);
  lua_pushvalue(L, 1);
  lua_pushvalue(L, bag->selected ? 3 : 2);
  lua_pushinteger(L, bag->fullness);
  bool ok = lua_pcall(L, 2, LUA_MULTRET, 0) == LUA_OK && lua_gettop(L) == 5 && lua_isinteger(L, 4);
  lua_Integer gain = ok ? lua_tointeger(L, 4) : -1;
  ok = ok && gain >= 0 && gain <= 10 && dialog_string(L, 5, message, cap);
  lua_settop(L, 3);
  if (ok && gain && bag->fullness < 10) {
    --*stack;
    bag->fullness = MIN(10, bag->fullness + gain);
  }
  return ok;
}

bool dialog_step(game_script_t *script, int choice, dialog_page_t *page, const dialog_world_t *world) {
  if (!script || script->kind != DIALOGUE || !page || choice < 0 || choice > script->choices) return false;
  lua_State *L = script->state;
  lua_sethook(L, stop_event, LUA_MASKCOUNT, INSTRUCTION_LIMIT);
  lua_pushvalue(L, 1);
  lua_pushinteger(L, choice);
  game_t *game = world ? world->game : NULL;
  script->inventory = game ? game->inventory : (inventory_t){0};
  script->fruit = !world || (game && world->speaker >= 0 && world->speaker < game->map.num_things &&
                  game->map.things[world->speaker].type == THING_APPLE_TREE);
  script->picked = script->attempted = false;
  script->world = choice && game ? world : NULL;
  script->pending.type = 0;
  bool ok = lua_pcall(L, 1, LUA_MULTRET, 0) == LUA_OK;
  script->world = NULL;
  dialog_page_t next = {.count = lua_gettop(L) - 2};
  ok = ok && next.count >= 0 && next.count <= 4 && dialog_string(L, 2, next.text, sizeof(next.text));
  for (int i = 0; ok && i < next.count; i++)
    ok = dialog_string(L, 3 + i, next.answers[i], sizeof(next.answers[i]));
  lua_settop(L, 1);
  // Publish only after Lua and every returned string have passed validation.
  if (ok && script->pending.type)
    ok = add_thing(&world->game->map, script->pending) != UINT16_MAX;
  if (ok && game && choice) {
    game->inventory = script->inventory;
    if (script->picked) game->map.things[world->speaker].type = THING_PICKED_TREE;
  }
  script->choices = ok ? next.count : 0;
  if (ok) *page = next;
  return ok;
}

game_script_t *game_script_load(const char *path) {
  FILE *file = path ? fopen(path, "rb") : NULL;
  if (!file) return NULL;
  char source[GAME_SCRIPT_MAX_BYTES + 1];
  size_t length = fread(source, 1, sizeof(source), file);
  bool ok = !ferror(file);
  fclose(file);
  return ok ? game_script_compile(source, length) : NULL;
}

bool game_script_enter_sector(game_script_t *script, map_data_t *map, int index) {
  if (!script || script->kind != ROOM || !map || !map->sectors || index < 0 || index >= map->num_sectors) return false;
  lua_State *L = script->state;
  script->sector = index;
  script->light = -1;
  lua_sethook(L, stop_event, LUA_MASKCOUNT, INSTRUCTION_LIMIT);
  lua_pushvalue(L, 1);
  lua_pushinteger(L, index);
  bool ok = lua_pcall(L, 1, 0, 0) == LUA_OK;
  script->sector = -1;
  if (!ok) lua_pop(L, 1);
  else if (script->light >= 0) map->sectors[index].lightlevel = script->light;
  return ok;
}

void game_script_free(game_script_t *script) {
  if (!script) return;
  if (script->state) lua_close(script->state);
  free(script);
}
#endif
