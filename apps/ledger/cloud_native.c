// Fixed-origin Ledger transport. No JSON numbers pass through double unless the
// native schema declares them doubles. No subprocess, on-disk cookies or server key.
#include "cloud_native.h"
#include "account_archive_writer.h"
#ifdef LEDGER_NATIVE_APPWRITE
#include <curl/curl.h>
#include <libxml/tree.h>
#include <libxml/parser.h>
#include <lua.h>
#include <lualib.h>
#include <lauxlib.h>
#include <stdint.h>
#include <time.h>
#include <platform/platform.h>
#ifdef __APPLE__
#include <CommonCrypto/CommonDigest.h>
#include <stdlib.h>
#else
#include <openssl/evp.h>
#ifdef _WIN32
#include <openssl/rand.h>
#else
#include <sys/random.h>
#endif
#endif

#define AW_ORIGIN "https://fra.cloud.appwrite.io/v1"
#define AW_MAX (192u * 1024u * 1024u)
typedef struct { char *bytes; size_t len, cap; } aw_buffer;
static struct { lua_State *lua; CURL *curl; int module; time_t deadline; bool authenticated; char project_id[37]; } ledger_aw;
static time_t aw_now(void){struct timespec t;return clock_gettime(CLOCK_MONOTONIC,&t)==0?t.tv_sec:0;}
static void aw_budget(unsigned seconds){ledger_aw.deadline=aw_now()+(time_t)seconds;}
static void aw_wipe(void *out,size_t n){volatile unsigned char *p=out;while(n--)*p++=0;}
static size_t aw_receive(char *p,size_t width,size_t count,void *ctx){
  aw_buffer *b=ctx;size_t n=width*count;
  if((width && n/width!=count) || n>1048576u-b->len)return 0;
  if(b->len+n+1>b->cap){size_t cap=(b->len+n+1)*2;char *mem=realloc(b->bytes,cap);if(!mem)return 0;b->bytes=mem;b->cap=cap;}
  memcpy(b->bytes+b->len,p,n);b->len+=n;b->bytes[b->len]=0;return n;
}
#ifdef LEDGER_NATIVE_APPWRITE_TEST_TRANSPORT
// Test-only injection; production builds expose no configurable transport.
extern int ledger_native_appwrite_test_http(lua_State *L);
#endif
static int aw_http(lua_State *L){
#ifdef LEDGER_NATIVE_APPWRITE_TEST_TRANSPORT
  return ledger_native_appwrite_test_http(L);
#else
  const char *method=luaL_checkstring(L,1),*path=luaL_checkstring(L,2);
  if((strcmp(method,"GET")&&strcmp(method,"POST")&&strcmp(method,"DELETE")) ||
     path[0]!='/' || strchr(path,'\r') || strchr(path,'\n'))return luaL_error(L,"Invalid cloud request.");
  size_t pathlen=strlen(path);if(pathlen>16384)return luaL_error(L,"Query too large.");
  char *url=malloc(sizeof(AW_ORIGIN)+pathlen);if(!url)return luaL_error(L,"Out of memory.");
  strcpy(url,AW_ORIGIN);strcat(url,path);
  size_t n=0;const char *payload=lua_isnoneornil(L,3)?NULL:luaL_checklstring(L,3,&n);
  time_t remaining=ledger_aw.deadline-aw_now();
  if(remaining<1){free(url);return luaL_error(L,"Operation timed out. Reopen to check its last committed revision.");}
  CURL *c=ledger_aw.curl;curl_easy_reset(c);struct curl_slist *hs=NULL;
  char project_header[sizeof("X-Appwrite-Project: ")+sizeof(ledger_aw.project_id)];
  snprintf(project_header,sizeof(project_header),"X-Appwrite-Project: %s",ledger_aw.project_id);
  const char *required[]={project_header,"Content-Type: application/json","Accept: application/json","Expect:"};
  bool ok=true;
  for(size_t i=0;i<sizeof(required)/sizeof(*required);i++){
    struct curl_slist *next=curl_slist_append(hs,required[i]);if(!next){ok=false;break;}hs=next;
  }
  aw_buffer b={0};long code=0;curl_off_t retry=0;
#define AW_OPT(name,value) do {if(curl_easy_setopt(c,name,value)!=CURLE_OK)ok=false;}while(0)
  AW_OPT(CURLOPT_URL,url);AW_OPT(CURLOPT_HTTPHEADER,hs);AW_OPT(CURLOPT_CUSTOMREQUEST,method);
  AW_OPT(CURLOPT_COOKIEFILE,"");AW_OPT(CURLOPT_PROXY,"");AW_OPT(CURLOPT_FOLLOWLOCATION,0L);
  AW_OPT(CURLOPT_SSL_VERIFYPEER,1L);AW_OPT(CURLOPT_SSL_VERIFYHOST,2L);AW_OPT(CURLOPT_NOSIGNAL,1L);
#ifdef _WIN32
  // The portable ZIP has no MSYS2 CA bundle. Trust the Windows root store.
  AW_OPT(CURLOPT_CAINFO,NULL);AW_OPT(CURLOPT_CAPATH,NULL);
  AW_OPT(CURLOPT_SSL_OPTIONS,(long)CURLSSLOPT_NATIVE_CA);
#endif
  AW_OPT(CURLOPT_CONNECTTIMEOUT,6L);AW_OPT(CURLOPT_TIMEOUT,(long)(remaining<25?remaining:25));AW_OPT(CURLOPT_WRITEFUNCTION,aw_receive);AW_OPT(CURLOPT_WRITEDATA,&b);
  if(payload){AW_OPT(CURLOPT_POSTFIELDS,payload);AW_OPT(CURLOPT_POSTFIELDSIZE_LARGE,(curl_off_t)n);}
  if(ok)ok=curl_easy_perform(c)==CURLE_OK && curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&code)==CURLE_OK;
#if LIBCURL_VERSION_NUM >= 0x074200
  if(ok)curl_easy_getinfo(c,CURLINFO_RETRY_AFTER,&retry);
#endif
#undef AW_OPT
  curl_easy_reset(c);free(url);curl_slist_free_all(hs);
  if(!ok){if(b.bytes){aw_wipe(b.bytes,b.len);free(b.bytes);}return luaL_error(L,"Appwrite connection failed. No local copy was substituted.");}
  lua_pushinteger(L,code);lua_pushlstring(L,b.bytes?b.bytes:"",b.len);lua_pushinteger(L,retry);
  if(b.bytes){aw_wipe(b.bytes,b.len);free(b.bytes);}return 3;
#endif
}
static int aw_sha(lua_State *L){size_t n;const char *p=luaL_checklstring(L,1,&n);unsigned char out[32];
#ifdef __APPLE__
  CC_SHA256(p,(CC_LONG)n,out);
#else
  unsigned int z=0;if(!EVP_Digest(p,n,out,&z,EVP_sha256(),NULL)||z!=32)return luaL_error(L,"Digest unavailable.");
#endif
  char text[65];for(int i=0;i<32;i++)snprintf(text+2*i,3,"%02x",out[i]);lua_pushstring(L,text);return 1;
}
// Incremental native SHA and exact binary chunk decoding. Lua never opens
// the selected output path; the C-owned writer is passed only as a callback.
static ledger_archive_hash_t **aw_hash_value(lua_State *L,int at){return luaL_checkudata(L,at,"ledger.archive.hash");}
static int aw_hash_gc(lua_State *L){ledger_archive_hash_t **h=aw_hash_value(L,1);ledger_archive_hash_close(*h);*h=NULL;return 0;}
static int aw_hash_begin(lua_State *L){
  ledger_archive_hash_t **h=lua_newuserdatauv(L,sizeof(*h),0);*h=ledger_archive_hash_open();
  if(luaL_newmetatable(L,"ledger.archive.hash")){lua_pushcfunction(L,aw_hash_gc);lua_setfield(L,-2,"__gc");}
  lua_setmetatable(L,-2);if(!*h)return luaL_error(L,"Archive digest unavailable.");return 1;
}
static int aw_hash_update(lua_State *L){
  ledger_archive_hash_t **h=aw_hash_value(L,1);size_t n;const char *bytes=luaL_checklstring(L,2,&n);
  if(!ledger_archive_hash_update(*h,bytes,n))return luaL_error(L,"Archive digest update failed.");
  return 0;
}
static int aw_hash_finish(lua_State *L){
  ledger_archive_hash_t **h=aw_hash_value(L,1);char hash[65];
  if(!ledger_archive_hash_finish(*h,hash))return luaL_error(L,"Archive digest completion failed.");
  ledger_archive_hash_close(*h);*h=NULL;lua_pushstring(L,hash);return 1;
}
static int aw_blob_decode(lua_State *L){
  size_t n,decoded=0;const char *text=luaL_checklstring(L,1,&n);lua_Integer size=luaL_checkinteger(L,2);
  unsigned char bytes[LEDGER_BLOB_BYTES];
  if(size<=0||size>LEDGER_BLOB_BYTES||!ledger_blob_decode(text,n,bytes,(size_t)size,&decoded)||decoded!=(size_t)size)
    return luaL_error(L,"Invalid retained source chunk.");
  lua_pushlstring(L,(const char*)bytes,decoded);return 1;
}
static bool aw_source_text(lua_State *L,int at,const char *field,char *out,size_t cap){
  lua_getfield(L,at,field);size_t n=0;const char *s=lua_type(L,-1)==LUA_TSTRING?lua_tolstring(L,-1,&n):NULL;
  bool ok=s&&n>0&&n<cap&&!memchr(s,0,n);if(ok){memcpy(out,s,n);out[n]=0;}lua_pop(L,1);return ok;
}
static bool aw_source_int(lua_State *L,int at,const char *field,int64_t *out){
  lua_getfield(L,at,field);bool ok=lua_isinteger(L,-1);if(ok)*out=lua_tointeger(L,-1);lua_pop(L,1);return ok;
}
static int aw_valid_date(lua_State *L){const char *v=luaL_checkstring(L,1);lua_pushboolean(L,ledger_valid_date(v));return 1;}
static int aw_supplier_source(lua_State *L){
  size_t n;const char *bytes=luaL_checklstring(L,1,&n);luaL_checktype(L,2,LUA_TTABLE);luaL_checktype(L,3,LUA_TTABLE);
  db_supplier_original_t a={0};db_revision_line_t line={0};
#define AW_SOURCE_FIELD(k) aw_source_text(L,2,#k,a.k,sizeof(a.k))
  bool ok=AW_SOURCE_FIELD(source_number)&&AW_SOURCE_FIELD(supplier_vat)&&AW_SOURCE_FIELD(buyer_vat)&&
    AW_SOURCE_FIELD(supplier_name)&&AW_SOURCE_FIELD(buyer_name)&&AW_SOURCE_FIELD(issue_date)&&AW_SOURCE_FIELD(due_date)&&AW_SOURCE_FIELD(item_name);
#undef AW_SOURCE_FIELD
  ok=ok&&aw_source_int(L,3,"quantity_milli",&line.quantity_milli)&&aw_source_int(L,3,"price_minor",&line.price_minor)&&
    aw_source_int(L,3,"amount_minor",&line.amount_minor)&&aw_source_int(L,3,"vat_minor",&line.vat_minor)&&aw_source_int(L,3,"total_minor",&line.total_minor);
  if(!ok||!ledger_supplier_portability_source_verify(&a,&line,bytes,n))return luaL_error(L,"Retained supplier source disagrees with exact native posting.");
  return 0;
}
static int aw_archive_append(lua_State *L){
  ledger_account_writer_t *w=lua_touserdata(L,lua_upvalueindex(1));size_t n;const char *line=luaL_checklstring(L,1,&n);
  luaL_checktype(L,2,LUA_TBOOLEAN);bool manifest=lua_toboolean(L,2);
  if((manifest&&(!n||!ledger_account_manifest_valid(L,line,n-1)))||!ledger_account_writer_append(w,line,n,manifest))
    return luaL_error(L,"Unable to write the selected account archive. No partial final file was published.");
  return 0;
}
static int aw_id(lua_State *L){unsigned char raw[16];
#ifdef __APPLE__
  arc4random_buf(raw,sizeof(raw));
#elif defined(_WIN32)
  if(RAND_bytes(raw,sizeof(raw))!=1)return luaL_error(L,"Random IDs unavailable.");
#else
  size_t i=0;while(i<sizeof(raw)){ssize_t n=getrandom(raw+i,sizeof(raw)-i,0);if(n<=0)return luaL_error(L,"Random IDs unavailable.");i+=(size_t)n;}
#endif
  char text[33];for(int j=0;j<16;j++)snprintf(text+2*j,3,"%02x",raw[j]);lua_pushstring(L,text);return 1;
}
static int aw_wait(lua_State *L){lua_Integer s=luaL_checkinteger(L,1);if(s<1||s>121||s>=ledger_aw.deadline-aw_now())return luaL_error(L,"Operation exceeded its retry budget; reopen before retrying.");axSleep((longTime_t)s*1000);return 0;}
static void aw_fields(lua_State *L,xmlNodePtr row){
  lua_newtable(L);
  for(xmlAttrPtr a=row->properties;a;a=a->next){xmlChar *v=xmlGetProp(row,a->name);lua_pushstring(L,v?(char*)v:"");lua_setfield(L,-2,(char*)a->name);xmlFree(v);}
}
static int aw_parse_xml(lua_State *L){
  size_t n;const char *p=luaL_checklstring(L,1,&n);
  if(!n||n>AW_MAX)return luaL_error(L,"Invalid book size.");
  xmlDocPtr d=xmlReadMemory(p,(int)n,NULL,NULL,XML_PARSE_NONET);xmlNodePtr root=d?xmlDocGetRootElement(d):NULL;
  if(!root||d->intSubset||d->extSubset||xmlStrcmp(root->name,BAD_CAST "ib")){if(d)xmlFreeDoc(d);return luaL_error(L,"Invalid infobase.");}
  aw_fields(L,root);lua_newtable(L);
  for(xmlNodePtr t=root->children;t;t=t->next)if(t->type==XML_ELEMENT_NODE){
    lua_getfield(L,-1,(char*)t->name);bool duplicate=!lua_isnil(L,-1);lua_pop(L,1);
    if(duplicate){xmlFreeDoc(d);return luaL_error(L,"Duplicate native table.");}
    lua_newtable(L);int i=0;
    for(xmlNodePtr r=t->children;r;r=r->next)if(r->type==XML_ELEMENT_NODE){
      aw_fields(L,r);
      for(xmlNodePtr f=r->children;f;f=f->next)if(f->type==XML_ELEMENT_NODE){xmlChar *v=xmlNodeGetContent(f);lua_pushstring(L,v?(char*)v:"");lua_setfield(L,-2,(char*)f->name);xmlFree(v);}
      lua_rawseti(L,-2,++i);
    }
    lua_setfield(L,-2,(char*)t->name);
  }
  xmlFreeDoc(d);return 2;
}
static bool aw_attrs(lua_State *L,int at,xmlNodePtr node){
  if(!node)return false;
  at=lua_absindex(L,at);lua_pushnil(L);
  while(lua_next(L,at)){
    const char *value=luaL_tolstring(L,-1,NULL);
    bool ok=xmlSetProp(node,BAD_CAST lua_tostring(L,-3),BAD_CAST value)!=NULL;
    lua_pop(L,2);if(!ok){lua_pop(L,1);return false;}
  }
  return true;
}
static int aw_make_xml(lua_State *L){
  luaL_checktype(L,1,LUA_TTABLE);luaL_checktype(L,2,LUA_TTABLE);
  xmlDocPtr d=xmlNewDoc(BAD_CAST "1.0");xmlNodePtr root=xmlNewNode(NULL,BAD_CAST "ib");
  if(!d||!root){if(d)xmlFreeDoc(d);if(root)xmlFreeNode(root);return luaL_error(L,"Out of memory.");}
  xmlDocSetRootElement(d,root);if(!aw_attrs(L,1,root))goto no_memory;
  lua_pushnil(L);while(lua_next(L,2)){
    xmlNodePtr t=xmlNewChild(root,NULL,BAD_CAST lua_tostring(L,-2),NULL);size_t n=lua_rawlen(L,-1);
    if(!t)goto no_memory;
    for(size_t i=1;i<=n;i++){lua_rawgeti(L,-1,(lua_Integer)i);xmlNodePtr r=xmlNewChild(t,NULL,BAD_CAST "row",NULL);
      if(!aw_attrs(L,-1,r))goto no_memory;
      lua_pop(L,1);
    }
    lua_pop(L,1);
  }
  xmlChar *p=NULL;int n=0;xmlDocDumpFormatMemoryEnc(d,&p,&n,"UTF-8",0);xmlFreeDoc(d);
  if(!p||n<1||(size_t)n>AW_MAX){xmlFree(p);return luaL_error(L,"Infobase snapshot too large.");}
  lua_pushlstring(L,(char*)p,(size_t)n);xmlFree(p);return 1;
no_memory:
  xmlFreeDoc(d);return luaL_error(L,"Unable to reconstruct cloud book; no data was saved.");
}
static bool aw_do(lua_State *L,int nargs,int results,char *err,size_t cap){
  if(lua_pcall(L,nargs,results,0)==LUA_OK)return true;
  const char *m=lua_tostring(L,-1);snprintf(err,cap,"%s",m?m:"Appwrite error.");lua_pop(L,1);return false;
}
static void aw_fn(const char *s){lua_rawgeti(ledger_aw.lua,LUA_REGISTRYINDEX,ledger_aw.module);lua_getfield(ledger_aw.lua,-1,s);lua_remove(ledger_aw.lua,-2);}
static bool aw_json(lua_State *L,const char *share,char *err,size_t cap){
  char path[2048];const char *patterns[]={"%s/../orion/lua/orion/json.lua","%s/../../../share/lua/orion/json.lua"};
  bool found=false;for(size_t i=0;i<2;i++){snprintf(path,sizeof(path),patterns[i],share);if(luaL_loadfile(L,path)==LUA_OK){found=true;break;}lua_pop(L,1);}
  if(!found || !aw_do(L,0,1,err,cap)){if(!found)snprintf(err,cap,"The Orion JSON codec is missing.");return false;}
  lua_setglobal(L,"json");return true;
}
static bool aw_load_module(lua_State *L,const char *share,bool inspect,char *err,size_t cap) {
  char path[2048];
  if(!aw_json(L,share,err,cap))return false;
  int n=snprintf(path,sizeof(path),"%s/appwrite_v5.lua",share);
  if(n<0 || (size_t)n>=sizeof(path) || luaL_loadfile(L,path)!=LUA_OK){
    snprintf(err,cap,"Appwrite storage module is missing.");return false;
  }
  lua_pushstring(L,share);
  lua_pushboolean(L,inspect);
  return aw_do(L,2,inspect?5:2,err,cap);
}

ledger_cloud_options_t ledger_cloud_native_options(const char *share) {
  ledger_cloud_options_t options={0};
  lua_State *L=share?luaL_newstate():NULL;
  if(!L)return options;
  luaL_openlibs(L);
  char error[128];
  if(aw_load_module(L,share,true,error,sizeof(error))){
    options.synthetic=lua_toboolean(L,-1);
    lua_pop(L,1);
    options.accounts=lua_toboolean(L,-4);
    options.signup=lua_toboolean(L,-3);
    if(lua_type(L,-2)==LUA_TSTRING && lua_type(L,-1)==LUA_TSTRING){
      size_t n,m;
      const char *profile=lua_tolstring(L,-2,&n),*name=lua_tolstring(L,-1,&m);
      if(n<sizeof(options.demo_profile) && strlen(profile)==n && m<sizeof(options.demo_name) && strlen(name)==m){
        memcpy(options.demo_profile,profile,n+1);
        memcpy(options.demo_name,name,m+1);
      }
    }
  }
  lua_close(L);
  return options;
}

static bool aw_begin(const char *share,char *err,size_t cap){
  const char *keylog=getenv("SSLKEYLOGFILE");if(keylog&&*keylog){snprintf(err,cap,"TLS key logging must be disabled.");return false;}
  ledger_aw.curl=curl_easy_init();ledger_aw.lua=luaL_newstate();lua_State *L=ledger_aw.lua;
  if(!L||!ledger_aw.curl){snprintf(err,cap,"Native cloud services unavailable.");return false;}
  luaL_openlibs(L);lua_newtable(L);
  const luaL_Reg regs[]={{"http",aw_http},{"sha",aw_sha},{"id",aw_id},{"wait",aw_wait},{"xmlParse",aw_parse_xml},{"xmlMake",aw_make_xml},
    {"hashBegin",aw_hash_begin},{"hashUpdate",aw_hash_update},{"hashFinish",aw_hash_finish},{"blobDecode",aw_blob_decode},{"supplierSource",aw_supplier_source},{"validDate",aw_valid_date},{NULL,NULL}};
  luaL_setfuncs(L,regs,0);lua_setglobal(L,"transport");
  if(!aw_load_module(L,share,false,err,cap))return false;
  size_t project_len;
  const char *project_id=lua_tolstring(L,-1,&project_len);
  if(!project_id || !project_len || project_len>=sizeof(ledger_aw.project_id)){
    snprintf(err,cap,"Invalid cloud service configuration.");return false;
  }
  memcpy(ledger_aw.project_id,project_id,project_len+1);
  lua_pop(L,1);
  ledger_aw.module=luaL_ref(L,LUA_REGISTRYINDEX);return true;
}
bool ledger_cloud_native_auth(const char *share,const char *email,const char *password,bool signup,char *err,size_t cap){
  if(ledger_aw.lua){snprintf(err,cap,"A different cloud session is already open.");return false;}
  aw_budget(70);if(!aw_begin(share,err,cap)){ledger_cloud_native_close();return false;}
  lua_State *L=ledger_aw.lua;aw_fn("auth");lua_pushstring(L,email);lua_pushstring(L,password);lua_pushboolean(L,signup);
  bool ok=aw_do(L,3,0,err,cap);
  if(!ok){ledger_cloud_native_close();return false;}
  ledger_aw.authenticated=true;lua_gc(L,LUA_GCCOLLECT);return true;
}
bool ledger_cloud_native_guest_auth(const char *share,const char *profile,char *err,size_t cap){
  if(ledger_aw.lua){snprintf(err,cap,"A different cloud session is already open.");return false;}
  aw_budget(70);if(!aw_begin(share,err,cap)){ledger_cloud_native_close();return false;}
  lua_State *L=ledger_aw.lua;aw_fn("guestAuth");lua_pushstring(L,profile);
  if(!aw_do(L,1,0,err,cap)){ledger_cloud_native_close();return false;}
  ledger_aw.authenticated=true;lua_gc(L,LUA_GCCOLLECT);return true;
}
bool ledger_cloud_native_login(const char *share,const char *config,const char *name,const char *email,
    const char *password,ledger_cloud_action_t action,void **xml,size_t *len,char *err,size_t cap){
  *xml=NULL;*len=0;
  if(action<LEDGER_BOOK_OPEN || action>LEDGER_BOOK_DEMO){snprintf(err,cap,"Unknown cloud book action.");return false;}
  if(action==LEDGER_BOOK_DEMO&&!ledger_aw.authenticated){snprintf(err,cap,"Open the reviewed cloud demo first.");return false;}
  if(!ledger_aw.authenticated && !ledger_cloud_native_auth(share,email,password,action==LEDGER_BOOK_SIGNUP_CREATE,err,cap))return false;
  aw_budget(300);lua_State *L=ledger_aw.lua;aw_fn("book");lua_pushstring(L,config);lua_pushstring(L,name);
  const char *modes[]={"open","create","signup","example","demo"};lua_pushstring(L,modes[action]);
  if(!aw_do(L,3,1,err,cap))return false;
  const char *data=lua_tolstring(L,-1,len);if(!data||!*len||!(*xml=malloc(*len))){snprintf(err,cap,"Invalid cloud response.");lua_pop(L,1);return false;}
  memcpy(*xml,data,*len);lua_pop(L,1);lua_gc(L,LUA_GCCOLLECT);return true;
}
bool ledger_cloud_native_save(const void *xml,size_t bytes,char *err,size_t cap){
  if(!ledger_aw.authenticated){snprintf(err,cap,"No cloud session.");return false;}lua_State *L=ledger_aw.lua;
  aw_budget(300);aw_fn("save");lua_pushlstring(L,xml,bytes);bool ok=aw_do(L,1,0,err,cap);lua_gc(L,LUA_GCCOLLECT);return ok;
}
bool ledger_cloud_native_owner(char *actor,size_t capacity){
  if(!actor || !capacity || !ledger_aw.authenticated)return false;
  char error[128]; lua_State *L=ledger_aw.lua; aw_fn("owner");
  if(!aw_do(L,0,1,error,sizeof(error)))return false;
  const char *id=lua_tostring(L,-1); bool ok=id && *id && snprintf(actor,capacity,"appwrite:%s",id)<(int)capacity;
  lua_pop(L,1); return ok;
}
bool ledger_cloud_native_example_available(const char *configuration){
  if(!ledger_aw.authenticated || ledger_aw.module<=0)return false;
  char error[128];lua_State *L=ledger_aw.lua;aw_fn("exampleAvailable");lua_pushstring(L,configuration);
  if(!aw_do(L,1,1,error,sizeof(error)))return false;
  bool available=lua_toboolean(L,-1);lua_pop(L,1);return available;
}
bool ledger_cloud_native_demo_active(void){
  if(!ledger_aw.authenticated || ledger_aw.module<=0)return false;
  char error[128];lua_State *L=ledger_aw.lua;aw_fn("demoActive");
  if(!aw_do(L,0,1,error,sizeof(error)))return false;
  bool active=lua_toboolean(L,-1);lua_pop(L,1);return active;
}
bool ledger_cloud_native_account_export_available(void){
  if(!ledger_aw.authenticated||ledger_aw.module<=0)return false;
  char error[128];lua_State *L=ledger_aw.lua;aw_fn("accountExportAvailable");
  if(!aw_do(L,0,1,error,sizeof(error)))return false;
  bool available=lua_isboolean(L,-1)&&lua_toboolean(L,-1);lua_pop(L,1);return available;
}
port_result_t ledger_cloud_native_export_account(const char *selected,char *err,size_t cap){
  if(!ledger_cloud_native_account_export_available()){snprintf(err,cap,"Committed account archive is unavailable in this build or session.");return PORT_REFUSED;}
  ledger_account_writer_t *w=ledger_account_writer_open(selected);
  if(!w){snprintf(err,cap,"Choose a new filename in the selected folder. No export was saved.");return PORT_REFUSED;}
  lua_State *L=ledger_aw.lua;aw_budget(300);aw_fn("exportAccount");
  lua_pushlightuserdata(L,w);lua_pushcclosure(L,aw_archive_append,1);
  port_result_t result=PORT_REFUSED;
  if(aw_do(L,1,1,err,cap)){
    const char *sha=lua_type(L,-1)==LUA_TSTRING?lua_tostring(L,-1):NULL;
    result=ledger_account_writer_finish(w,sha);lua_pop(L,1);
    if(result==PORT_PUBLISH_UNCONFIRMED)snprintf(err,cap,"A complete archive may have been published; directory durability was not confirmed. Verify the selected destination. Do not retry or overwrite automatically.");
    else if(result==PORT_REFUSED)snprintf(err,cap,"The account archive could not be published. Existing files are never overwritten.");
  }
  ledger_account_writer_close(w);lua_gc(L,LUA_GCCOLLECT);return result;
}
bool ledger_cloud_native_active(void){return ledger_aw.authenticated;}
void ledger_cloud_native_close(void){
  if(ledger_aw.lua){if(ledger_aw.module>0){char error[80];aw_budget(6);aw_fn("logout");aw_do(ledger_aw.lua,0,0,error,sizeof(error));}lua_close(ledger_aw.lua);}
  if(ledger_aw.curl)curl_easy_cleanup(ledger_aw.curl);
  memset(&ledger_aw,0,sizeof(ledger_aw));
}
bool ledger_cloud_native_account_deletion_available(void){
  if(!ledger_aw.authenticated || ledger_aw.module<=0)return false;
  char error[128];lua_State *L=ledger_aw.lua;aw_fn("accountDeletionAvailable");
  if(!aw_do(L,0,1,error,sizeof(error)))return false;
  bool available=lua_isboolean(L,-1)&&lua_toboolean(L,-1);lua_pop(L,1);return available;
}

static ledger_deletion_state_t aw_deletion_result(int args,char *detail,size_t capacity){
  char error[128];lua_State *L=ledger_aw.lua;
  if(!aw_do(L,args,2,error,sizeof(error)))return LEDGER_DELETION_UNCONFIRMED;
  const char *state=lua_tostring(L,-2);
  const char *value=lua_tostring(L,-1);
  ledger_deletion_state_t result=LEDGER_DELETION_UNCONFIRMED;
  if(state && !strcmp(state,"refused"))result=LEDGER_DELETION_REFUSED;
  else if(state && !strcmp(state,"reauth_failed"))result=LEDGER_DELETION_REAUTH_FAILED;
  else if(state && value && strlen(value)<capacity){
    if(!strcmp(state,"ready"))result=LEDGER_DELETION_READY;
    if(!strcmp(state,"pending"))result=LEDGER_DELETION_PENDING;
    if(result!=LEDGER_DELETION_UNCONFIRMED)snprintf(detail,capacity,"%s",value);
  }
  lua_pop(L,2);lua_gc(L,LUA_GCCOLLECT);return result;
}

ledger_deletion_state_t ledger_cloud_native_deletion_preview(bool status_only,char *detail,size_t capacity){
  if(!ledger_cloud_native_account_deletion_available())return LEDGER_DELETION_REFUSED;
  aw_budget(70);aw_fn("accountDeletionPreview");
  lua_pushboolean(ledger_aw.lua,status_only);
  return aw_deletion_result(1,detail,capacity);
}

ledger_deletion_state_t ledger_cloud_native_request_deletion(const char *password,char *detail,size_t capacity){
  if(!password || !*password || !ledger_cloud_native_account_deletion_available())return LEDGER_DELETION_REFUSED;
  CURL *fresh=curl_easy_init();
  if(!fresh)return LEDGER_DELETION_UNCONFIRMED;
  CURL *original=ledger_aw.curl;
  ledger_aw.curl=fresh;
  aw_budget(180);aw_fn("requestAccountDeletion");lua_pushstring(ledger_aw.lua,password);
  ledger_deletion_state_t result=aw_deletion_result(1,detail,capacity);
  ledger_aw.curl=original;
  curl_easy_cleanup(fresh);return result;
}
#endif
