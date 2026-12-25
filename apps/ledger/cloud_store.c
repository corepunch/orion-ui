// Do not give the app a server key. A private full-duplex channel carries a single
// signed-in account session; native posting, editing and reports are unchanged.
#include "cloud_store.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <sys/time.h>
#include <unistd.h>
static int channel = -1;
static pid_t worker;
#define MAX_PACKET (192u*1024u*1024u)
static bool transfer(void *buf,size_t n,bool writing) {
  unsigned char *p=buf;
  while(n){
#ifdef MSG_NOSIGNAL
    const int flags=MSG_NOSIGNAL;
#else
    const int flags=0;
#endif
    ssize_t m=writing?send(channel,p,n,flags):recv(channel,p,n,0);
    if(m<0 && errno==EINTR)continue;
    if(m<=0)return false;
    n-=(size_t)m;p+=m;
  }
  return true;
}
static bool send_packet(const void *p,size_t n){
  uint32_t len=htonl((uint32_t)n);
  return n<=MAX_PACKET && transfer(&len,4,true) && transfer((void *)p,n,true);
}
static bool send_text(const char *s){return send_packet(s,strlen(s));}
static bool response(char **out,size_t *size,window_t *parent){
  uint32_t be=0;char *p=NULL;
  if(!transfer(&be,4,false))goto error;
  size_t len=ntohl(be);
  if(!len || len>MAX_PACKET || !(p=malloc(len+1)) || !transfer(p,len,false))goto error;
  p[len]=0;
  if(p[0]!='1'){message_box(parent,p+1,ui_tr("Cloud book not saved or opened"),MB_OK);free(p);return false;}
  memmove(p,p+1,len); if(out)*out=p;else free(p); if(size)*size=len-1;
  return true;
error:
  free(p);message_box(parent,ui_tr("The Appwrite helper did not respond. No local copy was substituted."),ui_tr("Cloud storage unavailable"),MB_OK);
  return false;
}
static bool start_worker(void){
  int s[2];if(socketpair(AF_UNIX,SOCK_STREAM,0,s))return false;
  struct timeval timeout={600,0};
  setsockopt(s[0],SOL_SOCKET,SO_RCVTIMEO,&timeout,sizeof(timeout));
#ifdef SO_NOSIGPIPE
  int on=1;setsockopt(s[0],SOL_SOCKET,SO_NOSIGPIPE,&on,sizeof(on));
#endif
  fcntl(s[0],F_SETFD,FD_CLOEXEC);fcntl(s[1],F_SETFD,FD_CLOEXEC);
  char script[LEDGER_PATH_MAX*2];
  snprintf(script,sizeof(script),"%s/ledger_appwrite.py",g_ledger->share_dir);
  char *args[]={"python3","-I","-B",script,NULL};
  // Isolate from parent dotenv / credentials and Python startup customization.
  char *env[]={"PATH=/usr/bin:/bin:/usr/local/bin:/opt/homebrew/bin","LC_CTYPE=UTF-8",NULL};
  posix_spawn_file_actions_t actions;
  if(posix_spawn_file_actions_init(&actions)){close(s[0]);close(s[1]);return false;}
  int e=posix_spawn_file_actions_adddup2(&actions,s[1],STDIN_FILENO);
  if(!e)e=posix_spawn_file_actions_adddup2(&actions,s[1],STDOUT_FILENO);
  if(!e)e=posix_spawn_file_actions_addclose(&actions,s[0]);
  if(!e)e=posix_spawn_file_actions_addclose(&actions,s[1]);
  if(!e)e=posix_spawnp(&worker,"python3",&actions,NULL,args,env);
  posix_spawn_file_actions_destroy(&actions);close(s[1]);
  if(e){close(s[0]);return false;}channel=s[0];return true;
}
bool ledger_cloud_active(void){return channel>=0;}
void ledger_cloud_close(void){
  if(channel<0)return;
  // EOF signals logout even after a broken exchange; never log auth or accounting payloads.
  shutdown(channel,SHUT_RDWR);close(channel);channel=-1;
  while(waitpid(worker,NULL,0)<0 && errno==EINTR){}
}
static bool persist(void *context,const void *bytes,size_t n){
  (void)context;
  if(!send_text("save") || !send_packet(bytes,n))return false;
  return response(NULL,NULL,g_ledger->main_win);
}
static database_t *open_authenticated_book(window_t *win,int action,const char *name,const char *email,
                                          char *pass,size_t pass_capacity){
  char *xml=NULL;size_t len=0;
  bool started=start_worker();bool ok=started && send_text(action==ID_CLOUD_LOGIN_SIGNUP?"signup":"login") &&
    send_text(g_ledger->configuration) && send_text(name) && send_text(email) && send_text(pass);
  for(volatile char *p=pass;p<pass+pass_capacity;++p)*p=0;
  if(!ok){message_box(win,ui_tr("Cannot start the Appwrite helper. Install Python 3 and try again."),ui_tr("Cloud book"),MB_OK);}
  if(ok)ok=response(&xml,&len,win);
  if(ok && action==ID_CLOUD_LOGIN_EXAMPLE){
    free(xml);xml=NULL;ok=send_text("example") && response(&xml,&len,win);
  }
  database_t *ib=NULL;
  if(ok){
    ib=create_database_with_schema("ib","ledger_ib",&ledger_ib_schema,"");
    ok=ib && db_schema_xml_open_provider(ib,xml,len,persist,NULL);
  }
  free(xml);
  if(ok){
    register_database("ib",ib);g_ledger->ib=ib;
    ok=ledger_apply_extensions(ib,g_ledger->cfg);
    if(ok && action==ID_CLOUD_LOGIN_EXAMPLE){ib->dirty=true;ok=ledger_repost_all(ib,g_ledger->cfg) && send_db_message(ib,dbSave,0,NULL);}
    else if(ok){bool dirty=ib->dirty;ledger_build_reports(ib,g_ledger->cfg);ib->dirty=dirty;}
  }
  if(!ok){if(ib){if(g_ledger->ib==ib)unregister_database("ib");database_discard_on_destroy(ib);destroy_database(ib);g_ledger->ib=NULL;}ledger_cloud_close();return NULL;}
  return ib;
}
static database_t *opened;
static result_t account_proc(window_t *win,uint32_t msg,uint32_t wparam,void *arg){
  (void)arg;
  if(msg==evClose){end_dialog(win,0);return true;}
  if(msg==evCreate){set_window_item_text(win,ID_CLOUD_LOGIN_BOOK,"%s","My ledger");return true;}
  if(msg!=evCommand || HIWORD(wparam)!=btnClicked)return false;
  int action=LOWORD(wparam);
  if(action==ID_CLOUD_LOGIN_CANCEL){end_dialog(win,0);return true;}
  if(action!=ID_CLOUD_LOGIN_LOGIN && action!=ID_CLOUD_LOGIN_SIGNUP && action!=ID_CLOUD_LOGIN_EXAMPLE)return false;
  char email[320]={0},pass[512]={0},name[256]={0};
  send_message(get_window_item(win,ID_CLOUD_LOGIN_EMAIL),edGetText,sizeof(email),email);
  send_message(get_window_item(win,ID_CLOUD_LOGIN_BOOK),edGetText,sizeof(name),name);
  if(!email[0] || !name[0] || !textedit_take_password(get_window_item(win,ID_CLOUD_LOGIN_PASSWORD),pass,sizeof(pass))){
    message_box(win,ui_tr("Enter an email, password and book name."),ui_tr("Cloud book"),MB_OK);return true;
  }
  database_t *ib=open_authenticated_book(win,action,name,email,pass,sizeof(pass));
  if(!ib)return true;
  opened=ib;end_dialog(win,1);return true;
}
database_t *ledger_open_appwrite(void){
  opened=NULL;
  show_dialog_from_form(&ledger_cloud_login_form,NULL,NULL,account_proc,NULL);
  return opened;
}
#else
bool ledger_cloud_active(void){return false;}
void ledger_cloud_close(void){}
database_t *ledger_open_appwrite(void){
  message_box(NULL,ui_tr("Appwrite storage currently requires macOS or Linux."),ui_tr("Cloud book"),MB_OK);
  return NULL;
}
#endif
