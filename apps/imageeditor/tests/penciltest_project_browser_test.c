#define IMAGEEDITOR_BW 1
#define IMAGEEDITOR_BW_RETINA
#define SHAREDIR "../share/imageeditor"
#include "test_framework.h"
#include "test_env.h"
#include "test_graphics.h"
#include "apps/imageeditor/imageeditor.h"
#include "apps/imageeditor/commands/commands.h"
#include <orion/commdlg/project_gallery.h>
#include <orion/user/svg_icon_loader.h>
#include <sys/stat.h>
#include <utime.h>

app_state_t *g_app;
int g_bw_retina_scale = 1;
static char dir[512], project_path[600];

static void test_middle_frame(void) {
  TEST("PTF thumbnail is the genuine middle exposure and does not open or modify a project");
  canvas_doc_t *doc = create_document(NULL, 16, 8);
  ASSERT_NOT_NULL(doc);
  ASSERT_TRUE(cmd_pencil_layer(doc, IE_LAYER_COLOR));
  const uint32_t colors[] = {MAKE_COLOR(10,20,30,255), MAKE_COLOR(80,90,100,255), MAKE_COLOR(120,130,140,255)};
  for (int i = 0; i < 3; i++) {
    doc->ipal.entries[i + 1] = colors[i];
    if (i) cmd_frame_add(doc, true);
    memset(doc->pixels, i + 1, 16 * 8);
  }
  ASSERT_EQUAL(doc->anim->frame_count, 3);
  ASSERT_TRUE(image_io_save(project_path, doc));
  int w, h; pencil_preview_info_t info;
  canvas_doc_t *before = g_app->active_doc;
  uint8_t *rgba = flc_project_preview(project_path, 192, &w, &h, &info);
  ASSERT_NOT_NULL(rgba); ASSERT_EQUAL(w, 16); ASSERT_EQUAL(h, 8);
  ASSERT_EQUAL(info.frame_count, 3); ASSERT_EQUAL(info.frame_index, 1);
  ASSERT_EQUAL(info.width, 16); ASSERT_EQUAL(info.height, 8);
  for (int i = 0; i < w*h; i++) {
    ASSERT_EQUAL(rgba[i*4], 80); ASSERT_EQUAL(rgba[i*4+1], 90); ASSERT_EQUAL(rgba[i*4+2], 100); ASSERT_EQUAL(rgba[i*4+3], 255);
  }
  free(rgba);
  ASSERT(g_app->active_doc == before, "preview does not replace active document");
  ASSERT_EQUAL(doc->anim->active_frame, 2);
  rgba = flc_project_preview(project_path, 4, &w, &h, &info);
  ASSERT_NOT_NULL(rgba); ASSERT_EQUAL(w, 4); ASSERT_EQUAL(h, 2); free(rgba);
  close_document(doc);
  PASS();
}

static void test_preview_background(void) {
  TEST("thumbnail includes a saved background picture and remains bounded");
  canvas_doc_t *doc = create_document(NULL, 8, 8);
  ASSERT_NOT_NULL(doc);
  bg_image_t *img = bg_image_new(8, 8);
  ASSERT_NOT_NULL(img);
  for (int i = 0; i < 64; i++) { img->pixels[i*4] = 17; img->pixels[i*4+1] = 98; img->pixels[i*4+2] = 222; img->pixels[i*4+3] = 255; }
  ASSERT_TRUE(cmd_background_set_image(doc, img));
  bg_image_release(img);
  char path[600]; snprintf(path, sizeof(path), "%s/background.ptf", dir);
  ASSERT_TRUE(image_io_save(path, doc));
  int w, h; pencil_preview_info_t info;
  uint8_t *rgba = flc_project_preview(path, 4, &w, &h, &info);
  ASSERT_NOT_NULL(rgba); ASSERT_EQUAL(w,4); ASSERT_EQUAL(h,4);
  ASSERT_EQUAL(rgba[0],17); ASSERT_EQUAL(rgba[1],98); ASSERT_EQUAL(rgba[2],222); ASSERT_EQUAL(rgba[3],255);
  free(rgba); close_document(doc);
  // Earlier corruption remains a placeholder, not a document open.
  FILE *fp = fopen(path, "wb"); ASSERT_NOT_NULL(fp); fputs("bad", fp); fclose(fp);
  ASSERT_NULL(flc_project_preview(path, 192, &w, &h, &info)); ASSERT_EQUAL(w,0); ASSERT_EQUAL(h,0);
  PASS();
}

static window_t *startup_browser(const char *folder,bool examples) {
  if(!pencil_project_show_directory(g_app->chrome_win,folder,true,examples)) return NULL;
  return g_app->project_gallery_win;
}
static void cancel_modal_gallery(window_t *win, uint32_t msg, uint32_t wp, void *lp, void *ud) {
  (void)msg; (void)wp; (void)lp; (void)ud;
  if (!win->parent && !strcmp(win->title, "My Projects"))
    post_message(win, evCommand, MAKEDWORD(PG_CANCEL, btnClicked), NULL);
}

static void test_project_gallery(void) {
  TEST("startup gallery includes New, lists only PTFs, selects newest, opens via real preview hit");
  char path[600];snprintf(path,sizeof(path),"%s/readme.txt",dir);
  FILE *fp=fopen(path,"wb");ASSERT_NOT_NULL(fp);fputs("notes",fp);fclose(fp);
  snprintf(path,sizeof(path),"%s/.hidden.ptf",dir);fp=fopen(path,"wb");ASSERT_NOT_NULL(fp);fclose(fp);
  snprintf(path,sizeof(path),"%s/background.ptf",dir);struct utimbuf times={1,1};ASSERT_EQUAL(utime(path,&times),0);
  window_t *win=startup_browser(dir,false);ASSERT_NOT_NULL(win);
  window_t *grid=get_window_item(win,PG_GRID);
  ASSERT_FALSE(window_has_state(g_app->chrome_win,WINDOW_STATE_VISIBLE));
  ASSERT_TRUE(window_is_visible(win));
  ASSERT_EQUAL(send_message(grid,tgGetSelection,0,NULL),1);
  ASSERT_STR_EQUAL(get_window_item(grid->children,PG_TITLE)->title,"New Project");
  ASSERT_STR_EQUAL(get_window_item(grid->children->next,PG_TITLE)->title,"middle");
  ASSERT_STR_EQUAL(get_window_item(grid->children->next->next,PG_TITLE)->title,"background");
  ASSERT_NULL(grid->children->next->next->next);
  ASSERT_TRUE(window_is_enabled(get_window_item(win,PG_OPEN)));
  ASSERT_TRUE(window_is_enabled(get_window_item(win,PG_BROWSE)));
  ASSERT_FALSE(window_has_state(get_window_item(win,PG_CANCEL),WINDOW_STATE_VISIBLE));
  window_t *card=grid->children->next,*preview=get_window_item(card,PG_PREVIEW),*hit=preview;
  send_message(preview,evHitTest,MAKEDWORD(10,10),&hit);ASSERT(hit==card,"bitmap preview forwards hit to its card");
  send_message(card,evLeftButtonDown,MAKEDWORD(10,10),NULL);
  ASSERT_EQUAL(send_message(grid,tgGetSelection,0,NULL),1);
  send_message(win,evCommand,MAKEDWORD(PG_OPEN,btnClicked),NULL);
  ASSERT_FALSE(is_window(win));ASSERT_NULL(g_app->project_gallery_win);
  ASSERT_TRUE(window_has_state(g_app->chrome_win,WINDOW_STATE_VISIBLE));
  ASSERT_NOT_NULL(g_app->active_doc);ASSERT_EQUAL(g_app->active_doc->anim->frame_count,3);
  ASSERT_STR_EQUAL(g_app->active_doc->filename,project_path);
  // A modal Open browser cancels back to the same still-open editable document.
  canvas_doc_t *active=g_app->active_doc;
  register_window_hook(evCreate,cancel_modal_gallery,NULL);
  g_ui_runtime.running=true;
  ASSERT_FALSE(pencil_project_show_directory(g_app->menubar_win,dir,false,false));
  g_ui_runtime.running=false;
  deregister_window_hook(evCreate,cancel_modal_gallery,NULL);
  ASSERT(g_app->active_doc==active,"modal cancel preserves the active document");
  ASSERT_TRUE(window_has_state(g_app->chrome_win,WINDOW_STATE_VISIBLE));
  close_document(active);
  // An explicit OS open-in wins over a startup gallery and uses normal fit.
  win=startup_browser(dir,false);ASSERT_NOT_NULL(win);
  ASSERT_FALSE(pencil_project_open_explicit("/nonexistent/project.ptf"));
  ASSERT_TRUE(is_window(win) && window_is_visible(win));
  ASSERT_FALSE(window_has_state(g_app->chrome_win,WINDOW_STATE_VISIBLE));
  ASSERT_TRUE(pencil_project_open_explicit(project_path));
  ASSERT_FALSE(is_window(win));ASSERT_NULL(g_app->project_gallery_win);
  active=g_app->active_doc;ASSERT_NOT_NULL(active);
  irect16_t viewport=get_client_rect(active->canvas_win);frect_t bounds=window_view_bounds(active->canvas_win);
  ASSERT_TRUE(bounds.w<=viewport.w+0.01f && bounds.h<=viewport.h+0.01f);
  ASSERT_TRUE(fminf(fabsf(bounds.w-viewport.w),fabsf(bounds.h-viewport.h))<0.01f || window_view_zoom(active->canvas_win)>=31.99f);
  ASSERT_TRUE(window_has_state(g_app->chrome_win,WINDOW_STATE_VISIBLE));
  close_document(active);
  char empty[600];snprintf(empty,sizeof(empty),"%s/empty",dir);ASSERT_TRUE(axMkDir(empty));
  win=startup_browser(empty,false);ASSERT_NOT_NULL(win);
  grid=get_window_item(win,PG_GRID);
  ASSERT_NOT_NULL(grid->children);ASSERT_NULL(grid->children->next);
  ASSERT_TRUE(window_is_enabled(get_window_item(win,PG_OPEN)));
  ASSERT_TRUE(window_is_enabled(get_window_item(win,PG_BROWSE)));
  ASSERT_FALSE(window_is_enabled(get_window_item(win,PG_DELETE)));
  send_message(win,evCommand,MAKEDWORD(PG_CANCEL,btnClicked),NULL);
  ASSERT_TRUE(is_window(win));destroy_window(win);
  ASSERT_NULL(g_app->project_gallery_win);
  rmdir(empty);remove(project_path);remove(path);
  snprintf(path,sizeof(path),"%s/readme.txt",dir);remove(path);
  snprintf(path,sizeof(path),"%s/.hidden.ptf",dir);remove(path);
  PASS();
}

typedef struct { int attempts; } cancel_browse_ctx_t;
static int empty_reload(void *ctx,int *selection,const char **status) {(void)ctx;(void)selection;(void)status;return 0;}
static bool unused_describe(void *ctx,int i,window_t *preview,char *name,size_t nc,char *note,size_t dc) {
  (void)ctx;(void)i;(void)preview;(void)name;(void)nc;(void)note;(void)dc;return false;
}
static bool cancel_activate(void *ctx,window_t *win,int i) {(void)ctx;(void)win;(void)i;return false;}
static bool cancel_browse(void *ctx,window_t *win) {(void)win;((cancel_browse_ctx_t *)ctx)->attempts++;return false;}
static void test_browse_cancel(void) {
  TEST("shared startup gallery remains available after Browse cancellation");
  cancel_browse_ctx_t ctx={0};
  project_gallery_config_t cfg={.title="My Projects",.new_title="New Project",.new_detail="Start with a blank animation",
    .empty_text="Your saved PencilTest projects will appear here.",.preview_kind=PG_PREVIEW_DOCUMENT,
    .context=&ctx,.reload=empty_reload,.describe=unused_describe,.activate=cancel_activate,.browse=cancel_browse};
  window_t *win=project_gallery_startup(g_app->chrome_win,&cfg);ASSERT_NOT_NULL(win);
  send_message(win,evCommand,MAKEDWORD(PG_BROWSE,btnClicked),NULL);
  ASSERT_EQUAL(ctx.attempts,1);ASSERT_TRUE(is_window(win));ASSERT_TRUE(window_is_enabled(get_window_item(win,PG_OPEN)));
  destroy_window(win);PASS();
}
static bool capture_gallery(window_t *win,const char *path) {
  g_ui_runtime.running=true;
  send_message(win,evNCPaint,0,NULL);send_message(win,evPaint,0,NULL);
  g_ui_runtime.running=false;
  uint8_t *rgba=NULL;int w=0,h=0;
  if(!window_capture(win,&rgba,&w,&h)) return false;
  bool saved=save_image_png(path,rgba,w,h);free(rgba);return saved;
}

static void test_packaged_examples(void) {
  TEST("packaged coloring templates cannot be deleted and open as unsaved drawings");
  int count=0;
  for(int i=0;i<ARRAY_LEN(MENU_FILE_EXAMPLES_ITEMS);i++) count+=imageeditor_coloring_example_available(MENU_FILE_EXAMPLES_ITEMS[i].id);
  if(!count) {SKIP("external coloring example pack not staged");}
  window_t *win=startup_browser(dir,true);ASSERT_NOT_NULL(win);
  window_t *grid=get_window_item(win,PG_GRID);
  ASSERT_EQUAL(send_message(grid,tgGetSelection,0,NULL),1);
  ASSERT_FALSE(window_is_enabled(get_window_item(win,PG_DELETE)));
  const char *portrait=getenv("PENCILTEST_WELCOME_PORTRAIT");
  if(portrait) {
    ui_update_screen_size(1024*UI_WINDOW_SCALE,1366*UI_WINDOW_SCALE);
    resize_window(win,1024,1366);window_layout_sync(win);ASSERT_TRUE(capture_gallery(win,portrait));
  }
  const char *desktop=getenv("PENCILTEST_WELCOME_DESKTOP");
  if(desktop) {
    ui_update_screen_size(1280*UI_WINDOW_SCALE,800*UI_WINDOW_SCALE);
    resize_window(win,1280,800);window_layout_sync(win);ASSERT_TRUE(capture_gallery(win,desktop));
  }
  send_message(win,evCommand,MAKEDWORD(PG_DELETE,btnClicked),NULL);
  ASSERT_TRUE(is_window(win));
  send_message(win,evCommand,MAKEDWORD(PG_OPEN,btnClicked),NULL);
  ASSERT_FALSE(is_window(win));ASSERT_NOT_NULL(g_app->active_doc);ASSERT_EQUAL(g_app->active_doc->filename[0],0);
  close_document(g_app->active_doc);
  ui_update_screen_size(768*UI_WINDOW_SCALE,1024*UI_WINDOW_SCALE);
  PASS();
}

static void test_real_preview_pack(const char *folder) {
  TEST("selected real PencilTest project pack produces bounded middle-frame thumbnails");
  const char *names[] = {"bouncing-ball.ptf", "gremlin-alarm.ptf", "moon-moth.ptf", "rabbit-door.ptf", "expressive-man.ptf", "man-and-rabbit.ptf"};
  for (int i = 0; i < ARRAY_LEN(names); i++) {
    char path[600]; snprintf(path, sizeof(path), "%s/%s", folder, names[i]);
    int w,h; pencil_preview_info_t info;
    uint8_t *rgba = flc_project_preview(path, 192, &w, &h, &info);
    ASSERT_NOT_NULL(rgba); ASSERT_TRUE(w > 0 && h > 0 && w <= 192 && h <= 192);
    ASSERT_EQUAL(info.frame_index, info.frame_count / 2);
    bool different = false;
    for (int p = 1; p < w*h; p++) if (memcmp(rgba, rgba + 4*p, 4)) { different = true; break; }
    ASSERT_TRUE(different);
    printf("\n    %s %d/%d (%dx%d)\n", names[i], info.frame_index + 1, info.frame_count, w, h);
    free(rgba);
  }
  // Populate a temporary directory with 26 project copies (24 shown + 6
  // templates). Measure synchronous cold creation with the real preview codec.
  char benchmark[600];snprintf(benchmark,sizeof(benchmark),"%s/benchmark",dir);ASSERT_TRUE(axMkDir(benchmark));
  for (int i=0;i<26;i++) {
    char src[600],dst[700];snprintf(src,sizeof(src),"%s/%s",folder,names[i%6]);
    snprintf(dst,sizeof(dst),"%s/Project %02d.ptf",benchmark,i);
    FILE *in=fopen(src,"rb"),*out=fopen(dst,"wb");ASSERT_NOT_NULL(in);ASSERT_NOT_NULL(out);
    uint8_t bytes[16384];size_t n;while((n=fread(bytes,1,sizeof(bytes),in))>0) ASSERT_EQUAL(fwrite(bytes,1,n,out),n);
    fclose(in);fclose(out);
  }
  int templates=0;for(int i=0;i<ARRAY_LEN(MENU_FILE_EXAMPLES_ITEMS);i++) templates+=imageeditor_coloring_example_available(MENU_FILE_EXAMPLES_ITEMS[i].id);
  longTime_t started=axGetMilliseconds();
  window_t *bench=startup_browser(benchmark,true);ASSERT_NOT_NULL(bench);
  int tiles=0;for(window_t *card=get_window_item(bench,PG_GRID)->children;card;card=card->next) tiles++;
  ASSERT_EQUAL(tiles,25+templates);
  longTime_t populated=axGetMilliseconds()-started;
  printf("\n    Cold gallery: %d saved + %d templates + New in %lld ms\n",24,templates,(long long)populated);
  ASSERT_TRUE(window_is_enabled(get_window_item(bench,PG_OPEN)) && window_is_enabled(get_window_item(bench,PG_BROWSE)));
  destroy_window(bench);
  for(int i=0;i<26;i++) {char file[700];snprintf(file,sizeof(file),"%s/Project %02d.ptf",benchmark,i);remove(file);}
  rmdir(benchmark);
  const char *screenshot=getenv("PENCILTEST_PREVIEW_SCREENSHOT");
  if(screenshot) {
    window_t *win=startup_browser(folder,false);ASSERT_NOT_NULL(win);
    int tiles=0;for(window_t *card=get_window_item(win,PG_GRID)->children;card;card=card->next) tiles++;
    ASSERT_EQUAL(tiles,7);
    ASSERT_TRUE(capture_gallery(win,screenshot));destroy_window(win);
  }
  PASS();
}

int main(void) {
  TEST_START("PencilTest project gallery");
  snprintf(dir, sizeof(dir), "/tmp/orion-pencils-XXXXXX"); if (!mkdtemp(dir)) return 1;
  snprintf(project_path, sizeof(project_path), "%s/middle.ptf", dir);
  if (!test_graphics_init(768, 1024)) return 1;
  test_env_init(); svg_add_icons_dir(0,"share/icons"); svg_add_icons_dir(0,"apps/imageeditor/share/icons"); ui_update_screen_size(768 * UI_WINDOW_SCALE, 1024 * UI_WINDOW_SCALE);
  g_app = calloc(1, sizeof(*g_app)); g_app->current_tool = ID_TOOL_PENCIL;
  create_pencil_ribbon(0);
  test_middle_frame(); test_preview_background(); test_project_gallery(); test_browse_cancel(); test_packaged_examples();
  const char *pack = getenv("PENCILTEST_PREVIEW_TEST_DIR");
  if (pack) test_real_preview_pack(pack);
  while (g_app->docs) close_document(g_app->docs);
  test_env_shutdown(); free(g_app); g_app = NULL; rmdir(dir); test_graphics_shutdown();
  TEST_END();
}
