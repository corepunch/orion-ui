// The existing OData v3 adapter owns metadata, paging, GUIDs and catalog semantics.
// One private curl handle and Lua state per import, disjoint from Appwrite sessions.
#include "one_c_odata.h"
#include "cloud_native.h"
#ifdef LEDGER_NATIVE_APPWRITE
#include <curl/curl.h>
#include <lua.h>
#include <lualib.h>
#include <lauxlib.h>
#include <time.h>
#ifdef LEDGER_FIXTURE_1C_TLS
// Only the fixture-check executable sets a local CA; shipping clients always use system trust.
static const char *oc_fixture_ca;
#endif
typedef struct {CURL *curl;const char *user,*pass;char base[1200];time_t deadline;} oc_connection;
typedef struct {char *data;size_t len,capacity,limit;} oc_buffer;
static size_t oc_receive(char *p,size_t w,size_t n,void *arg){
  oc_buffer *b=arg;if(w && n>SIZE_MAX/w)return 0;size_t z=w*n;
  if(z>b->limit-b->len)return 0;
  if(z+b->len>b->capacity){size_t cap=(z+b->len)*2;if(cap>b->limit)cap=b->limit;
    char *ptr=realloc(b->data,cap);if(!ptr)return 0;b->data=ptr;b->capacity=cap;}
  if(z)memcpy(b->data+b->len,p,z);b->len+=z;return z;
}
static time_t oc_now(void){struct timespec t;return clock_gettime(CLOCK_MONOTONIC,&t)==0?t.tv_sec:0;}
static int oc_scope(lua_State *L){
  oc_connection *c=lua_touserdata(L,lua_upvalueindex(1));const char *base=luaL_checkstring(L,1);
  if(c->base[0] || strncmp(base,"https://",8) || strlen(base)>=sizeof(c->base))return luaL_error(L,"Invalid 1C service.");
  snprintf(c->base,sizeof(c->base),"%s",base);return 0;
}
static int oc_get(lua_State *L){
  oc_connection *c=lua_touserdata(L,lua_upvalueindex(1));const char *url=luaL_checkstring(L,1),*accept=luaL_checkstring(L,2);
  lua_Integer limit=luaL_checkinteger(L,3);size_t base=strlen(c->base);
  if(!base || strncmp(c->base,url,base) || url[base]!='/' || strchr(url,'\n') || strchr(url,'\r') ||
     (strcmp(accept,"application/json") && strcmp(accept,"application/xml")) || limit<1 || limit>16*1024*1024)
    return luaL_error(L,"1C request outside the chosen catalog service.");
  time_t seconds=c->deadline-oc_now();if(seconds<1)return luaL_error(L,"1C read timed out.");
  CURL *h=c->curl;curl_easy_reset(h);
  struct curl_slist *headers=curl_slist_append(NULL,!strcmp(accept,"application/xml")?"Accept: application/xml":"Accept: application/json");
  bool ok=headers!=NULL;oc_buffer b={.limit=(size_t)limit};long status=0;
#define OC_OPT(name,value) do{if(curl_easy_setopt(h,name,value)!=CURLE_OK)ok=false;}while(0)
  OC_OPT(CURLOPT_URL,url);OC_OPT(CURLOPT_HTTPHEADER,headers);OC_OPT(CURLOPT_HTTPGET,1L);
  OC_OPT(CURLOPT_FOLLOWLOCATION,0L);OC_OPT(CURLOPT_PROXY,"");OC_OPT(CURLOPT_SSL_VERIFYPEER,1L);OC_OPT(CURLOPT_SSL_VERIFYHOST,2L);
#ifdef LEDGER_FIXTURE_1C_TLS
  if(oc_fixture_ca)OC_OPT(CURLOPT_CAINFO,oc_fixture_ca);
#endif
  OC_OPT(CURLOPT_NETRC,CURL_NETRC_IGNORED);OC_OPT(CURLOPT_USERNAME,c->user);OC_OPT(CURLOPT_PASSWORD,c->pass);OC_OPT(CURLOPT_HTTPAUTH,(long)CURLAUTH_BASIC);
  OC_OPT(CURLOPT_NOSIGNAL,1L);OC_OPT(CURLOPT_CONNECTTIMEOUT,6L);OC_OPT(CURLOPT_TIMEOUT,(long)(seconds<25?seconds:25));
  OC_OPT(CURLOPT_WRITEFUNCTION,oc_receive);OC_OPT(CURLOPT_WRITEDATA,&b);
#undef OC_OPT
  if(ok)ok=curl_easy_perform(h)==CURLE_OK && curl_easy_getinfo(h,CURLINFO_RESPONSE_CODE,&status)==CURLE_OK;
  curl_easy_reset(h);curl_slist_free_all(headers);
  if(!ok){free(b.data);return luaL_error(L,"1C HTTPS read failed. No records imported.");}
  lua_pushlstring(L,b.data?b.data:"",b.len);free(b.data);lua_pushinteger(L,status);return 2;
}
bool ledger_odata_catalogs(const char *share,const char *url,const char *user,const char *pass,char **xml,size_t *n,int *count,char *error,size_t cap){
  *xml=NULL;*n=0;*count=0;snprintf(error,cap,"Could not read the configured 1C catalogs. No data was imported.");
  if(!*url || !*user || !*pass || (getenv("SSLKEYLOGFILE") && *getenv("SSLKEYLOGFILE")))return false;
  oc_connection c={.curl=curl_easy_init(),.user=user,.pass=pass,.deadline=oc_now()+120};lua_State *L=luaL_newstate();bool ok=false;
  if(!c.curl || !L)goto done;
  luaL_openlibs(L);char path[2048];
  const char *json[]={"%s/../orion/lua/orion/json.lua","%s/../../../share/lua/orion/json.lua"};
  bool found=false;for(int i=0;i<2;i++){snprintf(path,sizeof(path),json[i],share);if(luaL_loadfile(L,path)==LUA_OK){found=true;break;}lua_pop(L,1);}
  if(!found || lua_pcall(L,0,1,0)!=LUA_OK)goto done;lua_setglobal(L,"json");
  snprintf(path,sizeof(path),"%s/stdplugs/one_c/unf_odata.lua",share);if(luaL_dofile(L,path)!=LUA_OK)goto done;lua_setglobal(L,"adapter");
  lua_pushlightuserdata(L,&c);lua_pushcclosure(L,oc_get,1);lua_setglobal(L,"get");
  lua_pushlightuserdata(L,&c);lua_pushcclosure(L,oc_scope,1);lua_setglobal(L,"scope");
  static const char script[]="local url=...;scope(adapter.endpoint(url));local records=adapter.connect({endpoint=url},get,json):catalogs();return adapter.stage(records),#records";
  if(luaL_loadstring(L,script)!=LUA_OK)goto done;lua_pushstring(L,url);if(lua_pcall(L,1,2,0)!=LUA_OK)goto done;
  const char *bytes=lua_tolstring(L,-2,n);if(!bytes || !*n || *n>32*1024*1024 || !(*xml=malloc(*n)))goto done;
  memcpy(*xml,bytes,*n);*count=(int)lua_tointeger(L,-1);ok=true;
done:
  if(L)lua_close(L);if(c.curl)curl_easy_cleanup(c.curl);return ok;
}
#else
bool ledger_odata_catalogs(const char *share,const char *url,const char *user,const char *pass,char **xml,size_t *n,int *count,char *error,size_t cap){
  (void)share;(void)url;(void)user;(void)pass;*xml=NULL;*n=0;*count=0;
  snprintf(error,cap,"Native 1C HTTPS is unavailable on this platform. Import an exchange or staged file instead.");return false;
}
#endif
