#pragma once
#ifdef DOOM_ED_LUA
#include <mapview/game_script.h>

typedef struct resident_s {
  int index;
  char *source;
  game_script_t *script;
  struct resident_s *next;
} resident_t;

bool install_harvest(game_t *game, int first);
void edit_inventory_script(game_t *game);
void draw_inventory(game_t *game, irect16_t client);
void cleanup_inventory(void);
bool inventory_click(game_t *game, irect16_t client, int x, int y);
void use_inventory_item(game_t *game);
bool edit_resident_script(window_t *owner, char **source);
void edit_conversation(game_t *game, int index, window_t *owner);
void free_residents(game_t *game);
resident_t *nearby_resident(const game_t *game);
void converse(window_t *owner, resident_t *resident);
#endif
