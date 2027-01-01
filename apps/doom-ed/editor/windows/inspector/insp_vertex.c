#include <editor/editor.h>
#include <apps/doom-ed/inspectors.h>

mapvertex_t *selected_vertex(game_t *game) {
  if (!game) {
    return NULL;
  } else if (has_selection(game->state.hover, ObjTypePoint)) {
    return &game->map.vertices[game->state.hover.index];
  } else if (has_selection(game->state.selected, ObjTypePoint)) {
    return &game->map.vertices[game->state.selected.index];
  } else {
    return NULL;
  }
}

result_t win_vertex(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  editor_state_t *editor = get_editor();
  mapvertex_t *point = selected_vertex(g_game);
  switch (msg) {
    case evCreate:
      win->userdata = lparam;
      create_inspector_form(win, &inspectors_vertex_form);
      return true;
    case evPaint:
      if (point) {
        inspector_field(win, ID_VERTEX_ID, "%td", point - g_game->map.vertices);
        inspector_field(win, ID_VERTEX_POS_X, "%d", point->x);
        inspector_field(win, ID_VERTEX_POS_Y, "%d", point->y);
      }
      return false;
    case evCommand:
      if (inspector_mode_command(win, wparam)) return true;
      if (point) {
        edit_begin(g_game);
        if (wparam == MAKEDWORD(ID_VERTEX_POS_X, edUpdate)) {
          point->x = atoi(((window_t *)lparam)->title);
          build_wall_vertex_buffer(&g_game->map);
          build_floor_vertex_buffer(&g_game->map);
          invalidate_window(editor->window);
        }
        if (wparam == MAKEDWORD(ID_VERTEX_POS_Y, edUpdate)) {
          point->y = atoi(((window_t *)lparam)->title);
          build_wall_vertex_buffer(&g_game->map);
          build_floor_vertex_buffer(&g_game->map);
          invalidate_window(editor->window);
        }
        edit_commit(g_game, 0);
      }
      return true;
  }
  return false;
}
