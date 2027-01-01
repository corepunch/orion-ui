#ifndef __EDITOR_GEOMETRY_H__
#define __EDITOR_GEOMETRY_H__

#include <mapview/map.h>

enum { LINE_BLOCKING = 1, LINE_TWO_SIDED = 4, LINE_LOWER_UNPEGGED = 16 };

// Twice the signed area. Negative values put c to the right of a to b.
int64_t orient(mapvertex_t a, mapvertex_t b, mapvertex_t c);
bool in_segment_interior(mapvertex_t a, mapvertex_t b, mapvertex_t p);
// Each path entry is a linedef index times two. The low bit selects the side facing the room.
bool create_room(map_data_t *map, int const *path, int count);

#endif
