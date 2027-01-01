#include <mapview/bsp.h>

enum {
  BSP_LEAF_SIZE = 8,
  BSP_MIN_CHILD_SIZE = 4,
  BSP_MAX_DEPTH = 16,
};

typedef struct {
  int first_sector;
  int end_sector;
  int right;
  int16_t split;
  uint8_t axis;
} sector_bsp_node_t;

typedef struct sector_bsp_s {
  int num_nodes;
  int *sectors;
  sector_bsp_node_t nodes[];
} sector_bsp_t;

static const int lower_bound[] = {BOXLEFT, BOXBOTTOM};
static const int upper_bound[] = {BOXRIGHT, BOXTOP};

static bool sector_bounds_ready(map_data_t const *map) {
  return map->floors.sectors && map->floors.num_sectors == map->num_sectors &&
         map->floors.num_linedefs == map->num_linedefs;
}

// A box that crosses the split stays at the parent, so each sector is stored
// once and a lookup follows just one child at each split.
static int split_side(int16_t const bbox[4], int axis, int split) {
  if (bbox[upper_bound[axis]] < split)
    return -1;
  if (bbox[lower_bound[axis]] >= split)
    return 1;
  return 0;
}

static void build_node(map_data_t const *map, int first, int end, int depth) {
  sector_bsp_t *bsp = map->bsp;
  sector_bsp_node_t *node = &bsp->nodes[bsp->num_nodes++];
  node->first_sector = first;
  node->end_sector = end;
  node->right = 0;
  if (end - first <= BSP_LEAF_SIZE || depth == BSP_MAX_DEPTH)
    return;

  int bounds_min[2] = {INT16_MAX, INT16_MAX};
  int bounds_max[2] = {INT16_MIN, INT16_MIN};
  for (int i = first; i < end; i++) {
    int16_t const *bbox = map->floors.sectors[bsp->sectors[i]].bbox;
    for (int axis = 0; axis < 2; axis++) {
      bounds_min[axis] = MIN(bounds_min[axis], bbox[lower_bound[axis]]);
      bounds_max[axis] = MAX(bounds_max[axis], bbox[upper_bound[axis]]);
    }
  }

  int axis = bounds_max[1] - bounds_min[1] > bounds_max[0] - bounds_min[0];
  for (int attempt = 0; attempt < 2; attempt++, axis ^= 1) {
    int split = bounds_min[axis] + (bounds_max[axis] - bounds_min[axis] + 1) / 2;
    int left = first;
    int right = end;
    int i = first;
    // Partition into left, crossing, and right ranges in place.
    while (i < right) {
      int sector = bsp->sectors[i];
      int side = split_side(map->floors.sectors[sector].bbox, axis, split);
      if (side < 0) {
        bsp->sectors[i++] = bsp->sectors[left];
        bsp->sectors[left++] = sector;
      } else if (side > 0) {
        bsp->sectors[i] = bsp->sectors[--right];
        bsp->sectors[right] = sector;
      } else {
        i++;
      }
    }

    if (left - first < BSP_MIN_CHILD_SIZE || end - right < BSP_MIN_CHILD_SIZE)
      continue;

    node->first_sector = left;
    node->end_sector = right;
    node->split = split;
    node->axis = axis;
    build_node(map, first, left, depth + 1);
    node->right = bsp->num_nodes;
    build_node(map, right, end, depth + 1);
    return;
  }
}

void destroy_sector_bsp(map_data_t *map) {
  free(map->bsp);
  map->bsp = NULL;
}

void rebuild_sector_bsp(map_data_t *map) {
  destroy_sector_bsp(map);
  if (!sector_bounds_ready(map) || map->num_sectors <= BSP_LEAF_SIZE)
    return;

  size_t count = map->num_sectors;
  // Each leaf in a split tree holds at least BSP_MIN_CHILD_SIZE sectors.
  size_t nodes = 2 * (count / BSP_MIN_CHILD_SIZE) - 1;
  if (nodes > (SIZE_MAX - sizeof(sector_bsp_t)) / sizeof(sector_bsp_node_t))
    return;
  size_t tree_size = sizeof(sector_bsp_t) + nodes * sizeof(sector_bsp_node_t);
  if (count > (SIZE_MAX - tree_size) / sizeof(int))
    return;
  sector_bsp_t *bsp = malloc(tree_size + count * sizeof(int));
  if (!bsp)
    return;
  bsp->num_nodes = 0;
  bsp->sectors = (int *)(bsp->nodes + nodes);
  for (int i = 0; i < map->num_sectors; i++)
    bsp->sectors[i] = i;

  map->bsp = bsp;
  build_node(map, 0, map->num_sectors, 0);
  if (bsp->num_nodes == 1)
    destroy_sector_bsp(map);
}

static bool line_crosses_ray(map_data_t const *map, int x, int y, int line_index, int sector) {
  maplinedef_t const *line = &map->linedefs[line_index];
  bool front = line->sidenum[0] != UINT16_MAX && map->sidedefs[line->sidenum[0]].sector == sector;
  bool back = line->sidenum[1] != UINT16_MAX && map->sidedefs[line->sidenum[1]].sector == sector;
  // A line with the same sector on both sides crosses the ray twice.
  if (front == back)
    return false;

  mapvertex_t const *a = &map->vertices[line->start];
  mapvertex_t const *b = &map->vertices[line->end];
  if ((a->y > y) == (b->y > y)) return false;
  int64_t lhs = ((int64_t)x - a->x) * (b->y - a->y);
  int64_t rhs = ((int64_t)y - a->y) * (b->x - a->x);
  return b->y > a->y ? lhs < rhs : lhs > rhs;
}

bool point_in_sector(map_data_t const *map, int x, int y, int sector) {
  if (sector < 0 || sector >= map->num_sectors)
    return false;

  bool inside = false;
  if (sector_bounds_ready(map)) {
    mapsector2_t const *floor = &map->floors.sectors[sector];
    if (x < floor->bbox[BOXLEFT] || x > floor->bbox[BOXRIGHT] ||
        y < floor->bbox[BOXBOTTOM] || y > floor->bbox[BOXTOP])
      return false;
    if (map->floors.lines) {
      for (uint32_t i = 0; i < floor->line_count; i++)
        inside ^= line_crosses_ray(map, x, y, map->floors.lines[floor->first_line + i], sector);
      return inside;
    }
  }

  for (int i = 0; i < map->num_linedefs; i++)
    inside ^= line_crosses_ray(map, x, y, i, sector);
  return inside;
}

static int choose_sector(map_data_t const *map, int x, int y, int sector, int best,
                         bool highest_floor) {
  if (best >= 0) {
    int height = map->sectors[sector].floorheight;
    int best_height = map->sectors[best].floorheight;
    if (!highest_floor || height == best_height) {
      if (sector >= best)
        return best;
    } else if (height < best_height) {
      return best;
    }
  }
  return point_in_sector(map, x, y, sector) ? sector : best;
}

static mapsector_t const *find_sector(map_data_t const *map, int x, int y, bool highest_floor) {
  int best = -1;
  if (map->bsp && sector_bounds_ready(map)) {
    sector_bsp_t const *bsp = map->bsp;
    int index = 0;
    for (;;) {
      sector_bsp_node_t const *node = &bsp->nodes[index];
      for (int i = node->first_sector; i < node->end_sector; i++)
        best = choose_sector(map, x, y, bsp->sectors[i], best, highest_floor);
      if (node->right == 0)
        break;
      int coordinate = node->axis ? y : x;
      index = coordinate < node->split ? index + 1 : node->right;
    }
  } else {
    for (int i = 0; i < map->num_sectors; i++) {
      best = choose_sector(map, x, y, i, best, highest_floor);
      if (best >= 0 && !highest_floor)
        break;
    }
  }
  return best >= 0 ? &map->sectors[best] : NULL;
}

mapsector_t const *find_player_sector(map_data_t const *map, int x, int y) {
  return find_sector(map, x, y, true);
}

void draw_bsp(map_data_t const *map, viewdef_t const *viewdef) {
  if (!map || !viewdef)
    return;

  extern void draw_floors(map_data_t const *, mapsector_t const *, viewdef_t const *);
  mapsector_t const *sector = find_sector(map, viewdef->viewpos.x, viewdef->viewpos.y, false);
  if (!sector && map->num_sectors > 0)
    sector = &map->sectors[0];
  if (sector)
    draw_floors(map, sector, viewdef);
}
