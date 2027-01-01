#include <mapview/map.h>
#include <math.h>

int build_wall_span(const map_data_t *map, int index, wall_span_t *span,
                    wall_vertex_t *vertices, uint32_t start) {
  const maplinedef_t *line = &map->linedefs[index];
  mapvertex_t ends[] = {map->vertices[line->start], map->vertices[line->end]};
  float dx = ends[1].x - ends[0].x, dy = ends[1].y - ends[0].y;
  float length = sqrtf(dx * dx + dy * dy);
  int faces = 0;
  *span = (wall_span_t){0};
  if (!length) return 0;
  bool shared = line->sidenum[0] != UINT16_MAX && line->sidenum[1] != UINT16_MAX;
  int color = shared ? 0x00e0b000 : 0x00408040;
  for (int side = 0; side < 2; side++) {
    uint16_t id = line->sidenum[side];
    if (id == UINT16_MAX) continue;
    const mapsidedef_t *def = &map->sidedefs[id];
    const mapsector_t *room = &map->sectors[def->sector];
    const mapsector_t *other = shared ? &map->sectors[map->sidedefs[line->sidenum[!side]].sector] : room;
    int floor = room->floorheight, ceiling = room->ceilingheight;
    if (floor >= ceiling) continue;
    int sill = MIN(ceiling, MAX(floor, other->floorheight));
    int lintel = MAX(sill, MIN(ceiling, other->ceilingheight));
    const int heights[] = {floor, sill, lintel, ceiling};
    const int kinds[] = {PIXEL_BOTTOM, PIXEL_MID, PIXEL_TOP};
    const char *names[] = {def->bottomtexture, def->midtexture, def->toptexture};
    int8_t nx = (side ? -dy : dy) * 127 / length;
    int8_t ny = (side ? dx : -dx) * 127 / length;
    for (int j = 0; j < 3; j++) {
      int bottom = heights[j], top = heights[j + 1];
      if (bottom == top) continue;
      // Adjacent outdoor sectors share a continuous sky above the opening.
      if (kinds[j] == PIXEL_TOP && sky_ceiling(room) && sky_ceiling(other)) continue;
      const mapside_texture_t *texture = get_texture(names[j]);
      if (!texture && kinds[j] == PIXEL_MID) continue;
      span->faces[faces] = (wall_face_t){texture, start + faces * 4 + 1, id | kinds[j]};
      for (int k = 0; k < 4; k++) {
        bool far = k == 1 || k == 2;
        mapvertex_t p = ends[side ^ far];
        int u = def->textureoffset + (far ? (int)length : 0);
        int v = def->rowoffset + (k < 2 ? top - bottom : 0);
        vertices[faces * 4 + k] = (wall_vertex_t){p.x, p.y, k < 2 ? bottom : top,
          u, v, nx, ny, 0, color};
      }
      faces++;
    }
  }
  if (faces) return faces * 4;
  // Untextured portals and unfinished strokes still appear in the 2D editor.
  for (int i = 0; i < 2; i++)
    vertices[i] = (wall_vertex_t){.x = ends[i].x, .y = ends[i].y, .color = 0x00ffff00};
  return 2;
}
