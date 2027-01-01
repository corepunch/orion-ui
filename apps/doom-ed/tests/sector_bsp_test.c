#include <assert.h>

#include <mapview/bsp.h>

enum {
  GRID_COLUMNS = 5,
  GRID_ROWS = 4,
  OVERLAP_SECTOR = GRID_COLUMNS * GRID_ROWS,
  TRIANGLE_SECTOR,
  SECTOR_COUNT,
  MAX_LINES = SECTOR_COUNT * 4 + 1,
};

static map_data_t map;
static mapvertex_t vertices[MAX_LINES];
static maplinedef_t lines[MAX_LINES];
static mapsidedef_t sides[SECTOR_COUNT];
static mapsector_t sectors[SECTOR_COUNT];
static mapsector_t const *render_start;

void draw_floors(map_data_t const *draw_map, mapsector_t const *sector,
                 viewdef_t const *viewdef) {
  assert(draw_map == &map);
  assert(viewdef);
  render_start = sector;
}

static void add_line(int start, int end, int front, int back) {
  assert(map.num_linedefs < MAX_LINES);
  lines[map.num_linedefs++] = (maplinedef_t) {
    .start = start, .end = end, .sidenum = {front, back},
  };
}

static void add_polygon(int sector, mapvertex_t const *points, int count) {
  int start = map.num_vertices;
  assert(start + count <= MAX_LINES);
  for (int i = 0; i < count; i++) {
    vertices[map.num_vertices++] = points[i];
    add_line(start + i, start + (i + 1) % count, sector, UINT16_MAX);
  }
  sides[sector].sector = sector;
}

static void add_rectangle(int sector, int x, int y, int width, int height) {
  mapvertex_t points[] = {{x, y}, {x + width, y}, {x + width, y + height}, {x, y + height}};
  add_polygon(sector, points, 4);
}

static void init_map(void) {
  map.vertices = vertices;
  map.linedefs = lines;
  map.sidedefs = sides;
  map.num_sidedefs = SECTOR_COUNT;
  map.sectors = sectors;
  map.num_sectors = SECTOR_COUNT;
  for (int row = 0; row < GRID_ROWS; row++) {
    for (int column = 0; column < GRID_COLUMNS; column++) {
      int sector = row * GRID_COLUMNS + column;
      add_rectangle(sector, column * 128, row * 128, 96, 96);
      sectors[sector].floorheight = -16;
    }
  }
  add_rectangle(OVERLAP_SECTOR, 64, 16, 448, 64);
  sectors[OVERLAP_SECTOR].floorheight = 16;

  mapvertex_t triangle[] = {{100, 0}, {124, 0}, {100, 100}};
  add_polygon(TRIANGLE_SECTOR, triangle, 3);

  int start = map.num_vertices;
  vertices[map.num_vertices++] = (mapvertex_t){150, 16};
  vertices[map.num_vertices++] = (mapvertex_t){150, 80};
  add_line(start, start + 1, 1, 1);
}

static mapsector_t const *render_from(int x, int y) {
  viewdef_t view = {.viewpos = {x, y, 0}};
  render_start = NULL;
  draw_bsp(&map, &view);
  return render_start;
}

static void check_lookup(void) {
  for (int row = 0; row < GRID_ROWS; row++) {
    for (int column = 0; column < GRID_COLUMNS; column++) {
      int sector = row * GRID_COLUMNS + column;
      assert(find_player_sector(&map, column * 128 + 16, row * 128 + 8) == &sectors[sector]);
    }
  }
  assert(find_player_sector(&map, 140, 32) == &sectors[OVERLAP_SECTOR]);
  assert(find_player_sector(&map, 304, 32) == &sectors[OVERLAP_SECTOR]);
  assert(find_player_sector(&map, 103, 10) == &sectors[TRIANGLE_SECTOR]);
  assert(!find_player_sector(&map, 122, 95));
  assert(!find_player_sector(&map, 96, 8));
  assert(!find_player_sector(&map, -1, 8));
  assert(!find_player_sector(&map, INT32_MAX, INT32_MIN));
  assert(point_in_sector(&map, 140, 32, 1));
  assert(render_from(140, 32) == &sectors[1]);
  assert(render_from(400, 150) == &sectors[8]);
  assert(render_from(-1, -1) == &sectors[0]);
}

int main(void) {
  assert(!find_player_sector(&map, 0, 0));
  assert(!render_from(0, 0));
  init_map();
  check_lookup();
  assert(build_sector_index(&map));
  assert(map.bsp);
  check_lookup();

  sectors[1].floorheight = sectors[OVERLAP_SECTOR].floorheight;
  assert(find_player_sector(&map, 140, 32) == &sectors[1]);
  sectors[1].floorheight = -16;

  for (int i = 0; i < 4; i++)
    vertices[i].x += 700;
  assert(build_sector_index(&map));
  assert(map.bsp);
  assert(!find_player_sector(&map, 16, 8));
  assert(find_player_sector(&map, 716, 8) == &sectors[0]);
  assert(render_from(716, 8) == &sectors[0]);

  destroy_sector_bsp(&map);
  assert(!map.bsp);
  assert(find_player_sector(&map, 716, 8) == &sectors[0]);
  free_sector_geometry(&map);
  assert(!map.floors.sectors && !map.floors.lines);
  assert(find_player_sector(&map, 716, 8) == &sectors[0]);
  puts("sector BSP tests passed");
  return 0;
}
