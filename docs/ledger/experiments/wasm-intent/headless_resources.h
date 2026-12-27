#pragma once
#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>
#include <lua.h>
const char *headless_lookup(const char *path,size_t *len);
char *headless_copy(const char *path,size_t *len);
bool headless_exists(const char *path);
bool headless_plugins(lua_State *l,const char *dir);
void headless_lua_base(lua_State *l,bool resource_loader);
void headless_lua_require(lua_State *l);
extern uint64_t headless_seed;
extern int64_t headless_utc;
