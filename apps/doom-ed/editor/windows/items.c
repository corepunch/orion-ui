#include <editor/editor.h>
#include <editor/items.h>
#include <editor/workspace.h>
#include <apps/doom-ed/items.h>
#include <orion/user/dock.h>
#include <ctype.h>

enum { TILE_WIDTH = 92, TILE_PICTURE = 56, TILE_LABEL = 30, TILE_HEIGHT = TILE_PICTURE + TILE_LABEL + 4, MAX_ITEMS = 4096, ITEM_LIST_WIDTH = 236 };

// Groups of the three game catalogs, in the order a child would look for them.
static const struct { const char *name, *groups; item_kind_t picture; } categories[] = {
  {"Everything", NULL, ItemNone}, {"Enemies", "m", ItemNone}, {"People", "c", ItemNone}, {"Weapons", "wa", ItemNone},
  {"Health", "h", ItemNone}, {"Keys", "kj", ItemNone}, {"Scenery", "dn", ItemNone},
  {"Walls", "", ItemWall}, {"Floors", "", ItemFloor}, {"More", "pbs-", ItemNone},
};

typedef struct {
  pick_t pick;
  bool docked;          // The item list of Plan stays open and puts items in the hand
  item_t *chosen;
  item_t *items;        // Everything that fits the filters
  int count, selected;
  int shown[ARRAY_LEN(categories)], num_shown, category;
} picker_t;

static bool contains(const char *text, const char *word) {
  for (; *text; text++) {
    size_t i = 0;
    while (word[i] && tolower((unsigned char)text[i]) == tolower((unsigned char)word[i])) i++;
    if (!word[i]) return true;
  }
  return !*word;
}

static bool matches(const item_t *item, const char *category, const char *search) {
  char label[64];
  return contains(item_label(item, label, sizeof(label)), search) || contains(item_code(item), search) ||
         contains(ui_tr(category), search);
}

static void add(picker_t *picker, const item_t *item, const char *category, const char *search) {
  if (picker->count < MAX_ITEMS && matches(item, category, search)) picker->items[picker->count++] = *item;
}

static void add_category(picker_t *picker, int index, const char *search) {
  const char *name = categories[index].name;
  if (!index) {
    if (picker->pick == PickAny)
      for (int kind = ItemRoom; kind <= ItemCorners; kind++) add(picker, &(item_t){.kind = kind}, "Building tools", search);
    for (int i = 1; i < (int)ARRAY_LEN(categories); i++) add_category(picker, i, search);
  } else if (categories[index].picture) {
    if (picker->pick == PickThing) return;
    bool wall = categories[index].picture == ItemWall;
    int count = wall ? texture_count() : flat_texture_count();
    // The first wall is a placeholder that games never draw.
    for (int i = wall; i < count; i++) {
      item_t item = picture_item(categories[index].picture, wall ? get_texture_name(i) : get_flat_texture_name(i));
      add(picker, &item, name, search);
    }
  } else if (picker->pick != PickPicture) {
    char group;
    uint16_t type;
    for (int i = 0; (type = catalog_thing(i, &group)); i++)
      if (strchr(categories[index].groups, group)) add(picker, &(item_t){.kind = ItemThing, .type = type}, name, search);
  }
}

static window_t *item_list;
static result_t win_items(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);

// The form around a grid. A docked one is not the root window.
static window_t *item_form(window_t *win) {
  while (win && win->proc != win_items) win = win->parent;
  return win;
}

static int find_item(const picker_t *picker, const item_t *item) {
  for (int i = 0; i < picker->count; i++)
    if (same_item(&picker->items[i], item)) return i;
  return -1;
}

static void describe(window_t *win) {
  const picker_t *picker = win->userdata;
  char label[64] = "", text[96];
  if (picker->count && picker->selected < 0) {
    snprintf(text, sizeof(text), "%s", ui_tr("Click an item to use it."));
  } else if (picker->selected < picker->count) {
    const item_t *item = &picker->items[picker->selected];
    item_label(item, label, sizeof(label));
    const char *code = item->kind == ItemThing ? "" : item_code(item);
    snprintf(text, sizeof(text), *code && strcmp(label, code) ? "%s (%s)" : "%s", label, code);
  } else {
    snprintf(text, sizeof(text), "%s", ui_tr("Nothing found. Try another word."));
  }
  set_window_item_text(win, ID_ALL_ABOUT, "%s", text);
}

static void refill(window_t *win) {
  picker_t *picker = win->userdata;
  window_t *grid = get_window_item(win, ID_ALL_GRID);
  picker->count = picker->selected = 0;
  add_category(picker, picker->shown[picker->category], get_window_item(win, ID_ALL_SEARCH)->title);
  if (picker->docked) picker->selected = find_item(picker, held_item());
  window_set_scroll_content(grid, 0, 0, R(0, 0, 0, 0), R(0, 0, 0, 0));
  send_message(grid, evVScroll, 0, NULL);
  invalidate_window(grid);
  describe(win);
}

static int grid_columns(int width) { return MAX(1, width / TILE_WIDTH); }

static irect16_t tile_rect(int index, int columns, int width) {
  int col = index % columns, left = width * col / columns;
  return R(left, index / columns * TILE_HEIGHT, width * (col + 1) / columns - left, TILE_HEIGHT);
}

// Centre a name on up to two lines, broken between words.
static void draw_label(const char *name, irect16_t box, uint32_t color) {
  char lines[2][64];
  int width = box.w - 4, height = text_char_height("Caption"), split = 0;
  if (text_strwidth("Caption", name) > width)
    for (int i = 0; name[i]; i++)
      if (name[i] == ' ' && text_strnwidth("Caption", name, i) <= width) split = i;
  int count = split ? 2 : 1;
  if (split) snprintf(lines[0], sizeof(lines[0]), "%.*s", split, name);
  text_ellipsize("Caption", name + (split ? split + 1 : 0), width, lines[count - 1], sizeof(lines[0]));
  for (int i = 0; i < count; i++)
    draw_text("Caption", lines[i], box.x + (box.w - text_strwidth("Caption", lines[i])) / 2, box.y + i * height, color);
}

static int tile_at(const picker_t *picker, irect16_t client, uint32_t point) {
  int x = (int16_t)LOWORD(point), y = (int16_t)HIWORD(point), columns = grid_columns(client.w), col = 0;
  if (x < 0 || x >= client.w || y < 0) return -1;
  while (col + 1 < columns && x >= client.w * (col + 1) / columns) col++;
  int index = y / TILE_HEIGHT * columns + col;
  return index < picker->count ? index : -1;
}

static void select_tile(window_t *grid, int index) {
  picker_t *picker = item_form(grid)->userdata;
  index = MAX(0, MIN(picker->count - 1, index));
  if (index == picker->selected) return;
  picker->selected = index;
  invalidate_window(grid);
  describe(item_form(grid));
}

static result_t choose_tile(window_t *grid) {
  picker_t *picker = item_form(grid)->userdata;
  if (picker->selected < 0 || picker->selected >= picker->count) return false;
  if (picker->docked) {
    if (!g_game) return false;
    take_item(g_game, &picker->items[picker->selected]);
    sync_workspace();
    return true;
  }
  *picker->chosen = picker->items[picker->selected];
  end_dialog(item_form(grid), 1);
  return true;
}

result_t win_item_grid(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  picker_t *picker = item_form(win) ? item_form(win)->userdata : NULL;
  irect16_t client = get_client_rect(win);
  int columns = grid_columns(client.w);
  switch (msg) {
    case evMeasureScrollContent: {
      layout_measure_t *measure = lparam;
      int across = grid_columns(measure->avail_w);
      measure->desired_h = picker ? (picker->count + across - 1) / across * TILE_HEIGHT : 0;
      return true;
    }
    case evPaint:
      if (!picker) return false;
      for (int i = MAX(0, get_scroll_pos(win, SB_VERT) / TILE_HEIGHT) * columns; i < picker->count; i++) {
        irect16_t tile = window_scroll_rect_to_client(win, tile_rect(i, columns, client.w));
        if (tile.y >= client.h) break;
        ctrl_state_t state = i == picker->selected ? CTRL_SELECTED : CTRL_NORMAL;
        if (i == picker->selected) theme_draw_in(win, THEME_PART_ICON_CELL, tile, state);
        uint32_t ink = theme_foreground_in(win, THEME_PART_ICON_CELL, state);
        char label[64];
        draw_item(&picker->items[i], R(tile.x + 4, tile.y + 4, tile.w - 8, TILE_PICTURE - 4), ink);
        draw_label(item_label(&picker->items[i], label, sizeof(label)),
                   R(tile.x, tile.y + TILE_PICTURE + 2, tile.w, TILE_LABEL), ink);
      }
      return true;
    case evMouseMove: {
      int index = picker && !picker->docked ? tile_at(picker, client, wparam) : -1;
      if (index >= 0) select_tile(win, index);
      return true;
    }
    case evLeftButtonUp: {
      int index = picker ? tile_at(picker, client, wparam) : -1;
      if (index < 0) return false;
      select_tile(win, index);
      return choose_tile(win);
    }
    case evKeyDown:
      if (!picker) return false;
      if (wparam >= AX_KEY_1 && wparam <= AX_KEY_9 && picker->pick == PickAny && picker->selected < picker->count) {
        g_hotbar.slots[wparam - AX_KEY_1] = picker->items[picker->selected];
        sync_workspace();
        return true;
      }
      switch (wparam) {
        case AX_KEY_LEFTARROW: select_tile(win, picker->selected - 1); break;
        case AX_KEY_RIGHTARROW: select_tile(win, picker->selected + 1); break;
        case AX_KEY_UPARROW: select_tile(win, picker->selected - columns); break;
        case AX_KEY_DOWNARROW: select_tile(win, picker->selected + columns); break;
        case AX_KEY_ENTER:
        case AX_KEY_SPACE: return choose_tile(win);
        case AX_KEY_E: end_dialog(item_form(win), 0); return true;
        default: return false;
      }
      window_ensure_rect_visible(win, tile_rect(picker->selected, columns, client.w), SB_VERT);
      return true;
  }
  return false;
}

static void focus_items(window_t *win) {
  const picker_t *picker = win->userdata;
  if (!picker->docked) set_focus(get_window_item(win, ID_ALL_GRID));
  else if (g_game) set_focus(g_game->state.window);
}

static result_t win_items(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  picker_t *picker = win->userdata;
  switch (msg) {
    case evCreate: {
      win->userdata = picker = lparam;
      window_t *group = get_window_item(win, ID_ALL_GROUP);
      char names[256] = "";
      for (int i = 0; i < (int)ARRAY_LEN(categories); i++) {
        picker->count = 0;
        add_category(picker, i, "");
        if (!picker->count) continue;
        picker->shown[picker->num_shown++] = i;
        size_t used = strlen(names);
        snprintf(names + used, sizeof(names) - used, used ? "|%s" : "%s", ui_tr(categories[i].name));
        send_message(group, cbAddString, 0, (void *)ui_tr(categories[i].name));
      }
      send_message(group, cbSetCurrentSelection, 0, NULL);
      const uint32_t popup_only[] = {ID_ALL_CATEGORY, ID_ALL_HELP, ID_ALL_CLOSE};
      if (!picker->docked) show_window(group, false);
      else for (size_t i = 0; i < ARRAY_LEN(popup_only); i++) show_window(get_window_item(win, popup_only[i]), false);
      send_message(get_window_item(win, ID_ALL_CATEGORY), sgSetSegments, 0, names);
      send_message(get_window_item(win, ID_ALL_CATEGORY), sgSetSelection, 0, NULL);
      if (picker->pick != PickAny)
        set_window_item_text(win, ID_ALL_HELP, "%s", ui_tr("Click to use it."));
      refill(win);
      if (picker->docked) get_window_item(win, ID_ALL_GRID)->flags |= WINDOW_NOFOCUS;   // The map keeps the keyboard.
      else set_focus(get_window_item(win, ID_ALL_GRID));
      return true;
    }
    case evDestroy:
      if (picker && picker->docked) {
        free(picker->items);
        free(picker);
        win->userdata = NULL;
      }
      return false;
    case evCommand:
      switch (wparam) {
        case MAKEDWORD(ID_ALL_CLOSE, btnClicked): end_dialog(win, 0); return true;
        case MAKEDWORD(ID_ALL_SEARCH, ednChange): refill(win); return true;
        case MAKEDWORD(ID_ALL_SEARCH, edUpdate): focus_items(win); return true;
        case MAKEDWORD(ID_ALL_GROUP, cbSelectionChange):
          picker->category = MAX(0, (int)send_message(lparam, cbGetCurrentSelection, 0, NULL));
          refill(win);
          focus_items(win);
          return true;
        case MAKEDWORD(ID_ALL_CATEGORY, sgnSelChange):
          picker->category = MAX(0, (int)send_message(lparam, sgGetSelection, 0, NULL));
          refill(win);
          focus_items(win);
          return true;
      }
      return false;
  }
  return false;
}

bool choose_item(window_t *owner, pick_t pick, item_t *item) {
  picker_t picker = {.pick = pick, .chosen = item, .items = malloc(MAX_ITEMS * sizeof(item_t))};
  if (!picker.items) return false;
  uint32_t result = show_dialog_from_form_ex(&items_all_form, NULL, owner, WINDOW_DIALOG | WINDOW_NOTRAYBUTTON,
                                             win_items, &picker);
  free(picker.items);
  return result == 1;
}

bool create_palette(window_t *frame) {
  picker_t *picker = calloc(1, sizeof(*picker));
  if (!picker || !(picker->items = malloc(MAX_ITEMS * sizeof(item_t)))) {
    free(picker);
    return false;
  }
  picker->docked = true;
  form_def_t form = items_all_form;
  form.width = ITEM_LIST_WIDTH;
  form.flags |= WINDOW_NOTITLE | WINDOW_NORESIZE | WINDOW_NOACTIVATE | WINDOW_HIDDEN;
  item_list = create_window_from_form(&form, 0, 0, frame, win_items, frame->hinstance, picker);
  if (!item_list) return false;
  show_window(item_list, false);
  return dock_window(item_list, DOCK_LEFT, DOCK_EDGE(DOCK_LEFT), DOCK_NOFLOAT | DOCK_RESIZABLE, ITEM_LIST_WIDTH, ITEM_LIST_WIDTH);
}

void sync_palette(bool visible) {
  if (!is_window(item_list)) return;
  picker_t *picker = item_list->userdata;
  picker->selected = find_item(picker, held_item());
  describe(item_list);
  if (window_has_state(item_list, WINDOW_STATE_VISIBLE) != visible) show_window(item_list, visible);
}

void show_all_items(game_t *game) {
  item_t item;
  bool captured = free_mouse(game);
  if (choose_item(game->state.window, PickAny, &item)) take_item(game, &item);
  grab_mouse(game, captured);
}
