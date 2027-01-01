#include <editor/editor.h>
#include <apps/doom-ed/inspectors.h>

mapsector_t *selected_sector(game_t *game) {
  if (!game) {
    return NULL;
  } else if (has_selection(game->state.hover, ObjTypeSector)) {
    return &game->map.sectors[game->state.hover.index];
  } else if (has_selection(game->state.selected, ObjTypeSector)) {
    return &game->map.sectors[game->state.selected.index];
  } else {
    return NULL;
  }
}

result_t win_sector(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  editor_state_t *editor = get_editor();
  mapsector_t *sector = selected_sector(g_game);
  switch (msg) {
    case evCreate:
      win->userdata = lparam;
      create_inspector_form(win, &inspectors_sector_form);
      return true;
    case evPaint:
      if (sector) {
        inspector_field(win, ID_SECTOR_IDENT, "%td", sector - g_game->map.sectors);
        inspector_field(win, ID_SECTOR_LIGHT_LEVEL, "%d", sector->lightlevel);
        inspector_field(win, ID_SECTOR_FLOOR_HEIGHT, "%d", sector->floorheight);
        inspector_field(win, ID_SECTOR_FLOOR_IMAGE, "%.*s", (int)sizeof(sector->floorpic), sector->floorpic);
        inspector_field(win, ID_SECTOR_CEILING_HEIGHT, "%d", sector->ceilingheight);
        inspector_field(win, ID_SECTOR_CEILING_IMAGE, "%.*s", (int)sizeof(sector->ceilingpic), sector->ceilingpic);
      }
      return false;
    case evCommand:
      if (inspector_mode_command(win, wparam)) return true;
      if (sector) {
        edit_begin(g_game);
        switch (wparam) {
          case MAKEDWORD(ID_SECTOR_LIGHT_LEVEL, edUpdate):
            sector->lightlevel = atoi(((window_t *)lparam)->title);
            break;
          case MAKEDWORD(ID_SECTOR_FLOOR_HEIGHT, edUpdate):
            sector->floorheight = atoi(((window_t *)lparam)->title);
            break;
          case MAKEDWORD(ID_SECTOR_CEILING_HEIGHT, edUpdate):
            sector->ceilingheight = atoi(((window_t *)lparam)->title);
            break;
          default:
            edit_commit(g_game, 0);
            return false;
        }
        edit_commit(g_game, 0);
        build_wall_vertex_buffer(&g_game->map);
        build_floor_vertex_buffer(&g_game->map);
        invalidate_window(editor->window);
      }
      return true;
  }
  return win_dummy(win, msg, wparam, lparam);
}
