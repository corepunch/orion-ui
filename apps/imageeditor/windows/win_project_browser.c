// My Projects: bounded, newest-first PTF gallery from PencilTest's own
// Documents folder. Cards use shared TileGrid, Card and ImageView controls.
#include "imageeditor.h"
#include <orion/user/gdi.h>
#include <orion/commdlg/project_gallery.h>
#include <time.h>

#if IMAGEEDITOR_BW
#define PENCIL_PROJECT_LIMIT 24
#define PENCIL_PREVIEW_EDGE 192

typedef struct { char path[MAX_FILENAME]; char name[256]; time_t modified; uint16_t example; } pencil_project_entry_t;
typedef struct {
  char directory[MAX_FILENAME];
  pencil_project_entry_t rows[PENCIL_PROJECT_LIMIT + 6];
  int count, total;
  bool include_examples, startup;
} pencil_project_browser_t;

bool pencil_project_directory(char *path,size_t cap) {
#if defined(__APPLE__) && TARGET_OS_IOS
  const char *root=axIOSDocumentsDirectory();
  int n=root && *root?snprintf(path,cap,"%s",root):-1;
#else
  const char *root=axSettingsDirectory();
  int n=root && *root?snprintf(path,cap,"%s/Projects",root):-1;
  if(n>0 && (size_t)n<cap && !axPathExists(path) && !axMkDir(path)) return false;
#endif
  return n>0 && (size_t)n<cap;
}

static int pencil_project_compare(const void *pa, const void *pb) {
  const pencil_project_entry_t *a = pa, *b = pb;
  if (a->modified != b->modified) return a->modified > b->modified ? -1 : 1;
  return strcasecmp(a->name, b->name);
}

static bool_t pencil_project_scan(const AXdirent *entry, void *userdata) {
  pencil_project_browser_t *st = userdata;
  size_t n = strlen(entry->name);
  if (entry->is_directory || entry->is_hidden || n <= 4 || strcasecmp(entry->name + n - 4, ".ptf")) return TRUE;
  pencil_project_entry_t row = {0};
  int len = snprintf(row.path, sizeof(row.path), "%s/%s", st->directory, entry->name);
  if (len <= 0 || (size_t)len >= sizeof(row.path)) return TRUE;
  snprintf(row.name, sizeof(row.name), "%.*s", (int)(n - 4), entry->name);
  row.modified = entry->modified;
  st->total++;
  int at = st->count;
  if (at == PENCIL_PROJECT_LIMIT) {
    if (pencil_project_compare(&row, &st->rows[at - 1]) >= 0) return TRUE;
    at--;
  } else st->count++;
  st->rows[at] = row;
  qsort(st->rows, (size_t)st->count, sizeof(st->rows[0]), pencil_project_compare);
  return TRUE;
}


static int projects_reload(void *ctx,int *select,const char **status) {
  pencil_project_browser_t *st=ctx;
  st->count=st->total=0;
  bool scanned=st->directory[0] && axListDir(st->directory,pencil_project_scan,st);
  if(!scanned) *status="Project storage is unavailable. Use Browse to open a file.";
  else if(st->total>st->count) *status="Showing recent projects. Browse to see all files.";
  if(st->include_examples) {
    for(int i=0;i<ARRAY_LEN(MENU_FILE_EXAMPLES_ITEMS);i++) {
      const menu_item_t *item=&MENU_FILE_EXAMPLES_ITEMS[i];
      if(!imageeditor_coloring_example_available(item->id)) continue;
      pencil_project_entry_t *row=&st->rows[st->count];
      memset(row,0,sizeof(*row));
      if(!imageeditor_coloring_example_path(item->id,row->path)) continue;
      row->example=item->id;snprintf(row->name,sizeof(row->name),"%s",ui_tr(item->label));st->count++;
    }
  }
  if(*select>=st->count) *select=st->count-1;
  return st->count;
}

static bool projects_describe(void *ctx,int index,window_t *preview,char *name,size_t nc,char *note,size_t dc) {
  pencil_project_entry_t *row=&((pencil_project_browser_t *)ctx)->rows[index];
  snprintf(name,nc,"%s",row->name);
  char iso[16]="",when[32],frames[16];
  struct tm *tm=localtime(&row->modified);
  if(tm) strftime(iso,sizeof(iso),"%Y-%m-%d",tm);
  ui_format_date(iso,when,sizeof(when));
  pencil_preview_info_t info={0};
  int w,h;uint8_t *rgba=flc_project_preview(row->path,PENCIL_PREVIEW_EDGE,&w,&h,&info);
  bool has_preview=false;
  if(rgba) {
    bitmap_t *bitmap=bitmap_create(w,h,rgba);free(rgba);
    if(bitmap) {has_preview=send_message(preview,imageSetBitmap,0,bitmap);if(!has_preview) bitmap_free(bitmap);}
  }
  if(!has_preview) send_message(preview,btnSetIconName,0,"media-image");
  const char *label=row->example?ui_tr("Coloring example"):when;
  if(has_preview && info.frame_count) {
    ui_format_number(info.frame_count,0,frames,sizeof(frames));
    snprintf(note,dc,ui_tr("%s frames  ·  %s"),frames,label);
  } else snprintf(note,dc,ui_tr("Preview unavailable  ·  %s"),label);
  return true; // large or unpreviewable files remain available to the regular opener
}
static void projects_tutorial(pencil_project_browser_t *st) {
#if IMAGEEDITOR_RIBBON
  if(st->startup && g_app->active_doc)
    tutorial_start_once(g_app->ribbon_win,&imageeditor_first_animation_tutorial);
#endif
}
static bool projects_activate(void *ctx, window_t *win, int index) {
  pencil_project_browser_t *st = ctx;
  bool opened;
  if (index < 0) {
    int w, h;
    imageeditor_default_canvas_size(&w, &h);
    if (!show_size_dialog(win, "New Image", &w, &h)) return false;
    if (st->startup) show_window(g_app->chrome_win, true);
    opened = create_document(NULL, w, h) != NULL;
  } else {
    if (st->startup) show_window(g_app->chrome_win, true);
    if (st->rows[index].example)
      opened = imageeditor_open_coloring_example(st->rows[index].example, win);
    else {
      opened = imageeditor_open_file_path(st->rows[index].path);
      if (!opened)
        message_box(win, ui_tr("Could not open this file. It may be damaged or use an unsupported format."),
                    ui_tr("Open failed"), MB_OK);
    }
  }
  if (opened) projects_tutorial(st);
  else if (st->startup) {
    show_window(g_app->chrome_win, false);
    update_maximized_window(win);
  }
  return opened;
}
static bool projects_browse(void *ctx, window_t *win) {
  pencil_project_browser_t *st = ctx;
  char path[MAX_FILENAME] = "";
  if (!show_file_picker(win, false, path, sizeof(path))) return false;
  if (st->startup) show_window(g_app->chrome_win, true);
  if (!imageeditor_open_file_path(path)) {
    if (st->startup) {
      show_window(g_app->chrome_win, false);
      update_maximized_window(win);
    }
    message_box(win, ui_tr("Could not open this file. It may be damaged or use an unsupported format."),
                ui_tr("Open failed"), MB_OK);
    return false;
  }
  projects_tutorial(st);
  return true;
}
static bool projects_can_remove(void *ctx,int index) {
  pencil_project_entry_t *row=&((pencil_project_browser_t *)ctx)->rows[index];
  if(row->example) return false;
  for(canvas_doc_t *doc=g_app->docs;doc;doc=doc->next) if(!strcmp(doc->filename,row->path)) return false;
  return true;
}
static bool projects_remove(void *ctx,window_t *win,int index) {
  if(!projects_can_remove(ctx,index)) return false;
  pencil_project_entry_t *row=&((pencil_project_browser_t *)ctx)->rows[index];
  char prompt[512];snprintf(prompt,sizeof(prompt),ui_tr("Delete \"%s\"? This cannot be undone."),row->name);
  if(message_box(win,prompt,ui_tr("Delete Project"),MB_YESNO)!=IDYES) return false;
  if(remove(row->path)==0) return true;
  message_box(win,ui_tr("Could not delete this project."),ui_tr("Delete failed"),MB_OK);return false;
}
static void projects_dispose(void *ctx) {
  pencil_project_browser_t *st=ctx;
  if (st->startup && g_app) {
    g_app->project_gallery_win = NULL;
    if (g_app->chrome_win && is_window(g_app->chrome_win) && !window_is_visible(g_app->chrome_win))
      show_window(g_app->chrome_win, true);
  }
  free(st);
}
bool pencil_project_show_directory(window_t *owner,const char *directory,bool startup,bool include_examples) {
  pencil_project_browser_t *st=calloc(1,sizeof(*st));
  if(!st) return false;
  if(directory && strlen(directory)<sizeof(st->directory)) snprintf(st->directory,sizeof(st->directory),"%s",directory);
  st->startup=startup;st->include_examples=include_examples;
  project_gallery_config_t cfg={
    .title="My Projects",.new_title="New Project",.new_detail="Start with a blank animation",
    .empty_text="Your saved PencilTest projects will appear here.",
    .preview_kind=PG_PREVIEW_DOCUMENT,.context=st,
    .reload=projects_reload,.describe=projects_describe,.activate=projects_activate,.browse=projects_browse,
    .remove=projects_remove,.can_remove=projects_can_remove,.dispose=projects_dispose
  };
  if (startup) {
    // The registered app workspace only reserves visible chrome. Hide the
    // editor root before maximizing the welcome (no document to edit yet).
    show_window(g_app->chrome_win, false);
    g_app->project_gallery_win = project_gallery_startup(owner, &cfg);
    if (!g_app->project_gallery_win) show_window(g_app->chrome_win, true);
    return g_app->project_gallery_win != NULL;
  }
  return project_gallery_dialog(owner,&cfg);
}
// Finder / Files open-in bypass the welcome and restore the editor before
// document creation so the existing fit-on-open sees its real viewport.
bool pencil_project_open_explicit(const char *path) {
  window_t *welcome = g_app ? g_app->project_gallery_win : NULL;
  if (welcome && is_window(welcome)) show_window(g_app->chrome_win, true);
  bool opened = imageeditor_open_file_path(path);
  if (welcome && is_window(welcome)) {
    if (opened) {
      destroy_window(welcome);
#if IMAGEEDITOR_RIBBON
      tutorial_start_once(g_app->ribbon_win, &imageeditor_first_animation_tutorial);
#endif
    } else {
      show_window(g_app->chrome_win, false);
      update_maximized_window(welcome);
    }
  }
  return opened;
}
bool pencil_project_show(window_t *owner,bool startup) {
  char path[MAX_FILENAME]="";
  if(!pencil_project_directory(path,sizeof(path))) path[0]=0;
  return pencil_project_show_directory(owner,path,startup,true);
}
#endif
