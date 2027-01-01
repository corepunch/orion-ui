#include <mapview/map.h>
#include <mapview/bsp.h>
#include <mapview/sector_mesh.h>
#include <limits.h>

void free_sector_geometry(map_data_t *map) {
  destroy_sector_bsp(map);
  free(map->floors.visible);
  map->floors.visible = NULL;
  free(map->floors.lines);
  free(map->floors.sectors);
  free(map->floors.vertices);
  map->floors.lines = NULL;
  map->floors.sectors = NULL;
  map->floors.vertices = NULL;
  map->floors.num_sectors = map->floors.num_linedefs = 0;
  map->floors.num_vertices = 0;
}

static void include_vertex(mapsector2_t *cell, mapvertex_t p) {
  cell->bbox[BOXLEFT] = MIN(cell->bbox[BOXLEFT], p.x);
  cell->bbox[BOXRIGHT] = MAX(cell->bbox[BOXRIGHT], p.x);
  cell->bbox[BOXBOTTOM] = MIN(cell->bbox[BOXBOTTOM], p.y);
  cell->bbox[BOXTOP] = MAX(cell->bbox[BOXTOP], p.y);
}

// A line belongs to at most two sectors. Store a self-reference only once.
bool build_sector_index(map_data_t *map) {
  mapsector2_t *cells = calloc(map->num_sectors, sizeof(*cells));
  if (!cells && map->num_sectors) return false;
  uint32_t *visible = calloc(map->num_sectors, sizeof(*visible));
  uint32_t *lines = NULL;
  if (!visible && map->num_sectors) goto invalid;
  for (int pass = 0; pass < 2; pass++) {
    for (int i = 0; i < map->num_linedefs; i++) {
      const maplinedef_t *line = &map->linedefs[i];
      if (line->start >= map->num_vertices || line->end >= map->num_vertices) goto invalid;
      int previous = -1;
      for (int side = 0; side < 2; side++) {
        uint16_t index = line->sidenum[side];
        if (index == UINT16_MAX) continue;
        if (index >= map->num_sidedefs) goto invalid;
        int sector = map->sidedefs[index].sector;
        if (sector < 0 || sector >= map->num_sectors) goto invalid;
        if (sector == previous) continue;
        previous = sector;
        mapsector2_t *cell = &cells[sector];
        if (!pass) {
          cell->line_count++;
        } else {
          lines[cell->first_line + cell->line_count++] = i;
          include_vertex(cell, map->vertices[line->start]);
          include_vertex(cell, map->vertices[line->end]);
        }
      }
    }
    if (pass) break;
    uint32_t total = 0;
    for (int i = 0; i < map->num_sectors; i++) {
      mapsector2_t *cell = &cells[i];
      cell->sector = &map->sectors[i];
      cell->frame = UINT32_MAX;
      cell->first_line = total;
      total += cell->line_count;
      if (cell->line_count) {
        cell->bbox[BOXLEFT] = cell->bbox[BOXBOTTOM] = INT16_MAX;
        cell->bbox[BOXRIGHT] = cell->bbox[BOXTOP] = INT16_MIN;
      }
      cell->line_count = 0;
    }
    lines = calloc(total, sizeof(*lines));
    if (total && !lines) goto invalid;
  }
  free_sector_geometry(map);
  map->floors.sectors = cells;
  map->floors.visible = visible;
  map->floors.lines = lines;
  map->floors.num_sectors = map->num_sectors;
  map->floors.num_linedefs = map->num_linedefs;
  rebuild_sector_bsp(map);
  return true;

invalid:
  free(visible);
  free(cells);
  free(lines);
  return false;
}

static bool sky_ceiling(const mapsector_t *sector) {
  return !memcmp(sector->ceilingpic, "F_SKY", 5);
}

// Both planes share a tessellation. The renderer reverses face culling for ceilings.
bool build_sector_surfaces(map_data_t *map) {
  size_t capacity = 0;
  for (int i = 0; i < map->num_sectors; i++) {
    int bound = sector_mesh_capacity(map, i);
    if (bound < 0) return false;
    capacity += (size_t)map->floors.sectors[i].line_count * 3 * (sky_ceiling(&map->sectors[i]) ? 1 : 2);
    if (capacity > INT_MAX || capacity > SIZE_MAX / sizeof(wall_vertex_t)) return false;
  }
  wall_vertex_t *vertices = calloc(capacity, sizeof(*vertices));
  if (!vertices && capacity) return false;
  free(map->floors.vertices);
  map->floors.vertices = vertices;
  map->floors.num_vertices = 0;
  bool complete = true;
  for (int i = 0; i < map->num_sectors; i++) {
    mapsector2_t *cell = &map->floors.sectors[i];
    const mapsector_t *sector = cell->sector;
    cell->floor = cell->ceiling = (wall_section_t){0};
    if (!cell->line_count) continue;
    int count = 0;
    uint32_t start = map->floors.num_vertices;
    int planes = sky_ceiling(sector) ? 1 : 2;
    // Reserve the worst case only for the current contour, including junctions.
    size_t required = start + (size_t)sector_mesh_capacity(map, i) * planes;
    if (required > capacity) {
      size_t next = MAX(required, capacity + capacity / 2);
      if (next > INT_MAX || next > SIZE_MAX / sizeof(*vertices)) return false;
      wall_vertex_t *grown = realloc(vertices, next * sizeof(*vertices));
      if (!grown) return false;
      vertices = map->floors.vertices = grown;
      capacity = next;
    }
    wall_vertex_t *floor = vertices + start;
    if (!sector_mesh(map, i, floor, (int)(capacity - start) / planes, &count)) {
      fprintf(stderr, "Cannot triangulate sector %d (%u lines)\n", i, cell->line_count);
      complete = false;
      continue;
    }
    cell->floor.vertex_start = start;
    cell->floor.vertex_count = count;
    if (planes == 2) {
      cell->ceiling.vertex_start = start + count;
      cell->ceiling.vertex_count = count;
    }
    for (int j = 0; j < count; j++) {
      wall_vertex_t *v = &floor[j];
      v->z = sector->floorheight;
      v->u = v->x;
      v->v = v->y;
      v->nz = 127;
      if (planes == 2) {
        floor[count + j] = *v;
        floor[count + j].z = sector->ceilingheight;
        floor[count + j].nz = -127;
      }
    }
    map->floors.num_vertices += count * planes;
  }
  return complete;
}

// For each plane only the portal corner farthest along its normal matters.
static bool portal_visible(const viewdef_t *view, mapvertex_t a, mapvertex_t b,
                           int bottom, int top) {
  if (bottom >= top) return false;
  for (int i = 0; i < 6; i++) {
    const float *p = view->frustum[i];
    float da = p[0] * a.x + p[1] * a.y;
    float db = p[0] * b.x + p[1] * b.y;
    if (MAX(da, db) + p[2] * (p[2] > 0 ? top : bottom) + p[3] < 0) return false;
  }
  return true;
}

int collect_visible_sectors(const map_data_t *map, int start, const viewdef_t *view) {
  if (start < 0 || start >= map->floors.num_sectors) return 0;
  uint32_t *queue = map->floors.visible;
  queue[0] = start;
  map->floors.sectors[start].frame = view->frame;
  int count = 1;
  for (int head = 0; head < count; head++) {
    uint32_t current = queue[head];
    const mapsector2_t *cell = &map->floors.sectors[current];
    for (uint32_t j = 0; j < cell->line_count; j++) {
      const maplinedef_t *line = &map->linedefs[map->floors.lines[cell->first_line + j]];
      if (line->sidenum[0] == UINT16_MAX || line->sidenum[1] == UINT16_MAX) continue;
      int front = map->sidedefs[line->sidenum[0]].sector;
      int next = front == (int)current ? map->sidedefs[line->sidenum[1]].sector : front;
      mapsector2_t *other = &map->floors.sectors[next];
      if (other->frame == view->frame) continue;
      int bottom = MAX(cell->sector->floorheight, other->sector->floorheight);
      int top = MIN(cell->sector->ceilingheight, other->sector->ceilingheight);
      if (!portal_visible(view, map->vertices[line->start], map->vertices[line->end], bottom, top)) continue;
      other->frame = view->frame;
      queue[count++] = next;
    }
  }
  return count;
}
