#ifndef CHARACTER_STAND_H
#define CHARACTER_STAND_H
/* Where the standing body meets the drawing. */
#include "body.h"

static bool stand_take(stand_t *stand, const mesh_t *mesh, const rig_t *rig, const drawing_t *drawn, char error[CHARACTER_ERROR]) {
	const list_t *hips = mesh_section(mesh, "hips"), *pit = mesh_side(mesh, "armWidth", true);
	double low = INFINITY, high = -INFINITY, middle = 0;
	if (!hips || !pit || !pit->count) return character_fail(error, "The body has no rings at the hips and the armpit");
	mesh_pose(mesh, rig_standing(rig), stand->point, stand->normal);
	for (int i = 0; i < hips->count; i++) low = fmin(low, stand->point[hips->at[i]].x), high = fmax(high, stand->point[hips->at[i]].x);
	for (int side = 0; side < 2; side++) {
		const list_t *sole = mesh_side(mesh, "shoeSole", !side);
		double back = INFINITY, front = -INFINITY;
		if (!sole || !sole->count) return character_fail(error, "The body has no soles");
		for (int i = 0; i < sole->count; i++) back = fmin(back, stand->point[sole->at[i]].z), front = fmax(front, stand->point[sole->at[i]].z);
		middle += (back + front) / 2;
	}
	stand->armpit = stand->point[pit->at[0]].y;
	const vec_t shift = vec((low + high) / 2, 0, middle / 2);
	for (int i = 0; i < mesh->vertices; i++) stand->point[i] = vec_sub(stand->point[i], shift);
	stand->toe = drawn->spec->axes[VIEW_SIDE] + drawing_ahead(drawn, drawn->spec->axes[VIEW_SIDE]) / drawn->scale[VIEW_SIDE];
	return true;
}
#endif
