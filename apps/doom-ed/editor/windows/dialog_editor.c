#ifdef DOOM_ED_LUA
#include <editor/editor.h>
#include <editor/resident.h>
#include <orion/commdlg/commdlg.h>
#include <mapview/game_script.h>
#include <apps/doom-ed/dialog_editor.h>
#include <apps/doom-ed/resident.h>

// Only materialize defaults for unbound apple trees. Never replace an authored script.
bool install_harvest(game_t *game, int first) {
  int count = game->map.num_things - first;
  if (count <= 0) return true;
  uint8_t *bound = NULL;
  if (first == 0 && game->residents) {
    bound = calloc((count + 7) / 8, 1);
    if (!bound) return false;
    for (resident_t *r = game->residents; r; r = r->next)
      bound[r->index / 8] |= 1u << (r->index % 8);
  }
  for (int i = first; i < game->map.num_things; i++) {
    if (!apple_tree(game->map.things[i].type) || (bound && (bound[i / 8] & (1u << (i % 8))))) continue;
    resident_t *r = calloc(1, sizeof(*r));
    if (!r || !(r->source = strdup(harvest_lua))) {
      free(r);
      free(bound);
      return false;
    }
    r->index = i;
    r->next = game->residents;
    game->residents = r;
  }
  free(bound);
  return true;
}

static bool validate_opening(window_t *win, const char *source, size_t length, bool preview) {
  char error[512] = {0};
  game_script_t *script = dialog_compile(source, length, error, sizeof(error));
  if (!script) {
    message_box(win, *error ? error : ui_tr("Could not compile the script."), ui_tr("Lua error"), MB_OK);
    return false;
  }
  dialog_page_t page = {0};
  bool valid = dialog_step(script, 0, &page, NULL);
  game_script_free(script);
  if (!valid) {
    message_box(win, ui_tr("Could not run talk(0). Return a line of dialogue followed by up to four reply strings."),
                ui_tr("Invalid opening"), MB_OK);
    return false;
  }
  if (preview) {
    char text[sizeof(page.text) + sizeof(page.answers) + 32];
    size_t used = snprintf(text, sizeof(text), "%s", page.text);
    for (int i = 0; i < page.count; i++)
      used += snprintf(text + used, sizeof(text) - used, "\n%d. %s", i + 1, page.answers[i]);
    message_box(win, text, ui_tr("Opening preview"), MB_OK);
  }
  return true;
}

// Opening a text file never runs it. Apply and Test are explicit actions.
static void script_file(window_t *win, window_t *edit, const char *draft, size_t length,
                        bool exporting, bool inventory) {
  char path[1024] = {0};
  if (exporting) strcpy(path, inventory ? "inventory.lua" : "resident.lua");
  openfilename_t file = {
    .lStructSize = sizeof(file), .hwndOwner = win, .lpstrFile = path, .nMaxFile = sizeof(path),
    .lpstrFilter = "Lua scripts\0*.lua\0", .nFilterIndex = 1,
    .Flags = exporting ? OFN_NOREPLACE : OFN_FILEMUSTEXIST,
  };
  if (exporting) {
    if (!get_save_filename(&file)) return;
    FILE *out = fopen(path, "wbx");
    if (out) {
      bool wrote = fwrite(draft, 1, length, out) == length;
      if (fclose(out) == 0 && wrote) return;
      remove(path);
    }
    message_box(win, "Choose a new writable file for this script.", "Export Lua", MB_OK);
    return;
  }
  if (!get_open_filename(&file)) return;
  FILE *in = fopen(path, "rb");
  if (in) {
    char text[GAME_SCRIPT_MAX_BYTES + 1];
    size_t n = fread(text, 1, sizeof(text), in);
    bool valid = !ferror(in) && n && n < sizeof(text) && !memchr(text, 0, n);
    fclose(in);
    if (valid) {
      text[n] = 0;
      if (message_box(win, "Replace the text in this draft?", "Open Lua", MB_YESNO) != IDYES)
        return;
      if (send_message(edit, edSetText, 0, text)) return;
    }
  }
  message_box(win, "Choose a Lua text file up to 32 KiB.", "Open Lua", MB_OK);
}

typedef struct {
  char **source;
  bool inventory;
} script_editor_t;

static bool validate_inventory(window_t *win, const char *source, size_t length, bool preview) {
  char error[256] = {0}, report[512] = {0};
  game_script_t *script = inventory_compile(source, length, error, sizeof(error));
  bool valid = script != NULL;
  if (valid) {
    world_intervals_t times = inventory_intervals(script);
    snprintf(report, sizeof(report), "hunger_seconds = %u    regrow_seconds = %u\n",
             (unsigned)(times.hunger_ms / 1000), (unsigned)(times.regrow_ms / 1000));
  }
  for (int i = 0; valid && i < 2; i++) {
    inventory_t bag = {.apples=1, .pies=1, .selected=i};
    char message[128];
    valid = inventory_use(script, &bag, message, sizeof(message));
    if (valid) snprintf(report + strlen(report), sizeof(report) - strlen(report),
                        "%s  +%d/10   %s\n", i ? "Pie" : "Apple", bag.fullness, message);
  }
  game_script_free(script);
  if (!valid)
    message_box(win, *error ? error : "use(item, fullness) must return 0..10 and a short message.", "Lua error", MB_OK);
  else if (preview) message_box(win, report, "Inventory preview", MB_OK);
  return valid;
}

static result_t script_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  if (msg == evCreate) {
    script_editor_t *editor = lparam;
    char **source = editor->source;
    const char *initial = editor->inventory ? inventory_lua : resident_lua;
    if (editor->inventory) {
      show_window(get_window_item(win, ID_RESIDENT_ORCHARD), false);
      show_window(get_window_item(win, ID_RESIDENT_HARVEST), false);
      set_window_item_text(win, ID_RESIDENT_TEST, "Test items");
      set_window_item_text(win, ID_RESIDENT_HINT, "Set hunger_seconds and regrow_seconds in seconds. Use 0 to pause either timer.");
    }
    window_t *edit = get_window_item(win, ID_RESIDENT_SOURCE);
    if (!source || !edit || !send_message(edit, edSetText, 0, (void *)(*source ? *source : initial)))
      return false;
    win->userdata = editor;
    return true;
  }
  if (msg != evCommand || HIWORD(wparam) != btnClicked) return false;
  int id = LOWORD(wparam);
  if (id == ID_RESIDENT_CANCEL) {
    end_dialog(win, 0);
    return true;
  }
  if (id == ID_RESIDENT_ORCHARD || id == ID_RESIDENT_HARVEST) {
    const char *example = id == ID_RESIDENT_HARVEST ? harvest_lua : orchard_lua;
    if (message_box(win, "Replace this draft with the example?", "Lua example", MB_YESNO) == IDYES) {
      window_t *edit = get_window_item(win, ID_RESIDENT_SOURCE);
      if (!send_message(edit, edSetText, 0, (void *)example))
        message_box(win, "Could not load the example.", "Lua example", MB_OK);
    }
    return true;
  }
  if (id != ID_RESIDENT_TEST && id != ID_RESIDENT_OK &&
      id != ID_RESIDENT_LOAD && id != ID_RESIDENT_EXPORT) return false;
  script_editor_t *editor = win->userdata;
  char **source = editor->source;
  window_t *edit = get_window_item(win, ID_RESIDENT_SOURCE);
  if (!source || !edit) return false;
  size_t length = send_message(edit, edGetText, 0, NULL);
  char *draft = malloc(length + 1);
  if (!draft || (size_t)send_message(edit, edGetText, length + 1, draft) != length) {
    free(draft);
    message_box(win, ui_tr("Could not read the edited script."), ui_tr("Resident dialogue"), MB_OK);
    return true;
  }
  if (id == ID_RESIDENT_LOAD || id == ID_RESIDENT_EXPORT) {
    script_file(win, edit, draft, length, id == ID_RESIDENT_EXPORT, editor->inventory);
    free(draft);
    return true;
  }
  bool preview = id == ID_RESIDENT_TEST;
  bool valid = editor->inventory ? validate_inventory(win, draft, length, preview)
                                 : validate_opening(win, draft, length, preview);
  if (valid && !preview) {
    free(*source);
    *source = draft;
    end_dialog(win, 1);
  } else {
    free(draft);
  }
  return true;
}

bool edit_resident_script(window_t *owner, char **source) {
  script_editor_t editor = {source, false};
  return source && show_dialog_from_form_ex(&dialog_editor_resident_form, NULL, owner,
      WINDOW_DIALOG | WINDOW_NOTRAYBUTTON, script_proc, &editor) == 1;
}

void edit_inventory_script(game_t *game) {
  script_editor_t editor = {&game->inventory_source, true};
  if (show_dialog_from_form_ex(&dialog_editor_resident_form, "Inventory Lua", game->state.window,
      WINDOW_DIALOG | WINDOW_NOTRAYBUTTON, script_proc, &editor) == 1) {
    game_script_free(game->item_script);
    game->item_script = NULL;
    game->inventory_changed = true;
  }
}

void prepare_inventory(game_t *game) {
  if (game->item_script) return;
  const char *source = game->inventory_source ? game->inventory_source : inventory_lua;
  game->item_script = inventory_compile(source, strlen(source), NULL, 0);
  if (!game->item_script) {
    strcpy(game->notice, "Ошибка Lua. Проверьте Inventory Lua.");
    game->notice_until = (uint32_t)axGetMilliseconds() + 3000;
  }
}

void use_inventory_item(game_t *game) {
  inventory_t *bag = &game->inventory;
  uint8_t before = bag->fullness;
  if (!(bag->selected ? bag->pies : bag->apples)) {
    strcpy(game->notice, "Ячейка пуста");
  } else {
    prepare_inventory(game);
    edit_begin(game);
    bool used = inventory_use(game->item_script, bag, game->notice, sizeof(game->notice));
    edit_commit(game, 0);
    if (!used) {
      game_script_free(game->item_script);
      game->item_script = NULL;
      strcpy(game->notice, "Ошибка Lua. Проверьте Inventory Lua.");
    }
  }
  if (bag->fullness > before) game->hunger_elapsed_ms = 0;
  game->notice_until = (uint32_t)axGetMilliseconds() + 2400;
}
#endif
