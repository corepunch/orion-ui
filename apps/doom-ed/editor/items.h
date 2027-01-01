#ifndef __EDITOR_ITEMS_H__
#define __EDITOR_ITEMS_H__

#include <mapview/map.h>

typedef enum { ItemNone, ItemRoom, ItemDoor, ItemCorners, ItemWall, ItemFloor, ItemThing } item_kind_t;

typedef struct {
  item_kind_t kind;
  uint16_t type;   // ItemThing
  char name[9];    // ItemWall and ItemFloor
} item_t;

enum { HOTBAR_SIZE = 9 };

// The bar belongs to the editor and is the same in every world. held is -1 with nothing in hand.
typedef struct {
  item_t slots[HOTBAR_SIZE];
  int held;
} hotbar_t;
extern hotbar_t g_hotbar;

void init_hotbar(void);
const item_t *held_item(void);
// Picking the held slot again puts the item away.
void hold_slot(game_t *game, int slot);
// Hold an item that is in the bar already, or put it in the current slot.
void take_item(game_t *game, const item_t *item);
// The Plan view's mode follows the held item.
void apply_item(game_t *game);

item_t picture_item(item_kind_t kind, const char *name);
bool same_item(const item_t *a, const item_t *b);
const char *item_label(const item_t *item, char *text, size_t size);
const char *picture_label(const char *name, char *text, size_t size);
// The name the game files use, for search and for people who know it.
const char *item_code(const item_t *item);
void draw_item(const item_t *item, irect16_t box, uint32_t ink);

typedef enum { PickAny, PickThing, PickPicture } pick_t;
bool choose_item(window_t *owner, pick_t pick, item_t *item);
void show_all_items(game_t *game);

void create_hud(hinstance_t instance);
// The controls stay above the world that owns them and below its dialogs.
void attach_hud(game_t *game);
void sync_hud(game_t *game);
irect16_t map_frame(void);

#endif
