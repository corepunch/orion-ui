#include <editor/resident.h>
#ifdef DOOM_ED_LUA
#include <math.h>

// Trace eye to eye. An open portal must include the ray at its crossing height.
static bool clear_path(const map_data_t *map, const player_t *p, const mapthing_t *thing) {
  float dx = thing->x - p->x, dy = thing->y - p->y;
  float dz = map->sectors[thing->sector_index].floorheight + thing->height + EYE_HEIGHT - p->z;
  if (fabsf(dz) > 80) return false;
  for (int i = 0; i < map->num_linedefs; i++) {
    const maplinedef_t *line = map->linedefs + i;
    mapvertex_t a = map->vertices[line->start], b = map->vertices[line->end];
    float sx = b.x - a.x, sy = b.y - a.y;
    float det = dx * sy - dy * sx;
    if (!det) continue;
    float ax = a.x - p->x, ay = a.y - p->y;
    float t = (ax * sy - ay * sx) / det;
    if (t <= 0 || t >= 1) continue;
    float u = (ax * dy - ay * dx) / det;
    if (u < 0 || u > 1) continue;
    float z = p->z + dz * t;
    for (int j = 0; j < 2; j++) {
      if (line->sidenum[j] == UINT16_MAX) return false;
      const mapsector_t *room = &map->sectors[map->sidedefs[line->sidenum[j]].sector];
      if (z <= room->floorheight || z >= room->ceilingheight) return false;
    }
  }
  return true;
}

// A shared clock lets us skip the entire orchard until the next apple tree is due.
uint32_t growth_remaining(const game_t *game, const resident_t *tree) {
  uint32_t interval = inventory_intervals(game->item_script).regrow_ms;
  uint32_t age = game->growth_clock_ms - tree->picked_at_ms;
  return age < interval ? interval - age : 0;
}

void refresh_growth(game_t *game) {
  game->growth_wait_ms = 0;
  if (!inventory_intervals(game->item_script).regrow_ms) return;
  for (resident_t *r = game->residents; r; r = r->next) {
    if (r->index < 0 || r->index >= game->map.num_things) continue;
    mapthing_t *tree = &game->map.things[r->index];
    if (tree->type != THING_PICKED_TREE) continue;
    uint32_t left = growth_remaining(game, r);
    if (!left) tree->type = THING_APPLE_TREE;
    else if (!game->growth_wait_ms || left < game->growth_wait_ms) game->growth_wait_ms = left;
  }
}

void advance_world_time(game_t *game, uint32_t elapsed_ms) {
  if (!elapsed_ms || game->talking) return;
  uint32_t period = inventory_intervals(game->item_script).hunger_ms;
  if (game->inventory.fullness && period) {
    uint64_t elapsed = (uint64_t)game->hunger_elapsed_ms + elapsed_ms;
    if (elapsed >= period) {
      uint64_t loss = elapsed / period;
      game->inventory.fullness = loss >= game->inventory.fullness ? 0 : game->inventory.fullness - loss;
      elapsed %= period;
    }
    game->hunger_elapsed_ms = game->inventory.fullness ? elapsed : 0;
  }
  if (game->growth_wait_ms) {
    game->growth_clock_ms += elapsed_ms;
    if (elapsed_ms >= game->growth_wait_ms) refresh_growth(game);
    else game->growth_wait_ms -= elapsed_ms;
  }
}

resident_t *nearby_resident(const game_t *game) {
  if (!game->residents) return NULL;
  const player_t *p = &game->player;
  const map_data_t *map = &game->map;
  float angle = p->angle * (float)(M_PI / 180.0);
  float fx = -cosf(angle), fy = sinf(angle);
  float best = 0, nearest = 0;
  resident_t *target = NULL;
  for (resident_t *r = game->residents; r; r = r->next) {
    if (r->index < 0 || r->index >= map->num_things) continue;
    const mapthing_t *thing = &map->things[r->index];
    if (thing->sector_index < 0 || thing->sector_index >= map->num_sectors) continue;
    float dx = thing->x - p->x, dy = thing->y - p->y;
    float d2 = dx * dx + dy * dy, dot = dx * fx + dy * fy;
    if (d2 > 128 * 128 || dot <= 0 || dot * dot < 0.75f * d2) continue;
    // Prefer the object under the crosshair, breaking angular ties by distance.
    float aim = dot * dot / d2;
    if (target && (aim < best || (aim == best && d2 >= nearest))) continue;
    if (!clear_path(map, p, thing)) continue;
    best = aim;
    nearest = d2;
    target = r;
  }
  return target;
}
#endif
