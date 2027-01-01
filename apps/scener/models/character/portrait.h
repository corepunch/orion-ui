#ifndef CHARACTER_PORTRAIT_H
#define CHARACTER_PORTRAIT_H
/* Lays the marked face on the base head: the drawing, the frame, the jaw line, the surface fit, the depth of the profile, the
 * eyelid creases and the chart of the head. Runs on the mesh that cuts_cut left. Needs mesh.h and drawing.h before it. */
#include "body.h"

#define PORTRAIT_BOX_TOP 680           /* the crop of the drawn head starts at the enlarged heads */
#define PORTRAIT_BOX_RIGHT 148
#define PORTRAIT_BOX_BOTTOM 1024
#define PORTRAIT_JAW_DROP 6            /* the jaw line lies this far below the chin, in pixels */
#define PORTRAIT_FOREHEAD_SHARE .215   /* the forehead lies this share of the chin-to-eye distance above the eye */
#define PORTRAIT_PIN_LIMIT .01         /* largest error of a pin in millimetres */
#define PORTRAIT_ATLAS 2               /* the head is laid out on the atlas of 128 pixels, and charts count those of 256 */
#define PORTRAIT_EDGE 1e-6             /* the frontal chart may leave the head panel by this much */
#define PORTRAIT_ROUNDOFF 1e-4         /* float32 roundoff at the mirror plane, in millimetres */
/* Front positions of the nose in the drawing, from nose.py and portrait_landmarks.py. */
#define PORTRAIT_TIP_FRONT_X 250
#define PORTRAIT_TIP_FRONT_Y 300
#define PORTRAIT_NOSTRIL_FRONT_X 267
#define PORTRAIT_BRIDGE_FRONT_Y 244
#define PORTRAIT_BASE_FRONT_Y 320
/* The profile of the head: how far its stations move, and over what reach. */
#define PORTRAIT_SHIFT_MM 6
#define PORTRAIT_SHIFT_SOFT 17
#define PORTRAIT_TURN_GAP 30
#define PORTRAIT_TURN_SCALE .28
#define PORTRAIT_TURN_LIMIT 4
#define PORTRAIT_TURN_LIP .25
#define PORTRAIT_REACH_X 35
#define PORTRAIT_REACH_DEPTH 20
#define PORTRAIT_REACH_DEPTH_SPAN 44
#define PORTRAIT_REACH_HEIGHT 25
#define PORTRAIT_MILLI 1000

enum {
	PIN_INNER_EYE, PIN_IRIS, PIN_OUTER_EYE, PIN_BROW_START, PIN_BROW_PEAK, PIN_BROW_END, PIN_BRIDGE, PIN_TIP, PIN_ALA, PIN_NOSTRIL,
	PIN_BASE, PIN_UPPER_LIP, PIN_MOUTH, PIN_LOWER_LIP, PIN_CORNER, PIN_UPPER, PIN_FLANK, PIN_SHOULDER, PIN_UNDERSIDE, PIN_CHEEK, PIN_JAW,
	PIN_CHIN, PIN_LOWER_LID, PIN_UPPER_LID, PIN_JAWLINE_FIRST, PIN_JAWLINE_SECOND, PIN_COUNT
};
static const char *const PIN_NAMES[PIN_COUNT] = {
	"innerEye", "iris", "outerEye", "browStart", "browPeak", "browEnd", "bridge", "tip", "ala", "nostril", "base", "upperLip", "mouth",
	"lowerLip", "corner", "upper", "flank", "shoulder", "underside", "cheek", "jaw", "chin", "lowerLid", "upperLid", "jawline[0]", "jawline[1]"};
/* The marks that the drawing states. */
static const int PORTRAIT_MARKS[] = {PIN_INNER_EYE, PIN_IRIS, PIN_OUTER_EYE, PIN_BROW_START, PIN_BROW_PEAK, PIN_BROW_END, PIN_BRIDGE, PIN_TIP,
	PIN_ALA, PIN_NOSTRIL, PIN_BASE, PIN_UPPER_LIP, PIN_MOUTH, PIN_LOWER_LIP, PIN_CORNER, PIN_LOWER_LID, PIN_UPPER_LID, PIN_CHEEK, PIN_JAW, PIN_CHIN};
/* The marks of the error check, in its order. The iris is left out. */
static const int PORTRAIT_CHECK[] = {PIN_INNER_EYE, PIN_OUTER_EYE, PIN_BROW_START, PIN_BROW_PEAK, PIN_BROW_END, PIN_BRIDGE, PIN_TIP, PIN_ALA,
	PIN_NOSTRIL, PIN_BASE, PIN_UPPER_LIP, PIN_MOUTH, PIN_LOWER_LIP, PIN_CORNER, PIN_UPPER_LID, PIN_LOWER_LID, PIN_CHEEK, PIN_JAW, PIN_CHIN};
/* The rim of the nose is not marked: its front positions in the drawing. */
static const struct { int pin; double x, y; } PORTRAIT_RIM[] = {{PIN_UPPER, 251, 289}, {PIN_FLANK, 260, 289}, {PIN_SHOULDER, 261, 300}, {PIN_UNDERSIDE, 250, 311}};
/* The profile stations in the order of Python's PROFILE: bridge, tip, base, upper lip, lower lip, chin. */
static const int PORTRAIT_PROFILE[6] = {PIN_BRIDGE, PIN_TIP, PIN_BASE, PIN_UPPER_LIP, PIN_LOWER_LIP, PIN_CHIN};
static const char *const PORTRAIT_PROFILE_NAMES[6] = {"bridge", "tip", "base", "upperLip", "lowerLip", "chin"};
/* The marks that the frame takes its axis from. */
static const int PORTRAIT_AXIS[6] = {PIN_BRIDGE, PIN_TIP, PIN_BASE, PIN_UPPER_LIP, PIN_MOUTH, PIN_LOWER_LIP};

typedef struct { const int32_t *at; int count; } pin_list_t;
typedef struct {
	int points, triangles, count;          /* welded points, triangles of the head and neck, and the vertices without the creases */
	const int32_t *faces;                  /* 3 per triangle, before the lips were closed */
	pin_list_t pin[PIN_COUNT], front, seam;
	int chin, forehead, ear;               /* welded points */
	double socket_corner, socket_lid;
	const int32_t *weld, *front_vertex, *left, *crease; /* per vertex; crease: row of the crease, its brow and its lid, per eyelid */
	const double *panel;                   /* 2 per vertex */
	const int32_t *turns;                  /* per triangle of the head: which way a frontal one turns on the chart, or 0 */
	int turned;
	const int32_t *winding;                /* the same for every triangle of the finished head */
	const float *crowned;                  /* 3 per vertex */
	bool attached[MESH_VERTICES];          /* a welded point that a vertex of the head or neck has */
	double rest[MESH_VERTICES][3];         /* welded points, millimetres */
	double target[MESH_VERTICES][3], delta[MESH_VERTICES][3], step[MESH_VERTICES][3];
	bool free[MESH_VERTICES];
	vec_t posed[MESH_VERTICES];            /* the vertices in metres after the last step */
	double drawn[PIN_COUNT][2];            /* pixels of the drawing */
	double profile[6], ear_x;              /* stated profile stations, and the ear of the specification */
	double axis, origin, scale;            /* the frame of the drawing */
} portrait_t;

static vec_t portrait_vec(const double *v) { return vec(v[0], v[1], v[2]); }

static bool portrait_list(const store_t *store, const char *name, int limit, pin_list_t *list, char error[CHARACTER_ERROR]) {
	list->at = store_need(store, name, "i4", -1, &list->count, error);
	if (!list->at) return false;
	for (int i = 0; i < list->count; i++)
		if (list->at[i] < 0 || list->at[i] >= limit) return character_fail(error, "The base head names a point that is missing");
	return true;
}

/* The arrays of the base head. Everything the portrait keeps is read here, and every index is checked. */
static bool portrait_read(portrait_t *p, const store_t *base, const spec_t *spec, const mesh_t *mesh, char error[CHARACTER_ERROR]) {
	char name[RIG_NAME * 2];
	const json_t *profile = json_get(json_get(spec->json, "garment"), "profile");
	const char *look = profile && profile->kind == JSON_STRING ? strrchr(profile->string, '/') : NULL;
	int count, vertices = mesh->vertices;
	const double *rest = store_need(base, "head.rest", "f8", -1, &count, error), *socket;
	pin_list_t station[3];
	if (!rest || count % 3 || count / 3 > MESH_VERTICES) return character_fail(error, "The base head has no usable rest");
	p->points = count / 3;
	memcpy(p->rest, rest, sizeof(double) * (size_t)count);
	if (!(p->faces = store_need(base, "head.faces", "i4", -1, &count, error)) || count % 3) return character_fail(error, "The base head has no faces");
	p->triangles = count / 3;
	for (int i = 0; i < count; i++)
		if (p->faces[i] < 0 || p->faces[i] >= p->points) return character_fail(error, "A triangle of the base head names a missing point");
	for (int k = 0; k < PIN_COUNT; k++) {
		snprintf(name, sizeof name, "head.pin.%s", PIN_NAMES[k]);
		if (!portrait_list(base, name, p->points, &p->pin[k], error)) return false;
	}
	if (!portrait_list(base, "head.front", p->points, &p->front, error) || !portrait_list(base, "head.seam", p->points, &p->seam, error)) return false;
	if (!portrait_list(base, "head.chin", p->points, &station[0], error) || !portrait_list(base, "head.forehead", p->points, &station[1], error) ||
	    !portrait_list(base, "head.ear", p->points, &station[2], error))
		return false;
	for (int k = 0; k < 3; k++)
		if (station[k].count != 1) return character_fail(error, "The base head has no usable station");
	p->chin = station[0].at[0], p->forehead = station[1].at[0], p->ear = station[2].at[0];
	if (!(socket = store_need(base, "head.socket", "f8", 2, NULL, error))) return false;
	p->socket_corner = socket[0], p->socket_lid = socket[1];
	if (!(p->weld = store_need(base, "head.weld", "i4", vertices, NULL, error)) ||
	    !(p->front_vertex = store_need(base, "head.front.vertices", "i4", vertices, NULL, error)) ||
	    !(p->left = store_need(base, "head.left", "i4", vertices, NULL, error)) ||
	    !(p->crowned = store_need(base, "head.crowned", "f4", 3 * vertices, NULL, error)) ||
	    !(p->crease = store_need(base, "mesh.crease", "i4", 6, NULL, error)))
		return false;
	snprintf(name, sizeof name, "head.panel.%.24s", look ? look + 1 : "");
	if (!(p->panel = store_need(base, name, "f8", 2 * vertices, NULL, error)) || !(p->turns = store_need(base, "head.turns", "i4", -1, &p->turned, error)) ||
	    !(p->winding = store_need(base, "head.winding", "i4", mesh->faces[GROUP_HEAD], NULL, error))) return false;
	if (p->turned > p->triangles) return character_fail(error, "The base head has no usable triangles");
	for (int v = 0; v < vertices; v++)
		if (p->weld[v] < -1 || p->weld[v] >= p->points) return character_fail(error, "A vertex of the base head names a missing point");
	p->count = vertices - 2;
	return true;
}

static bool portrait_pair(const json_t *object, const char *key, double out[2], char error[CHARACTER_ERROR]) {
	const json_t *pair = json_get(object, key), *x = json_at(pair, 0), *y = json_at(pair, 1);
	if (!x || !y || x->kind != JSON_NUMBER || y->kind != JSON_NUMBER) return character_fail(error, "A portrait landmark is missing");
	out[0] = x->number, out[1] = y->number;
	return true;
}

static bool portrait_number(const json_t *object, const char *key, double *out, char error[CHARACTER_ERROR]) {
	const json_t *value = json_get(object, key);
	if (!value || value->kind != JSON_NUMBER) return character_fail(error, "The portrait needs a number that is missing");
	*out = value->number;
	return true;
}

/* The specification: the stated marks, the expression that overrides the mouth, and the profile of the head. */
static bool portrait_stated(portrait_t *p, const spec_t *spec, char error[CHARACTER_ERROR]) {
	const json_t *head = json_get(spec->json, "head"), *marks = json_get(head, "landmarks"), *expression = json_get(spec->json, "expression");
	const json_t *profile = json_get(head, "profileX"), *side = json_get(head, "side");
	if (!marks || marks->kind != JSON_OBJECT || !profile || profile->kind != JSON_OBJECT) return character_fail(error, "The portrait needs the landmarks of the head");
	for (size_t k = 0; k < sizeof PORTRAIT_MARKS / sizeof *PORTRAIT_MARKS; k++)
		if (!portrait_pair(marks, PIN_NAMES[PORTRAIT_MARKS[k]], p->drawn[PORTRAIT_MARKS[k]], error)) return false;
	if (expression && expression->kind == JSON_OBJECT) {
		double mouth_y, upper, lower, half;
		if (!portrait_number(expression, "mouthY", &mouth_y, error) || !portrait_number(expression, "upperLip", &upper, error) ||
		    !portrait_number(expression, "lowerLip", &lower, error) || !portrait_number(expression, "halfWidth", &half, error))
			return false;
		p->drawn[PIN_UPPER_LIP][0] = 0, p->drawn[PIN_UPPER_LIP][1] = mouth_y - upper;
		p->drawn[PIN_MOUTH][0] = 0, p->drawn[PIN_MOUTH][1] = mouth_y;
		p->drawn[PIN_LOWER_LIP][0] = 0, p->drawn[PIN_LOWER_LIP][1] = mouth_y + lower;
		p->drawn[PIN_CORNER][0] = half, p->drawn[PIN_CORNER][1] = mouth_y + 2;
	}
	for (int k = 0; k < 6; k++)
		if (!portrait_number(profile, PORTRAIT_PROFILE_NAMES[k], &p->profile[k], error)) return false;
	if (!side || side->kind != JSON_OBJECT || !json_at(json_get(side, "ear"), 0)) return character_fail(error, "The portrait needs the ear of the side view");
	p->ear_x = json_at(json_get(side, "ear"), 0)->number;
	return true;
}

/* The order of the drawn marks, as the registration checks it. */
static bool portrait_order(const portrait_t *p, char error[CHARACTER_ERROR]) {
	static const int EYE[3] = {PIN_INNER_EYE, PIN_IRIS, PIN_OUTER_EYE};
	static const int LID[3] = {PIN_UPPER_LID, PIN_IRIS, PIN_LOWER_LID};
	static const int NOSE[3] = {PIN_TIP, PIN_NOSTRIL, PIN_ALA};
	for (int k = 0; k < 5; k++)
		if (p->drawn[PORTRAIT_AXIS[k + 1]][1] - p->drawn[PORTRAIT_AXIS[k]][1] <= 0)
			return character_fail(error, "Check portrait landmark order: bridge, tip, base, upperLip, mouth, lowerLip");
	for (int k = 0; k < 2; k++) {
		if (p->drawn[EYE[k + 1]][0] - p->drawn[EYE[k]][0] <= 0) return character_fail(error, "Check portrait landmark order: innerEye, iris, outerEye");
		if (p->drawn[LID[k + 1]][1] - p->drawn[LID[k]][1] <= 0) return character_fail(error, "Check portrait landmark order: upperLid, iris, lowerLid");
		if (p->drawn[NOSE[k + 1]][0] - p->drawn[NOSE[k]][0] <= 0) return character_fail(error, "Check portrait landmark order: tip, nostril, ala");
	}
	if (!(p->drawn[PIN_TIP][1] < p->drawn[PIN_NOSTRIL][1] && p->drawn[PIN_NOSTRIL][1] < p->drawn[PIN_BASE][1]))
		return character_fail(error, "Place the nostril below the tip and above the base");
	return true;
}

/* `between` in Python: a front position placed between two drawn marks on one axis. */
static double portrait_between(const portrait_t *p, int a, int b, int axis, double low, double high, double v) {
	return p->drawn[a][axis] + (v - low) / (high - low) * (p->drawn[b][axis] - p->drawn[a][axis]);
}

static void portrait_rim(portrait_t *p) {
	for (size_t k = 0; k < sizeof PORTRAIT_RIM / sizeof *PORTRAIT_RIM; k++) {
		const double x = PORTRAIT_RIM[k].x, y = PORTRAIT_RIM[k].y;
		p->drawn[PORTRAIT_RIM[k].pin][0] = portrait_between(p, PIN_TIP, PIN_NOSTRIL, 0, PORTRAIT_TIP_FRONT_X, PORTRAIT_NOSTRIL_FRONT_X, x);
		p->drawn[PORTRAIT_RIM[k].pin][1] = y < PORTRAIT_TIP_FRONT_Y
		    ? portrait_between(p, PIN_BRIDGE, PIN_TIP, 1, PORTRAIT_BRIDGE_FRONT_Y, PORTRAIT_TIP_FRONT_Y, y)
		    : portrait_between(p, PIN_TIP, PIN_BASE, 1, PORTRAIT_TIP_FRONT_Y, PORTRAIT_BASE_FRONT_Y, y);
	}
}

/* The first vertex of a welded point, in mesh order. -1 when none has it. */
static int portrait_first(const portrait_t *p, int point) {
	for (int v = 0; v < p->count; v++)
		if (p->weld[v] == point) return v;
	return -1;
}

/* The frame: one upright similarity from the forehead and the chin, measured in the mesh before the crown is fitted. */
static bool portrait_frame(portrait_t *p, double forehead_y, double chin_y, char error[CHARACTER_ERROR]) {
	double axis[6], eye, chin, top, bottom;
	for (int k = 0; k < 6; k++) axis[k] = p->drawn[PORTRAIT_AXIS[k]][0];
	p->axis = drawing_median(axis, 6);
	eye = p->drawn[PIN_IRIS][1], chin = p->drawn[PIN_CHIN][1];
	top = eye - PORTRAIT_FOREHEAD_SHARE * (chin - eye);
	bottom = chin + PORTRAIT_JAW_DROP;
	if (!(PORTRAIT_BOX_TOP <= top && top < p->drawn[PIN_BROW_PEAK][1] && p->drawn[PIN_BROW_PEAK][1] < p->drawn[PIN_LOWER_LIP][1] &&
	      p->drawn[PIN_LOWER_LIP][1] < bottom))
		return character_fail(error, "Check the forehead and jaw lines against the drawing");
	p->scale = (forehead_y - chin_y) / (bottom - top);
	if (!isfinite(p->scale) || p->scale <= 0) return character_fail(error, "Invalid portrait scale");
	p->origin = chin_y + bottom * p->scale;
	return true;
}

/* The two jaw line points of the specification, walked outwards from the chin. */
static bool portrait_jawline(portrait_t *p, const spec_t *spec, char error[CHARACTER_ERROR]) {
	const json_t *seam = json_get(json_get(spec->json, "head"), "jawSeam");
	double last_x = p->axis, last_y = p->drawn[PIN_CHIN][1] + PORTRAIT_JAW_DROP;
	if (!seam || seam->kind != JSON_ARRAY || seam->count != 2) return character_fail(error, "The jaw line needs two points");
	for (int i = 0; i < 2; i++) {
		const json_t *point = json_at(seam, i);
		if (!point || point->kind != JSON_ARRAY || !json_at(point, 0) || !json_at(point, 1)) return character_fail(error, "The jaw line needs two points");
		const double x = json_at(point, 0)->number, y = json_at(point, 1)->number;
		if (!(last_x < x && x < PORTRAIT_BOX_RIGHT && p->drawn[PIN_LOWER_LIP][1] < y && y < last_y))
			return character_fail(error, "Mark the jawline from the chin outwards, below the lower lip");
		p->drawn[PIN_JAWLINE_FIRST + i][0] = x, p->drawn[PIN_JAWLINE_FIRST + i][1] = y;
		last_x = x, last_y = y;
	}
	return true;
}

/* Mark the two exposed seam points at each jawline station. The base writer
 * builds these before projection; runtime files read the same lists. */
static bool portrait_jawline_pins(portrait_t *p, const spec_t *spec, int32_t *front, int32_t jawline[4], char error[CHARACTER_ERROR]) {
	if (!portrait_jawline(p, spec, error)) return false;
	bool seam[MESH_VERTICES] = {false}, visited[MESH_VERTICES] = {false}, previous[MESH_VERTICES] = {false};
	for (int i = 0; i < p->seam.count; i++) seam[p->seam.at[i]] = true;
	visited[p->chin] = previous[p->chin] = true;
	for (int line = 0; line < 2; line++) {
		bool adjacent[MESH_VERTICES] = {false};
		for (int t = 0; t < p->triangles; t++) for (int k = 0; k < 3; k++) {
			int a = p->faces[3 * t + k], b = p->faces[3 * t + (k + 1) % 3];
			if (previous[a] || previous[b]) adjacent[a] = adjacent[b] = true;
		}
		int count = 0;
		for (int point = 0; point < p->points; point++)
			if (seam[point] && adjacent[point] && !visited[point]) {
				if (count == 2) return character_fail(error, "Each jawline point needs one matching vertex on either side of the cut");
				jawline[2 * line + count++] = point;
			}
		if (count != 2) return character_fail(error, "Each jawline point needs one matching vertex on either side of the cut");
		memset(previous, 0, sizeof previous);
		for (int k = 0; k < 2; k++) visited[jawline[2 * line + k]] = previous[jawline[2 * line + k]] = true;
		p->pin[PIN_JAWLINE_FIRST + line] = (pin_list_t){jawline + 2 * line, 2};
	}
	int count = 0;
	for (int i = 0; i < p->front.count; i++) front[count++] = p->front.at[i];
	for (int i = 0; i < 4; i++) {
		bool found = false;
		for (int j = 0; j < count; j++) found = found || front[j] == jawline[i];
		if (!found) front[count++] = jawline[i];
	}
	p->front = (pin_list_t){front, count};
	return true;
}

static void portrait_attach(portrait_t *p) {
	for (int i = 0; i < p->points; i++) p->attached[i] = false;
	for (int v = 0; v < p->count; v++)
		if (p->weld[v] >= 0) p->attached[p->weld[v]] = true;
}

/* The crown: every vertex of the head and neck takes the local place that the fitted crown gives it. */
static bool portrait_crown(mesh_t *mesh, const portrait_t *p, int head, char error[CHARACTER_ERROR]) {
	for (int v = 0; v < mesh->vertices; v++) {
		if (p->weld[v] < 0) continue;
		vertex_t *vertex = &mesh->vertex[v];
		if (vertex->holds != 1 || vertex->hold[0].joint != head) return character_fail(error, "The head needs a rigid bind to the Head bone");
		for (int k = 0; k < 3; k++) vertex->hold[0].point[k] = p->crowned[3 * v + k];
	}
	return true;
}

/* Inverse of a 3x3 matrix, by its cofactors. */
static void portrait_inverse(const double m[3][3], double out[3][3]) {
	const double det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
	                   m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 3; j++) {
			const int r0 = (j + 1) % 3, r1 = (j + 2) % 3, c0 = (i + 1) % 3, c1 = (i + 2) % 3;
			out[i][j] = (m[r0][c0] * m[r1][c1] - m[r0][c1] * m[r1][c0]) / det;
		}
}

/* Adds delta (millimetres per welded point) to the first hold of every vertex of the head and neck. No face may turn over. */
static bool portrait_displace(mesh_t *mesh, portrait_t *p, const rig_t *rig, int head, const double (*rest)[3], const double (*delta)[3],
                              char error[CHARACTER_ERROR]) {
	double m[3][3], inverse[3][3];
	for (int t = 0; t < p->triangles; t++) {
		const int32_t *f = p->faces + 3 * t;
		vec_t a = portrait_vec(rest[f[0]]), b = portrait_vec(rest[f[1]]), c = portrait_vec(rest[f[2]]);
		vec_t ea = vec_add(a, portrait_vec(delta[f[0]])), eb = vec_add(b, portrait_vec(delta[f[1]])), ec = vec_add(c, portrait_vec(delta[f[2]]));
		vec_t before = vec_cross(vec_sub(b, a), vec_sub(c, a)), after = vec_cross(vec_sub(eb, ea), vec_sub(ec, ea));
		if (vec_dot(before, after) <= 0) return character_fail(error, "A face turned inside out. Reduce the strength of the deformation.");
	}
	/* The bone rotates the points, so the change goes back through the transposed rotation and the scale of millimetres. */
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 3; j++) m[i][j] = rig->bind[head].turn.at[j][i];
	portrait_inverse(m, inverse);
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 3; j++) inverse[i][j] /= PORTRAIT_MILLI;
	for (int w = 0; w < p->points; w++)
		for (int j = 0; j < 3; j++) {
			p->step[w][j] = 0;
			for (int k = 0; k < 3; k++) p->step[w][j] += delta[w][k] * inverse[k][j];
		}
	for (int v = 0; v < mesh->vertices; v++) {
		if (p->weld[v] < 0) continue;
		for (int k = 0; k < 3; k++) mesh->vertex[v].hold[0].point[k] = (float)((double)mesh->vertex[v].hold[0].point[k] + p->step[p->weld[v]][k]);
	}
	return true;
}

/* Dense Gaussian elimination with partial pivoting. `m` holds n rows of n + 2 values: the matrix, then two right-hand sides. */
static bool portrait_solve(double *m, int n, char error[CHARACTER_ERROR]) {
	const int width = n + 2;
	for (int c = 0; c < n; c++) {
		int pivot = c;
		for (int r = c + 1; r < n; r++)
			if (fabs(m[r * width + c]) > fabs(m[pivot * width + c])) pivot = r;
		if (m[pivot * width + c] == 0) return character_fail(error, "The portrait surface cannot be fitted");
		if (pivot != c)
			for (int j = 0; j < width; j++) {
				const double swap = m[c * width + j];
				m[c * width + j] = m[pivot * width + j], m[pivot * width + j] = swap;
			}
		for (int r = c + 1; r < n; r++) {
			const double factor = m[r * width + c] / m[c * width + c];
			for (int j = c; j < width; j++) m[r * width + j] -= factor * m[c * width + j];
		}
	}
	for (int r = n - 1; r >= 0; r--)
		for (int k = 0; k < 2; k++) {
			double sum = m[r * width + n + k];
			for (int j = r + 1; j < n; j++) sum -= m[r * width + j] * m[j * width + n + k];
			m[r * width + n + k] = sum / m[r * width + r];
		}
	return true;
}

/* Harmonic extension of the fixed XY displacements over the edges of the head, so that the free points fall in between. */
static bool portrait_interpolate(portrait_t *p, double (*delta)[3], char error[CHARACTER_ERROR]) {
	const int n = p->points;
	int free_count = 0, *free_index, *fixed_index, fixed_count = 0;
	double *lap, *system;
	for (int i = 0; i < n; i++) free_count += p->free[i];
	if (!free_count) return true;
	free_index = malloc(sizeof *free_index * (size_t)n), fixed_index = malloc(sizeof *fixed_index * (size_t)n);
	lap = calloc((size_t)n * (size_t)n, sizeof *lap), system = malloc(sizeof *system * (size_t)free_count * (size_t)(free_count + 2));
	if (!free_index || !fixed_index || !lap || !system) {
		free(free_index), free(fixed_index), free(lap), free(system);
		return character_fail(error, "Out of memory");
	}
	for (int t = 0; t < p->triangles; t++)
		for (int k = 0; k < 3; k++) {
			const int a = p->faces[3 * t + k], b = p->faces[3 * t + (k + 2) % 3];
			vec_t d = vec_sub(portrait_vec(p->rest[a]), portrait_vec(p->rest[b]));
			lap[a * n + b] = lap[b * n + a] = -1 / vec_dot(d, d);
		}
	for (int i = 0; i < n; i++) {
		double sum = 0;
		for (int j = 0; j < n; j++) sum += lap[i * n + j];
		lap[i * n + i] = -sum;
	}
	int f = 0;
	for (int i = 0; i < n; i++) {
		if (p->free[i]) free_index[f++] = i;
		else fixed_index[fixed_count++] = i;
	}
	for (int r = 0; r < free_count; r++) {
		const int row = free_index[r];
		for (int c = 0; c < free_count; c++) system[r * (free_count + 2) + c] = lap[row * n + free_index[c]];
		for (int k = 0; k < 2; k++) {
			double sum = 0;
			for (int j = 0; j < fixed_count; j++) sum += lap[row * n + fixed_index[j]] * delta[fixed_index[j]][k];
			system[r * (free_count + 2) + free_count + k] = -sum;
		}
	}
	bool ok = portrait_solve(system, free_count, error);
	for (int r = 0; ok && r < free_count; r++)
		for (int k = 0; k < 2; k++) delta[free_index[r]][k] = system[r * (free_count + 2) + free_count + k];
	free(free_index), free(fixed_index), free(lap), free(system);
	return ok;
}

/* The socket: the corners and lids sink into the brow's natural overhang. Every station lies on one side of the face. */
static bool portrait_station(const portrait_t *p, int key, int side, int *out, char error[CHARACTER_ERROR]) {
	int found = 0;
	for (int i = 0; i < p->pin[key].count; i++) {
		const int r = p->pin[key].at[i];
		if (side * p->target[r][0] > 0) found++, *out = r;
	}
	return found == 1 || character_fail(error, "Expected a single station per eye");
}

static bool portrait_socket(portrait_t *p, char error[CHARACTER_ERROR]) {
	static const int LIDS[4] = {PIN_INNER_EYE, PIN_UPPER_LID, PIN_LOWER_LID, PIN_OUTER_EYE};
	static const int BROWS[3] = {PIN_BROW_START, PIN_BROW_PEAK, PIN_BROW_END};
	for (int side = -1; side <= 1; side += 2) {
		int brow[3], outer, inner;
		double xs[3], zs[3], width;
		for (int k = 0; k < 3; k++)
			if (!portrait_station(p, BROWS[k], side, &brow[k], error)) return false;
		if (!portrait_station(p, PIN_OUTER_EYE, side, &outer, error) || !portrait_station(p, PIN_INNER_EYE, side, &inner, error)) return false;
		for (int k = 0; k < 3; k++) xs[k] = side * p->target[brow[k]][0], zs[k] = p->target[brow[k]][2];
		width = side * (p->target[outer][0] - p->target[inner][0]);
		if (width <= 0 || xs[1] - xs[0] <= 0 || xs[2] - xs[1] <= 0) return character_fail(error, "Check brow and eye landmarks on the drawing");
		for (int k = 0; k < 4; k++) {
			int i;
			if (!portrait_station(p, LIDS[k], side, &i, error)) return false;
			const bool corner = LIDS[k] == PIN_INNER_EYE || LIDS[k] == PIN_OUTER_EYE;
			const double depth = drawing_interp(side * p->target[i][0], xs, zs, 3);
			const double reach = depth - width * (corner ? p->socket_corner : p->socket_lid);
			if (reach > p->target[i][2]) p->target[i][2] = reach;
		}
	}
	return true;
}

/* Fitted millimetre positions before skinning. The native base mapper and the
 * runtime model share this exact specimen transform. */
static bool portrait_surface_targets(portrait_t *p, char error[CHARACTER_ERROR]) {
	static const int SPREAD[1] = {PIN_UPPER};
	double reach = INFINITY;
	for (int i = 0; i < p->points; i++) {
		memcpy(p->target[i], p->rest[i], sizeof p->target[i]);
		p->free[i] = false;
	}
	for (int k = 0; k < p->front.count; k++) p->free[p->front.at[k]] = true;
	if (!portrait_socket(p, error)) return false;
	for (int k = 0; k < PIN_COUNT; k++) {
		if (k == PIN_IRIS) continue;
		for (int i = 0; i < p->pin[k].count; i++)
			if (!p->free[p->pin[k].at[i]]) {
				snprintf(error, CHARACTER_ERROR, "Landmark %s is outside the mobile face", PIN_NAMES[k]);
				return false;
			}
		for (int i = 0; i < p->pin[k].count; i++) {
			const int r = p->pin[k].at[i];
			const double x = p->drawn[k][0], y = p->drawn[k][1], side = (p->target[r][0] > 0) - (p->target[r][0] < 0);
			p->target[r][0] = side * (x - p->axis) * p->scale;
			p->target[r][1] = p->origin - y * p->scale;
			p->free[r] = false;
		}
	}
	for (int i = 0; i < p->seam.count; i++) p->free[p->seam.at[i]] = false;
	for (int i = 0; i < p->points; i++)
		for (int k = 0; k < 3; k++) p->delta[i][k] = p->target[i][k] - p->rest[i][k];
	if (!portrait_interpolate(p, p->delta, error)) return false;
	for (int i = 0; i < p->pin[SPREAD[0]].count; i++) {
		const double width = fabs(p->rest[p->pin[SPREAD[0]].at[i]][0]);
		reach = i ? (width < reach ? width : reach) : width;
	}
	for (int i = 0; i < p->points; i++)
		if (p->free[i] && fabs(p->rest[i][0]) < .5 * reach) p->delta[i][0] = -p->rest[i][0];
	for (int i = 0; i < p->points; i++)
		for (int k = 0; k < 3; k++) p->target[i][k] = p->rest[i][k] + p->delta[i][k];
	return true;
}

/* Fits the welded surface to the drawing: marked points go to their place, the face is interpolated, and the mirror plane holds. */
static bool portrait_surface(mesh_t *mesh, portrait_t *p, const rig_t *rig, int head, char error[CHARACTER_ERROR]) {
	return portrait_surface_targets(p, error) && portrait_displace(mesh, p, rig, head, p->rest, p->delta, error);
}

/* Apply only the artwork-dependent surface field. The native base writer uses
 * this before UV splitting, while the runtime path adds skinning afterwards. */
static bool portrait_projected_points(portrait_t *p, const spec_t *spec, int32_t *front, int32_t jawline[4], char error[CHARACTER_ERROR]) {
	if (!portrait_stated(p, spec, error) || !portrait_order(p, error)) return false;
	portrait_rim(p);
	if (!portrait_frame(p, p->rest[p->forehead][1], p->rest[p->chin][1], error) || !portrait_jawline_pins(p, spec, front, jawline, error)) return false;
	return portrait_surface_targets(p, error);
}

/* The vertices of the head that carry one of the welded points, in mesh order. */
static int portrait_members(const portrait_t *p, const int *vertices, int count, int key, int *out) {
	int found = 0;
	for (int i = 0; i < count; i++)
		for (int k = 0; k < p->pin[key].count; k++)
			if (p->weld[vertices[i]] == p->pin[key].at[k]) {
				out[found++] = vertices[i];
				break;
			}
	return found;
}

/* Every triangle of the head lies on the chart the way it lies there on the finished specimen. */
static bool portrait_unfolded(const mesh_t *mesh, const portrait_t *p, char error[CHARACTER_ERROR]) {
	for (int t = 0; t < mesh->faces[GROUP_HEAD]; t++) {
		const int *f = mesh->face[GROUP_HEAD][t];
		const double *a = mesh->vertex[f[0]].chart, *b = mesh->vertex[f[1]].chart, *c = mesh->vertex[f[2]].chart;
		if (((b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])) * p->winding[t] <= 0)
			return character_fail(error, "The frontal projection folds a head triangle. Check the marked landmarks.");
	}
	return true;
}

/* Furthest reach over the middle, in millimetres, of the frontal triangles that the chart shows mirrored. */
static double portrait_across(const portrait_t *p, const double *fit_x, const double *fit_y) {
	int vertex[MESH_VERTICES];
	double most = 0;
	for (int v = p->count - 1; v >= 0; v--)
		if (p->weld[v] >= 0) vertex[p->weld[v]] = v;
	for (int t = 0; t < p->turned; t++) {
		double x[3], y[3];
		if (!p->turns[t]) continue;
		for (int k = 0; k < 3; k++) {
			const int point = p->faces[3 * t + k];
			if (!p->attached[point]) return NAN;
			x[k] = fit_x[vertex[point]], y[k] = fit_y[vertex[point]];
		}
		const double area = ((x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0])) * p->turns[t];
		for (int k = 0; k < 3; k++)
			if (x[k] * area > 0) most = fmax(most, fabs(x[k]));
	}
	return most;
}

/* The chart of the head: the front is laid on the square pixel grid, and the rest of the head wraps round it. */
static bool portrait_chart(mesh_t *mesh, portrait_t *p, const int *vertices, int count, char error[CHARACTER_ERROR]) {
	double fit_x[MESH_VERTICES], fit_y[MESH_VERTICES], u0 = INFINITY, u1 = -INFINITY, v0 = INFINITY, v1 = -INFINITY;
	double iris = 0, upper = 0, lower = 0, eye, chin_y, chin_chart, row, pitch, centre, margin, turn = -INFINITY, forehead_v;
	int members[MESH_VERTICES], chin = -1, forehead = -1;
	const double *in_chart = p->panel;
	const int32_t *left = p->left;
	for (int i = 0; i < count; i++) {
		const int v = vertices[i];
		fit_x[v] = p->posed[v].x * PORTRAIT_MILLI;
		if (fabs(fit_x[v]) < PORTRAIT_ROUNDOFF) fit_x[v] = 0;
		fit_y[v] = p->posed[v].y * PORTRAIT_MILLI;
		u0 = in_chart[2 * v] < u0 ? in_chart[2 * v] : u0, u1 = in_chart[2 * v] > u1 ? in_chart[2 * v] : u1;
		v0 = in_chart[2 * v + 1] < v0 ? in_chart[2 * v + 1] : v0, v1 = in_chart[2 * v + 1] > v1 ? in_chart[2 * v + 1] : v1;
		if (p->weld[v] == p->chin && chin < 0) chin = v;
	}
	if (chin < 0) return character_fail(error, "The head has no chin");
	int n = portrait_members(p, vertices, count, PIN_IRIS, members);
	if (!n) return character_fail(error, "The head has no iris");
	for (int i = 0; i < n; i++) iris += in_chart[2 * members[i] + 1];
	iris /= n;
	n = portrait_members(p, vertices, count, PIN_UPPER_LID, members);
	for (int i = 0; i < n; i++) upper += fit_y[members[i]];
	upper /= n;
	n = portrait_members(p, vertices, count, PIN_LOWER_LID, members);
	for (int i = 0; i < n; i++) lower += fit_y[members[i]];
	lower /= n;
	if (upper <= lower) return character_fail(error, "The fitted eyelids must have a positive opening");
	eye = (upper + lower) * .5;
	chin_y = fit_y[chin], chin_chart = in_chart[2 * chin + 1];
	row = 2 * (eye - chin_y) / (upper - lower);
	{
		const double by_iris = nearbyint(iris), by_chin = floor(chin_chart - row);
		row = by_chin < by_iris ? by_chin : by_iris;
	}
	pitch = (eye - chin_y) / (chin_chart - row);
	if (!isfinite(pitch) || pitch <= 0) return character_fail(error, "Invalid pixel pitch on the frontal chart");
	for (int i = 0; i < count; i++) {
		const int v = vertices[i];
		if (p->front_vertex[v] && in_chart[2 * v] > turn) turn = in_chart[2 * v];
	}
	centre = ceil(u0 + portrait_across(p, fit_x, fit_y) / pitch);
	margin = centre - u0;
	if (turn == -INFINITY) return character_fail(error, "The head has no front");
	if (!(turn + margin < u1)) return character_fail(error, "Insufficient space to wrap the portrait at the temples");
	for (int i = 0; i < count; i++) {
		const int v = vertices[i];
		if (p->front_vertex[v] && (forehead < 0 || fit_y[v] > fit_y[forehead])) forehead = v;
	}
	if (forehead < 0) forehead = vertices[0];
	forehead_v = row + (eye - fit_y[forehead]) / pitch;
	if (!(v0 < forehead_v && forehead_v < v1)) return character_fail(error, "The portrait needs more room for two rows of open eyes");
	for (int i = 0; i < count; i++) {
		const int v = vertices[i];
		const double px = in_chart[2 * v], py = in_chart[2 * v + 1];
		const double share = (u1 - px) / (u1 - turn), knots_x[3] = {v0, in_chart[2 * forehead + 1], v1}, knots_y[3] = {v0, forehead_v, v1};
		double x = px + margin * (share < 1 ? share : 1), y = drawing_interp(py, knots_x, knots_y, 3);
		if (p->front_vertex[v]) x = centre + fabs(fit_x[v]) / pitch, y = row + (eye - fit_y[v]) / pitch;
		if (left[v]) x = 2 * centre - x;
		mesh->vertex[v].chart[0] = x, mesh->vertex[v].chart[1] = y;
	}
	for (int i = 0; i < count; i++) {
		const int v = vertices[i];
		const double x = mesh->vertex[v].chart[0], y = mesh->vertex[v].chart[1];
		if (x < u0 - PORTRAIT_EDGE || x > u1 + PORTRAIT_EDGE || y < v0 - PORTRAIT_EDGE || y > v1 + PORTRAIT_EDGE)
			return character_fail(error, "The frontal projection exceeds the head panel");
		mesh->vertex[v].chart[0] *= PORTRAIT_ATLAS, mesh->vertex[v].chart[1] *= PORTRAIT_ATLAS;
	}
	return true;
}

/* The welded points in millimetres: the fitted vertex of each, or its rest place when no vertex of the head has it. */
static void portrait_fitted(const mesh_t *mesh, const portrait_t *p, double (*points)[3]) {
	for (int i = 0; i < p->points; i++) memcpy(points[i], p->rest[i], sizeof points[i]);
	for (int v = 0; v < p->count; v++)
		if (p->weld[v] >= 0) {
			const vec_t at = vec_scale(p->posed[v], PORTRAIT_MILLI);
			memcpy(points[p->weld[v]], at.at, sizeof at.at);
		}
	(void)mesh;
}

/* The depth of the profile: the stations move towards the ear along the measured profile. */
static bool portrait_depth(mesh_t *mesh, portrait_t *p, const rig_t *rig, int head, char error[CHARACTER_ERROR]) {
	double control[6][3], shift[6], z[6], zear, ratio, turn, ys[6], values[6], dst[PIN_COUNT][2], src[PIN_COUNT][2], pitch, worst = 0;
	portrait_fitted(mesh, p, p->target);
	for (int k = 0; k < 6; k++) {
		const pin_list_t *rows = &p->pin[PORTRAIT_PROFILE[k]];
		for (int j = 0; j < 3; j++) {
			double sum = 0;
			for (int i = 0; i < rows->count; i++) sum += p->target[rows->at[i]][j];
			control[k][j] = sum / rows->count;
		}
	}
	zear = p->target[p->ear][2];
	for (int k = 0; k < 6; k++) z[k] = p->ear_x - p->profile[k];
	ratio = (control[0][2] - zear) / z[0];
	for (int k = 0; k < 6; k++) shift[k] = PORTRAIT_SHIFT_MM * tanh((zear + ratio * z[k] - control[k][2]) / PORTRAIT_SHIFT_SOFT);
	turn = (z[1] - z[0] - PORTRAIT_TURN_GAP) * PORTRAIT_TURN_SCALE;
	turn = turn < -PORTRAIT_TURN_LIMIT ? -PORTRAIT_TURN_LIMIT : turn > PORTRAIT_TURN_LIMIT ? PORTRAIT_TURN_LIMIT : turn;
	shift[1] += turn, shift[2] += turn * PORTRAIT_TURN_LIP;
	for (int k = 0; k < 6; k++) ys[k] = control[5 - k][1], values[k] = shift[5 - k];
	for (int i = 0; i < p->points; i++) {
		const double x = p->target[i][0], y = p->target[i][1], d = p->target[i][2];
		double reach_depth = (d - PORTRAIT_REACH_DEPTH) / PORTRAIT_REACH_DEPTH_SPAN, reach_height = (control[0][1] + PORTRAIT_REACH_HEIGHT - y) / PORTRAIT_REACH_HEIGHT;
		reach_depth = reach_depth < 0 ? 0 : reach_depth > 1 ? 1 : reach_depth;
		reach_height = reach_height < 0 ? 0 : reach_height > 1 ? 1 : reach_height;
		const double envelope = exp(-(x / PORTRAIT_REACH_X) * (x / PORTRAIT_REACH_X)) * reach_depth * reach_height;
		p->delta[i][0] = p->delta[i][1] = 0;
		p->delta[i][2] = p->attached[i] ? envelope * drawing_interp(y, ys, values, 6) : 0;
	}
	if (!portrait_displace(mesh, p, rig, head, p->target, p->delta, error)) return false;
	mesh_pose(mesh, rig->bind, p->posed, NULL);
	portrait_fitted(mesh, p, p->target);
	for (size_t k = 0; k < sizeof PORTRAIT_CHECK / sizeof *PORTRAIT_CHECK; k++) {
		const pin_list_t *rows = &p->pin[PORTRAIT_CHECK[k]];
		double sx = 0, sy = 0;
		for (int i = 0; i < rows->count; i++) sx += fabs(p->target[rows->at[i]][0]), sy += fabs(p->target[rows->at[i]][1]);
		dst[k][0] = sx / rows->count, dst[k][1] = sy / rows->count;
		src[k][0] = p->drawn[PORTRAIT_CHECK[k]][0], src[k][1] = p->drawn[PORTRAIT_CHECK[k]][1];
	}
	const int last = (int)(sizeof PORTRAIT_CHECK / sizeof *PORTRAIT_CHECK) - 1;
	pitch = (dst[0][1] - dst[last][1]) / (src[last][1] - src[0][1]);
	for (int k = 0; k <= last; k++) {
		const double gx = src[k][0] * pitch, gy = src[k][1] * -pitch + (dst[0][1] + pitch * src[0][1]);
		const double error_k = sqrt((gx - dst[k][0]) * (gx - dst[k][0]) + (gy - dst[k][1]) * (gy - dst[k][1]));
		worst = error_k > worst ? error_k : worst;
	}
	if (worst > PORTRAIT_PIN_LIMIT) {
		snprintf(error, CHARACTER_ERROR, "Facial pin alignment error %.4f mm", worst);
		return false;
	}
	return true;
}

/* Each eyelid crease is a rigid point of the head, midway between its brow and its lid. */
static bool portrait_crease(mesh_t *mesh, const portrait_t *p, int head, char error[CHARACTER_ERROR]) {
	for (int c = 0; c < 2; c++) {
		const int crease = p->crease[3 * c], brow = p->crease[3 * c + 1], lid = p->crease[3 * c + 2];
		vertex_t *new_vertex, *a, *b;
		double normal[3], length;
		if (crease != p->count + c) return character_fail(error, "The eyelid creases must be the last two vertices");
		if (brow < 0 || brow >= p->count || lid < 0 || lid >= p->count) return character_fail(error, "The eyelid creases name a missing vertex");
		a = &mesh->vertex[brow], b = &mesh->vertex[lid], new_vertex = &mesh->vertex[crease];
		for (int k = 0; k < 2; k++) {
			const vertex_t *end = k ? b : a;
			if (end->holds != 1 || end->hold[0].joint != head || end->hold[0].weight != 1.f)
				return character_fail(error, "Eyelids must follow the head rigidly");
		}
		new_vertex->holds = 1;
		new_vertex->hold[0].joint = head, new_vertex->hold[0].weight = 1.f;
		for (int k = 0; k < 3; k++) {
			new_vertex->hold[0].point[k] = (float)(((double)a->hold[0].point[k] + (double)b->hold[0].point[k]) * .5);
			normal[k] = ((double)a->hold[0].normal[k] + (double)b->hold[0].normal[k]) * .5;
		}
		length = sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
		for (int k = 0; k < 3; k++) new_vertex->hold[0].normal[k] = (float)(normal[k] / length);
		for (int k = 0; k < 2; k++) new_vertex->chart[k] = (a->chart[k] + b->chart[k]) / 2;
	}
	return true;
}

static bool portrait_run(portrait_t *p, mesh_t *mesh, const rig_t *rig, const store_t *base, const spec_t *spec, char error[CHARACTER_ERROR]) {
	int vertices[MESH_VERTICES], head = rig_joint(rig, "Head"), count = 0;
	if (head < 0) return character_fail(error, "The skeleton has no Head bone");
	if (!portrait_read(p, base, spec, mesh, error) || !portrait_stated(p, spec, error) || !portrait_order(p, error)) return false;
	portrait_rim(p);
	mesh_pose(mesh, rig->bind, p->posed, NULL);
	{
		const int forehead_vertex = portrait_first(p, p->forehead), chin_vertex = portrait_first(p, p->chin);
		if (forehead_vertex < 0 || chin_vertex < 0) return character_fail(error, "The base head has no vertex for its stations");
		if (!portrait_frame(p, p->posed[forehead_vertex].y * PORTRAIT_MILLI, p->posed[chin_vertex].y * PORTRAIT_MILLI, error)) return false;
	}
	if (!portrait_jawline(p, spec, error)) return false;
	portrait_attach(p);
	if (!portrait_crown(mesh, p, head, error) || !portrait_surface(mesh, p, rig, head, error)) return false;
	mesh_pose(mesh, rig->bind, p->posed, NULL);
	bool used[MESH_VERTICES] = {false};
	mesh_used(mesh, GROUP_HEAD, used);
	for (int v = 0; v < p->count; v++)
		if (used[v]) vertices[count++] = v;
	if (!count) return character_fail(error, "The head has no vertices");
	return portrait_chart(mesh, p, vertices, count, error) && portrait_depth(mesh, p, rig, head, error) && portrait_crease(mesh, p, head, error) && portrait_unfolded(mesh, p, error);
}

static bool portrait_fit(mesh_t *mesh, const rig_t *rig, const store_t *base, const spec_t *spec, char error[CHARACTER_ERROR]) {
	portrait_t *p;
	bool ok;
	if (mesh->vertices < 3) return character_fail(error, "The body is too small for a portrait");
	if (!(p = calloc(1, sizeof *p))) return character_fail(error, "Out of memory");
	ok = portrait_run(p, mesh, rig, base, spec, error);
	free(p);
	return ok;
}
#endif
