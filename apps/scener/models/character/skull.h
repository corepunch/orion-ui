#ifndef CHARACTER_SKULL_H
#define CHARACTER_SKULL_H
/* The head as drawn and as fitted. The drawn head gives sections in millimetres above the chin, and the mesh head moves its
 * welded points onto them. Landmarks of the face go exactly where they are drawn. */
#include "body.h"

/* Landmarks of the drawing that the steps read. The four lip marks come from the expression when there is one. */
static const char *const SKULL_MARKS[] = {"chin",     "iris",      "browPeak", "jaw",       "tip",    "base",    "bridge",    "upperLip",
                                          "mouth",    "lowerLip",  "corner",   "ala",       "nostril", "browStart", "innerEye", "outerEye",
                                          "upperLid", "lowerLid",  "browEnd",  "cheek"};
#define SKULL_MARK_COUNT ((int)(sizeof SKULL_MARKS / sizeof SKULL_MARKS[0]))
/* Anchors of the mesh that the fitted head reads. */
static const char *const SKULL_ANCHORS[] = {"bridge", "browStart", "innerEye", "upper",    "outerEye", "ala",     "lowerLid", "base",
                                            "corner", "nostril",   "chin",     "mouth",    "upperLid", "browPeak", "upperLip", "lowerLip",
                                            "tip",    "underside", "flank",    "shoulder", "browEnd",  "cheek",   "jaw",      "crease"};
#define SKULL_ANCHOR_COUNT ((int)(sizeof SKULL_ANCHORS / sizeof SKULL_ANCHORS[0]))
#define SKULL_STATION_CAP (MESH_LISTS + 5) /* every anchor, then root, dorsum, malar, philtrum and glabella */

#define SKULL_EAR_BEYOND 84.        /* the ears of the base mesh: beyond x, between two heights, behind z */
#define SKULL_EAR_LOW 1684.
#define SKULL_EAR_HIGH 1756.
#define SKULL_EAR_FRONT -14.
#define SKULL_EAR_WIDTH 1.18        /* height of an ear against its front view, and its depth on top */
#define SKULL_EAR_DEPTH 1.35
#define SKULL_EAR_TALL_LOW .24      /* height of an ear against the head */
#define SKULL_EAR_TALL_HIGH .33
#define SKULL_EAR_NEAR .7           /* skin beyond this share of the ear's beyond distance follows the ear */
#define SKULL_EAR_ROOT_REACH 22.    /* reach of an ear over the skin around it, in millimetres */
#define SKULL_EAR_ROOT .88          /* an ear under thick hair leaves the head at this share of its reach */
#define SKULL_EAR_CLEAR 35.         /* an edge of the profile is at least this far from the ear */
#define SKULL_EAR_STEP 3.           /* sheet pixels by which an ear leaves the side of the head */
#define SKULL_EAR_DROP .6           /* the outline is taken back by this much before the ear is cut */
#define SKULL_EAR_SEARCH_TOP 12     /* rows above the brow and above the chin that the ear is searched for */
#define SKULL_EAR_SEARCH_LOW 8
#define SKULL_EAR_SPAN 24           /* rows that an ear reaches when no step is found */
#define SKULL_FACE_FROM -20.        /* depth over which a point changes from the skull to the face */
#define SKULL_FACE_TO 70.
#define SKULL_SPREAD 20.            /* reach of a landmark over the skin around it, in millimetres */
#define SKULL_BOW 2.4               /* roundness of the forehead, two is an ellipse */
#define SKULL_DOME 2.5              /* fullness of the skull above the brow, two is an ellipse */
#define SKULL_JAW_CORNER 1.06       /* widest jaw at its corner and at the chin, against the measured half */
#define SKULL_JAW_CHIN .80
#define SKULL_TEMPLE_GROWTH 1.06    /* the temple is this much wider than the measured half */
#define SKULL_INSET 1.5             /* sheet pixels that `Sheet.edges` stays inside an outline */
#define SKULL_NAPE 2.5              /* roundness of the back of the neck, two is an ellipse */
#define SKULL_THROAT .07            /* the throat is read this far below the chin, against the head */
#define SKULL_NECK_SINK .012        /* the surface under the chin sinks this far, against the top of the head */
#define SKULL_WIDEN_LOW .55         /* limits of the change of a width */
#define SKULL_WIDEN_HIGH 1.6
#define SKULL_LEVELS 48             /* heights at which the outline of the head is read */
#define SKULL_BACK_SPAN 80          /* the back of the head is read this far beyond the chin */
#define SKULL_SEAM_WIDE 3.          /* neck seam points this close to the axis are the middle of the seam */
#define SKULL_NOSE_FIRST .10        /* the tip of the nose lies this share of the way from the eye to the chin */
#define SKULL_NOSE_TIP_REACH 6      /* rows over which a profile stops moving forwards, for the tip */
#define SKULL_NOSE_ROOT_REACH 3     /* and stops moving back, for the root */
#define SKULL_NOSE_SPAN .25         /* a tied nose is shorter than this share of the eye-to-chin distance */
#define SKULL_TURN_TOLERANCE 1e-6
#define SKULL_ZERO_AWAY 1e-6        /* points this close to the axis are set on it */
#define SKULL_AXIS_NEAR 1.5         /* points this close to the axis lie on the middle line of the head */
#define SKULL_EXPRESSION_CORNER 2.  /* the corner of the mouth lies this far above the mouth's height */
#define SKULL_BROW_END .45          /* the brow ends this share of the way from the corner of the eye to the peak */
#define SKULL_BROW_INNER 2.         /* the inner eye lies this far in front of the midpoint of the nasion and iris */
#define SKULL_CREASE_BROW .4        /* the crease lies this share of the way from the brow peak to the upper lid */
#define SKULL_ROOT_BRIDGE .55       /* the root of the nose lies this share of the way from the bridge to the brow */
#define SKULL_ROOT_BROW .45
#define SKULL_ROOT_DEPTH 1.         /* and this far in front of the nasion */
#define SKULL_FACE_UPPER_WING .16   /* points of the nose, as shares of the wing, the ridge and the depth */
#define SKULL_FACE_UPPER_RIDGE .14
#define SKULL_FACE_UNDERSIDE .45
#define SKULL_FACE_FLANK_WING .50
#define SKULL_FACE_FLANK_RIDGE .12
#define SKULL_FACE_FLANK_DEPTH .12
#define SKULL_FACE_SHOULDER_WING .56
#define SKULL_FACE_SHOULDER_HEIGHT .05
#define SKULL_FACE_SHOULDER_DEPTH .10
#define SKULL_FACE_DORSUM_WING .26
#define SKULL_FACE_DORSUM_RIDGE .55
#define SKULL_FACE_ALA_DEPTH .34
#define SKULL_FACE_NOSTRIL_HEIGHT .55
#define SKULL_FACE_NOSTRIL_DEPTH .6
#define SKULL_FACE_LIP_MIDDLE .5    /* the middle of the lip lies halfway between two heights */
#define SKULL_FACE_SIDE_CLOSE 4.    /* the ear is never narrower than this on the head */

typedef struct {
	char name[RIG_NAME];
	bool at[MESH_VERTICES];     /* per welded point */
} skull_station_t;

/* Everything the fitted head is made from. The steps share it, so it lives in one block. */
typedef struct {
	int count, faces, head_faces;               /* welded points and triangles: the head's triangles come first */
	int face[2 * MESH_GROUP_FACES][3];
	bool head[MESH_VERTICES], neck[MESH_VERTICES], seam[MESH_VERTICES];
	int attached, ids[MESH_VERTICES], lookup[MESH_VERTICES]; /* vertices of the head in mesh order, and their welded points */
	vec_t rest[MESH_VERTICES];                  /* welded, in millimetres */
	turn_t rotation, inverse;                   /* the rotation of the head, scaled to unit determinant; the bone's turn, used transposed for points */
	double rotation_cube;                       /* cube root of the determinant, for the scaling */

	vec_t p[MESH_VERTICES], q[MESH_VERTICES];   /* above the chin, and the fitted places */
	vec_t goal[MESH_VERTICES];
	bool goal_set[MESH_VERTICES];
	bool ears[MESH_VERTICES], body[MESH_VERTICES], loose[MESH_VERTICES], middle[MESH_VERTICES], known[MESH_VERTICES];
	double away[MESH_VERTICES], depth[MESH_VERTICES]; /* distance from the axis, and the depth in front of the ear */
	double levels[SKULL_LEVELS];
	vec_t moved[MESH_VERTICES], sums[MESH_VERTICES], normal[MESH_VERTICES];
	int stations;
	skull_station_t station[SKULL_STATION_CAP];
} skull_work_t;

static bool skull_number(const json_t *value, double *out) {
	if (!value || value->kind != JSON_NUMBER) return false;
	*out = value->number;
	return true;
}

/* A landmark: its x and its y. */
static bool skull_pair(const json_t *value, double out[2]) {
	return value && value->kind == JSON_ARRAY && skull_number(json_at(value, 0), &out[0]) && skull_number(json_at(value, 1), &out[1]);
}

/* Python's truth of a value read from the file. */
static bool skull_truthy(const json_t *value) {
	if (!value) return false;
	switch (value->kind) {
	case JSON_NULL: return false;
	case JSON_BOOL:
	case JSON_NUMBER: return value->number != 0;
	case JSON_STRING: return value->string && value->string[0];
	case JSON_ARRAY:
	case JSON_OBJECT: return value->count > 0;
	}
	return false;
}

static double skull_clip(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
static double skull_sign(double v) { return v > 0 ? 1 : v < 0 ? -1 : v; }
/* numpy.maximum and numpy.minimum carry NAN. Python's max and min keep the first argument unless the second is larger or smaller. */
static double skull_maximum(double a, double b) { return isnan(a) || isnan(b) ? NAN : b > a ? b : a; }
static double skull_minimum(double a, double b) { return isnan(a) || isnan(b) ? NAN : b < a ? b : a; }
static double skull_py_max(double a, double b) { return b > a ? b : a; }
static double skull_py_min(double a, double b) { return b < a ? b : a; }

/* numpy.interp with sample points 0, 1, ..., n-1. */
static double skull_index_interp(double x, const double *ys, int n) {
	if (isnan(x)) return x;
	if (x < 0) return ys[0];
	if (x >= n - 1) return ys[n - 1];
	const int j = (int)floor(x);
	const double slope = (ys[j + 1] - ys[j]) / 1.;
	return slope * (x - j) + ys[j];
}

/* numpy.interp with left=inf. */
static double skull_interp_left(double x, const double *xs, const double *ys, int n) { return x < xs[0] ? INFINITY : drawing_interp(x, xs, ys, n); }

/* numpy.linspace(start, stop, count). */
static void skull_linspace(double start, double stop, int count, double *out) {
	const double step = (stop - start) / (count - 1);
	for (int i = 0; i < count; i++) out[i] = i * step + start;
	out[count - 1] = stop;
}

/* sections.smooth: the median of 2*reach+1 values, then their mean, with the ends of the row repeated each time. In place. */
static bool skull_smooth(double *values, int count, int reach, char error[CHARACTER_ERROR]) {
	const int width = 2 * reach + 1, total = count + 2 * reach;
	double window[SKULL_EAR_SEARCH_TOP * 2 + 1] = {0};
	double *pad = calloc(total > 0 ? (size_t)total : 1, sizeof *pad), *med = calloc(count > 0 ? (size_t)count : 1, sizeof *med);
	if (!pad || !med || width > (int)(sizeof window / sizeof window[0])) {
		free(pad), free(med);
		return character_fail(error, "The head outline is too short to be smoothed");
	}
	for (int i = 0; i < total; i++) {
		const int k = i - reach;
		pad[i] = values[k < 0 ? 0 : k >= count ? count - 1 : k];
	}
	for (int j = 0; j < count; j++) {
		bool nan = false;
		for (int k = 0; k < width; k++) window[k] = pad[j + k], nan |= isnan(window[k]);
		for (int a = 1; a < width; a++)
			for (int b = a; b > 0 && window[b - 1] > window[b]; b--) {
				const double t = window[b - 1];
				window[b - 1] = window[b], window[b] = t;
			}
		med[j] = nan ? NAN : window[width / 2];
	}
	for (int i = 0; i < total; i++) {
		const int k = i - reach;
		pad[i] = med[k < 0 ? 0 : k >= count ? count - 1 : k];
	}
	for (int j = 0; j < count; j++) {
		double sum = 0;
		for (int k = 0; k < width; k++) sum += pad[j + k];
		values[j] = sum / width;
	}
	free(pad), free(med);
	return true;
}

/* A number of the head's specification, NAN when it is not there. The steps run only after skull_take has checked them. */
static double skull_spec(const skull_t *skull, const char *group, const char *key, int index) {
	const json_t *value = json_get(json_get(skull->head, group), key);
	if (index >= 0) value = json_at(value, index);
	return value && value->kind == JSON_NUMBER ? value->number : NAN;
}

static void skull_free(skull_t *skull) {
	free(skull->marks), free(skull->outer), free(skull->half), free(skull->front), free(skull->back);
	memset(skull, 0, sizeof *skull);
}

static int skull_mark_index(const char *name) {
	for (int i = 0; i < SKULL_MARK_COUNT; i++)
		if (!strcmp(SKULL_MARKS[i], name)) return i;
	return -1;
}

/* The landmark's x or y, NAN for a name that is not one of SKULL_MARKS. */
static double skull_mark_value(const skull_t *skull, const char *name, int axis) {
	const int i = skull_mark_index(name);
	return i < 0 || !skull->marks ? NAN : skull->marks[i][axis];
}

static const double *skull_mark(const skull_t *skull, const char *name) {
	const int i = skull_mark_index(name);
	return i < 0 || !skull->marks ? NULL : skull->marks[i];
}

/* Drawn.row and Drawn.height. */
static double skull_row(const skull_t *skull, double height) { return skull->chin - height / skull->scale; }
static double skull_height(const skull_t *skull, double row) { return (skull->chin - row) * skull->scale; }

/* Drawn.depth: from the middle of the ear, in millimetres. */
static double skull_depth(const skull_t *skull, double column) { return (skull_spec(skull, "side", "ear", 0) - column) * skull->factor; }

/* Drawn.width: the half width of the front view at a height. */
static double skull_width(const skull_t *skull, double height) {
	return skull_index_interp(skull_row(skull, height), skull->half, skull->sheet->height) * skull->scale;
}

/* Drawn.side: depth of the front or the back edge of the profile, `line` holding one column per row of the sheet. */
static double skull_side(const skull_t *skull, double height, const double *line) {
	const double row = drawing_interp(skull_row(skull, height), skull->rows[0], skull->rows[1], skull->knots);
	return skull_depth(skull, skull_index_interp(row, line, skull->sheet->height));
}

/* Columns and rows of one point on the front, the profile and the back drawing. */
static void skull_places(const skull_t *skull, vec_t point, double places[VIEWS][2]) {
	const json_t *front = json_get(skull->head, "front");
	const json_t *half = json_get(front, "half");
	const double way = half && half->kind == JSON_STRING && !strcmp(half->string, "right") ? 1 : -1;
	const double row = skull_row(skull, point.y);
	const double ear_y = skull_spec(skull, "back", "earY", -1) - skull_spec(skull, "side", "ear", 1);
	const double chin_y = skull_spec(skull, "side", "chinY", -1);
	const double xs[4] = {skull->crowns[0], skull_mark_value(skull, "iris", 1), skull->chin, skull->chin + SKULL_BACK_SPAN};
	const double ys[4] = {skull->crowns[2], ear_y + skull_spec(skull, "eyeProfile", "iris", 1), ear_y + chin_y, ear_y + chin_y + SKULL_BACK_SPAN};
	places[VIEW_FRONT][0] = skull_spec(skull, "front", "axis", -1) + way * point.x / skull->scale;
	places[VIEW_FRONT][1] = row;
	places[VIEW_SIDE][0] = skull_spec(skull, "side", "ear", 0) - point.z / skull->factor;
	places[VIEW_SIDE][1] = drawing_interp(row, skull->rows[0], skull->rows[1], skull->knots);
	places[VIEW_BACK][0] = skull_spec(skull, "back", "axis", -1) - way * point.x / skull->scale;
	places[VIEW_BACK][1] = drawing_interp(row, xs, ys, 4);
}

/* Every landmark the steps read, from the drawing's list or from the expression. */
static bool skull_take_marks(skull_t *skull, const json_t *spec_json, char error[CHARACTER_ERROR]) {
	const json_t *landmarks = json_get(skull->head, "landmarks");
	const json_t *expression = json_get(spec_json, "expression");
	const bool lips = skull_truthy(expression);
	char message[CHARACTER_ERROR];
	for (int k = 0; k < SKULL_MARK_COUNT; k++) {
		const char *name = SKULL_MARKS[k];
		const bool lip = !strcmp(name, "upperLip") || !strcmp(name, "mouth") || !strcmp(name, "lowerLip") || !strcmp(name, "corner");
		if (lips && lip) continue;
		if (!skull_pair(json_get(landmarks, name), skull->marks[k])) {
			snprintf(message, sizeof message, "Head landmark %s is missing", name);
			return character_fail(error, message);
		}
	}
	if (!lips) return true;
	double mouth = NAN, upper = NAN, lower = NAN, half = NAN;
	if (!skull_number(json_get(expression, "mouthY"), &mouth) || !skull_number(json_get(expression, "upperLip"), &upper) ||
	    !skull_number(json_get(expression, "lowerLip"), &lower) || !skull_number(json_get(expression, "halfWidth"), &half))
		return character_fail(error, "The expression needs mouthY, upperLip, lowerLip and halfWidth");
	const double set[4][2] = {{0, mouth - upper}, {0, mouth}, {0, mouth + lower}, {half, mouth + SKULL_EXPRESSION_CORNER}};
	const char *lip_names[4] = {"upperLip", "mouth", "lowerLip", "corner"};
	for (int k = 0; k < 4; k++) skull->marks[skull_mark_index(lip_names[k])][0] = set[k][0], skull->marks[skull_mark_index(lip_names[k])][1] = set[k][1];
	return true;
}

/* The eye profile gives the nasion, brow, corner, lid and iris. */
static bool skull_take_eyes(const json_t *head, char error[CHARACTER_ERROR]) {
	static const char *const EYES[] = {"nasion", "brow", "corner", "lid", "iris"};
	const json_t *profile = json_get(head, "eyeProfile");
	for (int k = 0; k < (int)(sizeof EYES / sizeof EYES[0]); k++) {
		double pair[2];
		if (!skull_pair(json_get(profile, EYES[k]), pair)) return character_fail(error, "The eye profile is missing a point");
	}
	return true;
}

/* Drawn's outline: the half width of the head at `row`, where `base` is the row of the skull's base and `top` its top. */
static double skull_dome(double row, double base, double top, double fullness) {
	const double share = skull_clip((base - row) / (base - top), 0, 1);
	return pow(skull_maximum(1 - pow(share, fullness), 0), 1 / fullness);
}

/* The first and last row on which the ears widen the outline. */
static bool skull_ears(const skull_t *skull, const double *half, int *top_out, int *low_out, char error[CHARACTER_ERROR]) {
	const int rows = skull->sheet->height;
	const int brow = (int)nearbyint(skull_mark_value(skull, "browPeak", 1)), chin = (int)nearbyint(skull->chin);
	const int middle = (int)nearbyint(skull_spec(skull, "side", "ear", 1) - skull_spec(skull, "side", "chinY", -1) + skull->chin);
	int top = middle - SKULL_EAR_SPAN, low = middle + SKULL_EAR_SPAN;
	bool found = false;
	for (int y = middle; y > brow - SKULL_EAR_SEARCH_TOP && !found; y--) {
		if (y - 3 < 0 || y >= rows) return character_fail(error, "The outline of the head is too short for its ears");
		if (half[y] - half[y - 3] > SKULL_EAR_STEP) top = y, found = true;
	}
	found = false;
	for (int y = middle; y < chin - SKULL_EAR_SEARCH_LOW && !found; y++) {
		if (y < 0 || y + 3 >= rows) return character_fail(error, "The outline of the head is too short for its ears");
		if (half[y] - half[y + 3] > SKULL_EAR_STEP) low = y, found = true;
	}
	if (top < 1 || top >= rows || low < 0 || low + 1 >= rows) return character_fail(error, "The outline of the head is too short for its ears");
	while (half[top - 1] < half[top] - SKULL_EAR_DROP) {
		if (--top < 1) return character_fail(error, "The outline of the head is too short for its ears");
	}
	while (half[low + 1] < half[low] - SKULL_EAR_DROP) low++;
	*top_out = top, *low_out = low;
	return true;
}

/* First row from `first` on which the line stops moving forwards, for `reach` rows, where `sign` gives the direction. */
static int skull_turn(const double *line, int rows, int first, int stop, double sign, int reach) {
	for (int y = first; y < stop && y + 1 < rows; y++) {
		double least = INFINITY;
		for (int k = y + 1; k <= y + reach && k < rows; k++) least = skull_py_min(least, sign * line[k]);
		if (sign * line[y] < least + SKULL_TURN_TOLERANCE) return y;
	}
	return first;
}

/* Ties the tip and the root of the nose together in both drawings, where a chin lifted by a few degrees moves them. */
static void skull_nose(skull_t *skull) {
	const int rows = skull->sheet->height;
	const double chin = skull->rows[1][2];
	const int eye = (int)nearbyint(skull->rows[1][1]);
	const int first = eye + (int)nearbyint(SKULL_NOSE_FIRST * (chin - eye));
	const int tip = skull_turn(skull->front, rows, first, (int)nearbyint(chin), 1, SKULL_NOSE_TIP_REACH);
	const int root = skull_turn(skull->front, rows, tip + 1, (int)nearbyint(chin), -1, SKULL_NOSE_ROOT_REACH);
	if (first < tip && tip < root - 2 && (double)(root - tip) < SKULL_NOSE_SPAN * (chin - eye)) {
		const double new_front[6] = {skull->rows[0][0], skull->rows[0][1], skull_mark_value(skull, "tip", 1), skull_mark_value(skull, "base", 1),
		                             skull->rows[0][2], skull->rows[0][3]};
		const double new_side[6] = {skull->rows[1][0], skull->rows[1][1], tip, root, skull->rows[1][2], skull->rows[1][3]};
		memcpy(skull->rows[0], new_front, sizeof new_front), memcpy(skull->rows[1], new_side, sizeof new_side);
		skull->knots = 6;
	}
}

/* Hair and collar come off the outline: a skull is never fuller than the dome above the brow, and the jaw has the last word below. */
static bool skull_hair(skull_t *skull, char error[CHARACTER_ERROR]) {
	const int rows = skull->sheet->height;
	const double brow = skull_mark_value(skull, "browPeak", 1), jaw = skull_mark_value(skull, "jaw", 1);
	double fullness = SKULL_DOME;
	const json_t *hair = json_get(skull->head, "hair");
	if (skull_truthy(hair)) {
		if (hair->kind != JSON_OBJECT) return character_fail(error, "The hair of the head must be an object");
		const json_t *value = json_get(hair, "fullness");
		if (value && !skull_number(value, &fullness)) return character_fail(error, "The hair fullness must be a number");
	}
	const double wide = skull_spec(skull, "front", "jawHalf", -1);
	if (isnan(wide)) return character_fail(error, "The front view needs jawHalf");
	const int at_brow = (int)nearbyint(brow);
	if (at_brow < 0 || at_brow >= rows) return character_fail(error, "The brow lies outside the drawing");
	double temple = skull->half[at_brow];
	const json_t *given = json_get(json_get(skull->head, "front"), "templeHalf");
	if (given && !skull_number(given, &temple)) return character_fail(error, "The temple half must be a number");
	for (int y = 0; y < rows && y < brow; y++) skull->half[y] = skull_minimum(skull->half[y], temple * skull_dome(y, brow, skull->crowns[0], fullness));
	const double xs[3] = {(double)skull->ear[0], jaw, skull->chin};
	const double ys[3] = {temple * SKULL_TEMPLE_GROWTH, wide * SKULL_JAW_CORNER, wide * SKULL_JAW_CHIN};
	for (int y = 0; y < rows; y++) skull->half[y] = skull_minimum(skull->half[y], skull_interp_left(y, xs, ys, 3));
	const double level = drawing_interp(brow, skull->rows[0], skull->rows[1], skull->knots);
	const int at_level = (int)nearbyint(level);
	if (at_level < 0 || at_level >= rows) return character_fail(error, "The profile of the brow lies outside the drawing");
	const double ends[2] = {skull->front[at_level], skull->back[at_level]};
	const double middle = (0 + ends[0] + ends[1]) / 2;
	for (int y = 0; y < rows && y < level; y++) {
		const double reach = skull_dome(y, level, skull->crowns[1], fullness);
		skull->front[y] = skull_maximum(skull->front[y], middle + (ends[0] - middle) * reach);
		skull->back[y] = skull_minimum(skull->back[y], middle + (ends[1] - middle) * reach);
	}
	return true;
}

/* Every array of the drawn head, from the sheet and the specification. `tall` is the height from the chin to the top of the mesh head. */
static bool skull_take_drawn(skull_t *skull, const sheet_t *sheet, const spec_t *spec, double tall, char error[CHARACTER_ERROR]) {
	const int rows = sheet->height;
	double *left = NULL, *right = NULL, *raw = NULL;
	skull->sheet = sheet;
	skull->head = json_get(spec->json, "head");
	if (!skull->head || skull->head->kind != JSON_OBJECT) return character_fail(error, "The specification has no head");
	skull->marks = calloc(SKULL_MARK_COUNT, sizeof *skull->marks);
	left = calloc((size_t)rows, sizeof *left), right = calloc((size_t)rows, sizeof *right), raw = calloc((size_t)rows, sizeof *raw);
	skull->outer = calloc((size_t)rows, sizeof *skull->outer), skull->half = calloc((size_t)rows, sizeof *skull->half);
	skull->front = calloc((size_t)rows, sizeof *skull->front), skull->back = calloc((size_t)rows, sizeof *skull->back);
	if (!skull->marks || !left || !right || !raw || !skull->outer || !skull->half || !skull->front || !skull->back) {
		free(left), free(right), free(raw);
		return character_fail(error, "Out of memory");
	}
	if (!skull_take_marks(skull, spec->json, error) || !skull_take_eyes(skull->head, error)) goto fail;
	const json_t *crown = json_get(skull->head, "crownY");
	for (int v = 0; v < VIEWS; v++) {
		if (skull_truthy(crown)) {
			if (!skull_number(json_at(crown, v), &skull->crowns[v])) {
				character_fail(error, "The head crowns need three numbers");
				goto fail;
			}
		} else {
			skull->crowns[v] = sheet->heads[v].top;
		}
	}
	skull->chin = skull_mark_value(skull, "chin", 1);
	skull->scale = tall / (skull->chin - skull->crowns[0]);
	skull->ear[0] = skull->ear[1] = 0;

	/* The front view, with the ears taken off. */
	const box_t front_box = sheet->heads[VIEW_FRONT];
	const double axis = skull_spec(skull, "front", "axis", -1);
	if (isnan(axis)) {
		character_fail(error, "The front view needs an axis");
		goto fail;
	}
	sheet_edges(sheet, axis, (front_box.right - front_box.left) / 2. + 2, left, right);
	for (int y = 0; y < rows; y++) raw[y] = (right[y] - left[y]) / 2 + SKULL_INSET;
	memcpy(skull->outer, raw, (size_t)rows * sizeof *raw);
	if (!skull_smooth(skull->outer, rows, 1, error)) goto fail;
	int top = 0, low = 0;
	if (!skull_ears(skull, raw, &top, &low, error)) goto fail;
	skull->ear[0] = top, skull->ear[1] = low;
	memcpy(skull->half, raw, (size_t)rows * sizeof *raw);
	for (int y = top; y < low; y++) {
		const double xs[2] = {top - 1., (double)low}, ys[2] = {raw[top - 1], raw[low]};
		skull->half[y] = drawing_interp(y, xs, ys, 2);
	}
	const json_t *front_json = json_get(skull->head, "front");
	if (skull_truthy(json_get(front_json, "earHalf"))) {
		double reach = NAN;
		if (!skull_number(json_get(front_json, "earHalf"), &reach)) {
			character_fail(error, "The ear half must be a number");
			goto fail;
		}
		for (int y = 0; y < rows; y++) skull->outer[y] = skull_minimum(skull->outer[y], reach);
		for (int y = top; y < rows; y++) skull->half[y] = skull_minimum(skull->half[y], SKULL_EAR_ROOT * reach);
	}
	if (!skull_smooth(skull->half, rows, 2, error)) goto fail;

	/* The profile. */
	const box_t side_box = sheet->heads[VIEW_SIDE];
	const double chin_side = skull_spec(skull, "side", "chinY", -1);
	if (isnan(chin_side)) {
		character_fail(error, "The profile needs side chinY");
		goto fail;
	}
	const double eye = skull_mark_value(skull, "iris", 1), eye_side = skull_spec(skull, "eyeProfile", "iris", 1);
	const double below = side_box.bottom - chin_side;
	skull->rows[0][0] = skull->crowns[0], skull->rows[0][1] = eye, skull->rows[0][2] = skull->chin, skull->rows[0][3] = skull->chin + below;
	skull->rows[1][0] = skull->crowns[1], skull->rows[1][1] = eye_side, skull->rows[1][2] = chin_side, skull->rows[1][3] = side_box.bottom;
	skull->knots = 4;
	skull->factor = tall / (chin_side - skull->crowns[1]);
	sheet_edges(sheet, (side_box.left + side_box.right) / 2., (side_box.right - side_box.left) / 2. + 2, left, right);
	memcpy(skull->front, left, (size_t)rows * sizeof *left), memcpy(skull->back, right, (size_t)rows * sizeof *right);
	if (!skull_smooth(skull->front, rows, 1, error) || !skull_smooth(skull->back, rows, 2, error)) goto fail;
	for (int y = 0; y < rows; y++) skull->front[y] -= SKULL_INSET, skull->back[y] += SKULL_INSET;
	const json_t *side_json = json_get(skull->head, "side");
	const json_t *rear = json_get(side_json, "rear");
	if (rear) {
		double limit = NAN;
		if (!skull_number(rear, &limit)) {
			character_fail(error, "The rear of the profile must be a number");
			goto fail;
		}
		for (int y = 0; y < rows; y++) skull->back[y] = skull_minimum(skull->back[y], limit);
	}
	skull_nose(skull);
	if (!skull_hair(skull, error)) goto fail;
	free(left), free(right), free(raw);
	return true;

fail:
	free(left), free(right), free(raw);
	return false;
}

static bool skull_take(skull_t *skull, const sheet_t *sheet, const spec_t *spec, double tall, char error[CHARACTER_ERROR]) {
	memset(skull, 0, sizeof *skull);
	if (skull_take_drawn(skull, sheet, spec, tall, error)) return true;
	skull_free(skull);
	return false;
}

/* Index of a vertex in the ascending list `ids`, or -1. */
static int skull_find_vertex(const int *ids, int count, int vertex) {
	int lo = 0, hi = count - 1;
	while (lo <= hi) {
		const int mid = (lo + hi) / 2;
		if (ids[mid] == vertex) return mid;
		if (ids[mid] < vertex) lo = mid + 1;
		else hi = mid - 1;
	}
	return -1;
}

static double skull_det3(const turn_t *m) {
	const double (*a)[3] = m->at;
	return a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1]) - a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0]) +
	       a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]);
}

/* The welded points of the head and the neck, numbered by their first vertex, with the head's faces first. */
static bool skull_zones(skull_work_t *w, const mesh_t *mesh, const rig_t *rig, char error[CHARACTER_ERROR]) {
	const int bone = rig_joint(rig, "Head");
	if (bone < 0) return character_fail(error, "The rig has no bone named Head");
	bool used[MESH_VERTICES] = {false};
	mesh_used(mesh, GROUP_HEAD, used);
	mesh_used(mesh, GROUP_NECK, used);
	int ids[MESH_VERTICES], n = 0;
	for (int i = 0; i < mesh->vertices; i++)
		if (used[i]) ids[n++] = i;
	vec_t *pose = calloc(mesh->vertices ? (size_t)mesh->vertices : 1, sizeof *pose);
	if (!pose) return character_fail(error, "Out of memory");
	mesh_pose(mesh, rig->bind, pose, NULL);
	vec_t pts[MESH_VERTICES];
	for (int k = 0; k < n; k++) pts[k] = vec_scale(pose[ids[k]], 1000);
	free(pose);
	int weld[MESH_VERTICES], rank[MESH_VERTICES];
	const int unique = mesh_weld(pts, n, -1, weld);
	for (int u = 0; u < unique; u++) rank[u] = -1;
	int next = 0;
	for (int k = 0; k < n; k++)
		if (rank[weld[k]] < 0) rank[weld[k]] = next, w->rest[next++] = pts[k];
	w->count = next;
	w->faces = 0;
	for (int g = 0; g < 2; g++) {
		const group_t group = g ? GROUP_NECK : GROUP_HEAD;
		bool *side = g ? w->neck : w->head;
		for (int f = 0; f < mesh->faces[group]; f++) {
			for (int c = 0; c < 3; c++) {
				const int k = skull_find_vertex(ids, n, mesh->face[group][f][c]);
				if (k < 0) return character_fail(error, "A face of the head uses a vertex outside the head");
				w->face[w->faces][c] = rank[weld[k]];
				side[rank[weld[k]]] = true;
			}
			w->faces++;
		}
		if (!g) w->head_faces = w->faces;
	}
	for (int i = 0; i < w->count; i++) w->seam[i] = w->head[i] && w->neck[i];
	w->attached = 0;
	for (int k = 0; k < n; k++) {
		const int L = rank[weld[k]];
		if (!w->head[L]) continue;
		w->ids[w->attached] = ids[k], w->lookup[w->attached] = L, w->attached++;
	}
	for (int a = 0; a < w->attached; a++) {
		const vertex_t *v = &mesh->vertex[w->ids[a]];
		if (v->holds != 1 || v->hold[0].joint != bone) return character_fail(error, "The head needs a rigid binding to the Head bone");
	}
	const turn_t *turn = &rig->bind[bone].turn;
	const double cube = cbrt(skull_det3(turn));
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 3; j++) w->rotation.at[i][j] = turn->at[i][j] / cube;
	w->inverse = *turn;
	return true;
}

static int skull_station_find(const skull_work_t *w, const char *name) {
	for (int s = 0; s < w->stations; s++)
		if (!strcmp(w->station[s].name, name)) return s;
	return -1;
}

/* A station from the anchors around which the given stations meet, without the points of any anchor; `minus` takes one more away. */
static bool skull_station_add(skull_work_t *w, const char *name, const char *const *keys, int count, const char *minus, char error[CHARACTER_ERROR]) {
	skull_station_t *s = &w->station[w->stations];
	snprintf(s->name, sizeof s->name, "%s", name);
	for (int i = 0; i < w->count; i++) s->at[i] = !w->known[i];
	for (int k = 0; k < count; k++) {
		const int j = skull_station_find(w, keys[k]);
		if (j < 0) return character_fail(error, "The head is missing a mark that its stations need");
		bool around[MESH_VERTICES] = {false};
		for (int f = 0; f < w->faces; f++) {
			bool touch = false;
			for (int c = 0; c < 3; c++) touch |= w->station[j].at[w->face[f][c]];
			if (touch)
				for (int c = 0; c < 3; c++) around[w->face[f][c]] = true;
		}
		for (int i = 0; i < w->count; i++) s->at[i] = s->at[i] && around[i];
	}
	if (minus) {
		const int m = skull_station_find(w, minus);
		if (m < 0) return character_fail(error, "The head is missing a mark that its stations need");
		for (int i = 0; i < w->count; i++) s->at[i] = s->at[i] && !w->station[m].at[i];
	}
	w->stations++;
	return true;
}

/* The anchors of the mesh on the fitted head, then the stations that sit between them. */
static bool skull_stations(skull_work_t *w, const mesh_t *mesh, char error[CHARACTER_ERROR]) {
	w->stations = 0;
	for (int a = 0; a < mesh->anchors; a++) {
		skull_station_t *s = &w->station[w->stations++];
		snprintf(s->name, sizeof s->name, "%s", mesh->anchor[a].name);
		for (int k = 0; k < mesh->anchor[a].count; k++) {
			const int j = skull_find_vertex(w->ids, w->attached, mesh->anchor[a].at[k]);
			if (j < 0) return character_fail(error, "A mark of the face is not on the head");
			s->at[w->lookup[j]] = true;
		}
	}
	for (int i = 0; i < w->count; i++) {
		w->known[i] = false;
		for (int s = 0; s < w->stations; s++) w->known[i] = w->known[i] || w->station[s].at[i];
	}
	for (int k = 0; k < SKULL_ANCHOR_COUNT; k++) {
		if (skull_station_find(w, SKULL_ANCHORS[k]) < 0) {
			char message[CHARACTER_ERROR];
			snprintf(message, sizeof message, "The head has no mark named %s", SKULL_ANCHORS[k]);
			return character_fail(error, message);
		}
	}
	static const char *const ROOT[] = {"bridge", "browStart", "innerEye"};
	static const char *const DORSUM[] = {"bridge", "innerEye", "upper"};
	static const char *const MALAR[] = {"outerEye", "ala", "lowerLid"};
	static const char *const PHILTRUM[] = {"base", "corner", "nostril"};
	static const char *const GLABELLA[] = {"bridge", "browStart"};
	return skull_station_add(w, "root", ROOT, 3, NULL, error) && skull_station_add(w, "dorsum", DORSUM, 3, NULL, error) &&
	       skull_station_add(w, "malar", MALAR, 3, NULL, error) && skull_station_add(w, "philtrum", PHILTRUM, 3, NULL, error) &&
	       skull_station_add(w, "glabella", GLABELLA, 2, "root", error);
}

/* Mean of a coordinate of the points on a station. NAN for an empty station. */
static bool skull_mean(const skull_work_t *w, const char *name, const vec_t *values, int axis, double *out, char error[CHARACTER_ERROR]) {
	const int s = skull_station_find(w, name);
	if (s < 0) {
		char message[CHARACTER_ERROR];
		snprintf(message, sizeof message, "The head has no mark named %s", name);
		return character_fail(error, message);
	}
	double sum = 0;
	int count = 0;
	for (int i = 0; i < w->count; i++)
		if (w->station[s].at[i]) sum += values[i].at[axis], count++;
	*out = sum / count;
	return true;
}

static bool skull_in_station(const skull_work_t *w, int i) {
	for (int s = 0; s < w->stations; s++)
		if (w->station[s].at[i]) return true;
	return false;
}

/* Levels of one coordinate: pairs of (mesh, drawing) in ascending order. Values beyond the ends go on by the same slope. */
typedef struct {
	int count;
	double at[6], value[6];
} skull_map_t;

static bool skull_map_make(skull_map_t *map, const double pairs[][2], int count, char error[CHARACTER_ERROR]) {
	map->count = count;
	for (int k = 0; k < count; k++) map->at[k] = pairs[k][0], map->value[k] = pairs[k][1];
	for (int a = 1; a < count; a++)
		for (int b = a; b > 0 && (map->at[b - 1] > map->at[b] || (map->at[b - 1] == map->at[b] && map->value[b - 1] > map->value[b])); b--) {
			const double t = map->at[b - 1], u = map->value[b - 1];
			map->at[b - 1] = map->at[b], map->value[b - 1] = map->value[b], map->at[b] = t, map->value[b] = u;
		}
	for (int k = 1; k < count; k++)
		if (map->value[k] - map->value[k - 1] <= 0) return character_fail(error, "Head landmarks are out of order");
	return true;
}

static double skull_map_apply(const skull_map_t *map, double y) {
	const int n = map->count;
	if (y < map->at[0]) return map->value[0] + y - map->at[0];
	if (y > map->at[n - 1]) return map->value[n - 1] + y - map->at[n - 1];
	return drawing_interp(y, map->at, map->value, n);
}

/* Extreme of the surface on each level, from every edge of the body that crosses it. Levels that find nothing are read from their neighbours. */
static bool skull_outline(const skull_work_t *w, const double *levels, const double *values, bool biggest, double clear, double pivot_z, double *out,
                          char error[CHARACTER_ERROR]) {
	double found[SKULL_LEVELS];
	for (int l = 0; l < SKULL_LEVELS; l++) found[l] = NAN;
	for (int f = 0; f < w->faces; f++)
		for (int e = 0; e < 3; e++) {
			int a = w->face[f][e], b = w->face[f][(e + 1) % 3];
			if (a > b) {
				const int t = a;
				a = b, b = t;
			}
			if (!w->body[a] || !w->body[b]) continue;
			for (int l = 0; l < SKULL_LEVELS; l++) {
				const double span = w->q[b].y - w->q[a].y;
				const double t = (levels[l] - w->q[a].y) / (w->q[b].y == w->q[a].y ? 1e-9 : span);
				if (!(t >= 0 && t <= 1)) continue;
				const double v = values[a] + t * (values[b] - values[a]);
				found[l] = isnan(found[l]) ? v : biggest ? skull_py_max(found[l], v) : skull_py_min(found[l], v);
			}
		}
	const double centre = clear > 0 ? pivot_z : 0 * pivot_z;
	double xs[SKULL_LEVELS], ys[SKULL_LEVELS];
	int n = 0;
	for (int l = 0; l < SKULL_LEVELS; l++) {
		if (isnan(found[l]) || !(fabs(found[l] - centre) > clear)) continue;
		xs[n] = levels[l], ys[n] = found[l], n++;
	}
	if (!n) return character_fail(error, "The outline of the head has no level to read");
	for (int l = 0; l < SKULL_LEVELS; l++) out[l] = drawing_interp(levels[l], xs, ys, n);
	return true;
}

/* surface.smooth: unit normals of the welded faces, weighted by their angles at each point. */
static bool skull_normals(skull_work_t *w, const vec_t *points, char error[CHARACTER_ERROR]) {
	for (int i = 0; i < w->count; i++) w->sums[i] = vec(0, 0, 0);
	for (int f = 0; f < w->faces; f++)
		for (int c = 0; c < 3; c++) {
			const int at = w->face[f][c];
			const vec_t cur = points[at], next = points[w->face[f][(c + 1) % 3]], prev = points[w->face[f][(c + 2) % 3]];
			const vec_t a = vec_sub(next, cur), b = vec_sub(prev, cur);
			const vec_t normal = vec_cross(a, b);
			const double length = vec_length(normal);
			if (length == 0) return character_fail(error, "Collapsed triangle in the bind pose");
			const double angle = atan2(length, vec_dot(a, b));
			w->sums[at] = vec_add(w->sums[at], vec_scale(normal, angle / length));
		}
	for (int i = 0; i < w->count; i++) {
		const double size = vec_length(w->sums[i]);
		if (size == 0) return character_fail(error, "Undefined vertex normal");
		w->normal[i] = vec(w->sums[i].x / size, w->sums[i].y / size, w->sums[i].z / size);
	}
	return true;
}

/* Rounds a section: the depth at a share of its half width. */
static double skull_round(double share) { return pow(1 - pow(skull_py_min(share, 1.), SKULL_BOW), 1 / SKULL_BOW); }

static bool skull_put(skull_work_t *w, const char *key, double away, double height, double depth, char error[CHARACTER_ERROR]) {
	const int s = skull_station_find(w, key);
	if (s < 0) {
		char message[CHARACTER_ERROR];
		snprintf(message, sizeof message, "The head has no mark named %s", key);
		return character_fail(error, message);
	}
	for (int i = 0; i < w->count; i++)
		if (w->station[s].at[i]) w->goal_set[i] = true, w->goal[i] = vec(skull_sign(w->p[i].x) * away, height, depth);
	return true;
}

typedef struct { double x, y; } point2_t;

static point2_t skull_at(const skull_t *d, const char *key) {
	return (point2_t){skull_mark_value(d, key, 0) * d->scale, skull_height(d, skull_mark_value(d, key, 1))};
}

/* The landmarks of the face: where each is drawn, and the planes between them. `curve` is the face without its nose. */
static bool skull_face(skull_work_t *w, const skull_t *d, const double *curve, char error[CHARACTER_ERROR]) {
	const double nasion = skull_depth(d, skull_spec(d, "eyeProfile", "nasion", 0)), brow = skull_depth(d, skull_spec(d, "eyeProfile", "brow", 0));
	const double corner = skull_depth(d, skull_spec(d, "eyeProfile", "corner", 0)), lid = skull_depth(d, skull_spec(d, "eyeProfile", "lid", 0));
	const double iris = skull_depth(d, skull_spec(d, "eyeProfile", "iris", 0));
	const double *levels = w->levels;
#define SKULL_EDGE(y) skull_side(d, (y), d->front)
#define SKULL_SKIN(y) drawing_interp((y), levels, curve, SKULL_LEVELS)
	for (int i = 0; i < w->count; i++) w->goal_set[i] = false;
	static const char *const FIRST[] = {"bridge", "base", "upperLip", "mouth", "lowerLip", "chin"};
	for (int k = 0; k < 6; k++) {
		const point2_t a = skull_at(d, FIRST[k]);
		double depth = SKULL_EDGE(a.y);
		if (!strcmp(FIRST[k], "bridge")) depth = nasion;
		if (!strcmp(FIRST[k], "base")) depth = (SKULL_EDGE(a.y) + SKULL_SKIN(a.y)) / 2;
		if (!skull_put(w, FIRST[k], a.x, a.y, depth, error)) return false;
	}
	const double by = skull_at(d, "base").y, ry = skull_at(d, "bridge").y, ty = skull_at(d, "tip").y;
	const double tip = SKULL_EDGE(ty);
	const point2_t ala = skull_at(d, "ala");
	const double wing = ala.x, wy = ala.y;
	if (!skull_put(w, "tip", 0, ty, tip, error)) return false;
	const double upper_y = ty + SKULL_FACE_UPPER_RIDGE * (ry - ty);
	if (!skull_put(w, "upper", SKULL_FACE_UPPER_WING * wing, upper_y, SKULL_EDGE(upper_y), error)) return false;
	const double under_y = by + SKULL_FACE_UNDERSIDE * (ty - by);
	if (!skull_put(w, "underside", 0, under_y, SKULL_EDGE(under_y), error)) return false;
	const double flank_y = ty + SKULL_FACE_FLANK_RIDGE * (ry - ty);
	if (!skull_put(w, "flank", SKULL_FACE_FLANK_WING * wing, flank_y, tip - SKULL_FACE_FLANK_DEPTH * wing, error)) return false;
	if (!skull_put(w, "shoulder", SKULL_FACE_SHOULDER_WING * wing, ty - SKULL_FACE_SHOULDER_HEIGHT * (ry - ty), tip - SKULL_FACE_SHOULDER_DEPTH * wing,
	               error))
		return false;
	const double dorsum_y = ty + SKULL_FACE_DORSUM_RIDGE * (ry - ty);
	if (!skull_put(w, "dorsum", SKULL_FACE_DORSUM_WING * wing, dorsum_y, SKULL_EDGE(dorsum_y), error)) return false;
	const double plane = SKULL_SKIN(wy);
	if (!skull_put(w, "ala", wing, wy, plane + SKULL_FACE_ALA_DEPTH * (tip - plane), error)) return false;
	const point2_t nostril = skull_at(d, "nostril");
	if (!skull_put(w, "nostril", nostril.x, skull_py_min(nostril.y, by + SKULL_FACE_NOSTRIL_HEIGHT * (ty - by)),
	               plane + SKULL_FACE_NOSTRIL_DEPTH * (tip - plane), error))
		return false;
	const double lip_mid = (by + skull_at(d, "upperLip").y) / 2;
	if (!skull_put(w, "philtrum", 0, lip_mid, SKULL_SKIN(lip_mid), error)) return false;
	const point2_t peak = skull_at(d, "browPeak");
	const double peak_share = peak.x / skull_width(d, peak.y);
	const double brow_peak = brow * skull_round(peak_share);
	const struct { const char *key; double depth; } rest[] = {
	    {"browStart", brow + 1},
	    {"browPeak", brow_peak},
	    {"browEnd", corner + SKULL_BROW_END * (brow - corner)},
	    {"upperLid", lid},
	    {"lowerLid", (lid + iris) / 2},
	    {"innerEye", (nasion + iris) / 2 - SKULL_BROW_INNER},
	    {"outerEye", corner},
	};
	for (int k = 0; k < (int)(sizeof rest / sizeof rest[0]); k++) {
		const point2_t a = skull_at(d, rest[k].key);
		if (!skull_put(w, rest[k].key, a.x, a.y, rest[k].depth, error)) return false;
	}
	const point2_t upper_lid = skull_at(d, "upperLid");
	if (!skull_put(w, "crease", SKULL_CREASE_BROW * peak.x + (1 - SKULL_CREASE_BROW) * upper_lid.x,
	               SKULL_CREASE_BROW * peak.y + (1 - SKULL_CREASE_BROW) * upper_lid.y, iris, error))
		return false;
	const double start_y = skull_at(d, "browStart").y;
	const point2_t inner = skull_at(d, "innerEye");
	if (!skull_put(w, "root", 0.5 * inner.x, SKULL_ROOT_BRIDGE * ry + SKULL_ROOT_BROW * start_y, nasion + SKULL_ROOT_DEPTH, error)) return false;
	if (!skull_put(w, "glabella", 0, start_y, SKULL_EDGE(start_y), error)) return false;
	static const char *const LAST[] = {"corner", "cheek", "jaw"};
	for (int k = 0; k < 3; k++) {
		const point2_t a = skull_at(d, LAST[k]);
		const int s = skull_station_find(w, LAST[k]);
		if (s < 0) return character_fail(error, "The head is missing a mark that its stations need");
		for (int i = 0; i < w->count; i++)
			if (w->station[s].at[i]) w->goal_set[i] = true, w->goal[i] = vec(skull_sign(w->p[i].x) * a.x, a.y, w->q[i].z);
	}
#undef SKULL_EDGE
#undef SKULL_SKIN
	return true;
}

/* Neck seam: rounds its back and makes its two sides alike. */
static bool skull_nape(skull_work_t *w, double ear_depth, char error[CHARACTER_ERROR]) {
	int left[MESH_VERTICES], right[MESH_VERTICES], nl = 0, nr = 0;
	for (int i = 0; i < w->count; i++) {
		if (!w->seam[i] || !(w->p[i].z < ear_depth) || !(fabs(w->p[i].x) > SKULL_SEAM_WIDE)) continue;
		if (w->p[i].x > 0) left[nl++] = i;
		else right[nr++] = i;
	}
	if (!nl || nl != nr) return character_fail(error, "The seam of the neck has different points on its two sides");
	for (int side = 0; side < 2; side++) {
		int *list = side ? right : left;
		const int count = side ? nr : nl;
		for (int a = 1; a < count; a++)
			for (int b = a; b > 0 && (w->p[list[b - 1]].z > w->p[list[b]].z || (w->p[list[b - 1]].z == w->p[list[b]].z && list[b - 1] > list[b])); b--) {
				const int t = list[b - 1];
				list[b - 1] = list[b], list[b] = t;
			}
	}
	double wide = 0;
	bool any = false;
	for (int i = 0; i < w->count; i++)
		if (w->seam[i]) wide = !any ? fabs(w->q[i].x) : skull_py_max(wide, fabs(w->q[i].x)), any = true;
	double lowest = INFINITY;
	bool middle = false;
	for (int i = 0; i < w->count; i++)
		if (w->seam[i] && fabs(w->p[i].x) <= SKULL_SEAM_WIDE) lowest = skull_py_min(lowest, w->q[i].z), middle = true;
	if (!middle) return character_fail(error, "The seam of the neck has no middle");
	const double deep = -lowest;
	vec_t even[MESH_VERTICES];
	for (int k = 0; k < nl; k++) {
		const vec_t l = w->q[left[k]], r = w->q[right[k]];
		even[k] = vec((l.x + r.x * -1) / 2, (l.y + r.y * 1) / 2, (l.z + r.z * 1) / 2);
		const double out = pow(pow(fabs(even[k].x) / wide, SKULL_NAPE) + pow(skull_clip(-even[k].z, 0, INFINITY) / deep, SKULL_NAPE), 1 / SKULL_NAPE);
		const double scale = skull_maximum(out, 1);
		even[k].x /= scale, even[k].z /= scale;
	}
	for (int k = 0; k < nl; k++) {
		w->q[left[k]] = even[k];
		w->q[right[k]] = vec(even[k].x * -1, even[k].y * 1, even[k].z * 1);
	}
	return true;
}

/* Surface normals and the new places of the head's vertices, written into the mesh as its bone takes them. */
static bool skull_moved(skull_work_t *w, mesh_t *mesh, char error[CHARACTER_ERROR]) {
	if (!skull_normals(w, w->moved, error)) return false;
	for (int a = 0; a < w->attached; a++) {
		const int i = w->lookup[a];
		const vec_t d = vec_sub(w->moved[i], w->rest[i]);
		hold_t *hold = &mesh->vertex[w->ids[a]].hold[0];
		double move[3], normal[3];
		for (int k = 0; k < 3; k++) move[k] = (d.x * w->inverse.at[0][k] + d.y * w->inverse.at[1][k] + d.z * w->inverse.at[2][k]) / 1000;
		for (int k = 0; k < 3; k++)
			normal[k] = w->normal[i].at[0] * w->rotation.at[0][k] + w->normal[i].at[1] * w->rotation.at[1][k] + w->normal[i].at[2] * w->rotation.at[2][k];
		for (int k = 0; k < 3; k++) hold->point[k] = (float)((double)hold->point[k] + move[k]);
		for (int k = 0; k < 3; k++) hold->normal[k] = (float)normal[k];
	}
	return true;
}


static void skull_plain(const double *levels, double lip, double bridge, const double *line, double *out);

/* Fits the head. `goal` is the face without its nose, `base` the chin's offset, and `top` the top of the head above the chin. */
static bool skull_fit(skull_work_t *w, mesh_t *mesh, const skull_t *d, double base, double top, char error[CHARACTER_ERROR]) {
	const int n = w->count;
	double chin_y = 0;
	if (!skull_mean(w, "chin", w->p, 1, &chin_y, error)) return false;
	for (int i = 0; i < n; i++) {
		w->away[i] = fabs(w->p[i].x), w->depth[i] = w->p[i].z;
		const vec_t r = w->rest[i];
		w->ears[i] = w->head[i] && w->away[i] > SKULL_EAR_BEYOND && r.y > SKULL_EAR_LOW && r.y < SKULL_EAR_HIGH && r.z < SKULL_EAR_FRONT;
		w->body[i] = w->head[i] && !w->ears[i];
		w->loose[i] = false;
		w->goal_set[i] = false;
	}
	vec_t sum = vec(0, 0, 0);
	int ear_count = 0;
	for (int i = 0; i < n; i++)
		if (w->ears[i]) sum = vec_add(sum, w->p[i]), ear_count++;
	const vec_t mean = vec(sum.x / ear_count, sum.y / ear_count, sum.z / ear_count);
	const vec_t pivot = vec(mean.x * 0, mean.y, mean.z);

	double h_chin = 0, h_mouth = 0, h_base = 0, h_brow = 0, h_upper = 0, h_lower = 0;
	if (!skull_mean(w, "chin", w->p, 1, &h_chin, error) || !skull_mean(w, "mouth", w->p, 1, &h_mouth, error) ||
	    !skull_mean(w, "base", w->p, 1, &h_base, error) || !skull_mean(w, "browPeak", w->p, 1, &h_brow, error) ||
	    !skull_mean(w, "upperLid", w->p, 1, &h_upper, error) || !skull_mean(w, "lowerLid", w->p, 1, &h_lower, error))
		return false;
	const double lids = (h_upper + h_lower) / 2;
	const double lobe = skull_height(d, d->ear[1]), helix = skull_height(d, d->ear[0]);
	const double middle_ear = (lobe + helix) / 2;
	const double face_pairs[6][2] = {{h_chin, 0},
	                                 {h_mouth, skull_height(d, skull_mark_value(d, "mouth", 1))},
	                                 {h_base, skull_height(d, skull_mark_value(d, "base", 1))},
	                                 {lids, skull_height(d, skull_mark_value(d, "iris", 1))},
	                                 {h_brow, skull_height(d, skull_mark_value(d, "browPeak", 1))},
	                                 {top, top}};
	const double skull_pairs[3][2] = {{h_chin, 0}, {pivot.y, middle_ear}, {top, top}};
	skull_map_t face_map, skull_map;
	if (!skull_map_make(&face_map, face_pairs, 6, error) || !skull_map_make(&skull_map, skull_pairs, 3, error)) return false;

	/* Heights: the face by its landmarks, the skull behind it by crown, ear and chin. */
	double lowest = INFINITY;
	for (int i = 0; i < n; i++) {
		const double face = skull_map_apply(&face_map, w->p[i].y), skull = skull_map_apply(&skull_map, w->p[i].y);
		const double t = skull_clip((w->p[i].z - SKULL_FACE_FROM) / (SKULL_FACE_TO - SKULL_FACE_FROM), 0, 1);
		const double share = t * t * (3 - 2 * t);
		w->q[i] = w->p[i];
		w->q[i].y = skull + (face - skull) * share;
		if (w->head[i]) lowest = skull_py_min(lowest, w->q[i].y);
	}
	double *levels = w->levels;
	skull_linspace(lowest, top - 1, SKULL_LEVELS, levels);

	/* Widths: the outline of the mesh without its ears, against the drawn one. */
	double wide[SKULL_LEVELS], ratio[SKULL_LEVELS];
	if (!skull_outline(w, levels, w->away, true, 0, pivot.z, wide, error)) return false;
	for (int l = 0; l < SKULL_LEVELS; l++) ratio[l] = skull_clip(skull_width(d, levels[l]) / skull_maximum(wide[l], 4), SKULL_WIDEN_LOW, SKULL_WIDEN_HIGH);
	if (!skull_smooth(ratio, SKULL_LEVELS, 1, error)) return false;
	for (int i = 0; i < n; i++) w->q[i].x *= drawing_interp(w->q[i].y, levels, ratio, SKULL_LEVELS);

	/* Depths: the front and back edge of both, with the nose set apart. */
	double ahead[SKULL_LEVELS], behind[SKULL_LEVELS];
	if (!skull_outline(w, levels, w->depth, true, SKULL_EAR_CLEAR, pivot.z, ahead, error) ||
	    !skull_outline(w, levels, w->depth, false, SKULL_EAR_CLEAR, pivot.z, behind, error))
		return false;
	const double lip = skull_height(d, skull_mark_value(d, "upperLip", 1)), bridge = skull_height(d, skull_mark_value(d, "bridge", 1));
	double front[SKULL_LEVELS], back[SKULL_LEVELS], flat[SKULL_LEVELS], goal[SKULL_LEVELS];
	for (int l = 0; l < SKULL_LEVELS; l++) front[l] = skull_side(d, levels[l], d->front), back[l] = skull_side(d, levels[l], d->back);
	skull_plain(levels, lip, bridge, ahead, flat);
	skull_plain(levels, lip, bridge, front, goal);
	for (int i = 0; i < n; i++) {
		const double qy = w->q[i].y;
		const double flat_gap = drawing_interp(qy, levels, flat, SKULL_LEVELS) - pivot.z;
		const double behind_gap = pivot.z - drawing_interp(qy, levels, behind, SKULL_LEVELS);
		const double t = (w->p[i].z - pivot.z) / (w->p[i].z > pivot.z ? flat_gap : behind_gap);
		const double reach = t > 0 ? drawing_interp(qy, levels, goal, SKULL_LEVELS) : -drawing_interp(qy, levels, back, SKULL_LEVELS);
		w->q[i].z = skull_clip(t, -1, 1) * reach;
	}

	/* Ears keep their form. Their size and place are drawn. */
	double ear_low = INFINITY, ear_high = -INFINITY, root = INFINITY, tip = -INFINITY;
	for (int i = 0; i < n; i++)
		if (w->ears[i]) {
			ear_low = skull_py_min(ear_low, w->p[i].y), ear_high = skull_py_max(ear_high, w->p[i].y);
			root = skull_py_min(root, w->away[i]), tip = skull_py_max(tip, w->away[i]);
		}
	const double size = skull_clip(SKULL_EAR_WIDTH * (helix - lobe) / top, SKULL_EAR_TALL_LOW, SKULL_EAR_TALL_HIGH) * top / (ear_high - ear_low);
	const double middle_row = drawing_interp(skull_spec(d, "side", "ear", 1), d->rows[1], d->rows[0], d->knots);
	const double height = (skull_height(d, middle_row) + middle_ear) / 2;
	const double side = skull_width(d, middle_ear);
	double outer_high = -INFINITY;
	for (int y = d->ear[0]; y < d->ear[1]; y++) outer_high = skull_py_max(outer_high, d->outer[y]);
	const double reach = outer_high * d->scale;
	for (int i = 0; i < n; i++)
		if (w->ears[i]) {
			const double away = w->away[i];
			w->q[i] = vec(skull_sign(w->p[i].x) * (side + (away - root) / (tip - root) * skull_py_max(reach - side, 4)),
			              height + (w->p[i].y - pivot.y) * size, (w->p[i].z - pivot.z) * size * SKULL_EAR_DEPTH);
		}

	/* The skin round the root of an ear goes with it. */
	for (int i = 0; i < n; i++) {
		if (!w->body[i] || skull_in_station(w, i)) continue;
		double gap = INFINITY;
		for (int j = 0; j < n; j++) {
			if (!w->ears[j]) continue;
			const double da = fabs(w->away[i] - w->away[j]), dy = w->p[i].y - w->p[j].y, dz = w->p[i].z - w->p[j].z;
			gap = skull_py_min(gap, sqrt(da * da + dy * dy + dz * dz));
		}
		const double g = gap / SKULL_EAR_ROOT_REACH;
		const double pull = exp(-(g * g)) * (w->away[i] > SKULL_EAR_NEAR * SKULL_EAR_BEYOND ? 1 : 0);
		const double moved_y = height + (w->p[i].y - pivot.y) * size, moved_z = (w->p[i].z - pivot.z) * size * SKULL_EAR_DEPTH;
		w->q[i].y = w->q[i].y + pull * (moved_y - w->q[i].y);
		w->q[i].z = w->q[i].z + pull * (moved_z - w->q[i].z);
	}

	/* Landmarks go where they are drawn. The skin around them follows. */
	if (!skull_face(w, d, goal, error)) return false;
	int ids[MESH_VERTICES], count = 0;
	for (int i = 0; i < n; i++)
		if (w->goal_set[i]) ids[count++] = i;
	vec_t move[MESH_VERTICES];
	for (int k = 0; k < count; k++) move[k] = vec_sub(w->goal[ids[k]], w->q[ids[k]]);
	for (int i = 0; i < n; i++) w->loose[i] = w->head[i] && !w->goal_set[i] && !w->ears[i];
	for (int i = 0; i < n; i++) {
		if (!w->loose[i]) continue;
		double total = 0;
		vec_t pull = vec(0, 0, 0);
		for (int k = 0; k < count; k++) {
			const int j = ids[k];
			const double dx = w->p[i].x - w->p[j].x, dy = w->p[i].y - w->p[j].y, far = sqrt(dx * dx + dy * dy) / SKULL_SPREAD;
			const double weight = exp(-(far * far)) * (w->p[i].z > pivot.z ? 1 : 0);
			total += weight;
			pull = vec_add(pull, vec_scale(move[k], weight));
		}
		const double share = skull_py_max(total, 1);
		w->q[i] = vec_add(w->q[i], vec(pull.x / share, pull.y / share, pull.z / share));
	}
	for (int k = 0; k < count; k++) w->q[ids[k]] = vec_add(w->q[ids[k]], move[k]);
	for (int i = 0; i < n; i++) w->middle[i] = w->away[i] < SKULL_AXIS_NEAR && w->p[i].z > pivot.z && w->loose[i];
	for (int i = 0; i < n; i++)
		if (w->middle[i]) w->q[i].z = skull_side(d, w->q[i].y, d->front);
	for (int i = 0; i < n; i++)
		if (w->middle[i] && w->p[i].y < chin_y - 1) w->q[i].y = -SKULL_NECK_SINK * top, w->q[i].z = skull_side(d, -SKULL_THROAT * top, d->front);
	for (int i = 0; i < n; i++)
		if (w->away[i] < SKULL_ZERO_AWAY) w->q[i].x = 0;
	if (!skull_nape(w, pivot.z, error)) return false;

	for (int i = 0; i < n; i++) {
		const vec_t r = w->rest[i];
		if (!w->head[i]) {
			w->moved[i] = r;
			continue;
		}
		const double dx = (w->q[i].x + 0) - r.x, dy = (w->q[i].y + base) - r.y, dz = (w->q[i].z + pivot.z) - r.z;
		w->moved[i] = vec(r.x + dx, r.y + dy, r.z + dz);
	}
	return skull_moved(w, mesh, error);
}

/* Plain profile of a section on its nose: where the nose is, the line goes straight between its two ends. */
static void skull_plain(const double *levels, double lip, double bridge, const double *line, double *out) {
	const double ends[2] = {drawing_interp(lip, levels, line, SKULL_LEVELS), drawing_interp(bridge, levels, line, SKULL_LEVELS)};
	const double span[2] = {lip, bridge};
	for (int l = 0; l < SKULL_LEVELS; l++) {
		const bool nose = levels[l] > lip && levels[l] < bridge;
		out[l] = nose ? drawing_interp(levels[l], span, ends, 2) : line[l];
	}
}

static bool skull_shape_run(skull_work_t *w, mesh_t *mesh, const rig_t *rig, const sheet_t *sheet, const spec_t *spec, char error[CHARACTER_ERROR]) {
	if (!skull_zones(w, mesh, rig, error) || !skull_stations(w, mesh, error)) return false;
	double base = 0;
	if (!skull_mean(w, "chin", w->rest, 1, &base, error)) return false;
	for (int i = 0; i < w->count; i++) w->p[i] = vec(w->rest[i].x - 0, w->rest[i].y - base, w->rest[i].z - 0);
	double top = 0;
	bool any = false;
	for (int i = 0; i < w->count; i++)
		if (w->head[i]) top = !any ? w->p[i].y : skull_py_max(top, w->p[i].y), any = true;
	if (!any) return character_fail(error, "The head has no points");
	skull_t drawn;
	memset(&drawn, 0, sizeof drawn);
	if (!skull_take(&drawn, sheet, spec, top, error)) return false;
	const bool ok = skull_fit(w, mesh, &drawn, base, top, error);
	skull_free(&drawn);
	return ok;
}

/* The fitted head of the mesh, moved onto its drawing. Its places and normals are written into `mesh`. */
static bool skull_shape(mesh_t *mesh, const rig_t *rig, const sheet_t *sheet, const spec_t *spec, char error[CHARACTER_ERROR]) {
	skull_work_t *w = calloc(1, sizeof *w);
	if (!w) return character_fail(error, "Out of memory");
	const bool ok = skull_shape_run(w, mesh, rig, sheet, spec, error);
	free(w);
	return ok;
}

/* Points of the fitted head in the millimetres of its drawing: the head's height from the chin, and the ear's depth. */
static void skull_local(const mesh_t *mesh, const vec_t *points, vec_t *out) {
	bool head[MESH_VERTICES] = {false};
	mesh_used(mesh, GROUP_HEAD, head);
	const list_t *chin = mesh_anchor(mesh, "chin");
	double chin_sum = 0, high = -INFINITY, side = -INFINITY, ear_sum = 0;
	int chin_count = 0, ear_count = 0;
	if (chin)
		for (int k = 0; k < chin->count; k++) chin_sum += points[chin->at[k]].y, chin_count++;
	const double low = chin_sum / chin_count;
	for (int i = 0; i < mesh->vertices; i++)
		if (head[i]) high = skull_py_max(high, points[i].y), side = skull_py_max(side, fabs(points[i].x));
	for (int i = 0; i < mesh->vertices; i++)
		if (head[i] && fabs(points[i].x) > .93 * side) ear_sum += points[i].z, ear_count++;
	const double ear = ear_sum / ear_count, scale = 1 / (high - low);
	for (int i = 0; i < mesh->vertices; i++) out[i] = vec((points[i].x - 0) * scale, (points[i].y - low) * scale, (points[i].z - ear) * scale);
}

#endif
