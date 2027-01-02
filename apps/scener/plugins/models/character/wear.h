#ifndef CHARACTER_WEAR_H
#define CHARACTER_WEAR_H
/* accessories.py: rigid wearables of the lead costumes, and the hair pieces that `parts` merges with them.
 * Points are millimetres until wear_finish turns them into metres with normals. */
#include "body.h"

/* Forward: the sort that numpy.argsort uses, defined with the hair pieces. */
static void hair_argsort(const double *v, int count, int *t);

#define WEAR_RING 64               /* most points of one ring or polygon */
#define WEAR_NEAREST 10            /* points that the depth falls back on */
#define WEAR_METRE 1000.0
#define WEAR_ATLAS 256.0
#define WEAR_CELL_X 228            /* first texel of the swatches, and their size */
#define WEAR_CELL_Y 217.5
#define WEAR_CELL_W 8
#define WEAR_CELL_H 11
#define WEAR_CELL_COLUMNS 4
#define WEAR_SWATCH_HALF_W 2.5
#define WEAR_SWATCH_HALF_H 3.5
#define WEAR_HIT_EPS 1e-6
#define WEAR_DET_EPS 1e-8
#define WEAR_NORMAL_EPS 1e-12
#define WEAR_REAR_SHARE 0.8        /* points at the rear move in to this share of their width */
#define WEAR_SKULL_BONE 196.3      /* head joint to the end of the head bone in the base skeleton, mm */
#define WEAR_HEAD_SPAN 273.0       /* height of the head in the drawing, in its units */
#define WEAR_TIE_EASE 5.0          /* from the cloth to the blade of a tie, mm */
#define WEAR_TIE_FULL 4.0          /* how much the middle of the blade stands out, mm */
#define WEAR_TIE_LEVELS 7
#define WEAR_BRIM_TOP 14
#define WEAR_BRIM_BOTTOM 15
#define WEAR_BRIM_SIDES 12
#define WEAR_KEYS_EASE 17
#define WEAR_KEYS_SIDES 6
#define WEAR_KEYS_SWATCH 10
#define WEAR_KEYS_RIBBON 9
#define WEAR_PHONE_EASE 14
#define WEAR_PHONE_SIDES 7
#define WEAR_PHONE_LID 10
#define WEAR_BAG_SIDES 4
#define WEAR_BAND_SIDES 4          /* sides of the ear band */
#define WEAR_BAND_POINTS 7         /* the ear cups and the five points of the band between them */
#define WEAR_SLEEVES 2             /* tied sleeves on the atlas: one box each */

static const int WEAR_SLEEVE_BOX[WEAR_SLEEVES][4] = {{224, 234, 240, 256}, {240, 234, 256, 256}};
static const int WEAR_KNOT_SWATCH[4] = {10, 9, 8, 9};
static const int WEAR_BAG_CLOTH[4] = {8, 8, 8, 8}, WEAR_BAG_STRAP[4] = {10, 10, 10, 8}, WEAR_BAG_FLAP[4] = {9, 9, 9, 8};
static const int WEAR_PHONE_PAD[WEAR_PHONE_SIDES] = {8, 8, 8, 8, 8, 8, 8}, WEAR_PHONE_SHELL[WEAR_PHONE_SIDES] = {9, 9, 9, 9, 9, 9, 9};
static const int WEAR_PHONE_BAND[WEAR_BAND_SIDES] = {9, 8, 9, 8};
static const char *const WEAR_HEAD = "Head", *const WEAR_HIPS = "Hips", *const WEAR_SPINE = "Spine1", *const WEAR_NECK = "Neck";

/* Helpers that read the specification. Missing numbers are NAN, as in the rest of the code. */
static double wear_number(const json_t *value) { return value && value->kind == JSON_NUMBER ? value->number : NAN; }

static bool wear_prop(const spec_t *spec, const char *name) {
	const json_t *props = json_get(spec->json, "props");
	for (int i = 0; props && i < props->count; i++) {
		const json_t *p = json_at(props, i);
		if (p && p->kind == JSON_STRING && !strcmp(p->string, name)) return true;
	}
	return false;
}

/* Python: `'bun' in (spec['head'].get('hair') or {})`. */
static bool wear_hair(const json_t *head, const char *key) { return json_get(json_get(head, "hair"), key) != NULL; }

/* numpy.linspace(start, stop, count) for count above one. */
static void wear_linspace(double start, double stop, int count, double *out) {
	const double step = (stop - start) / (count - 1);
	for (int i = 0; i < count; i++) out[i] = i * step + start;
	out[count - 1] = stop;
}

/* numpy.mean over the rows of `count` points, summed in order. */
static vec_t wear_mean(const vec_t *points, int count) {
	vec_t sum = vec(0, 0, 0);
	for (int i = 0; i < count; i++) sum = vec_add(sum, points[i]);
	return vec(sum.x / count, sum.y / count, sum.z / count);
}

/* Points of a polygon, or a flat ring of points, are added to the part with their texel coordinates. */
static bool wear_polygon(wear_t *wear, const vec_t *points, int count, int swatch, vec_t outward, char error[CHARACTER_ERROR]) {
	if (count < 3 || count > WEAR_RING) return character_fail(error, "A wearable has a polygon of an unsupported size");
	if (wear->points + count > WEAR_POINTS || wear->faces + count - 2 > WEAR_POINTS)
		return character_fail(error, "The wearables have too many points");
	const bool flip = vec_dot(vec_cross(vec_sub(points[1], points[0]), vec_sub(points[2], points[0])), outward) < 0;
	vec_t ordered[WEAR_RING];
	for (int i = 0; i < count; i++) ordered[i] = points[flip ? count - 1 - i : i];
	const int offset = wear->points;
	const double u = WEAR_CELL_X + WEAR_CELL_W * (swatch % WEAR_CELL_COLUMNS);
	const double v = WEAR_CELL_Y + WEAR_CELL_H * (swatch / WEAR_CELL_COLUMNS);
	static const double square[4][2] = {{-WEAR_SWATCH_HALF_W, WEAR_SWATCH_HALF_H}, {WEAR_SWATCH_HALF_W, WEAR_SWATCH_HALF_H},
		{WEAR_SWATCH_HALF_W, -WEAR_SWATCH_HALF_H}, {-WEAR_SWATCH_HALF_W, -WEAR_SWATCH_HALF_H}};
	for (int i = 0; i < count; i++) {
		double x, y;
		if (count == 4) {
			x = square[i][0], y = square[i][1];
		} else {
			const double angle = i * 2 * M_PI / count;
			x = WEAR_SWATCH_HALF_W * sin(angle), y = WEAR_SWATCH_HALF_H * cos(angle);
		}
		wear->point[offset + i] = ordered[i];
		wear->tex[offset + i][0] = (u + x) / WEAR_ATLAS;
		wear->tex[offset + i][1] = (v + y) / WEAR_ATLAS;
	}
	for (int i = 1; i < count - 1; i++) {
		wear->face[wear->faces][0] = offset, wear->face[wear->faces][1] = offset + i, wear->face[wear->faces][2] = offset + i + 1;
		wear->faces++;
	}
	wear->points += count;
	return true;
}

/* Quads between two rings, each quad with the swatch of its side. `per_row` swatches repeat around the ring. */
static bool wear_band(wear_t *wear, const vec_t *lower, const vec_t *upper, int count, const int *swatches, int per_row, vec_t centre,
                      char error[CHARACTER_ERROR]) {
	for (int i = 0; i < count; i++) {
		const int j = (i + 1) % count;
		const vec_t quad[4] = {lower[i], lower[j], upper[j], upper[i]};
		const vec_t mean = wear_mean(quad, 4);
		if (!wear_polygon(wear, quad, 4, swatches[i % per_row], vec_sub(mean, centre), error)) return false;
	}
	return true;
}

/* accessories.py _Mesh.form. `swatches` hold `per_row` per segment, or `per_row` for every segment when rows is 1.
 * A lid below zero takes the last swatch of the last segment. */
static bool wear_form(wear_t *wear, const vec_t *points, const double (*radii)[2], int count, const int *swatches, int per_row, int rows,
                      int sides, vec_t width_axis, int lid, char error[CHARACTER_ERROR]) {
	if (count < 2 || count > WEAR_POINTS || sides < 3 || sides > WEAR_RING || (rows != 1 && rows != count - 1))
		return character_fail(error, "A wearable has a form of an unsupported size");
	vec_t *rings = malloc(sizeof *rings * (size_t)count * (size_t)sides);
	if (!rings) return character_fail(error, "Not enough memory for a wearable");
	bool ok = false;
	for (int i = 0; i < count; i++) {
		const vec_t ahead = points[i + 1 < count ? i + 1 : count - 1], behind = points[i > 0 ? i - 1 : 0];
		vec_t direction = vec_sub(ahead, behind);
		const double along = vec_length(direction);
		direction = vec(direction.x / along, direction.y / along, direction.z / along);
		vec_t depth = vec_cross(direction, width_axis);
		const double across = vec_length(depth);
		depth = vec(depth.x / across, depth.y / across, depth.z / across);
		const vec_t width = vec_cross(depth, direction);
		for (int k = 0; k < sides; k++) {
			const double angle = (k + .5) * 2 * M_PI / sides;
			rings[i * sides + k] = vec_add(vec_add(points[i], vec_scale(width, radii[i][0] * cos(angle))), vec_scale(depth, radii[i][1] * sin(angle)));
		}
	}
	for (int s = 0; s + 1 < count; s++) {
		const int base = rows == 1 ? 0 : s * per_row;
		const vec_t centre = vec((points[s].x + points[s + 1].x) / 2, (points[s].y + points[s + 1].y) / 2, (points[s].z + points[s + 1].z) / 2);
		if (!wear_band(wear, rings + s * sides, rings + (s + 1) * sides, sides, swatches + base, per_row, centre, error)) goto done;
	}
	if (!wear_polygon(wear, rings, sides, swatches[0], vec_sub(points[0], points[1]), error)) goto done;
	const int last = (rows == 1 ? 0 : (count - 2) * per_row) + per_row - 1;
	const int swatch = lid < 0 ? swatches[last] : lid;
	if (!wear_polygon(wear, rings + (count - 1) * sides, sides, swatch, vec_sub(points[count - 1], points[count - 2]), error)) goto done;
	ok = true;
done:
	free(rings);
	return ok;
}

/* accessories.py _Mesh.ribbon: two points, a strip of the given widths, facing out along z. */
static bool wear_ribbon(wear_t *wear, const vec_t *points, const vec_t *widths, int count, int swatch, char error[CHARACTER_ERROR]) {
	vec_t left[WEAR_RING], right[WEAR_RING];
	if (count > WEAR_RING) return character_fail(error, "A ribbon has too many points");
	for (int i = 0; i < count; i++) {
		left[i] = vec_sub(points[i], vec_scale(widths[i], .5));
		right[i] = vec_add(points[i], vec_scale(widths[i], .5));
	}
	for (int i = 0; i + 1 < count; i++) {
		const vec_t quad[4] = {left[i], left[i + 1], right[i + 1], right[i]};
		if (!wear_polygon(wear, quad, 4, swatch, vec(0, 0, 1), error)) return false;
	}
	return true;
}

/* accessories.py _Mesh.picture: the points since `first` are laid on the atlas box, seen from the front. */
static void wear_picture(wear_t *wear, int first, const int *box, const bool *rear) {
	const int n = wear->points - first;
	double low[2] = {INFINITY, INFINITY}, high[2] = {-INFINITY, -INFINITY};
	for (int i = 0; i < n; i++) {
		const double at[2] = {wear->point[first + i].x, wear->point[first + i].y};
		for (int k = 0; k < 2; k++) {
			if (at[k] < low[k]) low[k] = at[k];
			if (at[k] > high[k]) high[k] = at[k];
		}
	}
	const int l = box[0], t = box[1], r = box[2], b = box[3];
	for (int i = 0; i < n; i++) {
		const double at[2] = {wear->point[first + i].x, wear->point[first + i].y};
		double share[2];
		for (int k = 0; k < 2; k++) {
			share[k] = (at[k] - low[k]) / (high[k] - low[k]);
			if (rear[i]) share[k] = .5 + (share[k] - .5) * WEAR_REAR_SHARE;
		}
		wear->tex[first + i][0] = (l + .5 + share[0] * (r - l - 1)) / WEAR_ATLAS;
		wear->tex[first + i][1] = (b - .5 - share[1] * (b - t - 1)) / WEAR_ATLAS;
	}
}

/* accessories.py _Mesh.finish. Metres, and one normal per place: the sum of its faces' normals in face order. */
static void wear_finish(wear_t *wear) {
	const int n = wear->points;
	int rep[WEAR_POINTS];
	vec_t sum[WEAR_POINTS];
	for (int i = 0; i < n; i++) {
		wear->point[i] = vec(wear->point[i].x / WEAR_METRE, wear->point[i].y / WEAR_METRE, wear->point[i].z / WEAR_METRE);
		rep[i] = i;
		for (int j = 0; j < i; j++)
			if (wear->point[j].x == wear->point[i].x && wear->point[j].y == wear->point[i].y && wear->point[j].z == wear->point[i].z) {
				rep[i] = rep[j];
				break;
			}
		sum[i] = vec(0, 0, 0);
	}
	for (int f = 0; f < wear->faces; f++) {
		const vec_t a = wear->point[wear->face[f][0]], b = wear->point[wear->face[f][1]], c = wear->point[wear->face[f][2]];
		const vec_t cross = vec_cross(vec_sub(b, a), vec_sub(c, a));
		for (int k = 0; k < 3; k++) {
			const int g = rep[wear->face[f][k]];
			sum[g] = vec_add(sum[g], cross);
		}
	}
	for (int i = 0; i < n; i++) {
		const vec_t s = sum[rep[i]];
		double length = vec_length(s);
		if (length < WEAR_NORMAL_EPS) length = WEAR_NORMAL_EPS;
		wear->normal[i] = vec(s.x / length, s.y / length, s.z / length);
	}
}

/* accessories.py _depth: the first hit of a frontal or rear half-ray on the triangles, or else the nearest points. */
static bool wear_depth(const vec_t *tri, int count, double x, double y, int side, double *out, char error[CHARACTER_ERROR]) {
	if (count < 1) return character_fail(error, "The wearables have no surface to fit to");
	bool hit_any = false;
	double best = 0;
	for (int f = 0; f < count; f++) {
		const vec_t a = tri[3 * f], b = tri[3 * f + 1], c = tri[3 * f + 2];
		const vec_t u = vec_sub(b, a), v = vec_sub(c, a);
		const double det = u.x * v.y - u.y * v.x;
		if (!(fabs(det) > WEAR_DET_EPS)) continue;
		const double dx = x - a.x, dy = y - a.y;
		const double k = (dx * v.y - dy * v.x) / det;
		const double l = (u.x * dy - u.y * dx) / det;
		if (!(k >= -WEAR_HIT_EPS && l >= -WEAR_HIT_EPS && k + l <= 1 + WEAR_HIT_EPS)) continue;
		const double z = side * (a.z + k * u.z + l * v.z);
		if (!hit_any || z > best) best = z;
		hit_any = true;
	}
	if (hit_any) {
		*out = side * best;
		return true;
	}
	const int n = 3 * count;
	double *distance = malloc(sizeof *distance * (size_t)n);
	int *order = malloc(sizeof *order * (size_t)n);
	if (!distance || !order) {
		free(distance), free(order);
		return character_fail(error, "Not enough memory for a wearable");
	}
	for (int i = 0; i < n; i++) {
		const double dx = tri[i].x - x, dy = tri[i].y - y;
		distance[i] = dx * dx + dy * dy;
	}
	hair_argsort(distance, n, order);
	const int take = n < WEAR_NEAREST ? n : WEAR_NEAREST;
	best = side * tri[order[0]].z;
	for (int k = 1; k < take; k++)
		if (side * tri[order[k]].z > best) best = side * tri[order[k]].z;
	*out = side * best;
	free(distance), free(order);
	return true;
}

static bool wear_surface(const vec_t *tri, int count, double x, double y, double ease, int side, vec_t *out, char error[CHARACTER_ERROR]) {
	double z;
	if (!wear_depth(tri, count, x, y, side, &z, error)) return false;
	*out = vec(x, y, z + ease * side);
	return true;
}

/* accessories.py parts, with the skin read from the rig in metres and the mesh as it stands. */
typedef struct {
	const mesh_t *mesh;
	const rig_t *rig;
	const skull_t *skull;
	const drawing_t *drawn;
	const spec_t *spec;
	wear_t *parts;
	const char *names[WEAR_PARTS];
	int slots;
	vec_t bind[MESH_VERTICES], idle[MESH_VERTICES], scaled[MESH_VERTICES], local[MESH_VERTICES];
	vec_t *civilian;           /* millimetres of the bind pose: three per triangle of the clothing, in group order */
	int civilian_count;        /* triangles */
} wear_ctx_t;

/* Python `skin.joint(name)`: the bind translation in millimetres. */
static bool wear_joint(const wear_ctx_t *c, const char *name, vec_t *out) {
	const int joint = rig_joint(c->rig, name);
	if (joint < 0) return false;
	*out = vec_scale(c->rig->bind[joint].move, WEAR_METRE);
	return true;
}

/* The millimetres of the clothing triangles, taken from the points given. Three per triangle. */
static void wear_civilian(const wear_ctx_t *c, const vec_t *points, vec_t *out) {
	static const group_t CLOTHING[] = {GROUP_TORSO, GROUP_TROUSERS, GROUP_ANKLE};
	int at = 0;
	for (size_t g = 0; g < sizeof CLOTHING / sizeof *CLOTHING; g++)
		for (int f = 0; f < c->mesh->faces[CLOTHING[g]]; f++)
			for (int k = 0; k < 3; k++) out[at++] = vec_scale(points[c->mesh->face[CLOTHING[g]][f][k]], WEAR_METRE);
}

static int wear_civilian_count(const mesh_t *mesh) {
	return mesh->faces[GROUP_TORSO] + mesh->faces[GROUP_TROUSERS] + mesh->faces[GROUP_ANKLE];
}

/* The wearable part that a joint carries, made when first asked for. Its place in `parts` follows the first request. */
static wear_t *wear_slot(wear_ctx_t *c, const char *name, char error[CHARACTER_ERROR]) {
	for (int i = 0; i < c->slots; i++)
		if (!strcmp(c->names[i], name)) return &c->parts[i];
	if (c->slots == WEAR_PARTS) {
		character_fail(error, "Too many joints carry wearables");
		return NULL;
	}
	const int joint = rig_joint(c->rig, name);
	if (joint < 0) {
		character_fail(error, "The skeleton has no joint for a wearable");
		return NULL;
	}
	c->names[c->slots] = name;
	wear_t *wear = &c->parts[c->slots++];
	memset(wear, 0, sizeof *wear);
	wear->joint = joint;
	return wear;
}

/* accessories.py Projection: the shift of the hips and the place of the side of the shoe, from the standing pose. */
static bool wear_place(const wear_ctx_t *c, vec_t *shift, double *toe, char error[CHARACTER_ERROR]) {
	const list_t *hips = mesh_section(c->mesh, "hips"), *left = mesh_section(c->mesh, "shoeSoleL"), *right = mesh_section(c->mesh, "shoeSoleR");
	if (!hips || !left || !right) return character_fail(error, "The body has no section that the wearables need");
	double low = INFINITY, high = -INFINITY;
	for (int k = 0; k < hips->count; k++) {
		const double x = c->idle[hips->at[k]].x;
		if (x < low) low = x;
		if (x > high) high = x;
	}
	const double hx = (low + high) / 2;
	const list_t *soles[2] = {left, right};
	double shoes[2];
	for (int s = 0; s < 2; s++) {
		double zl = INFINITY, zh = -INFINITY;
		for (int k = 0; k < soles[s]->count; k++) {
			const double z = c->idle[soles[s]->at[k]].z;
			if (z < zl) zl = z;
			if (z > zh) zh = z;
		}
		shoes[s] = (zl + zh) / 2;
	}
	const double middle = (shoes[0] + shoes[1]) / 2;
	vec_t sum = vec(0, 0, 0);
	for (int k = 0; k < hips->count; k++) {
		const int v = hips->at[k];
		const vec_t values = vec(c->idle[v].x - hx, c->idle[v].y, c->idle[v].z - middle);
		sum = vec_add(sum, vec_sub(c->bind[v], values));
	}
	*shift = vec(sum.x / hips->count, sum.y / hips->count, sum.z / hips->count);
	const double axis = c->spec->axes[VIEW_SIDE];
	*toe = axis + drawing_ahead(c->drawn, axis) / c->drawn->scale[VIEW_SIDE];
	return true;
}

/* accessories.py _waist_knot: sleeves tied round the waist, each path a line of stations in the front drawing. */
static bool wear_knot(wear_ctx_t *c, const json_t *knot, char error[CHARACTER_ERROR]) {
	vec_t shift;
	double toe;
	if (!wear_place(c, &shift, &toe, error)) return false;
	wear_t *wear = wear_slot(c, WEAR_HIPS, error);
	if (!wear) return false;
	const int height = c->drawn->sheet->height;
	const double *front = c->drawn->left;
	double *index = malloc(sizeof *index * (size_t)height);
	if (!index) return character_fail(error, "Not enough memory for the waist knot");
	for (int i = 0; i < height; i++) index[i] = i;
	const double axis = c->spec->axes[VIEW_FRONT], front_scale = c->drawn->scale[VIEW_FRONT], side_scale = c->drawn->scale[VIEW_SIDE];
	const double floor_front = c->drawn->floor[VIEW_FRONT], floor_side = c->drawn->floor[VIEW_SIDE];
	bool ok = false;
	for (int p = 0; p < knot->count && p < WEAR_SLEEVES; p++) {
		const json_t *path = json_at(knot, p);
		const int count = path ? path->count : 0;
		if (count < 2 || count > WEAR_RING) {
			character_fail(error, "A waist knot has a path of an unsupported size");
			goto done;
		}
		vec_t points[WEAR_RING];
		double radii[WEAR_RING][2];
		for (int i = 0; i < count; i++) {
			const json_t *station = json_at(path, i);
			const double x = wear_number(json_at(station, 0)), y = wear_number(json_at(station, 1)), half = wear_number(json_at(station, 2));
			const double above = (floor_front - y) * front_scale;
			const double row = floor_side - above / side_scale;
			const double edge = (toe - drawing_interp(row, index, front, height)) * side_scale;
			const double deep = .6 * half * front_scale;
			points[i] = vec_scale(vec_add(vec((x - axis) * front_scale, above, edge - deep), shift), WEAR_METRE);
			radii[i][0] = sqrt(2) * half * front_scale * WEAR_METRE;
			radii[i][1] = sqrt(2) * deep * WEAR_METRE;
		}
		const int first = wear->points;
		if (!wear_form(wear, points, radii, count, WEAR_KNOT_SWATCH, 4, 1, 4, vec(1, 0, 0), -1, error)) goto done;
		const int added = wear->points - first;
		double xs[WEAR_RING], ys[WEAR_RING];
		for (int i = 0; i < count; i++) xs[i] = -points[i].y, ys[i] = points[i].z;
		bool rear[WEAR_POINTS];
		for (int i = 0; i < added; i++) {
			const double middle = drawing_interp(-wear->point[first + i].y, xs, ys, count);
			rear[i] = wear->point[first + i].z < middle;
		}
		wear_picture(wear, first, WEAR_SLEEVE_BOX[p], rear);
	}
	ok = true;
done:
	free(index);
	return ok;
}

/* accessories.py _tie: the blade as one flat strip, leaning on the cloth behind it. */
static bool wear_tie(wear_ctx_t *c, char error[CHARACTER_ERROR]) {
	vec_t shift;
	double toe;
	if (!wear_place(c, &shift, &toe, error)) return false;
	wear_t *wear = wear_slot(c, WEAR_HIPS, error);
	if (!wear) return false;
	const json_t *tie = json_get(json_get(c->spec->json, "body"), "tie");
	const int count = tie ? tie->count : 0;
	if (count < 3 || count > WEAR_RING) return character_fail(error, "A tie has an outline of an unsupported size");
	const double axis = c->spec->axes[VIEW_FRONT], scale = c->drawn->scale[VIEW_FRONT], floor_front = c->drawn->floor[VIEW_FRONT];
	vec_t flat[WEAR_RING];
	for (int i = 0; i < count; i++) {
		const json_t *row = json_at(tie, i);
		const double x = wear_number(json_at(row, 0)), y = wear_number(json_at(row, 1));
		flat[i] = vec((x - axis) * scale * WEAR_METRE + shift.x * WEAR_METRE, (floor_front - y) * scale * WEAR_METRE + shift.y * WEAR_METRE, 0);
	}
	double middle = 0, high = -INFINITY, low = INFINITY;
	for (int i = 0; i < count; i++) {
		middle += flat[i].x;
		if (flat[i].y > high) high = flat[i].y;
		if (flat[i].y < low) low = flat[i].y;
	}
	middle /= count;
	double levels[WEAR_TIE_LEVELS], behind[WEAR_TIE_LEVELS], line[WEAR_TIE_LEVELS];
	wear_linspace(low, high, WEAR_TIE_LEVELS, levels);
	for (int k = 0; k < WEAR_TIE_LEVELS; k++)
		if (!wear_depth(c->civilian, c->civilian_count, middle, levels[k], 1, &behind[k], error)) return false;
	const double slope = (behind[WEAR_TIE_LEVELS - 1] - behind[0]) / (high - low);
	double most = -INFINITY;
	for (int k = 0; k < WEAR_TIE_LEVELS; k++) {
		line[k] = behind[0] + slope * (levels[k] - low);
		if (behind[k] - line[k] > most) most = behind[k] - line[k];
	}
	const double lift = most < 0 ? 0 : most;
	vec_t rim[WEAR_RING];
	for (int i = 0; i < count; i++) rim[i] = vec(flat[i].x, flat[i].y, line[0] + slope * (flat[i].y - low) + lift + WEAR_TIE_EASE);
	if (vec_cross(vec_sub(rim[1], rim[0]), vec_sub(rim[2], rim[0])).z < 0)
		for (int i = 0; i < count / 2; i++) {
			const vec_t t = rim[i];
			rim[i] = rim[count - 1 - i], rim[count - 1 - i] = t;
		}
	const vec_t centre = wear_mean(rim, count);
	if (wear->points + count + 1 > WEAR_POINTS || wear->faces + 2 * count - 2 > WEAR_POINTS)
		return character_fail(error, "The tie has too many points");
	const int first = wear->points;
	for (int i = 0; i < count; i++) wear->point[first + i] = rim[i];
	wear->point[first + count] = vec(centre.x, centre.y, centre.z + WEAR_TIE_FULL);
	wear->points += count + 1;
	for (int k = 0; k < count; k++) {
		wear->face[wear->faces][0] = first + k, wear->face[wear->faces][1] = first + (k + 1) % count, wear->face[wear->faces][2] = first + count;
		wear->faces++;
	}
	for (int k = 1; k < count - 1; k++) {
		wear->face[wear->faces][0] = first, wear->face[wear->faces][1] = first + k + 1, wear->face[wear->faces][2] = first + k;
		wear->faces++;
	}
	bool rear[WEAR_RING + 1] = {0};
	wear_picture(wear, first, WEAR_SLEEVE_BOX[0], rear);
	return true;
}

/* accessories.py _hat_brim: a closed elliptical brim fitted around the crown that the head drawing shows. */
static bool wear_brim(wear_ctx_t *c, wear_t *wear, char error[CHARACTER_ERROR]) {
	const json_t *brim = json_get(c->skull->head, "hatBrim");
	const json_t *side = json_get(brim, "side"), *front = json_get(brim, "front");
	if (!side || !front || side->count != 2 || front->count < 1) return character_fail(error, "The hat brim needs two sides and a front");
	const int BRIM_SIDES = WEAR_BRIM_SIDES;
	bool used[MESH_VERTICES] = {0};
	mesh_used(c->mesh, GROUP_HEAD, used);
	int head_count = 0;
	for (int v = 0; v < c->mesh->vertices; v++)
		if (used[v]) head_count++;
	vec_t *from = malloc(sizeof *from * (size_t)head_count * 2), *to = from + head_count;
	if (!from) return character_fail(error, "Not enough memory for the hat brim");
	skull_local(c->mesh, c->scaled, c->local);
	for (int v = 0, i = 0; v < c->mesh->vertices; v++)
		if (used[v]) from[i] = c->local[v], to[i] = vec_scale(c->scaled[v], WEAR_METRE), i++;
	double map[4][3];
	const bool fitted = affine_fit(from, to, head_count, map);
	free(from);
	if (!fitted) return character_fail(error, "The points of the head do not span space");
	const double column[2] = {wear_number(json_at(json_at(side, 0), 0)), wear_number(json_at(json_at(side, 1), 0))};
	const double row[2] = {wear_number(json_at(json_at(side, 0), 1)), wear_number(json_at(json_at(side, 1), 1))};
	const double back = skull_depth(c->skull, column[1]), depth_front = skull_depth(c->skull, column[0]);
	const int knots = c->skull->knots;
	const double high = skull_height(c->skull, drawing_interp(row[0], c->skull->rows[1], c->skull->rows[0], knots));
	const double low = skull_height(c->skull, drawing_interp(row[1], c->skull->rows[1], c->skull->rows[0], knots));
	double spread_lo = INFINITY, spread_hi = -INFINITY;
	for (int i = 0; i < front->count; i++) {
		const double value = wear_number(json_at(front, i));
		if (value < spread_lo) spread_lo = value;
		if (value > spread_hi) spread_hi = value;
	}
	const double scale = c->skull->scale;
	const double width = (spread_hi - spread_lo) * scale / 2;
	const double thickness = wear_number(json_get(brim, "thickness")) * scale;
	vec_t upper[WEAR_BRIM_SIDES], lower[WEAR_BRIM_SIDES];
	for (int i = 0; i < BRIM_SIDES; i++) {
		const double angle = i * 2 * M_PI / BRIM_SIDES;
		const double weight = (1 + cos(angle)) / 2, across = sin(angle);
		const double rim_y = low + weight * (high - low) - (2 * thickness) * (across * across);
		const double rim_z = back + weight * (depth_front - back);
		const vec_t rim = vec(width * across, rim_y, rim_z);
		upper[i] = affine_apply(map, vec(rim.x, rim.y + thickness / 2, rim.z));
		lower[i] = affine_apply(map, vec(rim.x, rim.y - thickness / 2, rim.z));
	}
	const vec_t upper_mean = wear_mean(upper, BRIM_SIDES), lower_mean = wear_mean(lower, BRIM_SIDES);
	if (!wear_polygon(wear, upper, BRIM_SIDES, WEAR_BRIM_TOP, vec(0, 1, 0), error)) return false;
	vec_t reversed[WEAR_BRIM_SIDES];
	reversed[0] = lower[0];
	for (int i = 1; i < BRIM_SIDES; i++) reversed[i] = lower[BRIM_SIDES - i];
	if (!wear_polygon(wear, reversed, BRIM_SIDES, WEAR_BRIM_BOTTOM, vec(0, -1, 0), error)) return false;
	const vec_t centre = vec((upper_mean.x + lower_mean.x) / 2, (upper_mean.y + lower_mean.y) / 2, (upper_mean.z + lower_mean.z) / 2);
	const int bottom[1] = {WEAR_BRIM_BOTTOM};
	return wear_band(wear, lower, upper, BRIM_SIDES, bottom, 1, centre, error);
}

/* accessories.py _bag: a messenger bag on the hip. The flap is a lip in the same closed volume. */
static bool wear_bag(wear_ctx_t *c, const vec_t *body, int body_count, double scale, char error[CHARACTER_ERROR]) {
	vec_t left, right, hips;
	if (!wear_joint(c, "LeftArm", &left) || !wear_joint(c, "RightArm", &right) || !wear_joint(c, "Hips", &hips))
		return character_fail(error, "The skeleton has no arms or hips for the bag");
	const double span = left.x - right.x;
	const double x = -span * .35, y = hips.y + 55;
	double depth;
	if (!wear_depth(body, body_count, x * .86, y, -1, &depth, error)) return false;
	wear_t *spine = wear_slot(c, WEAR_SPINE, error);
	if (!spine) return false;
	const vec_t points[4] = {vec(x - 26 * scale, y - 93 * scale, depth - 61 * scale), vec(x - 3 * scale, y - 31 * scale, depth - 67 * scale),
		vec(x - 2 * scale, y - 19 * scale, depth - 69 * scale), vec(x + 24 * scale, y + 87 * scale, depth - 53 * scale)};
	const double radii[4][2] = {{143 * scale, 74 * scale}, {158 * scale, 84 * scale}, {170 * scale, 98 * scale}, {142 * scale, 62 * scale}};
	int swatches[12];
	for (int i = 0; i < 4; i++) swatches[i] = WEAR_BAG_CLOTH[i], swatches[4 + i] = WEAR_BAG_STRAP[i], swatches[8 + i] = WEAR_BAG_FLAP[i];
	return wear_form(spine, points, radii, 4, swatches, 4, 3, WEAR_BAG_SIDES, vec(1, 0, 0), -1, error);
}

/* accessories.py _keys: flat, double-sided cards. They are thinner than one texel. */
static bool wear_keys(wear_ctx_t *c, const vec_t *body, int body_count, double scale, char error[CHARACTER_ERROR]) {
	vec_t left, right, hips;
	if (!wear_joint(c, "LeftArm", &left) || !wear_joint(c, "RightArm", &right) || !wear_joint(c, "Hips", &hips))
		return character_fail(error, "The skeleton has no arms or hips for the keys");
	wear_t *keys = wear_slot(c, WEAR_HIPS, error);
	if (!keys) return false;
	vec_t origin;
	if (!wear_surface(body, body_count, -(left.x - right.x) * .18, hips.y + 14, WEAR_KEYS_EASE, 1, &origin, error)) return false;
	vec_t ring[WEAR_KEYS_SIDES];
	for (int i = 0; i < WEAR_KEYS_SIDES; i++) {
		const double angle = i * M_PI / 3;
		ring[i] = vec(cos(angle) * scale, sin(angle) * scale, 0);
	}
	for (int i = 0; i < WEAR_KEYS_SIDES; i++) {
		const vec_t a = ring[(i + WEAR_KEYS_SIDES - 1) % WEAR_KEYS_SIDES], b = ring[i];
		const vec_t quad[4] = {vec_add(origin, vec_scale(a, 10)), vec_add(origin, vec_scale(b, 10)), vec_add(origin, vec_scale(b, 6)),
			vec_add(origin, vec_scale(a, 6))};
		if (!wear_polygon(keys, quad, 4, WEAR_KEYS_SWATCH, vec(0, 0, 1), error)) return false;
	}
	const double cards[3][2] = {{-10, -48}, {1, -54}, {12, -43}};
	for (int k = 0; k < 3; k++) {
		const double x = cards[k][0], y = cards[k][1];
		const vec_t end = vec_add(origin, vec(x * scale, y * scale, 4 * scale));
		const vec_t first_ribbon[2] = {vec_add(origin, vec(x * .35 * scale, -8 * scale, 0)), end};
		const vec_t first_width[2] = {vec(4 * scale, 0, 0), vec(4 * scale, 0, 0)};
		if (!wear_ribbon(keys, first_ribbon, first_width, 2, WEAR_KEYS_RIBBON, error)) return false;
		const vec_t second_ribbon[2] = {end, vec_add(end, vec(0, 9 * scale, 0))};
		const vec_t second_width[2] = {vec(8 * scale, 0, 0), vec(8 * scale, 0, 0)};
		if (!wear_ribbon(keys, second_ribbon, second_width, 2, WEAR_KEYS_RIBBON, error)) return false;
	}
	return true;
}

/* accessories.py _headphones: ear cups on the chest beside the neck, and one band round the collar. They are placed on the
 * standing figure, where the chest has its drawn shape, and carried back to the resting pose with the neck. */
static bool wear_headphones(wear_ctx_t *c, double scale, char error[CHARACTER_ERROR]) {
	wear_t *phones = wear_slot(c, WEAR_NECK, error);
	if (!phones) return false;
	const int first = phones->points;
	const list_t *collar_ring = mesh_section(c->mesh, "collarStand");
	if (!collar_ring) return character_fail(error, "The body has no collar for the headphones");
	int *ring = malloc(sizeof *ring * MESH_VERTICES);
	vec_t *collar = malloc(sizeof *collar * MESH_VERTICES);
	vec_t *body = malloc(sizeof *body * 3 * (size_t)(c->civilian_count > 0 ? c->civilian_count : 1));
	double *turns = malloc(sizeof *turns * MESH_VERTICES), *cx = malloc(sizeof *cx * MESH_VERTICES), *cy = malloc(sizeof *cy * MESH_VERTICES),
	       *cz = malloc(sizeof *cz * MESH_VERTICES);
	bool ok = false;
	if (!ring || !collar || !body || !turns || !cx || !cy || !cz) {
		character_fail(error, "Not enough memory for the headphones");
		goto done;
	}
	const int n = yoke_half(c->bind, collar_ring, ring, error);
	if (n < 2) {
		character_fail(error, "The collar has too few points for the headphones");
		goto done;
	}
	for (int i = 0; i < n; i++) collar[i] = vec_scale(c->idle[ring[i]], WEAR_METRE);
	wear_civilian(c, c->idle, body);
	const double axis = collar[0].x;
	double wide = -INFINITY, top = -INFINITY, mean_z = 0;
	for (int i = 0; i < n; i++) {
		if (collar[i].x - axis > wide) wide = collar[i].x - axis;
		if (collar[i].y > top) top = collar[i].y;
		mean_z += collar[i].z;
	}
	mean_z /= n;
	const double y = collar[0].y + .35 * (top - collar[0].y);
	for (int i = 0; i < n; i++) cx[i] = collar[i].x, cy[i] = collar[i].y, cz[i] = collar[i].z;
	wear_linspace(0, M_PI, n, turns);
	vec_t cups[2];
	for (int k = 0; k < 2; k++) {
		const double sign = k == 0 ? -1 : 1;
		vec_t pad;
		if (!wear_surface(body, c->civilian_count, axis + sign * wide * .95, y, WEAR_PHONE_EASE, 1, &pad, error)) goto done;
		const vec_t out = vec(sign * .66 * scale, .16 * scale, .73 * scale);
		const vec_t shell[3] = {vec_sub(pad, vec_scale(out, 4)), vec_add(pad, vec_scale(out, 16)), vec_add(pad, vec_scale(out, 30))};
		const double radii[3][2] = {{46 * scale, 40 * scale}, {48 * scale, 42 * scale}, {34 * scale, 29 * scale}};
		int swatches[2 * WEAR_PHONE_SIDES];
		for (int i = 0; i < WEAR_PHONE_SIDES; i++) swatches[i] = WEAR_PHONE_PAD[i], swatches[WEAR_PHONE_SIDES + i] = WEAR_PHONE_SHELL[i];
		if (!wear_form(phones, shell, radii, 3, swatches, WEAR_PHONE_SIDES, 2, WEAR_PHONE_SIDES, vec(0, 1, 0), WEAR_PHONE_LID, error)) goto done;
		cups[k] = vec_add(vec_add(pad, vec_scale(out, 8)), vec(0, 26 * scale, 0));
	}
	/* Points on the arc round the collar, pushed out from its middle. */
	static const double RESTS[5][2] = {{-1, 1.5}, {-1, 2.3}, {1, M_PI}, {1, 2.3}, {1, 1.5}};
	vec_t band[WEAR_BAND_POINTS];
	band[0] = cups[0];
	for (int r = 0; r < 5; r++) {
		const double sign = RESTS[r][0], turn = RESTS[r][1];
		const vec_t at = vec(drawing_interp(turn, turns, cx, n), drawing_interp(turn, turns, cy, n), drawing_interp(turn, turns, cz, n));
		const vec_t middle = vec(axis, at.y, mean_z);
		const vec_t away0 = vec_sub(at, middle);
		const vec_t away = vec(away0.x * sign, away0.y, away0.z);
		const double reach = 1 + 15 * scale / vec_length(away);
		band[r + 1] = vec_add(vec_add(middle, vec_scale(away, reach)), vec(0, 8 * scale, 0));
	}
	band[6] = cups[1];
	const double widths[WEAR_BAND_POINTS][2] = {{12 * scale, 8 * scale}, {19 * scale, 8 * scale}, {19 * scale, 8 * scale}, {19 * scale, 8 * scale},
		{19 * scale, 8 * scale}, {19 * scale, 8 * scale}, {12 * scale, 8 * scale}};
	if (!wear_form(phones, band, widths, WEAR_BAND_POINTS, WEAR_PHONE_BAND, WEAR_BAND_SIDES, 1, WEAR_BAND_SIDES, vec(0, 1, 0), -1, error)) goto done;
	/* The figure stands; the band and the cups go back to the rest pose with the neck. */
	const bone_t *standing = rig_standing(c->rig);
	const int neck = phones->joint;
	if (!standing) {
		character_fail(error, "The skeleton has no standing pose");
		goto done;
	}
	const bone_t *lying_bone = &c->rig->bind[neck], *stand_bone = &standing[neck];
	const turn_t back_turn = turn_times_back(&lying_bone->turn, &stand_bone->turn);
	const vec_t back_move = vec_sub(lying_bone->move, turn_apply(&back_turn, stand_bone->move));
	for (int i = first; i < phones->points; i++) {
		const vec_t at = vec(phones->point[i].x / WEAR_METRE, phones->point[i].y / WEAR_METRE, phones->point[i].z / WEAR_METRE);
		phones->point[i] = vec_scale(vec_add(turn_apply(&back_turn, at), back_move), WEAR_METRE);
	}
	ok = true;
done:
	free(ring), free(collar), free(body), free(turns), free(cx), free(cy), free(cz);
	return ok;
}

/* Python `parts`: the rigid parts of one character, merged by the joint that carries them, in bind metres. Returns how many
 * were written to `parts`, or -1. */
static int wear_parts(wear_t parts[WEAR_PARTS], const mesh_t *mesh, const rig_t *rig, const arm_t *arm, const skull_t *skull, char error[CHARACTER_ERROR]) {
	wear_ctx_t *c = malloc(sizeof *c);
	if (!c) {
		character_fail(error, "Not enough memory for the wearables");
		return -1;
	}
	memset(c, 0, sizeof *c);
	int count = -1;
	c->mesh = mesh, c->rig = rig, c->skull = skull, c->parts = parts;
	c->drawn = arm->body->drawn, c->spec = c->drawn->spec;
	c->civilian_count = wear_civilian_count(mesh);
	c->civilian = malloc(sizeof *c->civilian * 3 * (size_t)(c->civilian_count > 0 ? c->civilian_count : 1));
	if (!c->civilian) {
		character_fail(error, "Not enough memory for the wearables");
		goto done;
	}
	const bone_t *standing = rig_standing(rig);
	if (!standing) {
		character_fail(error, "The skeleton has no standing pose");
		goto done;
	}
	mesh_pose(mesh, rig->bind, c->bind, NULL);
	mesh_pose(mesh, standing, c->idle, NULL);
	for (int v = 0; v < mesh->vertices; v++)
		c->scaled[v] = vec(c->bind[v].x * WEAR_METRE / WEAR_METRE, c->bind[v].y * WEAR_METRE / WEAR_METRE, c->bind[v].z * WEAR_METRE / WEAR_METRE);
	wear_civilian(c, c->bind, c->civilian);

	/* Head pieces come first, in the order the character asks for them. */
	if (wear_hair(skull->head, "bun")) {
		wear_t *head = wear_slot(c, WEAR_HEAD, error);
		if (!head || !hair_bun(head, mesh, rig, skull, error)) goto done;
	}
	if (wear_hair(skull->head, "tresses")) {
		wear_t *head = wear_slot(c, WEAR_HEAD, error);
		if (!head || !hair_tresses(head, mesh, rig, skull, error)) goto done;
	}
	if (wear_prop(c->spec, "hatBrim")) {
		wear_t *head = wear_slot(c, WEAR_HEAD, error);
		if (!head || !wear_brim(c, head, error)) goto done;
	}

	/* The scale of the fit, from the head as it stands. */
	double low = INFINITY, high = -INFINITY;
	for (int f = 0; f < mesh->faces[GROUP_HEAD]; f++)
		for (int k = 0; k < 3; k++) {
			const double y = c->bind[mesh->face[GROUP_HEAD][f][k]].y * WEAR_METRE;
			if (y < low) low = y;
			if (y > high) high = y;
		}
	const double scale = (high - low) / WEAR_HEAD_SPAN;
	static const char *const WEARABLES[] = {"bag", "keys", "headphones"};
	for (size_t w = 0; w < sizeof WEARABLES / sizeof *WEARABLES; w++) {
		if (!wear_prop(c->spec, WEARABLES[w])) continue;
		vec_t top, head;
		if (!wear_joint(c, "HeadTop_End", &top) || !wear_joint(c, "Head", &head)) {
			character_fail(error, "The skeleton has no head joints for the wearables");
			goto done;
		}
		const vec_t span = vec_sub(top, head);
		const double head_scale = vec_length(span) / WEAR_SKULL_BONE;
		const double made = scale / head_scale;
		bool ok;
		if (!strcmp(WEARABLES[w], "bag")) ok = wear_bag(c, c->civilian, c->civilian_count, made, error);
		else if (!strcmp(WEARABLES[w], "keys")) ok = wear_keys(c, c->civilian, c->civilian_count, made, error);
		else ok = wear_headphones(c, made, error);
		if (!ok) goto done;
	}
	if (wear_prop(c->spec, "waistKnot") && !wear_knot(c, json_get(json_get(c->spec->json, "body"), "knot"), error)) goto done;
	if (wear_prop(c->spec, "tie") && !wear_tie(c, error)) goto done;

	/* Parts with faces, in the order they were first asked for. */
	count = 0;
	for (int i = 0; i < c->slots; i++) {
		if (!c->parts[i].faces) continue;
		wear_finish(&c->parts[i]);
		if (count != i) c->parts[count] = c->parts[i];
		count++;
	}
done:
	free(c->civilian);
	free(c);
	return count;
}

#endif
