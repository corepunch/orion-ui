#include <mapview/gl_compat.h>
#include <mapview/map.h>

// Global variables to add
extern GLuint world_prog;

mapside_texture_t const *get_flat_texture(const char* name);

bool point_in_frustum(vec3 point, vec4 const planes[6]) {
  for (int i = 0; i < 6; i++) {
    const float *plane = planes[i];
    float distance = vdot(point, v3(plane[0], plane[1], plane[2])) + plane[3];
    if (distance < 0.0f) {
      return false; // Point is outside this plane
    }
  }
  return true;
}

void build_floor_vertex_buffer(map_data_t *map) {
  // The importer has already indexed the initial map for thing placement.
  if (map->floors.vao || !map->floors.sectors) {
    if (!build_sector_index(map)) {
      fprintf(stderr, "Cannot index map sectors\n");
      return;
    }
    for (int i = 0; i < map->num_things; i++)
      assign_thing_sector(map, &map->things[i]);
  }
  if (!build_sector_surfaces(map) && !map->floors.vertices) return;
  for (int i = 0; i < map->num_sectors; i++) {
    mapsector2_t *cell = &map->floors.sectors[i];
    if (cell->floor.vertex_count)
      cell->floor.texture = get_flat_texture(cell->sector->floorpic);
    if (cell->ceiling.vertex_count)
      cell->ceiling.texture = get_flat_texture(cell->sector->ceilingpic);
  }
  if (!map->floors.vao) {
    R_GpuGenVertexArrays(1, &map->floors.vao);
    R_GpuGenBuffers(1, &map->floors.vbo);
  }
  // Upload vertex data to GPU
  R_GpuBindVertexArray(map->floors.vao);
  R_GpuBindBuffer(GL_ARRAY_BUFFER, map->floors.vbo);
  R_GpuBufferData(GL_ARRAY_BUFFER, map->floors.num_vertices * sizeof(wall_vertex_t), map->floors.vertices, GL_STATIC_DRAW);
  free(map->floors.vertices);
  map->floors.vertices = NULL;
  
  // Set up vertex attributes
  R_GpuVertexAttribPointer(0, 3, GL_SHORT, GL_FALSE, sizeof(wall_vertex_t), OFFSET_OF(wall_vertex_t, x)); // Position
  R_GpuEnableVertexAttribArray(0);
  R_GpuVertexAttribPointer(1, 2, GL_SHORT, GL_FALSE, sizeof(wall_vertex_t), OFFSET_OF(wall_vertex_t, u)); // UV
  R_GpuEnableVertexAttribArray(1);
  R_GpuVertexAttribPointer(2, 3, GL_BYTE, GL_TRUE, sizeof(wall_vertex_t), OFFSET_OF(wall_vertex_t, nx)); // Normal
  R_GpuEnableVertexAttribArray(2);
  R_GpuVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(wall_vertex_t), OFFSET_OF(wall_vertex_t, color)); // Normal
  R_GpuEnableVertexAttribArray(3);
}

int sectors_drawn = 0;

void draw_visible_walls(const map_data_t *map, int count, bool picking);

static void draw_visible(const map_data_t *map, const mapsector_t *sector,
                         const viewdef_t *view, bool picking) {
  int count = collect_visible_sectors(map, sector ? (int)(sector - map->sectors) : 0, view);
  if (!picking) sectors_drawn = count;
  R_GpuDisable(GL_BLEND);
  if (!picking) {
    R_GpuUniformMatrix4fv(world_prog_mvp, 1, GL_FALSE, view->mvp.m);
    const float viewpos[] = {view->viewpos.x, view->viewpos.y, view->viewpos.z};
    R_GpuUniform3fv(world_prog_viewPos, 1, viewpos);
  }
  extern int pixel;
  R_GpuBindVertexArray(map->floors.vao);
  for (int plane = 0; plane < 2; plane++) {
    R_GpuCullFace(plane ? GL_FRONT : GL_BACK);
    for (int j = 0; j < count; j++) {
      int i = map->floors.visible[j];
      const mapsector2_t *cell = &map->floors.sectors[i];
      const wall_section_t *surface = plane ? &cell->ceiling : &cell->floor;
      if (!surface->vertex_count) continue;
      if (picking) {
        draw_textured_surface_id(surface, i | (plane ? PIXEL_CEILING : PIXEL_FLOOR), GL_TRIANGLES);
      } else {
        float light = cell->sector->lightlevel / 255.0f;
        bool selected = plane ? CHECK_PIXEL(pixel, CEILING, i) : CHECK_PIXEL(pixel, FLOOR, i);
        draw_textured_surface(surface, selected ? HIGHLIGHT(light) : light, GL_TRIANGLES);
      }
    }
  }
  R_GpuCullFace(GL_BACK);
  draw_visible_walls(map, count, picking);
}

void draw_floors(const map_data_t *map, const mapsector_t *sector, const viewdef_t *view) {
  draw_visible(map, sector, view, false);
}

void draw_floor_ids(const map_data_t *map, const mapsector_t *sector, const viewdef_t *view) {
  draw_visible(map, sector, view, true);
}
