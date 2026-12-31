// Canonical project welcome/picker layout, expressed as ordinary form controls.
#include "project_gallery.h"
#include "commdlg.h"
#include <orion/commctl/commctl.h>

static const form_ctrl_def_t actions[] = {
  {.class_name="Button", .id=PG_BROWSE,.name="browse",.text="Browse…",.size={0,44}},
  {.class_name="Button", .id=PG_DELETE,.name="delete",.text="Delete",.size={0,44}},
  {.class_name="Space",.name="flex"},
  {.class_name="Button",.id=PG_CANCEL,.name="cancel",.text="Cancel",.size={0,44}},
  {.class_name="Button",.id=PG_OPEN,.name="open",.text="Open",.size={0,44},.flags=BUTTON_DEFAULT},
};
#define PG_HEADING 31009
#define PG_TILE_WIDTH 220
static int gallery_preview_height(const project_gallery_config_t *cfg) {
  return cfg->preview_kind == PG_PREVIEW_WIDE ? 84 : 132;
}
static const form_ctrl_def_t children[] = {
  {.class_name="Label",.id=PG_HEADING,.name="heading",.font=LABEL_TITLE,.font_set=true},
  {.class_name="TileGrid",.id=PG_GRID,.name="projects",.flags=WINDOW_NOTITLE|WINDOW_NOFILL|WINDOW_VSCROLL|WINDOW_FLEXSPACE,
    .layout_spacing=8,.padding={8,8,8,8}},
  {.class_name="Label",.id=PG_EMPTY,.name="empty",.color=brTextSecondary,.color_set=true},
  {.class_name="StackView",.name="actions",.flags=WINDOW_STACK_HORIZONTAL,.layout_spacing=6,
    .children=actions,.child_count=ARRAY_LEN(actions),.v_align=LAYOUT_ALIGN_START},
};
static const form_def_t gallery_form = {
  .name="Projects",.id="project_gallery",.width=700,.height=460,.flags=WINDOW_AUTO_LAYOUT,
  .layout_spacing=8,.padding={12,12,12,12},.children=children,.child_count=ARRAY_LEN(children),
};
typedef struct {
  project_gallery_config_t config;
  bool startup;
  int count;
  int *indices;
  bool *openable;
} gallery_state_t;
typedef struct { project_gallery_config_t config; bool startup; bool consumed; } gallery_args_t;

static void gallery_update(window_t *win, gallery_state_t *st) {
  int tile=(int)send_message(get_window_item(win,PG_GRID),tgGetSelection,0,NULL);
  bool selected=tile>=0 && tile<st->count;
  enable_window(get_window_item(win,PG_OPEN),selected && st->openable[tile]);
  enable_window(get_window_item(win,PG_DELETE),selected && st->indices[tile]>=0 && (!st->config.can_remove || st->config.can_remove(st->config.context,st->indices[tile])));
}

static window_t *gallery_card(window_t *grid, gallery_state_t *st, int index, bool *can_open) {
  const project_gallery_config_t *cfg=&st->config;
  bool is_new=index<0;
  form_ctrl_def_t controls[]={
    {.class_name=is_new || !cfg->preview_class ? "ImageView" : cfg->preview_class,
      .id=PG_PREVIEW,.name="preview",.size={0,gallery_preview_height(cfg)},
      .icon=is_new ? "phosphor-plus" : NULL,.color=is_new ? brButtonInner : brWorkspaceBg,.color_set=true},
    {.class_name="Label",.id=PG_TITLE,.name="title",.font=LABEL_TEXT,.font_set=true},
    {.class_name="Label",.id=PG_DETAIL,.name="detail",.color=brTextSecondary,.color_set=true},
  };
  form_def_t card_form={.name="project_card",.id="project_card",.width=PG_TILE_WIDTH+12,
    .flags=WINDOW_NOTITLE|WINDOW_NOFILL|WINDOW_AUTO_LAYOUT,.layout_spacing=4,
    .children=controls,.child_count=ARRAY_LEN(controls)};
  window_t *card=create_window_from_form(&card_form,0,0,grid,win_card,grid->hinstance,NULL);
  if (!card) return NULL;
  label_create_params_t title={.color_index=brTextNormal,.font=LABEL_TEXT,.color_set=true,.truncate=true};
  label_create_params_t detail={.color_index=brTextSecondary,.font=LABEL_TEXT,.color_set=true,.truncate=true};
  send_message(get_window_item(card,PG_TITLE),lbSetStyle,0,&title);
  send_message(get_window_item(card,PG_DETAIL),lbSetStyle,0,&detail);
  char name[256]="", note[256]="";
  if (is_new) {
    snprintf(name,sizeof(name),"%s",ui_tr(cfg->new_title));
    snprintf(note,sizeof(note),"%s",ui_tr(cfg->new_detail));
    *can_open=true;
  } else *can_open=cfg->describe(cfg->context,index,get_window_item(card,PG_PREVIEW),name,sizeof(name),note,sizeof(note));
  set_window_item_text(card,PG_TITLE,"%s",name);
  set_window_item_text(card,PG_DETAIL,"%s",note);
  snprintf(card->title,sizeof(card->title),"%s",name);
  return card;
}

static void gallery_rebuild(window_t *win,gallery_state_t *st,int select) {
  window_t *grid=get_window_item(win,PG_GRID);
  send_message(grid,tgClear,0,NULL);
  free(st->indices); free(st->openable); st->indices=NULL; st->openable=NULL; st->count=0;
  const char *status=NULL;
  int count=st->config.reload(st->config.context,&select,&status);
  count=MAX(0,count);
  if(select<0 && count>0) select=0;
  if (count>65534) count=65534; // TileGrid notifications contain 16-bit indices
  st->indices=calloc((size_t)count+1,sizeof(*st->indices));
  st->openable=calloc((size_t)count+1,sizeof(*st->openable));
  int tile=0;
  if (st->indices && st->openable) {
    for (int i=-1;i<count;i++) {
      if (!gallery_card(grid,st,i,&st->openable[st->count])) continue;
      if (i==select) tile=st->count;
      st->indices[st->count++]=i;
    }
  }
  set_window_item_text(win,PG_EMPTY,"%s",ui_tr(status ? status : st->config.empty_text));
  show_window(get_window_item(win,PG_EMPTY),status || count==0);
  window_layout_sync(win);
  send_message(grid,tgSetSelection,st->count ? tile : (uint32_t)-1,NULL);
  gallery_update(win,st);
}

static void gallery_activate(window_t *win,gallery_state_t *st,int tile) {
  if (tile>=0 && tile<st->count && st->openable[tile] &&
      st->config.activate(st->config.context,win,st->indices[tile])) end_dialog(win,1);
}

static result_t project_gallery_proc(window_t *win,uint32_t msg,uint32_t wp,void *lp) {
  gallery_state_t *st=win->userdata;
  switch(msg) {
    case evCreate: {
      gallery_args_t *args=lp;
      if (!args || !(st=allocate_window_data(win,sizeof(*st)))) return false;
      st->config=args->config; st->startup=args->startup; args->consumed=true;
      show_window(get_window_item(win,PG_HEADING),st->startup || st->config.heading);
      set_window_item_text(win,PG_HEADING,"%s",ui_tr(st->config.title));
      show_window(get_window_item(win,PG_BROWSE),st->config.browse!=NULL);
      show_window(get_window_item(win,PG_DELETE),st->config.remove!=NULL);
      show_window(get_window_item(win,PG_CANCEL),!st->startup);
      window_t *grid=get_window_item(win,PG_GRID);
      send_message(grid,tgSetMinTileWidth,PG_TILE_WIDTH,NULL);
      gallery_rebuild(win,st,-1); set_focus(grid);
      return true;
    }
    case evClose: return st && st->startup;
    case evCommand: {
      if (!st) return false;
      if (HIWORD(wp)==tgnActivate) {gallery_activate(win,st,LOWORD(wp));return true;}
      if (HIWORD(wp)==tgnSelChange) {gallery_update(win,st);return true;}
      if (HIWORD(wp)!=btnClicked) return false;
      int tile=(int)send_message(get_window_item(win,PG_GRID),tgGetSelection,0,NULL);
      switch(LOWORD(wp)) {
        case PG_OPEN: gallery_activate(win,st,tile); return true;
        case PG_BROWSE:
          if(st->config.browse && st->config.browse(st->config.context,win)) end_dialog(win,1);
          return true;
        case PG_DELETE:
          if(tile>=0 && tile<st->count && st->indices[tile]>=0 && st->config.remove && (!st->config.can_remove || st->config.can_remove(st->config.context,st->indices[tile])) &&
              st->config.remove(st->config.context,win,st->indices[tile]))
            gallery_rebuild(win,st,st->indices[tile]);
          return true;
        case PG_CANCEL: if(!st->startup) end_dialog(win,0); return true;
        default: return false;
      }
    }
    case evDestroy:
      if(st) {
        if(st->config.dispose) st->config.dispose(st->config.context);
        free(st->indices);free(st->openable);free(st);win->userdata=NULL;
      }
      return true;
    default: return false;
  }
}
static form_def_t gallery_def(const project_gallery_config_t *config, window_t *owner,bool startup) {
  form_def_t def=gallery_form;def.name=config->title;def.height=gallery_form.height+gallery_preview_height(config)-84;
  if (owner && !startup) {
    irect16_t area=get_client_rect(get_root_window(owner));
    def.width=MIN(def.width,MAX(280,area.w-24));
    def.height=MIN(def.height,MAX(240,area.h-24));
  }
  if(startup) def.flags|=WINDOW_NOCLOSE;
  return def;
}
bool project_gallery_dialog(window_t *owner,const project_gallery_config_t *config) {
  gallery_args_t args={*config,false,false};
  form_def_t form=gallery_def(config,owner,false);
  bool opened=show_dialog_from_form(&form,NULL,owner,project_gallery_proc,&args)==1;
  if(!args.consumed && config->dispose) config->dispose(config->context);
  return opened;
}
window_t *project_gallery_startup(window_t *owner,const project_gallery_config_t *config) {
  gallery_args_t args={*config,true,false};
  form_def_t form=gallery_def(config,owner,true);
  window_t *win=create_window_from_form(&form,0,0,NULL,project_gallery_proc,owner?owner->hinstance:0,&args);
  if(!win) {
    if(!args.consumed && config->dispose) config->dispose(config->context);
    return NULL;
  }
  if (owner && window_is_visible(owner)) window_set_owner(win, owner);
  show_window(win,true);maximize_window(win);
  return win;
}
