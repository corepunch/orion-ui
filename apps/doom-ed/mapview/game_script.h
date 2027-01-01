#ifndef DOOM_ED_GAME_SCRIPT_H
#define DOOM_ED_GAME_SCRIPT_H

#ifdef DOOM_ED_LUA
#include <mapview/map.h>

enum { GAME_SCRIPT_MAX_BYTES = 32768 };

typedef struct game_script_s game_script_t;

game_script_t *game_script_compile(const char *source, size_t length);
game_script_t *game_script_load(const char *path);
// Zero-based sector index. Changes are committed only after a successful event.
bool game_script_enter_sector(game_script_t *script, map_data_t *map, int index);
typedef struct {
  char text[512];
  char answers[4][128];
  int count;
} dialog_page_t;

game_script_t *dialog_compile(const char *source, size_t length, char *error, size_t cap);
// Choice 0 starts a conversation. Subsequent choices are numbered 1..page.count.
typedef struct {
  game_t *game;
  int speaker;
} dialog_world_t;

bool dialog_step(game_script_t *script, int choice, dialog_page_t *page, const dialog_world_t *world);

typedef struct {
  uint32_t hunger_ms, regrow_ms;
} world_intervals_t;

world_intervals_t inventory_intervals(const game_script_t *script);
game_script_t *inventory_compile(const char *source, size_t length, char *error, size_t cap);
bool inventory_use(game_script_t *script, inventory_t *bag, char *message, size_t cap);

void game_script_free(game_script_t *script);
#endif

#endif
