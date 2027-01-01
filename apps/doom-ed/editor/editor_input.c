#include <mapview/game_script.h>
#include <editor/resident.h>
#include <math.h>

#include <editor/editor.h>
#include <mapview/sprites.h>

#define SNAP_SIZE 10

result_t win_editor(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);

/**
 * DEPRECATED: This function previously contained direct SDL event polling.
 * Modern input handling is done through the window message system.
 * This function should not be called.
 */
void handle_editor_input(map_data_t *map,
                         editor_state_t *editor,
                         player_t *player,
                         float delta_time) {
  static float forward_move = 0, strafe_move = 0;
  float move_speed = 1000 * delta_time;
  player->y += forward_move * move_speed;
  player->x += strafe_move * move_speed;
}


static void
get_mouse_position(window_t *win, int16_t const screen[2], mat4 view_proj_matrix, vec2 world)
{
  // Orion delivers client coordinates. The GPU scene spans the whole window surface.
  float ndc_x = (2.0f * screen[0]) / win->frame.w - 1.0f;
  float ndc_y = 1.0f - (2.0f * (screen[1] + titlebar_height(win))) / win->frame.h;
  vec4 clip_near = { ndc_x, ndc_y, -1.0f, 1.0f };
  vec4 clip_far = { ndc_x, ndc_y, 1.0f, 1.0f };

  mat4 inv_view_proj;
  if (!mat4_inverse(view_proj_matrix, &inv_view_proj)) {
    world[0] = world[1] = 0.0f;
    return;
  }

  vec4 world_near, world_far;
  mat4_mul_vec4(inv_view_proj, clip_near, world_near);
  mat4_mul_vec4(inv_view_proj, clip_far, world_far);

  vec3 ray_origin = vscale(v3(world_near[0], world_near[1], world_near[2]), 1.0f / world_near[3]);
  vec3 ray_end = vscale(v3(world_far[0], world_far[1], world_far[2]), 1.0f / world_far[3]);
  vec3 ray_direction = vsub(ray_end, ray_origin);

  // Intersect the ray with the editor's z = 0 plane.
  vec3 hit = vadd(ray_origin, vscale(ray_direction, -ray_origin.z / ray_direction.z));
  world[0] = hit.x;
  world[1] = hit.y;
}

void
snap_mouse_position(editor_state_t const *editor,
                    vec2 const world,
                    mapvertex_t *snapped)
{
  float world_x, world_y;
  
  snapped->x = world[0];
  snapped->y = world[1];
  
  world_x = world[0] + editor->grid_size/2;
  world_y = world[1] - editor->grid_size/2;
  
  // Snap to grid
  snapped->x = floorf(world_x / editor->grid_size) * editor->grid_size;
  snapped->y = ceilf(world_y / editor->grid_size) * editor->grid_size;
}

void draw_window_controls(window_t *win);

//#define ICON_STEP 12
//static int icon_x(window_t const *win, int i) {
//  return win->frame.x + 4 + i * ICON_STEP;
//}

result_t win_thing(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
result_t win_sector(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
result_t win_line(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
result_t win_game(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
result_t win_vertex(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);

void set_selection_mode(editor_state_t *editor, int mode) {
  editor->sel_mode = mode;
#ifdef DOOM_ED_LUA
  editor->placing_resident = false;
#endif
  sync_inspector_mode(mode);
  editor->drawing = editor->dragging = editor->move_thing = false;
  editor->hover.type = ObjTypeNone;
  invalidate_window(editor->window);
  editor->drawing_room = false;
  switch (mode) {
    case EditModeVertices: g_inspector->proc = win_vertex; break;
    case EditModeThings: g_inspector->proc = win_thing; break;
    case EditModeSectors: g_inspector->proc = win_sector; break;
    case EditModeLines: g_inspector->proc = win_line; break;
    default: g_inspector->proc = win_dummy; break;
  }
  clear_window_children(g_inspector);
  send_message(g_inspector, evCreate, 0, editor);
  invalidate_window(g_inspector);
}

static void update_inspector(editor_state_t *editor, objtype_t type) {
  winproc_t proc = NULL;
  window_t *old_focus = g_ui_runtime.focused;
  switch (type) {
    case ObjTypeThing: proc = win_thing; break;
    case ObjTypeSector: proc = win_sector; break;
    case ObjTypeLine: proc = win_line; break;
    case ObjTypePoint: proc = win_vertex; break;
    default: proc = win_dummy; break;
  }
  if (g_inspector->proc != proc) {
    g_inspector->proc = proc;
    clear_window_children(g_inspector);
    send_message(g_inspector, evCreate, 0, editor);
    invalidate_window(g_inspector);
    if (is_window(old_focus)) set_focus(old_focus);
  }
}

void activate_map(game_t *game) {
  if (g_game == game) return;
  g_game = game;
  if (!is_window(g_inspector)) return;
  editor_state_t *editor = get_editor();
  update_inspector(editor, editor ? editor->selected.type : ObjTypeNone);
  sync_inspector_mode(editor ? editor->sel_mode : EditModeSelect);
  invalidate_window(g_inspector);
}

static void editor_reset_input(game_t *game) {
  editor_state_t *editor = &game->state;
  if (editor->move_thing) edit_commit(game, 0);
  editor->drawing_room = false;
  editor->drawing = false;
  editor->dragging = false;
  editor->move_camera = 0;
  editor->move_thing = 0;
  editor->num_draw_points = 0;
}

static void select_object(editor_state_t *editor, objtype_t type, int index) {
  editor->selected = (editor_selection_t){type, index};
  editor->hover.type = ObjTypeNone;
  update_inspector(editor, type);
}

static void clear_selection(editor_state_t *editor) {
  static const objtype_t types[EditModeCount] = {
    [EditModeVertices] = ObjTypePoint, [EditModeLines] = ObjTypeLine,
    [EditModeSectors] = ObjTypeSector, [EditModeThings] = ObjTypeThing,
  };
  editor->selected = editor->hover = (editor_selection_t){0};
  update_inspector(editor, types[editor->sel_mode]);
}

static void explain(window_t *win, const char *title, const char *reason) {
  message_box(win, ui_tr(reason), ui_tr(title), MB_OK);
}

static void finish_room(window_t *win, game_t *game) {
  editor_state_t *editor = &game->state;
  editor->drawing_room = false;
  if (editor->room_start.x == editor->sn.x && editor->room_start.y == editor->sn.y) return;
  const char *reason = NULL;
  edit_begin(game);
  int room = add_room(&game->map, editor->room_start, editor->sn, &reason);
  if (room < 0) {
    edit_cancel(game);
    explain(win, "Room", reason);
    return;
  }
  edit_commit(game, 0);
  select_object(editor, ObjTypeSector, room);
}

// The first texture present in the loaded game wins.
static const char *door_texture(const char *const *names, size_t count) {
  for (size_t i = 0; i < count; i++)
    if (get_texture(names[i])) return names[i];
  return get_selected_texture();
}

static void place_door(window_t *win, game_t *game, int line, const float *at) {
  static const char *const faces[] = {"DOOR3", "D_WD01", "DORML03"};
  static const char *const tracks[] = {"DOORTRAK", "D_ENDBR", "DORTRK01"};
  door_style_t style = {{0}, {0}};
  snprintf(style.face, sizeof(style.face), "%.8s", door_texture(faces, ARRAY_LEN(faces)));
  snprintf(style.track, sizeof(style.track), "%.8s", door_texture(tracks, ARRAY_LEN(tracks)));
  const char *reason = NULL;
  edit_begin(game);
  int door = add_door(&game->map, line, at[0], at[1], &style, &reason);
  if (door < 0) {
    edit_cancel(game);
    explain(win, "Door", reason);
    return;
  }
  edit_commit(game, 0);
  select_object(&game->state, ObjTypeSector, door);
}

static void delete_selection(game_t *game) {
  editor_state_t *editor = &game->state;
  if (editor->selected.type == ObjTypeNone || editor->selected.index == UINT16_MAX) return;
  const char *reason = NULL;
  edit_begin(game);
  if (!delete_object(game, editor->selected, &reason)) {
    edit_cancel(game);
    explain(editor->window, "Delete", reason);
    return;
  }
  edit_commit(game, 0);
  clear_selection(editor);
}

void editor_command(game_t *game, editor_command_t command) {
  if (!game) return;
  if (command == CommandPlay) {
    if (game->state.window->proc == win_editor) editor_reset_input(game);
    if (game->playing) stop_play(game);
    else start_play(game);
    return;
  }
  if (game->playing) return;
  if (game->state.window->proc == win_editor) editor_reset_input(game);
  switch (command) {
    case CommandUndo: if (undo_edit(game)) clear_selection(&game->state); break;
    case CommandRedo: if (redo_edit(game)) clear_selection(&game->state); break;
    case CommandDelete: delete_selection(game); break;
    default: break;
  }
  invalidate_window(game->state.window);
  invalidate_window(g_inspector);
}

bool editor_shortcut(game_t *game, uint32_t key) {
  bool shift = (ui_get_mod_state() & AX_MOD_SHIFT) != 0;
  if (ui_get_mod_state() & (AX_MOD_CTRL | AX_MOD_CMD)) {
    if (key == AX_KEY_Z) { editor_command(game, shift ? CommandRedo : CommandUndo); return true; }
    if (key == AX_KEY_Y) { editor_command(game, CommandRedo); return true; }
    return false;
  }
  if (key == AX_KEY_F5) { editor_command(game, CommandPlay); return true; }
  return false;
}

static void hover_sector(game_t *const *game, editor_selection_t *hover, float *world_1) {
  mapsector_t const *sec = find_player_sector(&(*game)->map, world_1[0], world_1[1]);
  if (sec) {
    hover->index = (int)(sec - (*game)->map.sectors);
    hover->type = ObjTypeSector;
  }
}

static void hover_thing(game_t *game, editor_selection_t *hover, float *world_1) {
  for (int i = 0; i < game->map.num_things; i++) {
    mapthing_t const *th = &game->map.things[i];
    sprite_t *spr = get_thing_sprite_name(th->type, 0);
    if (!spr) continue;
    //            if (world_1[0] >= th->x - spr->offsetx &&
    //                world_1[1] >= th->y - spr->offsety &&
    //                world_1[0] < th->x - spr->offsetx + spr->width &&
    //                world_1[1] < th->y - spr->offsety + spr->height)
    if (world_1[0] >= th->x - spr->width/2 &&
        world_1[1] >= th->y - spr->height/2 &&
        world_1[0] < th->x + spr->width/2 &&
        world_1[1] < th->y + spr->height/2)
    {
      hover->type = ObjTypeThing;
      hover->index = i;
    }
  }
}

float closest_point_on_line2(float point_x, float point_y,
                             map_data_t const *map,
                             uint16_t i,
                             float *x, float *y, float *z)
{
  return closest_point_on_line(point_x, point_y,
                               map->vertices[map->linedefs[i].start].x,
                               map->vertices[map->linedefs[i].start].y,
                               map->vertices[map->linedefs[i].end].x,
                               map->vertices[map->linedefs[i].end].y,
                               x, y, z);
}

static void hover_line(game_t *game, editor_selection_t *hover, float *world) {
  float dist = 100000;
  for (int i = 0; i < game->map.num_linedefs; i++) {
    float x, y, z;
    float d = closest_point_on_line2(world[0], world[1], &game->map, i, &x, &y, &z);
    if (dist > d) {
      dist = d;
      if (dist < SNAP_SIZE*SNAP_SIZE) {
        game->state.sn.x = x;
        game->state.sn.y = y;
        hover->index = i;
        hover->type = ObjTypeLine;
      }
    }
  }
}

static void hover_vertex(game_t *game, editor_selection_t *hover, float *world) {
  for (int i = 0; i < game->map.num_vertices; i++) {
    float dx = world[0] - game->map.vertices[i].x;
    float dy = world[1] - game->map.vertices[i].y;
    float d = dx*dx + dy*dy;
    if (d < SNAP_SIZE*SNAP_SIZE) {
      game->state.sn.x = game->map.vertices[i].x;
      game->state.sn.y = game->map.vertices[i].y;
      hover->index = i;
      hover->type = ObjTypePoint;
    }
  }
}
  
void destroy_world(game_t *game) {
  R_DestroySceneDepth(&game->depth);
#ifdef DOOM_ED_LUA
  free_residents(game);
  game_script_free(game->script);
  game_script_free(game->item_script);
#endif
  free_doors(game);
  free_history(game);
  free_map_data(&game->map);
  if (game->state.vao) R_GpuDeleteVertexArrays(1, &game->state.vao);
  if (game->state.vbo) R_GpuDeleteBuffers(1, &game->state.vbo);
  free(game->inventory_source);
  free(game->world_path);
  free(game);
}

result_t win_editor(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  game_t *game = win->userdata;
  editor_state_t *editor = game ? &game->state : NULL;
  int point = -1;
  switch (msg) {
    case evCreate:
      win->userdata = lparam;
      ((game_t *)lparam)->state.window = win;
      return true;
    case evActivate:
      if (wparam == WA_INACTIVE) return false;
      // Fall through when the map is activated by its title bar.
    case evSetFocus:
      activate_map(game);
      return true;
    case evDestroy:
      if (g_game == game) {
        game_t *next = NULL;
        for (window_t *w = g_ui_runtime.windows; w; w = w->next) {
          if (w != win && (w->proc == win_editor || w->proc == win_game)) next = w->userdata;
        }
        activate_map(next);
      }
      destroy_world(game);
      win->userdata = NULL;
      return true;
    case evPaint: {
      R_GpuSceneState scene;
      R_GpuBeginScene(&scene);
      draw_editor(win, &game->map, editor, &game->player);
      R_GpuEndScene(&scene);
      return true;
    }
    case evMouseMove:
      track_mouse(win);
      editor->hover.type = ObjTypeNone;
      editor->hover.index = 0xFFFF;
      if (editor->move_camera == 2 || editor->move_thing) {
        int16_t move_cursor[2] = { LOWORD(wparam), HIWORD(wparam) };
        vec2 world_1, world_2;
        mat4 mvp = get_editor_mvp(editor);
        get_mouse_position(win, editor->cursor, mvp, world_1);
        get_mouse_position(win, move_cursor, mvp, world_2);
        if (editor->move_thing && has_selection(editor->selected, ObjTypeThing)) {
          uint16_t thing = editor->selected.index;
          game->map.things[thing].x -= world_1[0] - world_2[0];
          game->map.things[thing].y -= world_1[1] - world_2[1];
          assign_thing_sector(&game->map, &game->map.things[thing]);
        } else {
          editor->camera[0] += world_1[0] - world_2[0];
          editor->camera[1] += world_1[1] - world_2[1];
        }
        editor->cursor[0] = LOWORD(wparam);
        editor->cursor[1] = HIWORD(wparam);
      } else {
        editor->cursor[0] = LOWORD(wparam);
        editor->cursor[1] = HIWORD(wparam);
        vec2 world_1;
        mat4 mvp = get_editor_mvp(editor);
        get_mouse_position(win, editor->cursor, mvp, world_1);
        editor->sn.x = world_1[0];
        editor->sn.y = world_1[1];
        snap_mouse_position(editor, world_1, &editor->sn);
        if (editor->sel_mode == EditModeSelect) {
          hover_sector(&game, &editor->hover, world_1);
          hover_line(game, &editor->hover, world_1);
          hover_vertex(game, &editor->hover, world_1);
          hover_thing(game, &editor->hover, world_1);
        } else if (editor->sel_mode == EditModeThings) {
          hover_thing(game, &editor->hover, world_1);
        } else if (editor->sel_mode == EditModeSectors) {
          hover_sector(&game, &editor->hover, world_1);
        } else if (editor->sel_mode == EditModeLines || editor->sel_mode == EditModeDoor) {
          hover_line(game, &editor->hover, world_1);
        } else if (editor->sel_mode == EditModeVertices) {
          if (editor->dragging) {
            editor->hover = editor->selected;
          } else {
            hover_line(game, &editor->hover, world_1);
            hover_vertex(game, &editor->hover, world_1);
          }
        }
      }
      invalidate_window(win);
      invalidate_window(g_inspector);
      return true;
    case evMouseLeave:
      if (!editor->dragging) editor->hover.type = ObjTypeNone;
      invalidate_window(win);
      invalidate_window(g_inspector);
      return true;
    case evWheel: {
      mat4 mvp = get_editor_mvp(editor);
      vec2 world_before, world_after;
      get_mouse_position(win, editor->cursor, mvp, world_before);
      editor->scale *= MAX(1.f - (int16_t)HIWORD((uintptr_t)lparam) / 50.f, 0.1f);
      mvp = get_editor_mvp(editor);
      get_mouse_position(win, editor->cursor, mvp, world_after);
      editor->camera[0] += world_before[0] - world_after[0];
      editor->camera[1] += world_before[1] - world_after[1];
      invalidate_window(win);
      return true;
    }
    case evLeftButtonUp:
      if (editor->move_camera == 2) {
        editor->move_camera = 1;
      } else if (editor->sel_mode == EditModeSelect) {
        memcpy(&editor->selected, &editor->hover, sizeof(editor_selection_t));
        update_inspector(editor, editor->selected.type);
        invalidate_window(g_inspector);
      } else if (editor->move_thing) {
        editor->move_thing = false;
        set_capture(NULL);
        edit_commit(game, 0);
        invalidate_window(win);
      } else if (editor->drawing_room) {
        set_capture(NULL);
        finish_room(win, game);
        invalidate_window(win);
        invalidate_window(g_inspector);
      }
      return true;
    case evLeftButtonDown:
      if (!editor->move_camera && !editor->move_thing && !editor->dragging) {
        // A click or tap need not be preceded by a pointer move.
        if (editor->cursor[0] != (int16_t)LOWORD(wparam) ||
            editor->cursor[1] != (int16_t)HIWORD(wparam))
          send_message(win, evMouseMove, wparam, lparam);
      }
      if (editor->move_camera > 0) {
        editor->move_camera = 2;
        return true;
      } else switch (editor->sel_mode) {
        case EditModeRoom:
          editor->room_start = editor->sn;
          editor->drawing_room = true;
          set_capture(win);
          break;
        case EditModeDoor:
          if (has_selection(editor->hover, ObjTypeLine)) {
            vec2 world;
            get_mouse_position(win, editor->cursor, get_editor_mvp(editor), world);
            place_door(win, game, editor->hover.index, world);
            invalidate_window(win);
            invalidate_window(g_inspector);
          }
          break;
        case EditModeVertices: {
          bool added_vertex = false;
          edit_begin(game);
          if (editor->dragging) {
            editor->dragging = false;
            editor->hover.index = UINT16_MAX;
          } else if (point_exists(editor->sn, &game->map, &point)) {
            editor->hover.index = point;
            editor->hover.type = ObjTypePoint;
          } else if (has_selection(editor->hover, ObjTypeLine)) {
            editor->hover.index = split_linedef(&game->map, editor->hover.index, editor->sn.x, editor->sn.y);
            editor->hover.type = ObjTypePoint;
          } else {
            editor->hover.index = add_vertex(&game->map, editor->sn);
            editor->hover.type = ObjTypePoint;
            added_vertex = editor->hover.index != UINT16_MAX;
          }
          if (has_selection(editor->hover, ObjTypePoint)) {
            if (editor->drawing && has_selection(editor->selected, ObjTypePoint)) {
              bool closed;
              if (!draw_room_edge(&game->map, editor->selected.index, editor->hover.index, &closed)) {
                if (added_vertex) {
                  game->map.num_vertices--;
                  editor->hover.index = UINT16_MAX;
                }
                edit_commit(game, 0);
                invalidate_window(win);
                invalidate_window(g_inspector);
                return true;
              }
              editor->drawing = !closed;
            } else {
              editor->drawing = true;
            }
            editor->selected = editor->hover;
          }
          edit_commit(game, 0);
          invalidate_window(win);
          invalidate_window(g_inspector);
          break;
        }
        case EditModeThings:
          editor->selected.index = editor->hover.index;
          editor->selected.type = editor->hover.type;
          if (!has_selection(editor->hover, ObjTypeThing)) {
            if (!editor->selected_thing_type) return true;
            int16_t cursor[2] = { LOWORD(wparam), HIWORD(wparam) };
            vec2 world;
            mat4 mvp = get_editor_mvp(editor);
            get_mouse_position(win, cursor, mvp, world);
            edit_begin(game);
            uint16_t index = add_thing(&game->map, (mapthing_t){
              .x = world[0],
              .y = world[1],
              .type = editor->selected_thing_type,
#ifdef DOOM_ED_LUA
              .angle = editor->placing_resident ?
                (int)roundf(atan2f(game->player.y - world[1], game->player.x - world[0]) *
                            180.0f / (float)M_PI + 360) % 360 : 0,
#endif
              .options = game->map.format == MAP_FORMAT_HEXEN ? 0x7e7 : 7,
            });
            if (index < game->map.num_things) {
              editor->selected.type = ObjTypeThing;
              editor->selected.index = index;
              assign_thing_sector(&game->map, &game->map.things[index]);
            }
            edit_commit(game, 0);
          } else {
            edit_begin(game);
            editor->move_thing = 1;
            set_capture(win);
          }
          invalidate_window(win);
          invalidate_window(g_inspector);
          break;
        case EditModeSectors:
          editor->selected.index = editor->hover.index;
          editor->selected.type = editor->hover.type;
          invalidate_window(win);
          break;
        case EditModeLines:
          editor->selected.index = editor->hover.index;
          editor->selected.type = editor->hover.type;
          invalidate_window(win);
          break;
      }
      return true;
    case evRightButtonDown:
      switch (editor->sel_mode) {
        case EditModeVertices:
          if (editor->drawing) {
            // Cancel current drawing
            editor->drawing = false;
            editor->num_draw_points = 0;
          } else if (has_selection(editor->hover, ObjTypeLine)) {
            edit_begin(game);
            editor->hover.index = split_linedef(&game->map, editor->hover.index, editor->sn.x, editor->sn.y);
            edit_commit(game, 0);
            editor->hover.type = ObjTypePoint;
          } else if (point_exists(editor->sn, &game->map, &point)) {
            editor->hover.index = point;
            editor->hover.type = ObjTypePoint;
            editor->selected = editor->hover;
            editor->dragging = true;
          }
          invalidate_window(win);
          invalidate_window(g_inspector);
          break;
      }
      return true;
    case evRightButtonUp:
      switch (editor->sel_mode) {
        case EditModeVertices:
          if (editor->dragging && has_selection(editor->hover, ObjTypePoint)) {
            editor->dragging = false;
            edit_begin(game);
            game->map.vertices[editor->hover.index] = editor->sn;
            edit_commit(game, 0);
            
            // Rebuild vertex buffers (which will also recompute bboxes)
            build_wall_vertex_buffer(&game->map);
            build_floor_vertex_buffer(&game->map);
            invalidate_window(win);
            invalidate_window(g_inspector);
          }
          return true;
      }
      return true;
    case evKillFocus:
      editor_reset_input(game);
      return true;
    case evKeyDown:
      if (ui_get_mod_state() & (AX_MOD_CTRL | AX_MOD_CMD)) {
        if (wparam == AX_KEY_S) {
          save_world_dialog(win, (ui_get_mod_state() & AX_MOD_SHIFT) != 0);
          return true;
        }
        if (wparam == AX_KEY_O) { open_world_dialog(win); return true; }
        if (wparam == AX_KEY_N) { new_map(); return true; }
      }
      if (editor_shortcut(game, wparam)) return true;
      switch (wparam) {
        case AX_KEY_W:
        case AX_KEY_UPARROW:
          // forward_move = 1;
          editor->camera[1] += ED_SCROLL;
          invalidate_window(win);
          return true;
        case AX_KEY_S:
        case AX_KEY_DOWNARROW:
          // forward_move = -1;
          editor->camera[1] -= ED_SCROLL;
          invalidate_window(win);
          return true;
        case AX_KEY_D:
        case AX_KEY_RIGHTARROW:
          // strafe_move = 1;
          editor->camera[0] += ED_SCROLL;
          invalidate_window(win);
          return true;
        case AX_KEY_A:
        case AX_KEY_LEFTARROW:
          editor->camera[0] -= ED_SCROLL;
          // strafe_move = -1;
          invalidate_window(win);
          return true;
        case AX_KEY_ESCAPE:
          if (editor->drawing) {
            // Cancel current drawing
            editor->drawing = false;
            editor->num_draw_points = 0;
          }
          if (editor->drawing_room) {
            editor->drawing_room = false;
            set_capture(NULL);
          }
          invalidate_window(win);
          return true;
        case AX_KEY_DEL:
        case AX_KEY_BACKSPACE:
          editor_command(game, CommandDelete);
          return true;
        case AX_KEY_G:
          // Toggle grid size (8, 16, 32, 64, 128)
          editor->grid_size *= 2;
          if (editor->grid_size > 128) editor->grid_size = 8;
          invalidate_window(win);
          return true;
        case AX_KEY_SPACE: {
          mat4 mvp = get_editor_mvp(editor);
          vec2 world;
          get_mouse_position(win, editor->cursor, mvp, world);
          game->player.x = world[0];
          game->player.y = world[1];
          invalidate_window(win);
          return true;
        }
        case AX_KEY_CTRL:
          // Hold Ctrl to enable camera pan mode (replaces former Command/Super key;
          // platform API has no AX_KEY_CMD key code — CMD is modifier-only)
          editor->move_camera = 1;
          return true;
        case AX_KEY_TAB:
          editor_reset_input(game);
          start_preview(game);
          return true;
      }
      break;
    case evKeyUp:
      if (wparam == AX_KEY_CTRL) {
        editor->move_camera = 0;
      }
      return false;
  }
  return false;
}
