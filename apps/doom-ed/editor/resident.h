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
bool edit_resident_script(window_t *owner, char **source);
void edit_conversation(game_t *game, int index, window_t *owner);
void free_residents(game_t *game);
resident_t *nearby_resident(const game_t *game);
void converse(window_t *owner, resident_t *resident);
#endif
