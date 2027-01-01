#include <editor/editor.h>
#include <editor/resident.h>
#include <apps/doom-ed/inspectors.h>
#include <mapview/sprites.h>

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

mapthing_t *selected_thing(game_t *game) {
  if (!game) {
    return NULL;
  } else if (has_selection(game->state.hover, ObjTypeThing)) {
    return &game->map.things[game->state.hover.index];
  } else if (has_selection(game->state.selected, ObjTypeThing)) {
    return &game->map.things[game->state.selected.index];
  } else {
    return NULL;
  }
}

result_t win_thing(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  editor_state_t *editor = get_editor();
  mapthing_t *thing = selected_thing(g_game);
  switch (msg) {
    case evCreate:
      win->userdata = lparam;
      create_inspector_form(win, &inspectors_thing_form);
#ifndef DOOM_ED_LUA
      show_window(get_window_item(win, ID_THING_DIALOGUE), false);
#endif
      return true;
    case evPaint: {
#ifdef DOOM_ED_LUA
      window_t *dialogue = get_window_item(win, ID_THING_DIALOGUE);
      if (window_is_enabled(dialogue) != (thing != NULL)) enable_window(dialogue, thing != NULL);
#endif
      if (thing) {
        const char *sprite = thing_sprite_name(thing->type);
        inspector_field(win, ID_THING_SPRITE, "%s", sprite ? sprite : "");
        const char *name = thing_name(thing->type);
        if (name) inspector_field(win, ID_THING_TYPE, "%s", name);
        else inspector_field(win, ID_THING_TYPE, "%d", thing->type);
        inspector_field(win, ID_THING_POS_X, "%d", thing->x);
        inspector_field(win, ID_THING_POS_Y, "%d", thing->y);
        inspector_field(win, ID_THING_ANGLE, "%d", thing->angle);
        for (size_t i = 0; i < ARRAY_LEN(thing_checkboxes); i++) {
          window_t *checkbox = get_window_item(win, thing_checkboxes[i]);
          const char *label = option_label(i);
          if (window_has_state(checkbox, WINDOW_STATE_VISIBLE) != (label != NULL))
            show_window(checkbox, label != NULL);
          if (!label) continue;
          if (*label) inspector_field(win, thing_checkboxes[i], "%s", label);
          bool value = (thing->options & (1u << i)) != 0;
          send_message(checkbox, btnSetCheck, value, NULL);
        }
      }
      return false;
    }
    case evCommand:
      if (inspector_mode_command(win, wparam)) return true;
      if (thing) {
        edit_begin(g_game);
        for (size_t i = 0; i < ARRAY_LEN(thing_checkboxes); i++) {
          if (option_label(i) && wparam == MAKEDWORD(thing_checkboxes[i], btnClicked)) {
            if (send_message(lparam, btnGetCheck, 0, NULL)) {
              thing->options |= 1 << i;
            } else {
              thing->options &= ~(1 << i);
            }
          }
        }
        switch (wparam) {
#ifdef DOOM_ED_LUA
          case MAKEDWORD(ID_THING_DIALOGUE, btnClicked):
            edit_conversation(g_game, (int)(thing - g_game->map.things), win);
            set_focus(editor->window);
            break;
#endif
          case MAKEDWORD(ID_THING_POS_X, edUpdate):
            thing->x = atoi(((window_t *)lparam)->title);
            assign_thing_sector(&g_game->map, thing);
            invalidate_window(editor->window);
            break;
          case MAKEDWORD(ID_THING_POS_Y, edUpdate):
            thing->y = atoi(((window_t *)lparam)->title);
            assign_thing_sector(&g_game->map, thing);
            invalidate_window(editor->window);
            break;
          case MAKEDWORD(ID_THING_ANGLE, edUpdate):
            thing->angle = atoi(((window_t *)lparam)->title);
            invalidate_window(editor->window);
            break;
          case MAKEDWORD(ID_THING_TYPE, btnClicked):
          case MAKEDWORD(ID_THING_SPRITE, btnClicked): {
            uint16_t tmp = select_thing_type(win, 0);
            if (tmp != 0xFFFF) {
              thing->type = tmp;
              invalidate_window(editor->window);
              invalidate_window(win);
            }
            break;
          }
        }
        edit_commit(g_game, 0);
      }
      return true;
  }
  return win_dummy(win, msg, wparam, lparam);
}
