#include <assert.h>

#include <editor/editor.h>

void draw_floors(const map_data_t *data, const mapsector_t *sector, const viewdef_t *view) {
  (void)data; (void)sector; (void)view;
  assert(false);
}

static map_data_t map;
static int wall_rebuilds, floor_rebuilds;

static char selected_wall[9] = "STARTAN3", selected_flat[9] = "FLOOR4_8";
const char *get_selected_texture(void) { return selected_wall; }
const char *get_selected_flat_texture(void) { return selected_flat; }

const mapside_texture_t *get_texture(const char *name) {
  static const mapside_texture_t texture = {0};
  return name[0] && name[0] != '-' ? &texture : NULL;
}

void build_wall_vertex_buffer(map_data_t *data) {
  wall_rebuilds++;
  for (int i = 0; i < data->num_linedefs; i++) {
    maplinedef_t const *line = &data->linedefs[i];
    assert(line->start < data->num_vertices && line->end < data->num_vertices);
    assert(line->start != line->end);
    assert(line->sidenum[1] == UINT16_MAX || line->sidenum[0] != UINT16_MAX);
    for (int side = 0; side < 2; side++) {
      uint16_t id = line->sidenum[side];
      if (id == UINT16_MAX) continue;
      assert(id < data->num_sidedefs && data->sidedefs[id].sector < data->num_sectors);
    }
  }
}

void build_floor_vertex_buffer(map_data_t *data) {
  floor_rebuilds++;
  assert(build_sector_index(data));
  assert(build_sector_surfaces(data));
  for (int sector = 0; sector < data->num_sectors; sector++) {
    // Each sector boundary must be a closed chain, with its interior on the right.
    int *degree = calloc(data->num_vertices, sizeof(*degree));
    assert(degree);
    int edges = 0;
    for (int i = 0; i < data->num_linedefs; i++) {
      maplinedef_t const *line = &data->linedefs[i];
      for (int side = 0; side < 2; side++) {
        uint16_t id = line->sidenum[side];
        if (id == UINT16_MAX || data->sidedefs[id].sector != sector) continue;
        degree[line->start] += side ? -1 : 1;
        degree[line->end] += side ? 1 : -1;
        edges++;
      }
    }
    const mapsector2_t *cell = &data->floors.sectors[sector];
    assert(cell->floor.vertex_count == cell->ceiling.vertex_count);
    int64_t twice_area = 0;
    for (uint32_t j = 0; j < cell->floor.vertex_count; j += 3) {
      const wall_vertex_t *v = data->floors.vertices + cell->floor.vertex_start + j;
      twice_area += (v[1].x - v[0].x) * (v[2].y - v[0].y) -
                    (v[1].y - v[0].y) * (v[2].x - v[0].x);
    }
    assert(twice_area == (sector ? 2 * 64 * 64 : 2 * 128 * 128));
    assert(edges >= 3);
    for (int i = 0; i < data->num_vertices; i++) assert(degree[i] == 0);
    free(degree);
  }
}

static void draw(uint16_t a, uint16_t b, bool expected) {
  bool closed;
  assert(draw_room_edge(&map, a, b, &closed));
  assert(closed == expected);
}

static void clear_map(void) {
  free_sector_geometry(&map);
  free(map.vertices);
  free(map.linedefs);
  free(map.sidedefs);
  free(map.sectors);
  map = (map_data_t){0};
}

static void test_blank_maps(void) {
  static const struct {
    map_format_t format;
    char wall[9], flat[9];
  } palettes[] = {
    { MAP_FORMAT_DOOM, "ASHWALL2", "FLOOR0_1" },
    { MAP_FORMAT_DOOM, "ALTAR01", "F_CAVE01" },
    { MAP_FORMAT_HEXEN, "CASTLE07", "F_001" },
  };
  const mapvertex_t corners[] = {{-64,-64}, {-64,64}, {64,64}, {64,-64}};
  for (size_t p = 0; p < ARRAY_LEN(palettes); p++) {
    for (int direction = -1; direction <= 1; direction += 2) {
      map.format = palettes[p].format;
      memcpy(selected_wall, palettes[p].wall, sizeof(texname_t));
      memcpy(selected_flat, palettes[p].flat, sizeof(texname_t));
      for (int i = 0; i < 4; i++) {
        assert(add_vertex(&map, corners[(4 + i * direction) % 4]) == i);
        if (i) draw(i - 1, i, false);
      }
      assert(!map.num_sectors && !map.num_sidedefs);
      int first = -1;
      assert(point_exists(corners[0], &map, &first) && first == 0);
      draw(3, first, true);
      assert(map.num_sectors == 1 && map.num_sidedefs == 4);
      assert(find_player_sector(&map, 0, 0) == map.sectors);
      assert(!memcmp(map.sectors->floorpic, selected_flat, sizeof(texname_t)));
      assert(!memcmp(map.sectors->ceilingpic, selected_flat, sizeof(texname_t)));
      for (int i = 0; i < 4; i++) {
        const maplinedef_t *line = map.linedefs + i;
        assert(line->flags == 1 && line->sidenum[1] == UINT16_MAX);
        assert(!memcmp(map.sidedefs[line->sidenum[0]].midtexture, selected_wall, sizeof(texname_t)));
        wall_span_t span;
        wall_vertex_t v[16];
        assert(build_wall_span(&map, i, &span, v, 0) == 4);
        assert(v[0].z == 0 && v[2].z == 128);
        assert(v[0].x * v[0].nx + v[0].y * v[0].ny < 0);
      }
      clear_map();
    }
  }
}

int main(void) {
  // Draw the first room counter-clockwise so every one-sided wall must be reversed.
  uint16_t a = add_vertex(&map, (mapvertex_t){0, 0});
  uint16_t b = add_vertex(&map, (mapvertex_t){128, 0});
  uint16_t c = add_vertex(&map, (mapvertex_t){128, 128});
  uint16_t d = add_vertex(&map, (mapvertex_t){0, 128});
  draw(a, b, false);
  draw(b, c, false);
  draw(c, d, false);
  draw(d, a, true);
  assert(wall_rebuilds == 4 && floor_rebuilds == 1);
  assert(map.num_sectors == 1 && map.num_sidedefs == 4);
  assert(map.linedefs[1].start == c && map.linedefs[1].end == b);

  // The adjoining room uses only a portion of the east wall and spans two cut segments.
  uint16_t low = split_linedef(&map, 1, 128, 32);
  uint16_t mid = split_linedef(&map, 1, 128, 64);
  uint16_t high = split_linedef(&map, 1, 128, 96);
  assert(map.num_vertices == 7 && map.num_linedefs == 7 && floor_rebuilds == 4);
  assert(split_linedef(&map, 1, 128, 96) == high && map.num_vertices == 7);
  uint16_t reused_side = map.linedefs[5].sidenum[0];
  map.linedefs[0].sidenum[0] = reused_side;
  map.sectors[0].floorheight = 16;
  map.sectors[0].ceilingheight = 144;
  map.sectors[0].special = 7;
  map.sectors[0].tag = 11;
  mapsector_t original = map.sectors[0];

  uint16_t out_low = add_vertex(&map, (mapvertex_t){192, 32});
  uint16_t out_high = add_vertex(&map, (mapvertex_t){192, 96});
  draw(low, out_low, false);
  draw(out_low, out_high, false);
  draw(out_high, high, true);
  assert(map.num_sectors == 2 && map.num_linedefs == 10 && floor_rebuilds == 5);
  assert(memcmp(&map.sectors[0], &original, sizeof(original)) == 0);
  assert(map.sectors[1].floorheight == 16 && map.sectors[1].ceilingheight == 144);
  assert(map.sectors[1].special == 0 && map.sectors[1].tag == 0);
  int portals = 0;
  for (int i = 0; i < map.num_linedefs; i++) {
    maplinedef_t const *line = &map.linedefs[i];
    if (line->sidenum[1] == UINT16_MAX) continue;
    assert(line->flags == 4);
    assert(line->start == mid || line->end == mid);
    assert(map.sidedefs[line->sidenum[0]].sector == 0);
    assert(map.sidedefs[line->sidenum[1]].sector == 1);
    assert(map.sidedefs[line->sidenum[0]].midtexture[0] == 0);
    assert(map.sidedefs[line->sidenum[1]].midtexture[0] == 0);
    portals++;
  }
  assert(portals == 2);
  wall_span_t span;
  wall_vertex_t wall[16];
  assert(build_wall_span(&map, 5, &span, wall, 0) == 2);
  map.sectors[1].floorheight = 64;
  map.sectors[1].ceilingheight = 112;
  assert(build_wall_span(&map, 5, &span, wall, 0) == 8);
  assert(wall[0].z == 16 && wall[2].z == 64);
  assert(wall[4].z == 112 && wall[6].z == 144);
  mapsector_t saved_sectors[] = {map.sectors[0], map.sectors[1]};
  memcpy(map.sectors[0].ceilingpic, "F_SKY001", 8);
  assert(build_wall_span(&map, 5, &span, wall, 0) == 8);
  memcpy(map.sectors[1].ceilingpic, "F_SKY1", 7);
  assert(build_wall_span(&map, 5, &span, wall, 0) == 4);
  assert(wall[0].z == 16 && wall[2].z == 64);
  memcpy(map.sectors, saved_sectors, sizeof(saved_sectors));
  map.sectors[1].floorheight = 16;
  map.sectors[1].ceilingheight = 144;
  assert(map.linedefs[5].sidenum[0] != reused_side);
  assert(map.linedefs[0].sidenum[0] == reused_side);
  assert(memcmp(map.sidedefs[reused_side].midtexture, "STARTAN3", sizeof(texname_t)) == 0);

  // Splitting the portal preserves both sides, flags, and action on each piece.
  map.linedefs[5].special = 12;
  maplinedef_t old_portal = map.linedefs[5];
  assert(old_portal.sidenum[1] != UINT16_MAX);
  uint16_t portal_vertex = split_linedef(&map, 5, 128, 48);
  maplinedef_t new_portal = map.linedefs[map.num_linedefs - 1];
  assert(portal_vertex == map.num_vertices - 1);
  assert(new_portal.start == portal_vertex && new_portal.end == old_portal.end);
  assert(new_portal.flags == old_portal.flags && new_portal.special == old_portal.special);
  for (int side = 0; side < 2; side++) {
    assert(new_portal.sidenum[side] != old_portal.sidenum[side]);
    assert(memcmp(&map.sidedefs[new_portal.sidenum[side]], &map.sidedefs[old_portal.sidenum[side]],
                  sizeof(mapsidedef_t)) == 0);
  }
  assert(floor_rebuilds == 6);

  bool closed;
  assert(!draw_room_edge(&map, a, b, &closed) && !closed);
  assert(!draw_room_edge(&map, a, a, &closed) && !closed);
  assert(!draw_room_edge(&map, a, out_high, &closed) && !closed);
  assert(map.num_linedefs == 11 && map.num_sectors == 2);

  viewdef_t view = {0};
  assert(find_player_sector(&map, 160, 48) == &map.sectors[1]);
  assert(collect_visible_sectors(&map, 0, &view) == 2);
  assert(map.floors.visible[1] == 1);
  view.frame++;
  view.frustum[0][0] = -1;
  view.frustum[0][3] = 100;
  assert(collect_visible_sectors(&map, 0, &view) == 1);
  view.frame++;
  view.frustum[0][0] = 0;
  map.sectors[1].floorheight = map.sectors[0].ceilingheight;
  assert(collect_visible_sectors(&map, 0, &view) == 1);
  view.frame++;
  map.sectors[1].floorheight = 64;
  assert(collect_visible_sectors(&map, 1, &view) == 2);
  clear_map();
  test_blank_maps();
  puts("Doom Ed room editing: OK");
  return 0;
}
