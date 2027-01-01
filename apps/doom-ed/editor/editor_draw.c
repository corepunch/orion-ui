#include <mapview/gl_compat.h>
#include <math.h>

#include <editor/editor.h>
#include <mapview/sprites.h>

// Globals
extern GLuint ui_prog;
extern GLuint white_tex, no_tex;
extern unsigned frame;

#define COLOR_HOVER 0xff00ffff
#define COLOR_SELECTED 0xffffff00
#define COLOR_SELECTED_HOVER 0xffffffff

void init_editor(editor_state_t *editor) {
  editor->grid_size = 32;
  editor->drawing = false;
  editor->num_draw_points = 0;
  editor->scale = 1;
  
  // Create VAO and VBO for editor rendering
  R_GpuGenVertexArrays(1, &editor->vao);
  R_GpuGenBuffers(1, &editor->vbo);
  
  R_GpuBindVertexArray(editor->vao);
  R_GpuBindBuffer(GL_ARRAY_BUFFER, editor->vbo);
  R_GpuEnableVertexAttribArray(0);
  R_GpuVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(vec2), 0);
  R_GpuBindVertexArray(0);
  R_GpuBindBuffer(GL_ARRAY_BUFFER, 0);
}

void set_editor_camera(editor_state_t *editor, int16_t x, int16_t y) {
  editor->camera[0] = x;
  editor->camera[1] = y;
}

// The map stays in the wall and floor VBOs. Only transient overlays are streamed.
typedef struct {
  vec2 points[256];
  unsigned count;
} overlay_t;

static void bind_overlay(const editor_state_t *editor) {
  R_GpuUseProgram(ui_prog);
  R_GpuBindVertexArray(editor->vao);
  R_GpuBindBuffer(GL_ARRAY_BUFFER, editor->vbo);
  R_GpuBindTexture(GL_TEXTURE_2D, white_tex);
  R_GpuUniform2f(ui_prog_tex0_size, 1, 1);
  // The unlit shader multiplies by (1 - vertex color), including alpha.
  R_GpuVertexAttrib4f(3, 0, 0, 0, 0);
  R_GpuDisable(GL_DEPTH_TEST);
}

static void flush_lines(overlay_t *batch) {
  if (!batch->count) return;
  R_GpuBufferData(GL_ARRAY_BUFFER, batch->count * sizeof(vec2), batch->points, GL_STREAM_DRAW);
  R_GpuDrawArrays(GL_LINES, 0, batch->count);
  batch->count = 0;
}

static void segment(overlay_t *batch, float x, float y, float u, float v) {
  if (batch->count == ARRAY_LEN(batch->points)) flush_lines(batch);
  batch->points[batch->count][0] = x;
  batch->points[batch->count++][1] = y;
  batch->points[batch->count][0] = u;
  batch->points[batch->count++][1] = v;
}

static void draw_grid(overlay_t *batch, const editor_state_t *editor) {
  if (editor->grid_size <= 0 || editor->scale <= 0) return;
  float step = editor->grid_size;
  while (step < 20 * editor->scale) step *= 2;
  float w = editor->window->frame.w * editor->scale;
  float h = editor->window->frame.h * editor->scale;
  float left = editor->camera[0] - w, bottom = editor->camera[1] - h;
  float right = left + 2 * w, top = bottom + 2 * h;
  R_GpuUniform4f(ui_prog_color, .24f, .25f, .27f, 1);
  float x = ceilf(left / step) * step, y = ceilf(bottom / step) * step;
  for (int i = 0; i <= 2 * w / step; i++)
    segment(batch, x + i * step, bottom, x + i * step, top);
  for (int i = 0; i <= 2 * h / step; i++)
    segment(batch, left, y + i * step, right, y + i * step);
  flush_lines(batch);
}

static void draw_floors_editor(const editor_state_t *editor, const map_data_t *map) {
  float w = editor->window->frame.w * editor->scale;
  float h = editor->window->frame.h * editor->scale;
  float x = editor->camera[0], y = editor->camera[1];
  const mapside_texture_t *bound = NULL;
  bool first = true;
  R_GpuUniform4f(ui_prog_color, 1, 1, 1, 1);
  R_GpuBindVertexArray(map->floors.vao);
  for (int i = 0; i < map->floors.num_sectors; i++) {
    const mapsector2_t *cell = &map->floors.sectors[i];
    if (!cell->floor.vertex_count || cell->bbox[BOXRIGHT] < x - w ||
        cell->bbox[BOXLEFT] > x + w || cell->bbox[BOXTOP] < y - h ||
        cell->bbox[BOXBOTTOM] > y + h) continue;
    if (first || bound != cell->floor.texture) {
      first = false;
      bound = cell->floor.texture;
      R_GpuBindTexture(GL_TEXTURE_2D, bound ? bound->texture : no_tex);
      R_GpuUniform2f(ui_prog_tex0_size, bound ? bound->width : 64, bound ? bound->height : 64);
    }
    R_GpuDrawArrays(GL_TRIANGLES, cell->floor.vertex_start, cell->floor.vertex_count);
  }
}

static void draw_walls_editor(const map_data_t *map) {
  if (!map->walls.num_vertices) return;
  R_GpuBindTexture(GL_TEXTURE_2D, white_tex);
  R_GpuUniform2f(ui_prog_tex0_size, 1, 1);
  R_GpuUniform4f(ui_prog_color, 1, 1, 1, 1);
  R_GpuBindVertexArray(map->walls.vao);
  R_GpuDrawArrays(GL_LINES, 0, map->walls.num_vertices);
  // Every wall or unfinished stroke already contains both endpoints.
  R_GpuPointSize(3);
  R_GpuDrawArrays(GL_POINTS, 0, map->walls.num_vertices);
  R_GpuPointSize(1);
}

mat4 get_editor_mvp(editor_state_t const *editor) {
  float w = editor->window->frame.w * editor->scale;
  float h = editor->window->frame.h * editor->scale;
  mat4 proj = mat4_ortho(-w, w, -h, h, -1000, 1000);
  mat4 view = mat4_translate(v3(-editor->camera[0], -editor->camera[1], 0.0f));
  return mat4_mul(proj, view);
}

static void outline_line(overlay_t *batch, const map_data_t *map, int i) {
  if (i < 0 || i >= map->num_linedefs) return;
  mapvertex_t a = map->vertices[map->linedefs[i].start];
  mapvertex_t b = map->vertices[map->linedefs[i].end];
  segment(batch, a.x, a.y, b.x, b.y);
}

static void outline_box(overlay_t *batch, float x, float y, float w, float h) {
  segment(batch, x - w, y - h, x + w, y - h);
  segment(batch, x + w, y - h, x + w, y + h);
  segment(batch, x + w, y + h, x - w, y + h);
  segment(batch, x - w, y + h, x - w, y - h);
}

static void draw_player_icon(overlay_t *batch, const player_t *player) {
  R_GpuUniform4f(ui_prog_color, 1, 1, 0, 1);
  float angle_rad = radians_from_degrees(player->angle);
  float shaft_length = 20.0f;
  float head_length = 20.0f;
  float head_angle = radians_from_degrees(30); // 30 degrees for arrowhead lines
  
  float dx = -shaft_length * cosf(angle_rad);
  float dy =  shaft_length * sinf(angle_rad);
  
  float tip_x = player->x + dx;
  float tip_y = player->y + dy;
  
  // Arrowhead lines
  float left_dx = head_length * cosf(angle_rad + head_angle);
  float left_dy = -head_length * sinf(angle_rad + head_angle);
  float right_dx = head_length * cosf(angle_rad - head_angle);
  float right_dy = -head_length * sinf(angle_rad - head_angle);
  
  segment(batch, player->x - dx, player->y - dy, tip_x, tip_y);
  segment(batch, tip_x, tip_y, tip_x + left_dx, tip_y + left_dy);
  segment(batch, tip_x, tip_y, tip_x + right_dx, tip_y + right_dy);
  flush_lines(batch);
}

static viewdef_t setup_matrix(mat4 mvp, const player_t *player) {
  extern GLuint world_prog;
  R_GpuUseProgram(world_prog);
  R_GpuUniformMatrix4fv(world_prog_mvp, 1, GL_FALSE, mvp.m);
  R_GpuUniform3f(world_prog_viewPos, 0,0,-10001);//player->x, player->y, player->z);
  
  viewdef_t viewdef = {.frame=frame++};
  viewdef.mvp = mvp;
  viewdef.viewpos = v3(player->x, player->y, -100000);
  mat4_frustum_planes(mvp, viewdef.frustum);
  
  // Set up rendering
  R_GpuUseProgram(ui_prog);
  R_GpuUniformMatrix4fv(ui_prog_mvp, 1, GL_FALSE, mvp.m);
  
  R_GpuDisable(GL_DEPTH_TEST);
  
  return viewdef;
}

static void draw_selection(overlay_t *batch, const editor_selection_t *selected,
                           const map_data_t *map, uint32_t color) {
  int index = selected->index;
  if (index < 0 || selected->type == ObjTypeNone) return;
  const uint8_t *c = (const uint8_t *)&color;
  R_GpuUniform4f(ui_prog_color, c[0]/255.f, c[1]/255.f, c[2]/255.f, 1);
  switch (selected->type) {
    case ObjTypeLine:
      outline_line(batch, map, index);
      break;
    case ObjTypeSector: {
      if (index >= map->floors.num_sectors) return;
      const mapsector2_t *cell = &map->floors.sectors[index];
      for (uint32_t j = 0; j < cell->line_count; j++)
        outline_line(batch, map, map->floors.lines[cell->first_line + j]);
      break;
    }
    case ObjTypeThing: {
      if (index >= map->num_things) return;
      const mapthing_t *thing = &map->things[index];
      const sprite_t *sprite = get_thing_sprite_name(thing->type, 0);
      if (sprite) outline_box(batch, thing->x, thing->y, sprite->width/2, sprite->height/2);
      break;
    }
    case ObjTypePoint: {
      if (index >= map->num_vertices) return;
      mapvertex_t v = map->vertices[index];
      outline_box(batch, v.x, v.y, 8, 8);
      break;
    }
    default: break;
  }
  flush_lines(batch);
}

void draw_editor(window_t *win, const map_data_t *map,
                 const editor_state_t *editor, const player_t *player) {
  (void)win;
  overlay_t batch;
  batch.count = 0;
  viewdef_t viewdef = setup_matrix(get_editor_mvp(editor), player);
  if (!map->num_sectors || editor->sel_mode == EditModeVertices || editor->sel_mode == EditModeRoom) {
    bind_overlay(editor);
    draw_grid(&batch, editor);
  }
  draw_floors_editor(editor, map);
  draw_walls_editor(map);
  void draw_things(map_data_t const *map, viewdef_t const *viewdef, bool rotate);
  draw_things(map, &viewdef, false);
  bind_overlay(editor);
  bool same = editor->hover.type == editor->selected.type && editor->hover.index == editor->selected.index;
  if (!same) draw_selection(&batch, &editor->selected, map, COLOR_SELECTED);
  draw_selection(&batch, &editor->hover, map, same ? COLOR_SELECTED_HOVER : COLOR_HOVER);
  if (editor->sel_mode == EditModeVertices) {
    float x = editor->sn.x, y = editor->sn.y, size = 14 * editor->scale;
    R_GpuUniform4f(ui_prog_color, 0, 1, 0, 1);
    segment(&batch, x - size, y, x + size, y);
    segment(&batch, x, y - size, x, y + size);
    if ((editor->dragging || editor->drawing) && has_selection(editor->selected, ObjTypePoint) &&
        editor->selected.index < map->num_vertices) {
      mapvertex_t v = map->vertices[editor->selected.index];
      segment(&batch, v.x, v.y, x, y);
    }
    flush_lines(&batch);
  }
  if (editor->sel_mode == EditModeRoom) {
    mapvertex_t a = editor->drawing_room ? editor->room_start : editor->sn, b = editor->sn;
    float size = 14 * editor->scale;
    R_GpuUniform4f(ui_prog_color, 0, 1, 0, 1);
    if (editor->drawing_room)
      outline_box(&batch, (a.x + b.x) / 2.0f, (a.y + b.y) / 2.0f, (b.x - a.x) / 2.0f, (b.y - a.y) / 2.0f);
    segment(&batch, b.x - size, b.y, b.x + size, b.y);
    segment(&batch, b.x, b.y - size, b.x, b.y + size);
    flush_lines(&batch);
  }
  draw_player_icon(&batch, player);
}

void draw_overview(window_t *win, const game_t *game) {
  editor_state_t editor = game->state;
  editor.window = win;
  editor.scale = 4;
  editor.sel_mode = EditModeSelect;
  editor.selected = editor.hover = (editor_selection_t){0};
  editor.camera[0] = game->player.x;
  editor.camera[1] = game->player.y;
  draw_editor(win, &game->map, &editor, &game->player);
}

typedef struct {
  vec3 points[256], eye;
  int count;
} outline_t;

static void flush_outline(outline_t *o) {
  if (o->count) {
    R_GpuBufferData(GL_ARRAY_BUFFER, o->count * sizeof(vec3), o->points, GL_STREAM_DRAW);
    R_GpuDrawArrays(GL_LINES, 0, o->count);
  }
  o->count = 0;
}

static void edge(outline_t *o, vec3 a, vec3 b) {
  if (o->count == ARRAY_LEN(o->points)) flush_outline(o);
  // A little nearer than the surface itself, so that it does not hide the line.
  o->points[o->count++] = vadd(o->eye, vscale(vsub(a, o->eye), .995f));
  o->points[o->count++] = vadd(o->eye, vscale(vsub(b, o->eye), .995f));
}

static void upright(outline_t *o, float x, float y, float u, float v, float low, float high) {
  edge(o, v3(x, y, low), v3(u, v, low));
  edge(o, v3(u, v, low), v3(u, v, high));
  edge(o, v3(u, v, high), v3(x, y, high));
  edge(o, v3(x, y, high), v3(x, y, low));
}

void draw_aim(const game_t *game, const mat4 *mvp) {
  const map_data_t *map = &game->map;
  const aim_t *aim = &game->aim;
  const player_t *p = &game->player;
  outline_t o;
  o.eye = v3(p->x, p->y, p->z);
  o.count = 0;
  bind_overlay(&game->state);
  R_GpuUniformMatrix4fv(ui_prog_mvp, 1, GL_FALSE, mvp->m);
  R_GpuVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(vec3), 0);
  R_GpuUniform4f(ui_prog_color, 1, .85f, .2f, 1);
  R_GpuEnable(GL_DEPTH_TEST);
  int index = aim->surface & ~PIXEL_MASK;
  if (aim->thing >= 0 && aim->thing < map->num_things) {
    const mapthing_t *thing = &map->things[aim->thing];
    float width, low, high, dx = p->x - thing->x, dy = p->y - thing->y, d = MAX(1, hypotf(dx, dy));
    if (thing_picture(map, thing, &width, &low, &high)) {
      float ox = -dy / d * width / 2, oy = dx / d * width / 2;
      upright(&o, thing->x - ox, thing->y - oy, thing->x + ox, thing->y + oy, low, high);
    }
  } else if (aim->line >= 0 && aim->line < map->num_linedefs) {
    mapvertex_t a = map->vertices[map->linedefs[aim->line].start], b = map->vertices[map->linedefs[aim->line].end];
    upright(&o, a.x, a.y, b.x, b.y, aim->low, aim->high);
  } else if (aim->surface != PIXEL_NONE && index < map->floors.num_sectors) {
    const mapsector2_t *cell = &map->floors.sectors[index];
    for (uint32_t i = 0; i < cell->line_count; i++) {
      const maplinedef_t *line = &map->linedefs[map->floors.lines[cell->first_line + i]];
      mapvertex_t a = map->vertices[line->start], b = map->vertices[line->end];
      edge(&o, v3(a.x, a.y, aim->low), v3(b.x, b.y, aim->low));
    }
  }
  flush_outline(&o);
  R_GpuVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(vec2), 0);
  R_GpuDisable(GL_DEPTH_TEST);
}

#define MINIMAP_SCALE 2
#define ROTATE_MAP

mat4 minimap_matrix(player_t const *player) {
  float w = ui_get_system_metrics(kSystemMetricScreenWidth)*MINIMAP_SCALE;
  float h = ui_get_system_metrics(kSystemMetricScreenHeight)*MINIMAP_SCALE;
  mat4 proj = mat4_ortho(w, -w, h, -h, -1000, 1000);
  mat4 view = mat4_translate(v3(-player->x, -player->y, 0.0f));
#ifdef ROTATE_MAP
  // Rotate the world so the player's direction points up.
  view = mat4_mul(mat4_rot_z(player->angle + 90), view);
#endif
  return mat4_mul(proj, view);
}

void draw_minimap(map_data_t const *map,
                  editor_state_t const *editor,
                  player_t const *player) {
  
  mat4 mvp = get_editor_mvp(editor);
  
  R_GpuUseProgram(ui_prog);
  R_GpuBindTexture(GL_TEXTURE_2D, no_tex);
  R_GpuUniformMatrix4fv(ui_prog_mvp, 1, GL_FALSE, mvp.m);
  R_GpuUniform4f(ui_prog_color, 1.0f, 1.0f, 1.0f, 0.25f);
  R_GpuDisable(GL_DEPTH_TEST);
  R_GpuEnable(GL_BLEND);
  R_GpuBlendFunc(GL_SRC_ALPHA, GL_ONE);
  R_GpuBindVertexArray(map->walls.vao);
  R_GpuDrawArrays(GL_LINES, 0, map->walls.num_vertices);
  R_GpuDisable(GL_BLEND);
  
  overlay_t batch;
  batch.count = 0;
  bind_overlay(editor);
  draw_player_icon(&batch, player);
}
