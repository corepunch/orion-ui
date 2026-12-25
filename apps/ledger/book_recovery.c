// Retired profiles are never selected for posting. Export only the original book
// and its historical chart, including the owner's own chart extensions.
#include "book_recovery.h"
#include "cloud_native.h"
#include "storage_progress.h"
#include <errno.h>
#include <limits.h>
#include <fcntl.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#define archive_mkdir(p) _mkdir(p)
#define archive_sync(fd) _commit(fd)
#else
#include <unistd.h>
#define archive_mkdir(p) mkdir((p),0700)
#define archive_sync(fd) fsync(fd)
#endif
bool ledger_retired_profile(const char *code){
  return code && (!strcmp(code,"ru-2003") || !strcmp(code,"de-2003"));
}
static bool archive_fail(char *error,size_t cap,const char *reason){
  if(error && cap)snprintf(error,cap,"%s",reason);
  return false;
}
static bool archive_deny(void *unused,const void *bytes,size_t n){(void)unused;(void)bytes;(void)n;return false;}
static bool archive_write(const char *path,const void *bytes,size_t n){
  int flags=O_WRONLY|O_CREAT|O_EXCL;
#ifdef O_BINARY
  flags|=O_BINARY;
#endif
  int fd=open(path,flags,0600);if(fd<0)return false;const char *p=bytes;
  bool ok=true;while(n){size_t chunk=n<0x100000?n:0x100000;ssize_t done=write(fd,p,chunk);
    if(done<0 && errno==EINTR)continue;if(done<=0){ok=false;break;}p+=done;n-=(size_t)done;}
  if(ok && archive_sync(fd)!=0)ok=false;
  if(close(fd))ok=false;if(!ok)unlink(path);return ok;
}
bool ledger_archive_bytes(const char *share,const char *code,const void *xml,size_t len,
                          const char *dir,char *err,size_t cap){
  if(!ledger_retired_profile(code) || !xml || !len || len>INT_MAX || !dir || !*dir)
    return archive_fail(err,cap,"Recovery requires a retired profile, an existing book and a new destination directory.");
  char source[LEDGER_PATH_MAX*2],book[LEDGER_PATH_MAX*2],chartfile[LEDGER_PATH_MAX*2];
  if(snprintf(source,sizeof(source),"%s/recovery/%s-chart.lua",share,code)>=(int)sizeof(source) ||
     snprintf(book,sizeof(book),"%s/infobase.xml",dir)>=(int)sizeof(book) ||
     snprintf(chartfile,sizeof(chartfile),"%s/account-chart.xml",dir)>=(int)sizeof(chartfile))
    return archive_fail(err,cap,"Recovery path is too long.");
  database_t *chart=ledger_open_archived_chart(source),*ib=create_database_with_schema("ib","ledger_ib",&ledger_ib_schema,"");
  bool ok=chart && ib && db_schema_xml_open_provider(ib,xml,len,archive_deny,NULL) && ledger_originals_validate(ib) && ledger_apply_extensions(ib,chart);
  if(!ok){archive_fail(err,cap,"Cannot read this book with its original chart. No files written.");goto done;}
  // mkdir is the reservation: an existing folder or symlink is never used.
  if(archive_mkdir(dir)){ok=archive_fail(err,cap,"Choose a new directory. No existing files or folders are replaced.");goto done;}
  bool chart_written=db_schema_xml_export_copy(chart,chartfile);
  ok=chart_written && archive_write(book,xml,len);
  if(!ok){if(chart_written)unlink(chartfile);rmdir(dir);archive_fail(err,cap,"Recovery could not finish writing the new directory.");}
done:
  if(ib){database_discard_on_destroy(ib);destroy_database(ib);}
  if(chart)destroy_database(chart);
  return ok;
}
bool ledger_archive_local(const char *share,const char *code,const char *file,
                          const char *dir,char *err,size_t cap){
  FILE *fp=fopen(file,"rb");unsigned char *data=NULL;bool ok=false;
  if(!fp || fseek(fp,0,SEEK_END))goto invalid;
  long len=ftell(fp);if(len<1 || len>INT_MAX || fseek(fp,0,SEEK_SET))goto invalid;
  data=malloc((size_t)len);if(!data || fread(data,1,(size_t)len,fp)!=(size_t)len)goto invalid;
  ok=ledger_archive_bytes(share,code,data,(size_t)len,dir,err,cap);goto done;
invalid:archive_fail(err,cap,"Could not read the selected existing book.");
done:if(fp)fclose(fp);free(data);return ok;
}
bool ledger_archive_private(const char *share,const char *code,const char *name,const char *email,
                            const char *pass,const char *dir,char *err,size_t cap){
#ifdef LEDGER_NATIVE_APPWRITE
  if(!ledger_retired_profile(code))return archive_fail(err,cap,"Unknown retired profile.");
  void *xml=NULL;size_t len=0;
  bool ok=ledger_cloud_native_login(share,code,name,email,pass,LEDGER_BOOK_OPEN,&xml,&len,err,cap);
  if(ok)ok=ledger_archive_bytes(share,code,xml,len,dir,err,cap);
  free(xml);ledger_cloud_native_close();return ok;
#else
  return archive_fail(err,cap,"Private book recovery requires macOS or Linux.");
#endif
}
#ifdef LEDGER_NATIVE_APPWRITE
typedef struct {const char *share,*code,*name,*dir; char *err;size_t cap;} recovery_request;
typedef struct {recovery_request *req;const char *email,*pass;void *xml;size_t len;} recovery_login;
static recovery_request *archive_prompt_req;
static bool recovery_fetch_job(void *arg){
  recovery_login *j=arg;recovery_request *r=j->req;
  bool ok=ledger_cloud_native_login(r->share,r->code,r->name,j->email,j->pass,LEDGER_BOOK_OPEN,&j->xml,&j->len,r->err,r->cap);
  ledger_cloud_native_close();return ok;
}
static result_t archive_auth_proc(window_t *w,uint32_t msg,uint32_t wp,void *arg){
  (void)arg;
  if(msg==evClose || (msg==evCommand && LOWORD(wp)==ID_RETIRED_BOOK_CANCEL)){end_dialog(w,0);return true;}
  if(msg!=evCommand || HIWORD(wp)!=btnClicked || LOWORD(wp)!=ID_RETIRED_BOOK_EXPORT)return false;
  char email[320]={0},pass[512]={0};send_message(get_window_item(w,ID_RETIRED_BOOK_EMAIL),edGetText,sizeof(email),email);
  if(!email[0] || !textedit_take_password(get_window_item(w,ID_RETIRED_BOOK_PASSWORD),pass,sizeof(pass))){
    message_box(w,ui_tr("Enter your email and password."),ui_tr("Recover existing private book"),MB_OK);return true;
  }
  recovery_request *r=archive_prompt_req;recovery_login j={r,email,pass,NULL,0};
  bool ok=ledger_storage_wait(w,"Reading original private book…",recovery_fetch_job,&j);
  for(volatile char *p=pass;p<pass+sizeof(pass);++p)*p=0;
  if(ok)ok=ledger_archive_bytes(r->share,r->code,j.xml,j.len,r->dir,r->err,r->cap);
  free(j.xml);
  if(!ok){message_box(w,r->err,ui_tr("Cannot recover book"),MB_OK);return true;}
  end_dialog(w,1);return true;
}
#endif
bool ledger_archive_prompt(const char *share,const char *code,const char *name,const char *dir,char *err,size_t cap){
#ifdef LEDGER_NATIVE_APPWRITE
  recovery_request r={share,code,name,dir,err,cap};archive_prompt_req=&r;
  bool ok=show_dialog_from_form(&ledger_retired_book_form,NULL,NULL,archive_auth_proc,NULL)!=0;
  archive_prompt_req=NULL;return ok;
#else
  return archive_fail(err,cap,"Private book recovery requires macOS or Linux.");
#endif
}
