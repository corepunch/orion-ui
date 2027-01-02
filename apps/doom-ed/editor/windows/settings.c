#include <editor/editor.h>
#include <editor/items.h>
#include <editor/resident.h>
#include <editor/workspace.h>
#include <apps/doom-ed/settings.h>
#include <orion/user/dock.h>
#include <stdarg.h>

// The same forms are popups in Build and panes of the Inspector in Plan.
enum { RESULT_CANCEL = -1, RESULT_DELETE = 2, INSPECTOR_WIDTH = 320, SETTINGS_SHOW = evUser + 710 };

static int object_count(const map_data_t *map, objtype_t type) {
  const int counts[] = {[ObjTypePoint] = map->num_vertices, [ObjTypeLine] = map->num_linedefs,
                        [ObjTypeSector] = map->num_sectors, [ObjTypeThing] = map->num_things};
  return type > ObjTypeNone && type < (objtype_t)ARRAY_LEN(counts) ? counts[type] : 0;
}

static objtype_t selected_type(const game_t *game) {
  if (!game || game->playing) return ObjTypeNone;
  editor_selection_t object = game->state.selected;
  return object.index < object_count(&game->map, object.type) ? object.type : ObjTypeNone;
}

static bool is_popup(const window_t *win) { return !win->parent; }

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

static bool parse_number(const char *text, int *value) {
  char *end;
  long number = strtol(text, &end, 10);
  if (end == text || *end) return false;
  *value = (int)MAX(INT16_MIN, MIN(INT16_MAX, number));
  return true;
}

// A number applies while it is typed, once it is complete and in range. Enter and Tab bring it into range.
static bool number(uint32_t command, uint32_t id, const void *edit, int low, int high, int16_t *value) {
  int typed;
  bool entered = command == MAKEDWORD(id, edUpdate);
  if (!entered && command != MAKEDWORD(id, ednChange)) return false;
  if (!parse_number(((const window_t *)edit)->title, &typed)) return true;
  if (entered) typed = MAX(low, MIN(high, typed));
  if (typed >= low && typed <= high) *value = typed;
  return true;
}

// Typing in one field of one object is one undo step.
static void finish_edit(game_t *game, uint32_t command) {
  bool typing = HIWORD(command) == ednChange || HIWORD(command) == edUpdate;
  edit_commit(game, typing ? 0xE0000000u ^ ((uint32_t)game->state.selected.index << 12) ^ LOWORD(command) : 0);
  if (HIWORD(command) == edUpdate) edit_end_merge(game);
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
  if (command == MAKEDWORD(done, btnClicked)) {
    end_dialog(win, 1);
  } else if (command != MAKEDWORD(delete, btnClicked)) {
    return false;
  } else if (is_popup(win)) {
    end_dialog(win, RESULT_DELETE);
  } else {
    editor_command(g_game, CommandDelete);
  }
  return true;
}

static result_t win_corner(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  game_t *game = g_game;
  if (selected_type(game) != ObjTypePoint) return false;
  mapvertex_t *point = &game->map.vertices[game->state.selected.index];
  if (msg == evPaint) {
    field(win, ID_CORNER_ID, "%u", game->state.selected.index);
    field(win, ID_CORNER_POS_X, "%d", point->x);
    field(win, ID_CORNER_POS_Y, "%d", point->y);
  }
  if (msg != evCommand) return false;
  if (finished(win, wparam, ID_CORNER_DONE, ID_CORNER_DELETE)) return true;
  edit_begin(game);
  bool edited = number(wparam, ID_CORNER_POS_X, lparam, INT16_MIN, INT16_MAX, &point->x) ||
                number(wparam, ID_CORNER_POS_Y, lparam, INT16_MIN, INT16_MAX, &point->y);
  finish_edit(game, wparam);
  if (edited) changed(win, game);
  return true;
}

static result_t win_room(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  game_t *game = g_game;
  if (selected_type(game) != ObjTypeSector) return false;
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
  edit_begin(game);
  bool edited = number(wparam, ID_ROOM_BRIGHTNESS, lparam, 0, 255, &room->lightlevel) ||
                number(wparam, ID_ROOM_FLOOR_HEIGHT, lparam, INT16_MIN, room->ceilingheight, &room->floorheight) ||
                number(wparam, ID_ROOM_CEILING_HEIGHT, lparam, room->floorheight, INT16_MAX, &room->ceilingheight) ||
                picture(wparam, ID_ROOM_FLOOR_IMAGE, win, room->floorpic) ||
                picture(wparam, ID_ROOM_CEILING_IMAGE, win, room->ceilingpic);
  finish_edit(game, wparam);
  if (edited) changed(win, game);
  return true;
}

static result_t win_wall(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  static const struct { uint32_t x, y, bottom, middle, top; } ids[] = {
    {ID_WALL_FRONT_X, ID_WALL_FRONT_Y, ID_WALL_FRONT_BTM, ID_WALL_FRONT_MID, ID_WALL_FRONT_TOP},
    {ID_WALL_BACK_X, ID_WALL_BACK_Y, ID_WALL_BACK_BTM, ID_WALL_BACK_MID, ID_WALL_BACK_TOP},
  };
  game_t *game = g_game;
  if (selected_type(game) != ObjTypeLine) return false;
  const maplinedef_t *line = &game->map.linedefs[game->state.selected.index];
  if (msg != evPaint && msg != evCommand && msg != evCreate && msg != SETTINGS_SHOW) return false;
  if (msg == evPaint) {
    field(win, ID_WALL_IDENT, "%u", game->state.selected.index);
    field(win, ID_WALL_TYPE, "%d", line->special);
    field(win, ID_WALL_VERTICES, "%d – %d", line->start, line->end);
    if (game->map.format == MAP_FORMAT_DOOM) field(win, ID_WALL_ARGUMENTS, ui_tr("Tag %u"), line->tag);
    else field(win, ID_WALL_ARGUMENTS, "%d, %d, %d, %d, %d",
               line->args[0], line->args[1], line->args[2], line->args[3], line->args[4]);
  }
  if (msg == evCommand && finished(win, wparam, ID_WALL_DONE, ID_WALL_DELETE)) return true;
  if (msg == evCommand) edit_begin(game);
  for (int i = 0; i < 2; i++) {
    bool present = line->sidenum[i] != UINT16_MAX;
    if (msg == evCreate || msg == SETTINGS_SHOW) {
      const uint32_t controls[] = {ids[i].x, ids[i].y, ids[i].bottom, ids[i].middle, ids[i].top};
      for (size_t j = 0; j < ARRAY_LEN(controls); j++) {
        enable_window(get_window_item(win, controls[j]), present);
        if (!present) set_window_item_text(win, controls[j], "%s", "");
      }
    }
    if (!present) continue;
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
  if (msg == evCommand) finish_edit(game, wparam);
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
  if (selected_type(game) != ObjTypeThing) return false;
  mapthing_t *thing = &game->map.things[game->state.selected.index];
  item_t item = {.kind = ItemThing, .type = thing->type};
  switch (msg) {
    case evCreate:
    case SETTINGS_SHOW:
#ifndef DOOM_ED_LUA
      if (window_has_state(get_window_item(win, ID_THING_DIALOGUE), WINDOW_STATE_VISIBLE))
        show_window(get_window_item(win, ID_THING_DIALOGUE), false);
#endif
      for (size_t i = 0; i < ARRAY_LEN(thing_checkboxes); i++) {
        window_t *checkbox = get_window_item(win, thing_checkboxes[i]);
        const char *label = option_label(i);
        if (!label && window_has_state(checkbox, WINDOW_STATE_VISIBLE)) show_window(checkbox, false);
        if (!label) continue;
        if (*label) set_window_item_text(win, thing_checkboxes[i], "%s", ui_tr(label));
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
        // An applied dialogue stays when the rest of the popup is cancelled.
        if (is_popup(win)) edit_commit(game, 0);
        edit_conversation(game, game->state.selected.index, win);
        if (is_popup(win)) edit_begin(game);
        return true;
      }
#endif
      edit_begin(game);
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
      finish_edit(game, wparam);
      invalidate_window(game->state.window);
      invalidate_window(win);
      return true;
  }
  return false;
}

static result_t win_nothing(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  (void)win; (void)msg; (void)wparam; (void)lparam;
  return false;
}

typedef struct {
  const form_def_t *form;
  winproc_t proc;
  uint32_t heading, done;
} settings_kind_t;

static const settings_kind_t kinds[] = {
  [ObjTypeNone] = {&settings_nothing_form, win_nothing, 0, 0},
  [ObjTypePoint] = {&settings_corner_form, win_corner, ID_CORNER_HEADING, ID_CORNER_DONE},
  [ObjTypeLine] = {&settings_wall_form, win_wall, ID_WALL_HEADING, ID_WALL_DONE},
  [ObjTypeSector] = {&settings_room_form, win_room, ID_ROOM_HEADING, ID_ROOM_DONE},
  [ObjTypeThing] = {&settings_thing_form, win_thing, ID_THING_HEADING, ID_THING_DONE},
};

// A popup names the object in its caption.
static result_t win_popup(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  const settings_kind_t *kind = &kinds[selected_type(g_game)];
  if (msg == evCreate) show_window(get_window_item(win, kind->heading), false);
  return kind->proc(win, msg, wparam, lparam);
}

static window_t *panes[ARRAY_LEN(kinds)];

bool create_inspector(window_t *frame) {
  for (size_t i = 0; i < ARRAY_LEN(kinds); i++) {
    form_def_t form = *kinds[i].form;
    form.width = INSPECTOR_WIDTH;
    form.flags |= WINDOW_NOTITLE | WINDOW_NORESIZE | WINDOW_NOACTIVATE | WINDOW_HIDDEN | WINDOW_VSCROLL;
    panes[i] = create_window_from_form(&form, 0, 0, frame, kinds[i].proc, frame->hinstance, NULL);
    if (!panes[i]) return false;
    show_window(panes[i], false);
    if (kinds[i].done) show_window(get_window_item(panes[i], kinds[i].done), false);
    if (!dock_window(panes[i], DOCK_RIGHT, DOCK_EDGE(DOCK_RIGHT), DOCK_NOFLOAT, INSPECTOR_WIDTH, INSPECTOR_WIDTH)) return false;
  }
  return true;
}

bool inspector_visible(void) {
  for (size_t i = 0; i < ARRAY_LEN(panes); i++)
    if (is_window(panes[i]) && window_is_visible(panes[i])) return true;
  return false;
}

void sync_inspector(const game_t *game, bool visible) {
  window_t *pane = visible ? panes[selected_type(game)] : NULL;
  if (pane) send_message(pane, SETTINGS_SHOW, 0, NULL);
  if (pane && !window_has_state(pane, WINDOW_STATE_VISIBLE)) show_window(pane, true);
  for (size_t i = 0; i < ARRAY_LEN(panes); i++)
    if (panes[i] != pane && window_has_state(panes[i], WINDOW_STATE_VISIBLE)) show_window(panes[i], false);
}

static uint32_t mix(uint32_t hash, const void *data, size_t size) {
  for (const uint8_t *byte = data; size--; byte++) hash = (hash ^ *byte) * 16777619u;
  return hash;
}

uint32_t selection_state(const game_t *game) {
  const map_data_t *map = &game->map;
  objtype_t type = selected_type(game);
  int i = game->state.selected.index;
  uint32_t hash = mix(mix(2166136261u, &type, sizeof(type)), &i, sizeof(i));
  switch (type) {
    case ObjTypePoint: return mix(hash, &map->vertices[i], sizeof(*map->vertices));
    case ObjTypeSector: return mix(hash, &map->sectors[i], sizeof(*map->sectors));
    case ObjTypeThing: return mix(hash, &map->things[i], sizeof(*map->things));
    case ObjTypeLine:
      hash = mix(hash, &map->linedefs[i], sizeof(*map->linedefs));
      for (int side = 0; side < 2; side++)
        if (map->linedefs[i].sidenum[side] < map->num_sidedefs)
          hash = mix(hash, &map->sidedefs[map->linedefs[i].sidenum[side]], sizeof(*map->sidedefs));
      return hash;
    default: return 0;
  }
}

void open_settings(game_t *game) {
  objtype_t type = selected_type(game);
  if (type == ObjTypeNone || inspector_visible()) return;
  bool captured = free_mouse(game);
  edit_begin(game);
  uint32_t result = show_dialog_from_form_ex(kinds[type].form, NULL, game->state.window,
                                             WINDOW_DIALOG | WINDOW_NOTRAYBUTTON, win_popup, NULL);
  if (result == (uint32_t)RESULT_CANCEL) edit_cancel(game);
  else edit_commit(game, 0);
  if (result == RESULT_DELETE) delete_selection(game);
  grab_mouse(game, captured);
}
