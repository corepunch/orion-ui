#ifndef CHARACTER_YOKE_H
#define CHARACTER_YOKE_H
/* Three loops carry neck, chest and upper arms, the same in front and behind. The slope loop lies where the trapezius meets the
 * collarbone. Below it the chest is a cylinder around the whole body, arms included. Its upper loop passes over the corners of the
 * shoulders, and its lower loop runs under the chest and on around the arm. No ring lies between them. Only under the lower loop does
 * the surface part into the trunk and two arms. The armpit is the fork, one soft point on either side. This is yoke.py. */
#include "body.h"

/* sheets.panel('torso', 256) and sheets.panel('service-arm', 256): the boxes of the two panels on the 256 pixel atlas. */
#define YOKE_TORSO_LEFT 0
#define YOKE_TORSO_TOP 0
#define YOKE_TORSO_RIGHT 100
#define YOKE_TORSO_BOTTOM 232
#define YOKE_SLEEVE_LEFT 100
#define YOKE_SLEEVE_TOP 128
#define YOKE_SLEEVE_RIGHT 172
#define YOKE_EDGE 1                 /* the charts keep one pixel from the sides of their panels */
#define YOKE_CORNER 4               /* station of the shoulder corner */
#define YOKE_SLOPE_NAME "trapezius"
#define YOKE_UPPER_NAME "shoulderLoop"
#define YOKE_LOWER_NAME "chestLoop"
#define YOKE_RING (2 * MESH_LIST)   /* stations of one loop, and of a loop joined to another */
#define YOKE_BAND (4 * YOKE_RING)   /* triangles between two loops */
#define YOKE_FACES (2 * MESH_GROUP_FACES)
#define YOKE_ROUND_POINT 100000.    /* numpy rounds to 5 decimals to tell the points of a ring apart */
#define YOKE_ROUND_SPOT 1000.       /* and to 3 decimals to tell the copies of a vertex apart on the chart */
#define YOKE_LEFT_OF -.006          /* a station of a half ring lies on the left of the body beyond this x */
#define YOKE_PI 3.14159265358979323846
#define YOKE_DELTOID .34            /* where the deltoid ends on the biceps, as a station of the arm */
#define YOKE_BEND_LOW .25           /* the slope loop lies between these shares of the way to the corner */
#define YOKE_BEND_HIGH .70
#define YOKE_BEND_STEPS 40
#define YOKE_LEVEL .50              /* upper loop in the middle, on the way from the collar to the lower loop */
#define YOKE_DIP .030               /* the middle of the chest loop hangs this far under its place on the arm */
#define YOKE_SAG 1.7                /* how gently the loops rise to the arm. One is a straight line */
#define YOKE_CHEST_SHARE .70             /* corner of the chest on the lower loop, against the half width of the ribs */
#define YOKE_HOOP 2.5               /* exponent of the upper loop seen from above. Two is an ellipse */
#define YOKE_RIBS 3.2               /* the same for the chest on the lower loop */
#define YOKE_CREASE_WIDE 1.00       /* the crease: width against the ribs, depth from the chest to the arm */
#define YOKE_CREASE_DEPTH .85
#define YOKE_TIP .45                /* the corner lies this share of an arm's half width outside the joint */
#define YOKE_RISE .10               /* slope of the lower loop around the arm, in radians */
#define YOKE_AROUND .40             /* front and back of the arm, against its half width */
#define YOKE_ROOM .020              /* the sleeve keeps this much of its inner side under the armpit */
#define YOKE_LOOP_STATIONS 7        /* stations of the slope loop and of the collar that it is placed from */
#define YOKE_HOOP_STATIONS 9        /* stations of the upper loop */

/* The rings of one half of the body, in yoke.py's names. The first eleven are TRUNK. */
enum {
	YOKE_NECK, YOKE_COLLAR, YOKE_SLOPE_RING, YOKE_UPPER_RING, YOKE_PECS, YOKE_CHEST, YOKE_WAIST, YOKE_MIDRIFF, YOKE_HIPS, YOKE_HEM,
	YOKE_FOLD, YOKE_LOWER_RING, YOKE_RINGS
};
#define YOKE_TRUNK (YOKE_FOLD + 1)
static const char *const YOKE_RING_NAMES[YOKE_RINGS] = {
	"neckBase", "collarStand", YOKE_SLOPE_NAME, YOKE_UPPER_NAME, "pecs", "chest", "waist", "midriff", "hips", "hem", "fold", YOKE_LOWER_NAME};
/* Sections that are replaced by the loops. Their names start with these. */
static const char *const YOKE_DROPPED[] = {"trapezius", "shoulders", "deltoids", "pecs", "armWidth"};
/* Sections of the faces that are removed, and the sections of the arms that are read for them. */
static const char *const YOKE_GONE[] = {"collarStand", YOKE_SLOPE_NAME, "shoulders", "deltoids", "pecs", "chest", "armWidthL", "armWidthR"};

typedef struct {
	int way;                                    /* 1 on the left, -1 on the right */
	bool has[YOKE_RINGS];
	int order[YOKE_RINGS], orders;              /* the rings in the order in which Python's dict holds them */
	int count[YOKE_RINGS], ring[YOKE_RINGS][YOKE_RING]; /* welds */
	int arm[YOKE_RING], arms;
	bool rear[MESH_VERTICES];                   /* welds of the second half of a ring: the back */
} yoke_side_t;

typedef struct { int key, face[3]; } yoke_tri_t; /* key 0: the torso, 1: the service arm. Corners as yoke.py gives them */
typedef struct { int group, station; double spot[2]; int index; } yoke_fresh_t;
typedef struct { double row; vec_t outer, inner; } yoke_below_t;

typedef struct {
	vec_t points[MESH_VERTICES], standing[MESH_VERTICES], place[MESH_VERTICES], spot[MESH_VERTICES];
	int source[MESH_VERTICES], twin[MESH_VERTICES], to[MESH_VERTICES], stay[MESH_VERTICES], rank[MESH_VERTICES];
	bool used[MESH_VERTICES], gone[MESH_VERTICES], capw[MESH_VERTICES], mark[MESH_VERTICES], rim[2][MESH_VERTICES];
	double torso[MESH_VERTICES][2][2], sleeve[MESH_VERTICES][2][2];
	bool torso_has[MESH_VERTICES][2], sleeve_has[MESH_VERTICES][2];
	yoke_side_t side[2];                        /* left, then right */
	yoke_fresh_t fresh[MESH_VERTICES];
	int fresh_count;
	yoke_tri_t faces[YOKE_FACES];
	int face_count;
	int made[2][MESH_GROUP_FACES][3], made_count[2];
	list_t sections[MESH_LISTS];
	int section_count;
} yoke_work_t;

static int yoke_weld(const mesh_t *mesh, int vertex) { return mesh->vertex[vertex].weld; }
static int yoke_side_index(int way) { return way > 0 ? 0 : 1; }

static bool yoke_missing(char error[CHARACTER_ERROR], const char *name) {
	snprintf(error, CHARACTER_ERROR, "The body has no section %s", name);
	return false;
}

/* numpy.round(value, decimals) with `scale` = 10 ** decimals. */
static double yoke_round(double value, double scale) { return nearbyint(value * scale) / scale; }

static bool yoke_same_place(vec_t a, vec_t b) {
	for (int k = 0; k < 3; k++)
		if (yoke_round(a.at[k], YOKE_ROUND_POINT) != yoke_round(b.at[k], YOKE_ROUND_POINT)) return false;
	return true;
}

/* Half of a ring from the middle of the chest to the middle of the back, as half() in yoke.py. `mirror` flips the x of the points. */
static int yoke_half_side(const vec_t *points, const list_t *ring, bool mirror, int *out, char error[CHARACTER_ERROR]) {
	vec_t place[MESH_LIST];
	int keep[MESH_LIST], kept = 0, first = -1, starts = 0;
	bool left[MESH_LIST];
	for (int i = 0; i < ring->count; i++) {
		vec_t p = points[ring->at[i]];
		if (mirror) p.x = -p.x;
		bool again = false;
		for (int j = 0; j < kept && !again; j++) again = yoke_same_place(place[j], p);
		if (again) continue;
		place[kept] = p;
		keep[kept++] = ring->at[i];
	}
	for (int i = 0; i < kept; i++) left[i] = place[i].x > YOKE_LEFT_OF;
	for (int i = 0; i < kept; i++)
		if (left[i] && !left[(i + kept - 1) % kept]) starts++, first = i;
	if (starts != 1) {
		character_fail(error, "A ring of the trunk is not one loop around the body");
		return 0;
	}
	int n = 0;
	for (int j = 0; j < kept; j++) {
		const int i = (j + first) % kept;
		if (left[i]) out[n++] = keep[i];
	}
	if (points[out[0]].z > points[out[n - 1]].z) return n;
	for (int i = 0, j = n - 1; i < j; i++, j--) {
		const int swap = out[i];
		out[i] = out[j], out[j] = swap;
	}
	return n;
}

static int yoke_half(const vec_t *points, const list_t *ring, int *out, char error[CHARACTER_ERROR]) {
	return yoke_half_side(points, ring, false, out, error);
}

/* Cumulative distances along a line of points: `_arc` in yoke.py. */
static void yoke_arc(const vec_t *spots, int n, double *arc) {
	if (n > 0) arc[0] = 0;
	for (int i = 1; i < n; i++) arc[i] = arc[i - 1] + vec_length(vec_sub(spots[i], spots[i - 1]));
}

static void yoke_spots(const yoke_work_t *w, const int *welds, int n, vec_t *out) {
	for (int i = 0; i < n; i++) out[i] = w->place[welds[i]];
}

/* Station `i` of a ring read from its start, or from its end when `reverse`. */
static int yoke_at(const int *ring, int n, bool reverse, int i) { return ring[reverse ? n - 1 - i : i]; }

static bool yoke_emit(int (*out)[3], int *count, bool swap, int a, int b, int c) {
	if (*count == YOKE_BAND) return false;
	out[*count][0] = a, out[*count][1] = swap ? c : b, out[*count][2] = swap ? b : c;
	(*count)++;
	return true;
}

/* Triangles between two half rings, as band() in yoke.py: the first half, then the second half with its last two corners swapped. */
static bool yoke_band(const int *upper, int nu, const int *lower, int nl, int (*out)[3], int *count, char error[CHARACTER_ERROR]) {
	const int extra = nl - nu, ridge = nu / 2;
	if ((extra != 0 && extra != 2) || nu % 2 == 0) {
		snprintf(error, CHARACTER_ERROR, "Cannot join half rings of %d and %d stations", nu, nl);
		return false;
	}
	const char *full = "The trunk has too many triangles between two loops";
	*count = 0;
	for (int pass = 0; pass < 2; pass++) {
		const bool reverse = pass == 1;
		for (int k = 0; k < ridge; k++) {
			int j = k;
			if (extra && k == ridge - 1) {
				if (!yoke_emit(out, count, reverse, yoke_at(lower, nl, reverse, k), yoke_at(lower, nl, reverse, k + 1), yoke_at(upper, nu, reverse, k)))
					return character_fail(error, full);
				j = k + 1;
			}
			if (!yoke_emit(out, count, reverse, yoke_at(lower, nl, reverse, j), yoke_at(lower, nl, reverse, j + 1), yoke_at(upper, nu, reverse, k + 1)) ||
			    !yoke_emit(out, count, reverse, yoke_at(lower, nl, reverse, j), yoke_at(upper, nu, reverse, k + 1), yoke_at(upper, nu, reverse, k)))
				return character_fail(error, full);
		}
	}
	return true;
}

/* Sets a ring of a side. A ring that is set again keeps its place in the order, as a dict does. */
static bool yoke_put(yoke_side_t *side, int ring, const int *welds, int count, char error[CHARACTER_ERROR]) {
	if (count > YOKE_RING) return character_fail(error, "A ring of the body has too many stations");
	if (!side->has[ring]) side->order[side->orders++] = ring, side->has[ring] = true;
	side->count[ring] = count;
	memcpy(side->ring[ring], welds, sizeof(int) * (size_t)count);
	return true;
}

/* A section of the mesh as the welds of its half ring, mirrored for the right side. */
static bool yoke_half_welds(const yoke_work_t *w, const mesh_t *mesh, const list_t *list, int way, int *welds, int *count, char error[CHARACTER_ERROR]) {
	int half[MESH_LIST];
	const int n = yoke_half_side(w->points, list, way < 0, half, error);
	if (!n) return false;
	for (int i = 0; i < n; i++) welds[i] = yoke_weld(mesh, half[i]);
	*count = n;
	return true;
}

/* The loops of the arm when the mesh has no chest loop of its own: the upper loop is the deltoids, and the arm is
 * split at its innermost station. Sets the arm in the order of yoke.py. */
static bool yoke_side_loops(yoke_work_t *w, const mesh_t *mesh, yoke_side_t *side, const list_t *armwidth, int way, char error[CHARACTER_ERROR]) {
	const int na = armwidth->count;
	int arm[YOKE_RING], rotated[YOKE_RING], welds[YOKE_RING], n = 0;
	if (na < 2) return character_fail(error, "The sleeve has too few stations on its arm");
	for (int i = 0; i < na; i++) arm[i] = yoke_weld(mesh, armwidth->at[i]);
	for (int i = 0; i < na; i++) w->spot[arm[i]] = w->points[armwidth->at[i]];
	int inner = 0;
	for (int i = 1; i < na; i++)
		if (w->spot[arm[i]].y < w->spot[arm[inner]].y) inner = i;
	for (int i = 0; i < na; i++) rotated[i] = arm[(i + inner) % na];
	memcpy(arm, rotated, sizeof(int) * (size_t)na);
	if (w->spot[arm[1]].z < w->spot[arm[na - 1]].z) {
		rotated[0] = arm[0];
		for (int i = 1; i < na; i++) rotated[i] = arm[na - i];
		memcpy(arm, rotated, sizeof(int) * (size_t)na);
	}
	memcpy(side->arm, arm, sizeof(int) * (size_t)na);
	side->arms = na;

	const list_t *deltoids = mesh_section(mesh, "deltoids");
	if (!deltoids) return yoke_missing(error, "deltoids");
	if (!yoke_half_welds(w, mesh, deltoids, way, welds, &n, error) || !yoke_put(side, YOKE_UPPER_RING, welds, n, error)) return false;
	if (!side->has[YOKE_PECS]) return yoke_missing(error, "pecs");
	int under[YOKE_RING];
	const int nu = side->count[YOKE_PECS];
	memcpy(under, side->ring[YOKE_PECS], sizeof(int) * (size_t)nu);
	n = 0;
	for (int i = 0; i < nu && i < 2; i++) welds[n++] = under[i];
	for (int i = 1; i < na; i++) welds[n++] = arm[i];
	for (int i = nu > 2 ? nu - 2 : 0; i < nu; i++) welds[n++] = under[i];
	if (!yoke_put(side, YOKE_LOWER_RING, welds, n, error)) return false;
	n = 0;
	for (int i = 0; i < nu && i < 2; i++) welds[n++] = under[i];
	welds[n++] = arm[1], welds[n++] = arm[0], welds[n++] = arm[na - 1];
	for (int i = nu > 2 ? nu - 2 : 0; i < nu; i++) welds[n++] = under[i];
	return yoke_put(side, YOKE_PECS, welds, n, error);
}

static bool yoke_side_build(yoke_work_t *w, const mesh_t *mesh, int way, char error[CHARACTER_ERROR]) {
	yoke_side_t *side = &w->side[yoke_side_index(way)];
	const char letter = way > 0 ? 'L' : 'R';
	char name[RIG_NAME];
	int welds[YOKE_RING], n = 0;
	memset(side, 0, sizeof *side);
	side->way = way;
	for (int r = 0; r < YOKE_TRUNK; r++) {
		const list_t *list = mesh_section(mesh, YOKE_RING_NAMES[r]);
		if (!list) continue;
		if (!yoke_half_welds(w, mesh, list, way, welds, &n, error) || !yoke_put(side, r, welds, n, error)) return false;
	}
	snprintf(name, sizeof name, "socket%c", letter);
	const list_t *socket = mesh_section(mesh, name);
	if (!socket) return yoke_missing(error, name);
	n = 0;
	for (int i = 1; i < socket->count; i++) welds[n++] = yoke_weld(mesh, socket->at[i]);
	if (!yoke_put(side, YOKE_FOLD, welds, n, error)) return false;
	snprintf(name, sizeof name, "armWidth%c", letter);
	const list_t *armwidth = mesh_section(mesh, name);
	if (!armwidth) return yoke_missing(error, name);
	if (mesh_section(mesh, YOKE_UPPER_NAME)) {
		const list_t *lower = mesh_section(mesh, YOKE_LOWER_NAME);
		if (!lower) return yoke_missing(error, YOKE_LOWER_NAME);
		if (!yoke_half_welds(w, mesh, lower, way, welds, &n, error) || !yoke_put(side, YOKE_LOWER_RING, welds, n, error)) return false;
		side->arms = armwidth->count;
		for (int i = 0; i < armwidth->count; i++) side->arm[i] = yoke_weld(mesh, armwidth->at[i]);
	} else if (!yoke_side_loops(w, mesh, side, armwidth, way, error)) {
		return false;
	}
	memset(side->rear, 0, sizeof side->rear);
	for (int k = 0; k < side->orders; k++) {
		const int r = side->order[k];
		for (int j = side->count[r] / 2 + 1; j < side->count[r]; j++) side->rear[side->ring[r][j]] = true;
	}
	return true;
}

/* Sets a vertex of the chart: the torso of a side, or the service arm. */
static void yoke_torso_put(yoke_work_t *w, int weld, bool behind, double x, double y) {
	w->torso[weld][behind][0] = x, w->torso[weld][behind][1] = y, w->torso_has[weld][behind] = true;
}

static void yoke_sleeve_put(yoke_work_t *w, int weld, bool behind, double x, double y) {
	w->sleeve[weld][behind][0] = x, w->sleeve[weld][behind][1] = y, w->sleeve_has[weld][behind] = true;
}

/* Section_u of torso_uv.py: a half section from the placket, in a chart of fixed width. */
static bool yoke_section_u(const double *lengths, int n, double width, double scale, double protected, double *out, char error[CHARACTER_ERROR]) {
	if (n < 1 || lengths[0] != 0) return character_fail(error, "Section distances must increase from the centre");
	for (int i = 1; i < n; i++)
		if (lengths[i - 1] >= lengths[i]) return character_fail(error, "Section distances must increase from the centre");
	if (!(0 < protected && protected < lengths[n - 1]) || !(0 < scale * protected && scale * protected < width))
		return character_fail(error, "Move the side seam beyond the chest details");
	const double edge = protected * scale;
	for (int i = 0; i < n; i++)
		out[i] = lengths[i] <= protected ? lengths[i] * scale : edge + (lengths[i] - protected) * (width - edge) / (lengths[n - 1] - protected);
	return true;
}

/* Half ring of a ring of the side, from the middle to the back or from the back to the middle: `part` in yoke.py. */
static int yoke_part(const yoke_side_t *side, int ring, bool behind, int *out) {
	const int n = side->count[ring];
	int h = n / 2 + 1;
	if (h > n) h = n;
	for (int j = 0; j < h; j++) out[j] = side->ring[ring][behind ? n - 1 - j : j];
	return h;
}

/* Chart of the torso: `_torso_chart` in yoke.py. */
static bool yoke_torso_chart(yoke_work_t *w, char error[CHARACTER_ERROR]) {
	const yoke_side_t *side = &w->side[0];
	const double width = (YOKE_TORSO_RIGHT - YOKE_TORSO_LEFT) / 2. - YOKE_EDGE, fold = (YOKE_TORSO_TOP + YOKE_TORSO_BOTTOM) / 2.;
	const double middle_reach = YOKE_TORSO_BOTTOM - 1., top_reach = YOKE_TORSO_TOP + 1.;
	int names[YOKE_TRUNK], nn = 0, index[YOKE_RINGS];
	for (int r = 0; r < YOKE_RINGS; r++) index[r] = -1;
	for (int r = 0; r < YOKE_TRUNK; r++)
		if (side->has[r]) index[r] = nn, names[nn++] = r;
	if (nn < 2) return character_fail(error, "The trunk has too few rings");
	for (int r = 0; r < YOKE_RINGS; r++)
		if (!side->has[r] && (r == YOKE_UPPER_RING || r == YOKE_PECS || r == YOKE_CHEST)) return yoke_missing(error, YOKE_RING_NAMES[r]);
	if (side->count[YOKE_COLLAR] < 4) return character_fail(error, "The trunk has too few stations at the collar");
	double rows[2][YOKE_TRUNK], collar[2][2];
	vec_t spots[YOKE_RING];
	double arc[YOKE_RING];
	int ring[YOKE_RING], first[YOKE_TRUNK];
	for (int b = 0; b < 2; b++) {
		const bool behind = b == 1;
		const double end = behind ? top_reach : middle_reach;
		for (int j = 0; j < nn; j++) {
			if (yoke_part(side, names[j], behind, ring) < 1) return character_fail(error, "A ring of the trunk is empty");
			first[j] = ring[0];
		}
		yoke_spots(w, first, nn, spots);
		yoke_arc(spots, nn, arc);
		const double total = arc[nn - 1], scale = fabs(end - fold) / total, sign = end - fold > 0 ? 1. : -1.;
		for (int j = 0; j < nn; j++) rows[b][j] = fold + (end - fold) * arc[j] / total;
		for (int j = 3; j < nn; j++) {
			const int loop = names[j];
			const bool pair = loop == YOKE_UPPER_RING || loop == YOKE_PECS;
			int n = yoke_part(side, loop, behind, ring);
			if (pair && n > 3) n = 3;
			if (n < 2) return character_fail(error, "A loop of the trunk has too few stations");
			yoke_spots(w, ring, n, spots);
			yoke_arc(spots, n, arc);
			double firm = scale;
			const double limit = .8 * width / arc[n - 2];
			if (limit < firm) firm = limit;
			double xs[YOKE_RING];
			if (!yoke_section_u(arc, n, width, firm, arc[n - 2], xs, error)) return false;
			for (int i = 0; i < n; i++) {
				const double rise = pair ? w->place[ring[i]].y - w->place[ring[0]].y : 0.;
				yoke_torso_put(w, ring[i], behind, xs[i], rows[b][j] - sign * rise * scale);
			}
		}
		const int pecs = index[YOKE_PECS], chest = index[YOKE_CHEST];
		int upper[YOKE_RING], trunk[YOKE_RING], body[YOKE_RING];
		const int nu = yoke_part(side, YOKE_UPPER_RING, behind, upper), nt = yoke_part(side, YOKE_PECS, behind, trunk);
		const int nc = yoke_part(side, YOKE_CHEST, behind, body);
		if (nt < 4 || nc < 1) return character_fail(error, "The chest of the trunk has too few stations");
		int hole[YOKE_RING], nh = 0;
		for (int i = nu - 1; i >= 2; i--) hole[nh++] = upper[i];
		hole[nh++] = trunk[2];
		yoke_spots(w, hole, nh, spots);
		yoke_arc(spots, nh, arc);
		for (int k = 0; k + 1 < nh; k++) {
			const double t = arc[k] / arc[nh - 1];
			yoke_torso_put(w, hole[k], behind, width, fold + t * (rows[b][pecs] - fold));
		}
		const int pit[3] = {trunk[2], trunk[3], body[nc - 1]};
		double depth[3];
		yoke_spots(w, pit, 3, spots);
		yoke_arc(spots, 3, depth);
		yoke_torso_put(w, trunk[3], behind, width, rows[b][pecs] + depth[1] / depth[2] * (rows[b][chest] - rows[b][pecs]));
		for (int j = 0; j < 2; j++) {
			const int n = yoke_part(side, names[j], behind, ring);
			if (n < 1) return character_fail(error, "A ring of the trunk is empty");
			yoke_spots(w, ring, n, spots);
			yoke_arc(spots, n, arc);
			collar[j][b] = arc[n - 1] * scale;
		}
	}
	const double slit = (collar[0][0] + collar[0][1]) / 2., stand = (collar[1][0] + collar[1][1]) / 2.;
	const double slit_low = stand - 3. < slit ? stand - 3. : slit;
	if (side->count[YOKE_SLOPE_RING] < 4 || side->count[YOKE_UPPER_RING] <= YOKE_CORNER)
		return character_fail(error, "The slope of the trunk has too few stations");
	const vec_t near = w->place[side->ring[YOKE_COLLAR][3]], bend = w->place[side->ring[YOKE_SLOPE_RING][3]];
	const vec_t far = w->place[side->ring[YOKE_UPPER_RING][YOKE_CORNER]];
	const double before = vec_length(vec_sub(bend, near)), after = vec_length(vec_sub(far, bend));
	const double reach[3] = {slit_low, stand, stand + (width - stand) * before / (before + after)};
	for (int b = 0; b < 2; b++) {
		const bool behind = b == 1;
		for (int j = 0; j < 3 && j < nn; j++) {
			const int n = yoke_part(side, names[j], behind, ring);
			yoke_spots(w, ring, n, spots);
			yoke_arc(spots, n, arc);
			const double step = n > 1 ? (YOKE_PI / 2) / (n - 1) : 0.;
			for (int i = 0; i < n; i++) {
				const double turn = i == n - 1 && n > 1 ? YOKE_PI / 2 : i * step;
				yoke_torso_put(w, ring[i], behind, arc[i] / arc[n - 1] * reach[j], fold + (rows[b][j] - fold) * sqrt(cos(turn)));
			}
		}
	}
	return true;
}

static int yoke_twin(const yoke_work_t *w, int station) { return w->twin[station] >= 0 ? w->twin[station] : station; }

/* The point of the sleeve's chart that a station of the arm takes: `_sleeve_chart` in yoke.py. */
static bool yoke_sleeve_chart(yoke_work_t *w, const yoke_side_t *side, const yoke_below_t *below, char error[CHARACTER_ERROR]) {
	const double left = YOKE_SLEEVE_LEFT + YOKE_EDGE, top = YOKE_SLEEVE_TOP + YOKE_EDGE, right = YOKE_SLEEVE_RIGHT - YOKE_EDGE;
	const int nu = side->count[YOKE_UPPER_RING], na = side->arms;
	if (!side->has[YOKE_UPPER_RING]) return yoke_missing(error, YOKE_UPPER_NAME);
	const int ncap = nu > 4 ? nu - 4 : 0;
	const int *cap = side->ring[YOKE_UPPER_RING] + 2, *arm = side->arm;
	if (ncap < 3 || na < 4) return character_fail(error, "The sleeve has too few stations");
	vec_t spots[YOKE_RING];
	double arc[YOKE_RING];
	yoke_spots(w, cap, ncap, spots);
	yoke_arc(spots, ncap, arc);
	for (int i = 0; i < ncap; i++) yoke_sleeve_put(w, cap[i], false, left + arc[i] / arc[ncap - 1] * (right - left), top);
	int girth_ring[YOKE_RING + 1];
	for (int i = 0; i < na; i++) girth_ring[i] = arm[i];
	girth_ring[na] = arm[0];
	yoke_spots(w, girth_ring, na + 1, spots);
	yoke_arc(spots, na + 1, arc);
	const vec_t *p = w->place;
	const double drop = vec_length(vec_sub(p[cap[2]], p[arm[3]]));
	const double rest = vec_length(vec_sub(p[arm[3]], below->outer));
	const double level = top + (below->row - top) * drop / (drop + rest);
	const double ratio = vec_length(vec_sub(p[arm[0]], p[arm[1]])) / vec_length(vec_sub(p[arm[1]], below->inner));
	const double hang = level + (below->row - level) * (ratio < .5 ? ratio : .5);
	for (int k = 1; k < na; k++) yoke_sleeve_put(w, arm[k], false, left + arc[k] / arc[na] * (right - left), level);
	yoke_sleeve_put(w, arm[1], false, left, level);
	yoke_sleeve_put(w, arm[na - 1], false, right, level);
	yoke_sleeve_put(w, arm[0], false, left, hang);
	yoke_sleeve_put(w, arm[0], true, right, hang);
	return true;
}

/* The ring of the forearm at the sleeve's end: its row on the chart and its outermost and innermost points. `_below` in yoke.py. */
static bool yoke_below(yoke_work_t *w, const mesh_t *mesh, yoke_below_t *below, char error[CHARACTER_ERROR]) {
	const list_t *pair = mesh_section(mesh, "forearmPairL");
	if (!pair) return yoke_missing(error, "forearmPairL");
	memset(w->mark, 0, sizeof w->mark);
	for (int f = 0; f < mesh->faces[GROUP_SLEEVE]; f++)
		for (int k = 0; k < 3; k++) w->mark[mesh->face[GROUP_SLEEVE][f][k]] = true;
	int ring[MESH_VERTICES], n = 0;
	for (int v = 0; v < mesh->vertices; v++) {
		if (!w->mark[v]) continue;
		bool on = false;
		for (int k = 0; k < pair->count && !on; k++) on = vec_length(vec_sub(w->standing[pair->at[k]], w->standing[v])) < 1e-6;
		if (on) ring[n++] = v;
	}
	if (n == 0) return character_fail(error, "The sleeve has no ring at the forearm");
	double row = 0;
	for (int i = 0; i < n; i++) row += mesh->vertex[ring[i]].chart[1];
	int high = 0, low = 0;
	for (int i = 1; i < n; i++) {
		if (w->standing[ring[i]].x > w->standing[ring[high]].x) high = i;
		if (w->standing[ring[i]].x < w->standing[ring[low]].x) low = i;
	}
	below->row = row / n;
	below->outer = w->standing[ring[high]];
	below->inner = w->standing[ring[low]];
	return true;
}

static bool yoke_push(yoke_work_t *w, int way, int key, int a, int b, int c, char error[CHARACTER_ERROR]) {
	if (w->face_count == YOKE_FACES) return character_fail(error, "The trunk has too many triangles");
	yoke_tri_t *t = &w->faces[w->face_count++];
	t->key = key;
	t->face[0] = a, t->face[1] = way > 0 ? b : c, t->face[2] = way > 0 ? c : b;
	return true;
}

static bool yoke_push_band(yoke_work_t *w, int way, const int *upper, int nu, const int *lower, int nl, char error[CHARACTER_ERROR]) {
	int tri[YOKE_BAND][3], n = 0;
	if (!yoke_band(upper, nu, lower, nl, tri, &n, error)) return false;
	for (int i = 0; i < n; i++)
		if (!yoke_push(w, way, 0, tri[i][0], tri[i][1], tri[i][2], error)) return false;
	return true;
}

/* The triangles of one side: `faces()` in yoke.py. Key 1 is the service arm, where all corners lie on the cap of the sleeve. */
static bool yoke_side_faces(yoke_work_t *w, const yoke_side_t *side, char error[CHARACTER_ERROR]) {
	static const int NEEDED[] = {YOKE_COLLAR, YOKE_SLOPE_RING, YOKE_UPPER_RING, YOKE_LOWER_RING, YOKE_PECS, YOKE_CHEST};
	for (size_t k = 0; k < sizeof NEEDED / sizeof *NEEDED; k++)
		if (!side->has[NEEDED[k]]) return yoke_missing(error, YOKE_RING_NAMES[NEEDED[k]]);
	const int *collar = side->ring[YOKE_COLLAR], *slope = side->ring[YOKE_SLOPE_RING], *upper = side->ring[YOKE_UPPER_RING];
	const int *lower = side->ring[YOKE_LOWER_RING], *pecs = side->ring[YOKE_PECS], *chest = side->ring[YOKE_CHEST];
	const int nc = side->count[YOKE_COLLAR], ns = side->count[YOKE_SLOPE_RING], nu = side->count[YOKE_UPPER_RING];
	const int nl = side->count[YOKE_LOWER_RING], np = side->count[YOKE_PECS], nk = side->count[YOKE_CHEST];
	w->face_count = 0;
	if (!yoke_push_band(w, side->way, collar, nc, slope, ns, error) || !yoke_push_band(w, side->way, slope, ns, upper, nu, error)) return false;
	memset(w->capw, 0, sizeof w->capw);
	for (int i = 2; i + 2 < nu; i++) w->capw[upper[i]] = true;
	for (int i = 2; i + 2 < nl; i++) w->capw[lower[i]] = true;
	int tri[YOKE_BAND][3], n = 0;
	if (!yoke_band(upper, nu, lower, nl, tri, &n, error)) return false;
	for (int i = 0; i < n; i++) {
		const bool sleeve = w->capw[tri[i][0]] && w->capw[tri[i][1]] && w->capw[tri[i][2]];
		if (!yoke_push(w, side->way, sleeve, tri[i][0], tri[i][1], tri[i][2], error)) return false;
	}
	return yoke_push_band(w, side->way, pecs, np, chest, nk, error);
}

static bool yoke_vertex(yoke_work_t *w, mesh_t *mesh, int group, int station, double x, double y, int *index, char error[CHARACTER_ERROR]) {
	const double rx = yoke_round(x, YOKE_ROUND_SPOT), ry = yoke_round(y, YOKE_ROUND_SPOT);
	for (int f = 0; f < w->fresh_count; f++) {
		const yoke_fresh_t *fresh = &w->fresh[f];
		if (fresh->group == group && fresh->station == station && fresh->spot[0] == rx && fresh->spot[1] == ry) {
			*index = fresh->index;
			return true;
		}
	}
	if (station < 0 || station >= MESH_VERTICES || w->source[station] < 0) return character_fail(error, "A station of the trunk has no vertex");
	if (mesh->vertices == MESH_VERTICES) return character_fail(error, "The body has too many vertices");
	const int v = mesh->vertices;
	mesh->vertex[v] = mesh->vertex[w->source[station]];
	mesh->vertex[v].weld = station;
	mesh->vertex[v].chart[0] = x, mesh->vertex[v].chart[1] = y;
	w->fresh[w->fresh_count++] = (yoke_fresh_t){group, station, {rx, ry}, v};
	mesh->vertices++;
	*index = v;
	return true;
}

static int yoke_face_side(const yoke_work_t *w, const int *face) {
	return (w->points[face[0]].x + w->points[face[1]].x + w->points[face[2]].x) / 3. > 0 ? 0 : 1;
}

static bool yoke_all_gone(const yoke_work_t *w, const mesh_t *mesh, const int *face) {
	for (int k = 0; k < 3; k++)
		if (!w->gone[yoke_weld(mesh, face[k])]) return false;
	return true;
}

static bool yoke_torso_known(const yoke_work_t *w, int station) {
	const int t = yoke_twin(w, station);
	return w->torso_has[t][0] || w->torso_has[t][1];
}

static bool yoke_torso_spot(const yoke_work_t *w, int way, int station, bool behind, double *x, double *y, char error[CHARACTER_ERROR]) {
	const int t = yoke_twin(w, station);
	if (!w->torso_has[t][behind]) return character_fail(error, "A face of the trunk has a station outside its rings");
	*x = (YOKE_TORSO_LEFT + YOKE_TORSO_RIGHT) / 2. + way * w->torso[t][behind][0];
	*y = w->torso[t][behind][1];
	return true;
}

static bool yoke_sleeve_spot(const yoke_work_t *w, int station, bool behind, double *x, double *y, char error[CHARACTER_ERROR]) {
	if (!w->sleeve_has[station][behind]) return character_fail(error, "A station of the sleeve has no place on the chart");
	*x = w->sleeve[station][behind][0];
	*y = w->sleeve[station][behind][1];
	return true;
}

static bool yoke_add_made(yoke_work_t *w, int group, const int *corners, char error[CHARACTER_ERROR]) {
	if (w->made_count[group] == MESH_GROUP_FACES) return character_fail(error, "The body has too many triangles");
	memcpy(w->made[group][w->made_count[group]++], corners, sizeof(int) * 3);
	return true;
}

/* The faces that stay, and the faces of the loops: `simplify` in yoke.py. Fills the groups of the torso and the sleeve. */
static bool yoke_faces(yoke_work_t *w, mesh_t *mesh, char error[CHARACTER_ERROR]) {
	const double seam = (YOKE_SLEEVE_LEFT + YOKE_SLEEVE_RIGHT) / 2.;
	for (int f = 0; f < mesh->faces[GROUP_TORSO]; f++) {
		const int *v = mesh->face[GROUP_TORSO][f];
		if (yoke_all_gone(w, mesh, v)) continue;
		int s[3], corners[3];
		for (int k = 0; k < 3; k++) s[k] = yoke_weld(mesh, v[k]);
		const int side = yoke_face_side(w, v);
		const bool behind = w->side[side].rear[s[0]] || w->side[side].rear[s[1]] || w->side[side].rear[s[2]];
		for (int k = 0; k < 3; k++)
			if (!yoke_torso_known(w, s[k])) return character_fail(error, "A face of the trunk has a station outside its rings");
		for (int k = 0; k < 3; k++) {
			double x, y;
			if (!yoke_torso_spot(w, w->side[side].way, s[k], behind, &x, &y, error) || !yoke_vertex(w, mesh, 0, s[k], x, y, &corners[k], error)) return false;
		}
		if (!yoke_add_made(w, 0, corners, error)) return false;
	}
	for (int f = 0; f < mesh->faces[GROUP_SLEEVE]; f++) {
		const int *v = mesh->face[GROUP_SLEEVE][f];
		if (yoke_all_gone(w, mesh, v)) continue;
		const int side = yoke_face_side(w, v);
		const double chart = (mesh->vertex[v[0]].chart[0] + mesh->vertex[v[1]].chart[0] + mesh->vertex[v[2]].chart[0]) / 3.;
		const bool far = chart > seam;
		int corners[3];
		for (int k = 0; k < 3; k++) {
			const int s = yoke_weld(mesh, v[k]);
			if (!w->rim[side][s]) {
				corners[k] = v[k];
				continue;
			}
			const int t = yoke_twin(w, s);
			const bool behind = far && t == w->side[0].arm[0];
			double x, y;
			if (!yoke_sleeve_spot(w, t, behind, &x, &y, error) || !yoke_vertex(w, mesh, 1, s, x, y, &corners[k], error)) return false;
		}
		if (!yoke_add_made(w, 1, corners, error)) return false;
	}
	for (int si = 0; si < 2; si++) {
		if (!yoke_side_faces(w, &w->side[si], error)) return false;
		for (int f = 0; f < w->face_count; f++) {
			const yoke_tri_t *tri = &w->faces[f];
			const yoke_side_t *side = &w->side[si];
			int corners[3];
			if (tri->key == 0) {
				const bool behind = side->rear[tri->face[0]] || side->rear[tri->face[1]] || side->rear[tri->face[2]];
				for (int k = 0; k < 3; k++) {
					double x, y;
					if (!yoke_torso_spot(w, side->way, tri->face[k], behind, &x, &y, error) || !yoke_vertex(w, mesh, 0, tri->face[k], x, y, &corners[k], error))
						return false;
				}
				if (!yoke_add_made(w, 0, corners, error)) return false;
			} else {
				for (int k = 0; k < 3; k++) {
					double x, y;
					const int t = yoke_twin(w, tri->face[k]);
					if (!yoke_sleeve_spot(w, t, false, &x, &y, error) || !yoke_vertex(w, mesh, 1, tri->face[k], x, y, &corners[k], error)) return false;
				}
				if (!yoke_add_made(w, 1, corners, error)) return false;
			}
		}
	}
	mesh->faces[GROUP_TORSO] = w->made_count[0];
	memcpy(mesh->face[GROUP_TORSO], w->made[0], sizeof(int) * 3 * (size_t)w->made_count[0]);
	mesh->faces[GROUP_SLEEVE] = w->made_count[1];
	memcpy(mesh->face[GROUP_SLEEVE], w->made[1], sizeof(int) * 3 * (size_t)w->made_count[1]);
	return true;
}

/* The first vertex of a weld once the faces are compacted. Sections name welds through it. */
static bool yoke_weld_index(const yoke_work_t *w, int weld, int *out, char error[CHARACTER_ERROR]) {
	if (weld < 0 || weld >= MESH_VERTICES || w->stay[weld] < 0) return character_fail(error, "A section of the body lost a station");
	*out = w->stay[weld];
	return true;
}

/* The new number of an old vertex. One that no face uses takes the first copy of its weld, as a section does in yoke.py. */
static bool yoke_index_of(const yoke_work_t *w, const mesh_t *mesh, int vertex, int *out, char error[CHARACTER_ERROR]) {
	if (w->to[vertex] >= 0) {
		*out = w->to[vertex];
		return true;
	}
	return yoke_weld_index(w, yoke_weld(mesh, vertex), out, error);
}

static bool yoke_dropped(const char *name) {
	for (size_t k = 0; k < sizeof YOKE_DROPPED / sizeof *YOKE_DROPPED; k++)
		if (!strncmp(name, YOKE_DROPPED[k], strlen(YOKE_DROPPED[k]))) return true;
	return false;
}

/* Sets a section of the new list. A section that is set again keeps its place, as `rings.update` does. */
static bool yoke_list_put(yoke_work_t *w, const char *name, const int *at, int count, char error[CHARACTER_ERROR]) {
	list_t *list = NULL;
	for (int i = 0; i < w->section_count && !list; i++)
		if (!strcmp(w->sections[i].name, name)) list = &w->sections[i];
	if (!list) {
		if (w->section_count == MESH_LISTS || strlen(name) >= RIG_NAME) return character_fail(error, "A section of the body does not fit");
		list = &w->sections[w->section_count++];
		*list = (list_t){0};
		snprintf(list->name, sizeof list->name, "%s", name);
	}
	if (count > MESH_LIST) return character_fail(error, "A section of the body has too many stations");
	list->count = count;
	memcpy(list->at, at, sizeof(int) * (size_t)count);
	return true;
}

/* Drops the vertices that no face uses, renumbers the sections and the anchors, and numbers the welds again. */
static bool yoke_compact(yoke_work_t *w, mesh_t *mesh, char error[CHARACTER_ERROR]) {
	const int total = mesh->vertices;
	const yoke_side_t *left = &w->side[0], *right = &w->side[1];
	memset(w->used, 0, sizeof w->used);
	for (int g = 0; g < GROUPS; g++) mesh_used(mesh, g, w->used);
	int count = 0;
	for (int i = 0; i < total; i++) w->to[i] = w->used[i] ? count++ : -1;
	for (int i = 0; i < total; i++) {
		const int weld = yoke_weld(mesh, i);
		if (w->used[i] && w->stay[weld] < 0) w->stay[weld] = w->to[i];
	}
	w->section_count = 0;
	for (int s = 0; s < mesh->sections; s++) {
		const list_t *sec = &mesh->section[s];
		if (yoke_dropped(sec->name)) continue;
		int at[MESH_LIST];
		for (int k = 0; k < sec->count; k++)
			if (!yoke_index_of(w, mesh, sec->at[k], &at[k], error)) return false;
		if (!yoke_list_put(w, sec->name, at, sec->count, error)) return false;
	}
	static const int AROUND[] = {YOKE_SLOPE_RING, YOKE_UPPER_RING, YOKE_LOWER_RING, YOKE_PECS};
	for (size_t k = 0; k < sizeof AROUND / sizeof *AROUND; k++) {
		const int r = AROUND[k];
		if (!left->has[r]) return yoke_missing(error, YOKE_RING_NAMES[r]);
		if (!right->has[r]) return yoke_missing(error, YOKE_RING_NAMES[r]);
		int welds[2 * YOKE_RING], at[2 * YOKE_RING], n = 0;
		for (int j = 0; j < left->count[r]; j++) welds[n++] = left->ring[r][j];
		for (int j = right->count[r] - 2; j >= 1; j--) welds[n++] = right->ring[r][j];
		for (int i = 0; i < n; i++)
			if (!yoke_weld_index(w, welds[i], &at[i], error)) return false;
		if (!yoke_list_put(w, YOKE_RING_NAMES[r], at, n, error)) return false;
	}
	int at[YOKE_RING];
	for (int j = 0; j < left->arms; j++)
		if (!yoke_weld_index(w, left->arm[j], &at[j], error)) return false;
	if (!yoke_list_put(w, "armWidthL", at, left->arms, error)) return false;
	for (int j = 0; j < right->arms; j++)
		if (!yoke_weld_index(w, right->arm[j], &at[j], error)) return false;
	if (!yoke_list_put(w, "armWidthR", at, right->arms, error)) return false;
	for (int a = 0; a < mesh->anchors; a++) {
		list_t *anchor = &mesh->anchor[a];
		int keep[MESH_LIST], n = 0;
		memset(w->mark, 0, sizeof w->mark);
		for (int k = 0; k < anchor->count; k++) w->mark[yoke_weld(mesh, anchor->at[k])] = true;
		for (int i = 0; i < total; i++) {
			if (!w->used[i] || !w->mark[yoke_weld(mesh, i)]) continue;
			if (n == MESH_LIST) return character_fail(error, "A mark of the face has too many copies");
			keep[n++] = w->to[i];
		}
		anchor->count = n;
		memcpy(anchor->at, keep, sizeof(int) * (size_t)n);
	}
	for (int g = 0; g < GROUPS; g++)
		for (int f = 0; f < mesh->faces[g]; f++)
			for (int k = 0; k < 3; k++) mesh->face[g][f][k] = w->to[mesh->face[g][f][k]];
	mesh->sections = w->section_count;
	memcpy(mesh->section, w->sections, sizeof(list_t) * (size_t)w->section_count);
	for (int i = 0; i < total; i++)
		if (w->used[i]) mesh->vertex[w->to[i]] = mesh->vertex[i];
	mesh->vertices = count;
	memset(w->capw, 0, sizeof w->capw);
	for (int j = 0; j < count; j++) w->capw[mesh->vertex[j].weld] = true;
	int distinct = 0;
	for (int s = 0; s < MESH_VERTICES; s++)
		if (w->capw[s]) w->rank[s] = distinct++;
	for (int j = 0; j < count; j++) mesh->vertex[j].weld = w->rank[mesh->vertex[j].weld];
	return true;
}

static bool yoke_run(yoke_work_t *w, mesh_t *mesh, const rig_t *rig, const bone_t *standing, char error[CHARACTER_ERROR]) {
	const int old = mesh->vertices;
	mesh_pose(mesh, rig->bind, w->points, NULL);
	mesh_pose(mesh, standing, w->standing, NULL);
	for (int i = 0; i < MESH_VERTICES; i++) w->source[i] = w->twin[i] = w->stay[i] = -1;
	for (int i = 0; i < old; i++) {
		const int station = yoke_weld(mesh, i);
		if (station < 0 || station >= MESH_VERTICES) return character_fail(error, "The base body has a weld out of range");
		if (w->source[station] < 0) w->source[station] = i;
	}
	for (int s = 0; s < MESH_VERTICES; s++)
		if (w->source[s] >= 0) w->place[s] = w->standing[w->source[s]];
	if (!yoke_side_build(w, mesh, 1, error) || !yoke_side_build(w, mesh, -1, error)) return false;
	const yoke_side_t *left = &w->side[0], *right = &w->side[1];
	memset(w->gone, 0, sizeof w->gone);
	for (size_t k = 0; k < sizeof YOKE_GONE / sizeof *YOKE_GONE; k++) {
		const list_t *list = mesh_section(mesh, YOKE_GONE[k]);
		if (!list) return yoke_missing(error, YOKE_GONE[k]);
		for (int i = 0; i < list->count; i++) w->gone[yoke_weld(mesh, list->at[i])] = true;
	}
	if (!yoke_torso_chart(w, error)) return false;
	yoke_below_t below;
	if (!yoke_below(w, mesh, &below, error) || !yoke_sleeve_chart(w, left, &below, error)) return false;
	for (int k = 0; k < left->orders; k++) {
		const int r = left->order[k];
		if (!right->has[r]) return yoke_missing(error, YOKE_RING_NAMES[r]);
		const int n = left->count[r] < right->count[r] ? left->count[r] : right->count[r];
		for (int j = 0; j < n; j++) w->twin[right->ring[r][j]] = left->ring[r][j];
	}
	for (int j = 0; j < left->arms && j < right->arms; j++) w->twin[right->arm[j]] = left->arm[j];
	memset(w->rim, 0, sizeof w->rim);
	for (int j = 0; j < left->arms; j++) w->rim[0][left->arm[j]] = true;
	for (int j = 0; j < right->arms; j++) w->rim[1][right->arm[j]] = true;
	if (left->arms < 1) return character_fail(error, "The sleeve has no arm");
	w->made_count[0] = w->made_count[1] = 0;
	w->fresh_count = 0;
	if (!yoke_faces(w, mesh, error)) return false;
	return yoke_compact(w, mesh, error);
}

static bool yoke_simplify(mesh_t *mesh, const rig_t *rig, char error[CHARACTER_ERROR]) {
	const bone_t *standing = rig_standing(rig);
	if (!standing) return character_fail(error, "The body file has no standing pose");
	yoke_work_t *w = calloc(1, sizeof *w);
	if (!w) return character_fail(error, "Out of memory");
	const bool ok = yoke_run(w, mesh, rig, standing, error);
	free(w);
	return ok;
}

/* The stations of the upper loop across the body, against its half width. */
static const double YOKE_ACROSS[3] = {.42, .74, .95};
/* The shares of the bones that hold the slope loop, the upper loop and the lower loop, per station, as HOLD in yoke.py. */
static const double YOKE_HOLD_SLOPE[4][3] = {{1., 0., 0.}, {.9, .1, 0.}, {.65, .35, 0.}, {.5, .5, 0.}};
static const double YOKE_HOLD_UPPER[5][3] = {{1., 0., 0.}, {.8, .2, 0.}, {.45, .45, .1}, {.15, .6, .25}, {0., .7, .3}};
static const double YOKE_HOLD_LOWER[5][3] = {{1., 0., 0.}, {.95, .05, 0.}, {.35, .65, 0.}, {0., 0., 1.}, {0., 0., 1.}};
/* The lower loop of an arm held out sharing the collarbone, where it is fitted with the arms spread. */
static const double YOKE_HOLD_SPREAD[2][3] = {{0., .15, .85}, {0., .15, .85}};
static const double YOKE_HOLD_PIT[3] = {.2, .8, 0.};

/* A sleeve kind with its armpit share of the height and the share of its forearm ring, as RINGS and ARMPIT in yoke.py and cuts.py. */
typedef struct { const char *kind; double armpit, forearm; } yoke_sleeve_t;
static const yoke_sleeve_t YOKE_SLEEVES[] = {
	{"bare", .008, .68}, {"tailored", .009, .55}, {"rolled", .010, .55}, {"full", .010, .55}, {"short", .012, NAN}};

static bool yoke_grip(grip_t grips[YOKE_GRIPS], int *count, int vertex, const int *joints, const double *shares, char error[CHARACTER_ERROR]) {
	grip_t grip;
	grip.vertex = vertex, grip.count = 0;
	for (int j = 0; j < 3; j++)
		if (shares[j] > 0) grip.share[grip.count++] = (share_t){joints[j], shares[j]};
	for (int i = 0; i < *count; i++)
		if (grips[i].vertex == vertex) {
			grips[i] = grip;
			return true;
		}
	if (*count == YOKE_GRIPS) return character_fail(error, "The trunk has too many holds");
	grips[(*count)++] = grip;
	return true;
}

/* Which bones hold each vertex of the loops, as `holds` in yoke.py. Returns how many vertices are held, or 0 with an error. */
static int yoke_holds(const mesh_t *mesh, const rig_t *rig, const vec_t *points, bool spread, grip_t grips[YOKE_GRIPS], char error[CHARACTER_ERROR]) {
	static const char *const LOOPS[3] = {YOKE_SLOPE_NAME, YOKE_UPPER_NAME, YOKE_LOWER_NAME};
	int count = 0;
	for (int side = 0; side < 2; side++) {
		const bool left = side == 0;
		const int joints[3] = {rig_joint(rig, "Spine2"), rig_side(rig, left, "Shoulder"), rig_side(rig, left, "Arm")};
		for (int j = 0; j < 3; j++)
			if (joints[j] < 0) {
				character_fail(error, "The skeleton has no joint that holds the loops of the trunk");
				return 0;
			}
		for (int k = 0; k < 3; k++) {
			const list_t *loop = mesh_section(mesh, LOOPS[k]);
			if (!loop) {
				yoke_missing(error, LOOPS[k]);
				return 0;
			}
			double table[5][3], seq[9][3];
			int rows = k == 0 ? 4 : 5, n = 0;
			memcpy(table, k == 0 ? YOKE_HOLD_SLOPE : k == 1 ? YOKE_HOLD_UPPER : YOKE_HOLD_LOWER, sizeof(double) * 3 * (size_t)rows);
			if (k == 2 && spread) memcpy(table[3], YOKE_HOLD_SPREAD, sizeof YOKE_HOLD_SPREAD);
			for (int i = 0; i < rows; i++) memcpy(seq[n++], table[i], sizeof seq[0]);
			for (int i = rows - 2; i >= 0; i--) memcpy(seq[n++], table[i], sizeof seq[0]);
			int half[MESH_LIST];
			const int halves = yoke_half_side(points, loop, !left, half, error);
			if (!halves) return 0;
			for (int i = 0; i < halves && i < n; i++)
				if (!yoke_grip(grips, &count, half[i], joints, seq[i], error)) return 0;
		}
		const list_t *pit = mesh_section(mesh, left ? "armWidthL" : "armWidthR");
		if (!pit || pit->count < 1) {
			yoke_missing(error, left ? "armWidthL" : "armWidthR");
			return 0;
		}
		if (!yoke_grip(grips, &count, pit->at[0], joints, YOKE_HOLD_PIT, error)) return 0;
	}
	return count;
}

/* The ring round the arm where the deltoid ends: front, outside and back, as `_around` in yoke.py. */
static void yoke_around(const arm_t *arm, vec_t out[3]) {
	const section_t deltoid = arm_section(arm, YOKE_DELTOID, NAN);
	const double c = cos(YOKE_RISE), s = sin(YOKE_RISE);
	const vec_t o = vec(c * deltoid.outward.x - s * deltoid.outward.y, s * deltoid.outward.x + c * deltoid.outward.y, 0.);
	const double along[3] = {YOKE_AROUND, 1., YOKE_AROUND}, across[3] = {1., 0., -1.};
	for (int i = 0; i < 3; i++)
		out[i] = vec_add(vec_add(deltoid.centre, vec_scale(vec_scale(o, deltoid.wide), along[i])), vec(0., 0., deltoid.deep * across[i]));
}

/* Height on a loop at a share of the way out: level in the middle, climbing to the arm. */
static double yoke_rise(double start, double end, double share) { return start + (end - start) * pow(share, YOKE_SAG); }

/* Half width of the trunk under the arm, at the stated armpit where there is one: `_under` in yoke.py. */
static double yoke_under(const trunk_t *body, const arm_t *arm) {
	const drawing_t *drawn = body->drawn;
	const double *place = drawn->spec->front[FRONT_ARMPIT];
	const double height = isnan(place[0]) ? arm->armpit : (drawn->floor[VIEW_FRONT] - place[1]) * drawn->scale[VIEW_FRONT];
	return trunk_half(body, height);
}

/* The sleeve's kind in the specification, or NULL when it is not one of the kinds. */
static const yoke_sleeve_t *yoke_sleeve_kind(const drawing_t *drawn) {
	const json_t *kind = json_get(json_get(json_get(drawn->spec->json, "garment"), "sleeve"), "kind");
	for (size_t k = 0; k < sizeof YOKE_SLEEVES / sizeof *YOKE_SLEEVES; k++)
		if (kind && kind->kind == JSON_STRING && !strcmp(kind->string, YOKE_SLEEVES[k].kind)) return &YOKE_SLEEVES[k];
	return NULL;
}

/* Heights of the chest loop in the middle, at the crease and on the arm, and of the armpit: `levels` in yoke.py. */
static void yoke_levels(const trunk_t *body, const arm_t *arm, double *middle, double *crease, double *outside, double *pit) {
	const drawing_t *drawn = body->drawn;
	const yoke_sleeve_t *kind = yoke_sleeve_kind(drawn);
	const json_t *stated = json_get(json_get(json_get(drawn->spec->json, "garment"), "sleeve"), "armpit");
	double share = kind ? kind->armpit : NAN;
	if (stated && stated->kind == JSON_NUMBER) share = stated->number;
	const double tall = drawn->stature;
	vec_t around[3];
	yoke_around(arm, around);
	*outside = around[1].y;
	*middle = around[1].y - YOKE_DIP * tall;
	*crease = yoke_rise(*middle, around[1].y, YOKE_CREASE_WIDE * yoke_under(body, arm) / around[1].x);
	const double pit_level = *crease - share * tall;
	if (!isnan(drawn->spec->front[FRONT_ARMPIT][0])) {
		const double height = (drawn->floor[VIEW_FRONT] - drawn->spec->front[FRONT_ARMPIT][1]) * drawn->scale[VIEW_FRONT];
		*pit = height < *crease ? height : *crease;
		return;
	}
	const bool short_sleeve = kind && !strcmp(kind->kind, "short");
	const double end = short_sleeve ? arm_hem(arm) : kind ? kind->forearm : NAN;
	const section_t ring = arm_section(arm, end, NAN);
	const double limit = ring.centre.y - ring.outward.y * ring.wide + YOKE_ROOM * tall;
	const double bound = limit > pit_level ? limit : pit_level;
	*pit = bound < *crease ? bound : *crease;
}

static bool yoke_place(places_t *out, int vertex, vec_t point, char error[CHARACTER_ERROR]) {
	for (int i = 0; i < out->count; i++)
		if (out->vertex[i] == vertex) {
			out->place[i] = point;
			return true;
		}
	if (out->count == 256) return character_fail(error, "The trunk has too many loops");
	out->vertex[out->count] = vertex;
	out->place[out->count++] = point;
	return true;
}

static int yoke_find(const places_t *out, int vertex) {
	for (int i = 0; i < out->count; i++)
		if (out->vertex[i] == vertex) return i;
	return -1;
}

/* The slope loop between the collar and the upper loop, the armpit, and the depth of the chest added to every loop: the end of `rings` in yoke.py. */
static bool yoke_rings_slope(const trunk_t *body, const vec_t *collar, double middle, double low, const int *upper, const int *lower, int nl,
                             const int *slope, vec_t corner, int arm_first, places_t *out, char error[CHARACTER_ERROR]) {
	const int ridge = YOKE_LOOP_STATIONS / 2;
	double share[YOKE_BEND_STEPS], t = 0, best = -1;
	const double bend = (YOKE_BEND_HIGH - YOKE_BEND_LOW) / (YOKE_BEND_STEPS - 1);
	for (int i = 0; i < YOKE_BEND_STEPS; i++) share[i] = i == YOKE_BEND_STEPS - 1 ? YOKE_BEND_HIGH : i * bend + YOKE_BEND_LOW;
	const vec_t origin = collar[ridge];
	for (int i = 0; i < YOKE_BEND_STEPS; i++) {
		vec_t point = vec_add(origin, vec_scale(vec_sub(corner, origin), share[i]));
		point.y -= trunk_ridge(body, point.x);
		if (fabs(point.y) > best) best = fabs(point.y), t = share[i];
	}
	vec_t hoop_at[YOKE_HOOP_STATIONS];
	for (int i = 0; i < YOKE_HOOP_STATIONS; i++) {
		const int at = yoke_find(out, upper[i]);
		if (at < 0) return character_fail(error, "The upper loop of the trunk is not placed");
		hoop_at[i] = out->place[at];
	}
	vec_t hoop[YOKE_LOOP_STATIONS], ring[YOKE_LOOP_STATIONS];
	hoop[0] = hoop_at[0], hoop[1] = hoop_at[1], hoop[2] = vec_scale(vec_add(hoop_at[2], hoop_at[3]), .5), hoop[3] = hoop_at[4];
	hoop[4] = vec_scale(vec_add(hoop_at[5], hoop_at[6]), .5), hoop[5] = hoop_at[7], hoop[6] = hoop_at[8];
	for (int i = 0; i < YOKE_LOOP_STATIONS; i++) ring[i] = vec_add(collar[i], vec_scale(vec_sub(hoop[i], collar[i]), t));
	double turn[YOKE_LOOP_STATIONS];
	const double step = YOKE_PI / (YOKE_LOOP_STATIONS - 1);
	for (int i = 0; i < YOKE_LOOP_STATIONS; i++) turn[i] = i == YOKE_LOOP_STATIONS - 1 ? YOKE_PI : i * step;
	const vec_t old = ring[ridge], top = vec(old.x, trunk_ridge(body, old.x), old.z);
	for (int i = 0; i < YOKE_LOOP_STATIONS; i++) {
		const double s = sin(turn[i]);
		ring[i] = vec_add(ring[i], vec_scale(vec_sub(top, old), s * s));
	}
	for (int k = 0; k < 2; k++) {
		const bool front = k == 0;
		const int at = front ? 0 : YOKE_LOOP_STATIONS - 1;
		double back, chest;
		drawing_profile(body->drawn, ring[at].y, &back, &chest);
		const vec_t end = vec(0., ring[at].y, front ? chest : back), from = ring[at];
		for (int i = 0; i < YOKE_LOOP_STATIONS; i++) {
			const double c = cos(turn[i]);
			const double near = (turn[i] < YOKE_PI / 2) == front ? c * c : 0.;
			ring[i] = vec_add(ring[i], vec_scale(vec_sub(end, from), near));
		}
	}
	for (int i = 0; i < YOKE_LOOP_STATIONS; i++)
		if (!yoke_place(out, slope[i], ring[i], error)) return false;
	const int ahead = yoke_find(out, lower[2]), behind = yoke_find(out, lower[nl - 3]);
	if (ahead < 0 || behind < 0) return character_fail(error, "The lower loop of the trunk is not placed");
	const vec_t a = out->place[ahead], b = out->place[behind];
	if (!yoke_place(out, arm_first, vec(a.x, low, (a.z + b.z) / 2), error)) return false;
	for (int i = 0; i < out->count; i++) out->place[i].z += middle;
	return true;
}

/* Positions of the chest loop, the upper loop, the slope loop and the armpit, as `rings` in yoke.py. Keys are vertices of the mesh. */
static bool yoke_rings(const trunk_t *body, const arm_t *arm, const mesh_t *mesh, const vec_t *points, const vec_t *collar, int ncollar, double middle,
                       places_t *out, char error[CHARACTER_ERROR]) {
	const drawing_t *drawn = body->drawn;
	double base, crease, outer_y, low;
	yoke_levels(body, arm, &base, &crease, &outer_y, &low);
	const double under = yoke_under(body, arm);
	vec_t around[3];
	yoke_around(arm, around);
	const double x = arm->start + YOKE_TIP * arm->radius;
	const vec_t corner = vec(x, trunk_ridge(body, x), arm_centre(arm, 0).z);
	out->count = 0;
	int upper[MESH_LIST], lower[MESH_LIST], slope[MESH_LIST], nu = 0, nl = 0, ns = 0;
	const list_t *upper_list = mesh_section(mesh, YOKE_UPPER_NAME), *lower_list = mesh_section(mesh, YOKE_LOWER_NAME);
	const list_t *slope_list = mesh_section(mesh, YOKE_SLOPE_NAME), *arm_list = mesh_section(mesh, "armWidthL");
	if (!upper_list) return yoke_missing(error, YOKE_UPPER_NAME);
	if (!lower_list) return yoke_missing(error, YOKE_LOWER_NAME);
	if (!slope_list) return yoke_missing(error, YOKE_SLOPE_NAME);
	if (!arm_list || arm_list->count < 1) return yoke_missing(error, "armWidthL");
	if (!(nu = yoke_half(points, upper_list, upper, error)) || !(nl = yoke_half(points, lower_list, lower, error)) ||
	    !(ns = yoke_half(points, slope_list, slope, error)))
		return false;
	if (nu < YOKE_HOOP_STATIONS || nl <= YOKE_CORNER || ns != YOKE_LOOP_STATIONS || ncollar != YOKE_LOOP_STATIONS)
		return character_fail(error, "The loops of the trunk do not fit the collar");
	if (!yoke_place(out, upper[YOKE_CORNER], corner, error) || !yoke_place(out, lower[YOKE_CORNER], around[1], error)) return false;
	for (int k = 0; k < 2; k++) {
		const bool first = k == 0;
		double back, front;
		drawing_profile(drawn, base, &back, &front);
		const double z = first ? front : back, core = (back + front) / 2.;
		const vec_t outer = around[first ? 0 : 2];
		const int *down = lower, *up = upper;
		const bool reverse = !first;
		yoke_place(out, yoke_at(down, nl, reverse, 0), vec(0., base, z), error);
		const double share = YOKE_CHEST_SHARE * under / around[1].x;
		const double rib = core + (z - core) * pow(1 - pow(YOKE_CHEST_SHARE, YOKE_RIBS), 1 / YOKE_RIBS);
		yoke_place(out, yoke_at(down, nl, reverse, 1), vec(YOKE_CHEST_SHARE * under, yoke_rise(base, around[1].y, share), rib), error);
		yoke_place(out, yoke_at(down, nl, reverse, 2), vec(YOKE_CREASE_WIDE * under, crease, rib + YOKE_CREASE_DEPTH * (outer.z - rib)), error);
		yoke_place(out, yoke_at(down, nl, reverse, 3), outer, error);
		const vec_t stand = collar[reverse ? ncollar - 1 : 0];
		const double y = stand.y + YOKE_LEVEL * (base - stand.y);
		drawing_profile(drawn, y, &back, &front);
		const double zy = first ? front : back;
		yoke_place(out, yoke_at(up, nu, reverse, 0), vec(0., y, zy), error);
		for (int i = 0; i < 3; i++) {
			const double across = YOKE_ACROSS[i];
			yoke_place(out, yoke_at(up, nu, reverse, 1 + i),
			           vec(across * corner.x, yoke_rise(y, corner.y, across), corner.z + (zy - corner.z) * pow(1 - pow(across, YOKE_HOOP), 1 / YOKE_HOOP)), error);
		}
		const int edge = yoke_find(out, yoke_at(up, nu, reverse, YOKE_CORNER - 1));
		out->place[edge].z += YOKE_CREASE_DEPTH * (outer.z - out->place[edge].z);
	}
	return yoke_rings_slope(body, collar, middle, low, upper, lower, nl, slope, corner, arm_list->at[0], out, error);
}

static double yoke_sign(double value) { return (value > 0) - (value < 0); }

/* The chart of the trunk, as `unfold` in yoke.py sets it: the side cloth of every torso vertex takes the place of its station. */
static bool yoke_unfold_torso(yoke_work_t *w, mesh_t *mesh, char error[CHARACTER_ERROR]) {
	const double middle = (YOKE_TORSO_LEFT + YOKE_TORSO_RIGHT) / 2., fold = (YOKE_TORSO_TOP + YOKE_TORSO_BOTTOM) / 2.;
	memset(w->used, 0, sizeof w->used);
	mesh_used(mesh, GROUP_TORSO, w->used);
	for (int i = 0; i < mesh->vertices; i++) {
		if (!w->used[i]) continue;
		const double x = mesh->vertex[i].chart[0], y = mesh->vertex[i].chart[1];
		const int station = yoke_twin(w, yoke_weld(mesh, i));
		const bool behind = y < fold;
		const bool pick = w->torso_has[station][behind] ? behind : !behind;
		if (!w->torso_has[station][pick]) return character_fail(error, "A face of the trunk has a station outside its rings");
		const double across = w->torso[station][pick][0], row = w->torso[station][pick][1];
		mesh->vertex[i].chart[0] = middle + yoke_sign(x - middle) * across;
		mesh->vertex[i].chart[1] = row;
	}
	return true;
}

/* The chart of the upper sleeve: each vertex of the service arm takes the place of its station, where the sleeve has one. */
static bool yoke_unfold_sleeve(yoke_work_t *w, mesh_t *mesh, const yoke_side_t *left, char error[CHARACTER_ERROR]) {
	yoke_below_t below;
	if (!yoke_below(w, mesh, &below, error) || !yoke_sleeve_chart(w, left, &below, error)) return false;
	const double seam = (YOKE_SLEEVE_LEFT + YOKE_SLEEVE_RIGHT) / 2.;
	memset(w->used, 0, sizeof w->used);
	mesh_used(mesh, GROUP_SLEEVE, w->used);
	for (int i = 0; i < mesh->vertices; i++) {
		if (!w->used[i]) continue;
		const int station = yoke_twin(w, yoke_weld(mesh, i));
		const bool behind = mesh->vertex[i].chart[0] > seam && station == left->arm[0];
		if (!w->sleeve_has[station][behind]) continue;
		mesh->vertex[i].chart[0] = w->sleeve[station][behind][0];
		mesh->vertex[i].chart[1] = w->sleeve[station][behind][1];
	}
	return true;
}

/* Lays the trunk and the upper sleeves out again for the body as it stands: `unfold` in yoke.py. Only the charts change. */
static bool yoke_relay(yoke_work_t *w, mesh_t *mesh, const rig_t *rig, const bone_t *standing, char error[CHARACTER_ERROR]) {
	mesh_pose(mesh, rig->bind, w->points, NULL);
	mesh_pose(mesh, standing, w->standing, NULL);
	for (int i = 0; i < MESH_VERTICES; i++) w->twin[i] = -1;
	for (int i = 0; i < mesh->vertices; i++) {
		const int weld = yoke_weld(mesh, i);
		if (weld < 0 || weld >= MESH_VERTICES) return character_fail(error, "The base body has a weld out of range");
		w->place[weld] = w->standing[i];
	}
	if (!yoke_side_build(w, mesh, 1, error) || !yoke_side_build(w, mesh, -1, error)) return false;
	const yoke_side_t *left = &w->side[0], *right = &w->side[1];
	if (!yoke_torso_chart(w, error)) return false;
	for (int k = 0; k < left->orders; k++) {
		const int r = left->order[k];
		if (!right->has[r]) return yoke_missing(error, YOKE_RING_NAMES[r]);
		const int n = left->count[r] < right->count[r] ? left->count[r] : right->count[r];
		for (int j = 0; j < n; j++) w->twin[right->ring[r][j]] = left->ring[r][j];
	}
	for (int j = 0; j < left->arms && j < right->arms; j++) w->twin[right->arm[j]] = left->arm[j];
	if (left->arms < 1) return character_fail(error, "The sleeve has no arm");
	return yoke_unfold_torso(w, mesh, error) && yoke_unfold_sleeve(w, mesh, left, error);
}

/* Lays trunk and upper sleeves out again for the fitted body as it stands: `unfold` in yoke.py. */
static bool yoke_unfold(mesh_t *mesh, const rig_t *rig, char error[CHARACTER_ERROR]) {
	const bone_t *standing = rig_standing(rig);
	if (!standing) return character_fail(error, "The body file has no standing pose");
	yoke_work_t *w = calloc(1, sizeof *w);
	if (!w) return character_fail(error, "Out of memory");
	const bool ok = yoke_relay(w, mesh, rig, standing, error);
	free(w);
	return ok;
}

#endif
