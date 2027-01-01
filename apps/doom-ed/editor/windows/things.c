#include <editor/editor.h>
#include <mapview/sprites.h>
#include <apps/doom-ed/things.h>

#include <profiles/catalog.h>

#define GROUP(code, color, label) {code, color, label},
#define THING(...)
static const ed_thinggroup_t hexen_groups[] = {
#include <profiles/hexen.def>
};
static const ed_thinggroup_t doom_groups[] = {
#include <profiles/doom2.def>
};
static const ed_thinggroup_t strife_groups[] = {
#include <profiles/strife.def>
};
#undef GROUP
#undef THING

#define GROUP(...)
#define THING(...) {__VA_ARGS__},
static const ed_thing_t hexen_things[] = {
#include <profiles/hexen.def>
};
static const ed_thing_t doom_things[] = {
#include <profiles/doom2.def>
};
static const ed_thing_t strife_things[] = {
#include <profiles/strife.def>
};
#undef GROUP
#undef THING

typedef struct {
  const char *name;
  const ed_thinggroup_t *groups;
  const ed_thing_t *things;
  int group_count, count;
} thing_catalog_t;

#define CATALOG(name, game) {name, game##_groups, game##_things, ARRAY_LEN(game##_groups), ARRAY_LEN(game##_things)}
static const thing_catalog_t doom = CATALOG("Doom II", doom);
static const thing_catalog_t hexen = CATALOG("Hexen", hexen);
static const thing_catalog_t strife = CATALOG("Strife", strife);
#undef CATALOG
static const thing_catalog_t *catalog = &doom;
enum { MAX_CATALOG = MAX(ARRAY_LEN(hexen_things), MAX(ARRAY_LEN(doom_things), ARRAY_LEN(strife_things))) };
static uint16_t by_type[MAX_CATALOG];

static int compare_type(const void *a, const void *b) {
  return catalog->things[*(const uint16_t *)a].doomednum - catalog->things[*(const uint16_t *)b].doomednum;
}

const char *thing_catalog_name(void) {
  return catalog->name;
}

const char *select_thing_catalog(void) {
  if (find_lump_num("SCRIPT00") >= 0 || find_lump_num("ENDSTRF") >= 0) catalog = &strife;
  else if (find_lump_num("BEHAVIOR") >= 0) catalog = &hexen;
  else catalog = &doom;
  for (int i = 0; i < catalog->count; i++) by_type[i] = i;
  qsort(by_type, catalog->count, sizeof(*by_type), compare_type);
  return catalog->name;
}

#define THING_LABEL_HEIGHT 28
#define THING_CELL_WIDTH 78
#define THING_CELL_HEIGHT (THING_SIZE + THING_LABEL_HEIGHT)

typedef struct {
  const sprite_t *sprite;
  const ed_thing_t *thing;
} thing_tile_t;

typedef struct {
  int count;
  int selected;
  bool text_only;
  thing_tile_t tiles[MAX_CATALOG];
} thing_grid_t;

irect16_t fit_sprite(const sprite_t *sprite, const irect16_t *target);

static const char *tree_name(uint16_t type) {
  if (type == THING_APPLE_TREE) return "Apple tree";
  if (type == THING_PICKED_TREE) return "Picked tree";
  if (type == THING_CHERRY_TREE) return "Cherry tree";
  return NULL;
}

static const ed_thing_t *find_thing(uint16_t type) {
  int lo = 0, hi = catalog->count;
  while (lo < hi) {
    int mid = lo + (hi - lo) / 2;
    const ed_thing_t *item = &catalog->things[by_type[mid]];
    if (item->doomednum == type) return item;
    if (item->doomednum < type) lo = mid + 1;
    else hi = mid;
  }
  return NULL;
}

const char *thing_sprite_name(uint16_t type) {
  const char *tree = tree_name(type);
  const ed_thing_t *item = tree ? NULL : find_thing(type);
  return item ? item->sprite : tree;
}

const char *thing_name(uint16_t type) {
  const char *tree = tree_name(type);
  const ed_thing_t *item = tree ? NULL : find_thing(type);
  return item ? item->name : tree;
}

static int thing_columns(const thing_grid_t *grid, int width) {
  return grid && grid->text_only ? 1 : MAX(1, width / THING_CELL_WIDTH);
}

static int thing_cell_height(const thing_grid_t *grid) {
  return grid && grid->text_only ? 24 : THING_CELL_HEIGHT;
}

static irect16_t thing_cell(int index, int columns, int width, int height) {
  int col = index % columns;
  int left = width * col / columns;
  return R(left, index / columns * height,
           width * (col + 1) / columns - left, height);
}

static void thing_grid_set_category(window_t *win, int category) {
  thing_grid_t *grid = win->userdata;
  grid->count = 0;
  grid->selected = 0;
  grid->text_only = true;
  for (int i = 0; i < catalog->count; i++) {
    const ed_thing_t *thing = &catalog->things[i];
    if (thing->code1 != catalog->groups[category].code) continue;
    const sprite_t *sprite = thing->sprite ? find_sprite(thing->sprite) : NULL;
    if (sprite) grid->text_only = false;
    grid->tiles[grid->count++] = (thing_tile_t){sprite, thing};
  }
  window_set_scroll_content(win, 0, 0, R(0, 0, 0, 0), R(0, 0, 0, 0));
  send_message(win, evVScroll, 0, NULL);
}

static result_t thing_grid_choose(window_t *win, const thing_grid_t *grid, int index) {
  if (index < 0 || index >= grid->count) return false;
  return send_message(get_root_window(win), evCommand, MAKEDWORD(win->id, btnClicked),
                      (void *)grid->tiles[index].thing);
}

// Centre a name on up to two lines, broken between words.
static void draw_thing_label(const char *name, irect16_t box, uint32_t color) {
  char lines[2][64];
  int width = box.w - 4, height = text_char_height("Caption"), split = 0;
  if (text_strwidth("Caption", name) > width)
    for (int i = 0; name[i]; i++)
      if (name[i] == ' ' && text_strnwidth("Caption", name, i) <= width) split = i;
  int count = split ? 2 : 1;
  if (split) snprintf(lines[0], sizeof(lines[0]), "%.*s", split, name);
  text_ellipsize("Caption", name + (split ? split + 1 : 0), width, lines[count - 1], sizeof(lines[0]));
  int y = box.y + MAX(0, (box.h - count * height) / 2);
  for (int i = 0; i < count; i++)
    draw_text("Caption", lines[i], box.x + (box.w - text_strwidth("Caption", lines[i])) / 2, y + i * height, color);
}

static result_t win_thing_grid(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  thing_grid_t *grid = win->userdata;
  irect16_t client = get_client_rect(win);
  int columns = thing_columns(grid, client.w);
  int height = thing_cell_height(grid);
  switch (msg) {
    case evCreate:
      win->userdata = calloc(1, sizeof(thing_grid_t));
      return win->userdata != NULL;
    case evDestroy:
      free(grid);
      win->userdata = NULL;
      return true;
    case evMeasureScrollContent: {
      layout_measure_t *measure = lparam;
      int columns = thing_columns(grid, measure->avail_w);
      measure->desired_h = grid ? (grid->count + columns - 1) / columns * height : 0;
      return true;
    }
    case evPaint: {
      if (!grid) return false;
      int scroll = get_scroll_pos(win, SB_VERT);
      int first = MAX(0, scroll / height) * columns;
      for (int i = first; i < grid->count; i++) {
        irect16_t tile = window_scroll_rect_to_client(win, thing_cell(i, columns, client.w, height));
        if (tile.y >= client.h) break;
        const thing_tile_t *item = &grid->tiles[i];
        ctrl_state_t state = i == grid->selected ? CTRL_SELECTED : CTRL_NORMAL;
        if (i == grid->selected) theme_draw_in(win, THEME_PART_ICON_CELL, tile, state);
        if (item->sprite) {
          irect16_t image = fit_sprite(item->sprite, &R(tile.x, tile.y, tile.w, THING_SIZE));
          draw_rect(item->sprite->texture, image);
        }
        draw_thing_label(item->thing->name, grid->text_only ? tile :
                         R(tile.x, tile.y + THING_SIZE, tile.w, THING_LABEL_HEIGHT),
                         theme_foreground_in(win, THEME_PART_ICON_CELL, state));
      }
      return true;
    }
    case evLeftButtonUp: {
      int x = (int16_t)LOWORD(wparam);
      int y = (int16_t)HIWORD(wparam);
      if (!grid || x < 0 || x >= client.w || y < 0) return false;
      int col = 0;
      while (col + 1 < columns && x >= client.w * (col + 1) / columns) col++;
      int index = y / height * columns + col;
      if (index >= grid->count) return false;
      grid->selected = index;
      invalidate_window(win);
      return thing_grid_choose(win, grid, grid->selected);
    }
    case evKeyDown: {
      if (!grid || !grid->count) return false;
      int index = grid->selected;
      switch (wparam) {
        case AX_KEY_LEFTARROW: index--; break;
        case AX_KEY_RIGHTARROW: index++; break;
        case AX_KEY_UPARROW: index -= columns; break;
        case AX_KEY_DOWNARROW: index += columns; break;
        case AX_KEY_ENTER:
        case AX_KEY_SPACE: return thing_grid_choose(win, grid, index);
        default: return false;
      }
      grid->selected = MAX(0, MIN(grid->count - 1, index));
      window_ensure_rect_visible(win, thing_cell(grid->selected, columns, client.w, height), SB_VERT);
      invalidate_window(win);
      return true;
    }
  }
  return false;
}

static result_t win_things(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  window_t *category = get_window_item(win, ID_THINGS_CATEGORY);
  window_t *grid = get_window_item(win, ID_THINGS_GRID);
  switch (msg) {
    case evCreate: {
      int initial = 0;
      bool can_place = false;
#ifdef DOOM_ED_LUA
      can_place = !(win->flags & WINDOW_DIALOG);
#endif
      show_window(get_window_item(win, ID_THINGS_RESIDENT), can_place);
      if (!category || !grid || !grid->userdata) return false;
      for (int i = 0; i < catalog->group_count; i++) {
        if (lparam && catalog->groups[i].code == *(char *)lparam) initial = i;
        send_message(category, cbAddString, 0, (void *)ui_tr(catalog->groups[i].name));
      }
      send_message(category, cbSetCurrentSelection, initial, NULL);
      thing_grid_set_category(grid, initial);
      return true;
    }
    case evCommand:
#ifdef DOOM_ED_LUA
      if (wparam == MAKEDWORD(ID_THINGS_RESIDENT, btnClicked)) {
        editor_state_t *editor = get_editor();
        if (!editor) return false;
        editor->selected_thing_type = catalog == &strife ? 65 : catalog == &hexen ? 2 : 3004;
        set_selection_mode(editor, EditModeThings);
        editor->placing_resident = true;
        set_focus(editor->window);
        return true;
      }
#endif
      if (wparam == MAKEDWORD(ID_THINGS_CATEGORY, cbSelectionChange)) {
        int selected = send_message(category, cbGetCurrentSelection, 0, NULL);
        if (selected >= 0 && selected < catalog->group_count && grid && grid->userdata)
          thing_grid_set_category(grid, selected);
        return true;
      }
      if (wparam == MAKEDWORD(ID_THINGS_GRID, btnClicked)) {
        const ed_thing_t *thing = lparam;
        if (win->flags & WINDOW_DIALOG) {
          end_dialog(win, (uint32_t)thing->doomednum + 1);
        } else {
          editor_state_t *editor = get_editor();
          if (editor) {
            editor->selected_thing_type = thing->doomednum;
            set_selection_mode(editor, EditModeThings);
            invalidate_window(editor->window);
          }
        }
        return true;
      }
      return false;
  }
  return false;
}

window_t *create_thing_palette(hinstance_t instance, int x, int y, int height) {
  register_window_class(&(fe_component_desc_t){
    .class_name = "win_thing_grid", .name_prefix = "THING_GRID", .toolbar_icon = "cube",
    .default_size = {144, 256}, .capabilities = FE_COMPONENT_PLACEABLE, .proc = win_thing_grid
  });
  form_def_t palette = things_things_form;
  palette.height = MAX(140, height);
  return create_window_from_form(&palette, x, y, NULL, win_things, instance, NULL);
}

uint16_t select_thing_type(window_t *owner, char group) {
  uint32_t result = show_dialog_from_form_ex(&things_things_form, NULL, owner,
                                             WINDOW_DIALOG | WINDOW_NOTRAYBUTTON,
                                             win_things, &group);
  return result && result <= UINT16_MAX ? (uint16_t)(result - 1) : UINT16_MAX;
}
