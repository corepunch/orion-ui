#include <mapview/map.h>

uint16_t add_thing(map_data_t *map, mapthing_t thing) {
  if (map->num_things >= UINT16_MAX) return UINT16_MAX;
  mapthing_t *items = realloc(map->things, (map->num_things + 1) * sizeof(*items));
  if (!items) return UINT16_MAX;
  map->things = items;
  items[map->num_things] = thing;
  return map->num_things++;
}

#ifdef DOOM_ED_LUA
static bool too_close(float x, float y, float radius) {
  return x*x + y*y < radius*radius;
}

bool prepare_tree(const game_t *game, int speaker, int type, int dx, int dy, mapthing_t *tree) {
  const map_data_t *map = &game->map;
  if (speaker < 0 || speaker >= map->num_things || map->num_things >= UINT16_MAX) return false;
  const mapthing_t *origin = &map->things[speaker];
  int x = origin->x + dx, y = origin->y + dy, sector = origin->sector_index;
  if (x < INT16_MIN || x > INT16_MAX || y < INT16_MIN || y > INT16_MAX ||
      !point_in_sector(map, x, y, sector)) return false;
  const mapsector_t *room = &map->sectors[sector];
  if (room->ceilingheight - room->floorheight < TREE_HEIGHT ||
      too_close(x - game->player.x, y - game->player.y, 24)) return false;
  for (int i = 0; i < map->num_things; i++) {
    const mapthing_t *other = &map->things[i];
    int radius = apple_tree(other->type) || other->type == THING_CHERRY_TREE ? 48 : 32;
    if (too_close(x - other->x, y - other->y, radius)) return false;
  }
  *tree = (mapthing_t){.x=x, .y=y, .type=type, .options=7, .sector_index=sector};
  return true;
}
#endif
