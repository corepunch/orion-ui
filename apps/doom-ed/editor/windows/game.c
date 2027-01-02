#include <editor/resident.h>
#include <mapview/game_script.h>
#include <math.h>

#include <mapview/gl_compat.h>
#include <mapview/map.h>
#include <mapview/sprites.h>
#include <mapview/console.h>
#include <editor/editor.h>
#include <editor/items.h>
#include <editor/workspace.h>
#include <orion/user/user.h>
#include <orion/user/draw.h>
#include <orion/user/dock.h>

game_t *g_game = NULL;

bool init_sky(map_data_t const*);

extern GLuint world_prog, ui_prog;
extern bool mode;
extern unsigned frame;

// Initialize player position based on map data
void init_player(map_data_t const *map, player_t *player) {
  memset(player, 0, sizeof(player_t));
  player->height = 41.0;  // Default DOOM player eye height
  
  // Find player start position (thing type 1)
  for (int i = 0; i < map->num_things; i++) {
    if (map->things[i].type == 1) {
      player->x = map->things[i].x;
      player->y = map->things[i].y;
      // WAD angles start at east, while the camera measures clockwise from west.
      player->angle = (540 - map->things[i].angle) % 360;
      break;
    }
  }
}

// A WAD map, a blank document and a reopened world use the same scene setup.
bool show_world(game_t *game, const char *title) {
  game->last_time = (uint32_t)axGetMilliseconds();
  game->player.height = 41;
  game->player.sector = -1;
  init_sky(&game->map);
  if (game->map.num_vertices) {
    build_wall_vertex_buffer(&game->map);
    build_floor_vertex_buffer(&game->map);
  }
#ifdef DOOM_ED_LUA
  if (game->world_path && !install_harvest(game, 0)) {
    destroy_world(game);
    return false;
  }
#endif
  init_editor(&game->state);
  set_editor_camera(&game->state, game->player.x, game->player.y);
  // A new world fills the workspace unless the current one shares it with others.
  bool maximized = !g_game || window_is_maximized(g_game->state.window);
  irect16_t area = dock_content_rect(workspace_frame());
  static int step;
  int shift = step++ % 6 * 24;   // Restored worlds open one below the other.
  area = R(area.x + shift, area.y + shift, area.w * 3 / 4, area.h * 3 / 4);
  window_t *win = create_window(title, WINDOW_NOTRAYBUTTON | WINDOW_MAXIMIZEBOX, &area, NULL, win_editor, 0, game);
  if (!win) {
    destroy_world(game);
    return false;
  }
  window_set_owner(win, workspace_frame());
  create_overview(win);
  if (maximized) maximize_window(win);
  show_map(game);
  if (find_player_sector(&game->map, game->player.x, game->player.y)) show_build(game);
  else if (!game->map.num_sectors) hold_slot(game, 0);
  return true;
}

// Bring an open world to the front.
void show_map(game_t *game) {
  window_t *win = game->state.window;
  show_window(win, true);
  move_to_top(win);
  activate_map(game);
  apply_item(game);
  set_focus(win);
}

void new_map(void) {
  game_t *game = calloc(1, sizeof(*game));
  if (!game) return;
  game->map.format = !strcmp(thing_catalog_name(), "Hexen") ? MAP_FORMAT_HEXEN : MAP_FORMAT_DOOM;
  game->player.angle = 180; // Face east towards positive map X.
  show_world(game, "New world");
}

void open_map(const char *mapname) {
  game_t *game = calloc(1, sizeof(*game));
  if (!game) return;
  game->map = load_map(mapname);
  if (!game->map.num_vertices) {
    conprintf("Failed to load map %s", mapname);
    destroy_world(game);
    return;
  }
  init_player(&game->map, &game->player);
  if (show_world(game, mapname)) conprintf("Successfully loaded map %s", mapname);
}

// Dialogs need the mouse, so every one of them opens between these two.
bool free_mouse(game_t *game) {
  player_t *p = &game->player;
  bool captured = g_ui_runtime.captured == game->state.window;
  if (captured) set_capture(NULL);
  p->forward_move = p->strafe_move = p->vel_x = p->vel_y = 0;
  p->mouse_x_rel = p->mouse_y_rel = 0;
  return captured;
}

void grab_mouse(game_t *game, bool captured) {
  window_t *win = game->state.window;
  game->last_time = (uint32_t)axGetMilliseconds();
  set_focus(win);
  if (captured && win->proc == win_game) set_capture(win);
  invalidate_window(win);
}

void show_build(game_t *game) {
  window_t *win = game->state.window;
  if (!find_player_sector(&game->map, game->player.x, game->player.y)) {
    message_box(win, ui_tr("Put the player inside a room first. Point at the room and press Space."), ui_tr("Build"), MB_OK);
    return;
  }
#ifdef DOOM_ED_LUA
  game->target_valid = false;
  game->using_item = false;
#endif
  win->proc = win_game;
  free_mouse(game);
  grab_mouse(game, false);
  sync_workspace();
}

void show_plan(game_t *game) {
  window_t *win = game->state.window;
  if (win->proc == win_editor) return;
  free_mouse(game);
  R_DestroySceneDepth(&game->depth);
  win->proc = win_editor;
  set_editor_camera(&game->state, game->player.x, game->player.y);
  grab_mouse(game, false);
  sync_workspace();
}

void start_play(game_t *game) {
  window_t *win = game->state.window;
  bool from_3d = win->proc == win_game;
  if (!from_3d) show_build(game);
  if (win->proc != win_game || !begin_play(game)) return;
  game->play_from_3d = from_3d;
#ifdef DOOM_ED_LUA
  prepare_inventory(game);
  refresh_growth(game);
#endif
  grab_mouse(game, true);
  sync_workspace();
}

void stop_play(game_t *game) {
  bool captured = free_mouse(game);
  bool keep = play_gathered(game) &&
    message_box(game->state.window, ui_tr("Keep what you gathered and planted while playing?"), ui_tr("Play"), MB_YESNO) == IDYES;
  end_play(game, keep);
  if (!game->play_from_3d) show_plan(game);
  else grab_mouse(game, captured);
  sync_workspace();
}

//#define ISOMETRIC

static mat4 get_view_matrix(player_t const *player, float aspect) {
  // Convert angle to radians for direction calculation
#ifdef ISOMETRIC
  float angle_rad = radians_from_degrees(player->angle + 135) + 0.001f;
  float pitch_rad = radians_from_degrees(60);
#else
  float angle_rad = radians_from_degrees(player->angle) + 0.001f;
  float pitch_rad = radians_from_degrees(player->pitch);
#endif
  
  // Calculate looking direction vector
  float look_dir_x = -cos(angle_rad);
  float look_dir_y = sin(angle_rad);
  float look_dir_z = sin(pitch_rad);
  
  float camera_dist = 500;
  
  // Scale the horizontal component of the look direction by the cosine of the pitch
  // This prevents the player from moving faster when looking up or down
  float cos_pitch = cos(pitch_rad);
  look_dir_x *= cos_pitch;
  look_dir_y *= cos_pitch;
  
  // Calculate look-at point
  float look_x = player->x + look_dir_x * camera_dist;
  float look_y = player->y + look_dir_y * camera_dist;
  float look_z = player->z + look_dir_z * camera_dist;
  
  // Create projection matrix
  mat4 proj = mat4_perspective(PLAYER_FOV, aspect, 1.0f, 2000.0f);
  
  // Create view matrix
  vec3 eye = {player->x, player->y, player->z};
  vec3 center = {look_x, look_y, look_z}; // Look vector now includes pitch
  vec3 up = {0.0f, 0.0f, 1.0f};           // Z is up in Doom
  
  // Add a small offset to prevent precision issues with axis-aligned views
  if (fabs(player->pitch) > 89.5f) {
    // Adjust up vector when looking almost straight up or down
    up = v3(-sin(angle_rad), -cos(angle_rad), 0.0f);
  }
  
#ifdef ISOMETRIC
  mat4 view = mat4_lookat(center, eye, up);
#else
  mat4 view = mat4_lookat(eye, center, up);
#endif
  
  // Combine view and projection into MVP
  return mat4_mul(proj, view);
}

void draw_floors(map_data_t const *, mapsector_t const *, viewdef_t const *);
void draw_sky(map_data_t const *map, player_t const *player, mat4 mvp);

int pixel = PIXEL_NONE;

mapsector_t const *update_player_height(map_data_t const *map, player_t *player) {
  mapsector_t const *sector;
  if (player->sector != -1 && point_in_sector(map, player->x, player->y, player->sector)) {
    sector = &map->sectors[player->sector];
  } else {
    sector = find_player_sector(map, player->x, player->y);
  }
  if (sector) {
    player->z = sector->floorheight + EYE_HEIGHT;
    player->sector = (int)(sector-map->sectors);
  }
  return sector;
}

//float verticalToHorizontalFOV(float verticalFOV_deg, float aspectRatio) {
//  float verticalFOV_rad = verticalFOV_deg * (M_PI / 180.0f); // degrees to radians
//  float horizontalFOV_rad = 2.0f * atanf(tanf(verticalFOV_rad / 2.0f) * aspectRatio);
//  return horizontalFOV_rad * (180.0f / M_PI); // radians to degrees
//}

static void draw_dungeon(window_t const *win) {
  void draw_minimap(map_data_t const *, editor_state_t const *, player_t const *);
  void draw_things(map_data_t const *, viewdef_t const *, bool);
  
  game_t *game = win->userdata;
  
  if (game->map.num_vertices == 0) {
    fill_rect(get_sys_color(brControlBg), R(0, 0, win->frame.w, win->frame.h));
    return;
  }

  map_data_t const *map = &game->map;
  bool inside = update_player_height(map, &game->player) != NULL;
#ifdef DOOM_ED_LUA
  int entered = inside ? game->player.sector : -1;
  if (game->script && entered != game->script_sector) {
    game->script_sector = entered;
    if (entered >= 0 && !game_script_enter_sector(game->script, &game->map, entered)) {
      fprintf(stderr, "Disabled game script after failed sector event %d\n", entered);
      game_script_free(game->script);
      game->script = NULL;
    }
  }
#endif
  player_t *player = &game->player;
  if (!inside) player->sector = -1;
  mat4 mvp = get_view_matrix(player, (float)win->frame.w/(float)win->frame.h);
  
  viewdef_t viewdef={0};
  viewdef.mvp = mvp;
  viewdef.viewpos = v3(player->x, player->y, player->z);
  viewdef.frame = frame++;
  viewdef.time = game->last_time;
  mat4_frustum_planes(mvp, viewdef.frustum);
  
  R_GpuDepthMask(GL_TRUE);
  R_GpuEnable(GL_DEPTH_TEST);

  aim_t *aim = &game->aim;
  uint32_t aimed = aim->surface;
  if (game->playing) *aim = (aim_t){.surface = PIXEL_NONE, .thing = -1, .line = -1};
  else find_aim(map, player, aim);
  if (aimed != aim->surface) edit_end_merge(game);
  pixel = aim->surface;

  R_GpuClear(/*GL_COLOR_BUFFER_BIT|*/GL_DEPTH_BUFFER_BIT);
#if 1
  draw_sky(map, player, mvp);
  
  R_GpuUseProgram(world_prog);
  R_GpuUniformMatrix4fv(world_prog_mvp, 1, GL_FALSE, mvp.m);
  
  extern int sectors_drawn;
  sectors_drawn = 0;

  viewdef.player = *player;
  viewdef.frame = frame++;
  
  // Use portal-based rendering
  draw_bsp(map, &viewdef);
#endif
  draw_things(map, &viewdef, true);
  if (!game->playing) draw_aim(game, &mvp);
  
//  draw_weapon(&game->player, (float)win->frame.w/(float)win->frame.h);
  
  float saved_projection[16];
  memcpy(saved_projection, get_sprite_matrix(), sizeof(saved_projection));
  draw_crosshair((float)win->frame.w/(float)win->frame.h);
  end_draw_transform(saved_projection);
  
//  result_t win_perf(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
//  win_perf((window_t*)win, evPaint, 0, NULL);
  
//  mapside_texture_t const *tex1 = get_texture(get_selected_texture());
//  mapside_texture_t const *tex2 = get_flat_texture(get_selected_flat_texture());
//  if (tex1) {
//    draw_rect(tex1->texture, 8, 8, tex1->width/2, tex1->height/2);
//  }
//  if (tex2) {
//    float w = tex2->width, h = tex2->height;
//    draw_rect(tex2->texture, win->frame.w-w-8, 8, w, h);
//  }

  if (mode && game->playing) draw_minimap(map, get_editor(), player);
}

void game_tick(game_t *game);

static void draw_hint(window_t *win, const char *text, bool top) {
  irect16_t client = get_client_rect(win);
  int width = text_strwidth("Text", text) + 24, x = (client.w - width) / 2, y = top ? 12 : client.h - 40;
  fill_rect(get_sys_color(brControlBg), R(x, y, width, 28));
  draw_text("Text", text, x + 12, y + 6, get_sys_color(brTextNormal));
}

enum { MAX_TIPS = 6, TIP_LENGTH = 96 };

// What the thing under the crosshair is, and what each button would do to it.
static int describe_aim(const game_t *game, char tips[][TIP_LENGTH]) {
  const aim_t *aim = &game->aim;
  const item_t *item = held_item();
  char name[64];
  int count = 0;
  item_label(item, name, sizeof(name));
  int kind = aim->surface & PIXEL_MASK;
  bool flat = kind == PIXEL_FLOOR || kind == PIXEL_CEILING;
#define TIP(...) snprintf(tips[count++], TIP_LENGTH, __VA_ARGS__)
  if (aim->thing >= 0) {
    char thing[64];
    TIP("%s", item_label(&(item_t){.kind = ItemThing, .type = game->map.things[aim->thing].type}, thing, sizeof(thing)));
    TIP("%s", ui_tr("Click: change its settings"));
    TIP("%s", ui_tr("Scroll: turn"));
    TIP("%s", ui_tr("Middle click: copy"));
    TIP("%s", ui_tr("Delete: remove"));
    return count;
  }
  TIP("%s", ui_tr(kind == PIXEL_FLOOR ? "Floor of this room" : kind == PIXEL_CEILING ? "Ceiling of this room" :
                  kind == PIXEL_BOTTOM ? "Step" : kind == PIXEL_TOP ? "Wall above an opening" : "Wall"));
  switch (item->kind) {
    case ItemRoom:
    case ItemCorners: TIP("%s", ui_tr("Click: draw on the floor plan")); break;
    case ItemDoor: TIP("%s", ui_tr(flat ? "Point at a wall to make a door" : "Click: make a door here")); break;
    case ItemThing: TIP(ui_tr(kind == PIXEL_FLOOR ? "Click: put %s here" : "Point at the floor to put %s there"), name); break;
    case ItemWall: TIP(ui_tr(flat ? "Point at a wall to use %s" : "Click: cover with %s"), name); break;
    case ItemFloor: TIP(ui_tr(flat ? "Click: cover with %s" : "Point at a floor or ceiling to use %s"), name); break;
    default: TIP("%s", ui_tr("Click: change its settings")); break;
  }
  TIP("%s", ui_tr(flat ? "Scroll: raise or lower" : "Scroll: slide the picture, with Shift sideways"));
  if (item->kind != ItemNone) TIP("%s", ui_tr("Right click: settings"));
  TIP("%s", ui_tr("Middle click: copy"));
#undef TIP
  return count;
}

static void draw_tips(window_t *win, const game_t *game) {
  if (game->aim.thing < 0 && game->aim.surface == PIXEL_NONE) return;
  char tips[MAX_TIPS][TIP_LENGTH];
  int count = describe_aim(game, tips), width = 0, step = text_char_height("Text") + 4;
  irect16_t client = get_client_rect(win);
  for (int i = 0; i < count; i++) width = MAX(width, text_strwidth("Text", tips[i]));
  irect16_t box = R(client.w / 2 + 28, client.h / 2 + 20, width + 20, count * step + 12);
  fill_rect(color_with_alpha(get_sys_color(brControlBg), 225), box);
  for (int i = 0; i < count; i++)
    draw_text("Text", tips[i], box.x + 10, box.y + 7 + i * step, get_sys_color(i ? brTextSecondary : brTextNormal));
}

static editor_selection_t aimed_object(const game_t *game) {
  const aim_t *aim = &game->aim;
  int kind = aim->surface & PIXEL_MASK;
  if (aim->thing >= 0) return (editor_selection_t){ObjTypeThing, aim->thing};
  if (aim->line >= 0) return (editor_selection_t){ObjTypeLine, aim->line};
  if (kind == PIXEL_FLOOR || kind == PIXEL_CEILING) return (editor_selection_t){ObjTypeSector, aim->surface & ~PIXEL_MASK};
  return (editor_selection_t){0};
}

static void aimed_settings(game_t *game) {
  editor_selection_t object = aimed_object(game);
  if (object.type == ObjTypeNone) return;
  select_object(&game->state, object.type, object.index);
  open_settings(game);
}

static void use_item(game_t *game) {
  const item_t *item = held_item();
  const aim_t aim = game->aim;
  char *texture = surface_texture(&game->map, aim.surface);
  if (item->kind == ItemRoom || item->kind == ItemCorners) {
    show_plan(game);
  } else if (aim.thing >= 0 || item->kind == ItemNone) {
    aimed_settings(game);
  } else if (item->kind == ItemDoor) {
    if (aim.line >= 0) place_door(game, aim.line, aim.point.x, aim.point.y);
  } else if (item->kind == ItemThing) {
    if ((aim.surface & PIXEL_MASK) == PIXEL_FLOOR) place_thing(game, aim.point.x, aim.point.y, item->type);
  } else if (texture && (item->kind == ItemWall) == (aim.line >= 0)) {
    edit_begin(game);
    set_picture(texture, item->name);
    edit_commit(game, 0);
    rebuild_map(game);
  }
}

static void copy_item(game_t *game) {
  const aim_t *aim = &game->aim;
  int kind = aim->surface & PIXEL_MASK;
  const char *texture = surface_texture(&game->map, aim->surface);
  item_t item = {.kind = ItemThing};
  if (aim->thing >= 0) item.type = game->map.things[aim->thing].type;
  else if (texture && *texture && *texture != '-')
    item = picture_item(kind == PIXEL_FLOOR || kind == PIXEL_CEILING ? ItemFloor : ItemWall, texture);
  else return;
  take_item(game, &item);
}

// Turning the wheel over one surface is one undo step until it rests.
// Wall pictures also slide sideways, with a horizontal wheel or with Shift.
static void scroll_item(game_t *game, int across, int along) {
  enum { STEP = 8, TURN = 45, PACE = 40, REST = 1000 };
  const aim_t *aim = &game->aim;
  uint32_t now = (uint32_t)axGetMilliseconds(), elapsed = now - game->scrolled;
  if (!across && (ui_get_mod_state() & AX_MOD_SHIFT)) {
    across = along;
    along = 0;
  }
  bool sideways = abs(across) > abs(along);
  int direction = sideways ? across : along;
  if (!direction || elapsed < PACE) return;
  if (elapsed > REST) edit_end_merge(game);
  game->scrolled = now;
  edit_begin(game);
  if (aim->thing >= 0) {
    mapthing_t *thing = &game->map.things[aim->thing];
    thing->angle = (thing->angle + (direction > 0 ? TURN : 360 - TURN)) % 360;
    edit_commit(game, (uint32_t)PIXEL_MASK | (aim->thing + 1));
    return;
  }
  int step = direction > 0 ? STEP : -STEP;
  move_surface(&game->map, aim->surface, sideways ? step : 0, sideways ? 0 : step);
  edit_commit(game, aim->surface + 1);
  rebuild_map(game);
}

static void talk_or_open(window_t *win, game_t *game) {
#ifdef DOOM_ED_LUA
  resident_t *target = nearby_resident(game);
  if (target) {
    game->talking = true;
    bool captured = free_mouse(game);
    edit_begin(game);
    converse(win, target);
    edit_commit(game, 0);
    game->talking = false;
    game->target_valid = false;
    grab_mouse(game, captured);
    return;
  }
#else
  (void)win;
#endif
  use_door(game);
}

static bool press_key(window_t *win, game_t *game, uint32_t key) {
  player_t *player = &game->player;
  switch (key) {
    case AX_KEY_W:
    case AX_KEY_UPARROW: player->forward_move = 1; return true;
    case AX_KEY_S:
    case AX_KEY_DOWNARROW: player->forward_move = -1; return true;
    case AX_KEY_D:
    case AX_KEY_RIGHTARROW: player->strafe_move = 1; return true;
    case AX_KEY_A:
    case AX_KEY_LEFTARROW: player->strafe_move = -1; return true;
    case AX_KEY_SHIFT: mode = true; return true;
    case AX_KEY_TAB: if (game->playing) stop_play(game); return true;
    case AX_KEY_ESCAPE: if (!game->playing) hold_slot(game, -1); return true;
    case AX_KEY_E: if (game->playing) talk_or_open(win, game); return true;
#ifdef DOOM_ED_LUA
    case AX_KEY_1:
    case AX_KEY_2:
      game->inventory.selected = key == AX_KEY_2;
      game->notice[0] = 0;
      return true;
    case AX_KEY_F:
      if (game->playing && !game->using_item) use_inventory_item(game);
      game->using_item = true;
      return true;
#endif
    default: return false;
  }
}

static void release_key(game_t *game, uint32_t key) {
  switch (key) {
    case AX_KEY_W:
    case AX_KEY_UPARROW:
    case AX_KEY_S:
    case AX_KEY_DOWNARROW: game->player.forward_move = 0; break;
    case AX_KEY_D:
    case AX_KEY_RIGHTARROW:
    case AX_KEY_A:
    case AX_KEY_LEFTARROW: game->player.strafe_move = 0; break;
    case AX_KEY_SHIFT: mode = false; break;
#ifdef DOOM_ED_LUA
    case AX_KEY_F: game->using_item = false; break;
#endif
    default: break;
  }
}

static void draw_play(window_t *win, game_t *game) {
  bool busy = false;
#ifdef DOOM_ED_LUA
  const player_t *p = &game->player;
  if (game->residents && (!game->target_valid || p->x != game->talk_x ||
      p->y != game->talk_y || p->z != game->talk_z || p->angle != game->talk_angle)) {
    game->target = nearby_resident(game);
    game->talk_x = p->x;
    game->talk_y = p->y;
    game->talk_z = p->z;
    game->talk_angle = p->angle;
    game->target_valid = true;
  }
  draw_inventory(game, get_client_rect(win));
  if (game->target) {
    int type = game->map.things[game->target->index].type;
    const char *hint = type == THING_APPLE_TREE ? "E   Собрать яблоки" :
                       type == THING_PICKED_TREE ? "E   Осмотреть яблоню" : "E   Поговорить";
    char countdown[96];
    uint32_t left = type == THING_PICKED_TREE ? growth_remaining(game, game->target) : 0;
    if (left) {
      snprintf(countdown, sizeof(countdown), "Яблоки созреют через %u с", (unsigned)((left + 999) / 1000));
      hint = countdown;
    }
    draw_hint(win, hint, false);
    busy = true;
  }
#endif
  if (!busy && facing_door(game)) draw_hint(win, ui_tr("E   Open door"), false);
  draw_hint(win, ui_tr("Playing. Press Tab to stop."), true);
}

// The Build and Play views.
result_t win_game(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  game_t *game = win->userdata;
  if (!game) return false;
  bool captured = g_ui_runtime.captured == win;
#ifdef DOOM_ED_LUA
  bool talking = game->talking;
#else
  bool talking = false;
#endif
  switch (msg) {
    case evActivate:
    case evSetFocus:
      game->last_time = (uint32_t)axGetMilliseconds();
      return win_editor(win, msg, wparam, lparam);
    case evDestroy:
    case evClose:
      return win_editor(win, msg, wparam, lparam);
    case evKillFocus:
      game->player.forward_move = game->player.strafe_move = 0;
      mode = false;
#ifdef DOOM_ED_LUA
      game->using_item = false;
#endif
      return true;
    case evPaint: {
      R_GpuSceneState scene;
      R_GpuBeginScene(&scene);
      if (!R_AttachSceneDepth(&game->depth, &scene)) {
        R_GpuEndScene(&scene);
        fprintf(stderr, "Doom Ed: cannot attach 3D depth buffer\n");
        return false;
      }
      R_GpuEnable(GL_CULL_FACE);
      R_GpuCullFace(GL_BACK);
      if (!talking && g_ui_runtime.focused == win) game_tick(game);
      draw_dungeon(win);
      R_DetachSceneDepth();
      R_GpuEndScene(&scene);
      if (talking) return true;
      if (game->playing) {
        draw_play(win, game);
      } else {
        if (captured) draw_tips(win, game);
        draw_hint(win, ui_tr(captured ? "W, A, S, D: walk.   Tab: floor plan.   Esc: free the mouse." :
                             "Click here to look around."), true);
      }
      post_workspace_sync();
      if (g_ui_runtime.focused == win) post_message(win, evPaint, wparam, lparam);
      return false;   // The small floor plan paints over the view.
    }
    case evKeyDown: return !talking && press_key(win, game, wparam);
    case evKeyUp: release_key(game, wparam); return true;
    case evPointerCancel: return true;
    case evLeftButtonDown:
      if (!captured) {
#ifdef DOOM_ED_LUA
        if (game->playing && inventory_click(game, get_client_rect(win), LOWORD(wparam), HIWORD(wparam))) return true;
#endif
        set_capture(win);
      } else if (!game->playing) {
        use_item(game);
      }
      return true;
    case evRightButtonDown:
      if (captured && !game->playing) aimed_settings(game);
      return true;
    case evMiddleButtonDown:
      if (captured && !game->playing) copy_item(game);
      return true;
    case evWheel:
      if (captured && !game->playing) scroll_item(game, (int16_t)LOWORD((uintptr_t)lparam), (int16_t)HIWORD((uintptr_t)lparam));
      return true;
    case evMouseMove:
      if (!captured) return true;
      game->player.angle += (int16_t)LOWORD((intptr_t)lparam) * sensitivity_x;
      game->player.pitch -= (int16_t)HIWORD((intptr_t)lparam) * sensitivity_y;
      if (game->player.angle < 0) game->player.angle += 360;
      if (game->player.angle >= 360) game->player.angle -= 360;
      game->player.pitch = MAX(-89.0f, MIN(89.0f, game->player.pitch));
      return true;
    case evJoyButtonDown:
      if (game->playing) return true;
      if (wparam == 0) use_item(game);
      else if (wparam == 1) copy_item(game);
      return true;
    case evJoyAxisMotion: {
      float value = (int16_t)HIWORD(wparam);
      switch (LOWORD(wparam)) {
        case 0: game->player.strafe_move = value / 0x8000; break;
        case 1: game->player.forward_move = -value / 0x8000; break;
        case 3: game->player.mouse_x_rel = value / 1200; break;
        case 4: game->player.mouse_y_rel = value / 1200; break;
      }
      return true;
    }
  }
  return false;
}
