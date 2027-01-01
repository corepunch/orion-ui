#ifndef __SECTOR_MESH_H__
#define __SECTOR_MESH_H__

#include <mapview/map.h>

int sector_mesh_capacity(const map_data_t *map, int sector);

/* Emits CCW triangles in map XY from closed contours. A failure leaves count at zero. */
bool sector_mesh(const map_data_t *map, int sector,
                 wall_vertex_t *out, int capacity, int *count);

#endif
