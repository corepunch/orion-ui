#include <editor/editor.h>
#include <editor/geometry.h>
#include <math.h>

// Play borrows the map. end_play() puts it back, except for what the player chose to keep.
enum { MAX_CLIMB = 24, BODY_HEIGHT = 56, USE_RANGE = 64, MAX_STRIDE = 1 };
static const float door_speed = 70, door_wait = 4.3f;

typedef struct door_s {
  int sector;
  float height, wait;
  bool closing;
  struct door_s *next;
} door_t;

static mapsector_t *side_sector(const map_data_t *map, const maplinedef_t *line, int side) {
  return &map->sectors[map->sidedefs[line->sidenum[side]].sector];
}

static float line_distance(const map_data_t *map, const maplinedef_t *line, float x, float y, float *cx, float *cy) {
  float t;
  mapvertex_t a = map->vertices[line->start], b = map->vertices[line->end];
  return sqrtf(closest_point_on_line(x, y, a.x, a.y, b.x, b.y, cx, cy, &t));
}

static bool passable(const map_data_t *map, const maplinedef_t *line, float feet, int *floor) {
  if (line->sidenum[0] == UINT16_MAX || line->sidenum[1] == UINT16_MAX || (line->flags & LINE_BLOCKING)) return false;
  const mapsector_t *a = side_sector(map, line, 0), *b = side_sector(map, line, 1);
  *floor = MAX(a->floorheight, b->floorheight);
  int top = MIN(a->ceilingheight, b->ceilingheight);
  return top - *floor >= BODY_HEIGHT && top - feet >= BODY_HEIGHT && *floor - feet <= MAX_CLIMB;
}

// Slide along whatever stops the step. Moving away from a wall is always allowed.
static void step(game_t *game, float dx, float dy) {
  const map_data_t *map = &game->map;
  player_t *player = &game->player;
  for (int attempt = 0; attempt < 3; attempt++) {
    float x = player->x + dx, y = player->y + dy, nx = 0, ny = 0, nearest = P_RADIUS;
    const mapsector_t *under = find_player_sector(map, x, y);
    float feet = under ? under->floorheight : game->feet;
    for (int i = 0; i < map->num_linedefs; i++) {
      const maplinedef_t *line = &map->linedefs[i];
      float cx, cy, ox, oy;
      float distance = line_distance(map, line, x, y, &cx, &cy);
      if (distance >= P_RADIUS) continue;
      int floor;
      if (passable(map, line, game->feet, &floor)) {
        feet = MAX(feet, floor);
        continue;
      }
      float before = line_distance(map, line, player->x, player->y, &ox, &oy);
      if (distance >= before || distance > nearest || before < 0.001f) continue;
      nearest = distance;
      nx = (player->x - ox) / before;
      ny = (player->y - oy) / before;
    }
    if (!nx && !ny) {
      player->x = x;
      player->y = y;
      game->feet = feet;
      return;
    }
    float into = dx * nx + dy * ny;
    dx -= nx * into * 1.001f;
    dy -= ny * into * 1.001f;
    if (into >= 0 || dx * dx + dy * dy < 1e-6f) return;
  }
}

static bool standing_in(const game_t *game, int sector) {
  const map_data_t *map = &game->map;
  if (find_player_sector(map, game->player.x, game->player.y) == &map->sectors[sector]) return true;
  for (int i = 0; i < map->num_linedefs; i++) {
    const maplinedef_t *line = &map->linedefs[i];
    float x, y;
    for (int side = 0; side < 2; side++)
      if (line->sidenum[side] != UINT16_MAX && map->sidedefs[line->sidenum[side]].sector == sector &&
          line_distance(map, line, game->player.x, game->player.y, &x, &y) < P_RADIUS) return true;
  }
  return false;
}

static int open_height(const map_data_t *map, int sector) {
  int height = INT16_MAX;
  for (int i = 0; i < map->num_linedefs; i++) {
    const maplinedef_t *line = &map->linedefs[i];
    if (line->sidenum[0] == UINT16_MAX || line->sidenum[1] == UINT16_MAX) continue;
    int a = map->sidedefs[line->sidenum[0]].sector, b = map->sidedefs[line->sidenum[1]].sector;
    if (a != b && (a == sector || b == sector))
      height = MIN(height, map->sectors[a == sector ? b : a].ceilingheight);
  }
  return height == INT16_MAX ? map->sectors[sector].ceilingheight : height - 4;
}

void play_tick(game_t *game, float seconds, float dx, float dy) {
  int strides = MAX(1, (int)ceilf(hypotf(dx, dy) / MAX_STRIDE));
  if (dx || dy)
    for (int i = 0; i < strides; i++) step(game, dx / strides, dy / strides);

  bool moved = false;
  for (door_t **next = &game->doors; *next;) {
    door_t *door = *next;
    mapsector_t *sector = &game->map.sectors[door->sector];
    int top = open_height(&game->map, door->sector);
    if (door->closing && standing_in(game, door->sector)) door->closing = false;
    if (door->closing) {
      door->height = MAX(door->height - door_speed * seconds, sector->floorheight);
    } else if (door->height < top) {
      door->height = MIN(door->height + door_speed * seconds, top);
      door->wait = door_wait;
    } else if ((door->wait -= seconds) <= 0) {
      door->closing = true;
    }
    if (sector->ceilingheight != (int16_t)door->height) {
      sector->ceilingheight = door->height;
      moved = true;
    }
    if (door->closing && door->height <= sector->floorheight) {
      *next = door->next;
      free(door);
    } else {
      next = &door->next;
    }
  }
  if (moved) rebuild_map(game);
}

// The sector behind the nearest wall in front of the player, when that wall is a closed door.
static int door_ahead(const game_t *game) {
  const map_data_t *map = &game->map;
  const player_t *player = &game->player;
  float angle = player->angle * (float)M_PI / 180;
  float dx = -cosf(angle) * USE_RANGE, dy = sinf(angle) * USE_RANGE, nearest = 1;
  int found = -1;
  for (int i = 0; i < map->num_linedefs; i++) {
    const maplinedef_t *line = &map->linedefs[i];
    mapvertex_t a = map->vertices[line->start], b = map->vertices[line->end];
    float ex = b.x - a.x, ey = b.y - a.y, ax = a.x - player->x, ay = a.y - player->y;
    float cross = dx * ey - dy * ex;
    if (fabsf(cross) < 1e-4f) continue;
    float t = (ax * ey - ay * ex) / cross, u = (ax * dy - ay * dx) / cross;
    if (t < 0 || t > nearest || u < 0 || u > 1) continue;
    int floor;
    bool door = is_door_line(map, line) && cross < 0;   // Cross only from the front, right-hand side.
    if (!door && passable(map, line, game->feet, &floor)) continue;
    nearest = t;
    found = door ? map->sidedefs[line->sidenum[1]].sector : -1;
  }
  return found;
}

static door_t *find_door(const game_t *game, int sector) {
  door_t *door = game->doors;
  while (door && door->sector != sector) door = door->next;
  return door;
}

bool facing_door(const game_t *game) {
  int sector = door_ahead(game);
  if (sector < 0) return false;
  const door_t *door = find_door(game, sector);
  return door ? door->closing : game->map.sectors[sector].ceilingheight < open_height(&game->map, sector);
}

bool use_door(game_t *game) {
  if (!facing_door(game)) return false;
  int sector = door_ahead(game);
  door_t *door = find_door(game, sector);
  if (!door) {
    if (!(door = calloc(1, sizeof(*door)))) return false;
    *door = (door_t){.sector = sector, .height = game->map.sectors[sector].ceilingheight, .next = game->doors};
    game->doors = door;
  }
  door->closing = false;
  return true;
}

void free_doors(game_t *game) {
  while (game->doors) {
    door_t *next = game->doors->next;
    free(game->doors);
    game->doors = next;
  }
}

bool begin_play(game_t *game) {
  const mapsector_t *sector = find_player_sector(&game->map, game->player.x, game->player.y);
  if (game->playing || !sector || !edit_begin(game)) return false;
  game->play_start = game->player;
  game->feet = sector->floorheight;
  game->playing = true;
  return true;
}

void end_play(game_t *game, bool keep) {
  editor_selection_t selected = game->state.selected;
  free_doors(game);
  game->playing = false;
  if (keep) {
    keep_gathered(game);
  } else {
    edit_cancel(game);
    game->state.selected = selected;
  }
  game->player = game->play_start;
}
