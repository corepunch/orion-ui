#include <editor/editor.h>
#include <editor/geometry.h>
#include <editor/resident.h>
#include <math.h>

enum { MAX_RING = 1024, DOOR_WIDTH = 64, DOOR_DEPTH = 16, MIN_DOOR = 32, MAX_GAP = 128 };

static bool same_point(mapvertex_t a, mapvertex_t b) { return a.x == b.x && a.y == b.y; }

static int fail(const char **reason, const char *text) {
  *reason = text;
  return -1;
}

static void set_texture(texname_t to, const char *name) {
  memset(to, 0, sizeof(texname_t));
  for (size_t i = 0; i < sizeof(texname_t) && name[i]; i++) to[i] = name[i];
}

// Clip the line by each edge of a clockwise convex polygon. A point on the outline is outside.
static bool crosses_inside(const mapvertex_t *ring, int count, mapvertex_t a, mapvertex_t b) {
  double low = 0, high = 1;
  for (int i = 0; i < count; i++) {
    double fa = orient(ring[i], ring[(i + 1) % count], a);
    double fb = orient(ring[i], ring[(i + 1) % count], b);
    if (fa >= 0 && fb >= 0) return false;
    if (fa < 0 && fb > 0) high = MIN(high, fa / (fa - fb));
    if (fa > 0 && fb < 0) low = MAX(low, fa / (fa - fb));
  }
  return high - low > 1e-9;
}

static int find_line(const map_data_t *map, mapvertex_t a, mapvertex_t b) {
  for (int i = 0; i < map->num_linedefs; i++) {
    mapvertex_t c = map->vertices[map->linedefs[i].start], d = map->vertices[map->linedefs[i].end];
    if (same_point(a, c) && same_point(b, d)) return i * 2;
    if (same_point(a, d) && same_point(b, c)) return i * 2 + 1;
  }
  return -1;
}

// Use a connected vertex, cut a wall passing through the corner or add a new vertex.
static int place_corner(map_data_t *map, mapvertex_t p) {
  for (int i = 0; i < map->num_linedefs; i++) {
    uint16_t start = map->linedefs[i].start, end = map->linedefs[i].end;
    mapvertex_t a = map->vertices[start], b = map->vertices[end];
    if (same_point(a, p)) return start;
    if (same_point(b, p)) return end;
    if (!orient(a, b, p) && in_segment_interior(a, b, p)) return split_linedef(map, i, p.x, p.y);
  }
  for (int i = 0; i < map->num_vertices; i++)
    if (same_point(map->vertices[i], p)) return i;
  return add_vertex(map, p);
}

static bool add_side(map_data_t *map, mapsidedef_t side, uint16_t *index) {
  if (map->num_sidedefs >= UINT16_MAX) return false;
  mapsidedef_t *sides = realloc(map->sidedefs, (map->num_sidedefs + 1) * sizeof(*sides));
  if (!sides) return false;
  map->sidedefs = sides;
  *index = map->num_sidedefs;
  sides[map->num_sidedefs++] = side;
  return true;
}

// Turn a clockwise convex outline into a room. It may share walls with its
// neighbours or lie inside one room, which then surrounds or borders it.
static int add_area(map_data_t *map, const mapvertex_t *corners, int count, const char **reason) {
  static const char *full = "The map is too large for another room.";
  for (int i = 0; i < map->num_linedefs; i++)
    if (crosses_inside(corners, count, map->vertices[map->linedefs[i].start], map->vertices[map->linedefs[i].end]))
      return fail(reason, "This overlaps another wall. Keep the new room fully inside or outside other rooms.");

  int middle_x = 0, middle_y = 0;
  for (int i = 0; i < count; i++) { middle_x += corners[i].x; middle_y += corners[i].y; }
  const mapsector_t *around = map->num_sectors ? find_player_sector(map, middle_x / count, middle_y / count) : NULL;
  int parent = around ? (int)(around - map->sectors) : -1;

  for (int i = 0; i < count; i++)
    if (place_corner(map, corners[i]) >= UINT16_MAX) return fail(reason, full);

  int ring[MAX_RING], length = 0;
  for (int i = 0; i < count; i++) {
    mapvertex_t a = corners[i], b = corners[(i + 1) % count];
    int first = length;
    ring[length++] = place_corner(map, a);
    for (int j = 0; j < map->num_linedefs * 2; j++) {
      int v = j % 2 ? map->linedefs[j / 2].end : map->linedefs[j / 2].start;
      mapvertex_t p = map->vertices[v];
      if (orient(a, b, p) || !in_segment_interior(a, b, p)) continue;
      int at = first + 1;
      while (at < length && in_segment_interior(a, p, map->vertices[ring[at]])) at++;
      if (at < length && same_point(map->vertices[ring[at]], p)) continue;
      if (length == MAX_RING) return fail(reason, full);
      memmove(ring + at + 1, ring + at, (length - at) * sizeof(*ring));
      ring[at] = v;
      length++;
    }
  }

  int path[MAX_RING];
  mapsidedef_t previous[MAX_RING];
  bool keep[MAX_RING];
  for (int i = 0; i < length; i++) {
    int a = ring[i], b = ring[(i + 1) % length];
    int edge = find_line(map, map->vertices[a], map->vertices[b]);
    keep[i] = false;
    if (edge < 0) {
      if (map->num_linedefs >= UINT16_MAX) return fail(reason, full);
      maplinedef_t *lines = realloc(map->linedefs, (map->num_linedefs + 1) * sizeof(*lines));
      if (!lines) return fail(reason, full);
      map->linedefs = lines;
      edge = map->num_linedefs * 2;
      lines[map->num_linedefs++] = (maplinedef_t){.start = a, .end = b, .flags = LINE_BLOCKING,
                                                  .sidenum = {UINT16_MAX, UINT16_MAX}};
    } else {
      uint16_t side = map->linedefs[edge / 2].sidenum[edge % 2];
      if (side != UINT16_MAX) {
        if (map->sidedefs[side].sector != parent)
          return fail(reason, "Another room already uses this space.");
        previous[i] = map->sidedefs[side];
        keep[i] = true;
      }
    }
    path[i] = edge;
  }
  // The same outline again would leave the existing room without walls.
  bool repeat = true;
  for (int i = 0; i < length; i++) repeat = repeat && keep[i];
  if (repeat) return fail(reason, "Another room already uses this space.");
  if (!create_room(map, path, length)) return fail(reason, full);

  int room = map->num_sectors - 1;
  if (parent >= 0) {
    map->sectors[room] = map->sectors[parent];
    map->sectors[room].special = map->sectors[room].tag = 0;
  }
  for (int i = 0; i < length; i++) {
    maplinedef_t *line = &map->linedefs[path[i] / 2];
    int side = map->sidedefs[line->sidenum[0]].sector == room ? 0 : 1;
    if (keep[i]) {
      previous[i].sector = room;
      map->sidedefs[line->sidenum[side]] = previous[i];
    } else if (parent >= 0 && line->sidenum[1] == UINT16_MAX) {
      memset(map->sidedefs[line->sidenum[0]].midtexture, 0, sizeof(texname_t));
      mapsidedef_t outside = map->sidedefs[line->sidenum[0]];
      outside.sector = parent;
      if (!add_side(map, outside, &line->sidenum[1])) return fail(reason, full);
      line->flags = (line->flags & ~LINE_BLOCKING) | LINE_TWO_SIDED;
    }
  }
  build_wall_vertex_buffer(map);
  build_floor_vertex_buffer(map);
  return room;
}

int add_room(map_data_t *map, mapvertex_t a, mapvertex_t b, const char **reason) {
  int16_t x0 = MIN(a.x, b.x), x1 = MAX(a.x, b.x), y0 = MIN(a.y, b.y), y1 = MAX(a.y, b.y);
  if (x1 - x0 < 8 || y1 - y0 < 8) return fail(reason, "Drag a larger rectangle to draw a room.");
  return add_area(map, (mapvertex_t[]){{x0, y0}, {x0, y1}, {x1, y1}, {x1, y0}}, 4, reason);
}

// Cut a piece from one line and return its actual, rounded ends in line order.
static bool cut_line(map_data_t *map, int line, double low, double high, mapvertex_t ends[2]) {
  mapvertex_t a = map->vertices[map->linedefs[line].start], b = map->vertices[map->linedefs[line].end];
  double length = hypot(b.x - a.x, b.y - a.y), dx = (b.x - a.x) / length, dy = (b.y - a.y) / length;
  int first = split_linedef(map, line, a.x + dx * low, a.y + dy * low);
  if (first >= UINT16_MAX) return false;
  if (first != map->linedefs[line].start) line = map->num_linedefs - 1;
  int second = split_linedef(map, line, a.x + dx * high, a.y + dy * high);
  if (second >= UINT16_MAX || second == first) return false;
  ends[0] = map->vertices[first];
  ends[1] = map->vertices[second];
  return true;
}

static int add_quad(map_data_t *map, mapvertex_t a, mapvertex_t b, mapvertex_t c, mapvertex_t d,
                    const char **reason) {
  mapvertex_t ring[] = {a, b, c, d};
  int64_t area = orient(a, b, c) + orient(a, c, d);
  if (area > 0) {
    ring[1] = d;
    ring[3] = b;
  }
  for (int i = 0; i < 4; i++)
    if (orient(ring[i], ring[(i + 1) % 4], ring[(i + 2) % 4]) >= 0)
      return fail(reason, "There is not enough room for a door here.");
  return add_area(map, ring, 4, reason);
}

// The game opens the sector behind a line, so both faces must have the door on side 1.
static void finish_door(map_data_t *map, int room, double dx, double dy, const door_style_t *style) {
  map->sectors[room].ceilingheight = map->sectors[room].floorheight;
  for (int i = 0; i < map->num_linedefs; i++) {
    maplinedef_t *line = &map->linedefs[i];
    int side = -1;
    for (int j = 0; j < 2; j++)
      if (line->sidenum[j] != UINT16_MAX && map->sidedefs[line->sidenum[j]].sector == room) side = j;
    if (side < 0) continue;
    mapvertex_t a = map->vertices[line->start], b = map->vertices[line->end];
    double length = hypot(b.x - a.x, b.y - a.y);
    bool face = line->sidenum[!side] != UINT16_MAX && fabs((b.x - a.x) * dy - (b.y - a.y) * dx) < length / 2;
    if (!face) {
      mapsidedef_t *jamb = &map->sidedefs[line->sidenum[side]];
      set_texture(jamb->toptexture, style->track);
      if (line->sidenum[!side] == UINT16_MAX) set_texture(jamb->midtexture, style->track);
      line->flags |= LINE_LOWER_UNPEGGED;
      continue;
    }
    if (!side) {
      uint16_t vertex = line->start, number = line->sidenum[0];
      line->start = line->end;
      line->end = vertex;
      line->sidenum[0] = line->sidenum[1];
      line->sidenum[1] = number;
    }
    mapsidedef_t *front = &map->sidedefs[line->sidenum[0]];
    set_texture(front->toptexture, style->face);
    front->textureoffset = front->rowoffset = 0;
    line->tag = 0;
    memset(line->args, 0, sizeof(line->args));
    if (map->format == MAP_FORMAT_HEXEN) {
      line->special = 12;                         // Door_Raise, speed 16, wait 150 tics
      line->args[1] = 16;
      line->args[2] = 150;
      line->flags = (line->flags & ~0x1c00) | 0x0600;   // Repeatable, used by the player
    } else {
      line->special = 1;
    }
  }
}

bool is_door_line(const map_data_t *map, const maplinedef_t *line) {
  if (line->sidenum[0] == UINT16_MAX || line->sidenum[1] == UINT16_MAX) return false;
  if (map->format == MAP_FORMAT_HEXEN) return line->special >= 11 && line->special <= 13 && !line->args[0];
  switch (line->special) {
    case 1: case 26: case 27: case 28: case 31: case 32: case 33: case 34: case 117: case 118: return true;
    default: return false;
  }
}

// Join two rooms separated by solid space through a door in the gap.
static int door_through_gap(map_data_t *map, int index, double click, double dx, double dy, double length,
                            const door_style_t *style, const char **reason) {
  mapvertex_t a = map->vertices[map->linedefs[index].start];
  int target = -1;
  double nearest = MAX_GAP + 1, low = 0, high = 0, target_end = 0;
  for (int i = 0; i < map->num_linedefs; i++) {
    const maplinedef_t *line = &map->linedefs[i];
    if (i == index || line->sidenum[0] == UINT16_MAX || line->sidenum[1] != UINT16_MAX) continue;
    mapvertex_t c = map->vertices[line->start], d = map->vertices[line->end];
    double other = hypot(d.x - c.x, d.y - c.y);
    if (other < MIN_DOOR || ((d.x - c.x) * dx + (d.y - c.y) * dy) / other > -0.999) continue;
    // One-sided walls face right, so the gap is on the left of both.
    double distance = (c.x - a.x) * -dy + (c.y - a.y) * dx;
    double from = MAX(0, (d.x - a.x) * dx + (d.y - a.y) * dy), to = MIN(length, (c.x - a.x) * dx + (c.y - a.y) * dy);
    if (distance < 1 || distance >= nearest || to - from < MIN_DOOR || click < from || click > to) continue;
    nearest = distance;
    target = i;
    low = from;
    high = to;
    target_end = (c.x - a.x) * dx + (c.y - a.y) * dy;
  }
  if (target < 0) return fail(reason, "A door needs a room on both sides of the wall.");
  double width = MIN(DOOR_WIDTH, high - low);
  double start = floor(MAX(low, MIN(high - width, click - width / 2)) + 0.5);
  mapvertex_t near_ends[2], far_ends[2];
  if (!cut_line(map, index, start, start + width, near_ends) ||
      !cut_line(map, target, target_end - start - width, target_end - start, far_ends))
    return fail(reason, "There is not enough room for a door here.");
  int room = add_quad(map, near_ends[0], near_ends[1], far_ends[0], far_ends[1], reason);
  if (room >= 0) finish_door(map, room, dx, dy, style);
  return room;
}

static bool delete_room(map_data_t *map, int sector, bool *drop);

// Close an open boundary with a thin door. Fill the rest of a wide opening with solid wall.
static int door_in_opening(map_data_t *map, int index, double click, double dx, double dy, double length,
                           const door_style_t *style, const char **reason) {
  double from = 0, to = length;
  if (length > 2 * DOOR_WIDTH) {
    from = floor(MAX(8, MIN(length - DOOR_WIDTH - 8, click - DOOR_WIDTH / 2)) + 0.5);
    to = from + DOOR_WIDTH;
  }
  maplinedef_t line = map->linedefs[index];
  mapvertex_t ends[] = {map->vertices[line.start], {0, 0}, {0, 0}, map->vertices[line.end]};
  if (to - from < length) {
    if (!cut_line(map, index, from, to, ends + 1)) return fail(reason, "There is not enough room for a door here.");
  } else {
    ends[1] = ends[0];
    ends[2] = ends[3];
  }
  mapvertex_t deep[4];
  // The second side lies to the left of the line. Use the other room when that one is too tight.
  int direction = 1;
  for (int attempt = 0; attempt < 2; attempt++, direction = -direction) {
    for (int i = 0; i < 4; i++)
      deep[i] = (mapvertex_t){lround(ends[i].x - dy * DOOR_DEPTH * direction), lround(ends[i].y + dx * DOOR_DEPTH * direction)};
    bool clear = true;
    mapvertex_t slab[] = {ends[0], ends[3], deep[3], deep[0]};
    if (orient(slab[0], slab[1], slab[2]) > 0) {
      slab[1] = deep[0];
      slab[3] = ends[3];
    }
    for (int i = 0; clear && i < map->num_linedefs; i++)
      clear = !crosses_inside(slab, 4, map->vertices[map->linedefs[i].start], map->vertices[map->linedefs[i].end]);
    if (clear) break;
    if (attempt) return fail(reason, "There is not enough room for a door here.");
  }
  int door = -1, fill[2], fills = 0;
  for (int i = 0; i < 3; i++) {
    if (same_point(ends[i], ends[i + 1])) continue;
    int room = add_quad(map, ends[i], ends[i + 1], deep[i + 1], deep[i], reason);
    if (room < 0) return -1;
    if (i == 1) door = room;
    else fill[fills++] = room;
  }
  // A closed room beside the door would hold it down, so the filling has to be solid.
  while (fills--) {
    bool *drop = calloc(map->num_linedefs, sizeof(*drop));
    bool ok = drop && delete_room(map, fill[fills], drop);
    free(drop);
    if (!ok) return fail(reason, "The door could not be added.");
    door -= door > fill[fills];
  }
  finish_door(map, door, dx, dy, style);
  return door;
}

int add_door(map_data_t *map, int index, float x, float y, const door_style_t *style, const char **reason) {
  if (index < 0 || index >= map->num_linedefs) return fail(reason, "Click a wall to add a door.");
  maplinedef_t *line = &map->linedefs[index];
  if (line->sidenum[0] == UINT16_MAX) return fail(reason, "Finish the room before adding a door.");
  if (is_door_line(map, line)) return fail(reason, "There is already a door here.");
  mapvertex_t a = map->vertices[line->start], b = map->vertices[line->end];
  double length = hypot(b.x - a.x, b.y - a.y);
  if (length < MIN_DOOR) return fail(reason, "This wall is too short for a door.");
  double dx = (b.x - a.x) / length, dy = (b.y - a.y) / length;
  double click = (x - a.x) * dx + (y - a.y) * dy;
  bool shared = line->sidenum[1] != UINT16_MAX;
  if (shared && map->sidedefs[line->sidenum[0]].sector == map->sidedefs[line->sidenum[1]].sector)
    return fail(reason, "A door needs a room on both sides of the wall.");
  int door = (shared ? door_in_opening : door_through_gap)(map, index, click, dx, dy, length, style, reason);
  if (door >= 0) {
    build_wall_vertex_buffer(map);
    build_floor_vertex_buffer(map);
  }
  return door;
}

// Drop marked lines, then the vertices and sides nothing uses any more.
static bool remove_lines(map_data_t *map, const bool *drop) {
  bool *orphan = calloc(map->num_vertices + 1, sizeof(*orphan));
  uint16_t *vertex = malloc((map->num_vertices + 1) * sizeof(*vertex));
  uint16_t *side = malloc((map->num_sidedefs + 1) * sizeof(*side));
  bool ok = orphan && vertex && side;
  if (ok) {
    int count = 0;
    for (int i = 0; i < map->num_linedefs; i++)
      if (drop[i]) orphan[map->linedefs[i].start] = orphan[map->linedefs[i].end] = true;
    for (int i = 0; i < map->num_linedefs; i++)
      if (!drop[i]) map->linedefs[count++] = map->linedefs[i];
    map->num_linedefs = count;
    memset(side, 0, map->num_sidedefs * sizeof(*side));
    for (int i = 0; i < count; i++) {
      orphan[map->linedefs[i].start] = orphan[map->linedefs[i].end] = false;
      for (int j = 0; j < 2; j++)
        if (map->linedefs[i].sidenum[j] != UINT16_MAX) side[map->linedefs[i].sidenum[j]] = 1;
    }
    int vertices = 0, sides = 0;
    for (int i = 0; i < map->num_vertices; i++) {
      vertex[i] = vertices;
      if (!orphan[i]) map->vertices[vertices++] = map->vertices[i];
    }
    for (int i = 0; i < map->num_sidedefs; i++) {
      bool used = side[i];
      side[i] = sides;
      if (used) map->sidedefs[sides++] = map->sidedefs[i];
    }
    map->num_vertices = vertices;
    map->num_sidedefs = sides;
    for (int i = 0; i < count; i++) {
      maplinedef_t *line = &map->linedefs[i];
      line->start = vertex[line->start];
      line->end = vertex[line->end];
      for (int j = 0; j < 2; j++)
        if (line->sidenum[j] != UINT16_MAX) line->sidenum[j] = side[line->sidenum[j]];
    }
  }
  free(orphan);
  free(vertex);
  free(side);
  return ok;
}

static void remove_sector(map_data_t *map, int sector) {
  map->num_sectors--;
  memmove(map->sectors + sector, map->sectors + sector + 1, (map->num_sectors - sector) * sizeof(*map->sectors));
  for (int i = 0; i < map->num_sidedefs; i++)
    if (map->sidedefs[i].sector > sector) map->sidedefs[i].sector--;
}

static bool delete_line(map_data_t *map, int index, bool *drop, const char **reason) {
  const maplinedef_t *line = &map->linedefs[index];
  drop[index] = true;
  if (line->sidenum[0] == UINT16_MAX && line->sidenum[1] == UINT16_MAX) return remove_lines(map, drop);
  if (line->sidenum[0] == UINT16_MAX || line->sidenum[1] == UINT16_MAX)
    return fail(reason, "This is an outside wall. Delete the whole room instead.") >= 0;
  int keep = map->sidedefs[line->sidenum[0]].sector, gone = map->sidedefs[line->sidenum[1]].sector;
  if (keep == gone) return remove_lines(map, drop);
  // The room with more walls keeps its look. Remove everything that separated the two.
  int walls[2] = {0};
  for (int i = 0; i < map->num_linedefs; i++) {
    int sides[2] = {-1, -1};
    for (int j = 0; j < 2; j++)
      if (map->linedefs[i].sidenum[j] != UINT16_MAX) sides[j] = map->sidedefs[map->linedefs[i].sidenum[j]].sector;
    walls[0] += sides[0] == keep || sides[1] == keep;
    walls[1] += sides[0] == gone || sides[1] == gone;
    if ((sides[0] == keep && sides[1] == gone) || (sides[0] == gone && sides[1] == keep)) drop[i] = true;
  }
  if (walls[1] > walls[0]) { int other = keep; keep = gone; gone = other; }
  for (int i = 0; i < map->num_sidedefs; i++)
    if (map->sidedefs[i].sector == gone) map->sidedefs[i].sector = keep;
  if (!remove_lines(map, drop)) return false;
  remove_sector(map, gone);
  return true;
}

static bool empty_texture(const texname_t name) { return !name[0] || name[0] == '-'; }

static bool delete_room(map_data_t *map, int sector, bool *drop) {
  for (int i = 0; i < map->num_linedefs; i++) {
    maplinedef_t *line = &map->linedefs[i];
    bool touched = false;
    for (int j = 0; j < 2; j++) {
      if (line->sidenum[j] == UINT16_MAX || map->sidedefs[line->sidenum[j]].sector != sector) continue;
      line->sidenum[j] = UINT16_MAX;
      touched = true;
    }
    if (!touched) continue;
    if (line->sidenum[0] == UINT16_MAX && line->sidenum[1] == UINT16_MAX) {
      drop[i] = true;
      continue;
    }
    if (line->sidenum[0] == UINT16_MAX) {
      uint16_t vertex = line->start;
      line->start = line->end;
      line->end = vertex;
      line->sidenum[0] = line->sidenum[1];
      line->sidenum[1] = UINT16_MAX;
    }
    // The former opening becomes solid. Its action no longer has a room to act on.
    line->flags = (line->flags & ~LINE_TWO_SIDED) | LINE_BLOCKING;
    line->special = 0;
    mapsidedef_t wall = map->sidedefs[line->sidenum[0]];
    if (!empty_texture(wall.midtexture)) continue;
    const char *name = !empty_texture(wall.toptexture) ? wall.toptexture :
                       !empty_texture(wall.bottomtexture) ? wall.bottomtexture : get_selected_texture();
    memcpy(wall.midtexture, name, sizeof(texname_t));
    // WADs may share sides between walls, so do not repaint the original.
    if (!add_side(map, wall, &line->sidenum[0])) return false;
  }
  if (!remove_lines(map, drop)) return false;
  remove_sector(map, sector);
  return true;
}

// Straighten the outline where exactly two walls meet.
static bool delete_vertex(map_data_t *map, int index, bool *drop, const char **reason) {
  int lines[2], count = 0;
  for (int i = 0; i < map->num_linedefs; i++) {
    if (map->linedefs[i].start != index && map->linedefs[i].end != index) continue;
    if (count == 2) return fail(reason, "More than two walls meet at this corner. Delete a wall first.") >= 0;
    lines[count++] = i;
  }
  if (!count) {
    map->num_vertices--;
    memmove(map->vertices + index, map->vertices + index + 1, (map->num_vertices - index) * sizeof(*map->vertices));
    for (int i = 0; i < map->num_linedefs; i++) {
      map->linedefs[i].start -= map->linedefs[i].start > index;
      map->linedefs[i].end -= map->linedefs[i].end > index;
    }
    return true;
  }
  const char *needed = "This corner is needed to keep the room closed.";
  if (count == 1) {
    if (map->linedefs[lines[0]].sidenum[0] != UINT16_MAX) return fail(reason, needed) >= 0;
    drop[lines[0]] = true;
    return remove_lines(map, drop);
  }
  maplinedef_t *first = &map->linedefs[lines[0]], *second = &map->linedefs[lines[1]];
  bool aligned = (first->end == index) == (second->start == index);
  for (int j = 0; j < 2; j++) {
    uint16_t a = first->sidenum[j], b = second->sidenum[aligned ? j : !j];
    int room_a = a == UINT16_MAX ? -1 : map->sidedefs[a].sector, room_b = b == UINT16_MAX ? -1 : map->sidedefs[b].sector;
    if (room_a != room_b) return fail(reason, needed) >= 0;
  }
  uint16_t from = first->start == index ? first->end : first->start;
  uint16_t to = second->start == index ? second->end : second->start;
  mapvertex_t a = map->vertices[from], b = map->vertices[to], corner = map->vertices[index];
  if (same_point(a, b) || find_line(map, a, b) >= 0) return fail(reason, needed) >= 0;
  if (orient(a, corner, b)) {
    mapvertex_t ring[] = {a, corner, b};
    if (orient(a, corner, b) > 0) { ring[0] = b; ring[2] = a; }
    for (int i = 0; i < map->num_linedefs; i++) {
      if (i == lines[0] || i == lines[1]) continue;
      mapvertex_t c = map->vertices[map->linedefs[i].start], d = map->vertices[map->linedefs[i].end];
      // A vertex on the new wall would also leave an unsplit junction.
      if (crosses_inside(ring, 3, c, d) || (!orient(a, b, c) && in_segment_interior(a, b, c)) ||
          (!orient(a, b, d) && in_segment_interior(a, b, d)))
        return fail(reason, "Another wall is in the way of straightening this corner.") >= 0;
    }
  }
  if (first->start == index) first->start = to;
  else first->end = to;
  drop[lines[1]] = true;
  return remove_lines(map, drop);
}

static void delete_thing(game_t *game, int index) {
  map_data_t *map = &game->map;
  map->num_things--;
  memmove(map->things + index, map->things + index + 1, (map->num_things - index) * sizeof(*map->things));
#ifdef DOOM_ED_LUA
  for (resident_t **next = &game->residents; *next;) {
    resident_t *r = *next;
    if (r->index == index) {
      *next = r->next;
      r->next = NULL;
      resident_t *rest = game->residents;
      game->residents = r;
      free_residents(game);
      game->residents = rest;
      continue;
    }
    if (r->index > index) r->index--;
    next = &r->next;
  }
  game->target = NULL;
  game->target_valid = false;
#endif
}

bool delete_object(game_t *game, editor_selection_t object, const char **reason) {
  map_data_t *map = &game->map;
  *reason = "The object could not be deleted.";
  int i = object.index;
  if (object.type == ObjTypeThing) {
    if (i >= map->num_things) return false;
    delete_thing(game, i);
    return true;
  }
  bool *drop = calloc(map->num_linedefs + 1, sizeof(*drop));
  if (!drop) return false;
  bool ok = false;
  switch (object.type) {
    case ObjTypePoint: ok = i < map->num_vertices && delete_vertex(map, i, drop, reason); break;
    case ObjTypeLine: ok = i < map->num_linedefs && delete_line(map, i, drop, reason); break;
    case ObjTypeSector:
      if (i >= map->num_sectors) break;
      for (int t = map->num_things; t-- > 0;)
        if (find_player_sector(map, map->things[t].x, map->things[t].y) == &map->sectors[i]) delete_thing(game, t);
      ok = delete_room(map, i, drop);
      break;
    default: break;
  }
  free(drop);
  if (ok) {
    game->player.sector = -1;
    rebuild_map(game);
  }
  return ok;
}
