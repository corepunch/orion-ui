#include "headless_resources.h"
#include <lauxlib.h>
#include <lualib.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <time.h>
#include "headless_resources_data.h"
uint64_t headless_seed=UINT64_C(0x9e3779b97f4a7c15);
int64_t headless_utc=0;
time_t __wrap_time(time_t *p){time_t t=(time_t)headless_utc;if(p)*p=t;return t;}
clock_t __wrap_clock(void){return 0;} // Per-job Wasmtime fuel+epoch owns execution budget.
static bool normalize(const char *path,char out[512]){
  if(!path||path[0]!='/'||strlen(path)>=512)return false;
  size_t end=0;out[end++]='/';out[end]=0;
  for(const char *p=path+1;*p;){while(*p=='/')p++;const char *q=p;while(*q&&*q!='/')q++;size_t n=q-p;
    if(!n)break;if(n==1&&p[0]=='.'){p=q;continue;}
    if(n==2&&p[0]=='.'&&p[1]=='.'){if(end<=1)return false;while(end>1&&out[end-1]!='/')end--;if(end>1)end--;out[end]=0;p=q;continue;}
    if(end>1)out[end++]='/';if(end+n>=512)return false;memcpy(out+end,p,n);end+=n;out[end]=0;p=q;
  }return true;
}
const char *headless_lookup(const char *path,size_t *len){char key[512];if(!normalize(path,key))return NULL;
#ifdef LEDGER_HEADLESS_TEST_DROP_RULE
 if(!strcmp(key,"/ledger/share/configurations/nz-2026/rules.lua"))return NULL;
#endif
 for(size_t i=0;i<sizeof(resources)/sizeof(resources[0]);i++)if(!strcmp(key,resources[i].name)){if(len)*len=resources[i].len;return (const char*)resources[i].data;}return NULL;}
char *headless_copy(const char *path,size_t *len){size_t n;const char *p=headless_lookup(path,&n);if(!p)return NULL;char *b=malloc(n+1);if(b){memcpy(b,p,n);b[n]=0;if(len)*len=n;}return b;}
bool headless_exists(const char *path){char key[512];if(!normalize(path,key))return false;size_t n=strlen(key);for(size_t i=0;i<sizeof(resources)/sizeof(resources[0]);i++)if(!strncmp(key,resources[i].name,n)&&(resources[i].name[n]==0||resources[i].name[n]=='/'))return true;return false;}
static int load_resource(lua_State *l,const char *path){size_t n;const char *raw=headless_lookup(path,&n);char name[514]="@",key[512];if(!raw||!normalize(path,key))return LUA_ERRFILE;snprintf(name,sizeof(name),"@%s",key);return luaL_loadbufferx(l,raw,n,name,"t");}
static int l_loadfile(lua_State *l){const char *p=luaL_checkstring(l,1);if(lua_gettop(l)!=1)return luaL_error(l,"Only an explicit pinned resource name is permitted");int rc=load_resource(l,p);if(rc==LUA_OK)return 1;if(rc!=LUA_ERRFILE)lua_pop(l,1);lua_pushnil(l);lua_pushliteral(l,"Pinned resource unavailable");return 2;}
static int l_debug_source(lua_State *l){if(lua_gettop(l)!=2||luaL_checkinteger(l,1)!=1||strcmp(luaL_checkstring(l,2),"S"))return luaL_error(l,"Only pinned source metadata is available");lua_Debug a;if(!lua_getstack(l,1,&a)||!lua_getinfo(l,"S",&a)||!a.source||a.source[0]!='@'||!headless_lookup(a.source+1,NULL))return luaL_error(l,"Unpinned source");lua_newtable(l);lua_pushstring(l,a.source);lua_setfield(l,-2,"source");return 1;}
static void openlib(lua_State *l,const char *name,lua_CFunction fn){luaL_requiref(l,name,fn,1);lua_pop(l,1);}
void headless_lua_base(lua_State *l,bool resource_loader){openlib(l,"_G",luaopen_base);openlib(l,LUA_COLIBNAME,luaopen_coroutine);openlib(l,LUA_TABLIBNAME,luaopen_table);openlib(l,LUA_STRLIBNAME,luaopen_string);openlib(l,LUA_MATHLIBNAME,luaopen_math);openlib(l,LUA_UTF8LIBNAME,luaopen_utf8);const char* drop[]={"dofile","loadfile","load","collectgarbage","print",NULL};for(int i=0;drop[i];i++){lua_pushnil(l);lua_setglobal(l,drop[i]);}lua_getglobal(l,"string");lua_pushnil(l);lua_setfield(l,-2,"dump");lua_pop(l,1);lua_getglobal(l,"math");lua_pushnil(l);lua_setfield(l,-2,"random");lua_pushnil(l);lua_setfield(l,-2,"randomseed");lua_pop(l,1);if(resource_loader){lua_pushcfunction(l,l_loadfile);lua_setglobal(l,"loadfile");lua_newtable(l);lua_pushcfunction(l,l_debug_source);lua_setfield(l,-2,"getinfo");lua_setglobal(l,"debug");}}
extern int luaopen_orion(lua_State *L);
static int l_require(lua_State *l){const char *name=luaL_checkstring(l,1);if(strlen(name)>=256)return luaL_error(l,"Invalid module");luaL_getsubtable(l,LUA_REGISTRYINDEX,LUA_LOADED_TABLE);lua_getfield(l,-1,name);if(lua_toboolean(l,-1))return 1;lua_pop(l,1);if(!strcmp(name,"orion")){luaopen_orion(l);}else{char p[512]="/orion/lua/";size_t n=strlen(p);for(const char *s=name;*s;s++){char c=*s;if(c=='.')c='/';else if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'))return luaL_error(l,"Invalid module");p[n++]=c;}memcpy(p+n,".lua",5);if(load_resource(l,p)!=LUA_OK)return luaL_error(l,"Pinned module unavailable");lua_call(l,0,1);}lua_pushvalue(l,-1);lua_setfield(l,-3,name);return 1;}
void headless_lua_require(lua_State *l){lua_pushcfunction(l,l_require);lua_setglobal(l,"require");}
bool headless_plugins(lua_State *l,const char *dir){char key[512];if(!normalize(dir,key))return false;size_t n=strlen(key);bool any=false;unsigned count=0;bool standard=!strcmp(key,"/ledger/share/stdplugs");static const char *names[]={"10-automation.lua","20-documents.lua","30-invoices.lua","35-settlement-review.lua"};for(size_t i=0;i<sizeof(resources)/sizeof(resources[0]);i++){const char *p=resources[i].name;if(strncmp(key,p,n)||p[n]!='/')continue;const char *rel=p+n+1;size_t len=strlen(rel);if(strchr(rel,'/')||len<4||strcmp(rel+len-4,".lua"))continue;if(standard&&(count>=sizeof(names)/sizeof(names[0])||strcmp(rel,names[count])))return false;count++;any=true;if(load_resource(l,p)!=LUA_OK||lua_pcall(l,0,0,0)!=LUA_OK)return false;}return any&&(!standard||count==sizeof(names)/sizeof(names[0]));}
