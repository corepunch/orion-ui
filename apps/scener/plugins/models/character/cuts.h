#ifndef CHARACTER_CUTS_H
#define CHARACTER_CUTS_H
/* Fits the garment sections to the bare body before the pixels are laid out. Needs mesh.h and drawing.h before it. */
#include "body.h"

/* Stations of the arm where its rings lie: 0 is the shoulder, 1 the elbow and 2 the wrist. The first ring of every arm lies
 * where the deltoid ends on the biceps, and the slanted section from there to the middle of the chest keeps it round. */
#define CUTS_DELTOID .34
#define CUTS_UPPER_ARM .55
#define CUTS_ROLLED_FOREARM 1.05
#define CUTS_ROOM .1  /* a very short sleeve still ends this far below the ring of the deltoid, in stations */
#define CUTS_LEAD .15 /* the ring above the hem of a rolled sleeve stays this far from it */
#define CUTS_UNDER .008 /* metres the arm shows below the hem of a short sleeve */
/* Rows of the 512-pixel master where the sleeve sections are drawn: the shoulder and the wrist of the arm, the cuff and the bare hem. */
#define CUTS_ROW_SHOULDER 286.
#define CUTS_ROW_WRIST 464.
#define CUTS_ROW_CUFF 486.
#define CUTS_ROW_BARE 505.
#define CUTS_ROW_MASTER 512.
#define CUTS_NO_ROW NAN
static const double CUTS_SLEEVE_SCALE[3] = {.1, 1, 1};
static const double CUTS_UNSCALED[3] = {1, 1, 1};

typedef struct { const char *section; double station; } cuts_ring_t;
typedef struct { const char *kind; const cuts_ring_t *rings; int count; } cuts_kind_t;
static const cuts_ring_t CUTS_BARE[] = {{"armWidth", CUTS_DELTOID}, {"forearmPair", .68}, {"forearm", .88}, {"forearmLower", 1.2}, {"forearmHem", 1.62}};
static const cuts_ring_t CUTS_SHORT[] = {{"armWidth", CUTS_DELTOID}, {"forearmLower", 1.2}, {"forearmHem", 1.62}};
static const cuts_ring_t CUTS_ROLLED[] = {{"armWidth", CUTS_DELTOID}, {"forearmPair", CUTS_UPPER_ARM}, {"forearm", CUTS_ROLLED_FOREARM}};
static const cuts_ring_t CUTS_FULL[] = {{"armWidth", CUTS_DELTOID}, {"forearmPair", CUTS_UPPER_ARM}, {"forearm", 1.06}, {"forearmLower", 1.48}};
static const cuts_kind_t CUTS_KINDS[] = {
	{"bare", CUTS_BARE, 5}, {"short", CUTS_SHORT, 3}, {"rolled", CUTS_ROLLED, 3}, {"full", CUTS_FULL, 4}, {"tailored", CUTS_FULL, 4}};

typedef struct { int axis; double at; } cuts_pin_t; /* axis -1: no position */
static const cuts_pin_t CUTS_FREE = {-1, 0};
typedef struct { bool set; int count; share_t share[MESH_HOLDS]; } cuts_group_t;
typedef struct {
	mesh_t *mesh;
	const rig_t *rig;
	int count;                 /* body vertices: every vertex but the two eyelid creases, which come last */
	vec_t original[MESH_VERTICES], points[MESH_VERTICES];
	int weld[MESH_VERTICES];   /* of the original places */
	cuts_group_t group[MESH_VERTICES];
	bool sleeve[MESH_VERTICES]; /* vertices of the sleeves and cuffs */
	double *rows;              /* receives the master row of the moved sleeve vertices, or NULL */
} cuts_t;

static bool cuts_number(const json_t *object, const char *key, double *out, char error[CHARACTER_ERROR]) {
	const json_t *value = json_get(object, key);
	if (!value || value->kind != JSON_NUMBER) return character_fail(error, "The garment needs a number that is missing");
	*out = value->number;
	return true;
}

static bool cuts_vec3(const json_t *array, double out[3], char error[CHARACTER_ERROR]) {
	if (!array || array->kind != JSON_ARRAY || array->count != 3) return character_fail(error, "A garment scale must hold three numbers");
	for (int k = 0; k < 3; k++) {
		const json_t *value = json_at(array, k);
		if (!value || value->kind != JSON_NUMBER) return character_fail(error, "A garment scale must hold three numbers");
		out[k] = value->number;
	}
	return true;
}

static const cuts_kind_t *cuts_find_kind(const char *name) {
	for (size_t k = 0; k < sizeof CUTS_KINDS / sizeof *CUTS_KINDS; k++)
		if (!strcmp(CUTS_KINDS[k].kind, name)) return &CUTS_KINDS[k];
	return NULL;
}

static bool cuts_side_joint(const cuts_t *cut, bool left, const char *part, int *joint, char error[CHARACTER_ERROR]) {
	*joint = rig_side(cut->rig, left, part);
	return *joint >= 0 || character_fail(error, "The skeleton has no joint that the garment needs");
}

/* The distance of a joint from the middle line, in metres at rest. */
static bool cuts_reach(const cuts_t *cut, bool left, const char *part, double *reach, char error[CHARACTER_ERROR]) {
	int joint;
	if (!cuts_side_joint(cut, left, part, &joint, error)) return false;
	*reach = fabs(cut->rig->bind[joint].move.x);
	return true;
}

static vec_t cuts_centre(const cuts_t *cut, const list_t *ring) {
	vec_t sum = vec(0, 0, 0);
	for (int k = 0; k < ring->count; k++) sum = vec_add(sum, cut->original[ring->at[k]]);
	return vec(sum.x / ring->count, sum.y / ring->count, sum.z / ring->count);
}

/* Scales every vertex that shares a place with the section about its centre, then moves it along one axis. `shares` replace its bones. */
static void cuts_shape(cuts_t *cut, const list_t *ring, const double scale[3], cuts_pin_t pin, const share_t *shares, int count, double row) {
	bool wanted[MESH_VERTICES] = {false};
	for (int k = 0; k < ring->count; k++) wanted[cut->weld[ring->at[k]]] = true;
	const vec_t origin = cuts_centre(cut, ring), factor = vec(scale[0], scale[1], scale[2]);
	for (int i = 0; i < cut->count; i++) {
		if (!wanted[cut->weld[i]]) continue;
		vec_t point = vec_add(origin, vec_times(vec_sub(cut->original[i], origin), factor));
		if (pin.axis >= 0) point.at[pin.axis] += pin.at - origin.at[pin.axis];
		cut->points[i] = point;
		/* The atlas stores rows as float32, so the master row is rounded the same way before it is scaled back. */
		if (cut->rows && !isnan(row) && cut->sleeve[i]) cut->rows[i] = (double)(float)(row / CUTS_ROW_MASTER) * CUTS_ROW_MASTER;
		if (!shares) continue;
		cut->group[i] = (cuts_group_t){.set = true, .count = count};
		memcpy(cut->group[i].share, shares, sizeof *shares * (size_t)count);
	}
}

/* A section of one side, or of the middle when `side` is 0. */
static bool cuts_part(cuts_t *cut, const char *section, char side, const double scale[3], cuts_pin_t pin, const share_t *shares, int count,
                      double row, char error[CHARACTER_ERROR]) {
	const list_t *ring = side ? mesh_side(cut->mesh, section, side == 'L') : mesh_section(cut->mesh, section);
	if (!ring) return character_fail(error, "The body has no section that the garment needs");
	cuts_shape(cut, ring, scale, pin, shares, count, row);
	return true;
}

/* A ring of the arm at station t. Its bones follow the arm, forearm and hand by how far the station lies along them. */
static bool cuts_ring(cuts_t *cut, const char *section, bool left, double t, const double scale[3], char error[CHARACTER_ERROR]) {
	static const double STATIONS[3] = {0, 1, 2};
	static const char *const PARTS[3] = {"Arm", "ForeArm", "Hand"};
	double reach[3], away, bend, twist, weight[3], row;
	share_t shares[3];
	int count = 0;
	for (int k = 0; k < 3; k++)
		if (!cuts_reach(cut, left, PARTS[k], &reach[k], error)) return false;
	away = drawing_interp(t, STATIONS, reach, 3);
	bend = (t - .75) / .5, bend = bend < 0 ? 0 : bend > 1 ? 1 : bend;
	twist = (t - 1.6) / .8, twist = twist < 0 ? 0 : twist > 1 ? 1 : twist;
	weight[0] = 1 - bend, weight[1] = bend * (1 - twist), weight[2] = bend * twist;
	for (int k = 0; k < 3; k++) {
		if (!(weight[k] > 0)) continue;
		if (!cuts_side_joint(cut, left, PARTS[k], &shares[count].joint, error)) return false;
		shares[count++].weight = weight[k];
	}
	row = CUTS_ROW_SHOULDER + (CUTS_ROW_WRIST - CUTS_ROW_SHOULDER) * t / 2;
	return cuts_part(cut, section, left ? 'L' : 'R', scale, (cuts_pin_t){0, (left ? 1 : -1) * away}, shares, count, row, error);
}

/* A short sleeve: the ring of the hem, and the bare arm that comes out of it. */
static bool cuts_short(cuts_t *cut, bool left, double hem, char error[CHARACTER_ERROR]) {
	double shoulder, elbow, room, edge;
	if (!cuts_reach(cut, left, "Arm", &shoulder, error) || !cuts_reach(cut, left, "ForeArm", &elbow, error)) return false;
	room = CUTS_DELTOID + CUTS_ROOM;
	edge = shoulder + (room > hem ? room : hem) * (elbow - shoulder);
	if (!cuts_ring(cut, "forearmPair", left, (edge - shoulder) / (elbow - shoulder), CUTS_SLEEVE_SCALE, error)) return false;
	return cuts_ring(cut, "forearm", left, (edge + CUTS_UNDER - shoulder) / (elbow - shoulder), CUTS_SLEEVE_SCALE, error);
}

/* A rolled sleeve: a short cuff over a natural forearm. */
static bool cuts_rolled(cuts_t *cut, const json_t *sleeve, bool left, double hem, char error[CHARACTER_ERROR]) {
	static const double CUFF_FRONT = .539, BARE_FRONT = .555;
	double cuff, bare, shoulder, elbow, wrist, lower, top;
	share_t forearm;
	char side = left ? 'L' : 'R';
	int sign = left ? 1 : -1;
	if (!cuts_number(sleeve, "cuff", &cuff, error) || !cuts_number(sleeve, "bare", &bare, error)) return false;
	if (!cuts_side_joint(cut, left, "ForeArm", &forearm.joint, error)) return false;
	forearm.weight = 1.;
	const double cuffs[3] = {.45, cuff, .97 * cuff}, bares[3] = {.60, bare, .97 * bare};
	if (!cuts_part(cut, "forearmLower", side, cuffs, (cuts_pin_t){0, sign * CUFF_FRONT}, &forearm, 1, CUTS_ROW_CUFF, error)) return false;
	if (!cuts_part(cut, "forearmHem", side, bares, (cuts_pin_t){0, sign * BARE_FRONT}, &forearm, 1, CUTS_ROW_BARE, error)) return false;
	if (!cuts_reach(cut, left, "Arm", &shoulder, error) || !cuts_reach(cut, left, "ForeArm", &elbow, error)) return false;
	if (!cuts_reach(cut, left, "Hand", &wrist, error)) return false;
	lower = CUTS_ROLLED_FOREARM, top = hem - CUTS_LEAD;
	if (!cuts_ring(cut, "forearm", left, top < lower ? top : lower, CUTS_SLEEVE_SCALE, error)) return false;
	if (!cuts_ring(cut, "forearmLower", left, hem, CUTS_UNSCALED, error)) return false;
	if (!cuts_ring(cut, "forearmHem", left, hem + CUTS_UNDER / (wrist - elbow), CUTS_UNSCALED, error)) return false;
	return cuts_part(cut, "forearmCuff", side, (const double[3]){1, .88, .88}, CUTS_FREE, NULL, 0, CUTS_NO_ROW, error);
}

/* Shorts: the legs, the calves and the ankle down to a shoe of the given width. */
static bool cuts_shorts(cuts_t *cut, const json_t *shorts, bool left, char error[CHARACTER_ERROR]) {
	double fullness, hem, shoe_width;
	int leg, foot;
	char side = left ? 'L' : 'R';
	if (!cuts_number(shorts, "fullness", &fullness, error) || !cuts_number(shorts, "hem", &hem, error)) return false;
	if (!cuts_number(shorts, "shoeWidth", &shoe_width, error)) return false;
	if (!cuts_side_joint(cut, left, "Leg", &leg, error) || !cuts_side_joint(cut, left, "Foot", &foot, error)) return false;
	const share_t cuff[2] = {{leg, .8}, {foot, .2}}, ankle[2] = {{leg, .25}, {foot, .75}};
	const double thigh[3] = {fullness, 1, fullness}, knee_pair[3] = {fullness, .35, fullness}, knee[3] = {.62, .35, .63}, calf[3] = {.64, 1, .68};
	const double calf_cuff[3] = {.42, .20, .43}, ankle_scale[3] = {.59, .40, .49}, instep[3] = {shoe_width, 1.18, 1};
	return cuts_part(cut, "thighLower", side, thigh, CUTS_FREE, NULL, 0, CUTS_NO_ROW, error)
	       && cuts_part(cut, "calfKneePair", side, knee_pair, (cuts_pin_t){1, hem}, NULL, 0, CUTS_NO_ROW, error)
	       && cuts_part(cut, "calfKnee", side, knee, (cuts_pin_t){1, hem - .016}, NULL, 0, CUTS_NO_ROW, error)
	       && cuts_part(cut, "calf", side, calf, CUTS_FREE, NULL, 0, CUTS_NO_ROW, error)
	       /* Meet the shoe at a narrow ankle, leaving the broad instep below it. */
	       && cuts_part(cut, "calfCuff", side, calf_cuff, (cuts_pin_t){1, .134}, cuff, 2, CUTS_NO_ROW, error)
	       && cuts_part(cut, "ankle", side, ankle_scale, (cuts_pin_t){1, .102}, ankle, 2, CUTS_NO_ROW, error)
	       && cuts_part(cut, "shoeInstep", side, instep, (cuts_pin_t){1, .057}, NULL, 0, CUTS_NO_ROW, error);
}

static bool cuts_side(cuts_t *cut, const json_t *garment, const json_t *sleeve, const cuts_kind_t *kind, bool shorts_on, bool left, double hem,
                      char error[CHARACTER_ERROR]) {
	for (int k = 0; k < kind->count; k++)
		if (!cuts_ring(cut, kind->rings[k].section, left, kind->rings[k].station, CUTS_SLEEVE_SCALE, error)) return false;
	if (!strcmp(kind->kind, "short") && !cuts_short(cut, left, hem, error)) return false;
	if (!strcmp(kind->kind, "rolled") && !cuts_rolled(cut, sleeve, left, hem, error)) return false;
	return !shorts_on || cuts_shorts(cut, json_get(garment, "shorts"), left, error);
}

static bool cuts_torso(cuts_t *cut, const json_t *garment, char error[CHARACTER_ERROR]) {
	const json_t *torso = json_get(garment, "torso");
	if (!torso || torso->kind != JSON_OBJECT) return character_fail(error, "The garment has no torso sections");
	for (const json_t *c = torso->first; c; c = c->next) {
		double scale[3];
		if (!cuts_vec3(c, scale, error) || !cuts_part(cut, c->key, 0, scale, CUTS_FREE, NULL, 0, CUTS_NO_ROW, error)) return false;
	}
	return true;
}

/* Normals are rebuilt over the welded places of the body, from the fitted points. Then every moved place gets new bones. */
static bool cuts_rebuild(cuts_t *cut, char error[CHARACTER_ERROR]) {
	mesh_t *mesh = cut->mesh;
	bool moved[MESH_VERTICES] = {false}, near[MESH_VERTICES] = {false}, done[MESH_VERTICES] = {false};
	vec_t normals[MESH_VERTICES];
	for (int i = 0; i < cut->count; i++) {
		normals[i] = vec(0, 0, 0);
		moved[i] = cut->points[i].x != cut->original[i].x || cut->points[i].y != cut->original[i].y || cut->points[i].z != cut->original[i].z;
	}
	for (int g = 0; g < GROUP_HEAD; g++)
		for (int f = 0; f < mesh->faces[g]; f++) {
			const int *v = mesh->face[g][f];
			if (moved[v[0]] || moved[v[1]] || moved[v[2]])
				for (int k = 0; k < 3; k++) near[cut->weld[v[k]]] = true;
		}
	for (int g = 0; g < GROUP_HEAD; g++)
		for (int f = 0; f < mesh->faces[g]; f++) {
			const int *v = mesh->face[g][f];
			vec_t p = cut->points[v[0]], q = cut->points[v[1]], r = cut->points[v[2]];
			vec_t face = vec_cross(vec_sub(q, p), vec_sub(r, p));
			for (int k = 0; k < 3; k++) normals[cut->weld[v[k]]] = vec_add(normals[cut->weld[v[k]]], face);
		}
	for (int i = 0; i < cut->count; i++) {
		if (!near[cut->weld[i]]) continue;
		vec_t *normal = &normals[cut->weld[i]];
		double length = vec_length(*normal);
		for (int k = 0; k < 3; k++) normal->at[k] /= length;
		share_t shares[MESH_HOLDS];
		int count = 0;
		if (cut->group[i].set) {
			count = cut->group[i].count;
			memcpy(shares, cut->group[i].share, sizeof *shares * (size_t)count);
		} else {
			count = mesh->vertex[i].holds;
			for (int k = 0; k < count; k++) shares[k] = (share_t){mesh->vertex[i].hold[k].joint, mesh->vertex[i].hold[k].weight};
		}
		mesh_hold(mesh, i, cut->rig->bind, shares, count, cut->points[i], *normal);
		done[i] = true;
	}
	for (int i = 0; i < cut->count; i++)
		if (cut->group[i].set && !done[i]) return character_fail(error, "A garment section moved a vertex that lies outside the body");
	return true;
}

/* The moved places become the welds of the result, and the two creases follow them. */
static void cuts_finish(cuts_t *cut) {
	vec_t posed[MESH_VERTICES];
	int weld[MESH_VERTICES];
	mesh_pose(cut->mesh, cut->rig->bind, posed, NULL);
	int found = mesh_weld(posed, cut->count, -1, weld);
	for (int i = 0; i < cut->count; i++) cut->mesh->vertex[i].weld = weld[i];
	cut->mesh->vertex[cut->count].weld = found;
	cut->mesh->vertex[cut->count + 1].weld = found + 1;
}

static void cuts_mark_sleeve(cuts_t *cut, group_t group) {
	for (int f = 0; f < cut->mesh->faces[group]; f++)
		for (int k = 0; k < 3; k++) cut->sleeve[cut->mesh->face[group][f][k]] = true;
}

/* `rows`, when given, receives the row of the 512-pixel master of every sleeve vertex that the cut moved, and NAN for all others. */
static bool cuts_cut(mesh_t *mesh, const rig_t *rig, const spec_t *spec, double hem, double rows[MESH_VERTICES], char error[CHARACTER_ERROR]) {
	const list_t *crease = mesh_anchor(mesh, "crease");
	const json_t *garment = json_get(spec->json, "garment"), *sleeve = json_get(garment, "sleeve"), *kind_json = json_get(sleeve, "kind");
	const cuts_kind_t *kind;
	cuts_t *cut;
	bool ok;
	if (mesh->vertices < 3 || !crease || crease->count != 2 || crease->at[0] != mesh->vertices - 2 || crease->at[1] != mesh->vertices - 1)
		return character_fail(error, "The body's eyelid creases are not its last two vertices");
	if (!kind_json || kind_json->kind != JSON_STRING || !(kind = cuts_find_kind(kind_json->string)))
		return character_fail(error, "The sleeve kind of the garment is not known");
	if (!(cut = malloc(sizeof *cut))) return character_fail(error, "Out of memory");
	memset(cut, 0, sizeof *cut);
	cut->mesh = mesh, cut->rig = rig, cut->count = mesh->vertices - 2, cut->rows = rows;
	if (rows)
		for (int i = 0; i < MESH_VERTICES; i++) rows[i] = CUTS_NO_ROW;
	cuts_mark_sleeve(cut, GROUP_SLEEVE);
	cuts_mark_sleeve(cut, GROUP_CUFF);
	mesh_pose(mesh, rig->bind, cut->original, NULL);
	for (int i = 0; i < cut->count; i++) cut->points[i] = cut->original[i];
	mesh_weld(cut->original, cut->count, -1, cut->weld);
	ok = cuts_side(cut, garment, sleeve, kind, spec->shorts, true, hem, error) && cuts_side(cut, garment, sleeve, kind, spec->shorts, false, hem, error)
	     && cuts_torso(cut, garment, error) && cuts_rebuild(cut, error);
	if (ok) cuts_finish(cut);
	free(cut);
	return ok;
}
#endif
