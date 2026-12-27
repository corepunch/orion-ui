// Same-directory, private no-replace portability artifact. No editable local
// provider, implicit destination, subprocess or credential material.
#include "account_archive_writer.h"
#ifdef LEDGER_NATIVE_APPWRITE
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <lua.h>
#include <lauxlib.h>
#ifdef __APPLE__
#include <CommonCrypto/CommonDigest.h>
#else
#include <openssl/evp.h>
#include <sys/random.h>
#endif

struct ledger_archive_hash {
#ifdef __APPLE__
  CC_SHA256_CTX ctx;
#else
  EVP_MD_CTX *ctx;
#endif
  bool finished;
};
ledger_archive_hash_t *ledger_archive_hash_open(void){
  ledger_archive_hash_t *h=calloc(1,sizeof(*h));if(!h)return NULL;
#ifdef __APPLE__
  bool ok=CC_SHA256_Init(&h->ctx)==1;
#else
  h->ctx=EVP_MD_CTX_new();bool ok=h->ctx&&EVP_DigestInit_ex(h->ctx,EVP_sha256(),NULL)==1;
#endif
  if(!ok){ledger_archive_hash_close(h);return NULL;}return h;
}
bool ledger_archive_hash_update(ledger_archive_hash_t *h,const void *p,size_t n){
  if(!h||h->finished||n>LEDGER_ACCOUNT_ARCHIVE_BYTES)return false;
#ifdef __APPLE__
  return CC_SHA256_Update(&h->ctx,p,(CC_LONG)n)==1;
#else
  return EVP_DigestUpdate(h->ctx,p,n)==1;
#endif
}
bool ledger_archive_hash_finish(ledger_archive_hash_t *h,char text[65]){
  if(!h||h->finished||!text)return false;
  h->finished=true;unsigned char digest[32];bool ok;
#ifdef __APPLE__
  ok=CC_SHA256_Final(digest,&h->ctx)==1;
#else
  unsigned int n=0;ok=EVP_DigestFinal_ex(h->ctx,digest,&n)==1&&n==32;
#endif
  if(!ok)return false;
  for(int i=0;i<32;i++)snprintf(text+2*i,3,"%02x",digest[i]);
  return true;
}
void ledger_archive_hash_close(ledger_archive_hash_t *h){
  if(!h)return;
#ifndef __APPLE__
  EVP_MD_CTX_free(h->ctx);
#endif
  free(h);
}
static bool archive_random(unsigned char raw[8]){
#ifdef __APPLE__
  arc4random_buf(raw,8);return true;
#else
  size_t n=0;while(n<8){ssize_t k=getrandom(raw+n,8-n,0);if(k<0&&errno==EINTR)continue;if(k<=0)return false;n+=(size_t)k;}return true;
#endif
}
static bool archive_write_all(int fd,const char *p,size_t n){
  while(n){ssize_t k=write(fd,p,n);if(k<0&&errno==EINTR)continue;if(k<=0)return false;p+=k;n-=(size_t)k;}return true;
}
static bool archive_string_field(lua_State *L,const char *name,const char *expected){
  lua_getfield(L,-1,name);const char *v=lua_type(L,-1)==LUA_TSTRING?lua_tostring(L,-1):NULL;
  bool ok=v&&!strcmp(v,expected);lua_pop(L,1);return ok;
}
bool ledger_account_manifest_valid(lua_State *L,const char *data,size_t len){
  if(!L||!data||!len)return false;
  int depth=lua_gettop(L);bool ok=false;
  lua_getglobal(L,"json");if(!lua_istable(L,-1))goto done;
  lua_getfield(L,-1,"decode");lua_pushlstring(L,data,len);
  if(lua_pcall(L,1,1,0)!=LUA_OK||!lua_istable(L,-1))goto done;
  if(!archive_string_field(L,"type","manifest")||!archive_string_field(L,"format",LEDGER_ACCOUNT_ARCHIVE_FORMAT)||
     !archive_string_field(L,"scope","committed_cloud_books_only"))goto done;
  lua_getfield(L,-1,"book_count");bool count_ok=lua_isinteger(L,-1)&&lua_tointeger(L,-1)>=0&&lua_tointeger(L,-1)<=32;
  lua_Integer count=count_ok?lua_tointeger(L,-1):-1;lua_pop(L,1);if(!count_ok)goto done;
  lua_getfield(L,-1,"rows");bool rows_ok=lua_isinteger(L,-1)&&lua_tointeger(L,-1)>=0&&lua_tointeger(L,-1)<=100000;lua_pop(L,1);if(!rows_ok)goto done;
  lua_getfield(L,-1,"books");ok=lua_istable(L,-1)&&lua_rawlen(L,-1)==(size_t)count;
 done:lua_settop(L,depth);return ok;
}

struct ledger_account_writer {
  int directory,fd;char name[NAME_MAX+1],tmp[64];size_t bytes;
  bool created,manifest,failed,finished;ledger_archive_hash_t *hash;
};
static bool archive_sync_default(int directory,const char *name){(void)name;return fsync(directory)==0;}
#ifdef LEDGER_ACCOUNT_ARCHIVE_WRITER_TEST
static bool (*archive_sync_publish)(int,const char *)=archive_sync_default;
void ledger_account_writer_test_sync(bool (*sync_fn)(int,const char *)){archive_sync_publish=sync_fn?sync_fn:archive_sync_default;}
#else
#define archive_sync_publish archive_sync_default
#endif
ledger_account_writer_t *ledger_account_writer_open(const char *selected){
  if(!selected||selected[0]!='/'||strlen(selected)>=PATH_MAX)return NULL;
  char parent[PATH_MAX];const char *slash=strrchr(selected,'/'),*name=slash+1;size_t n=(size_t)(slash-selected);
  if(!*name||!strcmp(name,".")||!strcmp(name,"..")||strlen(name)>NAME_MAX)return NULL;
  if(n==0){parent[0]='/';parent[1]=0;}else{memcpy(parent,selected,n);parent[n]=0;}
  ledger_account_writer_t *w=calloc(1,sizeof(*w));if(!w)return NULL;
  w->directory=w->fd=-1;memcpy(w->name,name,strlen(name)+1);
  w->directory=open(parent,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);if(w->directory<0)goto fail;
  struct stat existing;if(fstatat(w->directory,name,&existing,AT_SYMLINK_NOFOLLOW)==0||errno!=ENOENT)goto fail;
  unsigned char random[8];strcpy(w->tmp,".ledger-account-export-");size_t off=strlen(w->tmp);
  if(!archive_random(random))goto fail;
  for(int i=0;i<8;i++)snprintf(w->tmp+off+2*i,3,"%02x",random[i]);
  strcat(w->tmp,".tmp");
  w->fd=openat(w->directory,w->tmp,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
  if(w->fd<0)goto fail;
  w->created=true;if(fchmod(w->fd,0600)!=0)goto fail;
  w->hash=ledger_archive_hash_open();if(!w->hash)goto fail;return w;
 fail:ledger_account_writer_close(w);return NULL;
}
bool ledger_account_writer_append(ledger_account_writer_t *w,const char *line,size_t length,bool manifest){
  if(!w||w->failed||w->finished)return false;
  if(w->manifest||!line||length<2||length>LEDGER_ACCOUNT_ARCHIVE_LINE||w->bytes>LEDGER_ACCOUNT_ARCHIVE_BYTES-length||
     line[length-1]!='\n'||memchr(line,'\n',length-1)||memchr(line,'\0',length)||
     !archive_write_all(w->fd,line,length)||!ledger_archive_hash_update(w->hash,line,length)){
    w->failed=true;return false;
  }
  w->bytes+=length;w->manifest=manifest;return true;
}
port_result_t ledger_account_writer_finish(ledger_account_writer_t *w,const char *expected){
  if(!w||w->finished||w->failed||!w->manifest||!expected||strlen(expected)!=64)return PORT_REFUSED;
  w->finished=true;
  for(int i=0;i<64;i++)if(!((expected[i]>='0'&&expected[i]<='9')||(expected[i]>='a'&&expected[i]<='f')))return PORT_REFUSED;
  char actual[65];if(!ledger_archive_hash_finish(w->hash,actual)||strcmp(actual,expected)||fsync(w->fd)!=0)return PORT_REFUSED;
  if(close(w->fd)!=0){w->fd=-1;return PORT_REFUSED;}w->fd=-1;
  // Atomic no-replace publication; the final name is never removed after
  // link succeeds, including durability uncertainty or external replacement.
  if(linkat(w->directory,w->tmp,w->directory,w->name,0)!=0)return PORT_REFUSED;
  return archive_sync_publish(w->directory,w->name)?PORT_COMPLETE:PORT_PUBLISH_UNCONFIRMED;
}
void ledger_account_writer_close(ledger_account_writer_t *w){
  if(!w)return;
  if(w->fd>=0)close(w->fd);
  if(w->directory>=0){if(w->created){unlinkat(w->directory,w->tmp,0);(void)fsync(w->directory);}close(w->directory);}
  ledger_archive_hash_close(w->hash);free(w);
}
#endif
