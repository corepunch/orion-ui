#include <editor/editor.h>
#include <apps/doom-ed/inspectors.h>

maplinedef_t *selected_line(game_t *game) {
  if (!game) {
    return NULL;
  } else if (has_selection(game->state.hover, ObjTypeLine)) {
    return &game->map.linedefs[game->state.hover.index];
  } else if (has_selection(game->state.selected, ObjTypeLine)) {
    return &game->map.linedefs[game->state.selected.index];
  } else {
    return NULL;
  }
}

result_t win_line(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  editor_state_t *editor = get_editor();
  maplinedef_t *line = selected_line(g_game);
  switch (msg) {
    case evCreate:
      win->userdata = lparam;
      create_inspector_form(win, &inspectors_line_form);
      return true;
    case evPaint:
      if (line) {
        inspector_field(win, ID_LINE_IDENT, "%td", line - g_game->map.linedefs);
        inspector_field(win, ID_LINE_TYPE, "%d", line->special);
        inspector_field(win, ID_LINE_VERTICES, "%d – %d", line->start, line->end);
        if (g_game->map.format == MAP_FORMAT_DOOM)
          inspector_field(win, ID_LINE_ARGUMENTS, "Tag %u", line->tag);
        else inspector_field(win, ID_LINE_ARGUMENTS, "%d, %d, %d, %d, %d",
                        line->args[0], line->args[1], line->args[2], line->args[3], line->args[4]);
        if (line->sidenum[0] != 0xFFFF && g_game) {
          mapsidedef_t *front = &g_game->map.sidedefs[line->sidenum[0]];
          inspector_field(win, ID_LINE_FRONT_X, "%d", front->textureoffset);
          inspector_field(win, ID_LINE_FRONT_Y, "%d", front->rowoffset);
          inspector_field(win, ID_LINE_FRONT_TOP, "%.*s", (int)sizeof(front->toptexture), front->toptexture);
          inspector_field(win, ID_LINE_FRONT_MID, "%.*s", (int)sizeof(front->midtexture), front->midtexture);
          inspector_field(win, ID_LINE_FRONT_BTM, "%.*s", (int)sizeof(front->bottomtexture), front->bottomtexture);
        } else {
          inspector_field(win, ID_LINE_FRONT_X, "%s", "");
          inspector_field(win, ID_LINE_FRONT_Y, "%s", "");
          inspector_field(win, ID_LINE_FRONT_TOP, "%s", "");
          inspector_field(win, ID_LINE_FRONT_MID, "%s", "");
          inspector_field(win, ID_LINE_FRONT_BTM, "%s", "");
        }
        if (line->sidenum[1] != 0xFFFF && g_game) {
          mapsidedef_t *back = &g_game->map.sidedefs[line->sidenum[1]];
          inspector_field(win, ID_LINE_BACK_X, "%d", back->textureoffset);
          inspector_field(win, ID_LINE_BACK_Y, "%d", back->rowoffset);
          inspector_field(win, ID_LINE_BACK_TOP, "%.*s", (int)sizeof(back->toptexture), back->toptexture);
          inspector_field(win, ID_LINE_BACK_MID, "%.*s", (int)sizeof(back->midtexture), back->midtexture);
          inspector_field(win, ID_LINE_BACK_BTM, "%.*s", (int)sizeof(back->bottomtexture), back->bottomtexture);
        } else {
          inspector_field(win, ID_LINE_BACK_X, "%s", "");
          inspector_field(win, ID_LINE_BACK_Y, "%s", "");
          inspector_field(win, ID_LINE_BACK_TOP, "%s", "");
          inspector_field(win, ID_LINE_BACK_MID, "%s", "");
          inspector_field(win, ID_LINE_BACK_BTM, "%s", "");
        }
      }
      return false;
    case evCommand:
      if (inspector_mode_command(win, wparam)) return true;
      if (line) {
        edit_begin(g_game);
#define SET_OFFSET(ID, SIDE, OFFSET) \
        if (wparam == MAKEDWORD(ID, edUpdate) && line->sidenum[SIDE] != 0xFFFF && g_game) { \
          mapsidedef_t *side = &g_game->map.sidedefs[line->sidenum[SIDE]]; \
          side->OFFSET = atoi(((window_t *)lparam)->title); \
          build_wall_vertex_buffer(&g_game->map); \
          build_floor_vertex_buffer(&g_game->map); \
          invalidate_window(editor->window); \
        }
        SET_OFFSET(ID_LINE_FRONT_X, 0, textureoffset);
        SET_OFFSET(ID_LINE_FRONT_Y, 0, rowoffset);
        SET_OFFSET(ID_LINE_BACK_X, 1, textureoffset);
        SET_OFFSET(ID_LINE_BACK_Y, 1, rowoffset);
        edit_commit(g_game, 0);
      }
      return true;
  }
  return win_dummy(win, msg, wparam, lparam);
}
