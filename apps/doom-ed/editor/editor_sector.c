#include <editor/editor.h>
#include <math.h>

// Macros to reduce code duplication
#define RESIZE_ARRAY(TYPE, ARRAY, SIZE) \
TYPE *new_##ARRAY = realloc(map->ARRAY, (SIZE) * sizeof(TYPE)); \
if (!new_##ARRAY) { \
fprintf(stderr, "Failed to allocate memory for new %s!\n", #ARRAY); \
return 0xFFFF; \
} \
map->ARRAY = new_##ARRAY

#define CHECK_CAPACITY(TYPE, ARRAY) \
if (map->num_##ARRAY >= 65535) { \
fprintf(stderr, "Maximum number of %s reached!\n", #ARRAY); \
return 0xFFFF; \
}

enum { LINE_BLOCKING = 1, LINE_TWO_SIDED = 4 };

static bool vertex_is_near(mapvertex_t a, mapvertex_t b, int threshold) {
  int64_t dx = a.x - b.x;
  int64_t dy = a.y - b.y;
  return dx * dx + dy * dy < threshold * threshold;
}

// Check if a point exists at the given coordinates
bool point_exists(mapvertex_t point, map_data_t *map, int *index) {
  const int threshold = 8;
  for (int i = 0; i < map->num_vertices; i++) {
    if (vertex_is_near(map->vertices[i], point, threshold)) {
      if (index) *index = i;
      return true;
    }
  }
  return false;
}

// Add a new vertex to the map
uint16_t add_vertex(map_data_t *map, mapvertex_t vertex) {
  CHECK_CAPACITY(mapvertex_t, vertices);
  RESIZE_ARRAY(mapvertex_t, vertices, map->num_vertices + 1);
  
  uint16_t index = map->num_vertices;
  map->vertices[index] = vertex;
  map->num_vertices++;
  
  return index;
}

// Add a new thing to the map
uint16_t add_thing(map_data_t *map, mapthing_t thing) {
  CHECK_CAPACITY(mapthing_t, things);
  RESIZE_ARRAY(mapthing_t, things, map->num_things + 1);
  
  uint16_t index = map->num_things;
  map->things[index] = thing;
  map->num_things++;
  
  return index;
}

static int64_t orient(mapvertex_t a, mapvertex_t b, mapvertex_t c) {
  return (int64_t)(b.x - a.x) * (c.y - a.y) -
         (int64_t)(b.y - a.y) * (c.x - a.x);
}

static bool in_segment_interior(mapvertex_t a, mapvertex_t b, mapvertex_t p) {
  return (int64_t)(p.x - a.x) * (p.x - b.x) +
         (int64_t)(p.y - a.y) * (p.y - b.y) < 0;
}

static bool can_draw_edge(map_data_t const *map, uint16_t start, uint16_t end, bool *can_close) {
  if (start >= map->num_vertices || end >= map->num_vertices) return false;
  mapvertex_t a = map->vertices[start];
  mapvertex_t b = map->vertices[end];
  if (a.x == b.x && a.y == b.y) return false;

  bool start_connected = false;
  bool end_connected = false;
  for (int i = 0; i < map->num_linedefs; i++) {
    maplinedef_t const *line = &map->linedefs[i];
    start_connected |= line->start == start || line->end == start;
    end_connected |= line->start == end || line->end == end;
    mapvertex_t c = map->vertices[line->start];
    mapvertex_t d = map->vertices[line->end];
    if ((a.x == c.x && a.y == c.y && b.x == d.x && b.y == d.y) ||
        (a.x == d.x && a.y == d.y && b.x == c.x && b.y == c.y))
      return false;
    int64_t ab_c = orient(a, b, c);
    int64_t ab_d = orient(a, b, d);
    int64_t cd_a = orient(c, d, a);
    int64_t cd_b = orient(c, d, b);
    if (((ab_c < 0 && ab_d > 0) || (ab_c > 0 && ab_d < 0)) &&
        ((cd_a < 0 && cd_b > 0) || (cd_a > 0 && cd_b < 0)))
      return false;
    if ((!ab_c && in_segment_interior(a, b, c)) ||
        (!ab_d && in_segment_interior(a, b, d)) ||
        (!cd_a && in_segment_interior(c, d, a)) ||
        (!cd_b && in_segment_interior(c, d, b)))
      return false;
  }
  *can_close = start_connected && end_connected;
  return true;
}

// The low bit reverses the linedef and also gives the sidedef facing right.
static uint16_t edge_start(map_data_t const *map, int edge) {
  maplinedef_t const *line = &map->linedefs[edge / 2];
  return edge % 2 ? line->end : line->start;
}

static bool first_half_turn(mapvertex_t origin, mapvertex_t back, mapvertex_t end) {
  int64_t cross = orient(origin, back, end);
  return cross > 0 || (cross == 0 &&
    (int64_t)(back.x - origin.x) * (end.x - origin.x) +
    (int64_t)(back.y - origin.y) * (end.y - origin.y) > 0);
}

static int trace_room(map_data_t const *map, int first, int const *heads,
                      int const *next, int *path, bool *visited) {
  int edge = first;
  int count = 0;
  int64_t area = 0;
  memset(visited, 0, map->num_vertices * sizeof(*visited));

  do {
    uint16_t start = edge_start(map, edge);
    uint16_t end = edge_start(map, edge ^ 1);
    if (visited[start] || map->linedefs[edge / 2].sidenum[edge % 2] != UINT16_MAX)
      return 0;
    visited[start] = true;
    path[count++] = edge;

    mapvertex_t a = map->vertices[start];
    mapvertex_t b = map->vertices[end];
    area += (int64_t)a.x * b.y - (int64_t)a.y * b.x;

    // The first counter-clockwise turn from the reverse edge keeps the face on the right.
    int best = -1;
    mapvertex_t best_end = b;
    bool best_half = false;
    for (int candidate = heads[end]; candidate >= 0; candidate = next[candidate]) {
      if (candidate == (edge ^ 1)) continue;
      mapvertex_t c = map->vertices[edge_start(map, candidate ^ 1)];
      bool half = first_half_turn(b, a, c);
      if (best < 0 || (half && !best_half) ||
          (half == best_half && orient(b, best_end, c) < 0)) {
        best = candidate;
        best_end = c;
        best_half = half;
      }
    }
    if (best < 0) return 0;
    edge = best;
  } while (edge != first);

  return count >= 3 && area < 0 ? count : 0;
}

static bool create_room(map_data_t *map, int const *path, int count) {
  int parent = -1;
  int extra_sides = count;
  if (map->num_sectors >= UINT16_MAX || count > UINT16_MAX - map->num_sidedefs)
    return false;

  // WADs can reuse sidedefs. Give a converted shared wall its own side before clearing its texture.
  uint8_t *references = map->num_sidedefs ? calloc(map->num_sidedefs, sizeof(*references)) : NULL;
  if (map->num_sidedefs && !references) return false;
  for (int i = 0; i < map->num_linedefs; i++) {
    for (int side = 0; side < 2; side++) {
      uint16_t id = map->linedefs[i].sidenum[side];
      if (id < map->num_sidedefs && references[id] < 2) references[id]++;
    }
  }
  for (int i = 0; i < count; i++) {
    int edge = path[i];
    uint16_t other = map->linedefs[edge / 2].sidenum[(edge % 2) ^ 1];
    if (other < map->num_sidedefs) {
      if (parent < 0) parent = map->sidedefs[other].sector;
      if (references[other] > 1) extra_sides++;
    }
  }
  if (extra_sides > UINT16_MAX - map->num_sidedefs) {
    free(references);
    return false;
  }

  mapsidedef_t *sides = realloc(map->sidedefs, (map->num_sidedefs + extra_sides) * sizeof(*sides));
  if (!sides) {
    free(references);
    return false;
  }
  map->sidedefs = sides;
  mapsector_t *sectors = realloc(map->sectors, (map->num_sectors + 1) * sizeof(*sectors));
  if (!sectors) {
    free(references);
    return false;
  }
  map->sectors = sectors;
  uint16_t sector = map->num_sectors++;
  if (parent >= 0) {
    // Keep the neighbor's appearance without duplicating triggers or sector identifiers.
    sectors[sector] = sectors[parent];
    sectors[sector].special = 0;
    sectors[sector].tag = 0;
  } else {
    sectors[sector] = (mapsector_t){ .ceilingheight = 128, .lightlevel = 160 };
    // Palette selections are WAD fields. An eight-byte name need not end in NUL.
    memcpy(sectors[sector].floorpic, get_selected_flat_texture(), sizeof(texname_t));
    memcpy(sectors[sector].ceilingpic, sectors[sector].floorpic, sizeof(texname_t));
  }

  mapsidedef_t wall = { .sector = sector };
  memcpy(wall.midtexture, get_selected_texture(), sizeof(texname_t));
  memcpy(wall.toptexture, wall.midtexture, sizeof(texname_t));
  memcpy(wall.bottomtexture, wall.midtexture, sizeof(texname_t));

  for (int i = 0; i < count; i++) {
    int edge = path[i];
    maplinedef_t *line = &map->linedefs[edge / 2];
    int side = edge % 2;
    uint16_t other = line->sidenum[side ^ 1];
    uint16_t added = map->num_sidedefs++;
    sides[added] = wall;
    if (other == UINT16_MAX) {
      if (side) {
        uint16_t start = line->start;
        line->start = line->end;
        line->end = start;
      }
      line->sidenum[0] = added;
      line->flags = (line->flags & ~LINE_TWO_SIDED) | LINE_BLOCKING;
    } else {
      if (references[other] > 1) {
        uint16_t copy = map->num_sidedefs++;
        sides[copy] = sides[other];
        other = copy;
      }
      line->sidenum[side ^ 1] = other;
      line->sidenum[side] = added;
      line->flags = (line->flags & ~LINE_BLOCKING) | LINE_TWO_SIDED;
      memset(sides[other].midtexture, 0, sizeof(texname_t));
      memset(sides[added].midtexture, 0, sizeof(texname_t));
    }
  }
  free(references);
  return true;
}

bool draw_room_edge(map_data_t *map, uint16_t start, uint16_t end, bool *closed) {
  *closed = false;
  bool can_close;
  if (map->num_linedefs >= UINT16_MAX || !can_draw_edge(map, start, end, &can_close))
    return false;

  int first = map->num_linedefs * 2;
  maplinedef_t *lines = realloc(map->linedefs, (map->num_linedefs + 1) * sizeof(*lines));
  if (!lines) return false;
  map->linedefs = lines;
  lines[map->num_linedefs++] = (maplinedef_t){
    .start = start, .end = end, .flags = LINE_BLOCKING, .sidenum = { UINT16_MAX, UINT16_MAX },
  };

  bool accepted = true;
  if (can_close) {
    int *heads = malloc(map->num_vertices * sizeof(*heads));
    int *next = malloc(map->num_linedefs * 2 * sizeof(*next));
    int *path = malloc(map->num_vertices * sizeof(*path));
    bool *visited = malloc(map->num_vertices * sizeof(*visited));
    accepted = heads && next && path && visited;
    if (accepted) {
      for (int i = 0; i < map->num_vertices; i++) heads[i] = -1;
      for (int edge = 0; edge < map->num_linedefs * 2; edge++) {
        uint16_t vertex = edge_start(map, edge);
        next[edge] = heads[vertex];
        heads[vertex] = edge;
      }
      int count = trace_room(map, first, heads, next, path, visited);
      if (!count) count = trace_room(map, first + 1, heads, next, path, visited);
      if (count) *closed = accepted = create_room(map, path, count);
    }
    free(visited);
    free(path);
    free(next);
    free(heads);
  }
  if (!accepted) map->num_linedefs--;
  build_wall_vertex_buffer(map);
  if (*closed) build_floor_vertex_buffer(map);
  return accepted;
}

int split_linedef(map_data_t *map, int linedef_id, float x, float y) {
  if (linedef_id < 0 || linedef_id >= map->num_linedefs) return UINT16_MAX;
  maplinedef_t line = map->linedefs[linedef_id];
  mapvertex_t a = map->vertices[line.start];
  mapvertex_t b = map->vertices[line.end];
  double dx = b.x - a.x;
  double dy = b.y - a.y;
  double length_sq = dx * dx + dy * dy;
  if (length_sq == 0) return line.start;
  double t = ((x - a.x) * dx + (y - a.y) * dy) / length_sq;
  if (t <= 0) return line.start;
  if (t >= 1) return line.end;
  mapvertex_t point = { lround(a.x + t * dx), lround(a.y + t * dy) };
  if (point.x == a.x && point.y == a.y) return line.start;
  if (point.x == b.x && point.y == b.y) return line.end;

  int side_count = (line.sidenum[0] < map->num_sidedefs) +
                   (line.sidenum[1] < map->num_sidedefs);
  if (map->num_vertices >= UINT16_MAX || map->num_linedefs >= UINT16_MAX ||
      side_count > UINT16_MAX - map->num_sidedefs)
    return UINT16_MAX;
  mapvertex_t *vertices = realloc(map->vertices, (map->num_vertices + 1) * sizeof(*vertices));
  if (!vertices) return UINT16_MAX;
  map->vertices = vertices;
  maplinedef_t *lines = realloc(map->linedefs, (map->num_linedefs + 1) * sizeof(*lines));
  if (!lines) return UINT16_MAX;
  map->linedefs = lines;
  if (side_count) {
    mapsidedef_t *sides = realloc(map->sidedefs, (map->num_sidedefs + side_count) * sizeof(*sides));
    if (!sides) return UINT16_MAX;
    map->sidedefs = sides;
    for (int side = 0; side < 2; side++) {
      if (line.sidenum[side] >= map->num_sidedefs) continue;
      uint16_t copy = map->num_sidedefs++;
      sides[copy] = sides[line.sidenum[side]];
      line.sidenum[side] = copy;
    }
  }

  uint16_t vertex = map->num_vertices++;
  vertices[vertex] = point;
  lines[linedef_id].end = vertex;
  line.start = vertex;
  lines[map->num_linedefs++] = line;
  build_wall_vertex_buffer(map);
  if (side_count) build_floor_vertex_buffer(map);
  return vertex;
}
