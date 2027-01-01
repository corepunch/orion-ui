/* A striped box that bends at its middle: the smallest model with two joints, an image and a clip.
   <model plugin="box" size="60 180 40" clip="bend"/> */
#include "../../model_plugin.h"
#include <math.h>
#include <stdio.h>

#define RINGS 9
#define CORNERS 4
#define IMAGE_SIZE 8
#define BEND 0.35f        /* sine of half the bend: about 40 degrees */
#define CM_PER_METRE 100.0f

static const char *build(const scener_model_builder_t *b) {
	float size[3];
	if (sscanf(b->attribute(b->context, "size", "60 180 40"), "%f %f %f", &size[0], &size[1], &size[2]) != 3 || !(size[0] > 0 && size[1] > 0 && size[2] > 0))
		return "size needs three positive lengths in cm";
	float x = size[0] / CM_PER_METRE / 2, height = size[1] / CM_PER_METRE, z = size[2] / CM_PER_METRE / 2;

	int foot = b->joint(b->context, &(scener_model_joint_t){-1, {0, 0, 0}, {0, 0, 0, 1}, {1, 1, 1}, NULL});
	int waist = b->joint(b->context, &(scener_model_joint_t){foot, {0, height / 2, 0}, {0, 0, 0, 1}, {1, 1, 1}, NULL});

	uint8_t pixels[IMAGE_SIZE * IMAGE_SIZE * 4];
	for (int i = 0; i < IMAGE_SIZE * IMAGE_SIZE; i++) {
		int dark = i / IMAGE_SIZE % 2;
		pixels[i * 4] = dark ? 40 : 240; pixels[i * 4 + 1] = dark ? 90 : 190; pixels[i * 4 + 2] = dark ? 140 : 60; pixels[i * 4 + 3] = 255;
	}
	int stripes = b->image(b->context, &(scener_model_image_t){pixels, IMAGE_SIZE, IMAGE_SIZE, false, false});

	/* Each side has its own vertices, for hard edges: a column of rings per side, then the two caps. */
	static const float corner[CORNERS][2] = {{-1, 1}, {1, 1}, {1, -1}, {-1, -1}}, out[CORNERS][2] = {{0, 1}, {1, 0}, {0, -1}, {-1, 0}};
	scener_model_vertex_t v[CORNERS * RINGS * 2 + CORNERS * 2];
	uint32_t t[(CORNERS * (RINGS - 1) * 2 + 4) * 3];
	int nv = 0, nt = 0;
	for (int side = 0; side < CORNERS; side++) for (int ring = 0; ring < RINGS; ring++) for (int k = 0; k < 2; k++) {
		const float *c = corner[(side + k) % CORNERS];
		float up = (float)ring / (RINGS - 1), upper = fminf(fmaxf((up - 0.25f) * 2, 0), 1);
		if (ring && !k) {
			uint32_t at = (uint32_t)nv, quad[6] = {at - 2, at - 1, at + 1, at - 2, at + 1, at};
			for (int i = 0; i < 6; i++) t[nt++] = quad[i];
		}
		v[nv++] = (scener_model_vertex_t){{c[0] * x, up * height, c[1] * z}, {out[side][0], 0, out[side][1]}, {(float)k, 1 - up}, 1,
			{(uint16_t)foot, (uint16_t)waist}, {1 - upper, upper}};
	}
	for (int top = 0; top < 2; top++) {
		uint32_t at = (uint32_t)nv, cap[2][6] = {{at, at + 2, at + 1, at, at + 3, at + 2}, {at, at + 1, at + 2, at, at + 2, at + 3}};
		for (int i = 0; i < 6; i++) t[nt++] = cap[top][i];
		for (int k = 0; k < CORNERS; k++) v[nv++] = (scener_model_vertex_t){{corner[k][0] * x, top ? height : 0, corner[k][1] * z}, {0, top ? 1 : -1, 0},
			{0, top ? 0 : 1}, 1, {(uint16_t)(top ? waist : foot)}, {1}};
	}
	b->part(b->context, &(scener_model_part_t){v, t, nv, nt / 3, stripes, {1, 1, 1}, 0.8f, 0, false, false});

	static const float times[] = {0, 0.5f, 1, 1.5f, 2};
	float side = sqrtf(1 - BEND * BEND);
	const float bend[] = {0, 0, 0, 1, 0, 0, BEND, side, 0, 0, 0, 1, 0, 0, -BEND, side, 0, 0, 0, 1};
	const float nod[] = {0, 0, 0, 1, BEND, 0, 0, side, 0, 0, 0, 1, BEND, 0, 0, side, 0, 0, 0, 1};
	b->track(b->context, &(scener_model_track_t){b->clip(b->context, "bend"), waist, SCENER_MODEL_TURN, 5, times, bend});
	b->track(b->context, &(scener_model_track_t){b->clip(b->context, "nod"), waist, SCENER_MODEL_TURN, 5, times, nod});
	return NULL;
}

SCENER_MODEL_API const scener_model_plugin_t *scener_get_model_plugin(void) {
	static const scener_model_plugin_t plugin = {SCENER_MODEL_ABI, "box", build};
	return &plugin;
}
