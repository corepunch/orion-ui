#include <assert.h>
#include <mapview/sector_mesh.h>

// The CPU path stops immediately before GPU upload.
void draw_floors(const map_data_t *map, const mapsector_t *sector, const viewdef_t *view) {
  (void)map; (void)sector; (void)view;
  assert(false);
}

static map_data_t map;
static mapvertex_t vertices[4096];
static maplinedef_t lines[4096];
static mapsidedef_t sides[2] = {{.sector = 0}, {.sector = 0}};
static mapsector_t sector;

static void reset(void) {
  free_sector_geometry(&map);
  sector = (mapsector_t){.floorheight = -32, .ceilingheight = 160};
  map = (map_data_t){.vertices = vertices, .linedefs = lines, .sectors = &sector,
    .num_sectors = 1, .sidedefs = sides, .num_sidedefs = 2};
}

static void ring(const mapvertex_t *points, int n) {
  int base = map.num_vertices;
  assert(base + n <= (int)ARRAY_LEN(vertices));
  memcpy(vertices + base, points, sizeof(*points) * n);
  map.num_vertices += n;
  for (int i = 0; i < n; i++) {
    // Deliberately unordered lines. The interior can be on either side.
    int a = base + (i + 1) % n, b = base + i;
    lines[map.num_linedefs++] = i % 2
      ? (maplinedef_t){.start = b, .end = a, .sidenum = {UINT16_MAX, 0}}
      : (maplinedef_t){.start = a, .end = b, .sidenum = {0, UINT16_MAX}};
  }
  maplinedef_t first = lines[base];
  lines[base] = lines[base + n / 2];
  lines[base + n / 2] = first;
}

static void box(int x, int y, int size) {
  ring((mapvertex_t[]){{x,y}, {x+size,y}, {x+size,y+size}, {x,y+size}}, 4);
}

static int64_t cross(wall_vertex_t a, wall_vertex_t b, int x, int y) {
  return (int64_t)(b.x - a.x) * (y - a.y) - (int64_t)(b.y - a.y) * (x - a.x);
}

static void check(int64_t area, bool sky) {
  assert(build_sector_index(&map));
  assert(build_sector_surfaces(&map));
  const mapsector2_t *cell = map.floors.sectors;
  uint32_t n = cell->floor.vertex_count;
  assert(n && !(n % 3) && !cell->floor.vertex_start);
  assert(cell->ceiling.vertex_count == (sky ? 0 : n));
  assert(map.floors.num_vertices == n * (sky ? 1 : 2));
  if (!sky) assert(cell->ceiling.vertex_start == n);
  const wall_vertex_t *v = map.floors.vertices;
  int64_t sum = 0;
  for (uint32_t i = 0; i < n; i++) {
    assert(v[i].z == sector.floorheight && v[i].nz == 127);
    assert(v[i].u == v[i].x && v[i].v == v[i].y);
    if (!sky) {
      assert(v[n+i].z == sector.ceilingheight && v[n+i].nz == -127);
      assert(v[n+i].x == v[i].x && v[n+i].y == v[i].y);
      assert(v[n+i].u == v[i].u && v[n+i].v == v[i].v);
    }
    if (i % 3) continue;
    int64_t twice = cross(v[i], v[i+1], v[i+2].x, v[i+2].y);
    assert(twice > 0);
    sum += twice;
  }
  assert(sum == 2 * area);
  // Compare coverage against ray casting independently of the chosen diagonals.
  for (int y = -15; y < 145; y += 3) {
    for (int x = -15; x < 145; x += 3) {
      bool covered = false, boundary = false;
      for (uint32_t i = 0; i < n; i += 3) {
        int64_t a = cross(v[i], v[i+1], x, y);
        int64_t b = cross(v[i+1], v[i+2], x, y);
        int64_t c = cross(v[i+2], v[i], x, y);
        if (a < 0 || b < 0 || c < 0) continue;
        if (!a || !b || !c) boundary = true;
        else { assert(!covered); covered = true; }
      }
      if (!boundary) assert(covered == point_in_sector(&map, x, y, 0));
    }
  }
}

int main(void) {
  reset();
  ring((mapvertex_t[]){{0,0},{65,0},{0,128}}, 3);
  check(4160, false);
  assert(point_in_sector(&map, 64, 1, 0));
  assert(!point_in_sector(&map, 64, 2, 0));

  reset();
  box(0, 0, 96);
  ring((mapvertex_t[]){{96,32},{128,16},{128,48}}, 3);
  check(96 * 96 + 512, false);

  reset();
  box(0, 0, 64);
  vertices[map.num_vertices++] = (mapvertex_t){96,0};
  lines[map.num_linedefs++] = (maplinedef_t){.start=1,.end=4,.sidenum={0,UINT16_MAX}};
  check(4096, false);
  reset();
  map.num_vertices = 2;
  map.num_linedefs = 1;
  lines[0] = (maplinedef_t){.start=0,.end=1,.sidenum={0,UINT16_MAX}};
  assert(build_sector_index(&map) && build_sector_surfaces(&map));
  assert(!map.floors.num_vertices);

  reset();
  box(0, 0, 64);
  // An open chain can cross itself without invalidating a closed contour.
  const mapvertex_t chain[] = {{3912,736},{3864,784},{3856,704},{3888,712},{3912,696},{3910,740}};
  int base = map.num_vertices;
  memcpy(vertices + base, chain, sizeof(chain));
  map.num_vertices += ARRAY_LEN(chain);
  for (int i = 0; i + 1 < (int)ARRAY_LEN(chain); i++)
    lines[map.num_linedefs++] = (maplinedef_t){
      .start = base + i, .end = base + i + 1, .sidenum = {UINT16_MAX, 0}
    };
  check(4096, false);

  reset();
  mapvertex_t perimeter[1200];
  for (int i = 0; i < 300; i++) {
    perimeter[i] = (mapvertex_t){i,0};
    perimeter[300+i] = (mapvertex_t){300,i};
    perimeter[600+i] = (mapvertex_t){300-i,300};
    perimeter[900+i] = (mapvertex_t){0,300-i};
  }
  ring(perimeter, 1200);
  check(90000, false);

  reset();
  box(0, 0, 128);
  check(128 * 128, false);
  vertices[1].x = vertices[2].x = 160;
  sector.floorheight = 48;
  sector.ceilingheight = 256;
  check(160 * 128, false);
  assert(map.floors.sectors[0].bbox[BOXRIGHT] == 160);
  memcpy(sector.ceilingpic, "F_SKY1", 6);
  check(160 * 128, true);

  reset();
  ring((mapvertex_t[]){{0,0},{128,0},{128,32},{32,32},{32,128},{0,128}}, 6);
  check(128 * 128 - 96 * 96, false);
  reset();
  ring((mapvertex_t[]){{0,0},{128,0},{128,128},{80,128},{80,8},{48,8},{48,128},{0,128}}, 8);
  check(128 * 128 - 32 * 120, false);
  reset();
  box(-16, -16, 144);
  box(0, 0, 48);
  box(12, 12, 12);
  box(64, 32, 48);
  box(132, 0, 12);
  lines[map.num_linedefs++] = (maplinedef_t){.start = 0, .end = 2, .sidenum = {0, 1}};
  check(144 * 144 - 2 * 48 * 48 + 2 * 12 * 12, false);

  reset();
  box(0, 0, 32);
  box(32, 32, 32);
  check(2048, false);
  reset();
  ring((mapvertex_t[]){{-32768,-32768},{32767,-32768},{32767,32767},{-32768,32767}}, 4);
  check(INT64_C(65535) * 65535, false);
  wall_vertex_t tiny[3];
  int count = 42;
  assert(!sector_mesh(&map, 0, tiny, 3, &count) && count == 0);

  reset();
  ring((mapvertex_t[]){{0,0},{96,96},{0,96},{96,0}}, 4);
  assert(build_sector_index(&map));
  wall_vertex_t scratch[60];
  assert(!sector_mesh(&map, 0, scratch, ARRAY_LEN(scratch), &count) && count == 0);
  reset();
  puts("Doom Ed floor and ceiling geometry: OK");
  return 0;
}
