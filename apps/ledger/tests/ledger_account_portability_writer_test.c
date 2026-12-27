/* Test-only native streaming writer for a portable committed-account archive.
 * No production UI, provider, credentials or editable-local database. The
 * isolated caller supplies a positively selected destination and validated
 * canonical data/manifest frames. EOF without exact commit discards staging. */
#include "test_framework.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>
#ifndef SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE
#define SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE 0x2
#endif
#else
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <sys/stat.h>
#endif
#include <stdlib.h>
#include <string.h>
#define LEDGER_ACCOUNT_ARCHIVE_WRITER_TEST 1
#include "apps/ledger/account_archive_writer.h"
#ifdef LEDGER_NATIVE_APPWRITE
#ifndef _WIN32
#include <unistd.h>
#endif
#include <lua.h>
#include <lualib.h>
#include <lauxlib.h>
static bool port_manifest(const char *data,size_t len){
  lua_State *L=luaL_newstate();if(!L)return false;
  luaL_openlibs(L);bool ok=false;
  if(luaL_loadfile(L,"share/lua/orion/json.lua")==LUA_OK&&lua_pcall(L,0,1,0)==LUA_OK&&lua_istable(L,-1)){
    lua_setglobal(L,"json");ok=ledger_account_manifest_valid(L,data,len);
  }
  lua_close(L);return ok;
}
static port_result_t port_stream(FILE *input,const char *selected){
  ledger_account_writer_t *w=ledger_account_writer_open(selected);if(!w)return PORT_REFUSED;
  char *line=malloc(LEDGER_ACCOUNT_ARCHIVE_LINE+4);port_result_t result=PORT_REFUSED;
  if(!line)goto done;
  while(fgets(line,LEDGER_ACCOUNT_ARCHIVE_LINE+4,input)){
    size_t len=strlen(line);if(len<3||line[len-1]!='\n'||line[1]!=' ')goto done;
    if(line[0]=='C'){
      if(len!=2+64+1||fgetc(input)!=EOF||ferror(input))goto done;
      char expected[65];memcpy(expected,line+2,64);expected[64]=0;
      result=ledger_account_writer_finish(w,expected);break;
    }
    if(line[0]!='D'&&line[0]!='M')goto done;
    bool manifest=line[0]=='M';if(manifest&&!port_manifest(line+2,len-3))goto done;
    if(!ledger_account_writer_append(w,line+2,len-2,manifest))goto done;
  }
 done:free(line);ledger_account_writer_close(w);return result;
}
static const char port_example_header[]="{\"format\":\"ledger-committed-account-v1\",\"type\":\"header\"}\n";
static const char port_example_manifest[]="{\"book_count\":0,\"books\":[],\"format\":\"ledger-committed-account-v1\",\"rows\":0,\"scope\":\"committed_cloud_books_only\",\"type\":\"manifest\"}\n";
static FILE *port_fixture(bool commit,bool trailing,bool bad_hash){
  FILE *in=tmpfile();if(!in)return NULL;
  fprintf(in,"D %sM %s",port_example_header,port_example_manifest);
  if(commit){ledger_archive_hash_t *h=ledger_archive_hash_open();char digest[65];if(!h||!ledger_archive_hash_update(h,port_example_header,strlen(port_example_header))||!ledger_archive_hash_update(h,port_example_manifest,strlen(port_example_manifest))||!ledger_archive_hash_finish(h,digest)){ledger_archive_hash_close(h);fclose(in);return NULL;}ledger_archive_hash_close(h);
    if(bad_hash)digest[0]=digest[0]=='0'?'1':'0';
    fprintf(in,"C %s\n",digest);
    if(trailing)fputs("D {}\n",in);
  }
  rewind(in);return in;
}
#ifndef _WIN32
static bool port_sync_fail(int directory,const char *name){(void)directory;(void)name;return false;}
static bool port_sync_substitute(int directory,const char *name){
  if(renameat(directory,name,directory,"already-published.ndjson")!=0)return false;
  int fd=openat(directory,name,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0600);
  if(fd<0)return false;
  const char sentinel[]="new independent user file";
  bool written=write(fd,sentinel,sizeof(sentinel)-1)==(ssize_t)(sizeof(sentinel)-1);close(fd);
  if(!written)return false;
  return false; // injected directory sync uncertainty after substitution
}
static void test_unconfirmed_publication(void){
  TEST("native complete publication survives directory-sync uncertainty and does not delete concurrent replacement");
  char temporary[]="/tmp/ledger-account-publish-test-XXXXXX";ASSERT_NOT_NULL(mkdtemp(temporary));
  char path[PATH_MAX],previous[PATH_MAX];snprintf(path,sizeof(path),"%s/account.ndjson",temporary);
  snprintf(previous,sizeof(previous),"%s/already-published.ndjson",temporary);
  FILE *in=port_fixture(true,false,false);ASSERT_NOT_NULL(in);
  ledger_account_writer_test_sync(port_sync_fail);port_result_t result=port_stream(in,path);ledger_account_writer_test_sync(NULL);fclose(in);
  ASSERT_EQUAL(result,PORT_PUBLISH_UNCONFIRMED);struct stat st;
  ASSERT(stat(path,&st)==0&&st.st_size==(off_t)(strlen(port_example_header)+strlen(port_example_manifest)),"complete artifact retained");
  ASSERT(unlink(path)==0,"remove exact test-owned artifact");
  in=port_fixture(true,false,false);ASSERT_NOT_NULL(in);
  ledger_account_writer_test_sync(port_sync_substitute);result=port_stream(in,path);ledger_account_writer_test_sync(NULL);fclose(in);
  ASSERT_EQUAL(result,PORT_PUBLISH_UNCONFIRMED);
  FILE *f=fopen(path,"rb");ASSERT_NOT_NULL(f);char sentinel[64]={0};size_t n=fread(sentinel,1,sizeof(sentinel)-1,f);fclose(f);
  ASSERT(n==strlen("new independent user file")&&!strcmp(sentinel,"new independent user file"),"concurrent replacement untouched");
  ASSERT(stat(previous,&st)==0&&st.st_size==(off_t)(strlen(port_example_header)+strlen(port_example_manifest)),"complete originally published artifact retained");
  ASSERT(unlink(path)==0&&unlink(previous)==0&&rmdir(temporary)==0,"only test-owned files removed, no staging residue");PASS();
}
#else
static bool port_to_utf8(const wchar_t *wide,char *utf8,size_t capacity){
  int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide,-1,NULL,0,NULL,NULL);
  return n>0&&(size_t)n<=capacity&&WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide,-1,utf8,n,NULL,NULL)==n;
}
static bool port_temp_directory(wchar_t *directory,size_t capacity){
  if(capacity<MAX_PATH)return false;
  wchar_t base[MAX_PATH];DWORD n=GetTempPathW(MAX_PATH,base);if(!n||n>=MAX_PATH)return false;
  if(!GetTempFileNameW(base,L"law",0,directory))return false;
  if(!DeleteFileW(directory)||!CreateDirectoryW(directory,NULL)){DeleteFileW(directory);return false;}
  return true;
}
static bool port_no_staging_files(const wchar_t *directory){
  wchar_t pattern[32768];if(_snwprintf(pattern,32768,L"%ls\\.ledger-account-export-*.tmp",directory)<0)return false;
  WIN32_FIND_DATAW data;HANDLE find=FindFirstFileW(pattern,&data);if(find==INVALID_HANDLE_VALUE)return GetLastError()==ERROR_FILE_NOT_FOUND;
  FindClose(find);return false;
}
static bool port_read_equals(const wchar_t *path,const char *expected,size_t expected_len){
  HANDLE f=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
  if(f==INVALID_HANDLE_VALUE)return false;
  char data[512];DWORD read=0;bool ok=expected_len<=sizeof(data)&&ReadFile(f,data,sizeof(data),&read,NULL)&&read==expected_len&&!memcmp(data,expected,expected_len);
  CloseHandle(f);return ok;
}
static void port_write_sentinel(const wchar_t *path){
  HANDLE f=CreateFileW(path,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);if(f==INVALID_HANDLE_VALUE)return;
  const char sentinel[]="user file preserved";DWORD written=0;WriteFile(f,sentinel,sizeof(sentinel)-1,&written,NULL);CloseHandle(f);
}
#endif
static void test_portability_writer(void){
#ifdef _WIN32
  TEST("Win32 archive writer validates paths, removes staging files, publishes exact content and never replaces an existing file");
  wchar_t directory[32768],wide_path[32768];ASSERT(port_temp_directory(directory,sizeof(directory)/sizeof(directory[0])),"create isolated temporary directory");
  ASSERT(_snwprintf(wide_path,sizeof(wide_path)/sizeof(wide_path[0]),L"%ls\\account.ndjson",directory)>0,"build selected output path");
  char path[32768];ASSERT(port_to_utf8(wide_path,path,sizeof(path)),"convert selected path to UTF-8");
  FILE *in=port_fixture(false,false,false);ASSERT_NOT_NULL(in);ASSERT(!port_stream(in,path),"missing commit refuses");fclose(in);ASSERT(port_no_staging_files(directory),"missing commit removes staging file");
  in=port_fixture(true,true,false);ASSERT_NOT_NULL(in);ASSERT(!port_stream(in,path),"trailing record refuses");fclose(in);ASSERT(port_no_staging_files(directory),"trailing record removes staging file");
  in=port_fixture(true,false,true);ASSERT_NOT_NULL(in);ASSERT(!port_stream(in,path),"wrong digest refuses");fclose(in);ASSERT(port_no_staging_files(directory),"wrong digest removes staging file");
  ASSERT(!ledger_account_writer_open("relative\\account.ndjson"),"relative path rejected");
  ASSERT(!ledger_account_writer_open("C:\\folder\\..\\account.ndjson"),"dot-segment path rejected");
  ASSERT(!ledger_account_writer_open("\\\\server\\share\\account.ndjson"),"network path rejected");
  ASSERT(!ledger_account_writer_open("\\\\?\\C:\\account.ndjson"),"device path rejected");
  wchar_t reparse[32768],reparse_output[32768];
  ASSERT(_snwprintf(reparse,sizeof(reparse)/sizeof(reparse[0]),L"%ls\\reparse",directory)>0,"build reparse-point test path");
  BOOL linked=CreateSymbolicLinkW(reparse,directory,SYMBOLIC_LINK_FLAG_DIRECTORY|SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE);
  if(linked){
    ASSERT(_snwprintf(reparse_output,sizeof(reparse_output)/sizeof(reparse_output[0]),L"%ls\\account.ndjson",reparse)>0,"build reparse-point output path");
    char reparse_utf8[32768];ASSERT(port_to_utf8(reparse_output,reparse_utf8,sizeof(reparse_utf8)),"convert reparse-point path");
    ASSERT(!ledger_account_writer_open(reparse_utf8),"reparse-point parent rejected");
    ASSERT(RemoveDirectoryW(reparse),"remove test-owned reparse point");
  }
  in=port_fixture(true,false,false);ASSERT_NOT_NULL(in);ASSERT_EQUAL(port_stream(in,path),PORT_PUBLISH_UNCONFIRMED);fclose(in);
  char expected[512];snprintf(expected,sizeof(expected),"%s%s",port_example_header,port_example_manifest);
  ASSERT(port_read_equals(wide_path,expected,strlen(expected)),"published bytes match exact manifest-last content");
  ASSERT(port_no_staging_files(directory),"successful publish leaves no staging file");
  wchar_t blocked[32768];ASSERT(_snwprintf(blocked,sizeof(blocked)/sizeof(blocked[0]),L"%ls\\existing.ndjson",directory)>0,"build existing destination");
  port_write_sentinel(blocked);char blocked_utf8[32768];ASSERT(port_to_utf8(blocked,blocked_utf8,sizeof(blocked_utf8)),"convert existing destination path");
  in=port_fixture(true,false,false);ASSERT_NOT_NULL(in);ASSERT(!port_stream(in,blocked_utf8),"existing destination never replaced");fclose(in);
  ASSERT(port_read_equals(blocked,"user file preserved",strlen("user file preserved")),"existing file bytes retained");
  ASSERT(port_no_staging_files(directory),"no-replace refusal removes staging file");
  ASSERT(DeleteFileW(wide_path)&&DeleteFileW(blocked)&&RemoveDirectoryW(directory),"remove exact test-owned files and directory");PASS();
#else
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
#endif
}
#endif
int main(int argc,char **argv){
#ifndef LEDGER_NATIVE_APPWRITE
  if(argc!=1)return 2;
  TEST_START("Ledger native portability writer (unsupported filesystem preview)");
  TEST_END();
#else
  if(argc==3&&!strcmp(argv[1],"--selected-account-export")){port_result_t r=port_stream(stdin,argv[2]);return r==PORT_COMPLETE?0:r==PORT_PUBLISH_UNCONFIRMED?4:3;}
  if(argc!=1)return 2;
  TEST_START("Ledger native test-only account portability writer");test_portability_writer();
#ifndef _WIN32
  test_unconfirmed_publication();
#endif
  TEST_END();
#endif
}
