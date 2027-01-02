#include "test_framework.h"
#include "test_env.h"
#include "scener.h"
#include "model.h"
#include <orion/user/gdi.h>
#include <unistd.h>
#include <sys/stat.h>

app_state_t *g_app;

/* Objects share models placed by matrices; the geometry tests measure world space, so they read world copies
   (cached per object until the slot is reused). */
#define WORLD_MESH_SLOTS 16
static Mesh *world_mesh(SceneObj *o) {
  static struct { SceneObj *obj; Mesh *mesh; unsigned long long hash; int nverts; mat4 model; Mesh copy; } slot[WORLD_MESH_SLOTS];
  static int next;
  for (int i = 0; i < WORLD_MESH_SLOTS; i++)
    if (slot[i].obj == o && slot[i].mesh == o->mesh && o->mesh && slot[i].hash == o->mesh->hash && slot[i].nverts == o->mesh->nverts &&
        !memcmp(&slot[i].model, &o->model, sizeof(mat4))) return &slot[i].copy;
  int k = next++ % WORLD_MESH_SLOTS;
  mesh_free(&slot[k].copy);
  scene_obj_world_mesh(o, &slot[k].copy);
  slot[k].obj = o; slot[k].mesh = o->mesh; slot[k].model = o->model;
  slot[k].hash = o->mesh ? o->mesh->hash : 0; slot[k].nverts = o->mesh ? o->mesh->nverts : 0;
  return &slot[k].copy;
}

static const char *window_test_temp_dir(void);
static int window_test_load(Scene *s,const char *xml);

static void test_tool_commands_share_document_state(void) {
  TEST("scener tools: command IDs update the document source of truth");
  app_state_t app = {0};
  scene_doc_t doc = {0};
  g_app = &app;
  app.docs = app.active_doc = &doc;

  handle_menu_command(ID_TOOL_SELECT); ASSERT_EQUAL(doc.scene.editMode, EDIT_Q_SELECT); ASSERT_EQUAL(scener_active_tool(), ID_TOOL_SELECT);
  handle_menu_command(ID_TOOL_MOVE);   ASSERT_EQUAL(doc.scene.editMode, EDIT_W_MOVE);   ASSERT_EQUAL(scener_active_tool(), ID_TOOL_MOVE);
  handle_menu_command(ID_TOOL_ROTATE); ASSERT_EQUAL(doc.scene.editMode, EDIT_E_ROTATE); ASSERT_EQUAL(scener_active_tool(), ID_TOOL_ROTATE);
  handle_menu_command(ID_TOOL_SCALE);  ASSERT_EQUAL(doc.scene.editMode, EDIT_R_SCALE);  ASSERT_EQUAL(scener_active_tool(), ID_TOOL_SCALE);

  ASSERT_TRUE(scener_menubar_proc(NULL, evCommand, MAKEDWORD(ID_CREATE_BOX, btnClicked), NULL));
  ASSERT_EQUAL(doc.scene.createMode, ID_CREATE_BOX);
  ASSERT_TRUE(scener_menubar_proc(NULL, evCommand, MAKEDWORD(ID_TOOL_ROTATE, kAcceleratorNotification), NULL));
  ASSERT_EQUAL(doc.scene.createMode, 0);
  ASSERT_EQUAL(scener_active_tool(), ID_TOOL_ROTATE);

  g_app = NULL;
  PASS();
}

static void test_viewport_navigation(void) {
  TEST("viewport navigation preserves the pivot, pan offset and mouse capture");
  test_env_init();
  scene_doc_t doc = {0};
  app_state_t app = { .docs = &doc, .active_doc = &doc };
  g_app = &app;
  Scene *scene = &doc.scene;
  scene->worldUp = v3(0, 1, 0);
  scene->camPos = v3(1, 2, 13);
  scene->camLook = v3(1, 2, 3);
  ui_update_screen_size(800 * UI_WINDOW_SCALE, 600 * UI_WINDOW_SCALE);
  window_t *settings = create_window_from_form(&scener_viewport_navigation_form, 0, 0, NULL, scener_navigation_proc, 0, NULL);
  ASSERT_NOT_NULL(settings);
  window_layout_sync(settings);
  window_t *mouse = get_window_item(settings, ID_VIEWPORT_NAVIGATION_BINDINGS);
  ASSERT_TRUE(mouse && mouse->frame.h > 100);
  ASSERT_EQUAL(send_message(mouse, RVM_GETITEMCOUNT, 0, NULL), 12);
  int mouse_y = 0;
  while (mouse_y < mouse->frame.h && send_message(mouse, RVM_HITTEST, MAKEDWORD(180, mouse_y), NULL) != 0) mouse_y++;
  ASSERT_TRUE(mouse_y < mouse->frame.h);
  send_message(mouse, evLeftButtonDown, MAKEDWORD(180, mouse_y), NULL);
  send_message(mouse, evLeftButtonUp, MAKEDWORD(180, mouse_y), NULL);
  ASSERT_TRUE(g_ui_runtime.captured == mouse);
  ui_event_t shift = { .message = kEventModifiersChanged, .wParam = AX_MOD_SHIFT };
  dispatch_message(&shift);
  ui_event_t drag = { .message = kEventOtherButtonDown, .wParam = MAKEDWORD(180, mouse_y) };
  dispatch_message(&drag);
  send_message(mouse, evMouseMove, MAKEDWORD(200, 80), NULL);
  shift.wParam = 0;
  dispatch_message(&shift);
  send_message(mouse, evRightButtonUp, 0, NULL);
  ASSERT_EQUAL(scener_navigation_binding(0), NAV_ORBIT);
  ASSERT_TRUE(g_ui_runtime.captured == mouse);
  drag.message = kEventOtherButtonUp;
  dispatch_message(&drag);
  ASSERT_TRUE(g_ui_runtime.captured == NULL);
  ASSERT_EQUAL(scener_navigation_binding(0), NAV_PAN);
  ASSERT_EQUAL(scener_navigation_binding(1), NAV_ORBIT);
  ASSERT_EQUAL(scener_navigation_binding(4), NAV_FLY);
  send_message(mouse, evKeyDown, AX_KEY_ENTER, NULL);
  send_message(mouse, evRightButtonDown, 0, NULL);
  ui_event_t cancel = { .message = kEventKeyDown, .keyCode = AX_KEY_ESCAPE };
  dispatch_message(&cancel);
  send_message(mouse, evRightButtonUp, 0, NULL);
  ASSERT_TRUE(g_ui_runtime.captured == NULL);
  ASSERT_EQUAL(scener_navigation_binding(4), NAV_FLY);
  send_message(settings, evCommand, MAKEDWORD(ID_VIEWPORT_NAVIGATION_REMOVE_GESTURE, btnClicked), NULL);
  ASSERT_EQUAL(scener_navigation_binding(1), NAV_NONE);
  send_message(settings, evCommand, MAKEDWORD(ID_VIEWPORT_NAVIGATION_ADD_GESTURE, btnClicked), NULL);
  shift.wParam = AX_MOD_ALT | AX_MOD_CTRL;
  dispatch_message(&shift);
  send_message(mouse, evLeftButtonDown, 0, NULL);
  send_message(mouse, evLeftButtonUp, 0, NULL);
  ASSERT_EQUAL(scener_navigation_binding(10), NAV_ORBIT);
  ASSERT_EQUAL(scener_navigation_binding(8), NAV_ORBIT);
  ASSERT_TRUE(g_ui_runtime.captured == NULL);
  shift.wParam = 0;
  dispatch_message(&shift);
  send_message(get_window_item(settings, ID_VIEWPORT_NAVIGATION_INPUT_TABS), tcSetSelection, 1, NULL);
  window_layout_sync(settings);
  window_t *list = get_window_item(settings, ID_VIEWPORT_NAVIGATION_SHORTCUTS);
  ASSERT_TRUE(list && list->frame.h > 100);
  ASSERT_EQUAL(send_message(list, RVM_GETITEMCOUNT, 0, NULL), scener_default_accel_count + FLY_COUNT);
  int y = 0;
  while (y < list->frame.h && send_message(list, RVM_HITTEST, MAKEDWORD(260, y), NULL) != 0) y++;
  ASSERT_TRUE(y < list->frame.h);
  send_message(list, evLeftButtonDown, MAKEDWORD(260, y), NULL);
  send_message(list, evLeftButtonUp, MAKEDWORD(260, y), NULL);
  ASSERT_TRUE(g_ui_runtime.focused == list);
  accel_t ctrl = {FVIRTKEY | FCONTROL, AX_KEY_K, 0};
  ui_event_t press = { .message = kEventKeyDown, .wParam = AX_KEY_K | accel_modifiers(&ctrl) };
  dispatch_message(&press);
  ASSERT_TRUE(scener_install_shortcuts());
  const accel_t *binding = accel_find_cmd(app.accel, ID_FILE_NEW);
  ASSERT_TRUE(binding && binding->key == AX_KEY_K && binding->fVirt == ctrl.fVirt);
  ASSERT_NOT_NULL(accel_find_cmd(app.navigation_accel, ID_FILE_NEW));
  ASSERT_EQUAL(accel_find_cmd(app.navigation_accel, ID_FILE_NEW)->key, AX_KEY_K);
  send_message(list, evKeyDown, AX_KEY_DOWNARROW, NULL);
  send_message(list, evKeyDown, AX_KEY_ENTER, NULL);
  dispatch_message(&press);
  ASSERT_TRUE(scener_install_shortcuts());
  ASSERT_EQUAL(accel_find_cmd(app.accel, ID_FILE_OPEN)->key, AX_KEY_O);
  press.wParam |= AX_MOD_SHIFT;
  dispatch_message(&press);
  ASSERT_TRUE(scener_install_shortcuts());
  ASSERT_EQUAL(accel_find_cmd(app.accel, ID_FILE_OPEN)->fVirt, FVIRTKEY | FCONTROL | SCENER_ACCEL_SHIFT);
  send_message(list, RVM_SETSELECTION, scener_default_accel_count, NULL);
  send_message(list, evKeyDown, AX_KEY_ENTER, NULL);
  press.wParam = AX_KEY_I;
  dispatch_message(&press);
  ASSERT_EQUAL(scener_fly_key(FLY_FORWARD), AX_KEY_I);
  send_message(list, evKeyDown, AX_KEY_ENTER, NULL);
  send_message(list, evKeyDown, AX_KEY_ESCAPE, NULL);
  send_message(list, evKeyDown, AX_KEY_X, NULL);
  ASSERT_EQUAL(scener_fly_key(FLY_FORWARD), AX_KEY_I);
  send_message(list, RVM_SETSELECTION, scener_default_accel_count + FLY_FAST, NULL);
  send_message(list, evKeyDown, AX_KEY_ENTER, NULL);
  ui_event_t speed = { .message = kEventModifiersChanged, .wParam = AX_MOD_ALT };
  dispatch_message(&speed);
  ASSERT_EQUAL(scener_fly_key(FLY_FAST), AX_KEY_ALT);
  speed.wParam = 0;
  dispatch_message(&speed);
  send_message(settings, evCommand, MAKEDWORD(ID_VIEWPORT_NAVIGATION_RESET, btnClicked), NULL);
  ASSERT_EQUAL(scener_navigation_binding(0), NAV_ORBIT);
  ASSERT_EQUAL(scener_navigation_binding(1), NAV_PAN);
  ASSERT_EQUAL(scener_navigation_binding(10), NAV_ZOOM);
  ASSERT_EQUAL(scener_fly_key(FLY_FORWARD), AX_KEY_W);
  ASSERT_TRUE(scener_install_shortcuts());
  ASSERT_EQUAL(accel_find_cmd(app.accel, ID_FILE_NEW)->key, AX_KEY_N);
  free_accelerators(app.accel);
  free_accelerators(app.navigation_accel);
  app.accel = app.navigation_accel = NULL;
  destroy_window(settings);
  window_t *parent = create_application_chrome("Scener Test", scener_menubar_proc,
      kMenus, kNumMenus, scener_toolbar_proc, &scener_application_toolbar, 0);
  ASSERT_NOT_NULL(parent);
  window_t *win = doc.viewport_win = create_viewport_window(parent, &doc);
  ASSERT_NOT_NULL(win);
  send_message(win, evMiddleButtonDown, 0, NULL);
  send_message(win, evRightButtonUp, 0, NULL);
  ASSERT_TRUE(app.viewport_navigating);
  send_message(win, evMouseMove, MAKEDWORD(80, 20), NULL);
  send_message(win, evMiddleButtonUp, 0, NULL);
  ASSERT_TRUE(!app.viewport_navigating);
  ASSERT_TRUE(fabsf(scene->camPos.x - 1) > 0.1f);
  ASSERT_TRUE(vlen(vsub(scene->camLook, v3(1, 2, 3))) < 0.001f);
  vec3 offset = vsub(scene->camPos, scene->camLook);
  ASSERT_TRUE(fabsf(vlen(offset) - 10) < 0.001f);
  ui_event_t mods = { .message = kEventModifiersChanged, .wParam = AX_MOD_SHIFT };
  dispatch_message(&mods);
  send_message(win, evMiddleButtonDown, 0, NULL);
  send_message(win, evMouseMove, MAKEDWORD(30, 30), NULL);
  send_message(win, evMiddleButtonUp, 0, NULL);
  ASSERT_TRUE(vlen(vsub(scene->camLook, v3(1, 2, 3))) > 0.1f);
  ASSERT_TRUE(vlen(vsub(vsub(scene->camPos, scene->camLook), offset)) < 0.001f);
  vec3 pivot = scene->camLook;
  mods.wParam = AX_MOD_CTRL | AX_MOD_ALT;
  dispatch_message(&mods);
  send_message(win, evLeftButtonDown, 0, NULL);
  send_message(win, evMouseMove, MAKEDWORD(0, 40), NULL);
  mods.wParam = 0;
  dispatch_message(&mods);
  send_message(win, evLeftButtonUp, 0, NULL);
  float distance = vlen(vsub(scene->camPos, pivot));
  ASSERT_TRUE(distance < 10 && !app.viewport_navigating);
  send_message(win, evWheel, 0, (void *)(intptr_t)MAKEDWORD(0, 5));
  ASSERT_TRUE(vlen(vsub(scene->camPos, pivot)) < distance);
  ASSERT_TRUE(vlen(vsub(scene->camLook, pivot)) < 0.001f);
  test_env_shutdown();
  g_app = NULL;
  PASS();
}

static void test_command_panel_properties_follow_editor_state(void) {
  TEST("scener command panel: docked controls open contextual creation and selection properties");
  test_env_init();
  ui_update_screen_size(1024 * UI_WINDOW_SCALE, 768 * UI_WINDOW_SCALE);
  scene_doc_t doc = {0};
  app_state_t app = { .docs = &doc, .active_doc = &doc };
  g_app = &app;
  app.chrome_win = create_application_chrome("Scener Test", scener_menubar_proc,
      kMenus, kNumMenus, scener_toolbar_proc, &scener_application_toolbar, 0);
  ASSERT_NOT_NULL(app.chrome_win);
  ASSERT_TRUE(app_chrome_ribbon(app.chrome_win) == NULL);
  app.main_toolbar_win = app_chrome_toolbar(app.chrome_win);
  ASSERT_NOT_NULL(app.main_toolbar_win);
  scener_sync_command_state();
  ASSERT_EQUAL(send_message(app.main_toolbar_win, tbGetState, ID_CREATE_BOX, NULL), -1);
  ASSERT_TRUE(send_message(app.main_toolbar_win, evCommand, MAKEDWORD(ID_TOOL_MOVE, btnClicked), NULL));
  ASSERT_EQUAL(send_message(app.main_toolbar_win, tbGetState, ID_TOOL_MOVE, NULL), TBSTATE_CHECKED);
  ASSERT_TRUE(send_message(app.main_toolbar_win, evCommand, MAKEDWORD(ID_TOOL_GRID_SNAP, btnClicked), NULL));
  ASSERT_TRUE(app.snap_grid);
  ASSERT_EQUAL(send_message(app.main_toolbar_win, tbGetState, ID_TOOL_GRID_SNAP, NULL), TBSTATE_CHECKED);
  app.command_panel_win = create_command_panel_window();
  ASSERT_NOT_NULL(app.command_panel_win);
  ASSERT_TRUE(app.command_panel_win->parent == app.chrome_win);
  ASSERT_TRUE(window_test_load(&doc.scene,
    "<scene><sun dir='0 -1 0'/><rect size='100 100'><extrude amount='20'/><bevel amount='2'/></rect></scene>"));
  property_browser_refresh();

  window_t *panel = app.command_panel_win;
  window_t *tabs = get_window_item(panel, ID_COMMAND_PANEL_COMMAND_TABS);
  window_t *draft = get_window_item(panel, ID_COMMAND_PANEL_CREATE_PROPERTIES);
  window_t *selection = get_window_item(panel, ID_COMMAND_PANEL_SELECTION_PROPERTIES);
  window_t *box = get_window_item(panel, ID_CREATE_BOX);
  ASSERT_NOT_NULL(tabs);
  ASSERT_NOT_NULL(draft);
  ASSERT_NOT_NULL(selection);
  ASSERT_NOT_NULL(box);
  ASSERT_EQUAL(send_message(tabs, tcGetCount, 0, NULL), 10);   /* the seven built in and three plugin pages */
  ASSERT_EQUAL(send_message(tabs, tcGetSelection, 0, NULL), SCENER_TAB_CREATE);
  ASSERT_FALSE(window_has_state(draft, WINDOW_STATE_VISIBLE));
  ASSERT_FALSE(window_has_state(selection, WINDOW_STATE_VISIBLE));

  send_message(box, evLeftButtonDown, 0, NULL);
  send_message(box, evLeftButtonUp, 0, NULL);
  ASSERT_EQUAL(doc.scene.createMode, ID_CREATE_BOX);
  ASSERT_TRUE(window_has_state(draft, WINDOW_STATE_VISIBLE));
  ASSERT_FALSE(window_has_state(selection, WINDOW_STATE_VISIBLE));
  reportview_item_t row;
  ASSERT_TRUE(send_message(draft, RVM_GETITEMDATA, 1, &row));
  ASSERT_STR_EQUAL(row.text, "Width (cm)");
  ASSERT_STR_EQUAL(row.subitems[0], "100");

  ASSERT_TRUE(scener_menubar_proc(NULL, evCommand, MAKEDWORD(ID_TOOL_SELECT, kAcceleratorNotification), NULL));
  ASSERT_EQUAL(doc.scene.createMode, 0);
  ASSERT_FALSE(window_has_state(draft, WINDOW_STATE_VISIBLE));
  ASSERT_FALSE(window_has_state(selection, WINDOW_STATE_VISIBLE));

  doc.scene.selectedObj = scene_pick_object(&doc.scene, v3(0, 0, 2), v3(0, 0, -1), NULL);
  ASSERT_NOT_NULL(doc.scene.selectedNode);
  scener_inspect_selection();
  property_browser_refresh();
  ASSERT_EQUAL(send_message(tabs, tcGetSelection, 0, NULL), SCENER_TAB_MODIFY);
  ASSERT_TRUE(window_has_state(selection, WINDOW_STATE_VISIBLE));
  ASSERT_TRUE(send_message(selection, RVM_GETITEMDATA, 0, &row));
  ASSERT_STR_EQUAL(row.subitems[0], "Rect");
  const char *expected[] = { "Modifiers", "Extrude", "Bevel" };
  size_t found = 0;
  int count = (int)send_message(selection, RVM_GETITEMCOUNT, 0, NULL);
  for (int i = 0; i < count && found < ARRAY_LEN(expected); i++) {
    ASSERT_TRUE(send_message(selection, RVM_GETITEMDATA, i, &row));
    if (!strcmp(row.text, expected[found])) found++;
  }
  ASSERT_EQUAL(found, ARRAY_LEN(expected));

  scene_free(&doc.scene);
  test_env_shutdown();
  g_app = NULL;
  PASS();
}

static void test_plugin_page_edits_models(void) {
  TEST("scener panel plugins: a page reads, scrubs and edits <model> elements through its host");
  test_env_init();
  ui_update_screen_size(1024 * UI_WINDOW_SCALE, 768 * UI_WINDOW_SCALE);
  scene_doc_t doc = {0};
  app_state_t app = { .docs = &doc, .active_doc = &doc };
  g_app = &app;
  app.chrome_win = create_application_chrome("Scener Test", scener_menubar_proc,
      kMenus, kNumMenus, scener_toolbar_proc, &scener_application_toolbar, 0);
  ASSERT_TRUE(window_test_load(&doc.scene, "<scene><sun dir='0 -1 0'/><box size='10 10 10'/>"
      "<group><model name='one' plugin='box'/></group><model name='two' plugin='box' clip='nod' offset='0.5'/></scene>"));
  app.command_panel_win = create_command_panel_window();
  ASSERT_NOT_NULL(app.command_panel_win);
  window_t *tabs = get_window_item(app.command_panel_win, ID_COMMAND_PANEL_COMMAND_TABS);
  ASSERT_TRUE(scener_panels_select("clips"));
  int clips_tab = (int)send_message(tabs, tcGetSelection, 0, NULL);
  window_t *page = (window_t *)send_message(tabs, tcGetPage, (uint32_t)clips_tab, NULL);
  ASSERT_NOT_NULL(page);
  ASSERT_STR_EQUAL(page->title, "Clips");
  ASSERT_EQUAL(send_message(tabs, tcGetSelection, 0, NULL), clips_tab);
  ASSERT_FALSE(scener_panels_select("missing"));
  window_t *controls[9] = {0};
  int ncontrols = 0;
  for (window_t *c = page->children; c && ncontrols < 9; c = c->next) controls[ncontrols++] = c;
  ASSERT_EQUAL(ncontrols, 9);
  window_t *model = controls[1], *clip = controls[3], *at = controls[5], *reload = controls[8];
  ASSERT_STR_EQUAL(reload->title, "Reload Model");
  ASSERT_EQUAL(send_message(model, cbGetCurrentSelection, 0, NULL), 0);   /* filled without waiting for a change */
  ASSERT_EQUAL(send_message(clip, cbGetCurrentSelection, 0, NULL), 0);

  send_message(model, evKeyDown, AX_KEY_DOWNARROW, NULL);   /* a real key press, by the route Orion sends it */
  void *two = scene_model_node(&doc.scene, 1);
  ASSERT_TRUE(two && doc.scene.selectedNode == two);
  ASSERT_FALSE(doc.modified);
  ASSERT_EQUAL(send_message(clip, cbGetCurrentSelection, 0, NULL), 2);
  ASSERT_EQUAL(send_message(at, slGetPos, 0, NULL), 250);   /* offset 0.5 of 2 seconds */

  int node_count = doc.scene.nobjs;
  send_message(clip, evKeyDown, AX_KEY_UPARROW, NULL);
  ASSERT_STR_EQUAL(scene_node_attr(two, "clip"), "bend");
  ASSERT_TRUE(doc.modified);
  ASSERT_TRUE(doc.scene.selectedNode == two);
  send_message(clip, evKeyDown, AX_KEY_UPARROW, NULL);
  ASSERT_TRUE(scene_node_attr(two, "clip") == NULL);
  send_message(clip, evKeyDown, AX_KEY_DOWNARROW, NULL);
  ASSERT_STR_EQUAL(scene_node_attr(two, "clip"), "bend");
  ASSERT_EQUAL(doc.scene.nobjs, node_count);

  void *one = scene_model_node(&doc.scene, 0);
  const model_file_t *original = scene_model_content(&doc.scene, one);
  ASSERT_NOT_NULL(original);
  bool was_modified = doc.modified;
  float original_height = original->nodes[1].pos.y;
  const char *preview_keys[] = {"size"}, *preview_values[] = {"60 360 40"};
  ASSERT_TRUE(scene_model_preview_attributes(&doc.scene, one, preview_keys, preview_values, 1));
  const model_file_t *draft = scene_model_content(&doc.scene, one);
  ASSERT_NOT_NULL(draft);
  ASSERT_TRUE(fabsf(draft->nodes[1].pos.y - original_height * 2) < 0.001f);
  ASSERT_EQUAL(doc.modified, was_modified); /* transient preview never edits the XML document */
  ASSERT_TRUE(scene_model_preview_attributes(&doc.scene, one, NULL, NULL, 0));
  const model_file_t *restored = scene_model_content(&doc.scene, one);
  ASSERT_NOT_NULL(restored);
  ASSERT_TRUE(fabsf(restored->nodes[1].pos.y - original_height) < 0.001f);
  ASSERT_EQUAL(doc.modified, was_modified);

  send_message(at, slSetPos, 0, (void *)(intptr_t)100);
  send_message(page, evCommand, MAKEDWORD(at->id, sliderValueChanged), at);
  ASSERT_TRUE(fabsf(doc.scene.time - 1.7f) < 0.001f);   /* 0.2 s into the clip, and never before the scene starts */
  scene_set_time(&doc.scene, 0.25f); scener_panels_changed(true);
  ASSERT_EQUAL(send_message(at, slGetPos, 0, NULL), 375);

  const void *before = scene_model_content(&doc.scene, two);
  send_message(reload, evLeftButtonDown, 0, NULL); send_message(reload, evLeftButtonUp, 0, NULL);
  ASSERT_TRUE(before != NULL && scene_model_content(&doc.scene, two) != NULL);
  ASSERT_EQUAL(doc.scene.nmodelFiles, 1);
  ASSERT_EQUAL(doc.scene.nobjs, node_count);

  ASSERT_TRUE(scener_panels_select("character"));
  int character_tab = (int)send_message(tabs, tcGetSelection, 0, NULL);
  window_t *character_page = (window_t *)send_message(tabs, tcGetPage, (uint32_t)character_tab, NULL);
  ASSERT_NOT_NULL(character_page);
  ASSERT_STR_EQUAL(character_page->title, "Character");

  app.active_doc = NULL;   /* no document: the page empties and its controls do nothing */
  property_browser_refresh();
  send_message(reload, evLeftButtonDown, 0, NULL); send_message(reload, evLeftButtonUp, 0, NULL);
  ASSERT_TRUE(send_message(model, cbGetCurrentSelection, 0, NULL) == (result_t)kComboBoxError);

  destroy_window(app.command_panel_win);
  scene_free(&doc.scene);
  test_env_shutdown();
  g_app = NULL;
  PASS();
}

static double test_character_mesh_signature(const model_file_t *model) {
	double sum=0;if(!model)return NAN;
	for(int part=0;part<model->nparts;part++)for(int i=0;i<model->parts[part].mesh.nverts;i++){
		vec3 v=model->parts[part].mesh.verts[i].pos;sum+=(double)(i+1)*(v.x+3*v.y+7*v.z);
	}
	return sum;
}

static bool test_read_bytes(const char *path, uint8_t **bytes, size_t *size) {
  FILE *file = fopen(path, "rb");
  if (!file) return false;
  if (fseek(file, 0, SEEK_END)) { fclose(file); return false; }
  long length = ftell(file);
  if (length < 0 || fseek(file, 0, SEEK_SET)) { fclose(file); return false; }
  uint8_t *copy = malloc((size_t)length + 1);
  if (!copy) { fclose(file); return false; }
  bool good = fread(copy, 1, (size_t)length, file) == (size_t)length;
  fclose(file);
  if (!good) { free(copy); return false; }
  *bytes = copy;
  *size = (size_t)length;
  return true;
}

static void test_click(window_t *control) {
  send_message(control, evLeftButtonDown, 0, NULL);
  send_message(control, evLeftButtonUp, 0, NULL);
}

static void test_character_preview_uses_temporary_spec(void) {
  const char *name = getenv("SCENER_CHARACTER_TEST_NAME");
  const char *base = getenv("SCENER_CHARACTER_TEST_BASE");
  const char *draft = getenv("SCENER_CHARACTER_TEST_DRAFT");
  const char *draft2 = getenv("SCENER_CHARACTER_TEST_DRAFT2");
  const char *invalid = getenv("SCENER_CHARACTER_TEST_INVALID");
  const char *base_file = getenv("SCENER_CHARACTER_TEST_BODY");
  if (!name || !base || !draft || !draft2 || !invalid || !base_file) {
    TEST("scener character editor preview: skipped without its generated temporary fixture");
    PASS();
    return;
  }
  TEST("scener character editor preview: temp drafts rebuild independently, clear, reject invalid data, and preserve originals");
  test_env_init();
  char scene[4096];
  snprintf(scene, sizeof(scene),
      "<scene><sun dir='0 -1 0'/><model name='Character A' plugin='character' characters='%s' character='%s' body='%s' atlas='256'/><model name='Character B' plugin='character' characters='%s' character='%s' body='%s' atlas='256'/></scene>",
      base, name, base_file, base, name, base_file);
  Scene s = {0};
  ASSERT_TRUE(window_test_load(&s, scene));
  void *node = scene_model_node(&s, 0), *node2 = scene_model_node(&s, 1);
  const model_file_t *original = scene_model_content(&s, node);
  ASSERT_NOT_NULL(original);
  double original_signature = test_character_mesh_signature(original);
  const char *keys[] = {"characters", "character", "body"};
  const char *values[] = {draft, name, base_file};

  ASSERT_TRUE(scene_model_preview_attributes(&s, node, keys, values, 3));
  double preview_signature = test_character_mesh_signature(scene_model_content(&s, node));
  ASSERT_TRUE(fabs(preview_signature - original_signature) > 0.001);
  ASSERT_EQUAL(s.nmodelFiles, 2);
  ASSERT_TRUE(fabs(test_character_mesh_signature(scene_model_content(&s, node2)) - original_signature) < 0.001);

  const char *values2[] = {draft2, name, base_file};
  bool second_preview = scene_model_preview_attributes(&s, node2, keys, values2, 3);
  if (!second_preview && s.nissues) fprintf(stderr, "character preview second draft: %s\n", s.issues[s.nissues - 1].message);
  ASSERT_TRUE(second_preview);
  double preview2_signature = test_character_mesh_signature(scene_model_content(&s, node2));
  ASSERT_TRUE(fabs(preview2_signature - preview_signature) > 0.001);
  ASSERT_EQUAL(s.nmodelFiles, 2);
  ASSERT_TRUE(scene_model_preview_attributes(&s, node, NULL, NULL, 0));
  ASSERT_TRUE(fabs(test_character_mesh_signature(scene_model_content(&s, node)) - original_signature) < 0.001);
  ASSERT_TRUE(fabs(test_character_mesh_signature(scene_model_content(&s, node2)) - preview2_signature) < 0.001);

  const char *invalid_values[] = {invalid, name, base_file};
  ASSERT_FALSE(scene_model_preview_attributes(&s, node, keys, invalid_values, 3));
  ASSERT_TRUE(fabs(test_character_mesh_signature(scene_model_content(&s, node)) - original_signature) < 0.001);
  ASSERT_TRUE(fabs(test_character_mesh_signature(scene_model_content(&s, node2)) - preview2_signature) < 0.001);
  ASSERT_EQUAL(s.nmodelFiles, 2);
  ASSERT_TRUE(scene_model_clear_previews(&s));
  ASSERT_TRUE(fabs(test_character_mesh_signature(scene_model_content(&s, node2)) - original_signature) < 0.001);
  ASSERT_EQUAL(s.nmodelFiles, 1);
  scene_free(&s);
  test_env_shutdown();

  const char *point_x_text = getenv("SCENER_CHARACTER_TEST_POINT_X");
  const char *point_y_text = getenv("SCENER_CHARACTER_TEST_POINT_Y");
  ASSERT_NOT_NULL(point_x_text);
  ASSERT_NOT_NULL(point_y_text);
  double point_x = strtod(point_x_text, NULL), point_y = strtod(point_y_text, NULL);
  char one_model[2048], spec_path[1200], drawing_path[1200];
  snprintf(one_model, sizeof(one_model),
      "<scene><sun dir='0 -1 0'/><model name='Character' plugin='character' characters='%s' character='%s' body='%s' atlas='256'/></scene>",
      base, name, base_file);
  scene_doc_t doc = {0};
  app_state_t app = {.docs = &doc, .active_doc = &doc};
  test_env_init();
  g_app = &app;
  ui_update_screen_size(1024 * UI_WINDOW_SCALE, 768 * UI_WINDOW_SCALE);
  ASSERT_TRUE(window_test_load(&doc.scene, one_model));
  snprintf(spec_path, sizeof(spec_path), "%s/%s.xml", base, name);
  snprintf(drawing_path, sizeof(drawing_path), "%s/%s.jpg", base, name);
  uint8_t *before = NULL;
  size_t before_size = 0;
  ASSERT_TRUE(test_read_bytes(spec_path, &before, &before_size));
  app.chrome_win = create_application_chrome("Character Test", scener_menubar_proc,
      kMenus, kNumMenus, scener_toolbar_proc, &scener_application_toolbar, 0);
  ASSERT_NOT_NULL(app.chrome_win);
  app.main_toolbar_win = app_chrome_toolbar(app.chrome_win);
  app.command_panel_win = create_command_panel_window();
  ASSERT_NOT_NULL(app.command_panel_win);
  ASSERT_TRUE(scener_panels_select("character"));
  window_t *tabs = get_window_item(app.command_panel_win, ID_COMMAND_PANEL_COMMAND_TABS);
  int character_tab = (int)send_message(tabs, tcGetSelection, 0, NULL);
  window_t *page = (window_t *)send_message(tabs, tcGetPage, (uint32_t)character_tab, NULL);
  ASSERT_NOT_NULL(page);
  window_t *controls[7] = {0};
  int control_count = 0;
  for (window_t *control = page->children; control && control_count < 7; control = control->next)
    controls[control_count++] = control;
  ASSERT_EQUAL(control_count, 7);
  window_t *scope = controls[2], *canvas = controls[3], *status = controls[4];
  window_t *save = controls[5], *discard = controls[6];
  send_message(scope, cbSetCurrentSelection, 2, NULL); /* show body points in the front sheet column */
  send_message(page, evCommand, MAKEDWORD(scope->id, cbSelectionChange), scope);
  layout_arrange_t arrange = {.rect = R(0, 0, 720, 600)};
  send_message(page, evArrange, 0, &arrange);
  bitmap_t *drawing = bitmap_load(drawing_path);
  ASSERT_NOT_NULL(drawing);
  isize16_t image_size = bitmap_size(drawing);
  irect16_t canvas_size = get_client_rect(canvas);
  int source_width = image_size.w / 3;
  float scale = fminf((float)canvas_size.w / source_width, (float)canvas_size.h / image_size.h);
  int draw_width = (int)lroundf(source_width * scale), draw_height = (int)lroundf(image_size.h * scale);
  int px = (canvas_size.w - draw_width) / 2 + (int)lround(point_x * draw_width / source_width);
  int py = (canvas_size.h - draw_height) / 2 + (int)lround(point_y * draw_height / image_size.h);
  bitmap_free(drawing);

  send_message(canvas, evLeftButtonDown, MAKEDWORD(px, py), NULL);
  send_message(canvas, evLeftButtonUp, MAKEDWORD(px, py), NULL);
  test_click(save);
  uint8_t *after = NULL;
  size_t after_size = 0;
  ASSERT_TRUE(test_read_bytes(spec_path, &after, &after_size));
  ASSERT_EQUAL(after_size, before_size);
  ASSERT_TRUE(memcmp(after, before, before_size) == 0);
  free(after);

  send_message(canvas, evLeftButtonDown, MAKEDWORD(px, py), NULL);
  send_message(canvas, evMouseMove, MAKEDWORD(px + 1, py + 1), NULL);
  send_message(canvas, evLeftButtonUp, MAKEDWORD(px + 1, py + 1), NULL);
  ASSERT_TRUE(strstr(status->title, "Preview rebuilt") != NULL);
  test_click(save);
  uint8_t *saved = NULL;
  size_t saved_size = 0;
  ASSERT_TRUE(test_read_bytes(spec_path, &saved, &saved_size));
  ASSERT_TRUE(saved_size != before_size || (saved_size == before_size && memcmp(saved, before, before_size) != 0));
  ASSERT_FALSE(doc.modified);

  send_message(canvas, evLeftButtonDown, MAKEDWORD(px + 1, py + 1), NULL);
  send_message(canvas, evMouseMove, MAKEDWORD(px + 2, py + 2), NULL);
  send_message(canvas, evLeftButtonUp, MAKEDWORD(px + 2, py + 2), NULL);
  ASSERT_TRUE(strstr(status->title, "Preview rebuilt") != NULL);
  test_click(discard);
  after = NULL;
  ASSERT_TRUE(test_read_bytes(spec_path, &after, &after_size));
  ASSERT_EQUAL(after_size, saved_size);
  ASSERT_TRUE(memcmp(after, saved, saved_size) == 0);
  free(after);
  free(saved);
  free(before);
  destroy_window(app.command_panel_win);
  scene_free(&doc.scene);
  destroy_window(app.chrome_win);
  test_env_shutdown();
  PASS();
}

/* A control of the Parameters page: the slider whose label starts with a name, or the button with that title. */
static window_t *parameter_control(window_t *page, const char *name) {
  for (window_t *c = page->children; c; c = c->next)
    if (window_has_state(c, WINDOW_STATE_VISIBLE) && !strncmp(c->title, name, strlen(name))) return !strcmp(c->title, name) ? c : c->next;
  return NULL;
}

static void test_parameters_page_follows_the_schema(void) {
  TEST("scener parameters page: a schema makes the sliders, one previews a section, Revert restores it and only Save writes the file");
  char path[] = "/tmp/scener-humanoid-XXXXXX", scene[256], text[16384] = "", saved[16384] = "";
  int fd = mkstemp(path);
  ASSERT_TRUE(fd >= 0);
  FILE *in = fopen("apps/scener/characters/humanoid/human.xml", "rb"), *out = fdopen(fd, "wb");
  ASSERT_TRUE(in && out);
  fwrite(text, 1, fread(text, 1, sizeof(text) - 1, in), out);
  fclose(in); fclose(out);
  test_env_init();
  ui_update_screen_size(1024 * UI_WINDOW_SCALE, 768 * UI_WINDOW_SCALE);
  scene_doc_t doc = {0};
  app_state_t app = { .docs = &doc, .active_doc = &doc };
  g_app = &app;
  app.chrome_win = create_application_chrome("Scener Test", scener_menubar_proc,
      kMenus, kNumMenus, scener_toolbar_proc, &scener_application_toolbar, 0);
  snprintf(scene, sizeof(scene), "<scene><sun dir='0 -1 0'/><model name='a' plugin='humanoid' src='%s'/></scene>", path);
  ASSERT_TRUE(window_test_load(&doc.scene, scene));
  app.command_panel_win = create_command_panel_window();
  ASSERT_TRUE(scener_panels_select("parameters"));
  window_t *tabs = get_window_item(app.command_panel_win, ID_COMMAND_PANEL_COMMAND_TABS);
  window_t *page = (window_t *)send_message(tabs, tcGetPage, (uint32_t)send_message(tabs, tcGetSelection, 0, NULL), NULL);
  window_t *section = page->children->next, *width = parameter_control(page, "width"), *save = parameter_control(page, "Save"), *revert = parameter_control(page, "Revert");
  ASSERT_TRUE(width && save && revert && parameter_control(page, "height") && parameter_control(page, "y"));
  ASSERT_TRUE(parameter_control(page, "length") == NULL);   /* of the hand, another part */
  send_message(section, evKeyDown, AX_KEY_DOWNARROW, NULL);
  ASSERT_EQUAL(send_message(width, slGetPos, 0, NULL), 355);   /* hips, in millimetres */
  void *node = scene_model_node(&doc.scene, 0);
  double before = test_character_mesh_signature(scene_model_content(&doc.scene, node));
  for (int pass = 0; pass < 2; pass++) {
    send_message(width, slSetPos, 0, (void *)(intptr_t)480);
    send_message(page, evCommand, MAKEDWORD(width->id, sliderValueChanged), width);
    ASSERT_TRUE(fabs(test_character_mesh_signature(scene_model_content(&doc.scene, node)) - before) > 0.001);
    ASSERT_FALSE(doc.modified);
    window_t *button = pass ? save : revert;
    send_message(page, evCommand, MAKEDWORD(button->id, btnClicked), button);
    in = fopen(path, "rb");
    saved[fread(saved, 1, sizeof(saved) - 1, in)] = 0;
    fclose(in);
    ASSERT_TRUE((strstr(saved, "width=\"48\"") != NULL) == (pass == 1));
    ASSERT_TRUE((fabs(test_character_mesh_signature(scene_model_content(&doc.scene, node)) - before) > 0.001) == (pass == 1));
    if (!pass) send_message(section, evKeyDown, AX_KEY_DOWNARROW, NULL);   /* a reload starts at the first section */
  }
  ASSERT_TRUE(strstr(saved, "<!-- Centimetres") != NULL);
  destroy_window(app.command_panel_win); app.command_panel_win = NULL;
  scene_free(&doc.scene);
  test_env_shutdown();
  g_app = NULL;
  remove(path);
  PASS();
}

static void test_prefab_files_open_as_documents(void) {
  TEST("scener documents: prefab files load as editable document roots");
  Scene prefab = {0};
  ASSERT_TRUE(load_scene("apps/scener/prefabs/items/book.blk", &prefab));
  ASSERT_TRUE(scene_is_prefab_mode(&prefab));
  ASSERT_EQUAL(prefab.editDepth, 0);
  ASSERT_TRUE(prefab.nobjs > 0);
  ASSERT_EQUAL(prefab.nlights, 2);
  scene_free(&prefab);

  Scene scene = {0};
  ASSERT_TRUE(load_scene("apps/scener/scenes/test_prefab_tint.blks", &scene));
  scene.selectedObj = 0;
  scene.selectedNode = scene.objs[0].editNode;
  char path[512] = {0};
  ASSERT_TRUE(scene_selected_prefab_path(&scene, path, sizeof(path)));
  ASSERT_TRUE(strstr(path, "prefabs/items/book.blk") != NULL);
  scene_free(&scene);
  PASS();
}

static Mesh beveled_rounded_rect(float sx, float sy, float sz, float radius, float bevel) {
  Shape2D profile = shape2d_rounded_rect(sx, sy, radius, 8);
  Mesh mesh = gen_profile_extrusion_beveled(&profile, sz, bevel, 4);
  shape2d_free(&profile);
  return mesh;
}

static void test_device_screen_geometry_and_assets(void) {
  TEST("promo devices: rounded solids are sealed and screen images resolve through prefabs");
  Mesh mesh = gen_rounded_box(2.0f, 4.0f, 0.1f, 0.3f, 8);
  mesh_build_edges(&mesh);
  ASSERT_TRUE(mesh.nverts > 0 && mesh.ntris > 0);
  for (int i = 0; i < mesh.nedges; i++) ASSERT_TRUE(mesh.edges[i].t1 >= 0);
  ASSERT_TRUE(fabsf(mesh_signed_volume(&mesh) - (8.0f - (4.0f - M_PIf) * 0.09f) * 0.1f) < 0.001f);
  for (int i = 0; i < mesh.nverts; i++) {
    ASSERT_TRUE(mesh.verts[i].u >= 0 && mesh.verts[i].u <= 1);
    ASSERT_TRUE(mesh.verts[i].v >= 0 && mesh.verts[i].v <= 1);
  }
  mesh_free(&mesh);
  mesh = gen_rounded_box(2.0f, 4.0f, 0.4f, 0.3f, 8);
  float sharp_volume = mesh_signed_volume(&mesh);
  mesh_free(&mesh);
  mesh = beveled_rounded_rect(2.0f, 4.0f, 0.4f, 0.3f, 0.08f);
  ASSERT_TRUE(mesh.nverts > 0 && mesh.ntris > 0);
  mesh_build_edges(&mesh);
  for (int i = 0; i < mesh.nedges; i++) ASSERT_TRUE(mesh.edges[i].t1 >= 0);
  ASSERT_TRUE(mesh_signed_volume(&mesh) > 0);
  ASSERT_TRUE(mesh_signed_volume(&mesh) < sharp_volume);
  int diagonal_normals = 0;
  for (int i = 0; i < mesh.nverts; i++) {
    vec3 p = mesh.verts[i].pos, n = mesh.verts[i].nrm;
    ASSERT_TRUE(fabsf(p.x) <= 1.0001f && fabsf(p.y) <= 2.0001f && fabsf(p.z) <= 0.2001f);
    if (fabsf(n.z) > 0.1f && fabsf(n.z) < 0.9f) diagonal_normals++;
  }
  ASSERT_TRUE(diagonal_normals > 0);
  for (int i = 0; i < mesh.ntris; i++) {
    Tri t = mesh.tris[i];
    vec3 a = mesh.verts[t.a].pos, b = mesh.verts[t.b].pos, c = mesh.verts[t.c].pos;
    vec3 normal = vcross(vsub(b, a), vsub(c, a));
    ASSERT_TRUE(vlen(normal) > 1e-7f);
    ASSERT_TRUE(vdot(normal, mesh.verts[t.a].nrm) > -1e-6f);
  }
  mesh_free(&mesh);
  /* a bevel wider than half the depth is narrowed until it fits, as Blender's Clamp Overlap does */
  mesh = beveled_rounded_rect(2.0f, 4.0f, 0.4f, 0.3f, 0.3f);
  ASSERT_TRUE(mesh.ntris > 0);
  mesh_build_edges(&mesh);
  for (int i = 0; i < mesh.nedges; i++) ASSERT_TRUE(mesh.edges[i].t1 >= 0);
  mesh_free(&mesh);
  for (int beveled = 0; beveled <= 1; beveled++) {
    mesh = beveled_rounded_rect(2.0f, 4.0f, 0.4f, 1.0f, beveled ? 0.08f : 0);
    mesh_build_edges(&mesh);
    ASSERT_TRUE(mesh_signed_volume(&mesh) > 0);
    for (int i = 0; i < mesh.nedges; i++) ASSERT_TRUE(mesh.edges[i].t1 >= 0);
    for (int i = 0; i < mesh.ntris; i++) {
      Tri t = mesh.tris[i];
      vec3 a = mesh.verts[t.a].pos, b = mesh.verts[t.b].pos, c = mesh.verts[t.c].pos;
      ASSERT_TRUE(vlen(vcross(vsub(b, a), vsub(c, a))) > 1e-7f);
    }
    mesh_free(&mesh);
  }
  const float device_sizes[][5] = {
    {0.076f, 0.162f, 0.008f, 0.0128f, 0.0016f},
    {0.0733f, 0.1593f, 0.0011f, 0.0114f, 0.00025f},
  };
  for (int i = 0; i < 2; i++) {
    const float *d = device_sizes[i];
    mesh = beveled_rounded_rect(d[0], d[1], d[2], d[3], d[4]);
    mesh_build_edges(&mesh);
    ASSERT_EQUAL(mesh.nedges * 2, mesh.ntris * 3);
    for (int edge = 0; edge < mesh.nedges; edge++) {
      ASSERT_TRUE(mesh.edges[edge].t1 >= 0);
      ASSERT_TRUE(mesh.edges[edge].t0 != mesh.edges[edge].t1);
    }
    mesh_free(&mesh);
  }
  Scene scene = {0};
  ASSERT_TRUE(load_scene("apps/scener/scenes/device_promo.blks", &scene));
  ASSERT_EQUAL(scene.ncameras, 1);
  ASSERT_EQUAL(scene.nobjs, 12);
  ASSERT_EQUAL(scene.nscreenTextures, 2);
  int screens = 0;
  for (int i = 0; i < scene.nobjs; i++) {
    if (scene.objs[i].screenTexture >= 0) screens++;
    if (scene.objs[i].castsShadow) {
      Mesh *solid = world_mesh(&scene.objs[i]);
      ASSERT_TRUE(mesh_signed_volume(solid) > 0);
      ASSERT_EQUAL(solid->nedges * 2, solid->ntris * 3);
    }
  }
  ASSERT_EQUAL(screens, 2);
  scene_free(&scene);
  const struct { const char *path; int objects; } promo_scenes[] = {
    { "apps/scener/scenes/iphone18_promo.blks", 7 },
    { "apps/scener/scenes/ipad_promo.blks", 5 },
  };
  for (int i = 0; i < 2; i++) {
    Scene promo = {0};
    ASSERT_TRUE(load_scene(promo_scenes[i].path, &promo));
    ASSERT_EQUAL(promo.ncameras, 3);
    ASSERT_EQUAL(promo.nobjs, promo_scenes[i].objects);
    ASSERT_EQUAL(promo.nscreenTextures, 1);
    scene_free(&promo);
  }
  Scene created = {0};
  ASSERT_TRUE(window_test_load(&created, "<scene/>"));
  ASSERT_TRUE(scene_create_promo_shape(&created, "star", v3(0, 0, 0)));
  ASSERT_EQUAL(created.nobjs, 1);
  ASSERT_TRUE(!strcmp(scene_node_tag(created.selectedNode), "star"));
  snprintf(created.scenePath, sizeof(created.scenePath), "%s/scener-profile-%d.blks", window_test_temp_dir(), getpid());
  ASSERT_TRUE(scene_save_all(&created));
  Scene restored = {0};
  ASSERT_TRUE(load_scene(created.scenePath, &restored));
  ASSERT_EQUAL(restored.nobjs, 1);
  unlink(created.scenePath);
  scene_free(&created); scene_free(&restored);
  PASS();
}

static void test_cone_normals_follow_slope(void) {
  TEST("cone: low-sided cones are smooth by default and side normals lean up by the slope");
  Mesh mesh = gen_cone(2.0f, 0.0f, 1.0f, 12, 1);
  int side = 0;
  for (int i = 0; i < mesh.nverts; i++) {
    vec3 p = mesh.verts[i].pos, n = mesh.verts[i].nrm;
    if (p.y > -0.4999f || fabsf(n.y + 1.0f) < 1e-4f) continue;
    float radial = sqrtf(n.x * n.x + n.z * n.z);
    ASSERT_TRUE(fabsf(n.y / radial - 2.0f) < 1e-3f);
    ASSERT_TRUE(fabsf(n.x * p.z - n.z * p.x) < 1e-4f);
    side++;
  }
  ASSERT_TRUE(side == 24);
  mesh_free(&mesh);
  mesh = gen_cone(2.0f, 0.0f, 1.0f, 12, 0);
  for (int i = 0; i < mesh.nverts; i++) {
    vec3 p = mesh.verts[i].pos, n = mesh.verts[i].nrm;
    if (p.y > -0.4999f || fabsf(n.y + 1.0f) < 1e-4f || fabsf(p.z) > 1e-4f || p.x < 1.0f) continue;
    ASSERT_TRUE(fabsf(n.z) > 0.1f);
  }
  mesh_free(&mesh);
  PASS();
}

static void test_mesh_faces_and_sheets(void) {
  TEST("<mesh>: concave faces are ear-clipped; two-sided smooth sheets keep normals on their own side");
  Scene scene;
  ASSERT_TRUE(load_scene("apps/scener/tests/mesh_faces.blks", &scene));
  ASSERT_TRUE(scene.nobjs == 3);
  Mesh *chevron = scene.objs[0].mesh;
  ASSERT_TRUE(chevron->ntris == 4);
  for (int i = 0; i < chevron->ntris; i++) {   /* a fan from the first corner would cover the notch under the apex */
    Tri t = chevron->tris[i];
    vec3 c = vscale(vadd(vadd(chevron->verts[t.a].pos, chevron->verts[t.b].pos), chevron->verts[t.c].pos), 1.0f / 3.0f);
    ASSERT_TRUE(c.y > 0.8f * (1.0f - fabsf(c.x)) - 1e-4f);
  }
  for (int k = 1; k < 3; k++) {
    Mesh *m = scene.objs[k].mesh;
    ASSERT_TRUE(m->twoSided);
    for (int i = 0; i < m->ntris; i++) {
      Tri t = m->tris[i];
      vec3 a = m->verts[t.a].pos, n = vcross(vsub(m->verts[t.b].pos, a), vsub(m->verts[t.c].pos, a));
      ASSERT_TRUE(vdot(n, m->verts[t.a].nrm) > 0 && vdot(n, m->verts[t.b].nrm) > 0 && vdot(n, m->verts[t.c].nrm) > 0);
    }
    int twins = 0;   /* only the rim closes against the back; inside, a triangle paired with its own twin self-shadows */
    for (int e = 0; e < m->nedges; e++) twins += m->edges[e].t1 >= 0 && abs(m->edges[e].t1 - m->edges[e].t0) == m->ntris / 2;
    ASSERT_TRUE(twins == 2 * (6 + 4));
  }
  scene_free(&scene);
  PASS();
}

static int issues_of_kind(Scene *s,const char *kind);

/* Bounds of an object's local mesh (metres). */
static void local_bounds(const Mesh *m, vec3 *lo, vec3 *hi) {
  *lo = v3(1e30f, 1e30f, 1e30f); *hi = v3(-1e30f, -1e30f, -1e30f);
  for (int i = 0; i < m->nverts; i++) {
    vec3 p = m->verts[i].pos;
    *lo = v3(fminf(lo->x, p.x), fminf(lo->y, p.y), fminf(lo->z, p.z)); *hi = v3(fmaxf(hi->x, p.x), fmaxf(hi->y, p.y), fmaxf(hi->z, p.z));
  }
}
#define NEAR(a, b) (fabsf((a) - (b)) < 2e-3f)

static void test_max_style_modifiers(void) {
  TEST("deform modifiers take 3ds Max parameters: gizmo centre, limits, effect, bias, direction");
  Scene scene = {0}; vec3 lo, hi; float R = 2.0f / M_PIf;   /* a 90 degree bend of a 1 m bar has radius 2/pi m */
  ASSERT_TRUE(window_test_load(&scene,
    "<scene><sun/>"
    "<box size=\"20 100 20\"><bend angle=\"90\"/></box>"                                  /* 0: from its base towards +x */
    "<box size=\"20 100 20\"><bend angle=\"90\" direction=\"90\"/></box>"                 /* 1: towards +z */
    "<box size=\"20 100 20\"><bend angle=\"90\" limit=\"0 50\"/></box>"                   /* 2: lower half bends, the rest goes on straight */
    "<box size=\"100 100 100\"><taper center=\"0 0 0\" amount=\"1\" symmetry=\"1\" effect=\"x\"/></box>"   /* 3 */
    "<box size=\"20 100 20\"><stretch stretch=\"1\"/></box>"                              /* 4 */
    "<box size=\"20 100 20\"><skew amount=\"30\" direction=\"90\"/></box>"                /* 5 */
    "<surface segments=\"1 2\" x=\"20*u-10\" y=\"100*v-50\" z=\"0\"><twist angle=\"90\" bias=\"50\"/></surface>"   /* 6 */
    "<box size=\"100 100 100\"><mirror axis=\"xy\" offset=\"100\"/></box>"                /* 7 */
    "<box size=\"100 100 100\"><noise strength=\"0 0 5\" scale=\"50\" seed=\"3\"/></box>" /* 8 */
    "</scene>"));
  ASSERT_EQUAL(scene.nobjs, 9);
  local_bounds(scene.objs[0].mesh, &lo, &hi); ASSERT_TRUE(NEAR(hi.x, R) && NEAR(hi.y, -0.5f + R + 0.1f));
  local_bounds(scene.objs[1].mesh, &lo, &hi); ASSERT_TRUE(NEAR(hi.z, R) && NEAR(hi.x, 0.1f));
  local_bounds(scene.objs[2].mesh, &lo, &hi); ASSERT_TRUE(NEAR(hi.x, R / 2.0f + 0.5f));
  local_bounds(scene.objs[3].mesh, &lo, &hi); ASSERT_TRUE(NEAR(hi.x, 0.75f) && NEAR(lo.x, -0.75f) && NEAR(hi.z, 0.5f));
  local_bounds(scene.objs[4].mesh, &lo, &hi); ASSERT_TRUE(NEAR(hi.y, 1.5f) && NEAR(hi.x, 0.1f));
  for (int i = 0; i < scene.objs[4].mesh->nverts; i++) {   /* the squash is strongest at the gizmo centre, the base */
    Vertex *v = &scene.objs[4].mesh->verts[i];
    if (NEAR(v->pos.y, -0.5f)) ASSERT_TRUE(NEAR(fabsf(v->pos.x), 0.1f / sqrtf(2.0f)));
  }
  local_bounds(scene.objs[5].mesh, &lo, &hi); ASSERT_TRUE(NEAR(hi.z, 0.4f) && NEAR(lo.z, -0.1f) && NEAR(hi.x, 0.1f));
  for (int i = 0; i < scene.objs[6].mesh->nverts; i++) {   /* bias 50 turns the middle row by 90 * 0.5^0.415 = 67.5 degrees */
    Vertex *v = &scene.objs[6].mesh->verts[i];
    if (NEAR(v->pos.y, 0.0f)) ASSERT_TRUE(fabsf(fabsf(atan2f(v->pos.z, v->pos.x)) - 67.5f * M_PIf / 180.0f) < 1e-2f || fabsf(fabsf(atan2f(v->pos.z, v->pos.x)) - 112.5f * M_PIf / 180.0f) < 1e-2f);
  }
  ASSERT_EQUAL(scene.objs[7].mesh->ntris, 24);
  local_bounds(scene.objs[7].mesh, &lo, &hi); ASSERT_TRUE(NEAR(hi.x, 2.5f) && NEAR(hi.y, 2.5f) && NEAR(lo.x, -0.5f));
  float moved = 0;
  for (int i = 0; i < scene.objs[8].mesh->nverts; i++) {
    Vertex *v = &scene.objs[8].mesh->verts[i];
    ASSERT_TRUE(NEAR(fabsf(v->pos.x), 0.5f) && NEAR(fabsf(v->pos.y), 0.5f) && fabsf(fabsf(v->pos.z) - 0.5f) <= 0.05f);
    moved = fmaxf(moved, fabsf(fabsf(v->pos.z) - 0.5f));
    for (int j = 0; j < i; j++) {   /* the noise is a function of position: a box's repeated corners stay together */
      Vertex *w = &scene.objs[8].mesh->verts[j];
      if (NEAR(v->pos.x, w->pos.x) && NEAR(v->pos.y, w->pos.y) && fabsf(v->pos.z - w->pos.z) < 0.02f) ASSERT_TRUE(fabsf(v->pos.z - w->pos.z) < 1e-6f);
    }
  }
  ASSERT_TRUE(moved > 0.001f);
  scene_free(&scene);
  ASSERT_TRUE(window_test_load(&scene,
    "<scene><sun/><box size=\"10 10 10\"><bend axis=\"w\"/><taper limit=\"5 1\"/><taper effect=\"y\"/><mirror axis=\"q\"/><shell inner=\"0\" outer=\"0\"/></box></scene>"));
  ASSERT_EQUAL(issues_of_kind(&scene, "modifier"), 5);
  scene_free(&scene);
  PASS();
}

static void test_surface_gradient_taper(void) {
  TEST("<surface>, <gradient> gizmos and a taper per crosswise axis");
  Scene scene;
  ASSERT_TRUE(load_scene("apps/scener/tests/surface_gradient.blks", &scene));
  ASSERT_TRUE(scene.nobjs == 6);
  Mesh *candy = scene.objs[1].mesh;   /* 24 x 60 quads, closed in u: u and v ride on the vertices, g = u + 5 v */
  ASSERT_TRUE(candy->nverts == 25 * 61);
  ASSERT_TRUE(scene.objs[1].gradient.on && scene.objs[1].gradient.type == GRADIENT_UV && scene.objs[1].gradient.repeat);
  for (int i = 0; i < candy->nverts; i++) {
    Vertex *v = &candy->verts[i];
    ASSERT_TRUE(fabsf(v->g - (v->u + 5.0f * v->v)) < 1e-4f);
    ASSERT_TRUE(fabsf(vlen(vadd(v->pos, v3(0, -v->pos.y, 0))) - 0.14f) < 1e-4f);
  }
  for (int j = 0; j <= 60; j++) {   /* the seam's two columns share one normal, pointing out */
    Vertex *a = &candy->verts[j * 25], *b = &candy->verts[j * 25 + 24];
    ASSERT_TRUE(vlen(vsub(a->nrm, b->nrm)) < 1e-5f && a->u == 0.0f && b->u == 1.0f && a->nrm.x > 0.99f);
  }
  Mesh *frustum = scene.objs[2].mesh;   /* Effect x amount -1 and Effect z amount -0.3 about the centre: the top is 50 x 85 cm */
  float topX = 0, topZ = 0;
  for (int i = 0; i < frustum->nverts; i++) {
    Vertex *v = &frustum->verts[i];
    if (v->pos.y > 0.499f) { topX = fmaxf(topX, fabsf(v->pos.x)); topZ = fmaxf(topZ, fabsf(v->pos.z)); }
    if (fabsf(v->nrm.y) < 0.999f && fabsf(v->nrm.x) > 0.5f) ASSERT_TRUE(fabsf(v->nrm.y - 0.4472f) < 1e-3f);   /* x faces lean in by atan(50/100) */
  }
  ASSERT_TRUE(fabsf(topX - 0.25f) < 1e-4f && fabsf(topZ - 0.425f) < 1e-4f);
  ASSERT_TRUE(scene.objs[3].mesh->twoSided && scene.objs[3].gradient.edge > 0.9f);
  ASSERT_TRUE(scene.objs[4].gradient.type == GRADIENT_LINE && fabsf(scene.objs[4].gradient.power - 0.6f) < 1e-6f);
  for (int i = 0; i < scene.objs[4].mesh->nverts; i++) {
    Vertex *v = &scene.objs[4].mesh->verts[i];
    ASSERT_TRUE(fabsf(v->g - (v->pos.y + 0.5f)) < 1e-4f);
  }
  ASSERT_TRUE(scene.objs[5].gradient.type == GRADIENT_RADIAL);   /* a radius is not linear: the shader takes it per fragment */
  scene_free(&scene);
  PASS();
}

static int issues_of_kind(Scene *s,const char *kind);

static void test_shape_modifier_stack(void) {
  TEST("<shape>: a line extruded into a face, shelled, filleted and bevelled is a sealed solid");
  Shape2D line = {0};
  vec3 pts[] = {{-1.3f, 0, 0}, {0, 0.8f, 0}, {1.3f, 0, 0}};
  for (int i = 0; i < 3; i++) DA_PUSH(line.pts, line.npts, line.cpts, pts[i]);
  Shape2D slab = shape2d_stroke(&line, 0.2f, 0);
  ASSERT_EQUAL(slab.npts, 6);
  float area = 0, top = -1;
  for (int i = 0; i < slab.npts; i++) {
    vec3 a = slab.pts[i], b = slab.pts[(i + 1) % slab.npts];
    area += a.x * b.y - a.y * b.x; top = fmaxf(top, a.y);
  }
  float turn = 2.0f * atanf(0.8f / 1.3f);
  ASSERT_TRUE(fabsf(area * 0.5f - (0.2f * 2.0f * sqrtf(1.3f * 1.3f + 0.64f) + 0.04f * tanf(turn * 0.5f))) < 0.002f);
  ASSERT_TRUE(top > 0.95f);
  Shape2D bent = shape2d_fillet(&line, 0.3f, 6);
  ASSERT_FALSE(bent.closed);
  ASSERT_EQUAL(bent.npts, 9);
  ASSERT_TRUE(bent.pts[0].x == -1.3f && bent.pts[8].x == 1.3f);
  Shape2D round = shape2d_fillet(&slab, 0.08f, 6);
  ASSERT_TRUE(round.npts > slab.npts * 4);
  shape2d_free(&round); shape2d_free(&bent); shape2d_free(&slab); shape2d_free(&line);

  const char *xml = "<scene>"
    "<shape id=\"roof\" closed=\"0\"><v x=\"-130\" y=\"0\"/><v x=\"0\" y=\"80\"/><v x=\"130\" y=\"0\"/>"
      "<extrude amount=\"200\"/><shell amount=\"22\"/><fillet radius=\"10\"/><bevel amount=\"8\"/></shape>"
    "<shape closed=\"0\" pos=\"0 300 0\"><v x=\"-130\" y=\"0\"/><v x=\"0\" y=\"80\"/><v x=\"130\" y=\"0\"/>"
      "<fillet radius=\"30\"/><extrude amount=\"200\"/><shell amount=\"-15\"/><bevel amount=\"5\"/><taper amount=\"0.1\"/></shape>"
    "<shape closed=\"1\" pos=\"0 600 0\"><v x=\"0\" y=\"0\"/><v x=\"100\" y=\"0\"/><v x=\"100\" y=\"60\"/><v x=\"0\" y=\"60\"/>"
      "<fillet radius=\"12\"/><extrude amount=\"20\"/><bevel amount=\"6\"/></shape>"
    "<shape id=\"definition\" closed=\"0\"><v x=\"0\" y=\"0\"/><v x=\"10\" y=\"10\"/></shape>"
    "<shape closed=\"0\" pos=\"0 900 0\"><v x=\"0\" y=\"0\"/><v x=\"10\" y=\"10\"/><extrude amount=\"20\"/></shape>"
    "<shape closed=\"1\" pos=\"0 1200 0\"><v x=\"0\" y=\"0\"/><v x=\"10\" y=\"0\"/><v x=\"0\" y=\"10\"/><extrude amount=\"20\"/><shell amount=\"2\"/></shape>"
    "</scene>";
  Scene scene = {0};
  int saved_err = test_stderr_silence();
  ASSERT_TRUE(window_test_load(&scene, xml));
  test_stderr_restore(saved_err);
  ASSERT_EQUAL(scene.nobjs, 3);
  ASSERT_EQUAL(issues_of_kind(&scene, "shape"), 2);
  ASSERT_EQUAL(issues_of_kind(&scene, "element"), 0);
  for (int i = 0; i < scene.nobjs; i++) {
    Mesh *mesh = world_mesh(&scene.objs[i]);
    ASSERT_TRUE(mesh_signed_volume(mesh) > 0);
    ASSERT_EQUAL(mesh->nedges * 2, mesh->ntris * 3);
    for (int e = 0; e < mesh->nedges; e++) ASSERT_TRUE(mesh->edges[e].t1 >= 0);
  }
  scene_free(&scene);
  PASS();
}

static void test_shell_amount_is_centimetres(void) {
  TEST("<shell>: the mesh modifier's outer amount is in centimetres like every spatial value");
  Scene scene = {0};
  ASSERT_TRUE(window_test_load(&scene, "<scene><sun/><box size=\"100 100 100\"><shell outer=\"10\"/></box></scene>"));
  ASSERT_EQUAL(scene.nobjs, 1);
  float reach = 0;
  Mesh *mesh = world_mesh(&scene.objs[0]);
  for (int i = 0; i < mesh->nverts; i++) reach = fmaxf(reach, mesh->verts[i].pos.x);
  ASSERT_TRUE(fabsf(reach - 0.6f) < 0.001f);
  scene_free(&scene);
  PASS();
}

static void test_profile_extrude_and_bevel(void) {
  TEST("2D profiles: rect with fillet, circle, ellipse and star share sealed extrusion and bevel");
  const char *xml = "<scene>"
    "<rect size=\"7.6 16.2\"><fillet radius=\"1.28\" segments=\"8\"/><extrude amount=\"0.8\"/><bevel amount=\"0.16\" bevelSegments=\"4\"/></rect>"
    "<rect size=\"4 3\"><extrude amount=\"1\"/><bevel amount=\"0.1\"/></rect>"
    "<circle radius=\"2\"><extrude amount=\"1\"/><bevel amount=\"0.1\"/></circle>"
    "<ellipse size=\"5 3\"><extrude amount=\"1\"/><bevel amount=\"0.1\"/></ellipse>"
    "<star outerRadius=\"3\" innerRadius=\"1.5\" points=\"5\"><extrude amount=\"1\"/><bevel amount=\"0.1\"/></star>"
    "</scene>";
  Scene scene = {0};
  ASSERT_TRUE(window_test_load(&scene, xml));
  ASSERT_EQUAL(scene.nobjs, 5);
  for (int i = 0; i < scene.nobjs; i++) {
    Mesh *mesh = world_mesh(&scene.objs[i]);
    ASSERT_TRUE(mesh_signed_volume(mesh) > 0);
    ASSERT_EQUAL(mesh->nedges * 2, mesh->ntris * 3);
    for (int e = 0; e < mesh->nedges; e++) ASSERT_TRUE(mesh->edges[e].t1 >= 0);
    for (int t = 0; t < mesh->ntris; t++) {
      Tri tri = mesh->tris[t];
      vec3 a = mesh->verts[tri.a].pos, b = mesh->verts[tri.b].pos, c = mesh->verts[tri.c].pos;
      ASSERT_TRUE(vlen(vcross(vsub(b, a), vsub(c, a))) > 1e-12f);
    }
  }
  ASSERT_TRUE(fabsf(mesh_signed_volume(world_mesh(&scene.objs[0])) - 0.00007f) < 0.00003f);
  scene_free(&scene);
  PASS();
}

static void test_created_screen_persists(void) {
  TEST("promo screen: Create inserts editable XML that survives save and reload");
  Scene scene = {0};
  ASSERT_TRUE(window_test_load(&scene, "<scene/>"));
  ASSERT_TRUE(scene_create_promo_shape(&scene, "screen", v3(0, 0, 0)));
  ASSERT_TRUE(!strcmp(scene_node_tag(scene.selectedNode), "screen"));
  ASSERT_TRUE(!strcmp(scene_node_attr(scene.selectedNode, "size"), "7.03 15.54 0.03"));
  snprintf(scene.scenePath, sizeof(scene.scenePath), "%s/scener-screen-%d.blks", window_test_temp_dir(), getpid());
  ASSERT_TRUE(scene_save_all(&scene));
  Scene restored = {0};
  ASSERT_TRUE(load_scene(scene.scenePath, &restored));
  ASSERT_TRUE(restored.nobjs > 0);
  ASSERT_TRUE(!strcmp(scene_node_tag(restored.objs[restored.nobjs - 1].editNode), "screen"));
  unlink(scene.scenePath);
  scene_free(&scene); scene_free(&restored);
  PASS();
}

static void test_asset_browser_catalog(void) {
  TEST("scener asset browser: browse packs without an open scene");
  test_env_init();
  app_state_t app = {0};
  g_app = &app;
  window_t *browser = create_window_from_form(&scener_assets_form, 0, 0, NULL, scener_assets_proc, 0, NULL);
  ASSERT_NOT_NULL(browser);
  window_layout_sync(browser);
  window_t *list = get_window_item(browser, ID_ASSETS_LIST);
  ASSERT_NOT_NULL(list);
  ASSERT_TRUE(send_message(list, RVM_GETITEMCOUNT, 0, NULL) >= 22);
  ASSERT_TRUE(list->frame.w > 200 && list->frame.h > 200);
  ASSERT_TRUE(get_window_item(browser, ID_ASSETS_PREVIEW)->frame.w > 200);
  ASSERT_TRUE(window_has_state(get_window_item(browser, ID_ASSETS_ADD), WINDOW_STATE_DISABLED));
  destroy_window(browser);
  g_app = NULL;
  test_env_shutdown();
  PASS();
}

static void test_character_pack_insertion_selects_unique_instance(void) {
  TEST("scener asset browser: character pack insertion selects and uniquely names models");
  Scene scene = {0};
  ASSERT_TRUE(window_test_load(&scene, "<scene/>"));
  ASSERT_TRUE(scene_add_character(&scene, "pack:harbor-district/1", "Nico"));
  ASSERT_TRUE(scene.selectedObj >= 0);
  ASSERT_EQUAL(strcmp(scene_node_tag(scene.selectedNode), "model"), 0);
  ASSERT_EQUAL(strcmp(scene_node_attr(scene.selectedNode, "plugin"), "character"), 0);
  ASSERT_EQUAL(strcmp(scene_node_attr(scene.selectedNode, "characters"), "pack:harbor-district/1"), 0);
  ASSERT_EQUAL(strcmp(scene_node_attr(scene.selectedNode, "name"), "Nico"), 0);
  ASSERT_TRUE(scene_add_character(&scene, "pack:harbor-district/1", "Nico"));
  ASSERT_EQUAL(strcmp(scene_node_attr(scene.selectedNode, "name"), "Nico 2"), 0);
  ASSERT_EQUAL(strcmp(scene_node_attr(scene.selectedNode, "character"), "Nico"), 0);
  scene_free(&scene);
  PASS();
}

static vec3 rig_test_center(Scene *s,int index){
	Mesh *mesh=world_mesh(&s->objs[index]);
	vec3 lo=v3(INFINITY,INFINITY,INFINITY),hi=v3(-INFINITY,-INFINITY,-INFINITY);
	for(int i=0;i<mesh->nverts;i++){
		vec3 p=mesh->verts[i].pos;
		lo.x=fminf(lo.x,p.x); lo.y=fminf(lo.y,p.y); lo.z=fminf(lo.z,p.z);
		hi.x=fmaxf(hi.x,p.x); hi.y=fmaxf(hi.y,p.y); hi.z=fmaxf(hi.z,p.z);
	}
	return vscale(vadd(lo,hi),0.5f);
}

static void test_instance_rig_ik(void){
	TEST("rig poses: instance isolation, pole IK, world foot pin and reach status");
	Scene s={0};
	ASSERT_TRUE(load_scene("apps/scener/scenes/test_rig.blks",&s));
	ASSERT_EQUAL(scene_rig_joint_count(&s,s.objs[0].editNode),3);
	ASSERT_TRUE(fabsf(rig_test_center(&s,2).x+1)<0.001f);
	void *a=s.objs[0].editNode,*b=s.objs[3].editNode;
	ASSERT_TRUE(a!=b);
	scene_select_camera(&s,"Pinned");
	ASSERT_EQUAL(s.nrigTargets,1);
	ASSERT_TRUE(s.rigTargets[0].reachable);
	ASSERT_TRUE(fabsf(rig_test_center(&s,2).x+1)<0.002f);
	ASSERT_TRUE(fabsf(rig_test_center(&s,2).z)<0.002f);
	ASSERT_TRUE(rig_test_center(&s,1).y<0);
	ASSERT_TRUE(fabsf(rig_test_center(&s,0).z-1.6f)<0.002f);
	ASSERT_TRUE(fabsf(rig_test_center(&s,3).z-2.0f)<0.002f);
	ASSERT_TRUE(fabsf(rig_test_center(&s,5).x-1.0f)<0.002f);
	void *tip=scene_rig_joint_at(&s,a,2,NULL);
	ASSERT_TRUE(scene_rig_set_target(&s,a,tip,"target",v3(-0.8f,0,0)));
	ASSERT_TRUE(fabsf(rig_test_center(&s,2).x+0.8f)<0.002f);
	ASSERT_TRUE(scene_rig_set_target(&s,a,tip,"target",v3(-1.0f,0,0)));
	void *joint=scene_rig_joint_at(&s,a,0,NULL);
	ASSERT_TRUE(scene_rig_select_joint(&s,a,joint));
	ASSERT_TRUE(scene_rig_set_joint(&s,a,joint,"pos",v3(0,0,-0.1f)));
	ASSERT_TRUE(fabsf(rig_test_center(&s,3).z-2.0f)<0.002f);
	ASSERT_TRUE(fabsf(rig_test_center(&s,2).z)<0.002f);
	scene_select_camera(&s,"Unreachable");
	ASSERT_TRUE(s.rigTargets[0].reachable);
	ASSERT_TRUE(scene_rig_set_target(&s,a,tip,"target",v3(-1,0,5)));
	ASSERT_EQUAL(s.nrigTargets,1);
	ASSERT_FALSE(s.rigTargets[0].reachable);
	ASSERT_TRUE(s.rigTargets[0].error>1.0f);
	for(int i=0;i<world_mesh(&s.objs[2])->nverts;i++){
		vec3 p=world_mesh(&s.objs[2])->verts[i].pos;
		ASSERT_TRUE(isfinite(p.x) && isfinite(p.y) && isfinite(p.z));
	}
	scene_free(&s); PASS();
}

static void test_rig_mirror_and_pose_reuse(void){
	TEST("rig editing mirrors explicit pairs and saves a shot pose");
	Scene s={0};
	ASSERT_TRUE(load_scene("apps/scener/scenes/character_pose_study.blks",&s));
	void *actor=NULL,*left=NULL,*right=NULL,*head=NULL;
	for(int i=0;i<s.nobjs;i++) if(!strcmp(scene_node_tag(s.objs[i].editNode),"prefab")){ actor=s.objs[i].editNode; break; }
	ASSERT_TRUE(actor!=NULL);
	for(int i=0;i<scene_rig_joint_count(&s,actor);i++){
		void *joint=scene_rig_joint_at(&s,actor,i,NULL);
		if(!strcmp(scene_node_attr(joint,"name"),"left_shoulder")) left=joint;
		if(!strcmp(scene_node_attr(joint,"name"),"right_shoulder")) right=joint;
		if(!strcmp(scene_node_attr(joint,"name"),"head")) head=joint;
	}
	ASSERT_TRUE(left!=NULL && right!=NULL);
	ASSERT_TRUE(scene_rig_set_joint(&s,actor,left,"rot",v3(10,20,30)));
	ASSERT_TRUE(scene_rig_mirror_joint(&s,actor,left));
	vec3 mirrored=scene_rig_joint_value(&s,actor,right,"rot");
	ASSERT_TRUE(fabsf(mirrored.x-10)<0.01f && fabsf(mirrored.y+20)<0.01f && fabsf(mirrored.z+30)<0.01f);
	ASSERT_TRUE(scene_rig_set_joint(&s,actor,right,"rot",v3(0,0,5)));
	ASSERT_TRUE(fabsf(scene_rig_joint_value(&s,actor,left,"rot").x-10)<0.01f);
	ASSERT_TRUE(scene_rig_select_joint(&s,actor,head));
	mat4 before,after; ASSERT_TRUE(scene_rig_joint_world(&s,&before));
	ASSERT_TRUE(scene_rig_reparent_joint(&s,actor,head,"rig_root"));
	ASSERT_TRUE(scene_rig_joint_world(&s,&after));
	ASSERT_TRUE(vlen(vsub(mat4_xform_point(before,v3(0,0,0)),mat4_xform_point(after,v3(0,0,0))))<0.001f);
	ASSERT_FALSE(scene_rig_reparent_joint(&s,actor,head,"head"));
	ASSERT_TRUE(scene_rig_save_pose(&s,actor,"Edited"));
	ASSERT_TRUE(scene_rig_assign_pose(&s,actor,"Edited",1));
	ASSERT_TRUE(s.nobjs>0);
	scene_free(&s); PASS();
}


#define BONE_TEST_TEXT_CAPACITY 4096

static void *bone_test_joint(Scene *s,void *instance,const char *name){
	for(int i=0;i<scene_rig_joint_count(s,instance);i++){
		void *joint=scene_rig_joint_at(s,instance,i,NULL);
		if(!strcmp(scene_node_attr(joint,"name"),name)) return joint;
	}
	return NULL;
}

static vec3 bone_test_world(Scene *s,void *instance,const char *name){
	mat4 world;
	if(!scene_rig_select_joint(s,instance,bone_test_joint(s,instance,name)) || !scene_rig_joint_world(s,&world)) return v3(NAN,NAN,NAN);
	return mat4_xform_point(world,v3(0,0,0));
}

static void test_bone_skeleton(void){
	TEST("bone skeletons: grounding, mirrors, segment chains, aim poses and planted IK");
	Scene s={0};
	ASSERT_TRUE(load_scene("apps/scener/scenes/kitten_study.blks",&s));
	void *kitten=NULL;
	for(int i=0;i<s.ninstances && !kitten;i++) for(int j=0;j<s.nobjs;j++)
		if(!strcmp(scene_node_tag(s.objs[j].editNode),"prefab")){ kitten=s.objs[j].editNode; break; }
	ASSERT_TRUE(kitten!=NULL);
	ASSERT_TRUE(bone_test_joint(&s,kitten,"right_shoulder")!=NULL);
	ASSERT_TRUE(bone_test_joint(&s,kitten,"right_ear")!=NULL);
	ASSERT_TRUE(bone_test_joint(&s,kitten,"ribcage")!=NULL);
	ASSERT_TRUE(bone_test_joint(&s,kitten,"tail_3")!=NULL);
	float low=INFINITY;
	for(int i=0;i<s.nobjs;i++) for(int v=0;v<world_mesh(&s.objs[i])->nverts;v++) low=fminf(low,world_mesh(&s.objs[i])->verts[v].pos.z);
	ASSERT_TRUE(low>-0.001f && low<0.005f);
	vec3 left=bone_test_world(&s,kitten,"left_shoulder"),right=bone_test_world(&s,kitten,"right_shoulder");
	ASSERT_TRUE(left.x>0 && fabsf(left.x+right.x)<0.0005f && fabsf(left.y-right.y)<0.0005f && fabsf(left.z-right.z)<0.0005f);
	vec3 paw=bone_test_world(&s,kitten,"left_hind_paw"),elbow=bone_test_world(&s,kitten,"left_forearm");
	scene_select_camera(&s,"Batting");
	vec3 raised=bone_test_world(&s,kitten,"left_forearm");
	ASSERT_TRUE(raised.y<elbow.y-0.03f && raised.z>elbow.z);
	scene_select_camera(&s,"Stretching");
	ASSERT_EQUAL(s.nrigTargets,4);
	for(int i=0;i<s.nrigTargets;i++) ASSERT_TRUE(s.rigTargets[i].reachable);
	ASSERT_TRUE(vlen(vsub(bone_test_world(&s,kitten,"left_hind_paw"),paw))<0.002f);
	vec3 front=bone_test_world(&s,kitten,"left_front_paw");
	ASSERT_TRUE(fabsf(front.y+0.18f)<0.002f && fabsf(front.z-0.02f)<0.002f);
	scene_free(&s);

	Scene authored={0};
	ASSERT_TRUE(window_test_load(&authored,"<scene up=\"z\"><bone name=\"left_leg\" mirror=\"1\" segments=\"2\" aim=\"0 -90\" length=\"20\" radius=\"3\">"
		"<sphere on=\"0 0\" at=\"0.75\" radius=\"1\"/></bone></scene>"));
	int objects=authored.nobjs;
	ASSERT_EQUAL(objects,6);
	snprintf(authored.scenePath,sizeof(authored.scenePath),"%s/scener-bones-%d.blks",window_test_temp_dir(),getpid());
	ASSERT_TRUE(scene_save_all(&authored));
	FILE *file=fopen(authored.scenePath,"rb"); ASSERT_TRUE(file!=NULL);
	char text[BONE_TEST_TEXT_CAPACITY]={0}; fread(text,1,sizeof(text)-1,file); fclose(file);
	ASSERT_TRUE(strstr(text,"generated")==NULL && strstr(text,"right_leg")==NULL && strstr(text,"left_leg_2")==NULL && strstr(text,"_at")==NULL);
	ASSERT_TRUE(strstr(text,"segments=\"2\"")!=NULL && strstr(text,"at=\"0.75\"")!=NULL);
	Scene restored={0};
	ASSERT_TRUE(load_scene(authored.scenePath,&restored));
	ASSERT_EQUAL(restored.nobjs,objects);
	unlink(authored.scenePath);
	scene_free(&authored); scene_free(&restored); PASS();
}

static void test_maps_parse_and_inherit(void){
	TEST("<map> children stack on a shape, a material's maps apply unless the shape has its own, errors are reported");
	Scene s={0};
	ASSERT_TRUE(window_test_load(&s,"<scene><material id=\"stone\" color=\"0.5 0.5 0.5\"><map type=\"noise\" size=\"6\" bump=\"1\"/></material>"
		"<box size=\"10 10 10\" color=\"1 0 0\"><map type=\"bricks\" size=\"24 8\" mortar=\"1\"/><map type=\"checker\" mapping=\"uv\" size=\"0.25\"/></box>"
		"<box pos=\"50 0 0\" size=\"10 10 10\" material=\"stone\" color=\"0 1 0\"/>"
		"<box pos=\"100 0 0\" size=\"10 10 10\"><map type=\"waves\"/></box></scene>"));
	ASSERT_EQUAL(s.nobjs,3);
	ASSERT_EQUAL(s.objs[0].mapCount,2);
	ASSERT_EQUAL(s.maps[s.objs[0].mapFirst].type,MAP_BRICKS);
	ASSERT_TRUE(fabsf(s.maps[s.objs[0].mapFirst].size.x-0.24f)<1e-5f);
	ASSERT_EQUAL(s.maps[s.objs[0].mapFirst+1].mapping,MAPPING_UV);
	ASSERT_EQUAL(s.objs[1].mapCount,1);
	ASSERT_EQUAL(s.maps[s.objs[1].mapFirst].type,MAP_NOISE);
	ASSERT_TRUE(s.objs[1].color.y==1);
	ASSERT_EQUAL(s.objs[2].mapCount,0);
	int bad=0; for(int i=0;i<s.nissues;i++) if(!strcmp(s.issues[i].kind,"map")) bad++;
	ASSERT_EQUAL(bad,1);
	scene_free(&s); PASS();
}

static void test_ignored_attributes_reported(void){
	TEST("load reports misspelled attributes but not deferred pose data; a shape's colour wins over its material's");
	Scene s={0};
	ASSERT_TRUE(window_test_load(&s,"<scene up=\"z\"><camera name=\"A\" textRect=\"0 0 0.5 0.5\"><use-pose instance=\"X\" name=\"P\"/></camera>"
		"<pose name=\"P\"><joint target=\"j\" aim=\"0 0\"/></pose><material id=\"m\" color=\"1 0 0\"/>"
		"<torus radius=\"5\" tube=\"1\"/><box size=\"1 1 1\" material=\"m\" color=\"0 1 0\"/><sphere radius=\"2\"/></scene>"));
	ASSERT_EQUAL(s.ignoredAttributes,2);   /* the torus's radius and tube */
	int green=0; for(int i=0;i<s.nobjs;i++) if(s.objs[i].color.x==0 && s.objs[i].color.y==1 && s.objs[i].color.z==0) green=1;
	ASSERT_TRUE(green);
	scene_free(&s); PASS();
}

static void test_enclosed_light_reported(void){
	TEST("a shadow-casting light sealed in a capped shade is reported; an open drum is not");
	Scene s={0};
	ASSERT_TRUE(window_test_load(&s,"<scene up=\"z\"><cone pos=\"0 0 100\" rot=\"90 0 0\" radius=\"20\" radiusTop=\"5\" height=\"16\"/>"
		"<light pos=\"0 0 98\" radius=\"500\"/><cylinder pos=\"100 0 100\" rot=\"90 0 0\" radius=\"18\" height=\"14\" tube=\"1\"/>"
		"<light pos=\"100 0 99\" radius=\"500\"/><box pos=\"0 0 -1\" size=\"400 400 2\"/></scene>"));
	ASSERT_EQUAL(s.enclosedLights,1);
	scene_free(&s); PASS();
}

static int issues_of_kind(Scene *s,const char *kind){
	int n=0;
	for(int i=0;i<s->nissues;i++) if(!strcmp(s->issues[i].kind,kind)) n++;
	return n;
}

static void test_material_ramps(void){
	TEST("material ramps: 16 shades route to placed objects; a short ramp is rejected and logged");
	Scene s={0};
	ASSERT_TRUE(window_test_load(&s,"<scene up=\"z\"><material id=\"skin\" color=\"0.9 0.7 0.6\" ramp=\""
		"0 0 0 .1 .1 .1 .2 .2 .2 .3 .3 .3 .4 .4 .4 .5 .5 .5 .6 .6 .6 .7 .7 .7 .8 .8 .8 .9 .9 .9 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 1 .5 .5\"/>"
		"<material id=\"flat\" color=\"0.5 0.5 0.5\"/><material id=\"short\" color=\"1 1 1\" ramp=\"0 0 0 1 1 1\"/>"
		"<sphere radius=\"2\" material=\"skin\"/><box size=\"1 1 1\" material=\"flat\"/><sphere pos=\"5 0 0\" radius=\"2\" material=\"short\"/>"
		"<wall length=\"10\" height=\"5\" thickness=\"1\" material=\"skin\"/></scene>"));
	ASSERT_EQUAL(s.nramps,1);
	ASSERT_EQUAL(s.mats[0].ramp,0); ASSERT_EQUAL(s.mats[1].ramp,-1); ASSERT_EQUAL(s.mats[2].ramp,-1);
	ASSERT_EQUAL(issues_of_kind(&s,"material"),1);
	ASSERT_TRUE(fabsf(s.ramps[0].shade[15].y-0.5f)<1e-6f && fabsf(s.ramps[0].shade[3].x-0.3f)<1e-6f);
	int ramped=0, plain=0;
	for(int i=0;i<s.nobjs;i++){ if(s.objs[i].ramp==0) ramped++; else if(s.objs[i].ramp==-1) plain++; else ASSERT_TRUE(0); }
	ASSERT_TRUE(ramped>=2 && plain>=2); /* the sphere and every wall band carry the ramp; box and rejected sphere do not */
	scene_free(&s); PASS();
}

static void test_scene_expressions(void){
	TEST("scene expressions: lets scope to later siblings, {expr} resolves, source text is kept");
	Scene s={0};
	ASSERT_TRUE(window_test_load(&s,"<scene up=\"z\"><let name=\"W\" value=\"200\"/><let name=\"H\" value=\"W / 4\"/>"
		"<light pos=\"0 0 {H*4}\" radius=\"{W*3}\"/><box pos=\"0 0 {H/2}\" size=\"{W} 20 {H}\"/>"
		"<group pos=\"{W}\"><let name=\"H\" value=\"10\"/><box pos=\"0 0 {H/2}\" size=\"10 10 {H}\"/></group>"
		"<box pos=\"0 100 {H/2}\" size=\"10 10 {H}\"/></scene>"));
	ASSERT_EQUAL(s.nissues,0);
	ASSERT_EQUAL(s.nobjs,3);
	vec3 lo,hi;
	scene_get_obj_bounds(&s,0,&lo,&hi);
	ASSERT_TRUE(fabsf(hi.x-lo.x-2.0f)<0.001f && fabsf(hi.z-0.5f)<0.001f);
	scene_get_obj_bounds(&s,1,&lo,&hi);
	ASSERT_TRUE(fabsf(hi.z-0.1f)<0.001f && fabsf(lo.x-1.95f)<0.001f);
	scene_get_obj_bounds(&s,2,&lo,&hi);
	ASSERT_TRUE(fabsf(hi.z-0.5f)<0.001f);
	ASSERT_TRUE(fabsf(s.lights[0].pos.z-2.0f)<0.001f && fabsf(s.lights[0].radius-6.0f)<0.001f);
	const char *raw=NULL;
	for(int i=0;i<scene_node_attr_count(s.objs[0].editNode);i++)
		if(!strcmp(scene_node_attr_name(s.objs[0].editNode,i),"size")) raw=scene_node_attr_value(s.objs[0].editNode,i);
	ASSERT_TRUE(raw && !strcmp(raw,"{W} 20 {H}"));
	ASSERT_TRUE(!strcmp(scene_node_attr(s.objs[0].editNode,"size"),"200 20 50"));
	scene_free(&s);

	ASSERT_TRUE(window_test_load(&s,"<scene up=\"z\"><light pos=\"0 0 100\"/><box size=\"{missing} 1 1\"/>"
		"<box size=\"{t} 1 1\"/><box size=\"{1 1 1\"/><let name=\"2x\" value=\"1\"/></scene>"));
	ASSERT_EQUAL(issues_of_kind(&s,"expression"),4);
	ASSERT_EQUAL(s.issues[0].line,1);
	scene_free(&s); PASS();
}

static void test_scene_check_geometry(void){
	TEST("scene check: floating, intersecting and coplanar geometry, assembly groups and sanityIgnore");
	Scene s={0};
	ASSERT_TRUE(window_test_load(&s,"<scene up=\"z\">\n<light pos=\"0 0 300\" radius=\"900\"/>\n"
		"<box pos=\"0 0 -5\" size=\"1000 1000 10\"/>\n"
		"<box pos=\"0 0 50\" size=\"20 20 20\"/>\n"
		"<box pos=\"100 0 10\" size=\"20 20 20\"/>\n<box pos=\"110 0 10\" size=\"20 20 20\"/>\n"
		"<box pos=\"200 0 10\" size=\"20 20 20\"/>\n<box pos=\"200 0 20\" size=\"10 10 20\"/>\n"
		"<group><box pos=\"300 0 10\" size=\"20 20 20\"/><box pos=\"305 0 10\" size=\"20 20 20\"/></group>\n"
		"<box pos=\"400 0 60\" size=\"5 5 5\" sanityIgnore=\"1\"/>\n</scene>"));
	FILE *sink=fopen("/dev/null","w");
	SceneCheckResult result=scene_check(&s,sink,0);
	fclose(sink);
	ASSERT_EQUAL(result.errors,0);
	ASSERT_EQUAL(issues_of_kind(&s,"floating"),1);
	ASSERT_EQUAL(issues_of_kind(&s,"intersection"),2);
	ASSERT_EQUAL(issues_of_kind(&s,"coplanar"),2);
	for(int i=0;i<s.nissues;i++){
		if(!strcmp(s.issues[i].kind,"floating")) ASSERT_EQUAL(s.issues[i].line,4);
		if(!strcmp(s.issues[i].kind,"intersection")) ASSERT_TRUE(s.issues[i].line==5 || s.issues[i].line==7);
		if(!strcmp(s.issues[i].kind,"coplanar")) ASSERT_TRUE(s.issues[i].line==5 || s.issues[i].line==9);
	}
	ASSERT_EQUAL(result.warnings,5);
	scene_free(&s);

	ASSERT_TRUE(window_test_load(&s,"<scene><box size=\"1 1 1\" material=\"nonesuch\"/><bogus/><prefab source=\"absent/thing\"/></scene>"));
	ASSERT_EQUAL(issues_of_kind(&s,"material"),1);
	ASSERT_EQUAL(issues_of_kind(&s,"element"),1);
	ASSERT_EQUAL(issues_of_kind(&s,"prefab"),1);
	ASSERT_EQUAL(issues_of_kind(&s,"light"),1);
	scene_free(&s);

	/* An open prefab is one body whose materials come from the placing scene; unlit glints need no support. */
	ASSERT_TRUE(window_test_load(&s,"<prefab up=\"y\" front=\"+z\"><box pos=\"0 45 0\" size=\"40 5 40\" material=\"lacquer\"/>"
		"<box pos=\"0 22.5 0\" size=\"5 45 5\"/><sphere pos=\"0 90 0\" radius=\"1\" unlit=\"1\" castShadow=\"0\"/></prefab>"));
	sink=fopen("/dev/null","w");
	result=scene_check(&s,sink,0);
	fclose(sink);
	ASSERT_EQUAL(result.errors,0);
	ASSERT_EQUAL(result.warnings,0);
	scene_free(&s); PASS();
}

static void test_scene_query_records(void){
	TEST("scene query: records name scene nodes and nested prefab instances with world bounds");
	Scene s={0};
	ASSERT_TRUE(load_scene("apps/scener/scenes/sample_room.blks",&s));
	int table=-1;
	for(int r=0;r<s.nrecords;r++) if(scene_node_attr(s.records[r].node,"name") && !strcmp(scene_node_attr(s.records[r].node,"name"),"dining_table")) table=r;
	ASSERT_TRUE(table>=0);
	ASSERT_EQUAL(s.records[table].parent,-1);
	int parts=0;
	for(int i=0;i<s.nobjs;i++) if(s.objs[i].record==table) parts++;
	ASSERT_EQUAL(parts,5);
	FILE *out=tmpfile(); ASSERT_NOT_NULL(out);
	scene_query(&s,out);
	long size=ftell(out); rewind(out);
	char *text=calloc((size_t)size+1,1); ASSERT_NOT_NULL(text);
	size_t got=fread(text,1,(size_t)size,out); (void)got;
	fclose(out);
	ASSERT_TRUE(strstr(text,"\"source\": \"furniture/dining_table\"") && strstr(text,"\"center\": [0, 78, -150]"));
	ASSERT_TRUE(strstr(text,"\"furniture/chair\": {") && strstr(text,"\"seat\": [0, 47.5, 0]"));
	free(text);
	scene_free(&s); PASS();
}

static void test_lathe_profiles_in_centimetres(void){
	TEST("scene shapes: <v> vertices are supported and authored in centimetres");
	Scene s={0};
	ASSERT_TRUE(window_test_load(&s,"<scene up=\"z\"><light pos=\"0 0 100\"/><shape id=\"cup\" closed=\"0\">"
		"<v x=\"0\" y=\"0\"/><v x=\"4\" y=\"0\"/><v x=\"4\" y=\"10\"/><v x=\"0\" y=\"10\"/></shape>"
		"<lathe shape=\"cup\" segments=\"16\" rot=\"90 0 0\" material=\"wood\"/></scene>"));
	ASSERT_EQUAL(s.nissues,0);
	ASSERT_EQUAL(s.nobjs,1);
	vec3 lo,hi;
	scene_get_obj_bounds(&s,0,&lo,&hi);
	ASSERT_TRUE(fabsf(hi.x-0.04f)<0.001f && fabsf(lo.x+0.04f)<0.001f && fabsf(hi.z-0.1f)<0.001f && fabsf(lo.z)<0.001f);
	scene_free(&s); PASS();
}

static void test_query_records_follow_gait_travel(void){
	TEST("scene query: a walking instance's record moves with its gait travel");
	Scene s={0};
	ASSERT_TRUE(load_scene("apps/scener/tests/data/cat-fixture/scenes/biped_walk.blks",&s));
	scene_set_time(&s,2.5f);
	int adam=-1;
	for(int r=0;r<s.nrecords;r++) if(scene_node_attr(s.records[r].node,"source")) adam=r;
	ASSERT_TRUE(adam>=0);
	vec3 origin=mat4_xform_point(s.records[adam].transform,v3(0,0,0));
	float lo=INFINITY,hi=-INFINITY;
	for(int i=0;i<s.nobjs;i++) if(s.objs[i].record==adam){ vec3 a,b; scene_get_obj_bounds(&s,i,&a,&b); lo=fminf(lo,a.y); hi=fmaxf(hi,b.y); }
	ASSERT_TRUE(origin.y<-0.5f && origin.y>lo && origin.y<hi);
	scene_free(&s); PASS();
}

static void test_nested_arch_emits_wall_parts_once(void) {
  TEST("scener walls: a contained arch does not duplicate wall geometry");
  Scene scene = {0};
  ASSERT_TRUE(load_scene("apps/scener/scenes/test_wall_nested_arch.blks", &scene));
  ASSERT_EQUAL(scene.nobjs, 1);
  Shape2D arch=shape2d_window(WINDOW_ROUND_ARCH,2,3,32);
  Mesh opening=gen_profile_extrusion(&arch,0.2f);
  ASSERT_TRUE(fabsf(mesh_signed_volume(world_mesh(&scene.objs[0]))+mesh_signed_volume(&opening)-4.8f)<0.0001f);
  mesh_free(&opening); shape2d_free(&arch);
  scene_free(&scene);
  PASS();
}

static void test_explicit_scene_up_axis(void) {
  TEST("scene up axis controls views without reinterpreting geometry");
  Scene scene={0};
  ASSERT_TRUE(load_scene("apps/scener/tests/zup_scene.blks",&scene));
  ASSERT_TRUE(scene.worldUp.z==1 && scene.worldUp.y==0);
  ASSERT_TRUE(scene.camPos.z>scene.camPos.y);
  vec3 lo,hi;scene_get_obj_bounds(&scene,0,&lo,&hi);
  ASSERT_TRUE(fabsf((hi.z-lo.z)-2)<0.001f);
  ASSERT_TRUE(fabsf((hi.y-lo.y)-0.8f)<0.001f);
  scene_select_camera(&scene,"reverse");
  ASSERT_TRUE(scene.worldUp.z==1 && scene.worldUp.y==0);
  scene_free(&scene);
  ASSERT_TRUE(load_scene("apps/scener/scenes/test_prefab_tint.blks",&scene));
  ASSERT_TRUE(scene.worldUp.y==1 && scene.worldUp.z==0);
  scene_free(&scene);
  PASS();
}

#define WINDOW_TEST_VIEWPORT 100
#define WINDOW_TEST_DRAG_START 50
#define WINDOW_TEST_DRAG_FIRST 70
#define WINDOW_TEST_DRAG_SECOND 80
#define WINDOW_TEST_CAMERA_DISTANCE 5
#define WINDOW_TEST_FOV 60
#define WINDOW_TEST_EPSILON 0.0001f
#define WINDOW_TEST_MID_HEIGHT 1.5f
#define WINDOW_TEST_WIDTH 1.2f
#define WINDOW_TEST_HEIGHT 2.2f
#define WINDOW_TEST_FRAME 0.1f
#define WINDOW_TEST_DEPTH 0.2f
#define WINDOW_TEST_SEGMENTS 32
#define WINDOW_TEST_MIN_SEGMENTS 8
#define WINDOW_TEST_MAX_SEGMENTS 128
#define WINDOW_TEST_FRONT_POINTS 3
#define WINDOW_TEST_MAX_PATH 1024
#define WINDOW_TEST_BARRED_PARTS 3
#define WRAP_TEST_OUTER 1.05f
#define WRAP_TEST_HALF 0.05f
#define WRAP_TEST_VOLUME 0.0314159265f
#define WRAP_TEST_FACET_LOSS 0.005f
#define WINDOW_TEST_BAR_COLS 3
#define WINDOW_TEST_BAR_ROWS 4
#define WINDOW_TEST_BAR 0.04f
#define WINDOW_TEST_BAR_DEPTH 0.1f

static float window_test_area(const Shape2D *p){
	float a=0;
	for(int i=0;i<p->npts;i++){
		vec3 u=p->pts[i],v=p->pts[(i+1)%p->npts]; a+=u.x*v.y-u.y*v.x;
	}
	return a/2;
}

static void test_window_profiles(void){
	TEST("window profiles: inset, watertight frame and exact pane volume for all presets");
	for(int type=WINDOW_RECTANGLE;type<=WINDOW_POINTED_ARCH;type++)
	for(int segments=WINDOW_TEST_MIN_SEGMENTS;segments<=WINDOW_TEST_MAX_SEGMENTS;segments*=2){
		Shape2D outer=shape2d_window(type,WINDOW_TEST_WIDTH,WINDOW_TEST_HEIGHT,segments);
		Shape2D inner=shape2d_inset(&outer,WINDOW_TEST_FRAME);
		ASSERT_TRUE(outer.npts>=WINDOW_TEST_FRONT_POINTS); ASSERT_TRUE(inner.npts>=WINDOW_TEST_FRONT_POINTS);
		for(int i=0;i<outer.npts;i++){
			vec3 a=outer.pts[i],b=outer.pts[(i+1)%outer.npts],edge=vnorm(vsub(b,a));
			float nearest=INFINITY;
			for(int j=0;j<inner.npts;j++) nearest=fminf(nearest,vdot(v3(-edge.y,edge.x,0),vsub(inner.pts[j],a)));
			ASSERT_TRUE(nearest>=WINDOW_TEST_FRAME-WINDOW_TEST_EPSILON);
		}
		Mesh frame=gen_profile_frame(&outer,&inner,WINDOW_TEST_DEPTH);
		Mesh pane=gen_profile_extrusion(&inner,WINDOW_TEST_DEPTH);
		mesh_compute_face_normals(&frame); mesh_build_edges(&frame);
		for(int i=0;i<frame.nedges;i++) ASSERT_TRUE(frame.edges[i].t1>=0);
		for(int i=0;i<frame.ntris;i++){
			Tri t=frame.tris[i];
			ASSERT_TRUE(vlen(vcross(vsub(frame.verts[t.b].pos,frame.verts[t.a].pos),vsub(frame.verts[t.c].pos,frame.verts[t.a].pos)))>0);
		}
		float expected=window_test_area(&outer)*WINDOW_TEST_DEPTH;
		ASSERT_TRUE(fabsf(mesh_signed_volume(&frame)+mesh_signed_volume(&pane)-expected)<WINDOW_TEST_EPSILON);
		Shape2D invalid=shape2d_inset(&outer,WINDOW_TEST_WIDTH);
		ASSERT_EQUAL(invalid.npts,0);
		shape2d_free(&outer); shape2d_free(&inner); shape2d_free(&invalid); mesh_free(&frame); mesh_free(&pane);
	}
	PASS();
}

static const char *window_test_temp_dir(void){
	const char *path=getenv("TEMP");
	if(!path || !*path) path=getenv("TMP");
	if(!path || !*path) path=getenv("TMPDIR");
	return path && *path ? path : ".";
}

static int window_test_load(Scene *s,const char *xml){
	char path[WINDOW_TEST_MAX_PATH];
	int len=snprintf(path,sizeof(path),"%s/scener-window-XXXXXX",window_test_temp_dir());
	if(len<0 || (size_t)len>=sizeof(path)) return 0;
	int fd=mkstemp(path); if(fd<0) return 0;
	FILE *file=fdopen(fd,"w"); if(!file){ close(fd); unlink(path); return 0; }
	fputs(xml,file); fclose(file);
	int result=load_scene(path,s); unlink(path); return result;
}

static void test_scene_coordinate_conventions(void){
	TEST("scene conventions: explicit 3ds Max conversion and native axes stay independent");
	Scene converted={0},native={0};
	ASSERT_TRUE(window_test_load(&converted,"<scene convention='3dsmax'><camera name='view' pos='100 -200 300' look='0 0 100'/>"
		"<box size='100 200 300'/></scene>"));
	ASSERT_TRUE(converted.convention3dsMax); ASSERT_TRUE(converted.worldUp.y==1);
	ASSERT_TRUE(converted.camPos.x==1 && converted.camPos.y==3 && converted.camPos.z==2);
	vec3 lo,hi; scene_get_obj_bounds(&converted,0,&lo,&hi);
	ASSERT_TRUE(fabsf((hi.y-lo.y)-3)<WINDOW_TEST_EPSILON);
	ASSERT_TRUE(fabsf((hi.z-lo.z)-2)<WINDOW_TEST_EPSILON);
	ASSERT_TRUE(window_test_load(&native,"<scene><box size='100 200 300'/></scene>"));
	ASSERT_FALSE(native.convention3dsMax); ASSERT_TRUE(native.worldUp.y==1);
	scene_get_obj_bounds(&native,0,&lo,&hi);
	ASSERT_TRUE(fabsf((hi.y-lo.y)-2)<WINDOW_TEST_EPSILON);
	ASSERT_TRUE(fabsf((hi.z-lo.z)-3)<WINDOW_TEST_EPSILON);
	scene_select_camera(&converted,"view");
	ASSERT_TRUE(converted.camPos.y==3 && converted.camPos.z==2);
	scene_free(&converted); scene_free(&native); PASS();
}

static int window_test_wall_at(Scene *s,vec3 point){
	for(int o=0;o<s->nobjs;o++){
		if(strcmp(scene_node_tag(s->objs[o].editNode),"wall")) continue;
		Mesh *m=world_mesh(&s->objs[o]);
		for(int i=0;i<m->ntris;i++){
			Tri t=m->tris[i]; vec3 a=m->verts[t.a].pos,b=m->verts[t.b].pos,c=m->verts[t.c].pos;
			float area=(b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
			if(fabsf(area)<WINDOW_TEST_EPSILON) continue;
			float u=((b.x-point.x)*(c.y-point.y)-(b.y-point.y)*(c.x-point.x))/area;
			float v=((c.x-point.x)*(a.y-point.y)-(c.y-point.y)*(a.x-point.x))/area;
			if(u>=0&&v>=0&&u+v<=1) return 1;
		}
	}
	return 0;
}

static void test_window_wall_cutting(void){
	TEST("window wall cuts follow the outer silhouette, with no authored cutter");
	Scene s={0};
	ASSERT_TRUE(window_test_load(&s,"<scene><wall length='400' height='300' thickness='60'/>"
		"<window preset='round-arch' width='120' height='180' pos='0 150 0' frameWidth='10' depth='12' segments='8'/></scene>"));
	ASSERT_EQUAL(s.nnegativeProfiles,1);
	ASSERT_FALSE(window_test_wall_at(&s,v3(0,2,0)));
	ASSERT_TRUE(window_test_wall_at(&s,v3(0,WINDOW_TEST_FRAME,0)));
	ASSERT_TRUE(window_test_wall_at(&s,v3(WINDOW_TEST_WIDTH/2-WINDOW_TEST_FRAME,WINDOW_TEST_HEIGHT+WINDOW_TEST_FRAME,0)));
	ASSERT_FALSE(window_test_wall_at(&s,v3(0,WINDOW_TEST_HEIGHT+WINDOW_TEST_FRAME,0)));
	ASSERT_TRUE(window_test_wall_at(&s,v3(WINDOW_TEST_WIDTH,1,0)));
	ASSERT_EQUAL(s.nobjs,WINDOW_TEST_FRONT_POINTS);
	ASSERT_TRUE(s.objs[1].castsShadow); ASSERT_FALSE(s.objs[2].castsShadow);
	ASSERT_TRUE(s.objs[1].editNode==s.objs[2].editNode);
	scene_free(&s);
	PASS();
}

static void test_window_cut_transforms_and_union(void){
	TEST("window cuts preserve scale, mirrors, overlap, clipping and camera overrides");
	Scene s={0};
	ASSERT_TRUE(window_test_load(&s,"<scene>"
		"<camera name='base'/><camera name='moved'><transform target='insert' pos='100 0 0'/></camera>"
		"<wall length='400' height='300' thickness='60'/>"
		"<group name='insert' pos='0 150 0' scale='-2 1 1'><window preset='cottage' width='100' height='100' sill='0'/></group>"
		"</scene>"));
	ASSERT_FALSE(window_test_wall_at(&s,v3(0,WINDOW_TEST_MID_HEIGHT,0)));
	ASSERT_FALSE(window_test_wall_at(&s,v3(1-WINDOW_TEST_FRAME,WINDOW_TEST_MID_HEIGHT,0)));
	/* The override moves the mirrored insert along the scene's +X, not its own flipped axis. */
	scene_select_camera(&s,"moved");
	ASSERT_TRUE(window_test_wall_at(&s,v3(-0.5f,WINDOW_TEST_MID_HEIGHT,0)));
	ASSERT_FALSE(window_test_wall_at(&s,v3(2-WINDOW_TEST_FRAME,WINDOW_TEST_MID_HEIGHT,0)));
	scene_select_camera(&s,"base");
	ASSERT_FALSE(window_test_wall_at(&s,v3(0,WINDOW_TEST_MID_HEIGHT,0)));
	scene_free(&s);
	ASSERT_TRUE(window_test_load(&s,"<scene><wall length='400' height='300' thickness='60'/>"
		"<window preset='cottage' width='100' height='100' pos='0 100 0' sill='0'/>"
		"<window preset='cottage' width='100' height='100' pos='0 200 0' sill='0'/>"
		"<window preset='gothic' width='120' height='220' pos='190 250 0'/>"
		"<bool-negative-box pos='-150 150 0' size='50 50 100'/></scene>"));
	ASSERT_FALSE(window_test_wall_at(&s,v3(0,1,0)));
	ASSERT_FALSE(window_test_wall_at(&s,v3(0,2,0)));
	ASSERT_TRUE(window_test_wall_at(&s,v3(1,1,0)));
	ASSERT_FALSE(window_test_wall_at(&s,v3(-1-WINDOW_TEST_WIDTH/2,1+WINDOW_TEST_WIDTH/2,0)));
	ASSERT_FALSE(window_test_wall_at(&s,v3(2-WINDOW_TEST_FRAME,2,0)));
	scene_free(&s);
	PASS();
}

static int window_test_write_prefab(const char *name,const char *xml){
	char dir[WINDOW_TEST_MAX_PATH],path[WINDOW_TEST_MAX_PATH];
	snprintf(dir,sizeof(dir),"%s/prefabs",window_test_temp_dir());
	test_mkdir(dir,0777);
	snprintf(path,sizeof(path),"%s/%s.blk",dir,name);
	FILE *file=fopen(path,"w"); if(!file) return 0;
	fputs(xml,file); fclose(file); return 1;
}

static void test_far_meshes_keep_their_winding(void){
	TEST("scene check: boxes stored far from the origin keep outward normals and touching faces are not coplanar");
	Scene s={0};
	ASSERT_TRUE(window_test_load(&s,"<scene up=\"z\"><light pos=\"0 0 100\"/>\n"
		"<group pos=\"0 0 -40000\"><group pos=\"-380 -330 140\" rot=\"0 0 93.9\"><box pos=\"0 2 11\" size=\"13 30 18\"/>\n"
		"<box pos=\"-6.65 6 12\" size=\"0.3 10 5\"/><box pos=\"0 11 22.5\" size=\"3 2 5\"/></group></group></scene>"));
	ASSERT_EQUAL(s.nobjs,3);
	for(int i=0;i<s.nobjs;i++) ASSERT_TRUE(mesh_signed_volume(world_mesh(&s.objs[i]))>0);
	FILE *sink=fopen("/dev/null","w"); scene_check(&s,sink,0); fclose(sink);
	ASSERT_EQUAL(issues_of_kind(&s,"coplanar"),0);
	ASSERT_EQUAL(issues_of_kind(&s,"intersection"),0);
	scene_free(&s); PASS();
}

static void test_noise_in_centimetres_keeps_corners_joined(void){
	TEST("noise modifier: strength is centimetres and a box's repeated corners move together");
	Scene s={0};
	ASSERT_TRUE(window_test_load(&s,"<scene up=\"z\"><light pos=\"0 0 100\"/>"
		"<box pos=\"0 0 20\" size=\"40 40 40\"><noise strength=\"2\" seed=\"3\"/></box></scene>"));
	ASSERT_EQUAL(s.nobjs,1);
	vec3 lo,hi; scene_get_obj_bounds(&s,0,&lo,&hi);
	ASSERT_TRUE(hi.x-lo.x>0.4f && hi.x-lo.x<0.44f && hi.z-lo.z>0.4f && hi.z-lo.z<0.44f);
	Mesh *m=world_mesh(&s.objs[0]); int distinct=0;
	for(int i=0;i<m->nverts;i++){
		int seen=0;
		for(int j=0;j<i && !seen;j++) seen=vlen(vsub(m->verts[i].pos,m->verts[j].pos))<WINDOW_TEST_EPSILON;
		distinct+=!seen;
	}
	ASSERT_EQUAL(distinct,8);
	scene_free(&s); PASS();
}

static void test_lofts_share_a_cross_shape(void){
	TEST("lofts: several sweeps of one closed cross-section leave the shape's normals intact");
	Scene s={0};
	ASSERT_TRUE(window_test_load(&s,"<scene up=\"z\"><light pos=\"0 0 100\"/>"
		"<shape id=\"path\"><v x=\"0\" y=\"0\"/><v x=\"50\" y=\"20\"/><v x=\"100\" y=\"0\"/></shape>"
		"<shape id=\"cross\" closed=\"1\"><v x=\"-5\" y=\"-5\"/><v x=\"5\" y=\"-5\"/><v x=\"5\" y=\"5\"/><v x=\"-5\" y=\"5\"/></shape>"
		"<loft pathShape=\"path\" crossShape=\"cross\"/><loft pathShape=\"path\" crossShape=\"cross\" pos=\"0 50 0\"/>"
		"<loft pathShape=\"path\" crossShape=\"cross\" pos=\"0 100 0\"/><lathe shape=\"absent\"/></scene>"));
	ASSERT_EQUAL(s.nobjs,3);
	for(int i=0;i<s.nobjs;i++) ASSERT_TRUE(world_mesh(&s.objs[i])->nverts>0);
	ASSERT_EQUAL(s.nshapes,2);
	for(int i=0;i<s.nshapes;i++) ASSERT_TRUE(s.shapes[i].nrm!=NULL);
	ASSERT_EQUAL(issues_of_kind(&s,"shape"),1);
	scene_free(&s); PASS();
}

static void test_prefab_shapes_survive_camera_changes(void){
	TEST("prefab <shape> profiles stay available when a camera rebuilds the view");
	ASSERT_TRUE(window_test_write_prefab("vase","<prefab up=\"z\" front=\"-y\"><shape id=\"vase_profile\">"
		"<v x=\"0\" y=\"0\"/><v x=\"10\" y=\"0\"/><v x=\"8\" y=\"20\"/><v x=\"0\" y=\"20\"/></shape>"
		"<lathe shape=\"vase_profile\" segments=\"12\" rot=\"90 0 0\"/></prefab>"));
	Scene s={0};
	ASSERT_TRUE(window_test_load(&s,"<scene up=\"z\"><light pos=\"0 0 100\"/>"
		"<camera name=\"a\" pos=\"-100 -100 60\" look=\"0 0 15\"/>"
		"<camera name=\"b\" pos=\"-100 -100 60\" look=\"0 0 15\"><transform target=\"Vase\" pos=\"0 0 10\"/></camera>"
		"<prefab source=\"vase\" name=\"Vase\"/></scene>"));
	ASSERT_EQUAL(s.nobjs,1);
	scene_select_camera(&s,"b");
	ASSERT_EQUAL(s.nobjs,1);
	ASSERT_EQUAL(issues_of_kind(&s,"shape"),0);
	vec3 lo,hi; scene_get_obj_bounds(&s,0,&lo,&hi);
	ASSERT_TRUE(fabsf(lo.z-0.1f)<WINDOW_TEST_EPSILON && fabsf(hi.z-0.3f)<WINDOW_TEST_EPSILON);
	scene_free(&s); PASS();
}

static void test_camera_keys(void) {
  TEST("camera keys interpolate, hold, and seek backwards across cuts");
  Scene s={0};
  ASSERT_TRUE(window_test_load(&s,"<scene up=\"z\"><camera name=\"Fixed\" pos=\"0 -200 150\"/>"
    "<camera name=\"Move\" pos=\"0 -200 100\" look=\"0 0 100\" fov=\"40\">"
    "<key t=\"1\"/><key t=\"3\" pos=\"200 -200 150\" look=\"100 0 150\" fov=\"30\"/>"
    "<key t=\"4\" pos=\"300 -200 150\" ease=\"1\"/></camera></scene>"));
  scene_set_time(&s,2);
  scene_select_camera(&s,"Move");
  ASSERT_TRUE(fabsf(s.camPos.x-1)<.001f && fabsf(s.camLook.x-.5f)<.001f && s.camFov==35);
  scene_set_time(&s,5);
  ASSERT_TRUE(s.camPos.x==3 && s.camFov==30);
  scene_set_time(&s,3.25f);
  ASSERT_TRUE(fabsf(s.camPos.x-2.15625f)<.001f);
  scene_set_time(&s,.5f);
  ASSERT_TRUE(s.camPos.x==0 && s.camFov==40);
  scene_free(&s);
  PASS();
}

static void test_camera_transforms_use_the_parent_frame(void){
	TEST("camera transforms move along the parent's axes and turn about the target's pivot");
	Scene s={0};
	ASSERT_TRUE(window_test_load(&s,"<scene up=\"z\"><light pos=\"0 0 100\"/>"
		"<camera name=\"a\" pos=\"-150 -150 100\" look=\"0 0 20\"/>"
		"<camera name=\"b\" pos=\"-150 -150 100\" look=\"0 0 20\"><transform target=\"Crate\" pos=\"100 0 0\"/></camera>"
		"<camera name=\"c\" pos=\"-150 -150 100\" look=\"0 0 20\"><transform target=\"Crate\" rot=\"0 0 90\"/></camera>"
		"<group name=\"Crate\" rot=\"0 0 90\"><box pos=\"0 0 10\" size=\"40 20 20\"/></group></scene>"));
	vec3 lo,hi; scene_get_obj_bounds(&s,0,&lo,&hi);
	ASSERT_TRUE(fabsf(lo.x+0.1f)<WINDOW_TEST_EPSILON && fabsf(hi.y-0.2f)<WINDOW_TEST_EPSILON);
	scene_select_camera(&s,"b");
	scene_get_obj_bounds(&s,0,&lo,&hi);
	ASSERT_TRUE(fabsf(lo.x-0.9f)<WINDOW_TEST_EPSILON && fabsf(hi.x-1.1f)<WINDOW_TEST_EPSILON && fabsf(hi.y-0.2f)<WINDOW_TEST_EPSILON);
	scene_select_camera(&s,"c");
	scene_get_obj_bounds(&s,0,&lo,&hi);
	ASSERT_TRUE(fabsf(lo.x+0.2f)<WINDOW_TEST_EPSILON && fabsf(hi.x-0.2f)<WINDOW_TEST_EPSILON && fabsf(hi.y-0.1f)<WINDOW_TEST_EPSILON);
	scene_free(&s); PASS();
}

static void test_check_reports_each_camera_view(void){
	TEST("scene check: a camera's transforms are checked in that camera's view and the issue names it");
	Scene s={0};
	ASSERT_TRUE(window_test_load(&s,"<scene up=\"z\"><light pos=\"0 0 100\"/>"
		"<camera name=\"a\" pos=\"-150 -150 100\" look=\"0 0 20\"/>"
		"<camera name=\"b\" pos=\"-150 -150 100\" look=\"0 0 20\"><transform target=\"Crate\" pos=\"0 0 50\"/></camera>"
		"<box name=\"Crate\" pos=\"0 0 10\" size=\"20 20 20\"/><box pos=\"0 0 -5\" size=\"400 400 10\"/></scene>"));
	FILE *sink=fopen("/dev/null","w");
	SceneCheckResult result=scene_check(&s,sink,0);
	ASSERT_EQUAL(result.warnings,0);
	scene_select_camera(&s,"b");
	scene_check_geometry(&s,"b");
	result=scene_check_report(&s,sink,0);
	fclose(sink);
	ASSERT_EQUAL(result.warnings,1);
	ASSERT_EQUAL(issues_of_kind(&s,"floating"),1);
	for(int i=0;i<s.nissues;i++) if(!strcmp(s.issues[i].kind,"floating")) ASSERT_TRUE(!strcmp(s.issues[i].camera,"b"));
	scene_free(&s); PASS();
}

static void test_window_invalid_and_opt_out(void){
	TEST("invalid windows never cut walls; cutWalls and pane can be disabled");
	Scene s={0};
	ASSERT_TRUE(window_test_load(&s,"<scene><wall length='400' height='300' thickness='60'/>"
		"<window preset='gothic' width='120' height='20'/>"
		"<window preset='unknown'/><window frameWidth='200'/>"
		"<window preset='cottage' pos='0 150 0' cutWalls='0' pane='0' sill='0'/></scene>"));
	ASSERT_EQUAL(s.nnegativeProfiles,0);
	ASSERT_EQUAL(s.nobjs,2);
	ASSERT_TRUE(window_test_wall_at(&s,v3(0,1,0)));
	scene_free(&s);
	PASS();
}

static void test_window_glazing_bars(void){
	TEST("window bars: one lattice of the expected volume beside frame and pane; invalid bars reject the window");
	Scene s={0};
	ASSERT_TRUE(window_test_load(&s,"<scene><sun/><window preset='cottage' width='120' height='220' frameWidth='10' depth='20' sill='0'"
		" bars='3 4' barWidth='4' barDepth='10'/></scene>"));
	ASSERT_EQUAL(s.ignoredAttributes,0);
	ASSERT_EQUAL(s.nobjs,WINDOW_TEST_BARRED_PARTS);
	SceneObj *bars=&s.objs[WINDOW_TEST_BARRED_PARTS-1];
	ASSERT_TRUE(bars->castsShadow); ASSERT_TRUE(bars->editNode==s.objs[0].editNode);
	/* A 100 x 200 cm opening less twelve panes, each a cell shrunk by the 4 cm bar, 10 cm deep. */
	float cellW=1.0f/WINDOW_TEST_BAR_COLS,cellH=2.0f/WINDOW_TEST_BAR_ROWS;
	float expected=(1.0f*2.0f-WINDOW_TEST_BAR_COLS*WINDOW_TEST_BAR_ROWS*(cellW-WINDOW_TEST_BAR)*(cellH-WINDOW_TEST_BAR))*WINDOW_TEST_BAR_DEPTH;
	ASSERT_TRUE(fabsf(mesh_signed_volume(world_mesh(bars))-expected)<WINDOW_TEST_EPSILON);
	scene_free(&s);
	ASSERT_TRUE(window_test_load(&s,"<scene><sun/><window preset='round-arch' width='120' height='180' bars='3 4'/></scene>"));
	ASSERT_EQUAL(s.nobjs,WINDOW_TEST_BARRED_PARTS);
	ASSERT_TRUE(mesh_signed_volume(world_mesh(&s.objs[WINDOW_TEST_BARRED_PARTS-1]))>0);
	scene_free(&s);
	ASSERT_TRUE(window_test_load(&s,"<scene><sun/><wall length='400' height='300' thickness='60'/>"
		"<window pos='0 150 0' bars='0 2'/><window pos='0 150 0' bars='3 4' barWidth='60'/>"
		"<window pos='0 150 0' bars='2' barDepth='500'/></scene>"));
	ASSERT_EQUAL(s.nnegativeProfiles,0);
	ASSERT_EQUAL(s.nobjs,1);
	scene_free(&s);
	PASS();
}

static void test_group_wrap(void){
	TEST("group wrapRadius: a slab becomes a watertight half ring of the same volume; lights follow; nesting warns");
	Scene s={0};
	/* 100 cm radius, a slab pi metres long: it wraps half a turn about the axis one metre in front of it. */
	ASSERT_TRUE(window_test_load(&s,"<scene><group wrapRadius='100'><box size='314.159265 10 10'/>"
		"<light pos='157.079633 0 0'/></group></scene>"));
	ASSERT_EQUAL(s.ignoredAttributes,0); ASSERT_EQUAL(s.nobjs,1); ASSERT_EQUAL(s.nlights,1);
	Mesh *ring=world_mesh(&s.objs[0]);
	vec3 lo,hi; scene_get_obj_bounds(&s,0,&lo,&hi);
	ASSERT_TRUE(fabsf(lo.x+WRAP_TEST_OUTER)<WINDOW_TEST_EPSILON && fabsf(hi.x-WRAP_TEST_OUTER)<WINDOW_TEST_EPSILON);
	ASSERT_TRUE(fabsf(lo.z+WRAP_TEST_HALF)<WINDOW_TEST_EPSILON && fabsf(hi.z-1)<WINDOW_TEST_EPSILON);
	ASSERT_TRUE(fabsf(mesh_signed_volume(ring)/WRAP_TEST_VOLUME-1)<WRAP_TEST_FACET_LOSS);
	mesh_compute_face_normals(ring); mesh_build_edges(ring);
	for(int i=0;i<ring->nedges;i++) ASSERT_TRUE(ring->edges[i].t1>=0);
	ASSERT_TRUE(fabsf(s.lights[0].pos.x-1)<WINDOW_TEST_EPSILON && fabsf(s.lights[0].pos.z-1)<WINDOW_TEST_EPSILON);
	scene_free(&s);
	/* A negative radius puts the axis behind the slab; a window keeps cutting its wall inside a wrapped group. */
	ASSERT_TRUE(window_test_load(&s,"<scene><sun/><group wrapRadius='-100'><box size='314.159265 10 10'/></group>"
		"<group pos='0 0 500' wrapRadius='600'><wall length='400' height='300' thickness='20'/>"
		"<window preset='cottage' pos='0 150 0' width='100' height='100' sill='0' pane='0'/>"
		"<group wrapRadius='50'><box size='10 10 10'/></group></group></scene>"));
	scene_get_obj_bounds(&s,0,&lo,&hi);
	ASSERT_TRUE(fabsf(lo.z+1)<WINDOW_TEST_EPSILON && fabsf(hi.z-WRAP_TEST_HALF)<WINDOW_TEST_EPSILON);
	ASSERT_EQUAL(s.nnegativeProfiles,1);
	int warned=0; for(int i=0;i<s.nissues;i++) if(strstr(s.issues[i].message,"wrapRadius")) warned=1;
	ASSERT_TRUE(warned);
	scene_free(&s);
	PASS();
}

static void test_scene_occlusion_attributes(void){
	TEST("scene aoRadius, aoStrength and aoDirect: centimetres in, defaults kept, out-of-range values clamped");
	Scene s={0};
	ASSERT_TRUE(window_test_load(&s,"<scene><sun/><box size='1 1 1'/></scene>"));
	ASSERT_TRUE(s.aoRadius==SCENE_AO_RADIUS && s.aoStrength==1 && s.aoDirect==0);
	scene_free(&s);
	ASSERT_TRUE(window_test_load(&s,"<scene aoRadius='60' aoStrength='1.5' aoDirect='0.5'><sun/><box size='1 1 1'/></scene>"));
	ASSERT_EQUAL(s.ignoredAttributes,0);
	ASSERT_TRUE(fabsf(s.aoRadius-0.6f)<WINDOW_TEST_EPSILON && s.aoStrength==1.5f && s.aoDirect==0.5f);
	scene_free(&s);
	ASSERT_TRUE(window_test_load(&s,"<scene aoRadius='-5' aoStrength='-1' aoDirect='3'><sun/><box size='1 1 1'/></scene>"));
	ASSERT_TRUE(s.aoRadius==SCENE_AO_RADIUS && s.aoStrength==0 && s.aoDirect==1);
	scene_free(&s);
	PASS();
}

static void test_window_picking_through_wall(void){
	TEST("window picking: holes in a wall's bounds do not intercept window clicks");
	Scene s={0};
	ASSERT_TRUE(window_test_load(&s,"<scene><wall length='400' height='300' thickness='60'/>"
		"<window pos='0 150 0' width='120' height='180' frameWidth='10' depth='12'/></scene>"));
	int hit=scene_pick_object(&s,v3(0,WINDOW_TEST_MID_HEIGHT,WINDOW_TEST_CAMERA_DISTANCE),v3(0,0,-1),NULL);
	ASSERT_TRUE(hit>=0); ASSERT_TRUE(!strcmp(scene_node_tag(s.selectedNode),"window"));
	hit=scene_pick_object(&s,v3(WINDOW_TEST_WIDTH,WINDOW_TEST_MID_HEIGHT,WINDOW_TEST_CAMERA_DISTANCE),v3(0,0,-1),NULL);
	ASSERT_TRUE(hit>=0); ASSERT_TRUE(!strcmp(scene_node_tag(s.selectedNode),"wall"));
	scene_free(&s); PASS();
}

static void test_window_drag_recuts_wall(void){
	TEST("window drag: old hole closes and new hole follows every mouse move");
	Scene s={0};
	ASSERT_TRUE(window_test_load(&s,"<scene><wall length='600' height='300' thickness='32' lowerHeight='150' lowerColor='0.2 0.3 0.4' middleTrimHeight='10' bottomTrimHeight='10' trimSide='both'/>"
		"<window preset='cottage' pos='0 150 0' width='100' height='100' sill='0'/></scene>"));
	for(int i=0;i<s.nobjs;i++) if(!strcmp(scene_node_tag(s.objs[i].editNode),"window")){ s.selectedObj=i; break; }
	s.selectedNode=s.objs[s.selectedObj].editNode; s.editMode=EDIT_W_MOVE;
	gizmo_begin_drag(&s,GIZMO_AXIS_X,WINDOW_TEST_DRAG_START,WINDOW_TEST_DRAG_START);
	vec3 eye=v3(0,WINDOW_TEST_MID_HEIGHT,WINDOW_TEST_CAMERA_DISTANCE),right=v3(1,0,0),up=v3(0,1,0),look=v3(0,0,-1);
	gizmo_apply_drag(&s,WINDOW_TEST_DRAG_FIRST,WINDOW_TEST_DRAG_START,WINDOW_TEST_VIEWPORT,WINDOW_TEST_VIEWPORT,eye,right,up,look,WINDOW_TEST_FOV);
	ASSERT_TRUE(window_test_wall_at(&s,v3(0,WINDOW_TEST_MID_HEIGHT,0)));
	ASSERT_FALSE(window_test_wall_at(&s,v3(1,WINDOW_TEST_MID_HEIGHT,0)));
	gizmo_apply_drag(&s,WINDOW_TEST_DRAG_SECOND,WINDOW_TEST_DRAG_START,WINDOW_TEST_VIEWPORT,WINDOW_TEST_VIEWPORT,eye,right,up,look,WINDOW_TEST_FOV);
	ASSERT_TRUE(window_test_wall_at(&s,v3(1,WINDOW_TEST_MID_HEIGHT,0)));
	ASSERT_FALSE(window_test_wall_at(&s,v3(2-WINDOW_TEST_DEPTH,WINDOW_TEST_MID_HEIGHT,0)));
	scene_free(&s); PASS();
}

static void test_window_creation_persists(void){
	TEST("window creation: one source element survives save/reload and owns all parts");
	Scene s={0};
	ASSERT_TRUE(window_test_load(&s,"<scene up='z'><wall length='400' height='300' thickness='32' rot='90 0 0'/></scene>"));
	ASSERT_TRUE(scene_create_window(&s,"gothic",v3(0,0,0)));
	ASSERT_EQUAL(s.nnegativeProfiles,1);
	ASSERT_TRUE(s.selectedNode!=NULL);
	ASSERT_TRUE(!strcmp(scene_node_tag(s.selectedNode),"window"));
	ASSERT_TRUE(!strcmp(scene_node_attr(s.selectedNode,"rot"),"90 0 0"));
	int parts=0;
	for(int i=0;i<s.nobjs;i++) if(s.objs[i].editNode==s.selectedNode) parts++;
	ASSERT_EQUAL(parts,2);
	ASSERT_TRUE(scene_save_all(&s));
	Scene restored={0}; ASSERT_TRUE(load_scene(s.scenePath,&restored));
	ASSERT_EQUAL(restored.nnegativeProfiles,1);
	ASSERT_EQUAL(restored.nobjs,s.nobjs);
	unlink(s.scenePath); scene_free(&s); scene_free(&restored);
	PASS();
}


#define DOOR_TEST_MAX_XML 1024
#define DOOR_TEST_WIDTH 1.54f
#define DOOR_TEST_HEIGHT 2.70f
#define DOOR_TEST_FRAME 0.10f
#define DOOR_TEST_GAP 0.002f
#define DOOR_TEST_DEPTH 0.20f
#define DOOR_TEST_PET_WIDTH 0.40f
#define DOOR_TEST_PET_HEIGHT 0.48f
#define DOOR_TEST_TRIM 0.02f
#define DOOR_TEST_LEAF_DEPTH 0.08f
#define DOOR_TEST_SEGMENTS 32

static void test_door_fit_swing_and_pet_opening(void){
	TEST("procedural doors: matched frame/leaf, floor passage, hinge swing and fixed wall cutter");
	const char *presets[]={"rectangular","round-arch","gothic"};
	for(int p=0;p<(int)(sizeof(presets)/sizeof(presets[0]));p++){
		Scene closed={0},opened={0}; char xml[DOOR_TEST_MAX_XML];
		snprintf(xml,sizeof(xml),"<scene><door preset='%s' width='154' height='270' frameWidth='10' depth='20' leafDepth='8' clearance='0.2' handle='0' petWidth='40' petHeight='48' petFrameWidth='2'/></scene>",presets[p]);
		ASSERT_TRUE(window_test_load(&closed,xml));
		ASSERT_EQUAL(closed.nnegativeProfiles,1); ASSERT_EQUAL(closed.nobjs,3);
		ASSERT_TRUE(closed.objs[0].editNode==closed.objs[1].editNode&&closed.objs[1].editNode==closed.objs[2].editNode);
		vec3 lo=v3(INFINITY,INFINITY,INFINITY);
		for(int i=0;i<world_mesh(&closed.objs[1])->nverts;i++){
			vec3 v=world_mesh(&closed.objs[1])->verts[i].pos;lo.x=fminf(lo.x,v.x);lo.y=fminf(lo.y,v.y);
		}
		ASSERT_TRUE(fabsf(lo.x-(-DOOR_TEST_WIDTH/2+DOOR_TEST_FRAME+DOOR_TEST_GAP))<WINDOW_TEST_EPSILON);
		ASSERT_TRUE(fabsf(lo.y-(-DOOR_TEST_HEIGHT/2+DOOR_TEST_GAP))<WINDOW_TEST_EPSILON);
		Shape2D inner=shape2d_inset(&closed.negativeProfiles[0].profile,DOOR_TEST_FRAME);
		for(int i=0;i<inner.npts;i++) if(inner.pts[i].y<=-DOOR_TEST_HEIGHT/2+DOOR_TEST_FRAME+WINDOW_TEST_EPSILON) inner.pts[i].y=-DOOR_TEST_HEIGHT/2;
		Shape2D leaf=shape2d_inset(&inner,DOOR_TEST_GAP);
		Shape2D pet=shape2d_window(WINDOW_ROUND_ARCH,DOOR_TEST_PET_WIDTH+2*DOOR_TEST_TRIM,DOOR_TEST_PET_HEIGHT+DOOR_TEST_TRIM,DOOR_TEST_SEGMENTS);
		float expected=(window_test_area(&leaf)-window_test_area(&pet))*DOOR_TEST_LEAF_DEPTH;
		ASSERT_TRUE(fabsf(mesh_signed_volume(world_mesh(&closed.objs[1]))-expected)<WINDOW_TEST_EPSILON);
		shape2d_free(&inner);shape2d_free(&leaf);shape2d_free(&pet);
		for(int side=-1;side<=1;side+=2){
			snprintf(xml,sizeof(xml),"<scene><door preset='%s' width='154' height='270' frameWidth='10' depth='20' leafDepth='8' clearance='0.2' handle='0' petWidth='40' petHeight='48' petFrameWidth='2' hinge='%s' openAngle='90'/></scene>",presets[p],side<0?"left":"right");
			ASSERT_TRUE(window_test_load(&opened,xml)); ASSERT_EQUAL(opened.nobjs,closed.nobjs);
			ASSERT_EQUAL(opened.negativeProfiles[0].profile.npts,closed.negativeProfiles[0].profile.npts);
			for(int i=0;i<world_mesh(&closed.objs[0])->nverts;i++) ASSERT_TRUE(vlen(vsub(world_mesh(&closed.objs[0])->verts[i].pos,world_mesh(&opened.objs[0])->verts[i].pos))<WINDOW_TEST_EPSILON);
			float hingeX=side*(DOOR_TEST_WIDTH/2-DOOR_TEST_FRAME);
			for(int o=1;o<closed.nobjs;o++) for(int i=0;i<world_mesh(&closed.objs[o])->nverts;i++){
				vec3 a=world_mesh(&closed.objs[o])->verts[i].pos,b=world_mesh(&opened.objs[o])->verts[i].pos;
				ASSERT_TRUE(fabsf(b.x-(hingeX+side*(a.z-DOOR_TEST_DEPTH/2)))<WINDOW_TEST_EPSILON);
				ASSERT_TRUE(fabsf(b.y-a.y)<WINDOW_TEST_EPSILON);
				ASSERT_TRUE(fabsf(b.z-(DOOR_TEST_DEPTH/2-side*(a.x-hingeX)))<WINDOW_TEST_EPSILON);
			}
			scene_free(&opened);
		}
		scene_free(&closed);
	}
	Scene s={0};
	ASSERT_TRUE(window_test_load(&s,"<scene><wall length='400' height='300' thickness='24'/><door preset='round-arch' width='154' height='270' pos='0 135 0'/></scene>"));
	ASSERT_FALSE(window_test_wall_at(&s,v3(0,DOOR_TEST_GAP,0)));
	ASSERT_TRUE(window_test_wall_at(&s,v3(DOOR_TEST_WIDTH/2,DOOR_TEST_HEIGHT-DOOR_TEST_FRAME,0)));
	scene_free(&s);
	const char *invalid[]={"openAngle='nan'","hinge='top'","leafDepth='100'","clearance='90'","petWidth='150' petHeight='60'","petWidth='40'","preset='missing'","petFrameWidth='nan'"};
	for(int i=0;i<(int)(sizeof(invalid)/sizeof(invalid[0]));i++){
		char xml[DOOR_TEST_MAX_XML];snprintf(xml,sizeof(xml),"<scene><door %s/></scene>",invalid[i]);
		ASSERT_TRUE(window_test_load(&s,xml));ASSERT_EQUAL(s.nobjs,0);ASSERT_EQUAL(s.nnegativeProfiles,0);scene_free(&s);
	}
	ASSERT_TRUE(window_test_load(&s,"<scene up='z'/>"));
	ASSERT_TRUE(scene_create_door(&s,"round-arch",v3(0,0,0)));
	ASSERT_TRUE(!strcmp(scene_node_tag(s.selectedNode),"door"));
	snprintf(s.scenePath,sizeof(s.scenePath),"%s/scener-door-save-%d.blks",window_test_temp_dir(),getpid());
	ASSERT_TRUE(scene_save_all(&s));
	Scene restored={0};ASSERT_TRUE(load_scene(s.scenePath,&restored));ASSERT_EQUAL(restored.nobjs,s.nobjs);ASSERT_EQUAL(restored.nnegativeProfiles,1);
	unlink(s.scenePath);scene_free(&s);scene_free(&restored);
	PASS();
}


static void test_long_camera_names(void){
	TEST("camera names retain distinct long Book asset IDs through selection and reload");
	Scene s={0};
	const char *first="workbench-top-examine-half-finished-toys",*second="workbench-top-examine-half-finished-toys-repaired";
	ASSERT_TRUE(window_test_load(&s,"<scene><camera name='workbench-top-examine-half-finished-toys' pos='0 0 500'/><camera name='workbench-top-examine-half-finished-toys-repaired' pos='0 0 600'/></scene>"));
	ASSERT_TRUE(!strcmp(s.cameras[0].name,first));ASSERT_TRUE(!strcmp(s.cameras[1].name,second));
	scene_select_camera(&s,second);ASSERT_TRUE(!strcmp(s.activeCamera,second));
	scene_select_camera(&s,first);ASSERT_TRUE(!strcmp(s.activeCamera,first));
	snprintf(s.scenePath,sizeof(s.scenePath),"%s/scener-long-camera-%d.blks",window_test_temp_dir(),getpid());
	ASSERT_TRUE(scene_save_all(&s));
	Scene restored={0};ASSERT_TRUE(load_scene(s.scenePath,&restored));
	ASSERT_TRUE(!strcmp(restored.cameras[0].name,first));ASSERT_TRUE(!strcmp(restored.cameras[1].name,second));
	unlink(s.scenePath);scene_free(&s);scene_free(&restored);PASS();
}


#define DOOR_WINDOW_ASSERT(expr) do { int passed=(expr); if(!passed) fprintf(stderr,"door window assertion %d: %s\n",__LINE__,#expr); ASSERT_TRUE(passed); } while(0)
#define DOOR_WINDOW_EQUAL(a,b) DOOR_WINDOW_ASSERT((a)==(b))
#define DOOR_WINDOW_TEST_CENTER 0.54f
#define DOOR_WINDOW_TEST_PANE_DEPTH 0.02f
#define DOOR_WINDOW_TEST_CAMERA_DISTANCE 5

static void test_door_windows(void){
	TEST("door windows: optional matching/circular apertures, exact cuts, glazing, hinge and persistence");
	const char *presets[]={"rectangular","round-arch","gothic"};
	const char *windows[]={"round","matching","rectangular","round-arch","gothic"};
	for(int p=0;p<(int)(sizeof(presets)/sizeof(presets[0]));p++){
		Scene plain={0};char xml[DOOR_TEST_MAX_XML];
		snprintf(xml,sizeof(xml),"<scene><door preset='%s' width='154' height='270' frameWidth='10' depth='20' leafDepth='8' handle='0' petWidth='40' petHeight='48' petFrameWidth='2'/></scene>",presets[p]);
		DOOR_WINDOW_ASSERT(window_test_load(&plain,xml));
		for(int w=0;w<(int)(sizeof(windows)/sizeof(windows[0]));w++){
			Scene closed={0},opened={0},empty={0};
			snprintf(xml,sizeof(xml),"<scene><door preset='%s' width='154' height='270' frameWidth='10' depth='20' leafDepth='8' handle='0' petWidth='40' petHeight='48' petFrameWidth='2' window='%s'/></scene>",presets[p],windows[w]);
			DOOR_WINDOW_ASSERT(window_test_load(&closed,xml));DOOR_WINDOW_EQUAL(closed.nobjs,5);DOOR_WINDOW_EQUAL(closed.nnegativeProfiles,1);
			for(int i=0;i<closed.nobjs;i++) DOOR_WINDOW_ASSERT(closed.objs[i].editNode==closed.objs[0].editNode);
			ASSERT_FALSE(closed.objs[4].castsShadow);
			float removed=mesh_signed_volume(world_mesh(&plain.objs[1]))-mesh_signed_volume(world_mesh(&closed.objs[1]));
			float filled=mesh_signed_volume(world_mesh(&closed.objs[3]))/2+mesh_signed_volume(world_mesh(&closed.objs[4]))*DOOR_TEST_LEAF_DEPTH/DOOR_WINDOW_TEST_PANE_DEPTH;
			DOOR_WINDOW_ASSERT(removed>0&&fabsf(removed-filled)<WINDOW_TEST_EPSILON);
			vec3 ray=v3(0,DOOR_WINDOW_TEST_CENTER,DOOR_WINDOW_TEST_CAMERA_DISTANCE);
			DOOR_WINDOW_EQUAL(scene_pick_object(&closed,ray,v3(0,0,-1),NULL),0);
			snprintf(xml,sizeof(xml),"<scene><door preset='%s' width='154' height='270' frameWidth='10' depth='20' leafDepth='8' handle='0' petWidth='40' petHeight='48' petFrameWidth='2' window='%s' windowPane='0'/></scene>",presets[p],windows[w]);
			DOOR_WINDOW_ASSERT(window_test_load(&empty,xml));DOOR_WINDOW_EQUAL(empty.nobjs,4);
			DOOR_WINDOW_EQUAL(scene_pick_object(&empty,ray,v3(0,0,-1),NULL),-1);
			for(int side=-1;side<=1;side+=2){
				snprintf(xml,sizeof(xml),"<scene><door preset='%s' width='154' height='270' frameWidth='10' depth='20' leafDepth='8' handle='0' petWidth='40' petHeight='48' petFrameWidth='2' window='%s' hinge='%s' openAngle='90'/></scene>",presets[p],windows[w],side<0?"left":"right");
				DOOR_WINDOW_ASSERT(window_test_load(&opened,xml));DOOR_WINDOW_EQUAL(opened.nobjs,closed.nobjs);
				float hingeX=side*(DOOR_TEST_WIDTH/2-DOOR_TEST_FRAME);
				for(int o=1;o<closed.nobjs;o++) for(int i=0;i<world_mesh(&closed.objs[o])->nverts;i++){
					vec3 a=world_mesh(&closed.objs[o])->verts[i].pos,b=world_mesh(&opened.objs[o])->verts[i].pos;
					DOOR_WINDOW_ASSERT(fabsf(b.x-(hingeX+side*(a.z-DOOR_TEST_DEPTH/2)))<WINDOW_TEST_EPSILON);
					DOOR_WINDOW_ASSERT(fabsf(b.y-a.y)<WINDOW_TEST_EPSILON);
					DOOR_WINDOW_ASSERT(fabsf(b.z-(DOOR_TEST_DEPTH/2-side*(a.x-hingeX)))<WINDOW_TEST_EPSILON);
				}
				scene_free(&opened);
			}
			scene_free(&closed);scene_free(&empty);
		}
		scene_free(&plain);
	}
	const char *invalid[]={"window='unknown'","window='round' windowWidth='-1'","window='round' windowHeight='60'","window='matching' windowWidth='500'","window='round' windowFrameWidth='100'","window='round' windowCenter='nan'","window='round' windowPaneDepth='100'","window='round' windowCenter='40' petWidth='40' petHeight='48'","window='gothic' windowHeight='1'"};
	for(int i=0;i<(int)(sizeof(invalid)/sizeof(invalid[0]));i++){
		Scene s={0};char xml[DOOR_TEST_MAX_XML];snprintf(xml,sizeof(xml),"<scene><door %s/></scene>",invalid[i]);
		DOOR_WINDOW_ASSERT(window_test_load(&s,xml));DOOR_WINDOW_EQUAL(s.nobjs,0);DOOR_WINDOW_EQUAL(s.nnegativeProfiles,0);scene_free(&s);
	}
	Scene s={0},restored={0};
	DOOR_WINDOW_ASSERT(window_test_load(&s,"<scene up='z'><door window='round' rot='90 0 0' openAngle='65' windowPane='0'/></scene>"));
	snprintf(s.scenePath,sizeof(s.scenePath),"%s/scener-door-window-%d.blks",window_test_temp_dir(),getpid());
	DOOR_WINDOW_ASSERT(scene_save_all(&s));DOOR_WINDOW_ASSERT(load_scene(s.scenePath,&restored));DOOR_WINDOW_EQUAL(restored.nobjs,s.nobjs);
	for(int o=0;o<s.nobjs;o++) for(int i=0;i<world_mesh(&s.objs[o])->nverts;i++) DOOR_WINDOW_ASSERT(vlen(vsub(world_mesh(&s.objs[o])->verts[i].pos,world_mesh(&restored.objs[o])->verts[i].pos))<WINDOW_TEST_EPSILON);
	unlink(s.scenePath);scene_free(&s);scene_free(&restored);PASS();
}

#define SURFACE_ASSERT(condition) do { int surface_ok=(condition); if(!surface_ok) fprintf(stderr,"surface assertion at line %d: %s\n",__LINE__,#condition); ASSERT_TRUE(surface_ok); } while(0)
#define SURFACE_TEST_EPSILON 0.0001f
#define SURFACE_TEST_CAPACITY 2048
#define SURFACE_TEST_WALL_XML "<wall length='400' height='300' thickness='20' lowerHeight='100' lowerColor='0.2 0.3 0.4' upperColor='0.8 0.7 0.6' bottomTrimHeight='10' middleTrimHeight='10' topTrimHeight='10' trimDepth='4' trimColor='0.1 0.1 0.1' trimSide='both'/>"

static int surface_test_closed(Scene *s){
	for(int o=0;o<s->nobjs;o++){
		Mesh *m=world_mesh(&s->objs[o]);
		if(!m->ntris||mesh_signed_volume(m)<=0){ fprintf(stderr,"surface mesh %d: volume %g\n",o,mesh_signed_volume(m)); return 0; }
		for(int e=0;e<m->nedges;e++) if(m->edges[e].t1<0){ fprintf(stderr,"surface mesh %d (%s): open edge %d\n",o,scene_node_tag(s->objs[o].editNode),e); return 0; }
	}
	return 1;
}

static void surface_test_bounds(Mesh *m,vec3 *lo,vec3 *hi){
	*lo=v3(INFINITY,INFINITY,INFINITY); *hi=v3(-INFINITY,-INFINITY,-INFINITY);
	for(int i=0;i<m->nverts;i++){
		vec3 p=m->verts[i].pos;
		lo->x=fminf(lo->x,p.x); lo->y=fminf(lo->y,p.y); lo->z=fminf(lo->z,p.z);
		hi->x=fmaxf(hi->x,p.x); hi->y=fmaxf(hi->y,p.y); hi->z=fmaxf(hi->z,p.z);
	}
}

static void test_wall_sections_and_trims(void){
	TEST("wall sections and trims share exact cuts, materials and closed geometry");
	Scene s={0};
	SURFACE_ASSERT(window_test_load(&s,"<scene>" SURFACE_TEST_WALL_XML "</scene>"));
	ASSERT_EQUAL(s.nobjs,8);
	SURFACE_ASSERT(surface_test_closed(&s));
	vec3 lo,hi; surface_test_bounds(world_mesh(&s.objs[0]),&lo,&hi);
	SURFACE_ASSERT(fabsf(lo.y)<SURFACE_TEST_EPSILON&&fabsf(hi.y-1)<SURFACE_TEST_EPSILON);
	SURFACE_ASSERT(fabsf(s.objs[0].color.x-0.2f)<SURFACE_TEST_EPSILON);
	SURFACE_ASSERT(fabsf(s.objs[1].color.x-0.8f)<SURFACE_TEST_EPSILON);
	float volume=0; for(int i=0;i<s.nobjs;i++) volume+=mesh_signed_volume(world_mesh(&s.objs[i]));
	SURFACE_ASSERT(fabsf(volume-(4*3*0.2f+2*3*4*0.1f*0.04f))<SURFACE_TEST_EPSILON);
	scene_free(&s);
	SURFACE_ASSERT(window_test_load(&s,"<scene>" SURFACE_TEST_WALL_XML
		"<door preset='round-arch' width='100' height='280' depth='2' leafDepth='1' handle='0' frameWidth='4' pos='0 140 0'/>"
		"<window preset='gothic' width='80' height='180' pos='130 190 0' depth='2' frameWidth='4' pane='0'/>"
		"</scene>"));
	ASSERT_FALSE(window_test_wall_at(&s,v3(0,0.05f,0)));
	ASSERT_FALSE(window_test_wall_at(&s,v3(0,1,0)));
	ASSERT_FALSE(window_test_wall_at(&s,v3(1.3f,1.05f,0)));
	SURFACE_ASSERT(window_test_wall_at(&s,v3(-1,1,0)));
	SURFACE_ASSERT(window_test_wall_at(&s,v3(0,2.95f,0)));
	SURFACE_ASSERT(surface_test_closed(&s));
	scene_free(&s);
	PASS();
}

static void test_wall_surface_transforms_and_invalid(void){
	TEST("wall surfaces preserve grouped transforms, flags, bounds and reject invalid parameters");
	Scene a={0},b={0};
	SURFACE_ASSERT(window_test_load(&a,"<scene>" SURFACE_TEST_WALL_XML "<bool-negative-box pos='0 100 0' size='100 200 30'/></scene>"));
	ASSERT_FALSE(window_test_wall_at(&a,v3(0,0.05f,0)));
	ASSERT_FALSE(window_test_wall_at(&a,v3(0,1,0)));
	SURFACE_ASSERT(window_test_load(&b,"<scene up='z'><group pos='100 200 300' rot='90 0 30' scale='2 2 2'>"
		SURFACE_TEST_WALL_XML "<bool-negative-box pos='0 100 0' size='100 200 30'/></group></scene>"));
	ASSERT_EQUAL(a.nobjs,b.nobjs);
	mat4 transform=mat4_mul(mat4_translate(v3(1,2,3)),mat4_mul(mat4_rot_xyz(v3(90,0,30)),mat4_scale(v3(2,2,2))));
	for(int o=0;o<a.nobjs;o++){
		ASSERT_EQUAL(world_mesh(&a.objs[o])->nverts,world_mesh(&b.objs[o])->nverts);
		for(int v=0;v<world_mesh(&a.objs[o])->nverts;v++)
			SURFACE_ASSERT(vlen(vsub(mat4_xform_point(transform,world_mesh(&a.objs[o])->verts[v].pos),world_mesh(&b.objs[o])->verts[v].pos))<SURFACE_TEST_EPSILON);
	}
	scene_free(&a); scene_free(&b);
	const char *invalid[]={"length='0'","height='nan'","thickness='-1'","lowerHeight='400'","trimSide='left'",
		"middleTrimHeight='20'","bottomTrimHeight='200' topTrimHeight='100'","lowerHeight='100' middleTrimHeight='20' bottomTrimHeight='100'"};
	for(int i=0;i<(int)(sizeof(invalid)/sizeof(invalid[0]));i++){
		char xml[SURFACE_TEST_CAPACITY]; snprintf(xml,sizeof(xml),"<scene><wall %s/></scene>",invalid[i]);
		SURFACE_ASSERT(window_test_load(&a,xml)); ASSERT_EQUAL(a.nobjs,0); scene_free(&a);
	}
	SURFACE_ASSERT(window_test_load(&a,"<scene><wall lowerHeight='270' renderable='0' castShadow='0' unlit='1' bottomTrimHeight='10'/></scene>"));
	ASSERT_EQUAL(a.nobjs,2);
	for(int o=0;o<a.nobjs;o++){ ASSERT_FALSE(a.objs[o].renderable); ASSERT_FALSE(a.objs[o].castsShadow); SURFACE_ASSERT(a.objs[o].unlit); }
	scene_free(&a); PASS();
}

static void test_procedural_floors(void){
	TEST("floor styles stay within footprint, close every mesh and vary colors deterministically");
	const char *styles[]={"boards","squares","hexes","stones"};
	for(int style=0;style<(int)(sizeof(styles)/sizeof(styles[0]));style++){
		Scene a={0},b={0},c={0}; char xml[SURFACE_TEST_CAPACITY];
		snprintf(xml,sizeof(xml),"<scene><floor style='%s' width='137' depth='113' tileWidth='30' gap='1' color='0.5 0.4 0.3' colorVariation='0.25' seed='42'/></scene>",styles[style]);
		SURFACE_ASSERT(window_test_load(&a,xml)); SURFACE_ASSERT(window_test_load(&b,xml));
		SURFACE_ASSERT(a.nobjs>2); ASSERT_EQUAL(a.nobjs,b.nobjs); SURFACE_ASSERT(surface_test_closed(&a));
		int varied=0; void *node=a.objs[0].editNode;
		for(int o=0;o<a.nobjs;o++){
			vec3 lo,hi; surface_test_bounds(world_mesh(&a.objs[o]),&lo,&hi);
			SURFACE_ASSERT(lo.x>=-0.685f-SURFACE_TEST_EPSILON&&hi.x<=0.685f+SURFACE_TEST_EPSILON);
			SURFACE_ASSERT(lo.z>=-0.565f-SURFACE_TEST_EPSILON&&hi.z<=0.565f+SURFACE_TEST_EPSILON);
			SURFACE_ASSERT(lo.y>=-0.18f-SURFACE_TEST_EPSILON&&hi.y<=SURFACE_TEST_EPSILON);
			SURFACE_ASSERT(a.objs[o].editNode==node);
			SURFACE_ASSERT(vlen(vsub(a.objs[o].color,b.objs[o].color))==0);
			ASSERT_EQUAL(world_mesh(&a.objs[o])->nverts,world_mesh(&b.objs[o])->nverts);
			for(int v=0;v<world_mesh(&a.objs[o])->nverts;v++) SURFACE_ASSERT(vlen(vsub(world_mesh(&a.objs[o])->verts[v].pos,world_mesh(&b.objs[o])->verts[v].pos))==0);
			if(o){
				SURFACE_ASSERT(fabsf(hi.y)<SURFACE_TEST_EPSILON);
				SURFACE_ASSERT(a.objs[o].color.x>=0.375f&&a.objs[o].color.x<=0.625f);
				varied|=fabsf(a.objs[o].color.x-a.objs[1].color.x)>SURFACE_TEST_EPSILON;
			}
		}
		SURFACE_ASSERT(varied);
		snprintf(xml,sizeof(xml),"<scene><floor style='%s' width='137' depth='113' tileWidth='30' gap='1' color='0.5 0.4 0.3' colorVariation='0' seed='42'/></scene>",styles[style]);
		SURFACE_ASSERT(window_test_load(&c,xml)); ASSERT_EQUAL(a.nobjs,c.nobjs);
		for(int o=1;o<c.nobjs;o++){
			SURFACE_ASSERT(c.objs[o].color.x==0.5f);
			ASSERT_EQUAL(world_mesh(&a.objs[o])->nverts,world_mesh(&c.objs[o])->nverts);
			for(int v=0;v<world_mesh(&a.objs[o])->nverts;v++) SURFACE_ASSERT(vlen(vsub(world_mesh(&a.objs[o])->verts[v].pos,world_mesh(&c.objs[o])->verts[v].pos))==0);
		}
		scene_free(&a); scene_free(&b); scene_free(&c);
	}
	PASS();
}

static void test_floor_coverage_and_limits(void){
	TEST("floors fill zero-gap bounds, transform as one object, and bound invalid or excessive generation");
	const char *styles[]={"boards","squares","hexes"}; Scene s={0};
	for(int i=0;i<(int)(sizeof(styles)/sizeof(styles[0]));i++){
		char xml[SURFACE_TEST_CAPACITY]; snprintf(xml,sizeof(xml),"<scene up='z'><floor style='%s' width='137' depth='113' tileWidth='30' gap='0' pos='100 200 300' rot='90 0 0'/></scene>",styles[i]);
		SURFACE_ASSERT(window_test_load(&s,xml)); float volume=0;
		for(int o=0;o<s.nobjs;o++) volume+=mesh_signed_volume(world_mesh(&s.objs[o]));
		SURFACE_ASSERT(fabsf(volume-1.37f*1.13f*0.18f)<SURFACE_TEST_EPSILON);
		vec3 lo,hi; scene_get_bounds(&s,&lo,&hi);
		SURFACE_ASSERT(fabsf(hi.z-3)<SURFACE_TEST_EPSILON&&fabsf(lo.z-2.82f)<SURFACE_TEST_EPSILON);
		scene_free(&s);
	}
	const char *invalid[]={"style='unknown'","width='0'","depth='nan'","tileWidth='0.00001'","gap='-1'",
		"tileDepth='18'","colorVariation='1.1'","colorVariation='nan'","style='squares' tileLength='40'","gap='11'"};
	for(int i=0;i<(int)(sizeof(invalid)/sizeof(invalid[0]));i++){
		char xml[SURFACE_TEST_CAPACITY]; snprintf(xml,sizeof(xml),"<scene><floor %s/></scene>",invalid[i]);
		SURFACE_ASSERT(window_test_load(&s,xml)); ASSERT_EQUAL(s.nobjs,0); scene_free(&s);
	}
	SURFACE_ASSERT(window_test_load(&s,"<scene><floor width='1' depth='1' colorVariation='0' castShadow='0' renderable='0' unlit='1'/></scene>"));
	SURFACE_ASSERT(s.nobjs>1);
	for(int o=0;o<s.nobjs;o++){ ASSERT_FALSE(s.objs[o].castsShadow); ASSERT_FALSE(s.objs[o].renderable); SURFACE_ASSERT(s.objs[o].unlit); }
	scene_free(&s); PASS();
}

static void test_floor_missing_and_heights(void){
	TEST("floors leave out a seeded share of elements and lift or sink each one within heightVariation");
	Scene full={0},gappy={0},warped={0};
	SURFACE_ASSERT(window_test_load(&full,"<scene><floor width='300' depth='300' tileWidth='20' tileLength='100' seed='3'/></scene>"));
	SURFACE_ASSERT(window_test_load(&gappy,"<scene><floor width='300' depth='300' tileWidth='20' tileLength='100' seed='3' missing='0.25'/></scene>"));
	int left=full.nobjs-gappy.nobjs;
	SURFACE_ASSERT(left>(full.nobjs-1)/8 && left<(full.nobjs-1)*3/8);
	/* The colours of the boards that stay are the same boards' colours as without gaps. */
	SURFACE_ASSERT(vlen(vsub(full.objs[0].color,gappy.objs[0].color))==0);
	SURFACE_ASSERT(window_test_load(&warped,"<scene><floor width='300' depth='300' tileWidth='20' tileLength='100' seed='3' heightVariation='1.5'/></scene>"));
	ASSERT_EQUAL(warped.nobjs,full.nobjs);
	int raised=0,sunk=0;
	for(int o=1;o<warped.nobjs;o++){
		vec3 lo,hi,flo,fhi; lo=warped.objs[o].bmin; hi=warped.objs[o].bmax; flo=full.objs[o].bmin; fhi=full.objs[o].bmax;
		float dy=hi.y-fhi.y;
		SURFACE_ASSERT(fabsf(dy)<=0.015f+SURFACE_TEST_EPSILON && fabsf((lo.y-flo.y)-dy)<SURFACE_TEST_EPSILON);
		if(dy>0.001f) raised++; if(dy<-0.001f) sunk++;
	}
	SURFACE_ASSERT(raised>0 && sunk>0);
	const char *invalid[]={"missing='-0.1'","missing='1.5'","heightVariation='-1'","heightVariation='20'"};
	for(int i=0;i<(int)(sizeof(invalid)/sizeof(invalid[0]));i++){
		char xml[SURFACE_TEST_CAPACITY]; snprintf(xml,sizeof(xml),"<scene><floor %s/></scene>",invalid[i]);
		Scene bad={0}; SURFACE_ASSERT(window_test_load(&bad,xml)); ASSERT_EQUAL(bad.nobjs,0); scene_free(&bad);
	}
	scene_free(&full); scene_free(&gappy); scene_free(&warped); PASS();
}

static void test_decals(void){
	TEST("decals load their image, lie flat with UVs, cast nothing, skip checks and validate their attributes");
	Scene s={0};
	SURFACE_ASSERT(load_scene("apps/scener/tests/data/decal.blks",&s));
	ASSERT_EQUAL(s.nobjs,2);
	SceneObj *stain=&s.objs[0],*dust=&s.objs[1];
	SURFACE_ASSERT(stain->decal>0 && stain->decalMode==DECAL_MULTIPLY && stain->decalOpacity==1);
	SURFACE_ASSERT(dust->decal==stain->decal && dust->decalMode==DECAL_OVER && fabsf(dust->decalOpacity-0.5f)<1e-6f);
	ASSERT_EQUAL(s.nscreenTextures,1);
	SURFACE_ASSERT(!stain->castsShadow && stain->sanityIgnore && stain->mesh->ntris==2);
	SURFACE_ASSERT(fabsf(stain->bmax.x-stain->bmin.x-0.8f)<SURFACE_TEST_EPSILON && fabsf(stain->bmax.y-stain->bmin.y-0.4f)<SURFACE_TEST_EPSILON);
	SURFACE_ASSERT(stain->mesh->verts[0].u==0 && stain->mesh->verts[2].u==1 && stain->mesh->verts[2].v==0);
	scene_free(&s);
	const char *invalid[]={"size='0 10' image='x.png'","size='10 10'","size='10 10' image='decal.png' mode='paint'"};
	for(int i=0;i<(int)(sizeof(invalid)/sizeof(invalid[0]));i++){
		char xml[SURFACE_TEST_CAPACITY]; snprintf(xml,sizeof(xml),"<scene><decal %s/></scene>",invalid[i]);
		Scene bad={0}; window_test_load(&bad,xml); ASSERT_EQUAL(bad.nobjs,0); scene_free(&bad);
	}
	PASS();
}

static void test_surface_materials_and_roundtrip(void){
	TEST("surface material precedence and save/reload retain all generated parts");
	Scene s={0},restored={0};
	SURFACE_ASSERT(window_test_load(&s,"<scene><material id='paint' color='0.2 0.3 0.4' shininess='23'/>"
		"<wall lowerHeight='100' lowerMaterial='paint' lowerColor='0.1 0.2 0.3' upperMaterial='paint' trimMaterial='paint' bottomTrimHeight='10' bottomTrimColor='0.6 0.5 0.4'/>"
		"<floor style='squares' width='40' depth='40' material='paint' colorVariation='0' groutMaterial='paint' groutColor='0.7 0.6 0.5'/></scene>"));
	SURFACE_ASSERT(s.objs[0].shininess==23&&s.objs[0].color.x==0.1f);
	SURFACE_ASSERT(s.objs[1].shininess==23&&s.objs[1].color.x==0.2f);
	SURFACE_ASSERT(s.objs[2].shininess==23&&s.objs[2].color.x==0.6f);
	SURFACE_ASSERT(s.objs[3].shininess==23&&s.objs[3].color.x==0.7f);
	SURFACE_ASSERT(s.objs[4].shininess==23&&s.objs[4].color.x==0.2f);
	SURFACE_ASSERT(scene_save_all(&s)); SURFACE_ASSERT(load_scene(s.scenePath,&restored));
	ASSERT_EQUAL(s.nobjs,restored.nobjs);
	for(int o=0;o<s.nobjs;o++){
		SURFACE_ASSERT(vlen(vsub(s.objs[o].color,restored.objs[o].color))==0);
		ASSERT_EQUAL(world_mesh(&s.objs[o])->nverts,world_mesh(&restored.objs[o])->nverts);
		for(int v=0;v<world_mesh(&s.objs[o])->nverts;v++) SURFACE_ASSERT(vlen(vsub(world_mesh(&s.objs[o])->verts[v].pos,world_mesh(&restored.objs[o])->verts[v].pos))==0);
	}
	unlink(s.scenePath); scene_free(&s); scene_free(&restored); PASS();
}

static vec3 cat_test_joint(Scene *s,const char *name){
	for(int i=0;i<s->nrigJointWorlds;i++) if(!strcmp(scene_node_attr(s->rigJointWorlds[i].joint,"name"),name))
		return vscale(mat4_xform_point(s->rigJointWorlds[i].matrix,v3(0,0,0)),100);
	return v3(NAN,NAN,NAN);
}

static vec3 cat_test_up(Scene *s,const char *name){
	for(int i=0;i<s->nrigJointWorlds;i++) if(!strcmp(scene_node_attr(s->rigJointWorlds[i].joint,"name"),name))
		return vnorm(mat4_xform_dir(s->rigJointWorlds[i].matrix,v3(0,0,1)));
	return v3(NAN,NAN,NAN);
}

static void test_cat_rig_preset(void){
	TEST("CAT rig: hubs, limbs, links, preset materials, limb IK offsets and mirrored library poses");
	Scene s={0};
	ASSERT_TRUE(load_scene("apps/scener/tests/data/cat-fixture/scenes/biped_study.blks",&s));
	ASSERT_EQUAL(s.ignoredAttributes,0);
	int shirt=0;
	for(int i=0;i<s.nmats;i++) shirt|=!strcmp(s.mats[i].id,"shirt");
	ASSERT_TRUE(shirt);
	ASSERT_TRUE(!isnan(cat_test_joint(&s,"spine_3").x) && isnan(cat_test_joint(&s,"spine_4").x));
	ASSERT_TRUE(!isnan(cat_test_joint(&s,"right_leg").x) && !isnan(cat_test_joint(&s,"right_thumb_2").x));
	vec3 left=cat_test_joint(&s,"left_foot"),right=cat_test_joint(&s,"right_foot");
	ASSERT_TRUE(left.x>5 && fabsf(left.x+right.x)<0.01f && fabsf(left.z-right.z)<0.01f);
	vec3 restLeft=cat_test_joint(&s,"left_palm"),restRight=cat_test_joint(&s,"right_palm");
	scene_select_camera(&s,"Point");
	ASSERT_EQUAL(s.nrigTargets,1);
	ASSERT_TRUE(s.rigTargets[0].reachable);
	ASSERT_TRUE(vlen(vsub(cat_test_joint(&s,"left_palm"),vadd(restLeft,v3(22,-43,54))))<0.5f);
	scene_select_camera(&s,"Wave");
	vec3 waving=cat_test_joint(&s,"right_palm");
	ASSERT_TRUE(fabsf(waving.x-(restRight.x-4))<0.5f && waving.z>150);
	ASSERT_TRUE(vlen(vsub(cat_test_joint(&s,"left_palm"),restLeft))<0.01f);
	scene_free(&s);
	PASS();
}

static void test_group_scale_layers(void){
	TEST("group scale: blend through identity, multiply additive scale, isolate instances");
	Scene s={0};
	ASSERT_TRUE(load_scene("apps/scener/scenes/test_rig_scale.blks",&s));
	ASSERT_EQUAL(s.ignoredAttributes,0);
	const float tip_z[]={0,0.6f,1.2f,0.6f,0};
	for(int i=0;i<5;i++){
		scene_set_time(&s,i*0.5f);
		ASSERT_TRUE(fabsf(rig_test_center(&s,2).z-tip_z[i])<0.002f);
		ASSERT_TRUE(fabsf(rig_test_center(&s,5).z)<0.002f);
	}
	scene_free(&s);
	PASS();
}

#define GAIT_ASSERT(c) do { if(!(c)) fprintf(stderr,"gait assertion line %d: %s\n",__LINE__,#c); ASSERT_TRUE(c); } while(0)
static void test_timeline_gait_and_layers(void){
	TEST("timeline: gait plants feet without sliding, travels its distance, layers fade and clips add");
	Scene s={0};
	GAIT_ASSERT(load_scene("apps/scener/tests/data/cat-fixture/scenes/biped_walk.blks",&s));
	ASSERT_EQUAL(s.ignoredAttributes,0);
	GAIT_ASSERT(fabsf(s.duration-7.5f)<0.001f);
	vec3 start=cat_test_joint(&s,"left_foot");
	const char *feet[2]={"left_foot","right_foot"};
	float plantedY[2]={NAN,NAN}; int lifted[2]={0,0},steps[2]={0,0};
	vec3 hip=cat_test_joint(&s,"pelvis"),knee=cat_test_joint(&s,"left_calf");
	int walking=0,transitions=0;
	for(float t=0.5f;t<5.0f;t+=0.04f){
		scene_set_time(&s,t);
		for(int i=0;i<s.nrigTargets;i++) GAIT_ASSERT(s.rigTargets[i].reachable);
		vec3 nextHip=cat_test_joint(&s,"pelvis"),nextKnee=cat_test_joint(&s,"left_calf");
		if(walking!=(s.nrigTargets>0)){
			GAIT_ASSERT(fabsf(nextHip.z-hip.z)<0.2f);
			GAIT_ASSERT(vlen(vsub(nextKnee,knee))<1.5f);
			transitions++;
		}
		walking=s.nrigTargets>0; hip=nextHip; knee=nextKnee;
		for(int f=0;f<2;f++){
			vec3 p=cat_test_joint(&s,feet[f]);
			for(int j=0;j<s.nrigJointWorlds;j++) if(!strcmp(scene_node_attr(s.rigJointWorlds[j].joint,"name"),feet[f])){
				mat4 foot=s.rigJointWorlds[j].matrix;
				vec3 pivot=v3(0,foot.m[6]>0?-22*cosf(12*M_PIf/180):0,-start.z);
				p=vadd(p,vsub(mat4_xform_dir(foot,pivot),pivot));
			}
			if(p.z>start.z+0.3f){ lifted[f]=1; continue; }
			if(!lifted[f] && !isnan(plantedY[f])) GAIT_ASSERT(fabsf(p.y-plantedY[f])<0.05f);
			if(lifted[f]) steps[f]++;
			plantedY[f]=p.y; lifted[f]=0;
		}
	}
	GAIT_ASSERT(transitions==2);
	GAIT_ASSERT(steps[0]>=2 && steps[1]>=2);
	scene_set_time(&s,5.1f);
	GAIT_ASSERT(fabsf(cat_test_joint(&s,"pelvis").y+300)<0.01f);
	vec3 nodStart=cat_test_up(&s,"head");
	vec3 elbow=cat_test_joint(&s,"right_forearm");
	GAIT_ASSERT(cat_test_joint(&s,"right_palm").z<100);
	scene_set_time(&s,5.201f);
	GAIT_ASSERT(vlen(vsub(cat_test_joint(&s,"right_forearm"),elbow))<0.1f);
	scene_set_time(&s,6.0f);
	GAIT_ASSERT(cat_test_joint(&s,"right_palm").z>150);
	GAIT_ASSERT(fabsf(cat_test_joint(&s,"left_foot").y+300)<0.01f && fabsf(cat_test_joint(&s,"right_foot").y+300)<0.01f);
	scene_set_time(&s,5.8f);
	GAIT_ASSERT(vdot(cat_test_up(&s,"head"),nodStart)<cosf(8*M_PIf/180));
	scene_set_time(&s,7.4f);
	GAIT_ASSERT(cat_test_joint(&s,"right_palm").z<100);
	GAIT_ASSERT(vdot(cat_test_up(&s,"head"),nodStart)>cosf(1*M_PIf/180));
	scene_free(&s);
	PASS();
}

/* CMU 02_01's floor rises about 5 cm over its three metres of walking. */
#define MOCAP_TEST_FLOOR_DRIFT 6

static void test_mocap_retarget(void){
	TEST("mocap: BVH loads, retargets onto the CAT biped, walks forward on the ground, camera follows");
	Scene s={0};
	ASSERT_TRUE(load_scene("apps/scener/tests/data/cat-fixture/scenes/mocap_study.blks",&s));
	ASSERT_EQUAL(s.ignoredAttributes,0);
	ASSERT_EQUAL(s.nmocap,1);
	bvh_clip_t *clip=s.mocap[0].clip;
	ASSERT_TRUE(clip!=NULL);
	ASSERT_EQUAL(clip->njoints,38);
	ASSERT_EQUAL(clip->nframes,344);
	ASSERT_TRUE(bvh_find(clip,"LeftUpLeg")>=0 && bvh_find(clip,"Head_End")>=0);
	scene_select_camera(&s,"Front");
	vec3 rest=cat_test_joint(&s,"left_foot");
	float lastY=INFINITY;
	for(float t=0.2f;t<2.8f;t+=0.2f){
		scene_set_time(&s,t);
		for(int i=0;i<s.nrigTargets;i++) ASSERT_TRUE(s.rigTargets[i].reachable);
		vec3 pelvis=cat_test_joint(&s,"pelvis"),head=cat_test_joint(&s,"head");
		vec3 left=cat_test_joint(&s,"left_foot"),right=cat_test_joint(&s,"right_foot");
		ASSERT_TRUE(pelvis.y<lastY);
		ASSERT_TRUE(head.z-pelvis.z>50);
		ASSERT_TRUE(fminf(left.z,right.z)<rest.z+MOCAP_TEST_FLOOR_DRIFT && fminf(left.z,right.z)>rest.z-1);
		ASSERT_TRUE(fabsf((s.camPos.y*100-pelvis.y)-(-420))<0.5f);
		lastY=pelvis.y;
	}
	ASSERT_TRUE(lastY<-200);
	scene_free(&s);
	PASS();
}

#include "capture_tests.h"

int main(void) {
  TEST_START("scener input and command state");
  setenv("SCENER_PLUGIN_PATH", "build/scener-plugins", 1);
  test_tool_commands_share_document_state();
  test_viewport_navigation();
  test_command_panel_properties_follow_editor_state();
  test_plugin_page_edits_models();
  test_character_preview_uses_temporary_spec();
  test_parameters_page_follows_the_schema();
  test_prefab_files_open_as_documents();
  test_device_screen_geometry_and_assets();
  test_cone_normals_follow_slope();
  test_mesh_faces_and_sheets();
  test_surface_gradient_taper();
  test_max_style_modifiers();
  test_profile_extrude_and_bevel();
  test_shape_modifier_stack();
  test_shell_amount_is_centimetres();
  test_created_screen_persists();
  test_asset_browser_catalog();
  if (getenv("SCENER_TEST_HARBOR")) test_character_pack_insertion_selects_unique_instance();
  test_instance_rig_ik();
  test_rig_mirror_and_pose_reuse();
  test_bone_skeleton();
  test_cat_rig_preset();
  test_group_scale_layers();
  test_timeline_gait_and_layers();
  test_mocap_retarget();
  test_capture_mixamo_profile();
  test_capture_mixamo_fbx();
  test_capture_hand_geometry();
  test_capture_wrist_and_fingers();
  test_capture_knee_poles();
  test_capture_contacts_and_scrubbing();
  test_capture_loop_and_profiles();
  test_capture_axis_and_bent_reference();
  test_capture_hand_support();
  test_capture_auto_contacts();
  test_capture_optional_fingers();
  test_prefab_finger_defaults();
  test_character_cosmetic_options();
  test_preserved_cat_geometry();
  test_volume_character_cast();
  test_segmented_joint_only_volumes();
  test_maps_parse_and_inherit();
  test_ignored_attributes_reported();
  test_enclosed_light_reported();
  test_material_ramps();
  test_scene_expressions();
  test_scene_check_geometry();
  test_scene_query_records();
  test_lathe_profiles_in_centimetres();
  test_query_records_follow_gait_travel();
  test_far_meshes_keep_their_winding();
  test_noise_in_centimetres_keeps_corners_joined();
  test_lofts_share_a_cross_shape();
  test_prefab_shapes_survive_camera_changes();
  test_camera_transforms_use_the_parent_frame();
  test_camera_keys();
  test_check_reports_each_camera_view();
  test_nested_arch_emits_wall_parts_once();
  test_explicit_scene_up_axis();
  test_scene_coordinate_conventions();
  test_window_profiles();
  test_wall_sections_and_trims();
  test_wall_surface_transforms_and_invalid();
  test_procedural_floors();
  test_floor_coverage_and_limits();
  test_floor_missing_and_heights();
  test_decals();
  test_surface_materials_and_roundtrip();
  test_long_camera_names();
  test_door_fit_swing_and_pet_opening();
  test_door_windows();
  test_window_wall_cutting();
  test_window_cut_transforms_and_union();
  test_window_invalid_and_opt_out();
  test_window_glazing_bars();
  test_group_wrap();
  test_scene_occlusion_attributes();
  test_window_creation_persists();
  test_window_drag_recuts_wall();
  test_window_picking_through_wall();
  TEST_END();
}
