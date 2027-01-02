#include <editor/editor.h>
#include <editor/items.h>
#include <editor/tool_art.h>
#include <mapview/sprites.h>
#include <orion/user/svg_icon_loader.h>
#include <ctype.h>

hotbar_t g_hotbar = {.held = -1};

// Game files shorten every picture's name. The longest matching prefix wins.
static const struct { const char *prefix, *label; } words[] = {
  {"ABAD", "Ruined wall"}, {"ALN", "Alien wall"}, {"ALIEN", "Alien wall"}, {"ALTAR", "Altar"}, {"ASHWALL", "Ash wall"},
  {"BANR", "Banner"}, {"BIGBRIK", "Big brick"}, {"BIGDOOR", "Big door"}, {"BIGSTN", "Big stone"}, {"BLODRIP", "Blood drip"}, {"BLOOD", "Blood"},
  {"BLAKWAL", "Black wall"}, {"BLACK", "Black"}, {"BOOKS", "Bookshelf"}, {"BRICK", "Brick"}, {"BRKBRN", "Brown brick"},
  {"BRKGRY", "Gray brick"}, {"BRK", "Brick"}, {"BRNSMAL", "Small brown panel"}, {"BRONZE", "Bronze"},
  {"BROWN", "Brown wall"}, {"BRASS", "Brass"}, {"BSTONE", "Brown stone"}, {"CASTLE", "Castle wall"}, {"CAVE", "Cave wall"},
  {"CARPET", "Carpet"}, {"CEIL", "Ceiling"}, {"CEMENT", "Cement"}, {"CHAP", "Chapel wall"}, {"CLOCK", "Clock"},
  {"COMP", "Computer"}, {"CONCR", "Concrete"}, {"CONS", "Console"}, {"CRACKLE", "Cracked lava"}, {"CRAT", "Crate"},
  {"DEM", "Demon tile"}, {"DIRT", "Dirt"}, {"DOOR", "Door"}, {"DOR", "Door"}, {"D_", "Door"}, {"EXIT", "Exit"},
  {"FIRELAV", "Lava"}, {"FIRE", "Fire wall"}, {"FLAT", "Floor"}, {"FLOOR", "Floor"}, {"FOREST", "Forest"},
  {"FWATER", "Water"}, {"GATE", "Gate"}, {"GLASS", "Glass"}, {"GRASS", "Grass"}, {"GRATE", "Grate"}, {"GRAVE", "Gravestone"},
  {"GRAVEL", "Gravel"}, {"GRAY", "Gray wall"}, {"GRNROCK", "Green rock"}, {"GRNLITE", "Green light"}, {"GSTONE", "Green stone"},
  {"GST", "Green stone"}, {"HWATR", "Water"}, {"ICE", "Ice"}, {"IRON", "Iron"}, {"LAVA", "Lava"}, {"LITE", "Light"},
  {"LIGHT", "Light"}, {"MARB", "Marble"}, {"METAL", "Metal"}, {"METL", "Metal"}, {"MFLR", "Stone floor"}, {"MID", "Grille"},
  {"MODWALL", "Modern wall"}, {"MONK", "Monk"}, {"MOSS", "Mossy stone"}, {"MOSWAL", "Mossy wall"}, {"NUKAGE", "Green slime"},
  {"NUKE", "Slime wall"}, {"PAN", "Wood panel"}, {"PAVE", "Pavement"}, {"PILLAR", "Pillar"}, {"PIP", "Pipes"}, {"PLAT", "Lift"},
  {"PLYWOD", "Plywood"}, {"PWATR", "Water"}, {"REDWALL", "Red wall"}, {"ROCKRED", "Red rock"}, {"REDROK", "Red rock"},
  {"ROCK", "Rock"}, {"RROCK", "Rock"}, {"SEWER", "Sewer"}, {"SFALL", "Slime fall"}, {"BFALL", "Blood fall"},
  {"SFLR", "Snake floor"}, {"SHAWN", "Silver panel"}, {"SILVER", "Silver"}, {"SKIN", "Skin"}, {"SKY", "Sky"},
  {"SLIME", "Slime"}, {"SPACE", "Space wall"}, {"SP_", "Evil wall"}, {"STAIR", "Stairs"}, {"STARTAN", "Tan panel"},
  {"STARBR", "Brown panel"}, {"STARG", "Gray panel"}, {"STEEL", "Steel"}, {"STEP", "Step"}, {"STONE", "Stone"},
  {"STUCCO", "Plaster"}, {"PLASTR", "Plaster"}, {"SUPPORT", "Support beam"}, {"SWAMP", "Swamp wall"}, {"SW", "Switch"},
  {"TANROCK", "Tan rock"}, {"TEK", "Tech wall"}, {"TECH", "Tech floor"}, {"TILE", "Tiles"}, {"TLITE", "Ceiling light"},
  {"TOMB", "Tomb"}, {"VILL", "Village wall"}, {"VWATR", "Water"}, {"WALSTN", "Stone wall"}, {"WALTEK", "Tech wall"},
  {"WALCAV", "Cave wall"}, {"WASTE", "Desert wall"}, {"WATR", "Water"}, {"WEB", "Spider web"}, {"WIND", "Window"},
  {"WOOD", "Wood"}, {"X_FIRE", "Lava"}, {"X_WATER", "Water"}, {"X_SWMP", "Swamp"}, {"X_", "Liquid"},
  {"ZIMMER", "Rough rock"}, {"ZZWOLF", "Castle brick"}, {"ZZZFACE", "Face"},
};

static const char *add_word(const char *label, const char *rest, char *text, size_t size) {
  char tail[9];
  snprintf(tail, sizeof(tail), "%.8s", rest + (*rest == '_'));
  for (char *c = tail; *c; c++) if (*c == '_') *c = '-';
  snprintf(text, size, *tail ? "%s %s" : "%s", ui_tr(label), tail);
  return text;
}

const char *picture_label(const char *source, char *text, size_t size) {
  char name[9];
  snprintf(name, sizeof(name), "%.8s", source);
  for (int pass = 0; pass < 2; pass++) {
    // Strife and Hexen start every floor's name with F_ or P_.
    const char *start = name + (pass && (name[0] == 'F' || name[0] == 'P') && name[1] == '_' ? 2 : 0);
    if (pass && isdigit((unsigned char)*start)) return add_word("Floor", start, text, size);
    const char *best = NULL, *rest = start;
    for (size_t i = 0; i < ARRAY_LEN(words); i++) {
      size_t length = strlen(words[i].prefix);
      if (length <= (size_t)(rest - start) || strncmp(start, words[i].prefix, length)) continue;
      best = words[i].label;
      rest = start + length;
    }
    if (best) return add_word(best, rest, text, size);
  }
  snprintf(text, size, "%s", name);
  return text;
}

item_t picture_item(item_kind_t kind, const char *name) {
  item_t item = {.kind = kind};
  snprintf(item.name, sizeof(item.name), "%.8s", name);
  return item;
}

bool same_item(const item_t *a, const item_t *b) {
  return a->kind == b->kind && a->type == b->type && !strcmp(a->name, b->name);
}

const char *item_label(const item_t *item, char *text, size_t size) {
  const char *name = NULL;
  switch (item->kind) {
    case ItemRoom: name = ui_tr("Room"); break;
    case ItemDoor: name = ui_tr("Door"); break;
    case ItemCorners: name = ui_tr("Corners"); break;
    case ItemWall:
    case ItemFloor: return picture_label(item->name, text, size);
    case ItemThing: name = thing_name(item->type); break;
    default: name = ui_tr("Empty"); break;
  }
  if (name) snprintf(text, size, "%s", name);
  else snprintf(text, size, ui_tr("Object %d"), item->type);
  return text;
}

const char *item_code(const item_t *item) {
  const char *sprite = item->kind == ItemThing ? thing_sprite_name(item->type) : NULL;
  return item->kind == ItemThing ? sprite ? sprite : "" : item->name;
}

static void draw_picture(int texture, int width, int height, irect16_t box) {
  float scale = MIN(2.0f, MIN((float)box.w / width, (float)box.h / height));
  int w = MAX(1, width * scale), h = MAX(1, height * scale);
  draw_rect(texture, R(box.x + (box.w - w) / 2, box.y + (box.h - h) / 2, w, h));
}

uint32_t create_pixel_picture(const char *const *rows, int size, const char *colors, const uint32_t *palette) {
  uint8_t rgba[32 * 32][4] = {0};
  if (size > 32) return 0;
  for (int i = 0; i < size * size; i++) {
    char letter = rows[i / size][i % size];
    const char *color = letter ? strchr(colors, letter) : NULL;
    if (!color) continue;
    uint32_t c = palette[color - colors];
    rgba[i][0] = c >> 16;
    rgba[i][1] = c >> 8;
    rgba[i][2] = c;
    rgba[i][3] = 255;
  }
  GLuint texture;
  R_GpuGenTextures(1, &texture);
  R_GpuBindTexture(GL_TEXTURE_2D, texture);
  R_GpuTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  R_GpuTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  R_GpuTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
  return texture;
}

static GLuint tool_textures[ARRAY_LEN(tool_art)];

void cleanup_items(void) {
  R_GpuDeleteTextures(ARRAY_LEN(tool_textures), tool_textures);
  memset(tool_textures, 0, sizeof(tool_textures));
}

void draw_item(const item_t *item, irect16_t box, uint32_t ink) {
  const char *name = item->kind == ItemThing ? thing_sprite_name(item->type) : NULL;
  sprite_t *sprite = name ? find_sprite(name) : NULL;
  const mapside_texture_t *picture = item->kind == ItemWall ? get_texture(item->name) :
                                     item->kind == ItemFloor ? get_flat_texture(item->name) : NULL;
  if (sprite) {
    draw_picture(sprite_texture(sprite), sprite->width, sprite->height, box);
  } else if (picture) {
    draw_picture(picture->texture, picture->width, picture->height, box);
  } else if (item->kind >= ItemRoom && item->kind <= ItemCorners) {
    GLuint *texture = &tool_textures[item->kind];
    if (!*texture) *texture = create_pixel_picture(tool_art[item->kind], TOOL_ART_SIZE, tool_colors, tool_palette);
    draw_picture(*texture, TOOL_ART_SIZE, TOOL_ART_SIZE, box);
  } else if (item->kind == ItemThing) {   // An object without a sprite
    sysicon_resolved_t icon;
    if (sysicon_resolve_size("cube", 24, &icon))
      draw_sprite_region(icon.tex, R(box.x + (box.w - 24) / 2, box.y + (box.h - 24) / 2, 24, 24),
                         UV_RECT(icon.u0, icon.v0, icon.u1, icon.v1), ink, 0);
  }
}

// The first picture present in the loaded game wins.
static item_t first_picture(item_kind_t kind, const char *const *names, size_t count, const char *fallback) {
  for (size_t i = 0; i < count; i++)
    if (kind == ItemWall ? get_texture(names[i]) : get_flat_texture(names[i])) return picture_item(kind, names[i]);
  return picture_item(kind, fallback);
}

void init_hotbar(void) {
  static const char *const walls[] = {"STONE3", "FOREST01", "BRKGRY01"};
  static const char *const floors[] = {"FLOOR4_8", "F_012", "F_CAVE01"};
  static const uint16_t doom[] = {3001, 3004, 2001, 2012, 5}, hexen[] = {10030, 107, 8010, 81, 8031},
                        strife[] = {3002, 3004, 2002, 2012, 13};
  const char *game = thing_catalog_name();
  const uint16_t *things = !strcmp(game, "Hexen") ? hexen : !strcmp(game, "Strife") ? strife : doom;
  g_hotbar = (hotbar_t){.held = -1, .slots = {
    {.kind = ItemRoom}, {.kind = ItemDoor},
    first_picture(ItemWall, walls, ARRAY_LEN(walls), get_selected_texture()),
    first_picture(ItemFloor, floors, ARRAY_LEN(floors), get_selected_flat_texture()),
  }};
  for (int i = 0; i < 5; i++) g_hotbar.slots[4 + i] = (item_t){.kind = ItemThing, .type = things[i]};
}

const item_t *held_item(void) {
  static const item_t nothing;
  return g_hotbar.held < 0 ? &nothing : &g_hotbar.slots[g_hotbar.held];
}

void apply_item(game_t *game) {
  static const int modes[] = {
    [ItemNone] = EditModeSelect, [ItemRoom] = EditModeRoom, [ItemDoor] = EditModeDoor, [ItemCorners] = EditModeVertices,
    [ItemWall] = EditModeFloors, [ItemFloor] = EditModeFloors, [ItemThing] = EditModeThings
  };
  const item_t *item = held_item();
  // New rooms use the pictures held last.
  if (item->kind == ItemWall) set_selected_texture(item->name);
  if (item->kind == ItemFloor) set_selected_flat_texture(item->name);
  if (!game) return;
  set_selection_mode(&game->state, modes[item->kind]);
  invalidate_window(game->state.window);
}

void hold_slot(game_t *game, int slot) {
  g_hotbar.held = slot == g_hotbar.held || slot < 0 ? -1 : slot;
  apply_item(game);
}

void take_item(game_t *game, const item_t *item) {
  for (int i = 0; i < HOTBAR_SIZE; i++) {
    if (!same_item(&g_hotbar.slots[i], item)) continue;
    g_hotbar.held = i;
    apply_item(game);
    return;
  }
  if (g_hotbar.held < 0) g_hotbar.held = HOTBAR_SIZE - 1;
  // Keep the building tools at hand when copying something from the world.
  while (g_hotbar.held < HOTBAR_SIZE - 1 && g_hotbar.slots[g_hotbar.held].kind <= ItemCorners &&
         g_hotbar.slots[g_hotbar.held].kind != ItemNone) g_hotbar.held++;
  g_hotbar.slots[g_hotbar.held] = *item;
  apply_item(game);
}
