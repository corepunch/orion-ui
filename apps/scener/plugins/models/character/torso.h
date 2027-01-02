#ifndef CHARACTER_TORSO_H
#define CHARACTER_TORSO_H
/* Builds chest, shoulders and arms from the cross-sections of the drawing: `_loop`, `rings`, `sleeve` and `stance` of torso.py.
 * `stance` stands the skeleton upright on the drawn middle lines, and `rings` and `sleeve` place the rings at their sections. */
#include "body.h"

#define TORSO_PI 3.14159265358979323846
#define TORSO_COLLAR 1.12           /* width of the collar against the narrowest part of the neck */
#define TORSO_INNER .84             /* base of the neck against the collar around it, where hair hides it */
#define TORSO_SWELL .7              /* how quickly the collar leaves the middle of the chest */
#define TORSO_WRIST .95             /* the ring where a bare forearm passes into the hand, against the drawn wrist */
#define TORSO_INSET .022            /* the arm begins this far inside an open sleeve, against the stature */
#define TORSO_GAP .84               /* the arm fills at most this share of the opening */
#define TORSO_DEEP .5               /* at most this share of the way from the hem to the ring of the sleeve above it */
#define TORSO_HEM .05               /* a sleeve and the arm under it are measured this far from the hem */
#define TORSO_ABOVE .02             /* a station lies above the opening when it is this far above its stop */
#define TORSO_CHIN .012             /* the beard hangs in front of the neck, this far below the chin, against the stature */
#define TORSO_NECK_RISE .012        /* the base of the neck lies this far above the collar */
#define TORSO_NECK_CLEAR .02        /* the neck's height is read this far below the top of the head */
#define TORSO_ARM_COUNT 5

static const char *const TORSO_ARM[TORSO_ARM_COUNT] = {"forearmPair", "forearm", "forearmLower", "forearmHem", "forearmCuff"};
static const double TORSO_STATIONS[3] = {0., 1., 2.};
static const char TORSO_NO_JOINT[] = "The skeleton has no joint that the stance needs";
static const char TORSO_NO_SECTION[] = "The base body has no section that the trunk needs";
static const char TORSO_NO_KIND[] = "The sleeve has no kind in the specification";
static const char TORSO_NO_ABOVE[] = "The sleeve has no station above its opening";
static const char TORSO_NO_FRAME[] = "The stance needs a take with frames";
static const char TORSO_NO_FINGER[] = "The stance has no finger to aim at";
static const char TORSO_NO_ROOM[] = "The trunk has too many loops";
static const char TORSO_NO_COLLAR[] = "The collar has a station that the rings do not place";

/* The bones of one take while it is stood up, and the places of the joints as they are turned. */
typedef struct {
	int n;
	const int *parents;
	bool leg[RIG_JOINTS], spine[RIG_JOINTS];
	turn_t turn[RIG_JOINTS];
	vec_t spot[RIG_JOINTS], local[RIG_JOINTS];
} torso_pose_t;

/* Sets the place of a vertex, or appends it: a dict of places in Python. */
static bool torso_place(places_t *out, int vertex, vec_t point, char error[CHARACTER_ERROR]) {
	for (int i = 0; i < out->count; i++)
		if (out->vertex[i] == vertex) {
			out->place[i] = point;
			return true;
		}
	if (out->count == 256) return character_fail(error, TORSO_NO_ROOM);
	out->vertex[out->count] = vertex;
	out->place[out->count++] = point;
	return true;
}

static int torso_find(const places_t *out, int vertex) {
	for (int i = 0; i < out->count; i++)
		if (out->vertex[i] == vertex) return i;
	return -1;
}

static const list_t *torso_section(const mesh_t *mesh, const char *name, char error[CHARACTER_ERROR]) {
	const list_t *list = mesh_section(mesh, name);
	if (!list || !list->count) {
		character_fail(error, TORSO_NO_SECTION);
		return NULL;
	}
	return list;
}

static const list_t *torso_side_section(const mesh_t *mesh, const char *name, bool left, char error[CHARACTER_ERROR]) {
	const list_t *list = mesh_side(mesh, name, left);
	if (!list || !list->count) {
		character_fail(error, TORSO_NO_SECTION);
		return NULL;
	}
	return list;
}

static double torso_mean_x(const vec_t *points, const list_t *list) {
	double sum = 0;
	for (int i = 0; i < list->count; i++) sum += points[list->at[i]].x;
	return sum / list->count;
}

static double torso_mean_y(const vec_t *points, const list_t *list) {
	double sum = 0;
	for (int i = 0; i < list->count; i++) sum += points[list->at[i]].y;
	return sum / list->count;
}

/* `middle` of rings and sleeve: the depth of the middle between the two soles. */
static bool torso_middle(const mesh_t *mesh, const vec_t *points, double *middle, char error[CHARACTER_ERROR]) {
	double pair[2];
	for (int s = 0; s < 2; s++) {
		const list_t *sole = torso_side_section(mesh, "shoeSole", s == 0, error);
		if (!sole) return false;
		double low = points[sole->at[0]].z, high = low;
		for (int i = 1; i < sole->count; i++) {
			const double z = points[sole->at[i]].z;
			low = z < low ? z : low, high = z > high ? z : high;
		}
		pair[s] = low + high;
	}
	*middle = (pair[0] + pair[1]) / 2 / 2;
	return true;
}

/* Angle of one station of a neck ring. Zero is the chest, a quarter turn the ridge. */
static double torso_loop(int i, int count, int ridge) {
	const double share = i <= ridge ? (double)i / ridge : 1 + (double)(i - ridge) / (count - 1 - ridge);
	return share * TORSO_PI / 2;
}

/* Back edge at the height, and front edge at the height or at the chin, whichever is lower. The beard hangs in front of the neck. */
static void torso_edges(const drawing_t *drawn, double chin, double y, double *back, double *front) {
	double ignored;
	drawing_profile(drawn, y, back, &ignored);
	const double limit = chin - TORSO_CHIN * drawn->stature;
	drawing_profile(drawn, limit < y ? limit : y, &ignored, front);
}

/* `rings` of torso.py: the standing positions of the collar, the neck and the loops of the trunk. Appends to `out`. */
static bool torso_rings(const trunk_t *body, const arm_t *arm, const mesh_t *mesh, const vec_t *points, const vec_t *flat, places_t *out,
                        char error[CHARACTER_ERROR]) {
	const drawing_t *drawn = body->drawn;
	double middle;
	if (!torso_middle(mesh, points, &middle, error)) return false;
	double neck = trunk_outer(body, drawing_height(drawn, drawn->neck_row));
	const bool stated = trunk_moved_front(body, FRONT_NECK);
	const double high = trunk_ridge(body, neck * TORSO_COLLAR);
	if (stated) {
		const double limit = drawing_metres(drawn, MEASURE_NECK) / 2;
		neck = limit < neck ? limit : neck;
	}
	const double chin = drawn->stature - drawing_metres(drawn, MEASURE_HEAD);
	const list_t *collar_list = torso_section(mesh, "collarStand", error);
	if (!collar_list) return false;
	int stand[MESH_LIST];
	const int stand_count = yoke_half(flat, collar_list, stand, error);
	if (!stand_count) return false;
	double back, front;
	torso_edges(drawn, chin, torso_mean_y(points, collar_list), &back, &front);
	const double root = (back + front) / 2;

	places_t own = {0}, extra = {0};
	vec_t collar[MESH_LIST];
	for (int section = 0; section < 2; section++) {
		const list_t *list = torso_section(mesh, section == 0 ? "neckBase" : "collarStand", error);
		if (!list) return false;
		int ring[MESH_LIST];
		const int n = yoke_half(flat, list, ring, error);
		if (!n) return false;
		const double ends[2] = {points[ring[0]].y, points[ring[n - 1]].y};
		const double x = neck * TORSO_COLLAR;
		double swell = TORSO_SWELL;
		vec_t top = vec(x, high, root);
		if (section == 0) {
			const double mean_ends = (ends[0] + ends[1]) / 2, below = top.y + TORSO_NECK_RISE;
			const double y = below > mean_ends ? below : mean_ends;
			const double wide = trunk_half(body, y);
			double edge_back, edge_front;
			torso_edges(drawn, chin, y, &edge_back, &edge_front);
			top = vec(stated && TORSO_INNER * x < wide ? TORSO_INNER * x : wide, y, (edge_back + edge_front) / 2);
			swell = 1.;
		}
		for (int i = 0; i < n; i++) {
			const double a = torso_loop(i, n, n / 2);
			const int k = a > TORSO_PI / 2;
			const double c = fabs(cos(a));
			double edge_back, edge_front;
			torso_edges(drawn, chin, ends[k], &edge_back, &edge_front);
			const double z = k ? edge_back : edge_front;
			const vec_t p = vec(top.x * sin(a), top.y - (top.y - ends[k]) * c, top.z + (z - top.z) * pow(c, swell));
			if (!torso_place(&own, ring[i], p, error)) return false;
		}
	}
	for (int i = 0; i < stand_count; i++) {
		const int at = torso_find(&own, stand[i]);
		if (at < 0) return character_fail(error, TORSO_NO_COLLAR);
		collar[i] = own.place[at];
	}
	for (int i = 0; i < own.count; i++) own.place[i].z += middle;
	if (!yoke_rings(body, arm, mesh, flat, collar, stand_count, middle, &extra, error)) return false;
	for (int i = 0; i < own.count; i++)
		if (!torso_place(out, own.vertex[i], own.place[i], error)) return false;
	for (int i = 0; i < extra.count; i++)
		if (!torso_place(out, extra.vertex[i], extra.place[i], error)) return false;
	return true;
}

/* A section of the left arm at its mean station between the shoulder, elbow and wrist in `joints`. */
static bool torso_station(const mesh_t *mesh, const char *name, const vec_t *flat, const double joints[3], double *station, char error[CHARACTER_ERROR]) {
	const list_t *list = torso_side_section(mesh, name, true, error);
	if (!list) return false;
	*station = drawing_interp(torso_mean_x(flat, list), joints, TORSO_STATIONS, 3);
	return true;
}

/* The kind of the sleeve in the specification. */
static const char *torso_kind(const drawing_t *drawn) {
	const json_t *kind = json_get(json_get(json_get(drawn->spec->json, "garment"), "sleeve"), "kind");
	return kind && kind->kind == JSON_STRING ? kind->string : NULL;
}

/* The section of the arm where a sleeve of this kind ends, and the one the arm comes out of. NULL for the kinds without an opening. */
static void torso_opening(const char *kind, const char **hem, const char **inner) {
	*hem = *inner = NULL;
	if (!strcmp(kind, "short")) *hem = "forearmPair", *inner = "forearm";
	else if (!strcmp(kind, "rolled")) *hem = "forearmLower", *inner = "forearmHem";
}

/* `sleeve` of torso.py: the standing positions of the rings of the left arm. `joints` gives shoulder, elbow and wrist in `flat`. */
static bool torso_sleeve(const arm_t *arm, const mesh_t *mesh, const vec_t *points, const vec_t *flat, const double joints[3], places_t *out,
                         char error[CHARACTER_ERROR]) {
	const drawing_t *drawn = arm->body->drawn;
	const char *kind = torso_kind(drawn);
	if (!kind) return character_fail(error, TORSO_NO_KIND);
	double middle;
	if (!torso_middle(mesh, points, &middle, error)) return false;
	const double end = drawing_sleeve_end(drawn);
	const char *hem, *inner;
	torso_opening(kind, &hem, &inner);
	const bool full = !strcmp(kind, "full") || !strcmp(kind, "tailored");
	for (int s = 0; s < TORSO_ARM_COUNT + (full ? 0 : 1); s++) {
		const char *section = s < TORSO_ARM_COUNT ? TORSO_ARM[s] : "wrist";
		const list_t *ring = mesh_side(mesh, section, true);
		if (!ring) continue;
		const double mean_x = torso_mean_x(flat, ring);
		double read = drawing_interp(mean_x, joints, TORSO_STATIONS, 3), at = read;
		if (!strcmp(kind, "short") && (!strcmp(section, "forearmPair") || !strcmp(section, "forearm"))) {
			const double bare = end + 2 * TORSO_HEM;
			read = !strcmp(section, "forearmPair") ? end - TORSO_HEM : (1. > bare ? 1. : bare);
		}
		double stop = 0;
		const bool opened = inner && !strcmp(section, inner);
		if (opened) {
			if (!torso_station(mesh, hem, flat, joints, &stop, error)) return false;
			bool found = false;
			double above = 0;
			const char *lifted[3] = {"armWidth", "forearmPair", "forearm"};
			for (int k = 0; k < 3; k++) {
				if (!mesh_side(mesh, lifted[k], true)) continue;
				double level;
				if (!torso_station(mesh, lifted[k], flat, joints, &level, error)) return false;
				if (level < stop - TORSO_ABOVE && (!found || level > above)) above = level, found = true;
			}
			if (!found) return character_fail(error, TORSO_NO_ABOVE);
			const double long_arm = vec_length(vec_sub(arm_centre(arm, 1.), arm_centre(arm, 0.)));
			const double reach = TORSO_DEEP * (stop - above), inset = TORSO_INSET * drawn->stature / long_arm;
			read = stop > read ? stop : read;
			at = stop - (reach < inset ? reach : inset);
		}
		section_t sec = arm_section(arm, at, read);
		if (opened) {
			const section_t other = arm_section(arm, stop, !strcmp(kind, "short") ? end - TORSO_HEM : stop);
			sec.wide = TORSO_GAP * other.wide < sec.wide ? TORSO_GAP * other.wide : sec.wide;
			sec.deep = TORSO_GAP * other.deep < sec.deep ? TORSO_GAP * other.deep : sec.deep;
		}
		if (!strcmp(section, "wrist")) {
			const double beyond = (mean_x - joints[2]) / (joints[2] - joints[1]);
			const double ahead = 0. > beyond ? 0. : beyond;
			sec.centre = vec_add(sec.centre, vec_scale(vec_sub(arm_centre(arm, 2.), arm_centre(arm, 1.)), ahead));
			sec.wide *= TORSO_WRIST, sec.deep *= TORSO_WRIST;
		}
		double low[2] = {flat[ring->at[0]].y, flat[ring->at[0]].z}, high[2] = {low[0], low[1]};
		for (int i = 1; i < ring->count; i++)
			for (int axis = 0; axis < 2; axis++) {
				const double value = flat[ring->at[i]].at[axis + 1];
				low[axis] = value < low[axis] ? value : low[axis], high[axis] = value > high[axis] ? value : high[axis];
			}
		for (int i = 0; i < ring->count; i++) {
			const vec_t q = flat[ring->at[i]];
			const double a = (q.y - (low[0] + high[0]) / 2) / ((high[0] - low[0]) / 2);
			const double b = (q.z - (low[1] + high[1]) / 2) / ((high[1] - low[1]) / 2);
			vec_t p = vec_add(sec.centre, vec(sec.outward.x * a * sec.wide, sec.outward.y * a * sec.wide, sec.outward.z * a * sec.wide));
			p.z += b * sec.deep;
			p.z += middle;
			if (!torso_place(out, ring->at[i], p, error)) return false;
		}
	}
	return true;
}

/* Every point of the take that hangs from `root` follows the bone it hangs from. */
static void torso_follow(torso_pose_t *pose, int root) {
	for (int i = 0; i < pose->n; i++) {
		int q = i;
		while (q >= 0 && q != root) q = pose->parents[q];
		if (q == root && i != root) {
			const int p = pose->parents[i];
			pose->spot[i] = vec_add(pose->spot[p], turn_apply(&pose->turn[p], pose->local[i]));
		}
	}
}

/* Every joint below `root` takes the rotation, except the legs. The places then follow. */
static void torso_tree(torso_pose_t *pose, int root, const turn_t *rotation) {
	for (int i = 0; i < pose->n; i++) {
		int q = i;
		while (q >= 0 && q != root) q = pose->parents[q];
		if (q == root && !pose->leg[i]) pose->turn[i] = turn_times(rotation, &pose->turn[i]);
	}
	torso_follow(pose, root);
}

/* Turns the spine at `joint` until `end` lies at depth z. The head stays level. */
static void torso_lean(torso_pose_t *pose, int joint, int end, double z) {
	const vec_t a = vec_sub(pose->spot[end], pose->spot[joint]);
	const double size = hypot(a.y, a.z), limit = .6 * size, lower = z - pose->spot[joint].z;
	const double depth = lower < -limit ? -limit : lower > limit ? limit : lower;
	const turn_t rotation = turn_aim(vec(0, a.y, a.z), vec(0, sqrt(size * size - depth * depth), depth));
	for (int i = 0; i < pose->n; i++)
		if ((pose->spine[i] && i >= joint) || i == joint) pose->turn[i] = turn_times(&rotation, &pose->turn[i]);
	torso_follow(pose, joint);
}

/* A joint of the arm at a station, as `arm.centre(t) * [way, 1, 1] + [centre, 0, middle]`. */
static vec_t torso_arm_place(const arm_t *arm, double station, double way, double centre, double middle) {
	const vec_t c = arm_centre(arm, station);
	return vec(c.x * way + centre, c.y, c.z + middle);
}

/* `stance` of torso.py: turns a take so that it starts upright on the drawn middle lines. Changes the frames of that take. */
static bool torso_stance(bone_t (*frames)[RIG_JOINTS], int count, const rig_t *rig, const arm_t *arm, double middle, double nose, double crown,
                         const vec_t *tips, char error[CHARACTER_ERROR]) {
	if (count < 1) return character_fail(error, TORSO_NO_FRAME);
	const drawing_t *drawn = arm->body->drawn;
	const int n = rig->joints, *parents = rig->parents;
	const int spine = rig_joint(rig, "Spine"), neck = rig_joint(rig, "Neck"), head = rig_joint(rig, "Head");
	if (spine < 0 || neck < 0 || head < 0) return character_fail(error, TORSO_NO_JOINT);
	int chain[2][3];
	const char *parts[3] = {"Arm", "ForeArm", "Hand"};
	for (int s = 0; s < 2; s++)
		for (int k = 0; k < 3; k++)
			if ((chain[s][k] = rig_side(rig, s == 0, parts[k])) < 0) return character_fail(error, TORSO_NO_JOINT);

	bone_t first[RIG_JOINTS];
	memcpy(first, frames[0], sizeof *first * (size_t)n);
	torso_pose_t pose = {.n = n, .parents = parents};
	for (int i = 0; i < n; i++) {
		pose.turn[i] = rig->bind[i].turn;
		pose.spot[i] = first[i].move;
		pose.spine[i] = !strncmp(rig->names[i], "Spine", 5);
		pose.leg[i] = strstr(rig->names[i], "UpLeg") || strstr(rig->names[i], "Leg") || strstr(rig->names[i], "Foot") || strstr(rig->names[i], "Toe");
		pose.local[i] = vec(0, 0, 0);
		if (parents[i] >= 0) pose.local[i] = turn_back(&first[parents[i]].turn, vec_sub(first[i].move, first[parents[i]].move));
		if (pose.leg[i]) pose.turn[i] = first[i].turn;
	}
	double back, front;
	drawing_profile(drawn, first[0].move.y, &back, &front);
	pose.spot[0].z = middle + (back + front) / 2;
	torso_follow(&pose, 0);

	const double collar = pose.spot[neck].y, lower = drawn->stature - drawing_metres(drawn, MEASURE_HEAD) - TORSO_NECK_CLEAR;
	drawing_profile(drawn, lower < collar ? lower : collar, &back, &front);
	torso_lean(&pose, spine, neck, middle + (back + front) / 2);
	torso_lean(&pose, neck, head, middle + drawing_nose(drawn) - nose);
	pose.spot[head].y = crown;
	pose.spot[head].z = middle + drawing_nose(drawn) - nose;
	torso_follow(&pose, head);

	const double centre = pose.spot[0].x;
	for (int s = 0; s < 2; s++) {
		const double way = s == 0 ? 1. : -1.;
		const int *joints = chain[s];
		pose.spot[joints[0]] = torso_arm_place(arm, 0., way, centre, middle);
		int fingers[RIG_JOINTS], finger_count = 0;
		char prefix[RIG_NAME];
		snprintf(prefix, sizeof prefix, "%sHand", s == 0 ? "Left" : "Right");
		for (int i = 0; i < n; i++)
			if (!strncmp(rig->names[i], prefix, strlen(prefix)) && i != joints[2]) fingers[finger_count++] = i;
		const turn_t hanging = turn_times_back(&pose.turn[joints[1]], &first[joints[1]].turn);
		pose.turn[joints[2]] = turn_times(&hanging, &first[joints[2]].turn);
		for (int f = 0; f < finger_count; f++) pose.turn[fingers[f]] = turn_times(&hanging, &first[fingers[f]].turn);
		for (int k = 0; k < 2; k++) {
			const int joint = joints[k];
			torso_follow(&pose, joint);
			const vec_t target = torso_arm_place(arm, k + 1., way, centre, middle);
			const turn_t rotation = turn_aim(vec_sub(pose.spot[joints[k + 1]], pose.spot[joint]), vec_sub(target, pose.spot[joint]));
			torso_tree(&pose, joint, &rotation);
		}
		if (!finger_count) return character_fail(error, TORSO_NO_FINGER);
		int far = fingers[0];
		for (int f = 1; f < finger_count; f++)
			if (pose.spot[fingers[f]].y < pose.spot[far].y) far = fingers[f];
		double away, low_tip;
		drawing_fingertip(drawn, &away, &low_tip);
		vec_t aim = vec(centre + way * away, low_tip, pose.spot[far].z);
		vec_t direction = vec_sub(pose.spot[far], pose.spot[joints[2]]);
		if (tips) {
			direction = turn_apply(&pose.turn[joints[2]], tips[s]);
			aim.z = pose.spot[joints[2]].z;
		}
		const turn_t rotation = turn_aim(direction, vec_sub(aim, pose.spot[joints[2]]));
		torso_tree(&pose, joints[2], &rotation);
	}

	turn_t shift[RIG_JOINTS];
	bool placed[RIG_JOINTS] = {false};
	placed[chain[0][0]] = placed[chain[1][0]] = placed[head] = true;
	vec_t rest[RIG_JOINTS];
	for (int j = 0; j < n; j++) shift[j] = turn_times_back(&pose.turn[j], &first[j].turn);
	for (int i = 0; i < n; i++)
		if (placed[i] && parents[i] >= 0) rest[i] = turn_back(&pose.turn[parents[i]], vec_sub(pose.spot[i], pose.spot[parents[i]]));

	for (int f = 0; f < count; f++) {
		bone_t world[RIG_JOINTS], out[RIG_JOINTS];
		memcpy(world, frames[f], sizeof *world * (size_t)n);
		for (int j = 0; j < n; j++) out[j].turn = turn_times(&shift[j], &world[j].turn);
		out[0].move = vec_sub(vec_add(world[0].move, pose.spot[0]), first[0].move);
		for (int i = 0; i < n; i++) {
			const int p = parents[i];
			if (p < 0) continue;
			const vec_t step = placed[i] ? rest[i] : turn_back(&world[p].turn, vec_sub(world[i].move, world[p].move));
			out[i].move = vec_add(out[p].move, turn_apply(&out[p].turn, step));
		}
		memcpy(frames[f], out, sizeof *out * (size_t)n);
	}
	return true;
}
#endif
