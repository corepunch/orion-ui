//
//  editor.h
//  mapview
//
//  Created by Igor Chernakov on 28.04.25.
//

#ifndef __EDITOR_H__
#define __EDITOR_H__

#include <mapview/map.h>

#define ED_SCROLL 16

void init_editor(editor_state_t *editor);
void set_editor_camera(editor_state_t *editor, int16_t x, int16_t y);
mat4 get_editor_mvp(editor_state_t const *editor);
void draw_editor(window_t *win, map_data_t const *map, editor_state_t const *editor, player_t const *player);
void handle_editor_input(map_data_t *map, editor_state_t *editor, player_t *player, float delta_time);
void finish_sector(map_data_t *map, editor_state_t *editor);
bool point_exists(mapvertex_t point, map_data_t *map, int *index);
int split_linedef(map_data_t *map, int linedef_id, float x, float y);
editor_state_t *get_editor(void);

result_t win_dummy(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
void inspector_field(window_t *win, uint32_t id, const char *format, ...);
void sync_inspector_mode(int mode);
void activate_map(game_t *game);
bool show_world(game_t *game, const char *title);
void destroy_world(game_t *game);
bool open_world(const char *path, char *error, size_t cap);
void save_world_dialog(window_t *owner, bool save_as);
void open_world_dialog(window_t *owner);
void start_preview(game_t *game);
result_t win_game(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
void set_selection_mode(editor_state_t *editor, int mode);
window_t *create_inspector(hinstance_t instance, int x, int y);
void create_inspector_form(window_t *win, const form_def_t *form);
bool inspector_mode_command(window_t *win, uint32_t command);

window_t *create_thing_palette(hinstance_t instance, int x, int y, int height);
uint16_t select_thing_type(window_t *owner, char group);
const char *select_thing_catalog(void);
const char *thing_catalog_name(void);
const char *thing_sprite_name(uint16_t type);

result_t win_sprite(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);

/**
 * Calculate the closest point on a line segment to a given point
 *
 * @param point_x X coordinate of point
 * @param point_y Y coordinate of point
 * @param line_x1 X coordinate of line start
 * @param line_y1 Y coordinate of line start
 * @param line_x2 X coordinate of line end
 * @param line_y2 Y coordinate of line end
 * @param closest_x Pointer to store closest point X coordinate
 * @param closest_y Pointer to store closest point Y coordinate
 * @param t_param Pointer to store parametric value (0-1) along line
 * @return Distance squared from point to line
 */
float closest_point_on_line(float point_x, float point_y,
                            float line_x1, float line_y1,
                            float line_x2, float line_y2,
                            float *closest_x, float *closest_y,
                            float *t_param);


uint16_t add_thing(map_data_t *map, mapthing_t thing);
uint16_t add_vertex(map_data_t *map, mapvertex_t vertex);
bool draw_room_edge(map_data_t *map, uint16_t start, uint16_t end, bool *closed);

#endif
