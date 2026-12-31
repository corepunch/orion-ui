// Groove's data adapter for Orion's shared project gallery.
#include "groove.h"
#include <orion/commdlg/project_gallery.h>
#include <time.h>

typedef struct { song_entry_t *rows; int count; } songs_dlg_t;

static int songs_reload(void *ctx,int *select,const char **status) {
  songs_dlg_t *st=ctx;
  free(st->rows);st->rows=NULL;st->count=0;
  database_t *db=g_app->songs_db;
  bool loaded=db && send_db_message(db,dbLoad,0,NULL);
  result_node_t *rows=loaded?(result_node_t *)send_db_message(db,dbFetch,MAKEDWORD(TABLE_SONGS,0),NULL):NULL;
  int n=count_result_list(rows);
  if(n) st->rows=calloc((size_t)n,sizeof(*st->rows));
  if(n && !st->rows) *status="Jamsheet's song storage is unavailable on this device.";
  for(result_node_t *row=rows;row && st->rows;row=row->next) {
    st->rows[st->count]=*(const song_entry_t *)row->data;
    if(*select<0 && !strcmp(g_app->filename,st->rows[st->count].path)) *select=st->count;
    st->count++;
  }
  free_result_list(rows);
  if(!loaded) *status="Jamsheet's song storage is unavailable on this device.";
  if(*select>=st->count) *select=st->count-1;
  return st->count;
}
static bool songs_describe(void *ctx,int index,window_t *preview,char *name,size_t nc,char *note,size_t dc) {
  song_entry_t *song=&((songs_dlg_t *)ctx)->rows[index];
  snprintf(name,nc,"%s",song->name);
  char iso[16]="",when[32],bpm[16],bars[16];
  time_t modified=(time_t)song->modified;struct tm *tm=localtime(&modified);
  if(tm) strftime(iso,sizeof(iso),"%Y-%m-%d",tm);
  ui_format_date(iso,when,sizeof(when));
  ui_format_number(song->bpm,0,bpm,sizeof(bpm));ui_format_number(song->bars,0,bars,sizeof(bars));
  if(!song->bpm) snprintf(note,dc,ui_tr("Unreadable song  -  %s"),when);
  else if(!song->bars) snprintf(note,dc,ui_tr("%s BPM  -  empty  -  %s"),bpm,when);
  else snprintf(note,dc,ui_tr("%s BPM  -  Bars: %s  -  %s"),bpm,bars,when);
  send_message(preview,grPreviewSetSong,0,(void *)song->path);
  return song->bpm!=0;
}
static bool songs_activate(void *ctx,window_t *win,int index) {
  if(!app_confirm_replace_song(win)) return false;
  if(index<0) {app_new_song();return true;}
  if(app_open_song(((songs_dlg_t *)ctx)->rows[index].path)) return true;
  message_box(win,ui_tr("Could not open this Jamsheet song. The file may be damaged or use an unsupported version."),ui_tr("Open failed"),MB_OK);
  return false;
}
static bool songs_remove(void *ctx,window_t *win,int index) {
  song_entry_t *row=&((songs_dlg_t *)ctx)->rows[index];
  char prompt[256];snprintf(prompt,sizeof(prompt),ui_tr("Delete \"%s\"? This cannot be undone."),row->name);
  if(message_box(win,prompt,ui_tr("Delete Song"),MB_YESNO)!=IDYES) return false;
  if(!send_db_message(g_app->songs_db,dbDelete,TABLE_SONGS,(void *)(intptr_t)row->id)) {
    message_box(win,ui_tr("Could not delete this song."),ui_tr("Delete failed"),MB_OK);return false;
  }
  if(!strcmp(g_app->filename,row->path)) {g_app->filename[0]=0;g_app->song_dirty=true;}
  return true;
}
static void songs_dispose(void *ctx) {songs_dlg_t *st=ctx;free(st->rows);free(st);}
static project_gallery_config_t songs_config(void) {
  return (project_gallery_config_t){
    .title="My Songs",.new_title="New Song",.new_detail="Start with an empty song",
    .empty_text="Your saved songs will appear here.",.preview_class="GrooveSongPreview",
    .preview_kind=PG_PREVIEW_WIDE,.heading=true,
    .context=calloc(1,sizeof(songs_dlg_t)),.reload=songs_reload,.describe=songs_describe,
    .activate=songs_activate,.remove=songs_remove,.dispose=songs_dispose,
  };
}
bool app_show_songs(window_t *owner) {
  if(!g_app) return false;
  project_gallery_config_t cfg=songs_config();
  return cfg.context && project_gallery_dialog(owner,&cfg);
}
bool app_show_startup_songs(window_t *owner) {
  if(!g_app) return false;
  project_gallery_config_t cfg=songs_config();
  return cfg.context && project_gallery_startup(owner,&cfg)!=NULL;
}
