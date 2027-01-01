#include <mapview/sector_mesh.h>
#include <limits.h>

typedef struct {
  mapvertex_t start, end;
} sector_edge_t;

typedef struct mesh_vertex {
  mapvertex_t point;
  struct mesh_vertex *prev, *next;
} mesh_vertex_t;

typedef struct {
  mesh_vertex_t *anchor;
  int64_t area;
  int parent;
} mesh_ring_t;

static int compare_point(mapvertex_t a, mapvertex_t b) {
  return a.x == b.x ? a.y - b.y : a.x - b.x;
}

static int compare_edge(const void *a, const void *b) {
  const sector_edge_t *first = a;
  const sector_edge_t *second = b;
  int order = compare_point(first->start, second->start);
  return order ? order : compare_point(first->end, second->end);
}

static int line_sector(const map_data_t *map, uint16_t side) {
  if (side == UINT16_MAX || side >= map->num_sidedefs)
    return -1;
  int sector = map->sidedefs[side].sector;
  return sector < map->num_sectors ? sector : -1;
}

int sector_mesh_capacity(const map_data_t *map, int sector) {
  if (sector < 0 || sector >= map->num_sectors)
    return 0;
  // Both endpoints can split other edges. Each three-edge hole adds two bridge nodes.
  // Allow five mesh vertices or fifteen output vertices per source line.
  size_t max_lines = MIN((size_t)INT_MAX / 15, SIZE_MAX / 5 / sizeof(mesh_vertex_t));
  uint32_t count = map->floors.sectors[sector].line_count;
  return count <= max_lines ? (int)count * 15 : -1;
}

static int64_t orient(mapvertex_t a, mapvertex_t b, mapvertex_t c) {
  return (int64_t)(b.x - a.x) * (c.y - a.y) -
         (int64_t)(b.y - a.y) * (c.x - a.x);
}

static bool within(mapvertex_t p, mapvertex_t a, mapvertex_t b) {
  return p.x >= MIN(a.x, b.x) && p.x <= MAX(a.x, b.x) &&
         p.y >= MIN(a.y, b.y) && p.y <= MAX(a.y, b.y);
}

static int clockwise_half(mapvertex_t origin, mapvertex_t from, mapvertex_t point) {
  int64_t cross = orient(origin, from, point);
  int64_t dot = (int64_t)(from.x - origin.x) * (point.x - origin.x) +
                (int64_t)(from.y - origin.y) * (point.y - origin.y);
  return cross > 0 || (cross == 0 && dot < 0);
}

static int next_edge(const sector_edge_t *edges, int count, const int *marks, int current) {
  mapvertex_t origin = edges[current].end;
  mapvertex_t from = edges[current].start;
  int low = 0, high = count;
  while (low < high) {
    int mid = low + (high - low) / 2;
    if (compare_point(edges[mid].start, origin) < 0)
      low = mid + 1;
    else
      high = mid;
  }

  // At a shared vertex, follow the boundary of the face on the left.
  int best = -1, best_half = 0;
  for (int i = low; i < count && !compare_point(edges[i].start, origin); i++) {
    if (marks[i] < 0)
      continue;
    int half = clockwise_half(origin, from, edges[i].end);
    if (best < 0 || half < best_half ||
        (half == best_half && orient(origin, edges[best].end, edges[i].end) > 0)) {
      best = i;
      best_half = half;
    }
  }
  return best;
}

static void unlink_vertex(mesh_vertex_t *vertex) {
  vertex->prev->next = vertex->next;
  vertex->next->prev = vertex->prev;
}

/* Return 1 inside, 0 on the boundary, and -1 outside. The sample is doubled
 * so that exact segment midpoints can be tested using the same routine. */
static int location(const mesh_vertex_t *ring, int x2, int y2) {
  bool inside = false;
  const mesh_vertex_t *vertex = ring;
  do {
    mapvertex_t a = vertex->point;
    mapvertex_t b = vertex->next->point;
    int64_t cross = (int64_t)(b.x - a.x) * (y2 - 2 * a.y) -
                    (int64_t)(b.y - a.y) * (x2 - 2 * a.x);
    if (!cross && x2 >= 2 * MIN(a.x, b.x) && x2 <= 2 * MAX(a.x, b.x) &&
                  y2 >= 2 * MIN(a.y, b.y) && y2 <= 2 * MAX(a.y, b.y))
      return 0;
    if ((2 * a.y > y2) != (2 * b.y > y2) && (cross > 0) == (b.y > a.y))
      inside = !inside;
    vertex = vertex->next;
  } while (vertex != ring);
  return inside ? 1 : -1;
}

static bool contains_ring(const mesh_vertex_t *outer, const mesh_vertex_t *inner) {
  const mesh_vertex_t *vertex = inner;
  do {
    int side = location(outer, 2 * vertex->point.x, 2 * vertex->point.y);
    if (!side)
      side = location(outer, vertex->point.x + vertex->next->point.x,
                             vertex->point.y + vertex->next->point.y);
    if (side)
      return side > 0;
    vertex = vertex->next;
  } while (vertex != inner);
  return false;
}

static bool locally_inside(const mesh_vertex_t *vertex, mapvertex_t point) {
  mapvertex_t a = vertex->prev->point;
  mapvertex_t b = vertex->point;
  mapvertex_t c = vertex->next->point;
  bool left_incoming = orient(a, b, point) >= 0;
  bool left_outgoing = orient(b, c, point) >= 0;
  return orient(a, b, c) > 0 ? left_incoming && left_outgoing :
                              left_incoming || left_outgoing;
}

static bool crossed_edges(mapvertex_t a, mapvertex_t b, mapvertex_t c, mapvertex_t d) {
  if (MAX(a.x, b.x) < MIN(c.x, d.x) || MAX(c.x, d.x) < MIN(a.x, b.x) ||
      MAX(a.y, b.y) < MIN(c.y, d.y) || MAX(c.y, d.y) < MIN(a.y, b.y))
    return false;

  int64_t abc = orient(a, b, c);
  int64_t abd = orient(a, b, d);
  int64_t cda = orient(c, d, a);
  int64_t cdb = orient(c, d, b);
  if (abc && abd && cda && cdb && (abc < 0) != (abd < 0) &&
                                  (cda < 0) != (cdb < 0))
    return true;
  if (!abc && within(c, a, b) && compare_point(c, a) && compare_point(c, b))
    return true;
  if (!abd && within(d, a, b) && compare_point(d, a) && compare_point(d, b))
    return true;
  if (!cda && within(a, c, d) && compare_point(a, c) && compare_point(a, d))
    return true;
  if (!cdb && within(b, c, d) && compare_point(b, c) && compare_point(b, d))
    return true;
  return (!compare_point(a, c) && !compare_point(b, d)) ||
         (!compare_point(a, d) && !compare_point(b, c));
}

static int compare_edge_bounds(const void *a, const void *b) {
  const sector_edge_t *first = a;
  const sector_edge_t *second = b;
  return MIN(first->start.x, first->end.x) - MIN(second->start.x, second->end.x);
}

static bool validate_contours(sector_edge_t *edges, const int *marks, int count) {
  int closed = 0;
  for (int i = 0; i < count; i++) {
    if (marks[i] == -2)
      edges[closed++] = edges[i];
  }

  qsort(edges, closed, sizeof(*edges), compare_edge_bounds);
  for (int i = 0; i < closed; i++) {
    int max_x = MAX(edges[i].start.x, edges[i].end.x);
    for (int j = i + 1; j < closed && MIN(edges[j].start.x, edges[j].end.x) <= max_x; j++) {
      if (crossed_edges(edges[i].start, edges[i].end, edges[j].start, edges[j].end))
        return false;
    }
  }
  return true;
}

typedef struct {
  int edge;
  mapvertex_t point;
} edge_junction_t;

static int compare_junction(const void *a, const void *b) {
  const edge_junction_t *first = a;
  const edge_junction_t *second = b;
  return first->edge == second->edge ? compare_point(first->point, second->point) :
                                       first->edge - second->edge;
}

static bool interior_point(mapvertex_t p, mapvertex_t a, mapvertex_t b) {
  return within(p, a, b) && compare_point(p, a) && compare_point(p, b);
}

static bool split_edges(sector_edge_t **input, int *count) {
  sector_edge_t *edges = *input;
  edge_junction_t *junctions = NULL;
  int junction_count = 0;
  bool valid = false;

  qsort(edges, *count, sizeof(*edges), compare_edge_bounds);
  for (int i = 0; i < *count; i++) {
    mapvertex_t a = edges[i].start, b = edges[i].end;
    int max_x = MAX(a.x, b.x);
    for (int j = i + 1; j < *count && MIN(edges[j].start.x, edges[j].end.x) <= max_x; j++) {
      mapvertex_t c = edges[j].start, d = edges[j].end;
      if (MAX(a.y, b.y) < MIN(c.y, d.y) || MAX(c.y, d.y) < MIN(a.y, b.y))
        continue;

      int64_t abc = orient(a, b, c), abd = orient(a, b, d);
      int64_t cda = orient(c, d, a), cdb = orient(c, d, b);
      if (!abc && !abd)
        continue;
      bool split_c = !abc && interior_point(c, a, b);
      bool split_d = !abd && interior_point(d, a, b);
      bool split_a = !cda && interior_point(a, c, d);
      bool split_b = !cdb && interior_point(b, c, d);
      if (!(split_a || split_b || split_c || split_d))
        continue;

      if (!junctions) {
        junctions = malloc((size_t)*count * 2 * sizeof(*junctions));
        if (!junctions)
          goto done;
      }
      if (junction_count == *count * 2)
        goto done;
      if (split_a) junctions[junction_count++] = (edge_junction_t){j, a};
      if (split_b) junctions[junction_count++] = (edge_junction_t){j, b};
      if (split_c) junctions[junction_count++] = (edge_junction_t){i, c};
      if (split_d) junctions[junction_count++] = (edge_junction_t){i, d};
    }
  }
  if (junction_count) {
    qsort(junctions, junction_count, sizeof(*junctions), compare_junction);
    sector_edge_t *split = malloc((size_t)(*count + junction_count) * sizeof(*split));
    if (!split)
      goto done;
    int split_count = 0;
    int first = 0;
    for (int i = 0; i < *count; i++) {
      int end = first;
      while (end < junction_count && junctions[end].edge == i)
        end++;
      bool forward = compare_point(edges[i].start, edges[i].end) < 0;
      mapvertex_t point = edges[i].start;
      for (int j = 0; j < end - first; j++) {
        mapvertex_t next = junctions[forward ? first + j : end - j - 1].point;
        if (compare_point(point, next))
          split[split_count++] = (sector_edge_t){point, next};
        point = next;
      }
      split[split_count++] = (sector_edge_t){point, edges[i].end};
      first = end;
    }
    free(edges);
    *input = split;
    *count = split_count;
  }
  valid = true;

done:
  free(junctions);
  return valid;
}

static bool crosses_ring(const mesh_vertex_t *ring, mapvertex_t a, mapvertex_t b) {
  const mesh_vertex_t *vertex = ring;
  do {
    if (crossed_edges(a, b, vertex->point, vertex->next->point))
      return true;
    vertex = vertex->next;
  } while (vertex != ring);
  return false;
}

static void reverse_ring(mesh_vertex_t *start) {
  mesh_vertex_t *vertex = start;
  do {
    mesh_vertex_t *next = vertex->next;
    vertex->next = vertex->prev;
    vertex->prev = next;
    vertex = next;
  } while (vertex != start);
}

static mesh_vertex_t *find_bridge(mesh_ring_t *rings, int count, int hole) {
  int parent = rings[hole].parent;
  mesh_vertex_t *outer = rings[parent].anchor;
  mesh_vertex_t *inner = rings[hole].anchor;
  mesh_vertex_t *best = NULL;
  int64_t best_distance = INT64_MAX;

  mesh_vertex_t *vertex = outer;
  do {
    mapvertex_t a = inner->point;
    mapvertex_t b = vertex->point;
    int64_t dx = b.x - a.x, dy = b.y - a.y;
    int64_t distance = dx * dx + dy * dy;
    int x2 = a.x + b.x, y2 = a.y + b.y;
    if (distance < best_distance && locally_inside(vertex, a) &&
        locally_inside(inner, b) && location(outer, x2, y2) > 0 &&
        location(inner, x2, y2) < 0 && !crosses_ring(outer, a, b) &&
        !crosses_ring(inner, a, b)) {
      bool blocked = false;
      for (int i = 0; i < count && !blocked; i++) {
        if (i != hole && rings[i].parent == parent)
          blocked = location(rings[i].anchor, x2, y2) >= 0 ||
                    crosses_ring(rings[i].anchor, a, b);
      }
      if (!blocked) {
        best = vertex;
        best_distance = distance;
      }
    }
    vertex = vertex->next;
  } while (vertex != outer);
  return best;
}

static void join_ring(mesh_vertex_t *outer, mesh_vertex_t *inner, mesh_vertex_t *bridge) {
  // Duplicate both endpoints to traverse the bridge once in each direction.
  bridge[0] = (mesh_vertex_t){inner->point, inner->prev, &bridge[1]};
  bridge[1] = (mesh_vertex_t){outer->point, &bridge[0], outer->next};
  inner->prev->next = &bridge[0];
  outer->next->prev = &bridge[1];
  outer->next = inner;
  inner->prev = outer;
}

static bool is_ear(const mesh_vertex_t *vertex) {
  mapvertex_t a = vertex->prev->point;
  mapvertex_t b = vertex->point;
  mapvertex_t c = vertex->next->point;
  const mesh_vertex_t *test = vertex->next->next;
  for (; test != vertex->prev; test = test->next) {
    mapvertex_t p = test->point;
    if (compare_point(p, a) && compare_point(p, b) && compare_point(p, c) &&
        orient(test->prev->point, p, test->next->point) <= 0 &&
        orient(a, b, p) >= 0 && orient(b, c, p) >= 0 && orient(c, a, p) >= 0)
      return false;
  }
  return true;
}

static bool triangulate_ring(mesh_vertex_t *vertex, wall_vertex_t *out,
                             int capacity, int *count, int64_t *area) {
  mesh_vertex_t *stop = vertex;
  while (vertex->prev != vertex->next) {
    mapvertex_t a = vertex->prev->point;
    mapvertex_t b = vertex->point;
    mapvertex_t c = vertex->next->point;
    int64_t turn = orient(a, b, c);
    if (turn > 0 && is_ear(vertex)) {
      if (capacity - *count < 3)
        return false;
      out[(*count)++] = (wall_vertex_t){.x = a.x, .y = a.y};
      out[(*count)++] = (wall_vertex_t){.x = b.x, .y = b.y};
      out[(*count)++] = (wall_vertex_t){.x = c.x, .y = c.y};
      *area += turn;
    } else {
      vertex = vertex->next;
      if (vertex == stop)
        return false;
      continue;
    }
    unlink_vertex(vertex);
    stop = vertex = vertex->next;
  }
  return true;
}

bool sector_mesh(const map_data_t *map, int sector,
                 wall_vertex_t *out, int capacity, int *count) {
  *count = 0;
  if (sector < 0 || sector >= map->num_sectors)
    return false;
  const mapsector2_t *surface = &map->floors.sectors[sector];
  uint32_t line_count = surface->line_count;
  if (!line_count)
    return true;
  if (sector_mesh_capacity(map, sector) < 0)
    return false;

  sector_edge_t *edges = malloc((size_t)line_count * sizeof(*edges));
  if (!edges)
    return false;
  int edge_count = 0;
  for (uint32_t i = 0; i < line_count; i++) {
    const maplinedef_t *line = &map->linedefs[map->floors.lines[surface->first_line + i]];
    if (line->start >= map->num_vertices || line->end >= map->num_vertices)
      continue;
    mapvertex_t a = map->vertices[line->start];
    mapvertex_t b = map->vertices[line->end];
    if (!compare_point(a, b))
      continue;

    bool right = line_sector(map, line->sidenum[0]) == sector;
    bool left = line_sector(map, line->sidenum[1]) == sector;
    // Orient every boundary with the sector on the left.
    if (right != left)
      edges[edge_count++] = right ? (sector_edge_t){b, a} : (sector_edge_t){a, b};
  }
  if (edge_count < 3) {
    free(edges);
    return true;
  }
  if (!split_edges(&edges, &edge_count)) {
    free(edges);
    return false;
  }
  qsort(edges, edge_count, sizeof(*edges), compare_edge);

  int *marks = calloc((size_t)edge_count, sizeof(*marks));
  int *path = malloc((size_t)edge_count * sizeof(*path));
  mesh_vertex_t *vertices = malloc((size_t)(edge_count + 2 * (edge_count / 3)) *
                                   sizeof(*vertices));
  mesh_ring_t *rings = malloc((size_t)(edge_count / 3) * sizeof(*rings));
  bool ok = false;
  int ring_count = 0, vertex_count = 0, emitted = 0;
  int64_t expected_area = 0, emitted_area = 0;
  if (!marks || !path || !vertices || !rings)
    goto done;

  for (int i = 0; i < edge_count; i++) {
    if (marks[i])
      continue;
    int depth = 1;
    path[0] = i;
    marks[i] = 1;
    while (depth) {
      int current = next_edge(edges, edge_count, marks, path[depth - 1]);
      if (current < 0) {
        // An open chain contributes no area. Backtrack to any other branch.
        marks[path[--depth]] = -1;
        continue;
      }
      if (!marks[current]) {
        path[depth++] = current;
        marks[current] = depth;
        continue;
      }

      int start = marks[current] - 1;
      int first = vertex_count;
      int64_t area = 0;
      for (int step = start; step < depth; step++) {
        const sector_edge_t *edge = &edges[path[step]];
        mapvertex_t a = edge->start;
        mapvertex_t b = edge->end;
        vertices[vertex_count++] = (mesh_vertex_t){.point = a};
        area += (int64_t)a.x * b.y - (int64_t)a.y * b.x;
        marks[path[step]] = -2;
      }
      depth = start;

      int last = vertex_count - 1;
      if (!area || last - first < 2) {
        vertex_count = first;
        continue;
      }
      for (int j = first; j <= last; j++) {
        vertices[j].prev = &vertices[j == first ? last : j - 1];
        vertices[j].next = &vertices[j == last ? first : j + 1];
      }
      mesh_vertex_t *anchor = &vertices[first];
      for (mesh_vertex_t *v = anchor->next; v != &vertices[first]; v = v->next) {
        if (compare_point(v->point, anchor->point) > 0)
          anchor = v;
      }
      rings[ring_count++] = (mesh_ring_t){anchor, area, -1};
    }
  }

  // Crossing or overlapping open chains cannot invalidate closed boundaries.
  if (!validate_contours(edges, marks, edge_count))
    goto done;

  // The smallest enclosing contour is the parent. Fill even nesting levels.
  for (int i = 0; i < ring_count; i++) {
    int64_t area = llabs(rings[i].area);
    int64_t parent_area = INT64_MAX;
    for (int j = 0; j < ring_count; j++) {
      int64_t other = llabs(rings[j].area);
      if (other > area && other < parent_area &&
          contains_ring(rings[j].anchor, rings[i].anchor)) {
        rings[i].parent = j;
        parent_area = other;
      }
    }
  }

  for (int i = 0; i < ring_count; i++) {
    bool hole = false;
    for (int parent = rings[i].parent; parent >= 0; parent = rings[parent].parent)
      hole = !hole;
    if ((rings[i].area < 0) != hole) {
      reverse_ring(rings[i].anchor);
      rings[i].area = -rings[i].area;
    }
    expected_area += rings[i].area;
  }

  for (int i = 0; i < ring_count; i++) {
    if (rings[i].area < 0)
      continue;
    for (;;) {
      int hole = -1;
      for (int j = 0; j < ring_count; j++) {
        if (rings[j].parent == i &&
            (hole < 0 || compare_point(rings[j].anchor->point, rings[hole].anchor->point) > 0))
          hole = j;
      }
      if (hole < 0)
        break;
      mesh_vertex_t *bridge = find_bridge(rings, ring_count, hole);
      if (!bridge)
        goto done;
      join_ring(bridge, rings[hole].anchor, &vertices[vertex_count]);
      vertex_count += 2;
      rings[hole].parent = -1;
    }
    if (!triangulate_ring(rings[i].anchor, out, capacity, &emitted, &emitted_area))
      goto done;
  }

  if (emitted_area == expected_area) {
    *count = emitted;
    ok = true;
  }
done:
  free(rings);
  free(vertices);
  free(path);
  free(marks);
  free(edges);
  return ok;
}
