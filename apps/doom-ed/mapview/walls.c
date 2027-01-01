#include <mapview/gl_compat.h>
#include <math.h>

#include <mapview/map.h>

extern GLuint no_tex, white_tex;
extern int pixel;

void build_wall_vertex_buffer(map_data_t *map) {
  // At most one upper, one lower and two middle quads per linedef.
  wall_vertex_t *vertices = malloc((size_t)map->num_linedefs * 16 * sizeof(*vertices));
  wall_span_t *sections = calloc(map->num_linedefs, sizeof(*sections));
  if ((!sections || !vertices) && map->num_linedefs) {
    free(vertices);
    free(sections);
    fprintf(stderr, "Cannot allocate wall mesh\n");
    return;
  }
  free(map->walls.sections);
  map->walls.sections = sections;
  map->walls.num_vertices = 0;
  // Create VAO for walls if not already created
  if (!map->walls.vao) {
    R_GpuGenVertexArrays(1, &map->walls.vao);
    R_GpuGenBuffers(1, &map->walls.vbo);
  }

  for (int i = 0; i < map->num_linedefs; i++) {
    uint32_t start = map->walls.num_vertices;
    map->walls.num_vertices += build_wall_span(map, i, &sections[i], vertices + start, start);
  }

  // Upload vertex data to GPU
  R_GpuBindVertexArray(map->walls.vao);
  R_GpuBindBuffer(GL_ARRAY_BUFFER, map->walls.vbo);
  R_GpuBufferData(GL_ARRAY_BUFFER, map->walls.num_vertices * sizeof(wall_vertex_t), vertices, GL_STATIC_DRAW);
  free(vertices);
  
  // Set up vertex attributes
  R_GpuVertexAttribPointer(0, 3, GL_SHORT, GL_FALSE, sizeof(wall_vertex_t), OFFSET_OF(wall_vertex_t, x)); // Position
  R_GpuEnableVertexAttribArray(0);
  R_GpuVertexAttribPointer(1, 2, GL_SHORT, GL_FALSE, sizeof(wall_vertex_t), OFFSET_OF(wall_vertex_t, u)); // UV
  R_GpuEnableVertexAttribArray(1);
  R_GpuVertexAttribPointer(2, 3, GL_BYTE, GL_TRUE, sizeof(wall_vertex_t), OFFSET_OF(wall_vertex_t, nx)); // Normal
  R_GpuEnableVertexAttribArray(2);
  R_GpuVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(wall_vertex_t), OFFSET_OF(wall_vertex_t, color)); // Color
  R_GpuEnableVertexAttribArray(3);

}

// Helper function to draw a textured quad from the wall vertex buffer
void draw_textured_surface(wall_section_t const *surface, float light, int mode) {
  if (!surface->vertex_count) return;
  if (surface->texture) {
    R_GpuBindTexture(GL_TEXTURE_2D, surface->texture->texture);
    R_GpuUniform2f(world_prog_tex0_size, surface->texture->width, surface->texture->height);
  } else {
    R_GpuBindTexture(GL_TEXTURE_2D, no_tex);
    R_GpuUniform2f(world_prog_tex0_size, 1, 1);
  }
  R_GpuUniform1i(world_prog_tex0, 0);
  R_GpuUniform1f(world_prog_light, light);
  
  // Draw 4 vertices starting at vertex_start
  R_GpuDrawArrays(mode, surface->vertex_start, surface->vertex_count);
}

// Helper function to draw a textured quad from the wall vertex buffer
void draw_textured_surface_id(wall_section_t const *surface, uint32_t id, int mode) {
  if (!surface->vertex_count) return;
  uint8_t *c = (uint8_t *)&id;

  R_GpuBindTexture(GL_TEXTURE_2D, white_tex);
  R_GpuUniform1i(ui_prog_tex0, 0);
  R_GpuUniform2f(ui_prog_tex0_size, 1, 1);
  R_GpuUniform4f(ui_prog_color, c[0]/255.f, c[1]/255.f, c[2]/255.f, c[3]/255.f);
  
  // Draw 4 vertices starting at vertex_start
  R_GpuDrawArrays(mode, surface->vertex_start, surface->vertex_count);
}

void draw_visible_walls(const map_data_t *map, int count, bool picking) {
  R_GpuBindVertexArray(map->walls.vao);
  if (picking) {
    R_GpuDisableVertexAttribArray(3);
    R_GpuVertexAttrib4f(3, 0, 0, 0, 0);
  }
  for (int j = 0; j < count; j++) {
    int index = map->floors.visible[j];
    const mapsector2_t *cell = &map->floors.sectors[index];
    float light = cell->sector->lightlevel / 255.0f;
    for (uint32_t k = 0; k < cell->line_count; k++) {
      uint32_t i = map->floors.lines[cell->first_line + k];
      const wall_span_t *span = &map->walls.sections[i];
      for (size_t f = 0; f < ARRAY_LEN(span->faces); f++) {
        const wall_face_t *face = &span->faces[f];
        if (!face->first_plus_one) break;
        if (map->sidedefs[face->id & ~PIXEL_MASK].sector != index) continue;
        wall_section_t surface = {face->first_plus_one - 1, 4, face->texture};
        if (picking) draw_textured_surface_id(&surface, face->id, GL_TRIANGLE_FAN);
        else draw_textured_surface(&surface, (uint32_t)pixel == face->id ? HIGHLIGHT(light) : light,
                                   GL_TRIANGLE_FAN);
      }
    }
  }
  if (picking) R_GpuEnableVertexAttribArray(3);
  R_GpuBindTexture(GL_TEXTURE_2D, 0);
}
