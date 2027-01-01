#include <editor/resident.h>
#include <mapview/game_script.h>
#include <math.h>

#include <mapview/gl_compat.h>
#include <mapview/map.h>
#include <mapview/sprites.h>
#include <mapview/console.h>
#include <editor/editor.h>
#include <orion/user/user.h>
#include <orion/user/draw.h>

game_t *g_game = NULL;

bool init_sky(map_data_t const*);

extern GLuint world_prog, ui_prog;
extern unsigned frame;

// Track FPS (relative mouse capture) mode for the game window
static bool g_relative_mouse_mode = false;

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

result_t win_editor(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);


static irect16_t *new_frame(void) {
  static unsigned cascade;
  static irect16_t rect;
  int offset = 12 * (cascade++ % 4);
  rect = (irect16_t){192 + offset, 8 + offset,
    ui_get_system_metrics(kSystemMetricScreenWidth) - 508 - offset,
    ui_get_system_metrics(kSystemMetricScreenHeight) - 48 - offset};
  return &rect;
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
  window_t *win = create_window(title, 0, new_frame(), NULL, win_editor, 0, game);
  if (!win) {
    destroy_world(game);
    return false;
  }
  show_window(win, true);
  activate_map(game);
  if (!game->map.num_vertices) set_selection_mode(&game->state, EditModeVertices);
  set_focus(win);
  return true;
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

result_t win_game(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);

void start_preview(game_t *game) {
  window_t *win = game->state.window;
  game->spawn = game->player;
#ifdef DOOM_ED_LUA
  game->target_valid = false;
  game->using_item = false;
  prepare_inventory(game);
  refresh_growth(game);
#endif
  game->last_time = (uint32_t)axGetMilliseconds();
  win->proc = win_game;
  set_capture(win);
  invalidate_window(win);
}

static void stop_preview(game_t *game) {
  set_capture(NULL);
  g_relative_mouse_mode = false;
  R_DestroySceneDepth(&game->depth);
  game->player = game->spawn;
  game->state.window->proc = win_editor;
  invalidate_window(game->state.window);
}

void start_play(game_t *game) {
  window_t *win = game->state.window;
  bool from_3d = win->proc == win_game;
  if (!find_player_sector(&game->map, game->player.x, game->player.y)) {
    message_box(win, ui_tr("Put the player inside a room first. In the map view, point at the room and press Space."),
                ui_tr("Play"), MB_OK);
    return;
  }
  if (!begin_play(game)) return;
  game->play_from_3d = from_3d;
  if (!from_3d) start_preview(game);
  else set_capture(win);
  set_focus(win);
}

void stop_play(game_t *game) {
  end_play(game);
  game->player.forward_move = game->player.strafe_move = game->player.vel_x = game->player.vel_y = 0;
  if (!game->play_from_3d) stop_preview(game);
  invalidate_window(game->state.window);
  invalidate_window(g_inspector);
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

int pixel = 0;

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

void draw_floor_ids(map_data_t const *, mapsector_t const *, viewdef_t const *);

static void
read_center_pixel(window_t const *win,
                  map_data_t const *map,
                  mapsector_t const *sector,
                  viewdef_t const *viewdef)
{
  R_GpuClear(GL_DEPTH_BUFFER_BIT);
  R_GpuUseProgram(ui_prog);
  R_GpuUniformMatrix4fv(ui_prog_mvp, 1, GL_FALSE, viewdef->mvp.m);
  
  draw_floor_ids(map, sector, viewdef);
  
  struct AXsize axsz;
  axGetSize(&axsz);
  int fb_width = (int)axsz.width;
  int fb_height = (int)axsz.height;

  int x = (win->frame.x + win->frame.w / 2) * fb_width / ui_get_system_metrics(kSystemMetricScreenWidth);
  int y = fb_height - (win->frame.y + win->frame.h / 2) * fb_height / ui_get_system_metrics(kSystemMetricScreenHeight);

  R_GpuReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, &pixel);
  
//  static int _pixel = 0;
//  if (pixel != _pixel) {
//    printf("%08x\n", pixel);
//    _pixel = pixel;
//  }
}

//float verticalToHorizontalFOV(float verticalFOV_deg, float aspectRatio) {
//  float verticalFOV_rad = verticalFOV_deg * (M_PI / 180.0f); // degrees to radians
//  float horizontalFOV_rad = 2.0f * atanf(tanf(verticalFOV_rad / 2.0f) * aspectRatio);
//  return horizontalFOV_rad * (180.0f / M_PI); // radians to degrees
//}

void draw_dungeon(window_t const *win, bool draw_pixel) {
  void draw_minimap(map_data_t const *, editor_state_t const *, player_t const *);
  void draw_things(map_data_t const *, viewdef_t const *, bool);
  
  game_t *game = win->userdata;
  
  if (game->map.num_vertices == 0) {
    fill_rect(get_sys_color(brControlBg), R(0, 0, win->frame.w, win->frame.h));
    return;
  }

  map_data_t const *map = &game->map;
  mapsector_t const *sector = update_player_height(map, &game->player);
#ifdef DOOM_ED_LUA
  int entered = sector ? (int)(sector - map->sectors) : -1;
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
  mat4 mvp = get_view_matrix(player, (float)win->frame.w/(float)win->frame.h);
  
  viewdef_t viewdef={0};
  viewdef.mvp = mvp;
  viewdef.viewpos = v3(player->x, player->y, player->z);
  viewdef.frame = frame++;
  viewdef.time = game->last_time;
  mat4_frustum_planes(mvp, viewdef.frustum);
  
  R_GpuDepthMask(GL_TRUE);
  R_GpuEnable(GL_DEPTH_TEST);

  if (draw_pixel) {
    read_center_pixel(win, map, sector, &viewdef);
  }
  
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

  extern bool mode;
  if (mode) draw_minimap(map, get_editor(), player);
}

extern bool mode;

void paint_face(map_data_t *map, bool eyedropper) {
  extern int pixel;
  if ((pixel&~PIXEL_MASK) < map->num_sidedefs) {
    switch (pixel&PIXEL_MASK) {
      case PIXEL_MID:
        if (eyedropper) {
          set_selected_texture(map->sidedefs[pixel&~PIXEL_MASK].midtexture);
        } else {
          memcpy(map->sidedefs[pixel&~PIXEL_MASK].midtexture, get_selected_texture(), sizeof(texname_t));
        }
        break;
      case PIXEL_BOTTOM:
        if (eyedropper) {
          set_selected_texture(map->sidedefs[pixel&~PIXEL_MASK].bottomtexture);
        } else {
          memcpy(map->sidedefs[pixel&~PIXEL_MASK].bottomtexture, get_selected_texture(), sizeof(texname_t));
        }
        break;
      case PIXEL_TOP:
        if (eyedropper) {
          set_selected_texture(map->sidedefs[pixel&~PIXEL_MASK].toptexture);
        } else {
          memcpy(map->sidedefs[pixel&~PIXEL_MASK].toptexture, get_selected_texture(), sizeof(texname_t));
        }
        break;
      case PIXEL_FLOOR:
        if (eyedropper) {
          set_selected_flat_texture(map->sectors[pixel&~PIXEL_MASK].floorpic);
        } else {
          memcpy(map->sectors[pixel&~PIXEL_MASK].floorpic, get_selected_flat_texture(), sizeof(texname_t));
        }
        break;
      case PIXEL_CEILING:
        if (eyedropper) {
          set_selected_flat_texture(map->sectors[pixel&~PIXEL_MASK].ceilingpic);
        } else {
          memcpy(map->sectors[pixel&~PIXEL_MASK].ceilingpic, get_selected_flat_texture(), sizeof(texname_t));
        }
        break;
    }
    build_wall_vertex_buffer(map);
    build_floor_vertex_buffer(map);
  }

}

void handle_scroll(int wheel[], map_data_t *map);
void game_tick(game_t *game);

result_t win_perf(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
result_t win_editor(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);

static void draw_hint(window_t *win, const char *text, bool top) {
  irect16_t client = get_client_rect(win);
  int width = text_strwidth("Text", text) + 24, x = (client.w - width) / 2, y = top ? 12 : client.h - 109;
  fill_rect(get_sys_color(brControlBg), R(x, y, width, 28));
  draw_text("Text", text, x + 12, y + 6, get_sys_color(brTextNormal));
}

static void leave_view(game_t *game) {
  if (game->playing) stop_play(game);
  else stop_preview(game);
}

// One undo step covers repeated presses on the same surface until Alt is released.
static void adjust_surface(game_t *game, int x, int y) {
  if (game->playing) return;
  edit_begin(game);
  handle_scroll((int[]){x, y}, &game->map);
  edit_commit(game, (uint32_t)pixel + 1);
}

static void paint_surface(game_t *game, bool pick) {
  if (game->playing) return;
  edit_begin(game);
  paint_face(&game->map, pick);
  edit_commit(game, 0);
}

result_t win_game(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  static bool alt = false;
  static bool moved = false;
  game_t *game = win->userdata;
#ifdef DOOM_ED_LUA
  if (game && (msg == evKillFocus || (msg == evKeyUp && wparam == AX_KEY_F))) game->using_item = false;
  if (game && !game->talking && (g_ui_runtime.captured == win || g_ui_runtime.focused == win)) {
    if (msg == evKeyDown && (wparam == AX_KEY_1 || wparam == AX_KEY_2)) {
      game->inventory.selected = wparam == AX_KEY_2;
      game->notice[0] = 0;
      invalidate_window(win);
      return true;
    }
    if (msg == evKeyDown && wparam == AX_KEY_F) {
      if (!game->using_item) use_inventory_item(game);
      game->using_item = true;
      invalidate_window(win);
      return true;
    }
    if (msg == evLeftButtonUp && !g_relative_mouse_mode &&
        inventory_click(game, get_client_rect(win), LOWORD(wparam), HIWORD(wparam))) {
      invalidate_window(win);
      return true;
    }
  }
  bool talking = game && game->talking;
#else
  bool talking = false;
#endif
  if (msg == evKeyDown && game && !talking && editor_shortcut(game, wparam)) return true;
  if (msg == evKeyDown && wparam == AX_KEY_E && game && !talking &&
      (g_ui_runtime.captured == win || g_ui_runtime.focused == win)) {
#ifdef DOOM_ED_LUA
    resident_t *target = nearby_resident(game);
    if (!target) {
      if (game->playing) use_door(game);
      return true;
    }
    game->talking = true;
    game->player.forward_move = game->player.strafe_move = 0;
    game->player.mouse_x_rel = game->player.mouse_y_rel = 0;
    game->player.vel_x = game->player.vel_y = 0;
    bool captured = g_ui_runtime.captured == win, relative = g_relative_mouse_mode;
    g_relative_mouse_mode = false;
    if (captured) set_capture(NULL);
    edit_begin(game);
    converse(win, target);
    edit_commit(game, 0);
    game->talking = false;
    game->target_valid = false;
    game->last_time = (uint32_t)axGetMilliseconds();
    set_focus(win);
    if (captured) set_capture(win);
    g_relative_mouse_mode = relative;
    invalidate_window(win);
#else
    if (game->playing) use_door(game);
#endif
    return true;
  }
  switch (msg) {
    case evCreate:
      win->userdata = lparam;
      create_window("FPS", 0, MAKERECT(0, 0, 128, 64), win, win_perf, 0, NULL);
      return true;
    case evActivate:
    case evSetFocus:
      game->last_time = (uint32_t)axGetMilliseconds();
      return win_editor(win, msg, wparam, lparam);
    case evDestroy:
      return win_editor(win, msg, wparam, lparam);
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
#ifdef DOOM_ED_LUA
      if (!game->talking && g_ui_runtime.focused == win)
#endif
        game_tick(game);
      draw_dungeon(win, moved);
      R_DetachSceneDepth();
      R_GpuEndScene(&scene);
      bool busy = false;
#ifdef DOOM_ED_LUA
      if (game->talking) return true;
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
        if (type == THING_PICKED_TREE) {
          uint32_t left = growth_remaining(game, game->target);
          if (left) {
            snprintf(countdown, sizeof(countdown), "Яблоки созреют через %u с", (unsigned)((left + 999) / 1000));
            hint = countdown;
          }
        }
        draw_hint(win, hint, false);
        busy = true;
      }
#endif
      if (game->playing && !busy && facing_door(game)) draw_hint(win, ui_tr("E   Open door"), false);
      draw_hint(win, ui_tr(game->playing ? "Playing. Press Tab to stop." :
                           "3D view. Click: paint   Alt+click: pick   Alt+W/S: height   F5: play   Tab: map"), true);
      if (g_ui_runtime.focused == win) {
        post_message(win, evPaint, wparam, lparam);
      }
      moved = false;
      return true;
    }
  }

  if (g_ui_runtime.captured == win) {
    switch (msg) {
      case evKillFocus:
        g_relative_mouse_mode = false;
        return true;
      case evKeyDown:
        switch (wparam) {
          case AX_KEY_ESCAPE:
            g_relative_mouse_mode = false;
            set_capture(NULL);
            break;
          case AX_KEY_W:
          case AX_KEY_UPARROW:
            if (alt && !game->playing) {
              adjust_surface(game, 0, -8);
            } else {
              game->player.forward_move = 1;
            }
            break;
          case AX_KEY_S:
          case AX_KEY_DOWNARROW:
            if (alt && !game->playing) {
              adjust_surface(game, 0, 8);
            } else {
              game->player.forward_move = -1;
            }
            break;
            // Calculate strafe direction vector (perpendicular to forward)
          case AX_KEY_D:
          case AX_KEY_RIGHTARROW:
            if (alt && !game->playing) {
              adjust_surface(game, -8, 0);
            } else {
              game->player.strafe_move = 1;
            }
            break;
          case AX_KEY_A:
          case AX_KEY_LEFTARROW:
            if (alt && !game->playing) {
              adjust_surface(game, 8, 0);
            } else {
              game->player.strafe_move = -1;
            }
            break;
          case AX_KEY_SHIFT:
            mode = true;
            break;
          case AX_KEY_ALT:
            alt = true;
            break;
          case AX_KEY_TAB:
            leave_view(game);
            return true;
        }
        return true;
      case evKeyUp:
        switch (wparam) {
          case AX_KEY_W:
          case AX_KEY_UPARROW:
          case AX_KEY_S:
          case AX_KEY_DOWNARROW:
            game->player.forward_move = 0;
            break;
            // Calculate strafe direction vector (perpendicular to forward)
          case AX_KEY_D:
          case AX_KEY_RIGHTARROW:
          case AX_KEY_A:
          case AX_KEY_LEFTARROW:
            game->player.strafe_move = 0;
            break;
          case AX_KEY_SHIFT:
            mode = false;
            break;
          case AX_KEY_ALT:
            alt = false;
            edit_end_merge(game);
            break;
          default:
            break;
        }
        return true;
//      case evWheel:
//        handle_scroll((int[]){(int16_t)LOWORD(wparam), (int16_t)HIWORD(wparam)}, &game->map);
//        return true;
      case evMouseMove:
        moved = true;
        game->player.angle += ((int16_t)LOWORD((intptr_t)lparam)) * sensitivity_x;
        game->player.pitch -= ((int16_t)HIWORD((intptr_t)lparam)) * sensitivity_y;
        // Keep angle within 0-360 range
        if (game->player.angle < 0) game->player.angle += 360;
        if (game->player.angle >= 360) game->player.angle -= 360;
        // Clamp pitch to prevent flipping over
        if (game->player.pitch > 89.0f) game->player.pitch = 89.0f;
        if (game->player.pitch < -89.0f) game->player.pitch = -89.0f;
        return true;
      case evLeftButtonUp:
        paint_surface(game, (ui_get_mod_state() & AX_MOD_ALT) != 0);
        return true;
      case evJoyButtonDown:
        if (wparam == 0) {
          paint_surface(game, false);
        } else if (wparam == 1) {
          paint_surface(game, true);
        }
        return true;
      case evJoyAxisMotion:
        switch (LOWORD(wparam)) {
          case 0: game->player.strafe_move = ((int16_t)HIWORD(wparam))/(float)0x8000; break;
          case 1: game->player.forward_move = -((int16_t)HIWORD(wparam))/(float)0x8000; break;
          case 3: game->player.mouse_x_rel = ((int16_t)HIWORD(wparam))/1200.f; break;
          case 4: game->player.mouse_y_rel = ((int16_t)HIWORD(wparam))/1200.f; break;
        }
        return true;
    }
  } else if (g_ui_runtime.focused == win) {
    switch (msg) {
      case evLeftButtonUp:
        if (!g_relative_mouse_mode) {
          set_capture(win);
          g_relative_mouse_mode = true;
        }
        return true;
      case evKeyDown:
        switch (wparam) {
          case AX_KEY_TAB:
            leave_view(game);
            return true;
        }
    }
  }
  return false;
}
