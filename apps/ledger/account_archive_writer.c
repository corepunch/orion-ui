// Same-directory, private no-replace portability artifact. No editable local
// provider, implicit destination, subprocess or credential material.
#include "account_archive_writer.h"
#ifdef LEDGER_NATIVE_APPWRITE
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <wchar.h>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <aclapi.h>
#include <openssl/rand.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif
#include <lua.h>
#include <lauxlib.h>
#ifdef __APPLE__
#include <CommonCrypto/CommonDigest.h>
#elif defined(_WIN32)
#include <openssl/evp.h>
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
#elif defined(_WIN32)
  return RAND_bytes(raw,8)==1;
#else
  size_t n=0;while(n<8){ssize_t k=getrandom(raw+n,8-n,0);if(k<0&&errno==EINTR)continue;if(k<=0)return false;n+=(size_t)k;}return true;
#endif
}
#ifndef _WIN32
static bool archive_write_all(int fd,const char *p,size_t n){
  while(n){ssize_t k=write(fd,p,n);if(k<0&&errno==EINTR)continue;if(k<=0)return false;p+=k;n-=(size_t)k;}return true;
}
#else
static bool archive_write_all(HANDLE fd,const char *p,size_t n){
  while(n){DWORD chunk=n>MAXDWORD?MAXDWORD:(DWORD)n,written=0;if(!WriteFile(fd,p,chunk,&written,NULL)||!written)return false;p+=written;n-=written;}return true;
}
static wchar_t *archive_utf8(const char *s){
  int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s,-1,NULL,0);if(n<=0)return NULL;
  wchar_t *w=malloc((size_t)n*sizeof(*w));if(!w)return NULL;
  if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s,-1,w,n)){free(w);return NULL;}return w;
}
static HANDLE archive_open_dir(const wchar_t *path,DWORD access){
  HANDLE h=CreateFileW(path,access,FILE_SHARE_READ|FILE_SHARE_WRITE,NULL,OPEN_EXISTING,
      FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,NULL);
  if(h==INVALID_HANDLE_VALUE)return h;
  BY_HANDLE_FILE_INFORMATION info;
  if(!GetFileInformationByHandle(h,&info)||(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT)||!(info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)){CloseHandle(h);return INVALID_HANDLE_VALUE;}
  return h;
}
static bool archive_private_security(SECURITY_ATTRIBUTES *sa,SECURITY_DESCRIPTOR *sd,ACL **acl_out,void **user_out){
  HANDLE token=NULL;DWORD need=0;void *user=NULL;ACL *acl=NULL;
  if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token))return false;
  (void)GetTokenInformation(token,TokenUser,NULL,0,&need);if(!need)goto fail;
  user=malloc(need);if(!user||!GetTokenInformation(token,TokenUser,user,need,&need))goto fail;
  acl=malloc(SECURITY_MAX_SID_SIZE+sizeof(ACL)+sizeof(ACCESS_ALLOWED_ACE));if(!acl)goto fail;
  if(!InitializeAcl(acl,SECURITY_MAX_SID_SIZE+sizeof(ACL)+sizeof(ACCESS_ALLOWED_ACE),ACL_REVISION)||
     !AddAccessAllowedAce(acl,ACL_REVISION,GENERIC_ALL,((TOKEN_USER *)user)->User.Sid)||
     !InitializeSecurityDescriptor(sd,SECURITY_DESCRIPTOR_REVISION)||!SetSecurityDescriptorDacl(sd,TRUE,acl,FALSE)||
     !SetSecurityDescriptorControl(sd,SE_DACL_PROTECTED,SE_DACL_PROTECTED))goto fail;
  sa->nLength=sizeof(*sa);sa->lpSecurityDescriptor=sd;sa->bInheritHandle=FALSE;
  CloseHandle(token);*acl_out=acl;*user_out=user;return true;
 fail:if(token)CloseHandle(token);free(user);free(acl);return false;
}
#endif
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
#ifdef _WIN32
  HANDLE fd,*locks;
  size_t lock_count,bytes;
  wchar_t *name;
#else
  int directory,fd;char name[NAME_MAX+1],tmp[64];size_t bytes;
#endif
  bool created,manifest,failed,finished;ledger_archive_hash_t *hash;
};
#ifndef _WIN32
static bool archive_sync_default(int directory,const char *name){(void)name;return fsync(directory)==0;}
#ifdef LEDGER_ACCOUNT_ARCHIVE_WRITER_TEST
static bool (*archive_sync_publish)(int,const char *)=archive_sync_default;
void ledger_account_writer_test_sync(bool (*sync_fn)(int,const char *)){archive_sync_publish=sync_fn?sync_fn:archive_sync_default;}
#else
#define archive_sync_publish archive_sync_default
#endif
#endif
ledger_account_writer_t *ledger_account_writer_open(const char *selected){
#ifdef _WIN32
  if(!selected||!*selected)return NULL;
  wchar_t *full=archive_utf8(selected);
  if(!full)return NULL;
  for(wchar_t *c=full;*c;c++)if(*c==L'/')*c=L'\\';
  if(!((full[0]>=L'A'&&full[0]<=L'Z')||(full[0]>=L'a'&&full[0]<=L'z'))||
     full[1]!=L':'||full[2]!=L'\\'){free(full);return NULL;}

  ledger_account_writer_t *w=calloc(1,sizeof(*w));
  if(!w){free(full);return NULL;}
  w->fd=INVALID_HANDLE_VALUE;
  size_t count=1;
  for(const wchar_t *c=full+3;*c;c++)if(*c==L'\\')count++;
  w->locks=calloc(count,sizeof(*w->locks));
  if(!w->locks)goto fail;
  // Hold each directory without FILE_SHARE_DELETE until publication. Reject
  // reparse points and aliases before resolving the next path component.
  for(wchar_t *part=full+3;;){
    wchar_t *end=wcschr(part,L'\\');
    size_t n=end?(size_t)(end-part):wcslen(part);
    if(!n||n>255||part[n-1]==L'.'||part[n-1]==L' '||wmemchr(part,L':',n))goto fail;
    wchar_t *stop=part==full+3?part:part-1;
    wchar_t saved=*stop;*stop=0;
    if(part==full+3 && GetDriveTypeW(full)!=DRIVE_FIXED)goto fail;
    HANDLE dir=archive_open_dir(full,FILE_READ_ATTRIBUTES);
    *stop=saved;
    if(dir==INVALID_HANDLE_VALUE)goto fail;
    w->locks[w->lock_count++]=dir;
    if(!end){
      w->name=_wcsdup(full);
      if(!w->name||GetFileAttributesW(full)!=INVALID_FILE_ATTRIBUTES||GetLastError()!=ERROR_FILE_NOT_FOUND)goto fail;
      *part=0;
      break;
    }
    part=end+1;
  }
  unsigned char random[8];
  if(!archive_random(random))goto fail;
  wchar_t *stage=calloc(wcslen(full)+64,sizeof(*stage));
  if(!stage)goto fail;
  wcscpy(stage,full);
  swprintf(stage+wcslen(full),64,L".ledger-account-export-%02x%02x%02x%02x%02x%02x%02x%02x.tmp",
           random[0],random[1],random[2],random[3],random[4],random[5],random[6],random[7]);
  SECURITY_ATTRIBUTES sa;SECURITY_DESCRIPTOR sd;ACL *acl=NULL;void *user=NULL;
  if(!archive_private_security(&sa,&sd,&acl,&user)){free(stage);goto fail;}
  w->fd=CreateFileW(stage,GENERIC_WRITE|DELETE,0,&sa,CREATE_NEW,FILE_FLAG_WRITE_THROUGH,NULL);
  free(stage);free(acl);free(user);
  if(w->fd==INVALID_HANDLE_VALUE)goto fail;
  w->created=true;
  w->hash=ledger_archive_hash_open();
  if(!w->hash)goto fail;
  free(full);
  return w;
 fail:
  free(full);
  ledger_account_writer_close(w);
  return NULL;
#else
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
#endif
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
  char actual[65];if(!ledger_archive_hash_finish(w->hash,actual)||strcmp(actual,expected))return PORT_REFUSED;
#ifdef _WIN32
  if(!FlushFileBuffers(w->fd))return PORT_REFUSED;
  size_t nlen=wcslen(w->name),bytes=sizeof(FILE_RENAME_INFO)+nlen*sizeof(wchar_t);
  FILE_RENAME_INFO *rename=calloc(1,bytes);if(!rename)return PORT_REFUSED;
  // Use a fully qualified Win32 destination. The directory locks remain
  // held through this no-replace rename of the open staging handle.
  rename->ReplaceIfExists=FALSE;rename->FileNameLength=(DWORD)(nlen*sizeof(wchar_t));memcpy(rename->FileName,w->name,nlen*sizeof(wchar_t));
  bool moved=SetFileInformationByHandle(w->fd,FileRenameInfo,rename,(DWORD)bytes)!=0;
  free(rename);
  if(!moved)return PORT_REFUSED;
  w->created=false;CloseHandle(w->fd);w->fd=INVALID_HANDLE_VALUE;
  // Win32 has no portable directory flush for this rename.
  return PORT_PUBLISH_UNCONFIRMED;
#else
  if(fsync(w->fd)!=0)return PORT_REFUSED;
  if(close(w->fd)!=0){w->fd=-1;return PORT_REFUSED;}w->fd=-1;
  // Atomic no-replace publication; the final name is never removed after
  // link succeeds, including durability uncertainty or external replacement.
  if(linkat(w->directory,w->tmp,w->directory,w->name,0)!=0)return PORT_REFUSED;
  return archive_sync_publish(w->directory,w->name)?PORT_COMPLETE:PORT_PUBLISH_UNCONFIRMED;
#endif
}
void ledger_account_writer_close(ledger_account_writer_t *w){
  if(!w)return;
#ifdef _WIN32
  if(w->fd!=INVALID_HANDLE_VALUE){
    // Discard the exact staging object even if the directory contents changed.
    FILE_DISPOSITION_INFO discard={TRUE};
    if(w->created)SetFileInformationByHandle(w->fd,FileDispositionInfo,&discard,sizeof(discard));
    CloseHandle(w->fd);
  }
  for(size_t i=w->lock_count;i>0;i--)CloseHandle(w->locks[i-1]);
  free(w->locks);free(w->name);
#else
  if(w->fd>=0)close(w->fd);
  if(w->directory>=0){if(w->created){unlinkat(w->directory,w->tmp,0);(void)fsync(w->directory);}close(w->directory);}
#endif
  ledger_archive_hash_close(w->hash);free(w);
}
#endif
