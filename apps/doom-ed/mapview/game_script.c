#include <mapview/game_script.h>

#ifdef DOOM_ED_LUA
#include <lua.h>
#include <lauxlib.h>

enum { HEAP_LIMIT = 256 * 1024, INSTRUCTION_LIMIT = 20000 };

struct game_script_s {
  lua_State *state;
  size_t used;
  int sector, light;
  bool dialog;
  int choices;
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

// No Lua libraries are opened. Resolve the callback inside the protected call
// so initialization can fail safely even at the heap limit.
static int initialize(lua_State *L) {
  void *context;
  lua_getallocf(L, &context);
  game_script_t *script = context;
  const char *entry = script->dialog ? "talk" : "enter_sector";
  if (!script->dialog) lua_register(L, "set_sector_light", set_sector_light);
  lua_call(L, 0, 0);
  lua_getglobal(L, entry);
  if (!lua_isfunction(L, -1)) return luaL_error(L, "missing function %s", entry);
  return 1;
}

static game_script_t *compile(const char *source, size_t length, bool dialog,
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
  script->dialog = dialog;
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
    if (luaL_loadbufferx(L, source, length, dialog ? "dialog" : "room", "t") == LUA_OK &&
        lua_pcall(L, 1, 1, 0) == LUA_OK) return script;
  }
  if (error && cap) {
    const char *message = L && lua_type(L, -1) == LUA_TSTRING ? lua_tostring(L, -1) : "Lua initialization failed";
    snprintf(error, cap, "%s", message);
  }
  game_script_free(script);
  return NULL;
}

game_script_t *game_script_compile(const char *source, size_t length) {
  return compile(source, length, false, NULL, 0);
}

game_script_t *dialog_compile(const char *source, size_t length, char *error, size_t cap) {
  if (error && cap) error[0] = 0;
  return compile(source, length, true, error, cap);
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

bool dialog_step(game_script_t *script, int choice, dialog_page_t *page) {
  if (!script || !script->dialog || !page || choice < 0 || choice > script->choices) return false;
  lua_State *L = script->state;
  lua_sethook(L, stop_event, LUA_MASKCOUNT, INSTRUCTION_LIMIT);
  lua_pushvalue(L, 1);
  lua_pushinteger(L, choice);
  bool ok = lua_pcall(L, 1, LUA_MULTRET, 0) == LUA_OK;
  dialog_page_t next = {.count = lua_gettop(L) - 2};
  ok = ok && next.count >= 0 && next.count <= 4 && dialog_string(L, 2, next.text, sizeof(next.text));
  for (int i = 0; ok && i < next.count; i++)
    ok = dialog_string(L, 3 + i, next.answers[i], sizeof(next.answers[i]));
  lua_settop(L, 1);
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
  if (!script || script->dialog || !map || !map->sectors || index < 0 || index >= map->num_sectors) return false;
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
