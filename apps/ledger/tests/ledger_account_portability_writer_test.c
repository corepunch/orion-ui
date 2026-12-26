/* Test-only native streaming writer for a portable committed-account archive.
 * No production UI, provider, credentials or editable-local database. The
 * isolated caller supplies a positively selected destination and validated
 * canonical data/manifest frames. EOF without exact commit discards staging. */
#include "test_framework.h"
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#if !defined(_WIN32)
#include <unistd.h>
#include <lua.h>
#include <lualib.h>
#include <lauxlib.h>
#ifdef __APPLE__
#include <CommonCrypto/CommonDigest.h>
#else
#include <openssl/evp.h>
#include <sys/random.h>
#endif

#define PORT_LINE (1024u*1024u)
#define PORT_BYTES (256u*1024u*1024u)
#define PORT_FORMAT "ledger-committed-account-v1"
typedef struct {
#ifdef __APPLE__
  CC_SHA256_CTX ctx;
#else
  EVP_MD_CTX *ctx;
#endif
} port_hash_t;
static bool port_hash_init(port_hash_t *h){
#ifdef __APPLE__
  return CC_SHA256_Init(&h->ctx)==1;
#else
  h->ctx=EVP_MD_CTX_new();return h->ctx&&EVP_DigestInit_ex(h->ctx,EVP_sha256(),NULL)==1;
#endif
}
static bool port_hash_update(port_hash_t *h,const void *p,size_t n){
#ifdef __APPLE__
  return CC_SHA256_Update(&h->ctx,p,(CC_LONG)n)==1;
#else
  return EVP_DigestUpdate(h->ctx,p,n)==1;
#endif
}
static bool port_hash_final(port_hash_t *h,char text[65]){
  unsigned char digest[32];bool ok;
#ifdef __APPLE__
  ok=CC_SHA256_Final(digest,&h->ctx)==1;
#else
  unsigned int n=0;ok=EVP_DigestFinal_ex(h->ctx,digest,&n)==1&&n==32;
#endif
  if(!ok)return false;
  for(int i=0;i<32;i++)snprintf(text+2*i,3,"%02x",digest[i]);
  return true;
}
static void port_hash_free(port_hash_t *h){
#ifndef __APPLE__
  EVP_MD_CTX_free(h->ctx);h->ctx=NULL;
#else
  (void)h;
#endif
}
static bool port_random(unsigned char raw[8]){
#ifdef __APPLE__
  arc4random_buf(raw,8);return true;
#else
  size_t n=0;while(n<8){ssize_t k=getrandom(raw+n,8-n,0);if(k<0&&errno==EINTR)continue;if(k<=0)return false;n+=(size_t)k;}return true;
#endif
}
static bool port_write_all(int fd,const char *p,size_t n){
  while(n){ssize_t k=write(fd,p,n);if(k<0&&errno==EINTR)continue;if(k<=0)return false;p+=k;n-=(size_t)k;}return true;
}
static bool port_string_field(lua_State *L,const char *name,const char *expected){
  lua_getfield(L,-1,name);const char *v=lua_type(L,-1)==LUA_TSTRING?lua_tostring(L,-1):NULL;
  bool ok=v&&!strcmp(v,expected);lua_pop(L,1);return ok;
}
static bool port_manifest(const char *data,size_t len){
  // Native codec validates the final manifest's structured type. The
  // independent streaming client already validated every financial row.
  lua_State *L=luaL_newstate();if(!L)return false;
  luaL_openlibs(L);bool ok=false;
  if(luaL_loadfile(L,"share/lua/orion/json.lua")!=LUA_OK||lua_pcall(L,0,1,0)!=LUA_OK||!lua_istable(L,-1))goto done;
  lua_getfield(L,-1,"decode");lua_pushlstring(L,data,len);
  if(lua_pcall(L,1,1,0)!=LUA_OK||!lua_istable(L,-1))goto done;
  if(!port_string_field(L,"type","manifest")||!port_string_field(L,"format",PORT_FORMAT)||
     !port_string_field(L,"scope","committed_cloud_books_only"))goto done;
  lua_getfield(L,-1,"book_count");bool count_ok=lua_isinteger(L,-1)&&lua_tointeger(L,-1)>=0&&lua_tointeger(L,-1)<=32;
  lua_Integer count=count_ok?lua_tointeger(L,-1):-1;lua_pop(L,1);if(!count_ok)goto done;
  lua_getfield(L,-1,"rows");bool rows_ok=lua_isinteger(L,-1)&&lua_tointeger(L,-1)>=0&&lua_tointeger(L,-1)<=100000;lua_pop(L,1);if(!rows_ok)goto done;
  lua_getfield(L,-1,"books");ok=lua_istable(L,-1)&&lua_rawlen(L,-1)==(size_t)count;lua_pop(L,1);
 done:lua_close(L);return ok;
}

typedef enum { PORT_REFUSED=0,PORT_COMPLETE=1,PORT_PUBLISH_UNCONFIRMED=2 } port_result_t;
static bool port_sync_default(int directory,const char *name){(void)name;return fsync(directory)==0;}
static bool (*port_sync_publish)(int,const char *)=port_sync_default;
static port_result_t port_stream(FILE *input,const char *selected){
  if(!selected||selected[0]!='/'||strlen(selected)>=PATH_MAX)return false;
  char parent[PATH_MAX];const char *slash=strrchr(selected,'/'),*name=slash+1;size_t n=(size_t)(slash-selected);
  if(!*name||!strcmp(name,".")||!strcmp(name,"..")||strlen(name)>NAME_MAX)return false;
  if(n==0){parent[0]='/';parent[1]=0;}else{memcpy(parent,selected,n);parent[n]=0;}
  int directory=open(parent,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);if(directory<0)return false;
  struct stat existing;if(fstatat(directory,name,&existing,AT_SYMLINK_NOFOLLOW)==0||errno!=ENOENT){close(directory);return false;}
  unsigned char random[8];char tmp[64]=".ledger-account-export-";size_t off=strlen(tmp);
  if(!port_random(random)){close(directory);return false;}
  for(int i=0;i<8;i++)snprintf(tmp+off+2*i,3,"%02x",random[i]);
  strcat(tmp,".tmp");
  int fd=openat(directory,tmp,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
  if(fd<0){close(directory);return false;}
  if(fchmod(fd,0600)!=0){close(fd);unlinkat(directory,tmp,0);close(directory);return false;}
  port_hash_t hash={0};bool hash_ok=port_hash_init(&hash),manifest=false,committed=false;port_result_t result=PORT_REFUSED;
  char *line=malloc(PORT_LINE+4);size_t bytes=0;
  if(!hash_ok||!line)goto done;
  // Fixed maximum frame buffer; no unbounded getline allocation, no local
  // book opened. Data and manifest frames contain canonical NDJSON bytes.
  while(fgets(line,PORT_LINE+4,input)){
    size_t len=strlen(line);if(len<3||line[len-1]!='\n'||line[1]!=' ')goto done;
    if(line[0]=='C'){
      if(!manifest||len!=2+64+1)goto done;
      char expected[65],actual[65];memcpy(expected,line+2,64);expected[64]=0;
      for(int i=0;i<64;i++)if(!((expected[i]>='0'&&expected[i]<='9')||(expected[i]>='a'&&expected[i]<='f')))goto done;
      if(!port_hash_final(&hash,actual)||strcmp(actual,expected)||fgetc(input)!=EOF||ferror(input))goto done;
      committed=true;break;
    }
    if(manifest|| (line[0]!='D'&&line[0]!='M')||len-2>PORT_LINE||bytes>PORT_BYTES-(len-2))goto done;
    if(line[0]=='M'){if(!port_manifest(line+2,len-3))goto done;manifest=true;}
    if(!port_write_all(fd,line+2,len-2)||!port_hash_update(&hash,line+2,len-2))goto done;
    bytes+=len-2;
  }
  if(!committed||!manifest||ferror(input)||fsync(fd)!=0)goto done;
  if(close(fd)!=0){fd=-1;goto done;}fd=-1;
  // Hard link is an atomic no-replace publish in the selected same directory.
  // A concurrent existing target is never opened, unlinked or overwritten.
  if(linkat(directory,tmp,directory,name,0)!=0)goto done;
  // Publication already succeeded atomically. Never remove the final path
  // after this point: another process may replace it between checks. If
  // durability cannot be confirmed, retain the complete artifact and report
  // uncertainty, rather than retry or delete an unknown user's file.
  result=PORT_PUBLISH_UNCONFIRMED;
  if(port_sync_publish(directory,name))result=PORT_COMPLETE;
 done:
  if(fd>=0)close(fd);
  unlinkat(directory,tmp,0);(void)fsync(directory);close(directory);free(line);port_hash_free(&hash);return result;
}
static const char port_example_header[]="{\"format\":\"ledger-committed-account-v1\",\"type\":\"header\"}\n";
static const char port_example_manifest[]="{\"book_count\":0,\"books\":[],\"format\":\"ledger-committed-account-v1\",\"rows\":0,\"scope\":\"committed_cloud_books_only\",\"type\":\"manifest\"}\n";
static FILE *port_fixture(bool commit,bool trailing,bool bad_hash){
  FILE *in=tmpfile();if(!in)return NULL;
  fprintf(in,"D %sM %s",port_example_header,port_example_manifest);
  if(commit){port_hash_t h={0};char digest[65];if(!port_hash_init(&h)||!port_hash_update(&h,port_example_header,strlen(port_example_header))||!port_hash_update(&h,port_example_manifest,strlen(port_example_manifest))||!port_hash_final(&h,digest)){port_hash_free(&h);fclose(in);return NULL;}port_hash_free(&h);
    if(bad_hash)digest[0]=digest[0]=='0'?'1':'0';
    fprintf(in,"C %s\n",digest);
    if(trailing)fputs("D {}\n",in);
  }
  rewind(in);return in;
}
static bool port_sync_fail(int directory,const char *name){(void)directory;(void)name;return false;}
static bool port_sync_substitute(int directory,const char *name){
  if(renameat(directory,name,directory,"already-published.ndjson")!=0)return false;
  int fd=openat(directory,name,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0600);
  if(fd<0)return false;
  const char sentinel[]="new independent user file";
  bool written=port_write_all(fd,sentinel,sizeof(sentinel)-1);close(fd);
  if(!written)return false;
  return false; // injected directory sync uncertainty after substitution
}
static void test_unconfirmed_publication(void){
  TEST("native complete publication survives directory-sync uncertainty and does not delete concurrent replacement");
  char temporary[]="/tmp/ledger-account-publish-test-XXXXXX";ASSERT_NOT_NULL(mkdtemp(temporary));
  char path[PATH_MAX],previous[PATH_MAX];snprintf(path,sizeof(path),"%s/account.ndjson",temporary);
  snprintf(previous,sizeof(previous),"%s/already-published.ndjson",temporary);
  FILE *in=port_fixture(true,false,false);ASSERT_NOT_NULL(in);
  port_sync_publish=port_sync_fail;port_result_t result=port_stream(in,path);port_sync_publish=port_sync_default;fclose(in);
  ASSERT_EQUAL(result,PORT_PUBLISH_UNCONFIRMED);struct stat st;
  ASSERT(stat(path,&st)==0&&st.st_size==(off_t)(strlen(port_example_header)+strlen(port_example_manifest)),"complete artifact retained");
  ASSERT(unlink(path)==0,"remove exact test-owned artifact");
  in=port_fixture(true,false,false);ASSERT_NOT_NULL(in);
  port_sync_publish=port_sync_substitute;result=port_stream(in,path);port_sync_publish=port_sync_default;fclose(in);
  ASSERT_EQUAL(result,PORT_PUBLISH_UNCONFIRMED);
  FILE *f=fopen(path,"rb");ASSERT_NOT_NULL(f);char sentinel[64]={0};size_t n=fread(sentinel,1,sizeof(sentinel)-1,f);fclose(f);
  ASSERT(n==strlen("new independent user file")&&!strcmp(sentinel,"new independent user file"),"concurrent replacement untouched");
  ASSERT(stat(previous,&st)==0&&st.st_size==(off_t)(strlen(port_example_header)+strlen(port_example_manifest)),"complete originally published artifact retained");
  ASSERT(unlink(path)==0&&unlink(previous)==0&&rmdir(temporary)==0,"only test-owned files removed, no staging residue");PASS();
}
static void test_portability_writer(void){
  TEST("native account portability writer publishes one complete manifest-last file without overwrite; failed or missing commit leaves no artifact");
  char temporary[]="/tmp/ledger-account-portability-test-XXXXXX";ASSERT_NOT_NULL(mkdtemp(temporary));
  char path[PATH_MAX];snprintf(path,sizeof(path),"%s/account.ndjson",temporary);
  FILE *in=port_fixture(false,false,false);ASSERT_NOT_NULL(in);ASSERT(!port_stream(in,path),"missing commit refuses");fclose(in);ASSERT(access(path,F_OK)!=0,"no partial output");
  in=port_fixture(true,true,false);ASSERT_NOT_NULL(in);ASSERT(!port_stream(in,path),"trailing record refuses");fclose(in);ASSERT(access(path,F_OK)!=0,"no partial output");
  in=port_fixture(true,false,true);ASSERT_NOT_NULL(in);ASSERT(!port_stream(in,path),"wrong digest refuses");fclose(in);ASSERT(access(path,F_OK)!=0,"no partial output");
  in=port_fixture(true,false,false);ASSERT_NOT_NULL(in);ASSERT(port_stream(in,path),"explicit complete selected destination succeeds");fclose(in);
  struct stat st;ASSERT(stat(path,&st)==0&&(st.st_mode&0777)==0600,"private output mode");
  ASSERT_EQUAL((size_t)st.st_size,strlen(port_example_header)+strlen(port_example_manifest));
  in=port_fixture(true,false,false);ASSERT_NOT_NULL(in);ASSERT(!port_stream(in,path),"existing destination never replaced");fclose(in);
  FILE *readback=fopen(path,"rb");ASSERT_NOT_NULL(readback);char data[512]={0};size_t len=fread(data,1,sizeof(data)-1,readback);fclose(readback);
  char expected[512];snprintf(expected,sizeof(expected),"%s%s",port_example_header,port_example_manifest);
  ASSERT(len==strlen(expected)&&!memcmp(data,expected,len),"exact manifest-last bytes retained");
  ASSERT(unlink(path)==0&&rmdir(temporary)==0,"no surviving staging file");PASS();
}
#endif
int main(int argc,char **argv){
#if defined(_WIN32)
  if(argc!=1)return 2;
  TEST_START("Ledger native portability writer (unsupported filesystem preview)");
  TEST_END();
#else
  if(argc==3&&!strcmp(argv[1],"--selected-account-export")){port_result_t r=port_stream(stdin,argv[2]);return r==PORT_COMPLETE?0:r==PORT_PUBLISH_UNCONFIRMED?4:3;}
  if(argc!=1)return 2;
  TEST_START("Ledger native test-only account portability writer");test_portability_writer();test_unconfirmed_publication();TEST_END();
#endif
}
