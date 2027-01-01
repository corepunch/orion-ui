#include <editor/editor.h>
#include <editor/items.h>
#include <editor/resident.h>
#include <apps/doom-ed/settings.h>
#include <stdarg.h>

enum { RESULT_DELETE = 2 };

// The text the user is typing stays as it is.
static void field(window_t *win, uint32_t id, const char *format, ...) {
  window_t *item = get_window_item(win, id);
  if (!item || (item == g_ui_runtime.focused && window_has_state(item, WINDOW_STATE_EDITING))) return;
  char value[sizeof(item->title)];
  va_list args;
  va_start(args, format);
  vsnprintf(value, sizeof(value), format, args);
  va_end(args);
  if (strcmp(item->title, value)) set_window_item_text(win, id, "%s", value);
}

// Numbers apply while they are typed.
static bool number(uint32_t command, uint32_t id, const void *edit, int low, int high, int16_t *value) {
  if (command != MAKEDWORD(id, ednChange) && command != MAKEDWORD(id, edUpdate)) return false;
  *value = MAX(low, MIN(high, atoi(((const window_t *)edit)->title)));
  return true;
}

static bool picture(uint32_t command, uint32_t id, window_t *win, texname_t name) {
  item_t item;
  if (command != MAKEDWORD(id, btnClicked) || !choose_item(win, PickPicture, &item)) return false;
  memset(name, 0, sizeof(texname_t));
  memcpy(name, item.name, strlen(item.name));
  return true;
}

static void changed(window_t *win, game_t *game) {
  rebuild_map(game);
  invalidate_window(game->state.window);
  invalidate_window(win);
}

static bool finished(window_t *win, uint32_t command, uint32_t done, uint32_t delete) {
  if (command == MAKEDWORD(done, btnClicked)) end_dialog(win, 1);
  else if (command == MAKEDWORD(delete, btnClicked)) end_dialog(win, RESULT_DELETE);
  else return false;
  return true;
}

static result_t win_corner(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  game_t *game = g_game;
  mapvertex_t *point = &game->map.vertices[game->state.selected.index];
  if (msg == evPaint) {
    field(win, ID_CORNER_ID, "%u", game->state.selected.index);
    field(win, ID_CORNER_POS_X, "%d", point->x);
    field(win, ID_CORNER_POS_Y, "%d", point->y);
  }
  if (msg != evCommand) return false;
  if (finished(win, wparam, ID_CORNER_DONE, ID_CORNER_DELETE)) return true;
  if (number(wparam, ID_CORNER_POS_X, lparam, INT16_MIN, INT16_MAX, &point->x) ||
      number(wparam, ID_CORNER_POS_Y, lparam, INT16_MIN, INT16_MAX, &point->y)) changed(win, game);
  return true;
}

static result_t win_room(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  game_t *game = g_game;
  mapsector_t *room = &game->map.sectors[game->state.selected.index];
  if (msg == evPaint) {
    field(win, ID_ROOM_BRIGHTNESS, "%d", room->lightlevel);
    field(win, ID_ROOM_FLOOR_HEIGHT, "%d", room->floorheight);
    field(win, ID_ROOM_CEILING_HEIGHT, "%d", room->ceilingheight);
    field(win, ID_ROOM_FLOOR_IMAGE, "%.8s", room->floorpic);
    field(win, ID_ROOM_CEILING_IMAGE, "%.8s", room->ceilingpic);
  }
  if (msg != evCommand) return false;
  if (finished(win, wparam, ID_ROOM_DONE, ID_ROOM_DELETE)) return true;
  if (number(wparam, ID_ROOM_BRIGHTNESS, lparam, 0, 255, &room->lightlevel) ||
      number(wparam, ID_ROOM_FLOOR_HEIGHT, lparam, INT16_MIN, INT16_MAX, &room->floorheight) ||
      number(wparam, ID_ROOM_CEILING_HEIGHT, lparam, INT16_MIN, INT16_MAX, &room->ceilingheight) ||
      picture(wparam, ID_ROOM_FLOOR_IMAGE, win, room->floorpic) ||
      picture(wparam, ID_ROOM_CEILING_IMAGE, win, room->ceilingpic)) changed(win, game);
  return true;
}

static result_t win_wall(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  static const struct { uint32_t x, y, bottom, middle, top; } ids[] = {
    {ID_WALL_FRONT_X, ID_WALL_FRONT_Y, ID_WALL_FRONT_BTM, ID_WALL_FRONT_MID, ID_WALL_FRONT_TOP},
    {ID_WALL_BACK_X, ID_WALL_BACK_Y, ID_WALL_BACK_BTM, ID_WALL_BACK_MID, ID_WALL_BACK_TOP},
  };
  game_t *game = g_game;
  const maplinedef_t *line = &game->map.linedefs[game->state.selected.index];
  if (msg != evPaint && msg != evCommand && msg != evCreate) return false;
  if (msg == evPaint) {
    field(win, ID_WALL_IDENT, "%u", game->state.selected.index);
    field(win, ID_WALL_TYPE, "%d", line->special);
    field(win, ID_WALL_VERTICES, "%d – %d", line->start, line->end);
    if (game->map.format == MAP_FORMAT_DOOM) field(win, ID_WALL_ARGUMENTS, ui_tr("Tag %u"), line->tag);
    else field(win, ID_WALL_ARGUMENTS, "%d, %d, %d, %d, %d",
               line->args[0], line->args[1], line->args[2], line->args[3], line->args[4]);
  }
  if (msg == evCommand && finished(win, wparam, ID_WALL_DONE, ID_WALL_DELETE)) return true;
  for (int i = 0; i < 2; i++) {
    if (line->sidenum[i] == UINT16_MAX) {
      if (msg != evCreate) continue;
      const uint32_t controls[] = {ids[i].x, ids[i].y, ids[i].bottom, ids[i].middle, ids[i].top};
      for (size_t j = 0; j < ARRAY_LEN(controls); j++) enable_window(get_window_item(win, controls[j]), false);
      continue;
    }
    mapsidedef_t *side = &game->map.sidedefs[line->sidenum[i]];
    if (msg == evPaint) {
      field(win, ids[i].x, "%d", side->textureoffset);
      field(win, ids[i].y, "%d", side->rowoffset);
      field(win, ids[i].bottom, "%.8s", side->bottomtexture);
      field(win, ids[i].middle, "%.8s", side->midtexture);
      field(win, ids[i].top, "%.8s", side->toptexture);
    } else if (msg == evCommand &&
               (number(wparam, ids[i].x, lparam, INT16_MIN, INT16_MAX, &side->textureoffset) ||
                number(wparam, ids[i].y, lparam, INT16_MIN, INT16_MAX, &side->rowoffset) ||
                picture(wparam, ids[i].bottom, win, side->bottomtexture) ||
                picture(wparam, ids[i].middle, win, side->midtexture) ||
                picture(wparam, ids[i].top, win, side->toptexture))) {
      changed(win, game);
    }
  }
  return msg != evPaint;
}

static const uint32_t thing_checkboxes[] = {
  ID_THING_EASY,
  ID_THING_NORMAL,
  ID_THING_HARD,
  ID_THING_AMBUSH,
  ID_THING_DORMANT,
  ID_THING_FIGHTER,
  ID_THING_CLERIC,
  ID_THING_MAGE,
  ID_THING_GSINGLE,
  ID_THING_GCOOP,
  ID_THING_GDEATHMATCH,
};

// Bit positions after the three skill flags differ for each game.
static const char *option_label(size_t i) {
  static const char *const doom[] = {"Ambush", "Multiplayer"};
  static const char *const strife[] = {"Stand", "Multiplayer", "Ambush", "Friendly",
                                      NULL, "Translucent", "Alt. visibility"};
  if (i < 3 || g_game->map.format == MAP_FORMAT_HEXEN) return "";
  i -= 3;
  if (!strcmp(thing_catalog_name(), "Strife"))
    return i < ARRAY_LEN(strife) ? strife[i] : NULL;
  return i < ARRAY_LEN(doom) ? doom[i] : NULL;
}

static result_t win_thing(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  game_t *game = g_game;
  mapthing_t *thing = &game->map.things[game->state.selected.index];
  item_t item = {.kind = ItemThing, .type = thing->type};
  switch (msg) {
    case evCreate:
#ifndef DOOM_ED_LUA
      show_window(get_window_item(win, ID_THING_DIALOGUE), false);
#endif
      for (size_t i = 0; i < ARRAY_LEN(thing_checkboxes); i++) {
        window_t *checkbox = get_window_item(win, thing_checkboxes[i]);
        const char *label = option_label(i);
        if (!label) show_window(checkbox, false);
        else if (*label) set_window_item_text(win, thing_checkboxes[i], "%s", ui_tr(label));
        send_message(checkbox, btnSetCheck, (thing->options >> i) & 1, NULL);
      }
      return true;
    case evPaint: {
      char label[64];
      const char *sprite = thing_sprite_name(thing->type);
      field(win, ID_THING_SPRITE, "%s", sprite ? sprite : "");
      field(win, ID_THING_TYPE, "%s", item_label(&item, label, sizeof(label)));
      field(win, ID_THING_POS_X, "%d", thing->x);
      field(win, ID_THING_POS_Y, "%d", thing->y);
      field(win, ID_THING_ANGLE, "%d", thing->angle);
      return false;
    }
    case evCommand:
      if (finished(win, wparam, ID_THING_DONE, ID_THING_DELETE)) return true;
#ifdef DOOM_ED_LUA
      if (wparam == MAKEDWORD(ID_THING_DIALOGUE, btnClicked)) {
        edit_conversation(game, game->state.selected.index, win);
        return true;
      }
#endif
      for (size_t i = 0; i < ARRAY_LEN(thing_checkboxes); i++) {
        if (wparam != MAKEDWORD(thing_checkboxes[i], btnClicked)) continue;
        if (send_message(lparam, btnGetCheck, 0, NULL)) thing->options |= 1u << i;
        else thing->options &= ~(1u << i);
      }
      if (wparam == MAKEDWORD(ID_THING_TYPE, btnClicked) || wparam == MAKEDWORD(ID_THING_SPRITE, btnClicked)) {
        if (choose_item(win, PickThing, &item)) thing->type = item.type;
      } else if (!number(wparam, ID_THING_POS_X, lparam, INT16_MIN, INT16_MAX, &thing->x) &&
                 !number(wparam, ID_THING_POS_Y, lparam, INT16_MIN, INT16_MAX, &thing->y)) {
        number(wparam, ID_THING_ANGLE, lparam, INT16_MIN, INT16_MAX, &thing->angle);
      }
      assign_thing_sector(&game->map, thing);
      invalidate_window(game->state.window);
      invalidate_window(win);
      return true;
  }
  return false;
}

void open_settings(game_t *game) {
  static const struct { const form_def_t *form; winproc_t proc; } kinds[] = {
    [ObjTypePoint] = {&settings_corner_form, win_corner}, [ObjTypeLine] = {&settings_wall_form, win_wall},
    [ObjTypeSector] = {&settings_room_form, win_room}, [ObjTypeThing] = {&settings_thing_form, win_thing},
  };
  const map_data_t *map = &game->map;
  const int counts[] = {[ObjTypePoint] = map->num_vertices, [ObjTypeLine] = map->num_linedefs,
                        [ObjTypeSector] = map->num_sectors, [ObjTypeThing] = map->num_things};
  editor_selection_t object = game->state.selected;
  if (game->playing || object.type == ObjTypeNone || object.index >= counts[object.type]) return;
  bool captured = free_mouse(game);
  edit_begin(game);
  uint32_t result = show_dialog_from_form_ex(kinds[object.type].form, NULL, game->state.window,
                                             WINDOW_DIALOG | WINDOW_NOTRAYBUTTON, kinds[object.type].proc, NULL);
  edit_commit(game, 0);
  if (result == RESULT_DELETE) delete_selection(game);
  grab_mouse(game, captured);
}
