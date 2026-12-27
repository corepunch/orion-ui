#include <stdint.h>
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
_Static_assert(sizeof(lua_Integer)==8,"Lua integer must be 64-bit");
_Static_assert(sizeof(lua_Number)==8,"Lua number must be 64-bit");
int64_t lua_integer_probe(int64_t value){
  lua_State *l=luaL_newstate();if(!l)return 0;
  if(luaL_loadstring(l,"return function(x) return x ~ 0 end")!=LUA_OK || lua_pcall(l,0,1,0)!=LUA_OK){lua_close(l);return 0;}
  lua_pushinteger(l,value);if(lua_pcall(l,1,1,0)!=LUA_OK||!lua_isinteger(l,-1)){lua_close(l);return 0;}
  int64_t out=lua_tointeger(l,-1);lua_close(l);return out;
}
int lua_error_probe(void){lua_State *l=luaL_newstate();if(!l)return 0;int x=luaL_loadstring(l,"return nil + 1");if(x==LUA_OK)x=lua_pcall(l,0,1,0);lua_close(l);return x;}
