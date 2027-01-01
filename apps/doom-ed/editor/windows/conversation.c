#ifdef DOOM_ED_LUA
#include <editor/resident.h>
#include <apps/doom-ed/conversation.h>

void free_residents(game_t *game) {
  while (game->residents) {
    resident_t *r = game->residents;
    game->residents = r->next;
    free(r->source);
    game_script_free(r->script);
    free(r);
  }
}

void edit_conversation(game_t *game, int index, window_t *owner) {
  resident_t *r = game->residents;
  while (r && r->index != index) r = r->next;
  if (r) {
    if (edit_resident_script(owner, &r->source)) {
      game_script_free(r->script);
      r->script = NULL;
    }
  } else {
    r = calloc(1, sizeof(*r));
    if (!r) return;
    if (!edit_resident_script(owner, &r->source)) {
      free(r);
      return;
    }
    r->index = index;
    r->next = game->residents;
    game->residents = r;
  }
}

static result_t talk_proc(window_t *win, uint32_t msg, uint32_t key, void *param) {
  static const int ids[] = {ID_TALK_FIRST, ID_TALK_SECOND, ID_TALK_THIRD, ID_TALK_FOURTH};
  if (msg == evCreate) {
    dialog_page_t *page = param;
    win->userdata = page;
    set_window_item_text(win, ID_TALK_SPEECH, "%s", page->text);
    for (int i = 0; i < 4; i++) {
      if (i < page->count)
        set_window_item_text(win, ids[i], "%d. %s", i+1, page->answers[i]);
      else show_window(get_window_item(win, ids[i]), false);
    }
    return true;
  }
  dialog_page_t *page = win->userdata;
  if (!page) return false;
  if (msg == evCommand && HIWORD(key) == btnClicked) {
    for (int i = 0; i < page->count; i++) {
      if (LOWORD(key) != ids[i]) continue;
      end_dialog(win, i+1);
      return true;
    }
    if (LOWORD(key) != ID_TALK_LEAVE) return false;
    end_dialog(win, 0);
    return true;
  }
  if (msg == evKeyDown && key >= AX_KEY_1 && key < AX_KEY_1 + (unsigned)page->count) {
    end_dialog(win, key - AX_KEY_1 + 1);
    return true;
  }
  if (msg == evKeyDown && key == AX_KEY_ESCAPE) {
    end_dialog(win, 0);
    return true;
  }
  return false;
}

void converse(window_t *owner, resident_t *r) {
  char error[512] = {0};
  if (!r->script) r->script = dialog_compile(r->source, strlen(r->source), error, sizeof(error));
  dialog_page_t page = {0};
  uint32_t choice = 0;
  dialog_world_t world = {owner->userdata, r->index};
  int previous_count = world.game->map.num_things;
  inventory_t prior = world.game->inventory;
  int16_t prior_type = world.game->map.things[r->index].type;
  while (r->script && dialog_step(r->script, choice, &page, &world)) {
    if (world.game->map.num_things > previous_count) {
      if (!install_harvest(world.game, previous_count)) {
        world.game->map.num_things = previous_count;
        world.game->inventory = prior;
        world.game->map.things[r->index].type = prior_type;
        snprintf(error, sizeof(error), "Could not attach the tree script.");
        break;
      }
      previous_count = world.game->map.num_things;
    }
    if (prior_type == THING_APPLE_TREE && world.game->map.things[r->index].type == THING_PICKED_TREE) {
      r->picked_at_ms = world.game->growth_clock_ms;
      if (!world.game->growth_wait_ms)
        world.game->growth_wait_ms = inventory_intervals(world.game->item_script).regrow_ms;
    }
    prior = world.game->inventory;
    prior_type = world.game->map.things[r->index].type;
    if (choice) invalidate_window(owner);
    choice = show_dialog_from_form_ex(&conversation_talk_form, NULL, owner,
        WINDOW_DIALOG | WINDOW_NOTRAYBUTTON, talk_proc, &page);
    if (!choice || choice > (uint32_t)page.count) return;
  }
  game_script_free(r->script);
  r->script = NULL;
  message_box(owner, *error ? error : "Check the selected branch in Dialogue.", "Lua error", MB_OK);
}
#endif
