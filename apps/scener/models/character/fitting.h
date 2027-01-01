#ifndef CHARACTER_FITTING_H
#define CHARACTER_FITTING_H
/* Measures the drawn figure and fits the base body to it: `measure` and `_apply` of fitting.py. */
#include "body.h"

#define FITTING_BASE_HAND .223          /* the base mesh has one pair of hands and shoes, whatever the height */
#define FITTING_BASE_SHOE .324
#define FITTING_BASE_REACH .210         /* from the wrist down to the fingertips of the hanging hand */
#define FITTING_BASE_UPPER .274         /* upper arm and forearm of the base mesh */
#define FITTING_BASE_FOREARM .276
#define FITTING_SHOE_LOW .150           /* a game shoe stays within these shares of the height */
#define FITTING_SHOE_HIGH .184
#define FITTING_HAND_LOW .0955          /* a hand stays within these shares of the height */
#define FITTING_HAND_HIGH .1295
#define FITTING_SHOULDER_SHARE .45      /* the shoulder swells by this share of the upper arm's change */
#define FITTING_RATIO_LOW .6            /* every ratio of the base mesh stays within these */
#define FITTING_RATIO_HIGH 1.6
#define FITTING_FOREARM_LOW .6          /* a drawn forearm against the mesh stays within these */
#define FITTING_FOREARM_HIGH 1.7
#define FITTING_UPPER_ARM_AT 1.6        /* clear of the body in most drawings */
#define FITTING_REF_SHOULDERS .376      /* references in metres for the unscaled wardrobe, with ease in loose garments */
#define FITTING_REF_PELVIS .409
#define FITTING_REF_CHEST .374
#define FITTING_REF_WAIST .36
#define FITTING_REF_RIB .29
#define FITTING_REF_THIGH .209
#define FITTING_REF_CALF_SHORTS .097
#define FITTING_REF_CALF .18
#define FITTING_LEG_JOINT .143          /* the joint centre sits above the trouser fork. Loose shorts hang lower */
#define FITTING_LEG_SHORTS .072
#define FITTING_LEG_SHOE .105           /* the shoe lifts the foot by this share of the base shoe */
#define FITTING_LEG_WHOLE .826
#define FITTING_RIB_SHARE .70           /* heights, against the stature, where the ribs and the belly are read */
#define FITTING_BELLY_SHARE .58
#define FITTING_THIGH_SHARE .32
#define FITTING_CALF_SHARE .17
#define FITTING_NECK_CLEAR .02          /* the neck is read this far above the shoes */
#define FITTING_BELLY_REST .018
#define FITTING_BELLY_MAX .068
#define FITTING_BELLY_HEIGHT 1.080      /* the bulge of the waist is centred here, and spreads over these */
#define FITTING_BELLY_SPAN .170
#define FITTING_BELLY_FRONT .030        /* and starts this far in front of the ribs, over this distance */
#define FITTING_BELLY_REACH .140
#define FITTING_CHAIN_STOPS 6           /* stations of the forearm, from the shoulder or the elbow to the wrist */
#define FITTING_FOREARM_COUNT 4         /* stations of the forearm girth, from the elbow to the wrist */
#define FITTING_INFLUENCES MESH_HOLDS   /* MAX_INFLUENCES of the rig */

static const double FITTING_FOREARM_STOPS[FITTING_FOREARM_COUNT] = {.15, .40, .65, .88};
static const double FITTING_SHOULDER_STOPS[4] = {0., .42, .72, 1.};  /* from the shoulder to the upper arm */

enum {
	FITTING_HIPS, FITTING_SPINE, FITTING_SPINE1, FITTING_SPINE2, FITTING_NECK, FITTING_HEAD, FITTING_HEAD_TOP, FITTING_CENTRES
};
enum { FITTING_UP_LEG, FITTING_LEG, FITTING_FOOT, FITTING_TOE_BASE, FITTING_TOE_END, FITTING_SHOULDER, FITTING_ARM, FITTING_FORE_ARM, FITTING_HAND, FITTING_SIDES };
static const char *const FITTING_CENTRE_NAMES[FITTING_CENTRES] = {"Hips", "Spine", "Spine1", "Spine2", "Neck", "Head", "HeadTop_End"};
static const char *const FITTING_SIDE_NAMES[FITTING_SIDES] = {"UpLeg", "Leg", "Foot", "ToeBase", "Toe_End", "Shoulder", "Arm", "ForeArm", "Hand"};
static const char FITTING_NO_JOINT[] = "The skeleton has no joint that the fit needs";
static const char FITTING_NO_SECTION[] = "The base body has no section that the fit needs";
static const char FITTING_NO_HEAD[] = "The base body has no head";
static const char FITTING_NO_CROWN[] = "The head has no crown mark in the specification";
static const char FITTING_NO_SLICE[] = "The sleeve has no cross-section where the forearm is measured";
static const char FITTING_NO_SHOES[] = "Lead shape requires ground support on its shoes";
static const char FITTING_NO_LANDMARK[] = "missing silhouette landmark";
static const char FITTING_NO_MEMORY[] = "Out of memory";

typedef struct { int centre[FITTING_CENTRES], side[2][FITTING_SIDES]; } fitting_joints_t; /* side 0 is the left */
typedef struct { int joint; double point[3], normal[3], scale[3]; } fitting_work_t;
typedef struct { int joint[FITTING_INFLUENCES]; double point[FITTING_INFLUENCES][3], weight[FITTING_INFLUENCES]; } fitting_support_t;

static double fitting_clamp(double value, double low, double high) { return value < low ? low : value > high ? high : value; }
static double fitting_ratio(double value) { return fitting_clamp(value, FITTING_RATIO_LOW, FITTING_RATIO_HIGH); }

static bool fitting_joints(const rig_t *rig, fitting_joints_t *found, char error[CHARACTER_ERROR]) {
	for (int i = 0; i < FITTING_CENTRES; i++)
		if ((found->centre[i] = rig_joint(rig, FITTING_CENTRE_NAMES[i])) < 0) return character_fail(error, FITTING_NO_JOINT);
	for (int s = 0; s < 2; s++)
		for (int i = 0; i < FITTING_SIDES; i++)
			if ((found->side[s][i] = rig_side(rig, s == 0, FITTING_SIDE_NAMES[i])) < 0) return character_fail(error, FITTING_NO_JOINT);
	return true;
}

static const list_t *fitting_section(const mesh_t *mesh, const char *name, char error[CHARACTER_ERROR]) {
	const list_t *list = mesh_section(mesh, name);
	if (!list || !list->count) character_fail(error, FITTING_NO_SECTION);
	return list && list->count ? list : NULL;
}

/* Extent of the points of a list along one axis. */
static double fitting_spread(const vec_t *points, const list_t *list, int axis) {
	double low = points[list->at[0]].at[axis], high = low;
	for (int i = 1; i < list->count; i++) {
		const double value = points[list->at[i]].at[axis];
		low = value < low ? value : low, high = value > high ? value : high;
	}
	return high - low;
}

/* The mean of the extents across and along a ring, as `np.ptp(ring[:, 1:], axis=0).mean()`. */
static double fitting_ring_girth(const vec_t *points, const list_t *list) { return (fitting_spread(points, list, 1) + fitting_spread(points, list, 2)) / 2; }

static double fitting_mean_y(const vec_t *points, const list_t *list) {
	double sum = 0;
	for (int i = 0; i < list->count; i++) sum += points[list->at[i]].y;
	return sum / list->count;
}

/* The mean of the extents along x over `count` lists. */
static double fitting_across(const vec_t *points, const list_t *const *lists, int count) {
	double sum = 0;
	for (int i = 0; i < count; i++) sum += fitting_spread(points, lists[i], 0);
	return sum / count;
}

static double fitting_hand_scale(const drawing_t *drawn, double wrist) {
	double away, low;
	drawing_fingertip(drawn, &away, &low);
	double reach = wrist - low;
	if (drawn->spread_arms) reach = hypot(reach, away - drawing_reach(drawn, wrist));
	return fitting_clamp(reach / FITTING_BASE_REACH, FITTING_HAND_LOW * drawn->stature / FITTING_BASE_HAND,
	                     FITTING_HAND_HIGH * drawn->stature / FITTING_BASE_HAND);
}

/* `_girth` of fitting.py: a smooth step between the stations, and its slope. */
static void fitting_girth(double t, int count, const double *stops, const double *values, double *girth, double *slope) {
	t = fitting_clamp(t, stops[0], stops[count - 1]);
	int i = 0;
	while (i + 2 < count && stops[i + 1] <= t) i++;
	const double a = stops[i], b = stops[i + 1], u = values[i], v = values[i + 1];
	const double s = (t - a) / (b - a);
	*girth = u + (v - u) * s * s * (3 - 2 * s);
	*slope = (v - u) * 6 * s * (1 - s) / (b - a);
}

/* `_bind_shape`: joints placed from the ground, and the scale of every bone. */
static void fitting_bind_shape(const rig_t *rig, const fitting_joints_t *found, const build_t *build, double crown, double collar, vec_t *out,
                               double (*factors)[3]) {
	const int *c = found->centre, *left = found->side[0];
	const int hips = c[FITTING_HIPS], neck = c[FITTING_NECK], head = c[FITTING_HEAD], top = c[FITTING_HEAD_TOP];
	const int n = rig->joints;
	vec_t old[RIG_JOINTS];
	for (int j = 0; j < n; j++) old[j] = out[j] = rig->bind[j].move;
	const vec_t pelvis = old[hips];
	const double thigh = old[left[FITTING_UP_LEG]].y, knee = old[left[FITTING_LEG]].y, ankle = old[left[FITTING_FOOT]].y;
	const double ankle_delta = (build->foot - 1.) * ankle;
	const double knee_delta = ankle_delta + (build->shin_length - 1.) * (knee - ankle);
	const double thigh_delta = knee_delta + (build->thigh_length - 1.) * (thigh - knee);
	const double torso_scale = 1. + (build->collar - collar - thigh_delta) / (old[neck].y - pelvis.y);
	for (int i = 0; i < FITTING_CENTRES; i++) {
		const int j = c[i];
		const double lower = old[neck].y < old[j].y ? old[neck].y : old[j].y;
		out[j].y += thigh_delta + (torso_scale - 1.) * (lower - pelvis.y);
	}
	out[head].y = build->crown - build->head * (crown - old[head].y);
	out[top] = vec_add(out[head], vec_scale(vec_sub(old[top], old[head]), build->head));

	for (int j = 0; j < n; j++) factors[j][0] = 1., factors[j][1] = torso_scale, factors[j][2] = 1.;
	factors[hips][0] = build->waist, factors[hips][2] = build->depth;
	factors[c[FITTING_SPINE]][0] = build->waist, factors[c[FITTING_SPINE]][2] = build->depth;
	factors[c[FITTING_SPINE1]][0] = build->chest, factors[c[FITTING_SPINE1]][2] = build->depth;
	factors[c[FITTING_SPINE2]][0] = build->chest, factors[c[FITTING_SPINE2]][2] = build->depth;
	factors[neck][0] = build->neck, factors[neck][1] = 1., factors[neck][2] = build->neck;
	for (int k = 0; k < 3; k++) factors[head][k] = factors[top][k] = build->head;

	const double girth = (build->forearm_girth[0] + build->forearm_girth[1] + build->forearm_girth[2] + build->forearm_girth[3]) / 4;
	for (int s = 0; s < 2; s++) {
		const int *sd = found->side[s];
		const int hip = sd[FITTING_UP_LEG], shin = sd[FITTING_LEG], foot = sd[FITTING_FOOT], toe = sd[FITTING_TOE_BASE], tip = sd[FITTING_TOE_END];
		const int legs[5] = {hip, shin, foot, toe, tip}, feet[3] = {foot, toe, tip};
		for (int k = 0; k < 5; k++) out[legs[k]].x += old[hip].x * (build->pelvis - 1.);
		out[hip].y += thigh_delta, out[shin].y += knee_delta;
		const vec_t foot_now = out[foot];
		for (int k = 0; k < 3; k++) {
			const vec_t d = vec_sub(old[feet[k]], old[foot]);
			out[feet[k]] = vec(d.x * build->foot + foot_now.x, d.y * build->foot + foot_now.y * 0. + build->foot * old[foot].y,
			                   d.z * build->foot + foot_now.z);
			factors[feet[k]][0] = build->foot * build->shoe_width, factors[feet[k]][1] = build->foot, factors[feet[k]][2] = build->foot;
		}
		factors[hip][0] = build->thigh, factors[hip][1] = build->thigh_length, factors[hip][2] = build->thigh;
		factors[shin][0] = build->calf, factors[shin][1] = build->shin_length, factors[shin][2] = build->calf;

		const int clavicle = sd[FITTING_SHOULDER], arm = sd[FITTING_ARM], elbow = sd[FITTING_FORE_ARM], hand = sd[FITTING_HAND];
		out[clavicle].x *= build->shoulders;
		const double x = old[arm].x * build->shoulders;
		const double upper = old[elbow].x - old[arm].x, fore = old[hand].x - old[elbow].x;
		out[arm].x = x;
		out[elbow].x = x + upper * build->arm_length;
		out[hand].x = x + upper * build->arm_length + fore * build->forearm_length;
		const double rise = build->arm_joint[0] - old[arm].y;
		const double ahead = out[neck].z + build->arm_joint[1] - old[arm].z;
		const int limbs[3] = {arm, elbow, hand};
		for (int k = 0; k < 3; k++) out[limbs[k]].y += rise, out[limbs[k]].z += ahead;
		out[clavicle].y += (out[neck].y - old[neck].y + rise) / 2;
		out[clavicle].z += (out[neck].z - old[neck].z + ahead) / 2;
		factors[clavicle][0] = build->shoulders, factors[clavicle][1] = 1., factors[clavicle][2] = build->chest;
		factors[arm][0] = build->arm_length, factors[arm][1] = build->upper_arm, factors[arm][2] = build->upper_arm;
		factors[elbow][0] = build->forearm_length, factors[elbow][1] = girth, factors[elbow][2] = girth;

		char prefix[RIG_NAME];
		snprintf(prefix, sizeof prefix, "%sHand", s == 0 ? "Left" : "Right");
		const vec_t hand_now = out[hand];
		for (int j = 0; j < n; j++) {
			if (strncmp(rig->names[j], prefix, strlen(prefix))) continue;
			out[j] = vec_add(hand_now, vec_scale(vec_sub(old[j], old[hand]), build->hand));
			for (int k = 0; k < 3; k++) factors[j][k] = build->hand;
		}
	}
}

/* The place and the normal of every hold in the bind pose, with the scale of its bone: the records of `_deform`. */
static bool fitting_work(const mesh_t *mesh, const rig_t *rig, double (*factors)[3], fitting_work_t **out, int *count, char error[CHARACTER_ERROR]) {
	int total = 0;
	for (int v = 0; v < mesh->vertices; v++) total += mesh->vertex[v].holds;
	fitting_work_t *work = malloc(sizeof *work * (size_t)total);
	if (!work) return character_fail(error, FITTING_NO_MEMORY);
	int r = 0;
	for (int v = 0; v < mesh->vertices; v++)
		for (int k = 0; k < mesh->vertex[v].holds; k++, r++) {
			const hold_t *h = &mesh->vertex[v].hold[k];
			const bone_t *bone = &rig->bind[h->joint];
			const vec_t p = turn_apply(&bone->turn, vec(h->point[0], h->point[1], h->point[2]));
			const vec_t n = turn_apply(&bone->turn, vec(h->normal[0], h->normal[1], h->normal[2]));
			work[r] = (fitting_work_t){h->joint, {p.x, p.y, p.z}, {n.x, n.y, n.z}, {factors[h->joint][0], factors[h->joint][1], factors[h->joint][2]}};
		}
	*out = work, *count = total;
	return true;
}

/* The girth of one arm along its bones. Each hold follows the bone that carries it, and the later station of a bone wins. */
static void fitting_arm_girth(fitting_work_t *work, int total, const rig_t *rig, const fitting_joints_t *found, int side, double (*factors)[3],
                              const double *girths) {
	const int shoulder = found->side[side][FITTING_ARM], elbow = found->side[side][FITTING_FORE_ARM], wrist = found->side[side][FITTING_HAND];
	const double upper = factors[shoulder][1], hand = factors[wrist][1];
	const double joint_size = 1. + (upper - 1.) * FITTING_SHOULDER_SHARE;
	const double forearm_first = (upper + girths[0]) / 2;
	const double forearm_stops[FITTING_CHAIN_STOPS] = {0., FITTING_FOREARM_STOPS[0], FITTING_FOREARM_STOPS[1], FITTING_FOREARM_STOPS[2],
	                                                   FITTING_FOREARM_STOPS[3], 1.};
	const double forearm_values[FITTING_CHAIN_STOPS] = {forearm_first, girths[0], girths[1], girths[2], girths[3], hand};
	const double shoulder_values[4] = {joint_size, upper, upper, forearm_first};
	const int bones[3] = {shoulder, elbow, wrist}, children[2] = {elbow, wrist};
	const double starts[2] = {rig->bind[shoulder].move.x, rig->bind[elbow].move.x};
	for (int b = 0; b < 3; b++)
		for (int k = 0; k < 2; k++) {
			const double length = rig->bind[children[k]].move.x - starts[k];
			const double *stops = k == 0 ? FITTING_SHOULDER_STOPS : forearm_stops, *values = k == 0 ? shoulder_values : forearm_values;
			const int count = k == 0 ? 4 : FITTING_CHAIN_STOPS;
			for (int r = 0; r < total; r++) {
				fitting_work_t *w = &work[r];
				if (w->joint != bones[b]) continue;
				const double progress = (w->point[0] + rig->bind[bones[b]].move.x - starts[k]) / length;
				bool inside = k == 0 ? progress < 1. : progress >= 0.;
				if (bones[b] == wrist) inside = inside && progress < 1.;
				if (!inside) continue;
				double girth, slope;
				fitting_girth(progress, count, stops, values, &girth, &slope);
				w->scale[1] = w->scale[2] = girth;
				w->normal[0] -= (w->normal[1] * w->point[1] + w->normal[2] * w->point[2]) * slope / length / girth;
			}
		}
}

static bool fitting_is_torso(const int *torso, int joint) {
	for (int i = 0; i < 4; i++)
		if (torso[i] == joint) return true;
	return false;
}

/* `_deform`: the girth of both arms, then the bulge of the waist. Writes the place and normal of every hold. */
static bool fitting_deform(mesh_t *mesh, const rig_t *rig, const fitting_joints_t *found, double (*factors)[3], double belly, const double *girths,
                           char error[CHARACTER_ERROR]) {
	fitting_work_t *work;
	int total;
	if (!fitting_work(mesh, rig, factors, &work, &total, error)) return false;
	for (int s = 0; s < 2; s++) fitting_arm_girth(work, total, rig, found, s, factors, girths);
	const int torso[4] = {found->centre[FITTING_HIPS], found->centre[FITTING_SPINE], found->centre[FITTING_SPINE1], found->centre[FITTING_SPINE2]};
	int r = 0;
	for (int v = 0; v < mesh->vertices; v++)
		for (int k = 0; k < mesh->vertex[v].holds; k++, r++) {
			const fitting_work_t *w = &work[r];
			const bone_t *bone = &rig->bind[w->joint];
			vec_t point = vec(w->point[0], w->point[1], w->point[2]), normal = vec(w->normal[0], w->normal[1], w->normal[2]);
			vec_t scale = vec(w->scale[0], w->scale[1], w->scale[2]);
			vec_t bend = vec_times(point, scale);
			if (fitting_is_torso(torso, w->joint)) {
				const vec_t body = vec_add(point, bone->move);
				const double y = (body.y - FITTING_BELLY_HEIGHT) / FITTING_BELLY_SPAN;
				const double z = (body.z + FITTING_BELLY_FRONT) / FITTING_BELLY_REACH;
				const double front = fitting_clamp(z, 0., 1.);
				const double envelope = belly * exp(-y * y);
				bend.z += envelope * (front * front) * (3. - 2. * front);
				scale.z += envelope * 6. * front * (1. - front) / FITTING_BELLY_REACH;
				normal.y += normal.z * (2. * y / FITTING_BELLY_SPAN * envelope * (front * front) * (3. - 2. * front) / scale.z);
			}
			hold_t *h = &mesh->vertex[v].hold[k];
			const vec_t place = turn_back(&bone->turn, bend);
			const vec_t direction = turn_back(&bone->turn, vec(normal.x / scale.x, normal.y / scale.y, normal.z / scale.z));
			h->point[0] = (float)place.x, h->point[1] = (float)place.y, h->point[2] = (float)place.z;
			h->normal[0] = (float)direction.x, h->normal[1] = (float)direction.y, h->normal[2] = (float)direction.z;
		}
	free(work);
	return true;
}

/* Points of every hold's vertex in the same order as `fitting_work` counts them, with the bones of each hold. */
static void fitting_support_of(const mesh_t *mesh, const int *shoes, int count, fitting_support_t *out) {
	for (int s = 0; s < count; s++) {
		const vertex_t *v = &mesh->vertex[shoes[s]];
		for (int k = 0; k < FITTING_INFLUENCES; k++) {
			const hold_t *h = &v->hold[k < v->holds ? k : 0];
			out[s].joint[k] = h->joint;
			for (int c = 0; c < 3; c++) out[s].point[k][c] = h->point[c];
			out[s].weight[k] = k < v->holds ? h->weight : 0.;
		}
	}
}

/* The lowest height of the support points in the pose `bones`: `_floor` of fitting.py. */
static double fitting_floor(const bone_t *bones, const fitting_support_t *support, int count) {
	double lowest = 0;
	for (int s = 0; s < count; s++) {
		double sum = 0;
		for (int k = 0; k < FITTING_INFLUENCES; k++) {
			const bone_t *bone = &bones[support[s].joint[k]];
			const vec_t axis = vec(bone->turn.at[1][0], bone->turn.at[1][1], bone->turn.at[1][2]);
			const vec_t p = vec(support[s].point[k][0], support[s].point[k][1], support[s].point[k][2]);
			sum += (vec_dot(axis, p) + bone->move.y) * support[s].weight[k];
		}
		if (!s || isnan(sum) || sum < lowest) lowest = sum;
	}
	return lowest;
}

/* The static offset of every joint from its parent, in the parent's bind frame: `offsets` of `_retarget`. */
static void fitting_offsets(const rig_t *rig, const vec_t *centers, vec_t *offsets) {
	vec_t delta[RIG_JOINTS];
	for (int j = 0; j < rig->joints; j++) delta[j] = vec_sub(centers[j], rig->bind[j].move);
	for (int j = 0; j < rig->joints; j++) {
		const int p = rig->parents[j];
		offsets[j] = p >= 0 ? turn_back(&rig->bind[p].turn, vec_sub(delta[j], delta[p])) : delta[j];
	}
}

/* One frame of one take, moved to the fitted bones: `_retarget` for a single frame. */
static void fitting_frame(bone_t *frame, const rig_t *rig, const vec_t *offsets, const fitting_support_t *before, const fitting_support_t *after,
                          int shoes) {
	const int n = rig->joints;
	bone_t source[RIG_JOINTS], fitted[RIG_JOINTS];
	vec_t change[RIG_JOINTS];
	memcpy(source, frame, sizeof *source * (size_t)n);
	const double lowest = fitting_floor(source, before, shoes);
	for (int j = 0; j < n; j++) {
		const int p = rig->parents[j];
		change[j] = p >= 0 ? turn_apply(&source[p].turn, offsets[j]) : offsets[j];
	}
	for (int j = 0; j < n; j++)
		if (rig->parents[j] >= 0) change[j] = vec_add(change[j], change[rig->parents[j]]);
	for (int j = 0; j < n; j++) fitted[j] = source[j], fitted[j].move = vec_add(source[j].move, change[j]);
	const double raise = lowest - fitting_floor(fitted, after, shoes);
	for (int j = 0; j < n; j++) fitted[j].move.y += raise;
	memcpy(frame, fitted, sizeof *fitted * (size_t)n);
}

/* `_apply`: fits the mesh and the skeleton to the measured build, and every take with them. Nothing changes on failure. */
static bool fitting_apply(mesh_t *mesh, rig_t *rig, const build_t *build, char error[CHARACTER_ERROR]) {
	fitting_joints_t found;
	if (!fitting_joints(rig, &found, error)) return false;
	vec_t points[MESH_VERTICES];
	mesh_pose(mesh, rig->bind, points, NULL);
	bool shoe_used[MESH_VERTICES] = {false}, head_used[MESH_VERTICES] = {false};
	mesh_used(mesh, GROUP_SHOE, shoe_used);
	mesh_used(mesh, GROUP_HEAD, head_used);
	int shoes[MESH_VERTICES], count = 0;
	for (int v = 0; v < mesh->vertices; v++)
		if (shoe_used[v]) shoes[count++] = v;
	if (!count) return character_fail(error, FITTING_NO_SHOES);
	double crown = 0;
	bool any = false;
	for (int v = 0; v < mesh->vertices; v++)
		if (head_used[v] && (!any || points[v].y > crown)) crown = points[v].y, any = true;
	if (!any) return character_fail(error, FITTING_NO_HEAD);
	const list_t *neck = fitting_section(mesh, "neckBase", error);
	if (!neck) return false;
	const double collar = fitting_mean_y(points, neck);

	vec_t centers[RIG_JOINTS];
	double factors[RIG_JOINTS][3];
	fitting_bind_shape(rig, &found, build, crown, collar, centers, factors);
	fitting_support_t *before = malloc(sizeof *before * (size_t)count), *after = malloc(sizeof *after * (size_t)count);
	if (!before || !after) {
		free(before), free(after);
		return character_fail(error, FITTING_NO_MEMORY);
	}
	fitting_support_of(mesh, shoes, count, before);
	if (!fitting_deform(mesh, rig, &found, factors, build->belly, build->forearm_girth, error)) {
		free(before), free(after);
		return false;
	}
	fitting_support_of(mesh, shoes, count, after);

	bone_t fitted[RIG_JOINTS];
	for (int j = 0; j < rig->joints; j++) fitted[j] = rig->bind[j], fitted[j].move = centers[j];
	const double lift = -fitting_floor(fitted, after, count);
	for (int j = 0; j < rig->joints; j++) fitted[j].move.y += lift;

	vec_t offsets[RIG_JOINTS];
	fitting_offsets(rig, centers, offsets);
	for (int t = 0; t < rig->takes; t++)
		for (int f = 0; f < rig->take[t].frames; f++) fitting_frame(rig->take[t].pose[f], rig, offsets, before, after, count);
	memcpy(rig->bind, fitted, sizeof *fitted * (size_t)rig->joints);
	free(before), free(after);
	return true;
}

/* Extent of the cross-section where a plane x cuts the sleeves, in y and in z. */
static bool fitting_slice(const vec_t *points, const mesh_t *mesh, double x, double spread[2], char error[CHARACTER_ERROR]) {
	const group_t groups[2] = {GROUP_SLEEVE, GROUP_CUFF};
	double low[2] = {INFINITY, INFINITY}, high[2] = {-INFINITY, -INFINITY};
	bool found = false;
	for (int g = 0; g < 2; g++)
		for (int f = 0; f < mesh->faces[groups[g]]; f++) {
			const int *face = mesh->face[groups[g]][f];
			vec_t tri[3];
			double side[3];
			for (int k = 0; k < 3; k++) tri[k] = points[face[k]], side[k] = tri[k].x - x;
			for (int e = 0; e < 3; e++) {
				const int a = e, b = (e + 1) % 3;
				if (!(side[a] * side[b] < 0)) continue;
				const double t = side[a] / (side[a] - side[b]);
				const vec_t hit = vec_add(tri[a], vec_scale(vec_sub(tri[b], tri[a]), t));
				for (int axis = 0; axis < 2; axis++) {
					const double value = hit.at[axis + 1];
					if (value < low[axis]) low[axis] = value;
					if (value > high[axis]) high[axis] = value;
				}
				found = true;
			}
		}
	if (!found) return character_fail(error, FITTING_NO_SLICE);
	spread[0] = high[0] - low[0], spread[1] = high[1] - low[1];
	return true;
}

/* `forearm_girth` of fitting.py: drawn forearm over the mesh, at the stations from the elbow to the wrist. */
static bool fitting_forearm_girth(const drawing_t *drawn, const mesh_t *mesh, const rig_t *rig, const vec_t *points, double *out,
                                  char error[CHARACTER_ERROR]) {
	const int elbow_joint = rig_side(rig, true, "ForeArm"), wrist_joint = rig_side(rig, true, "Hand");
	if (elbow_joint < 0 || wrist_joint < 0) return character_fail(error, FITTING_NO_JOINT);
	const double elbow = rig->bind[elbow_joint].move.x, wrist = rig->bind[wrist_joint].move.x;
	for (int t = 0; t < FITTING_FOREARM_COUNT; t++) {
		double spread[2];
		const double share = FITTING_FOREARM_STOPS[t];
		if (!fitting_slice(points, mesh, elbow + (wrist - elbow) * share, spread, error)) return false;
		out[t] = fitting_clamp(drawing_limb(drawn, 2 + share) / ((spread[0] + spread[1]) / 2), FITTING_FOREARM_LOW, FITTING_FOREARM_HIGH);
	}
	return true;
}

/* Python's truth of a value read from the specification. */
static bool fitting_truthy(const json_t *value) {
	if (!value) return false;
	switch (value->kind) {
	case JSON_BOOL:
	case JSON_NUMBER: return value->number != 0;
	case JSON_STRING: return value->string && value->string[0];
	case JSON_ARRAY:
	case JSON_OBJECT: return value->count > 0;
	default: return false;
	}
}

/* `_head` of fitting.py: the scale of the head, and the height of the skull top. Hair marked off by crownY is taken away. */
static bool fitting_head(const drawing_t *drawn, const mesh_t *mesh, const vec_t *points, double *head, double *crown, char error[CHARACTER_ERROR]) {
	bool used[MESH_VERTICES] = {false};
	mesh_used(mesh, GROUP_HEAD, used);
	double low = 0, high = 0;
	bool any = false;
	for (int v = 0; v < mesh->vertices; v++)
		if (used[v]) {
			const double y = points[v].y;
			if (!any || y < low) low = y;
			if (!any || y > high) high = y;
			any = true;
		}
	if (!any) return character_fail(error, FITTING_NO_HEAD);
	const double skull = high - low, size = drawing_metres(drawn, MEASURE_HEAD);
	const json_t *crown_y = json_get(json_get(drawn->spec->json, "head"), "crownY");
	double hair = 0;
	if (fitting_truthy(crown_y)) {
		const json_t *mark = json_at(crown_y, 0);
		if (!mark || mark->kind != JSON_NUMBER) return character_fail(error, FITTING_NO_CROWN);
		const double top = drawn->sheet->heads[VIEW_FRONT].top;
		hair = size * (mark->number - top) / (drawn->spec->chin_front - top);
	}
	*head = (size - hair) / skull;
	*crown = drawn->stature - hair;
	return true;
}

/* `leg_lengths` of fitting.py: the thigh and the shin, which bend at the drawn knee. */
static void fitting_leg_lengths(const drawing_t *drawn, const rig_t *rig, const fitting_joints_t *found, double leg, double foot, double *thigh,
                                double *shin) {
	if (drawn->spec->shorts) {
		*thigh = *shin = leg;
		return;
	}
	const int *left = found->side[0];
	const double hip = rig->bind[left[FITTING_UP_LEG]].move.y, knee = rig->bind[left[FITTING_LEG]].move.y, ankle = rig->bind[left[FITTING_FOOT]].move.y;
	const double whole = hip - ankle, lower = knee - ankle;
	const double mark = (drawing_height(drawn, drawn->spec->levels[LEVEL_KNEE]) - foot * ankle) / leg;
	*thigh = leg * (whole - mark) / (whole - lower);
	*shin = leg * mark / lower;
}

static double fitting_profile_mean(const drawing_t *drawn, double height) {
	double back, front;
	drawing_profile(drawn, height, &back, &front);
	return (back + front) / 2;
}

static double fitting_profile_depth(const drawing_t *drawn, double height) {
	double back, front;
	drawing_profile(drawn, height, &back, &front);
	return front - back;
}

static double fitting_leg_width(const drawing_t *drawn, double height) {
	double inner, outer;
	drawing_leg(drawn, height, &inner, &outer);
	return outer - inner;
}

/* `measure` of fitting.py: the ratios of the base mesh and the positions that the drawing gives. */
static bool fitting_measure(build_t *build, const mesh_t *mesh, const rig_t *rig, const arm_t *arm, char error[CHARACTER_ERROR]) {
	const drawing_t *drawn = arm->body->drawn;
	fitting_joints_t found;
	if (!fitting_joints(rig, &found, error)) return false;
	vec_t points[MESH_VERTICES];
	mesh_pose(mesh, rig->bind, points, NULL);
	const double height = drawn->stature, upper = drawing_limb(drawn, FITTING_UPPER_ARM_AT), joints = 2 * arm->start;
	const bool shorts = drawn->spec->shorts;
	const double hand = fitting_hand_scale(drawn, arm->stops[2]);
	const vec_t marks[3] = {arm_centre(arm, 0.), arm_centre(arm, 1.), arm_centre(arm, 2.)};
	const double arm_length = vec_length(vec_sub(marks[1], marks[0])), fore = vec_length(vec_sub(marks[2], marks[1]));
	const double collar = drawing_height(drawn, drawn->spec->levels[LEVEL_COLLAR]);
	double long_length, wide;
	drawing_shoe(drawn, &long_length, &wide);
	const double foot = fitting_clamp(long_length, FITTING_SHOE_LOW * height, FITTING_SHOE_HIGH * height) / FITTING_BASE_SHOE;
	const double rise = FITTING_LEG_JOINT + (shorts ? FITTING_LEG_SHORTS : 0.);
	const double leg = (drawing_metres(drawn, MEASURE_LEGS) + rise - FITTING_LEG_SHOE * foot) / FITTING_LEG_WHOLE;
	double thigh_length, shin_length;
	fitting_leg_lengths(drawn, rig, &found, leg, foot, &thigh_length, &shin_length);
	const double rib = fitting_profile_depth(drawn, FITTING_RIB_SHARE * height);
	const double belly = fitting_profile_depth(drawn, FITTING_BELLY_SHARE * height);
	const double thigh = fitting_leg_width(drawn, FITTING_THIGH_SHARE * height), calf = fitting_leg_width(drawn, FITTING_CALF_SHARE * height);
	double head, crown;
	if (!fitting_head(drawn, mesh, points, &head, &crown, error)) return false;

	const list_t *arm_width = fitting_section(mesh, "armWidthL", error), *neck = fitting_section(mesh, "neckBase", error);
	const list_t *sole_left = fitting_section(mesh, "shoeSoleL", error), *sole_right = fitting_section(mesh, "shoeSoleR", error);
	if (!arm_width || !neck || !sole_left || !sole_right) return false;
	const list_t *neck_list[1] = {neck}, *soles[2] = {sole_left, sole_right};
	const double neck_across = fitting_across(points, neck_list, 1), soles_across = fitting_across(points, soles, 2);
	const double ring = fitting_ring_girth(points, arm_width);

	build->height = height;
	build->crown = crown;
	build->collar = collar;
	build->shoulders = fitting_ratio(joints / FITTING_REF_SHOULDERS);
	build->pelvis = fitting_ratio(drawing_metres(drawn, MEASURE_HIPS) / FITTING_REF_PELVIS);
	build->chest = fitting_ratio(drawing_metres(drawn, MEASURE_CHEST) / FITTING_REF_CHEST);
	build->waist = fitting_ratio(drawing_metres(drawn, MEASURE_WAIST) / FITTING_REF_WAIST);
	build->depth = fitting_ratio(rib / FITTING_REF_RIB);
	build->belly = fitting_clamp(belly - rib + FITTING_BELLY_REST, 0., FITTING_BELLY_MAX);
	build->upper_arm = fitting_ratio(upper / ring);
	build->arm_length = fitting_ratio(arm_length / FITTING_BASE_UPPER);
	build->forearm_length = fitting_ratio(fore / FITTING_BASE_FOREARM);
	build->thigh = fitting_ratio(thigh / FITTING_REF_THIGH);
	build->calf = fitting_ratio(calf / (shorts ? FITTING_REF_CALF_SHORTS : FITTING_REF_CALF));
	build->thigh_length = fitting_ratio(thigh_length);
	build->shin_length = fitting_ratio(shin_length);
	build->head = fitting_ratio(head);
	build->neck = fitting_ratio(drawing_metres(drawn, MEASURE_NECK) / neck_across);
	build->shoe_width = fitting_ratio(wide / (foot * soles_across));
	build->hand = hand;
	build->foot = foot;
	build->arm_joint[0] = marks[0].y;
	const double mark = height - drawing_metres(drawn, MEASURE_HEAD) - FITTING_NECK_CLEAR;
	build->arm_joint[1] = marks[0].z - fitting_profile_mean(drawn, mark < collar ? mark : collar);
	if (!fitting_forearm_girth(drawn, mesh, rig, points, build->forearm_girth, error)) return false;

	const double *values = (const double *)build;
	for (size_t i = 0; i < sizeof *build / sizeof(double); i++)
		if (!isfinite(values[i])) return character_fail(error, FITTING_NO_LANDMARK);
	return true;
}
#endif
