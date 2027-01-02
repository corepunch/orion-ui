#ifndef CHARACTER_FOLLOW_H
#define CHARACTER_FOLLOW_H
/* Brings the fitted body to the outline of its drawing, ring by ring: outline.py. The mesh and the skeleton change in place. */
#include "body.h"

#define FOLLOW_PI 3.14159265358979323846
#define FOLLOW_RINGS 32           /* rings that targets places: the trunk, the legs and the sockets */
#define FOLLOW_KNOWN 16           /* heights of the drawing that the fitted heights are matched with */
#define FOLLOW_LEDGE_ROWS 512     /* rows searched for a ledge of a second garment */
#define FOLLOW_CREASE_ROWS 40     /* rows of the hip where the fullest station is looked for */
#define FOLLOW_CREASE_LEVELS 25   /* stations tried between the ring and the seat */
#define FOLLOW_SEAT_ROWS 9        /* heights under the hem where the depth of the seat is read */
#define FOLLOW_GRID 2000          /* mirrored points match on a grid of half a millimetre */
#define FOLLOW_WELD_DECIMALS 6
#define FOLLOW_MOVED 1e-7         /* a point that moves less than this keeps its normal */
#define FOLLOW_NORMAL_FLOOR 1e-12 /* normals are divided by at least this length */
#define FOLLOW_LOOSE_TOP .01      /* turned-in cloth below the chest this far is matched with the closest station */
#define FOLLOW_KNEE_CLEAR .03     /* the calf ring of shorts lies this far above the opening */
#define FOLLOW_WAIST_RISE .026    /* a ledge of the waist lies this far above the edge of the cloth */
#define FOLLOW_MIDRIFF_DROP .012  /* and the midriff this far below it */
#define FOLLOW_LEDGE_REACH .06    /* and the ledge lies this far above the hem, against the stature */
#define FOLLOW_STEP_REACH 10      /* rows between the two sides of a ledge */
#define FOLLOW_SWEEP_SHARE 2.5    /* how fast the fullest station of the hip takes over from the side */
#define FOLLOW_SWEEP_ITERATIONS 8 /* steps that fit the arm spread to the drawn reach */
#define FOLLOW_MAX_HOLDS MESH_HOLDS

static const double FOLLOW_RIBS[2] = {.28, .5}; /* the ribs lie this share of the way from the armpit to the hem, or to a ledge above it */
static const double FOLLOW_EASE = .96;          /* loose cloth hangs from the armpit to the hem, at least this near to a straight line */
static const double FOLLOW_LEDGE[2] = {.56, .67}; /* heights where a second garment may start */
static const double FOLLOW_LEAP = .008;         /* its edge stands out at least this far, against the stature */
static const double FOLLOW_CREASE = .35;        /* the thigh ring climbs this far from the fork to the seat at the hip */
static const double FOLLOW_CLIMB = .75;         /* the thigh ring climbs at most this share of the way to the seat, behind and in front */
static const double FOLLOW_PELVIS = .8;         /* share of the pelvis at the seat */
static const double FOLLOW_SETTLE = .3;         /* the climb from which a thigh ring takes the pelvis on */
static const double FOLLOW_SEAT = .06;          /* the seat is fullest at most this far under the hem, against the stature */
static const double FOLLOW_HEM = .022;          /* the hem of shorts is read this far above the bare knee */
static const double FOLLOW_GAP = .004;          /* clearance between the thighs, in metres */
static const double FOLLOW_TUCK = .012;         /* the trouser top lies this far inside the edge of the shirt */
static const double FOLLOW_HANG = .35;          /* share of the leg's knee bend at the lower thigh of long shorts */
static const double FOLLOW_STRIDE = .5;         /* share of the standing arm spread that remains in motion */
/* The rest pose is an A. Its arms point this far below the horizontal, and the collarbones lie a little above the level they have beside hanging arms. */
static const double FOLLOW_LOWER = 45 * (FOLLOW_PI / 180);
static const double FOLLOW_RAISE = 8 * (FOLLOW_PI / 180);
static const double FOLLOW_SHORTS[2] = {.85, .6}; /* shares of the rings of short trousers, from the hem to the fork: thigh, thighLower */
static const char *const FOLLOW_SHORTS_NAMES[2] = {"thigh", "thighLower"};
static const char *const FOLLOW_TRUNK[6] = {"chest", "waist", "midriff", "hips", "hem", "seat"};
static const char *const FOLLOW_LEG[6] = {"thigh", "thighLower", "calfKneePair", "calfKnee", "calf", "calfCuff"};
static const char *const FOLLOW_BENDS[2] = {"calfKneePair", "calfKnee"};
static const char FOLLOW_NO_SECTION[] = "The base body has no section that the outline needs";
static const char FOLLOW_NO_JOINT[] = "The skeleton has no joint that the outline needs";
static const char FOLLOW_NO_HEAD[] = "The drawn head has no nose between the marks of the head band";
static const char FOLLOW_NO_FINGER[] = "The hand has no finger to aim the arm at";
static const char FOLLOW_ORDER[] = "hem, fork and calf are out of order";
static const char FOLLOW_NO_KNOWN[] = "The outline has no station that it can follow";
static const char FOLLOW_NO_ROOM[] = "A vertex would hang on more bones than the skeleton allows";
static const char FOLLOW_NO_ROWS[] = "The ledge of the drawn garment is out of the search";
static const char FOLLOW_NO_MEMORY[] = "Out of memory";

typedef struct {
	char name[RIG_NAME];
	const list_t *list;         /* vertices of the ring */
	vec_t at[MESH_LIST];        /* where each of them stands */
} follow_ring_t;
typedef struct {
	int count;
	follow_ring_t ring[FOLLOW_RINGS];
} follow_rings_t;

/* Groups of the steps: the bones that hold each vertex, in the order they were given. */
typedef struct {
	int vertex, count;
	share_t share[MESH_HOLDS];
} follow_grip_t;
typedef struct {
	int count;
	int slot[MESH_VERTICES];     /* entry of a vertex, or -1 */
	follow_grip_t grip[MESH_VERTICES];
} follow_groups_t;

typedef struct {
	int joint;
	int moved[RIG_JOINTS], moves;
	turn_t turn;
} follow_turn_t;

typedef struct {
	const trunk_t *body;
	const arm_t *arm;
	const drawing_t *drawn;
	const mesh_t *mesh;
	const vec_t *points;       /* centred on the hips */
	double bend[2], knees[2];  /* calfKneePair and calfKnee; the knee heights of the left and right leg */
	double feet[2], middle;
	int known;
	double model[FOLLOW_KNOWN], sheet[FOLLOW_KNOWN];
	bool shorts;
	double opening;
	follow_rings_t *out;
} follow_targets_t;

typedef struct {
	long long key[3];
	int index;
} follow_key_t;

/* Everything that is large, kept off the stack. */
typedef struct {
	vec_t old[MESH_VERTICES], points[MESH_VERTICES], centred[MESH_VERTICES], flat[MESH_VERTICES], pose[MESH_VERTICES], normal[MESH_VERTICES];
	vec_t moved[MESH_VERTICES], next[MESH_VERTICES], shift[MESH_VERTICES], place[MESH_VERTICES];
	double sum_normal[MESH_VERTICES][3];
	int weld[MESH_VERTICES], tag[MESH_VERTICES], other[MESH_VERTICES];
	turn_t blend[MESH_VERTICES], turn[RIG_JOINTS];
	bool cloth[MESH_VERTICES], fixed[MESH_VERTICES], placed[MESH_VERTICES], near[MESH_VERTICES], changed[MESH_VERTICES];
	follow_key_t keys[MESH_VERTICES];
	follow_rings_t rings;
	places_t upper;
	follow_groups_t groups, hips;
} follow_work_t;

static double follow_max2(double a, double b) { return b > a ? b : a; } /* Python's max(a, b) */
static double follow_min2(double a, double b) { return b < a ? b : a; } /* Python's min(a, b) */
static double follow_clip(double v, double low, double high) { return v < low ? low : v > high ? high : v; }
static double follow_sign(double v) { return (double)((v > 0) - (v < 0)); }

/* numpy.argmin and argmax: the first of equals, and the first NaN. */
static int follow_argmin(const double *v, int n) {
	int best = 0;
	for (int i = 0; i < n; i++) {
		if (isnan(v[i])) return i;
		if (v[i] < v[best]) best = i;
	}
	return best;
}
static int follow_argmax(const double *v, int n) {
	int best = 0;
	for (int i = 0; i < n; i++) {
		if (isnan(v[i])) return i;
		if (v[i] > v[best]) best = i;
	}
	return best;
}

/* numpy.linspace: the last value is the stop exactly. */
static void follow_linspace(double start, double stop, int count, double *out) {
	const double step = (stop - start) / (count - 1);
	for (int i = 0; i < count; i++) out[i] = i * step + start;
	out[count - 1] = stop;
}

static double follow_mean(const vec_t *points, const list_t *list, int axis) {
	double sum = 0;
	for (int k = 0; k < list->count; k++) sum += points[list->at[k]].at[axis];
	return sum / list->count;
}

static double follow_low(const vec_t *points, const list_t *list, int axis) {
	double low = INFINITY;
	for (int k = 0; k < list->count; k++) low = points[list->at[k]].at[axis] < low ? points[list->at[k]].at[axis] : low;
	return low;
}

static double follow_high(const vec_t *points, const list_t *list, int axis) {
	double high = -INFINITY;
	for (int k = 0; k < list->count; k++) high = points[list->at[k]].at[axis] > high ? points[list->at[k]].at[axis] : high;
	return high;
}

static const list_t *follow_need(const mesh_t *mesh, const char *name, char error[CHARACTER_ERROR]) {
	const list_t *list = mesh_section(mesh, name);
	if (list && list->count > 0) return list;
	character_fail(error, FOLLOW_NO_SECTION);
	return NULL;
}

static const list_t *follow_need_side(const mesh_t *mesh, const char *name, bool left, char error[CHARACTER_ERROR]) {
	char full[RIG_NAME * 2];
	snprintf(full, sizeof full, "%s%c", name, left ? 'L' : 'R');
	return follow_need(mesh, full, error);
}

static int follow_joint(const rig_t *rig, const char *name, char error[CHARACTER_ERROR]) {
	const int joint = rig_joint(rig, name);
	if (joint < 0) character_fail(error, FOLLOW_NO_JOINT);
	return joint;
}

static int follow_side_joint(const rig_t *rig, bool left, const char *name, char error[CHARACTER_ERROR]) {
	const int joint = rig_side(rig, left, name);
	if (joint < 0) character_fail(error, FOLLOW_NO_JOINT);
	return joint;
}

static bool follow_starts(const char *name, const char *prefix) { return !strncmp(name, prefix, strlen(prefix)); }

/* Mean of the two ankles' shoe middles: `_shoes` in outline.py. */
static bool follow_shoes(const mesh_t *mesh, const vec_t *points, double *depth, char error[CHARACTER_ERROR]) {
	double sum = 0;
	for (int s = 0; s < 2; s++) {
		const list_t *sole = follow_need_side(mesh, "shoeSole", s == 0, error);
		if (!sole) return false;
		sum += (follow_low(points, sole, 2) + follow_high(points, sole, 2)) / 2;
	}
	*depth = sum / 2;
	return true;
}

/* Turn that points each shoe as far outwards as the straighter of the two: `_toe_out`. */
static bool follow_toe_out(const mesh_t *mesh, const vec_t *points, double yaw[2], char error[CHARACTER_ERROR]) {
	double out[2];
	for (int s = 0; s < 2; s++) {
		const list_t *sole = follow_need_side(mesh, "shoeSole", s == 0, error);
		if (!sole) return false;
		const double way = s == 0 ? 1 : -1;
		double mx = 0, mz = 0;
		for (int k = 0; k < sole->count; k++) mx += points[sole->at[k]].x, mz += points[sole->at[k]].z;
		mx /= sole->count, mz /= sole->count;
		double a = 0, b = 0, c = 0;
		for (int k = 0; k < sole->count; k++) {
			const double dx = points[sole->at[k]].x - mx, dz = points[sole->at[k]].z - mz;
			a += dx * dx, b += dx * dz, c += dz * dz;
		}
		/* The leading eigenvector of the 2 by 2 covariance; the longer of two forms keeps its direction well. */
		const double half = (a - c) / 2, lead = (a + c) / 2 + sqrt(half * half + b * b);
		const double ux = b, uz = lead - a, vx = lead - c, vz = b;
		const double lu = hypot(ux, uz), lv = hypot(vx, vz);
		double x = lv > lu ? vx : ux, z = lv > lu ? vz : uz;
		const double length = hypot(x, z);
		x /= length, z /= length;
		const double sign = follow_sign(z);
		out[s] = way * atan2(x * sign, z * sign);
	}
	const double straight = fabs(out[1]) < fabs(out[0]) ? out[1] : out[0];
	yaw[0] = straight - out[0];
	yaw[1] = out[1] - straight;
	return true;
}

/* The fingertip of one hand as drawn: the end of the mesh in wrist space, from the standing hand. */
static bool follow_tip(const mesh_t *mesh, const rig_t *rig, const bone_t *standing, const vec_t *points, int side, vec_t *tip, char error[CHARACTER_ERROR]) {
	const bool left = side == 0;
	const char *prefix = left ? "LeftHand" : "RightHand";
	const int hand = follow_side_joint(rig, left, "Hand", error);
	if (hand < 0) return false;
	int found = 0;
	vec_t best = {0};
	double reach = -1;
	for (int i = 0; i < mesh->vertices; i++) {
		bool hangs = false;
		for (int k = 0; k < mesh->vertex[i].holds; k++) hangs |= follow_starts(rig->names[mesh->vertex[i].hold[k].joint], prefix);
		if (!hangs) continue;
		const vec_t offset = vec_sub(points[i], standing[hand].move);
		const double length = vec_length(offset);
		if (!found || length > reach) best = offset, reach = length;
		found = 1;
	}
	if (!found) return character_fail(error, FOLLOW_NO_FINGER);
	*tip = turn_back(&standing[hand].turn, best);
	return true;
}

/* Where the cloth sits on a hip: one station of the leg, given the seat and the fullest depth of the two edges. */
static double follow_fullest(const drawing_t *drawn, int edge, double depth, double top, double base, double low) {
	double rows[FOLLOW_CREASE_ROWS], line[FOLLOW_CREASE_ROWS], levels[FOLLOW_CREASE_LEVELS], miss[FOLLOW_CREASE_LEVELS];
	follow_linspace(low, top - FOLLOW_TUCK, FOLLOW_CREASE_ROWS, rows);
	for (int r = 0; r < FOLLOW_CREASE_ROWS; r++) {
		double back, front;
		drawing_profile(drawn, rows[r], &back, &front);
		line[r] = edge ? front : back;
	}
	follow_linspace(base, base + FOLLOW_CLIMB * (top - base), FOLLOW_CREASE_LEVELS, levels);
	for (int l = 0; l < FOLLOW_CREASE_LEVELS; l++) {
		double back, front, worst = 0;
		drawing_profile(drawn, levels[l], &back, &front);
		const double xs[3] = {low, levels[l], top}, ys[3] = {line[0], edge ? front : back, depth};
		for (int r = 0; r < FOLLOW_CREASE_ROWS; r++) {
			const double gap = fabs(drawing_interp(rows[r], xs, ys, 3) - line[r]);
			worst = isnan(gap) || gap > worst ? gap : worst;
		}
		miss[l] = worst;
	}
	return levels[follow_argmin(miss, FOLLOW_CREASE_LEVELS)];
}

/* Lifts the outer side of the top of a leg, as the fold of a hip runs: `_crease` in outline.py. Changes the ring in place. */
static void follow_crease(const drawing_t *drawn, double middle, double inner, double width, const vec_t *seat, int seat_count, double low, vec_t *ring,
                          int count) {
	double seat_top = INFINITY, seat_back = INFINITY, seat_front = -INFINITY, ring_x = 0, ring_y = 0;
	for (int k = 0; k < seat_count; k++) {
		seat_top = seat[k].y < seat_top ? seat[k].y : seat_top;
		seat_back = seat[k].z < seat_back ? seat[k].z : seat_back;
		seat_front = seat[k].z > seat_front ? seat[k].z : seat_front;
	}
	for (int k = 0; k < count; k++) ring_x += ring[k].x, ring_y += ring[k].y;
	ring_x /= count, ring_y /= count;
	const double fork = drawing_fork(drawn);
	const double rise = follow_max2(0., fork + FOLLOW_CREASE * (seat_top - fork) - ring_y);
	const double way = follow_sign(ring_x), base = ring_y;
	double before_back, before_front;
	drawing_profile(drawn, base, &before_back, &before_front);
	const double full[2] = {follow_fullest(drawn, 0, seat_back - middle, seat_top, base, low) - base,
	                        follow_fullest(drawn, 1, seat_front - middle, seat_top, base, low) - base};
	for (int i = 0; i < count; i++) {
		const vec_t v = ring[i];
		const double share = follow_clip((way * v.x - inner) / width, 0., 1.);
		const double depth = (v.z - middle - before_back) / (before_front - before_back);
		const double near = follow_clip(fabs(2 * depth - 1) * 2 - 1, 0., 1.) * follow_clip(FOLLOW_SWEEP_SHARE * share, 0., 1.);
		const double climb = follow_max2(share * rise, near * full[depth > .5]);
		const double level = base + climb;
		double back, front, leg_inner, leg_outer;
		drawing_profile(drawn, level, &back, &front);
		drawing_leg(drawn, level, &leg_inner, &leg_outer);
		const double edge = follow_min2(inner + width, leg_outer);
		const double half = inner + share * (follow_max2(drawing_trunk(drawn, level), edge) - inner);
		ring[i] = vec(way * half, v.y + climb, middle + back + depth * (front - back));
	}
}

static void follow_rings_put(follow_rings_t *rings, const char *name, const list_t *list, const vec_t *at) {
	int slot = -1;
	for (int r = 0; r < rings->count; r++)
		if (!strcmp(rings->ring[r].name, name)) slot = r;
	if (slot < 0) slot = rings->count++;
	follow_ring_t *ring = &rings->ring[slot];
	snprintf(ring->name, sizeof ring->name, "%s", name);
	ring->list = list;
	memcpy(ring->at, at, sizeof *at * (size_t)list->count);
}

static int follow_rings_find(const follow_rings_t *rings, const char *name) {
	for (int r = 0; r < rings->count; r++)
		if (!strcmp(rings->ring[r].name, name)) return r;
	return -1;
}

static double follow_interp(const follow_targets_t *t, double x) { return drawing_interp(x, t->model, t->sheet, t->known); }

static bool follow_level(const follow_targets_t *t, const char *name, double *level, char error[CHARACTER_ERROR]) {
	const list_t *list = follow_need(t->mesh, name, error);
	if (!list) return false;
	*level = follow_mean(t->points, list, 1);
	return true;
}

/* Half width of the trunk at a height, and where a sleeve hides it: `_side` in outline.py. */
static double follow_side(const trunk_t *body, const arm_t *arm, double y) {
	const drawing_t *drawn = body->drawn;
	const double width = trunk_half(body, y);
	const double low = drawing_height(drawn, drawn->spec->levels[LEVEL_HEM]);
	const json_t *kind = json_get(json_get(json_get(drawn->spec->json, "garment"), "sleeve"), "kind");
	if ((kind && kind->kind == JSON_STRING && !strcmp(kind->string, "bare")) || y < low) return width;
	double top = arm->armpit;
	if (trunk_moved_front(body, FRONT_CHEST)) {
		const double *place = drawn->spec->front[FRONT_CHEST];
		if (!isnan(place[1])) top = (drawn->floor[VIEW_FRONT] - place[1]) * drawn->scale[VIEW_FRONT];
	}
	const double xs[2] = {low, top}, ys[2] = {trunk_half(body, low), trunk_half(body, top)};
	return follow_max2(width, FOLLOW_EASE * drawing_interp(y, xs, ys, 2));
}

/* Known heights between hem and armpit: the ribs, and a garment tied or tucked at the waist. Writes them to knots. */
static bool follow_ribs(const follow_targets_t *t, drawing_knot_t *knots, int *count, char error[CHARACTER_ERROR]) {
	const drawing_t *drawn = t->drawn;
	const double tall = drawn->stature, hem = drawing_height(drawn, drawn->spec->levels[LEVEL_HEM]);
	double middle, crease, outside, pit;
	yoke_levels(t->body, t->arm, &middle, &crease, &outside, &pit);
	const double top = follow_min2(middle, pit);
	double pecs;
	if (!follow_level(t, "pecs", &pecs, error)) return false;
	int n = 0;
	knots[n++] = (drawing_knot_t){pecs, follow_max2(middle, pit)};
	double low = hem, share = FOLLOW_RIBS[0];
	const double start = FOLLOW_LEDGE[0] * tall, stop = FOLLOW_LEDGE[1] * tall, step = .002;
	const int rows = (int)ceil((stop - start) / step);
	if (rows < 1 || rows > FOLLOW_LEDGE_ROWS) return character_fail(error, FOLLOW_NO_ROWS);
	double height[FOLLOW_LEDGE_ROWS], width[FOLLOW_LEDGE_ROWS], gain[FOLLOW_LEDGE_ROWS];
	for (int i = 0; i < rows; i++) height[i] = drawing_arange(start, step, i), width[i] = follow_side(t->body, t->arm, height[i]);
	if (rows <= FOLLOW_STEP_REACH) return character_fail(error, FOLLOW_NO_ROWS);
	for (int i = 0; i + FOLLOW_STEP_REACH < rows; i++) gain[i] = width[i] - width[i + FOLLOW_STEP_REACH];
	const int at = follow_argmax(gain, rows - FOLLOW_STEP_REACH);
	if (gain[at] > FOLLOW_LEAP * tall && height[at] > hem + FOLLOW_LEDGE_REACH * tall) {
		double waist, midriff;
		if (!follow_level(t, "waist", &waist, error) || !follow_level(t, "midriff", &midriff, error)) return false;
		knots[n++] = (drawing_knot_t){waist, height[at] + FOLLOW_WAIST_RISE};
		knots[n++] = (drawing_knot_t){midriff, height[at] - FOLLOW_MIDRIFF_DROP};
		low = height[at] + FOLLOW_WAIST_RISE, share = FOLLOW_RIBS[1];
	}
	double chest;
	if (!follow_level(t, "chest", &chest, error)) return false;
	knots[n++] = (drawing_knot_t){chest, top - share * (top - low)};
	*count = n;
	return true;
}

/* Moves a ring to new limits in x and z, and lifts it to `y` (or to its own level in the drawing when `has_y` is false). */
static void follow_place(follow_targets_t *t, const char *name, const list_t *list, double x0, double x1, double z0, double z1, bool has_y, double y) {
	const int n = list->count;
	vec_t moved[MESH_LIST];
	const double low_x = follow_low(t->points, list, 0), high_x = follow_high(t->points, list, 0);
	const double low_z = follow_low(t->points, list, 2), high_z = follow_high(t->points, list, 2);
	const double mean = follow_mean(t->points, list, 1);
	const double target = has_y ? y : follow_interp(t, mean);
	for (int k = 0; k < n; k++) {
		const vec_t v = t->points[list->at[k]];
		moved[k].x = x0 + (v.x - low_x) * (x1 - x0) / (high_x - low_x);
		moved[k].z = z0 + (v.z - low_z) * (z1 - z0) / (high_z - low_z);
		moved[k].y = v.y + (target - mean);
	}
	follow_rings_put(t->out, name, list, moved);
}

/* Placement of the rings of the trunk and legs, and of the sockets: `targets` in outline.py. */
static bool follow_targets(follow_targets_t *t, char error[CHARACTER_ERROR]) {
	const drawing_t *drawn = t->drawn;
	const mesh_t *mesh = t->mesh;
	const vec_t *points = t->points;
	const double tall = drawn->stature, fork = drawing_fork(drawn);
	const double hem = drawing_height(drawn, drawn->spec->levels[LEVEL_HEM]);
	for (int s = 0; s < 2; s++) {
		const list_t *sole = follow_need_side(mesh, "shoeSole", s == 0, error);
		if (!sole) return false;
		t->feet[s] = (follow_low(points, sole, 2) + follow_high(points, sole, 2)) / 2;
	}
	t->middle = (t->feet[0] + t->feet[1]) / 2;

	drawing_knot_t knots[FOLLOW_KNOWN];
	int n = 0;
	double all_low = INFINITY;
	for (int i = 0; i < mesh->vertices; i++) all_low = points[i].y < all_low ? points[i].y : all_low;
	knots[n++] = (drawing_knot_t){all_low, all_low};
	double calf_level;
	if (!follow_level(t, "calfL", &calf_level, error)) return false;
	knots[n++] = (drawing_knot_t){calf_level, calf_level};
	const list_t *socket_left = follow_need(mesh, "socketL", error);
	if (!socket_left) return false;
	knots[n++] = (drawing_knot_t){follow_low(points, socket_left, 1), fork};
	double hem_level;
	if (!follow_level(t, "hem", &hem_level, error)) return false;
	knots[n++] = (drawing_knot_t){hem_level, hem};
	int ribs;
	if (!follow_ribs(t, knots + n, &ribs, error)) return false;
	n += ribs;

	const bool shorts = drawn->spec->shorts;
	const double opening = shorts ? drawn->hem[0] : NAN;
	t->shorts = shorts, t->opening = opening;
	const bool has_opening = shorts && opening != 0;
	if (has_opening) {
		double pair_level;
		if (!follow_level(t, "calfKneePairL", &pair_level, error)) return false;
		knots[n++] = (drawing_knot_t){pair_level, opening};
		for (int k = 0; k < 2; k++) {
			char full[RIG_NAME * 2];
			snprintf(full, sizeof full, "%sL", FOLLOW_SHORTS_NAMES[k]);
			double level;
			if (!follow_level(t, full, &level, error)) return false;
			knots[n++] = (drawing_knot_t){level, opening + FOLLOW_SHORTS[k] * (fork - opening)};
		}
	}
	if (n > FOLLOW_KNOWN) return character_fail(error, FOLLOW_NO_KNOWN);
	drawing_knot_t sorted[FOLLOW_KNOWN];
	memcpy(sorted, knots, sizeof *knots * (size_t)n);
	qsort(sorted, (size_t)n, sizeof *sorted, drawing_order);
	for (int i = 0; i < n; i++) t->model[i] = sorted[i].at, t->sheet[i] = sorted[i].value;
	t->known = n;
	for (int i = 1; i < n; i++)
		if (t->sheet[i] - t->sheet[i - 1] <= 0) return character_fail(error, FOLLOW_ORDER);

	for (int k = 0; k < 6; k++) {
		const char *name = FOLLOW_TRUNK[k];
		const list_t *list = mesh_section(mesh, name);
		if (!list) continue;
		double level;
		if (!follow_level(t, name, &level, error)) return false;
		double y = follow_interp(t, level);
		if (!strcmp(name, "seat")) y = follow_min2(y, hem - .02);
		const bool sided = !strcmp(name, "chest") || !strcmp(name, "waist") || !strcmp(name, "midriff");
		double half = sided ? follow_side(t->body, t->arm, y) : trunk_half(t->body, y);
		double back, front;
		drawing_profile(drawn, y, &back, &front);
		double z0 = back + t->middle, z1 = front + t->middle;
		if (!strcmp(name, "hem") || !strcmp(name, "seat")) {
			double depths[FOLLOW_SEAT_ROWS], least = INFINITY, most = -INFINITY;
			follow_linspace(y - FOLLOW_SEAT * tall, y, FOLLOW_SEAT_ROWS, depths);
			for (int r = 0; r < FOLLOW_SEAT_ROWS; r++) {
				double b, f;
				drawing_profile(drawn, depths[r], &b, &f);
				least = b < least ? b : least;
				most = f > most ? f : most;
			}
			z0 = follow_min2(z0, least + t->middle), z1 = follow_max2(z1, most + t->middle);
		}
		if (!strcmp(name, "seat")) {
			const int hem_at = follow_rings_find(t->out, "hem");
			if (hem_at >= 0) {
				const follow_ring_t *shirt = &t->out->ring[hem_at];
				double least_x = INFINITY, most_x = -INFINITY, least_z = INFINITY, most_z = -INFINITY;
				for (int j = 0; j < shirt->list->count; j++) {
					const vec_t p = shirt->at[j];
					least_x = p.x < least_x ? p.x : least_x;
					most_x = p.x > most_x ? p.x : most_x;
					least_z = p.z < least_z ? p.z : least_z;
					most_z = p.z > most_z ? p.z : most_z;
				}
				half = follow_min2(half, (most_x - least_x) / 2 - FOLLOW_TUCK);
				z0 = follow_max2(z0, least_z + FOLLOW_TUCK);
				z1 = follow_min2(z1, most_z - FOLLOW_TUCK);
			}
		}
		follow_place(t, name, list, -half, half, z0, z1, false, 0);
	}
	for (int k = 0; k < 6; k++) {
		const char *section = FOLLOW_LEG[k];
		for (int s = 0; s < 2; s++) {
			const bool left = s == 0;
			const double way = left ? 1 : -1;
			char full[RIG_NAME * 2];
			snprintf(full, sizeof full, "%s%c", section, left ? 'L' : 'R');
			const list_t *list = mesh_section(mesh, full);
			if (!list) continue;
			double level;
			if (!follow_level(t, full, &level, error)) return false;
			double y = follow_interp(t, level), height = 0;
			bool has_height = false;
			int bend = -1;
			for (int b = 0; b < 2; b++)
				if (!strcmp(section, FOLLOW_BENDS[b])) bend = b;
			if (!t->shorts || t->opening == 0) {
				if (bend >= 0) {
					char lower[RIG_NAME * 2], calf[RIG_NAME * 2];
					snprintf(lower, sizeof lower, "thighLower%c", left ? 'L' : 'R');
					snprintf(calf, sizeof calf, "calf%c", left ? 'L' : 'R');
					double lower_level, calf_level;
					if (!follow_level(t, lower, &lower_level, error) || !follow_level(t, calf, &calf_level, error)) return false;
					const list_t *ring = follow_need(mesh, lower, error);
					if (!ring) return false;
					const double top = follow_interp(t, lower_level) - (follow_mean(points, ring, 1) - follow_low(points, ring, 1));
					const double low = follow_interp(t, calf_level);
					const double mean = (t->bend[0] + t->bend[1]) / 2;
					const double xs[3] = {0, mean, 1}, ys[3] = {top, t->knees[s], low};
					y = height = drawing_interp(t->bend[bend], xs, ys, 3);
					has_height = true;
				}
			}
			if (t->shorts && t->opening != 0 && !strcmp(section, "calfKneePair")) {
				y = follow_max2(t->opening + FOLLOW_HEM, drawn->hem[1]);
			} else if (t->shorts && t->opening != 0 && !strcmp(section, "calfKnee")) {
				height = t->opening - FOLLOW_TUCK, has_height = true;
				y = follow_min2(y, t->opening - FOLLOW_KNEE_CLEAR);
			}
			double inner, outer;
			drawing_leg(drawn, y, &inner, &outer);
			const double x0 = way * follow_max2(inner, FOLLOW_GAP), x1 = way * outer;
			double calf_toe;
			if (!follow_level(t, "calfL", &calf_toe, error)) return false;
			const double down = follow_clip((fork - y) / (fork - calf_toe), 0, 1);
			const double own = t->middle + down * (t->feet[s] - t->middle);
			double back, front;
			drawing_profile(drawn, y, &back, &front);
			follow_place(t, full, list, follow_min2(x0, x1), follow_max2(x0, x1), back + own, front + own, has_height, height);
			if (!strcmp(section, "thigh")) {
				char lower[RIG_NAME * 2];
				snprintf(lower, sizeof lower, "thighLower%c", left ? 'L' : 'R');
				double lower_level;
				if (!follow_level(t, lower, &lower_level, error)) return false;
				const int at = follow_rings_find(t->out, full), seat = follow_rings_find(t->out, "seat");
				if (seat < 0) return character_fail(error, FOLLOW_NO_SECTION);
				vec_t ring[MESH_LIST];
				const follow_ring_t *placed = &t->out->ring[at];
				memcpy(ring, placed->at, sizeof *ring * (size_t)placed->list->count);
				const double inner_x = fabs(x0) < fabs(x1) ? fabs(x0) : fabs(x1);
				const double width_x = follow_max2(x0, x1) - follow_min2(x0, x1);
				follow_crease(drawn, own, inner_x, width_x, t->out->ring[seat].at, t->out->ring[seat].list->count, follow_interp(t, lower_level), ring,
				              placed->list->count);
				follow_rings_put(t->out, full, list, ring);
			}
		}
	}
	for (int s = 0; s < 2; s++) {
		const bool left = s == 0;
		char full[RIG_NAME * 2];
		snprintf(full, sizeof full, "socket%c", left ? 'L' : 'R');
		const list_t *ring = follow_need(mesh, full, error);
		if (!ring) return false;
		const list_t *seat = follow_need(mesh, "seat", error);
		if (!seat) return false;
		const int at = follow_rings_find(t->out, "seat");
		if (at < 0) return character_fail(error, FOLLOW_NO_SECTION);
		const vec_t *old = points, *fresh = t->out->ring[at].at;
		vec_t moved[MESH_LIST];
		for (int k = 0; k < ring->count; k++) {
			const vec_t v = points[ring->at[k]];
			vec_t m = v;
			for (int axis = 0; axis < 3; axis += 2) {
				double a = INFINITY, b = INFINITY, c = -INFINITY, d = -INFINITY;
				for (int j = 0; j < seat->count; j++) {
					a = fmin(a, old[seat->at[j]].at[axis]), c = fmax(c, old[seat->at[j]].at[axis]);
				}
				for (int j = 0; j < t->out->ring[at].list->count; j++) {
					b = fmin(b, fresh[j].at[axis]), d = fmax(d, fresh[j].at[axis]);
				}
				m.at[axis] = b + (v.at[axis] - a) * (d - b) / (c - a);
			}
			m.y = drawing_interp(v.y, t->model, t->sheet, t->known);
			moved[k] = m;
		}
		follow_rings_put(t->out, full, ring, moved);
	}
	return true;
}
typedef struct {
	int hip, knee, foot, shoes, shoe[RIG_JOINTS];
	turn_t turn, spin;
} follow_foot_t;

/* Sets where a vertex stands, by the class of its place. Repeated places keep the last value, as numpy does. */
static void follow_set_shift(follow_work_t *w, int vertex, vec_t rhs) { w->shift[w->weld[vertex]] = turn_solve(&w->blend[vertex], rhs); }

/* Turns the arms of every take about the forward axis so that elbow and wrist stand where drawn: `spread_arms` in outline.py. */
static bool follow_spread_arms(bone_t (*frames)[RIG_JOINTS], int count, const rig_t *rig, const drawing_t *drawn, const bone_t *reference, double share,
                               char error[CHARACTER_ERROR]) {
	const int hips = follow_joint(rig, "Hips", error);
	if (hips < 0) return false;
	const double middle = reference[hips].move.x;
	follow_turn_t chain[2][3];
	for (int s = 0; s < 2; s++) {
		const bool left = s == 0;
		const double way = left ? 1 : -1;
		const int arm = follow_side_joint(rig, left, "Arm", error), elbow = follow_side_joint(rig, left, "ForeArm", error);
		const int hand = follow_side_joint(rig, left, "Hand", error);
		if (arm < 0 || elbow < 0 || hand < 0) return false;
		const char *prefix = left ? "LeftHand" : "RightHand";
		int fingers[RIG_JOINTS], finger_count = 0;
		for (int i = 0; i < rig->joints; i++)
			if (i != hand && follow_starts(rig->names[i], prefix)) fingers[finger_count++] = i;
		if (!finger_count) return character_fail(error, FOLLOW_NO_FINGER);
		int tip = fingers[0];
		for (int f = 1; f < finger_count; f++)
			if (reference[fingers[f]].move.y < reference[tip].move.y) tip = fingers[f];
		const int pairs[3][2] = {{arm, elbow}, {elbow, hand}, {hand, tip}};
		double sx = reference[arm].move.x, sy = reference[arm].move.y, angles[3];
		for (int k = 0; k < 3; k++) {
			const double bx = reference[pairs[k][1]].move.x - reference[pairs[k][0]].move.x;
			const double by = reference[pairs[k][1]].move.y - reference[pairs[k][0]].move.y;
			const double length = hypot(bx, by);
			double ex = sx, ey = sy - length;
			for (int it = 0; it < FOLLOW_SWEEP_ITERATIONS; it++) {
				const double x = middle + way * drawing_reach(drawn, ey) - sx;
				ex = sx + x;
				ey = sy + -sqrt(length * length - x * x);
			}
			angles[k] = share * (atan2(ex - sx, -(ey - sy)) - atan2(bx, -by));
			sx = ex, sy = ey;
		}
		for (int k = 0; k < 3; k++) {
			chain[s][k].joint = pairs[k][0];
			chain[s][k].moves = 1;
			chain[s][k].moved[0] = pairs[k][0];
			chain[s][k].turn = turn_forward(angles[k]);
		}
		chain[s][2].moves = 0;
		chain[s][2].moved[chain[s][2].moves++] = hand;
		for (int f = 0; f < finger_count; f++) chain[s][2].moved[chain[s][2].moves++] = fingers[f];
	}
	for (int f = 0; f < count; f++) {
		bone_t world[RIG_JOINTS], out[RIG_JOINTS];
		memcpy(world, frames[f], sizeof *world * (size_t)rig->joints);
		memcpy(out, world, sizeof *world * (size_t)rig->joints);
		for (int s = 0; s < 2; s++) {
			vec_t carry = vec(0, 0, 0);
			for (int k = 0; k < 3; k++) {
				const follow_turn_t *link = &chain[s][k];
				const vec_t pivot = world[link->joint].move;
				for (int m = 0; m < link->moves; m++) {
					const int joint = link->moved[m];
					out[joint].turn = turn_times(&link->turn, &world[joint].turn);
					out[joint].move = vec_add(vec_add(turn_apply(&link->turn, vec_sub(world[joint].move, pivot)), pivot), carry);
				}
				if (k < 2) {
					const vec_t end = world[chain[s][k + 1].joint].move;
					carry = vec_sub(vec_add(vec_add(turn_apply(&link->turn, vec_sub(end, pivot)), pivot), carry), end);
				}
			}
		}
		memcpy(frames[f], out, sizeof *out * (size_t)rig->joints);
	}
	return true;
}

/* Leans the spine so the head stands over the feet as drawn: `straighten` in outline.py. */
static bool follow_straighten(bone_t (*frames)[RIG_JOINTS], int count, const rig_t *rig, double shift, const bone_t *reference, double share,
                              char error[CHARACTER_ERROR]) {
	static const char *const CARRIED[] = {"Head", "LeftShoulder", "LeftArm", "LeftForeArm", "LeftHand", "RightShoulder", "RightArm", "RightForeArm", "RightHand"};
	const int root = follow_joint(rig, "Spine", error), head = follow_joint(rig, "Head", error);
	const int left_shoulder = follow_joint(rig, "LeftShoulder", error), right_shoulder = follow_joint(rig, "RightShoulder", error);
	const char *const SPINE[] = {"Spine", "Spine1", "Spine2", "Neck"};
	int spine[4];
	if (root < 0 || head < 0 || left_shoulder < 0 || right_shoulder < 0) return false;
	for (int k = 0; k < 4; k++)
		if ((spine[k] = follow_joint(rig, SPINE[k], error)) < 0) return false;
	bool carried[RIG_JOINTS] = {false}, arm[RIG_JOINTS] = {false};
	for (int i = 0; i < rig->joints; i++) {
		bool on_spine = false;
		for (int k = 0; k < 4; k++) on_spine |= spine[k] == i;
		if (on_spine) continue;
		for (size_t k = 0; k < sizeof CARRIED / sizeof *CARRIED; k++) carried[i] |= follow_starts(rig->names[i], CARRIED[k]);
		arm[i] = carried[i] && !follow_starts(rig->names[i], "Head");
	}
	const vec_t old = vec_sub(reference[head].move, reference[root].move);
	const double length = vec_length(old);
	const double front = share * (asin(follow_clip((old.z + shift) / length, -.5, .5)) - asin(follow_clip(old.z / length, -.5, .5)));
	const double c = cos(front), sn = sin(front);
	const turn_t lean = {{{1, 0, 0}, {0, c, -sn}, {0, sn, c}}};
	for (int f = 0; f < count; f++) {
		bone_t world[RIG_JOINTS], out[RIG_JOINTS];
		memcpy(world, frames[f], sizeof *world * (size_t)rig->joints);
		memcpy(out, world, sizeof *world * (size_t)rig->joints);
		const vec_t pivot = world[root].move;
		for (int k = 0; k < 4; k++) {
			const int i = spine[k];
			out[i].turn = turn_times(&lean, &world[i].turn);
			out[i].move = vec_add(turn_apply(&lean, vec_sub(world[i].move, pivot)), pivot);
		}
		for (int g = 0; g < 3; g++) {
			const int joint = g == 0 ? head : g == 1 ? left_shoulder : right_shoulder;
			vec_t away = vec_sub(vec_add(turn_apply(&lean, vec_sub(world[joint].move, pivot)), pivot), world[joint].move);
			for (int i = 0; i < rig->joints; i++) {
				const bool member = g == 0 ? carried[i] && !arm[i] : g == 1 ? arm[i] && follow_starts(rig->names[i], "Left") : arm[i] && follow_starts(rig->names[i], "Right");
				if (member) out[i].move = vec_add(out[i].move, away);
			}
		}
		memcpy(frames[f], out, sizeof *out * (size_t)rig->joints);
	}
	return true;
}

/* Turns both legs at the hip so the ankles stand level at the drawn distance: `place_feet` in outline.py. The reference is the first frame. */
static bool follow_place_feet(bone_t (*frames)[RIG_JOINTS], int count, const rig_t *rig, double distance, double ahead, const double yaw[2],
                              char error[CHARACTER_ERROR]) {
	bone_t ref[RIG_JOINTS];
	memcpy(ref, frames[0], sizeof *ref * (size_t)rig->joints);
	const int hips = follow_joint(rig, "Hips", error);
	if (hips < 0) return false;
	const double middle = ref[hips].move.x;
	follow_foot_t feet[2];
	for (int s = 0; s < 2; s++) {
		const bool left = s == 0;
		const double way = left ? 1 : -1;
		follow_foot_t *leg = &feet[s];
		leg->hip = follow_side_joint(rig, left, "UpLeg", error), leg->knee = follow_side_joint(rig, left, "Leg", error);
		leg->foot = follow_side_joint(rig, left, "Foot", error);
		if (leg->hip < 0 || leg->knee < 0 || leg->foot < 0) return false;
		const vec_t reach = vec_sub(ref[leg->foot].move, ref[leg->hip].move);
		vec_t aim = vec_sub(vec(middle + way * distance, 0, ahead), ref[leg->hip].move);
		aim.y = -sqrt(vec_dot(reach, reach) - aim.x * aim.x - aim.z * aim.z);
		const double c = cos(yaw[s]), sn = sin(yaw[s]);
		leg->spin = (turn_t){{{c, 0, sn}, {0, 1, 0}, {-sn, 0, c}}};
		leg->turn = turn_aim(reach, aim);
		const char *side = left ? "Left" : "Right";
		char foot[RIG_NAME], toe[RIG_NAME];
		snprintf(foot, sizeof foot, "%sFoot", side), snprintf(toe, sizeof toe, "%sToe", side);
		leg->shoes = 0;
		for (int i = 0; i < rig->joints; i++)
			if (follow_starts(rig->names[i], foot) || follow_starts(rig->names[i], toe)) leg->shoe[leg->shoes++] = i;
	}
	for (int f = 0; f < count; f++) {
		bone_t world[RIG_JOINTS], out[RIG_JOINTS];
		memcpy(world, frames[f], sizeof *world * (size_t)rig->joints);
		memcpy(out, world, sizeof *world * (size_t)rig->joints);
		for (int s = 0; s < 2; s++) {
			const follow_foot_t *leg = &feet[s];
			const vec_t pivot = world[leg->hip].move;
			out[leg->hip].turn = turn_times(&leg->turn, &world[leg->hip].turn);
			out[leg->knee].turn = turn_times(&leg->turn, &world[leg->knee].turn);
			const vec_t ankle = vec_add(turn_apply(&leg->turn, vec_sub(world[leg->foot].move, pivot)), pivot);
			const vec_t bend = vec_add(turn_apply(&leg->turn, vec_sub(world[leg->knee].move, pivot)), pivot);
			const double rise = world[leg->foot].move.y - ankle.y;
			const double upper = vec_length(vec_sub(bend, pivot)), lower = vec_length(vec_sub(ankle, bend));
			const double share = upper / (upper + lower);
			out[leg->knee].move = vec_add(bend, vec(0, rise * share, 0));
			for (int k = 0; k < leg->shoes; k++) {
				const int j = leg->shoe[k];
				out[j].turn = turn_times(&leg->spin, &world[j].turn);
			}
			for (int k = 0; k < leg->shoes; k++) {
				const int j = leg->shoe[k];
				out[j].move = vec_add(vec_add(turn_apply(&leg->spin, vec_sub(world[j].move, world[leg->foot].move)), ankle), vec(0, rise, 0));
			}
		}
		memcpy(frames[f], out, sizeof *out * (size_t)rig->joints);
	}
	return true;
}

/* The stance of the drawing: `rest` in outline.py. Turns the frames, then the feet. */
static bool follow_rest(bone_t (*frames)[RIG_JOINTS], int count, const rig_t *rig, const arm_t *arm, double middle, double nose, double crown,
                        const vec_t *tips, double ankles, const double yaw[2], char error[CHARACTER_ERROR]) {
	if (!torso_stance(frames, count, rig, arm, middle, nose, crown, tips, error)) return false;
	return follow_place_feet(frames, count, rig, drawing_stance(arm->body->drawn), ankles, yaw, error);
}

static void follow_groups_clear(follow_groups_t *groups) {
	groups->count = 0;
	for (int i = 0; i < MESH_VERTICES; i++) groups->slot[i] = -1;
}

static bool follow_groups_set(follow_groups_t *groups, int vertex, const share_t *share, int count, char error[CHARACTER_ERROR]) {
	if (count < 1 || count > FOLLOW_MAX_HOLDS) return character_fail(error, FOLLOW_NO_ROOM);
	if (groups->slot[vertex] < 0) {
		if (groups->count == MESH_VERTICES) return character_fail(error, FOLLOW_NO_ROOM);
		groups->slot[vertex] = groups->count++;
	}
	follow_grip_t *grip = &groups->grip[groups->slot[vertex]];
	grip->vertex = vertex, grip->count = count;
	memcpy(grip->share, share, sizeof *share * (size_t)count);
	return true;
}

/* Weights that let shorts ending below the knee bend with the leg inside them: `_hem` in outline.py. */
static bool follow_hem(const mesh_t *mesh, const rig_t *rig, double opening, follow_groups_t *groups, char error[CHARACTER_ERROR]) {
	for (int s = 0; s < 2; s++) {
		const bool left = s == 0;
		const int thigh = follow_side_joint(rig, left, "UpLeg", error), shin = follow_side_joint(rig, left, "Leg", error);
		if (thigh < 0 || shin < 0) return false;
		if (opening > rig->bind[shin].move.y) continue;
		const list_t *knee = follow_need_side(mesh, "calfKnee", left, error);
		if (!knee) return false;
		double sum = 0;
		for (int k = 0; k < knee->count; k++) {
			double here = 0;
			const vertex_t *v = &mesh->vertex[knee->at[k]];
			for (int h = 0; h < v->holds; h++)
				if (v->hold[h].joint == shin) here += v->hold[h].weight;
			sum += here;
		}
		const double share = sum / knee->count;
		const char *names[2] = {"calfKneePair", "thighLower"};
		const double parts[2] = {share, FOLLOW_HANG * share};
		for (int p = 0; p < 2; p++) {
			const list_t *list = follow_need_side(mesh, names[p], left, error);
			if (!list) return false;
			for (int k = 0; k < list->count; k++) {
				const share_t pair[2] = {{thigh, 1 - parts[p]}, {shin, parts[p]}};
				if (!follow_groups_set(groups, list->at[k], pair, 2, error)) return false;
			}
		}
	}
	return true;
}

/* The rest pose is the A-pose: both arms turned from hanging towards raised, and down by LOWER. Every bone under an arm moves with it,
 * and the points that a bone holds keep their place in the new pose. `_rested` in outline.py. Changes the bind and the holds. */
static bool follow_rested(mesh_t *mesh, rig_t *rig, char error[CHARACTER_ERROR]) {
	const int joints = rig->joints;
	for (int s = 0; s < 2; s++) {
		const bool left = s == 0;
		const double way = left ? 1 : -1;
		const int collar = follow_side_joint(rig, left, "Shoulder", error), arm = follow_side_joint(rig, left, "Arm", error);
		if (collar < 0 || arm < 0) return false;
		const turn_t turn = turn_forward(way * FOLLOW_RAISE), swing = turn_forward(-way * FOLLOW_LOWER);
		const vec_t old = rig->bind[arm].move, joint = rig->bind[collar].move;
		const vec_t fresh = vec_add(joint, turn_apply(&turn, vec_sub(old, joint)));
		rig->bind[collar].turn = turn_times(&turn, &rig->bind[collar].turn);
		for (int i = 0; i < joints; i++) {
			int k = i;
			while (k >= 0 && k != arm) k = rig->parents[k];
			if (k != arm) continue;
			rig->bind[i].move = vec_add(fresh, turn_apply(&swing, vec_sub(rig->bind[i].move, old)));
			rig->bind[i].turn = turn_times(&swing, &rig->bind[i].turn);
		}
	}
	for (int v = 0; v < mesh->vertices; v++) {
		const vertex_t *vertex = &mesh->vertex[v];
		vec_t mean_point = vec(0, 0, 0), mean_normal = vec(0, 0, 0);
		for (int k = 0; k < vertex->holds; k++) {
			const hold_t *h = &vertex->hold[k];
			const bone_t *bone = &rig->bind[h->joint];
			const double weight = h->weight;
			const vec_t point = vec_add(turn_apply(&bone->turn, vec(h->point[0], h->point[1], h->point[2])), bone->move);
			const vec_t normal = turn_apply(&bone->turn, vec(h->normal[0], h->normal[1], h->normal[2]));
			mean_point = vec_add(mean_point, vec_scale(point, weight));
			mean_normal = vec_add(mean_normal, vec_scale(normal, weight));
		}
		const double divide = follow_max2(vec_length(mean_normal), FOLLOW_NORMAL_FLOOR);
		mean_normal = vec(mean_normal.x / divide, mean_normal.y / divide, mean_normal.z / divide);
		for (int k = 0; k < vertex->holds; k++) {
			hold_t *h = &mesh->vertex[v].hold[k];
			const bone_t *bone = &rig->bind[h->joint];
			const vec_t point = turn_back(&bone->turn, vec_sub(mean_point, bone->move));
			const vec_t normal = turn_back(&bone->turn, mean_normal);
			h->point[0] = (float)point.x, h->point[1] = (float)point.y, h->point[2] = (float)point.z;
			h->normal[0] = (float)normal.x, h->normal[1] = (float)normal.y, h->normal[2] = (float)normal.z;
		}
	}
	return true;
}

/* Gives the vertices of every group their bones: `_weighted` in outline.py. Every copy of a place gets the weights of the group. */
static void follow_weighted(mesh_t *mesh, const bone_t *bind, const follow_groups_t *groups, follow_work_t *w) {
	const int n = mesh->vertices;
	mesh_pose(mesh, bind, w->pose, w->normal);
	mesh_weld(w->pose, n, FOLLOW_WELD_DECIMALS, w->tag);
	for (int g = 0; g < groups->count; g++) {
		const follow_grip_t *grip = &groups->grip[g];
		const int place = w->tag[grip->vertex];
		for (int i = 0; i < n; i++)
			if (w->tag[i] == place) mesh_hold(mesh, i, bind, grip->share, grip->count, w->pose[i], w->normal[i]);
	}
}

static int follow_key_compare(const long long *a, const long long *b) {
	for (int k = 0; k < 3; k++)
		if (a[k] != b[k]) return a[k] < b[k] ? -1 : 1;
	return 0;
}

static int follow_key_order(const void *a, const void *b) {
	const follow_key_t *p = a, *q = b;
	const int by_key = follow_key_compare(p->key, q->key);
	return by_key ? by_key : (p->index > q->index) - (p->index < q->index);
}

/* The last station whose key is `want`, as a dict of keys keeps it: numpy's dict built from the points in order. */
static int follow_key_find(const follow_key_t *keys, int count, const long long *want) {
	int lo = 0, hi = count;
	while (lo < hi) {
		const int mid = lo + (hi - lo) / 2;
		if (follow_key_compare(keys[mid].key, want) < 0) lo = mid + 1;
		else hi = mid;
	}
	if (lo >= count || follow_key_compare(keys[lo].key, want)) return -1;
	int last = lo;
	while (last + 1 < count && !follow_key_compare(keys[last + 1].key, want)) last++;
	return keys[last].index;
}

/* Index of the station on the other side of the body, for every station, or -1: `_mirrored` in outline.py. */
static void follow_mirror(const vec_t *points, int count, int *other, follow_key_t *keys) {
	for (int i = 0; i < count; i++) {
		for (int k = 0; k < 3; k++) keys[i].key[k] = (long long)nearbyint(points[i].at[k] * FOLLOW_GRID);
		keys[i].index = i;
	}
	qsort(keys, (size_t)count, sizeof *keys, follow_key_order);
	for (int i = 0; i < count; i++) {
		const vec_t p = vec(-points[i].x, points[i].y, points[i].z);
		long long near[3];
		for (int k = 0; k < 3; k++) near[k] = (long long)nearbyint(p.at[k] * FOLLOW_GRID);
		other[i] = -1;
		for (int a = 0; a < 3 && other[i] < 0; a++)
			for (int b = 0; b < 3 && other[i] < 0; b++)
				for (int c = 0; c < 3 && other[i] < 0; c++) {
					const long long want[3] = {near[0] + a - 1, near[1] + b - 1, near[2] + c - 1};
					other[i] = follow_key_find(keys, count, want);
				}
	}
}

/* Groups of the hips: the weights of the thigh rings after they climbed. `_hips` in outline.py. Reads the pose in w->pose. */
static bool follow_hips(const mesh_t *mesh, const rig_t *rig, follow_work_t *w, char error[CHARACTER_ERROR]) {
	const int hips = follow_joint(rig, "Hips", error);
	if (hips < 0) return false;
	const list_t *seat = follow_need(mesh, "seat", error);
	if (!seat) return false;
	const double top = follow_mean(w->pose, seat, 1);
	follow_groups_clear(&w->hips);
	for (int s = 0; s < 2; s++) {
		const list_t *ring = follow_need_side(mesh, "thigh", s == 0, error);
		if (!ring) return false;
		const double low = follow_low(w->pose, ring, 1);
		for (int k = 0; k < ring->count; k++) {
			const int i = ring->at[k];
			const vertex_t *v = &mesh->vertex[i];
			share_t parts[MESH_HOLDS];
			int count = 0;
			for (int h = 0; h < v->holds; h++) {
				const int joint = v->hold[h].joint;
				int found = -1;
				for (int q = 0; q < count; q++)
					if (parts[q].joint == joint) found = q;
				if (found < 0) parts[count++] = (share_t){joint, v->hold[h].weight};
				else parts[found].weight = v->hold[h].weight;
			}
			double own = 0;
			for (int q = 0; q < count; q++)
				if (parts[q].joint == hips) {
					own = parts[q].weight;
					for (int r = q; r + 1 < count; r++) parts[r] = parts[r + 1];
					count--;
					break;
				}
			const double xs[2] = {FOLLOW_SETTLE, 1.}, ys[2] = {0., 1.};
			const double climb = drawing_interp((w->pose[i].y - low) / (top - low), xs, ys, 2);
			const double fresh = own + climb * follow_max2(0., FOLLOW_PELVIS - own);
			if (count == MESH_HOLDS) {
				if (fresh == 0.) {
					if (!follow_groups_set(&w->hips, i, parts, count, error)) return false;
					continue;
				}
				/* Reserve the pelvis share and discard the weakest remaining joint. */
				int weakest = 0;
				for (int q = 1; q < count; q++)
					if (parts[q].weight < parts[weakest].weight ||
					    (parts[q].weight == parts[weakest].weight && parts[q].joint > parts[weakest].joint))
						weakest = q;
				for (int q = weakest; q + 1 < count; q++) parts[q] = parts[q + 1];
				count--;
			}
			double rest = 0;
			for (int q = 0; q < count; q++) rest += parts[q].weight;
			share_t shares[MESH_HOLDS];
			shares[0] = (share_t){hips, fresh};
			for (int q = 0; q < count; q++) shares[q + 1] = (share_t){parts[q].joint, parts[q].weight * (1 - fresh) / rest};
			if (!follow_groups_set(&w->hips, i, shares, count + 1, error)) return false;
		}
	}
	return true;
}

/* Skin with new bind positions and smooth body normals; the weights stay: `_reshape` in outline.py. `moved` is the new place of every vertex. */
static void follow_reshape(mesh_t *mesh, const rig_t *rig, follow_work_t *w, int classes) {
	const int n = mesh->vertices;
	static const int BODY[] = {GROUP_TORSO, GROUP_TROUSERS, GROUP_SLEEVE, GROUP_ANKLE, GROUP_SHOE, GROUP_SOLE, GROUP_CUFF, GROUP_HAND};
	for (int v = 0; v < n; v++) w->changed[v] = vec_length(vec_sub(w->moved[v], w->old[v])) > FOLLOW_MOVED;
	for (int c = 0; c < classes; c++) {
		w->sum_normal[c][0] = w->sum_normal[c][1] = w->sum_normal[c][2] = 0;
		w->near[c] = false;
	}
	for (size_t g = 0; g < sizeof BODY / sizeof *BODY; g++) {
		const int group = BODY[g];
		for (int f = 0; f < mesh->faces[group]; f++) {
			const int *tri = mesh->face[group][f];
			const vec_t a = w->moved[tri[0]], b = w->moved[tri[1]], c = w->moved[tri[2]];
			const vec_t cross = vec_cross(vec_sub(b, a), vec_sub(c, a));
			bool changed = false;
			for (int k = 0; k < 3; k++) {
				const int cls = w->weld[tri[k]];
				for (int d = 0; d < 3; d++) w->sum_normal[cls][d] += cross.at[d];
				changed |= w->changed[tri[k]];
			}
			if (changed)
				for (int k = 0; k < 3; k++) w->near[w->weld[tri[k]]] = true;
		}
	}
	for (int c = 0; c < classes; c++) {
		const double length = sqrt(w->sum_normal[c][0] * w->sum_normal[c][0] + w->sum_normal[c][1] * w->sum_normal[c][1] + w->sum_normal[c][2] * w->sum_normal[c][2]);
		const double divide = follow_max2(length, FOLLOW_NORMAL_FLOOR);
		for (int d = 0; d < 3; d++) w->sum_normal[c][d] /= divide;
	}
	for (int v = 0; v < n; v++) {
		vertex_t *vertex = &mesh->vertex[v];
		const vec_t change = vec_sub(w->moved[v], w->old[v]);
		const int cls = w->weld[v];
		for (int k = 0; k < vertex->holds; k++) {
			hold_t *h = &vertex->hold[k];
			const turn_t *turn = &rig->bind[h->joint].turn;
			const vec_t moved = turn_back(turn, change);
			h->point[0] = (float)((double)h->point[0] + moved.x);
			h->point[1] = (float)((double)h->point[1] + moved.y);
			h->point[2] = (float)((double)h->point[2] + moved.z);
			if (!w->near[cls]) continue;
			const vec_t normal = turn_back(turn, vec(w->sum_normal[cls][0], w->sum_normal[cls][1], w->sum_normal[cls][2]));
			h->normal[0] = (float)normal.x, h->normal[1] = (float)normal.y, h->normal[2] = (float)normal.z;
		}
	}
}

/* The stance of the drawing and the animations with it: `stand` in outline.py. Changes the frames of every take. */
static bool follow_stand(mesh_t *mesh, rig_t *rig, const arm_t *arm, double hair, follow_work_t *w, char error[CHARACTER_ERROR]) {
	const drawing_t *drawn = arm->body->drawn;
	const double height = drawn->stature;
	const int head = follow_joint(rig, "Head", error);
	const int left_foot = follow_side_joint(rig, true, "Foot", error), right_foot = follow_side_joint(rig, false, "Foot", error);
	if (head < 0 || left_foot < 0 || right_foot < 0) return false;
	bone_t standing[RIG_JOINTS];
	memcpy(standing, rig_standing(rig), sizeof *standing * (size_t)rig->joints);
	mesh_pose(mesh, rig->bind, w->old, NULL);
	mesh_pose(mesh, standing, w->points, NULL);
	bool used[MESH_VERTICES] = {false};
	mesh_used(mesh, GROUP_HEAD, used);
	double top = -INFINITY;
	for (int i = 0; i < mesh->vertices; i++)
		if (used[i]) top = follow_max2(top, w->old[i].y - rig->bind[head].move.y);
	if (top == -INFINITY) return character_fail(error, FOLLOW_NO_HEAD);
	const double crown = height - top - hair;
	double nose = -INFINITY;
	bool found = false;
	for (int i = 0; i < mesh->vertices; i++) {
		if (!used[i]) continue;
		const double level = (w->old[i].y - rig->bind[head].move.y) + crown;
		if (level > DRAWING_HEAD_BAND_LOW * height && level < DRAWING_HEAD_BAND_HIGH * height) {
			nose = follow_max2(nose, w->old[i].z - rig->bind[head].move.z);
			found = true;
		}
	}
	if (!found) return character_fail(error, FOLLOW_NO_HEAD);
	const double ankles = (standing[left_foot].move.z + standing[right_foot].move.z) / 2;
	double yaw[2], shoes;
	if (!follow_toe_out(mesh, w->points, yaw, error) || !follow_shoes(mesh, w->points, &shoes, error)) return false;
	vec_t tips[2];
	if (drawn->spread_arms)
		for (int s = 0; s < 2; s++)
			if (!follow_tip(mesh, rig, standing, w->points, s, &tips[s], error)) return false;
	const vec_t *tip_arg = drawn->spread_arms ? tips : NULL;
	bone_t first[1][RIG_JOINTS];
	memcpy(first[0], standing, sizeof *standing * (size_t)rig->joints);
	if (!follow_rest(first, 1, rig, arm, shoes, nose, crown, tip_arg, ankles, yaw, error)) return false;
	mesh_pose(mesh, first[0], w->pose, NULL);
	double middle;
	if (!follow_shoes(mesh, w->pose, &middle, error)) return false;
	bone_t upright[1][RIG_JOINTS];
	memcpy(upright[0], standing, sizeof *standing * (size_t)rig->joints);
	if (!follow_rest(upright, 1, rig, arm, middle, nose, crown, tip_arg, ankles, yaw, error)) return false;
	const double lean = upright[0][head].move.z - standing[head].move.z;
	for (int t = 0; t < rig->takes; t++) {
		take_t *take = &rig->take[t];
		if (!strcmp(take->name, "idle")) {
			if (!follow_rest(take->pose, take->frames, rig, arm, middle, nose, crown, tip_arg, ankles, yaw, error)) return false;
			continue;
		}
		if (!follow_straighten(take->pose, take->frames, rig, lean, standing, FOLLOW_STRIDE, error)) return false;
		if (!drawn->spread_arms && !follow_spread_arms(take->pose, take->frames, rig, drawn, standing, FOLLOW_STRIDE, error)) return false;
	}
	return true;
}

static bool follow_run(mesh_t *mesh, rig_t *rig, const arm_t *arm, double hair, follow_work_t *w, char error[CHARACTER_ERROR]) {
	const drawing_t *drawn = arm->body->drawn;
	const int n = mesh->vertices, joints = rig->joints;
	if (!follow_stand(mesh, rig, arm, hair, w, error)) return false;

	/* Straight arms lie along one axis. Stations and sections of the arm are read there. */
	mesh_pose(mesh, rig->bind, w->old, NULL);
	grip_t grips[YOKE_GRIPS];
	const int held = yoke_holds(mesh, rig, w->old, drawn->spread_arms, grips, error);
	if (!held) return false;
	follow_groups_clear(&w->groups);
	for (int k = 0; k < held; k++)
		if (!follow_groups_set(&w->groups, grips[k].vertex, grips[k].share, grips[k].count, error)) return false;
	if (drawn->spec->shorts && !follow_hem(mesh, rig, drawn->hem[0], &w->groups, error)) return false;
	follow_weighted(mesh, rig->bind, &w->groups, w);
	mesh_pose(mesh, rig->bind, w->flat, NULL);
	double joint_x[3];
	const char *arm_parts[3] = {"Arm", "ForeArm", "Hand"};
	for (int k = 0; k < 3; k++) {
		const int j = follow_side_joint(rig, true, arm_parts[k], error);
		if (j < 0) return false;
		joint_x[k] = rig->bind[j].move.x;
	}
	if (!follow_rested(mesh, rig, error)) return false;

	bone_t standing[RIG_JOINTS];
	memcpy(standing, rig_standing(rig), sizeof *standing * (size_t)joints);
	mesh_pose(mesh, rig->bind, w->old, NULL);
	mesh_pose(mesh, standing, w->points, NULL);
	const int hips = follow_joint(rig, "Hips", error), left_leg = follow_side_joint(rig, true, "Leg", error);
	const int right_leg = follow_side_joint(rig, false, "Leg", error);
	if (hips < 0 || left_leg < 0 || right_leg < 0) return false;
	const vec_t centre = vec(standing[hips].move.x, 0, 0);
	const int classes = mesh_weld(w->old, n, FOLLOW_WELD_DECIMALS, w->weld);
	for (int j = 0; j < joints; j++) w->turn[j] = turn_times_back(&standing[j].turn, &rig->bind[j].turn);
	for (int v = 0; v < n; v++) {
		turn_t blend = {0};
		for (int k = 0; k < mesh->vertex[v].holds; k++) {
			const hold_t *h = &mesh->vertex[v].hold[k];
			for (int r = 0; r < 3; r++)
				for (int c = 0; c < 3; c++) blend.at[r][c] += h->weight * w->turn[h->joint].at[r][c];
		}
		w->blend[v] = blend;
	}
	follow_targets_t t = {.body = arm->body, .arm = arm, .drawn = drawn, .mesh = mesh, .points = w->centred, .out = &w->rings};
	for (int b = 0; b < 2; b++) {
		const list_t *list = follow_need_side(mesh, FOLLOW_BENDS[b], true, error);
		if (!list) return false;
		double sum = 0;
		for (int k = 0; k < list->count; k++) {
			const vertex_t *v = &mesh->vertex[list->at[k]];
			for (int h = 0; h < v->holds; h++)
				if (v->hold[h].joint == left_leg) sum += v->hold[h].weight;
		}
		t.bend[b] = sum / list->count;
	}
	t.knees[0] = standing[left_leg].move.y, t.knees[1] = standing[right_leg].move.y;
	for (int v = 0; v < n; v++) w->centred[v] = vec_sub(w->points[v], centre);
	w->rings.count = 0;
	if (!follow_targets(&t, error)) return false;

	for (int c = 0; c < classes; c++) w->shift[c] = vec(NAN, NAN, NAN);
	for (int pass = 0; pass < 2; pass++)
		for (int r = 0; r < w->rings.count; r++) {
			const follow_ring_t *ring = &w->rings.ring[r];
			if ((pass == 0) != follow_starts(ring->name, "socket")) continue;
			for (int k = 0; k < ring->list->count; k++) {
				const int v = ring->list->at[k];
				follow_set_shift(w, v, vec_sub(vec_add(ring->at[k], centre), w->points[v]));
			}
		}

	w->upper.count = 0;
	if (!torso_rings(arm->body, arm, mesh, w->centred, w->flat, &w->upper, error)) return false;
	if (!torso_sleeve(arm, mesh, w->centred, w->flat, joint_x, &w->upper, error)) return false;
	for (int k = 0; k < w->upper.count; k++) {
		const int v = w->upper.vertex[k];
		follow_set_shift(w, v, vec_sub(vec_add(w->upper.place[k], centre), w->points[v]));
	}

	/* The left half was placed. The other half is its mirror image. */
	follow_mirror(w->old, n, w->other, w->keys);
	for (int c = 0; c < classes; c++) w->placed[c] = false;
	for (int k = 0; k < w->upper.count; k++) w->placed[w->weld[w->upper.vertex[k]]] = true;
	for (int i = 0; i < n; i++) {
		const int j = w->other[i];
		if (j >= 0 && w->placed[w->weld[j]] && !w->placed[w->weld[i]]) w->shift[w->weld[i]] = vec_times(w->shift[w->weld[j]], vec(-1, 1, 1));
	}

	/* Turned-in edges have no ring of their own. They go with the closest station. */
	for (int c = 0; c < classes; c++) w->cloth[c] = w->fixed[c] = false;
	static const int CLOTH[] = {GROUP_TORSO, GROUP_TROUSERS, GROUP_ANKLE};
	for (size_t g = 0; g < sizeof CLOTH / sizeof *CLOTH; g++)
		for (int f = 0; f < mesh->faces[CLOTH[g]]; f++)
			for (int k = 0; k < 3; k++) w->cloth[w->weld[mesh->face[CLOTH[g]][f][k]]] = true;
	for (int c = 0; c < classes; c++) w->place[c] = vec(0, 0, 0);
	for (int i = 0; i < n; i++) w->place[w->weld[i]] = w->old[i];
	const list_t *chest = follow_need(mesh, "chest", error);
	if (!chest) return false;
	const double top = follow_low(w->old, chest, 1);
	for (int side = 0; side < 2; side++) {
		const list_t *ankle = follow_need_side(mesh, "ankle", side == 0, error);
		if (!ankle) return false;
		for (int k = 0; k < ankle->count; k++) w->fixed[w->weld[ankle->at[k]]] = true;
	}
	int known[MESH_VERTICES], known_count = 0;
	for (int c = 0; c < classes; c++)
		if (!isnan(w->shift[c].x)) known[known_count++] = c;
	for (int c = 0; c < classes; c++) {
		if (!(w->cloth[c] && isnan(w->shift[c].x) && w->place[c].y < top - FOLLOW_LOOSE_TOP && !w->fixed[c])) continue;
		if (!known_count) return character_fail(error, FOLLOW_NO_KNOWN);
		double gap[MESH_VERTICES];
		for (int q = 0; q < known_count; q++) gap[q] = vec_length(vec_sub(w->place[known[q]], w->place[c]));
		w->shift[c] = w->shift[known[follow_argmin(gap, known_count)]];
	}
	for (int v = 0; v < n; v++) {
		const vec_t s = w->shift[w->weld[v]];
		const vec_t safe = vec(isnan(s.x) ? 0 : s.x, isnan(s.y) ? 0 : s.y, isnan(s.z) ? 0 : s.z);
		w->moved[v] = vec_add(w->old[v], safe);
	}
	for (int v = 0; v < n; v++) w->next[v] = w->other[v] >= 0 ? vec_scale(vec_add(w->moved[v], vec_times(w->moved[w->other[v]], vec(-1, 1, 1))), .5) : w->moved[v];
	for (int v = 0; v < n; v++) w->moved[v] = w->next[v];

	follow_reshape(mesh, rig, w, classes);
	mesh_pose(mesh, rig->bind, w->pose, NULL);
	if (!follow_hips(mesh, rig, w, error)) return false;
	follow_weighted(mesh, rig->bind, &w->hips, w);
	return true;
}

static bool follow_outline(mesh_t *mesh, rig_t *rig, const arm_t *arm, double hair, char error[CHARACTER_ERROR]) {
	follow_work_t *w = calloc(1, sizeof *w);
	if (!w) return character_fail(error, FOLLOW_NO_MEMORY);
	const bool ok = follow_run(mesh, rig, arm, hair, w, error);
	free(w);
	return ok;
}
#endif
