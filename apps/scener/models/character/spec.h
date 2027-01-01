#ifndef CHARACTER_SPEC_H
#define CHARACTER_SPEC_H
/* specs.py: what a character specification says, what is wrong with it, and the SHA-256 that ties it to its drawing.
 * The messages are Python's, word for word, and come in Python's order. */
#include <stdarg.h>
#include <sys/stat.h>
#include "json.h"

#define SPEC_COUNT(array) ((int)(sizeof(array) / sizeof *(array)))

enum {
	SHA_BLOCK = 64, SHA_ROUNDS = 64, SHA_WORDS = 8, SHA_DIGEST_HEX = 64, SHA_LENGTH_BYTES = 8, SHA_PAD = 0x80,
	FILE_CHUNK = 65536, ARM_VALUES = 3, POINT_VALUES = 2, TRESS_ROW_VALUES = 5
};

static const double ELBOW_SHARE[2] = {.54, .67}, KNEE_SHARE[2] = {.32, .60}; /* where the joint lies along its limb */
static const double LEVEL_SHARE = .02, VIEW_REACH = 200, ARMPIT_MAX = .06, HEIGHT_MIN = .5, HEIGHT_MAX = 3;
static const double EYE_REACH = 6, FULLNESS_MIN = 2, FULLNESS_MAX = 8;
static const double CURLS_COUNT_MAX = 80, CURLS_HEIGHT_MAX = .6, INSET_MAX = 24, HALF_WIDTH_MAX = 30, BRIM_THICKNESS_MAX = 12;
enum { TIE_CORNERS = 3, KNOT_PATH_MIN = 2, KNOT_STATION_VALUES = 3 };

static const char *const SECTIONS[] = {"name", "order", "drawingSHA256", "garment", "head", "body", "measurements", "props", "paint"};
static const char *const OBJECT_SECTIONS[] = {"head", "body", "garment", "measurements", "paint"};
static const char *const LANDMARKS[] = {"innerEye", "iris", "outerEye", "browStart", "browPeak", "browEnd", "bridge", "tip", "ala", "nostril",
                                        "base", "upperLip", "mouth", "lowerLip", "corner", "upperLid", "lowerLid", "cheek", "jaw", "chin"};
static const char *const BROW_ORDER[] = {"browPeak", "upperLid", "lowerLid", "tip", "base", "upperLip", "mouth", "lowerLip", "chin"};
static const char *const POINT_VIEWS[] = {"front", "side"};
static const char *const POINT_GIRTHS[] = {"neck", "chest", "waist", "hips"};
static const char *const SLEEVES[] = {"bare", "full", "rolled", "short", "tailored"};
static const char *const PROPS[] = {"tie", "bag", "waistKnot", "keys", "headphones", "hatBrim"};
static const char *const PAINT[] = {"edges", "stripe", "bands", "covers", "accents"};
static const char *const COLOURED[] = {"bag", "headphones", "keys"};
static const char *const HAIR_KEYS[] = {"curls", "locks", "bun", "fullness", "tresses"};

static const int FRONT_BOUNDS[POINT_VALUES][2] = {{0, 1535}, {0, 1535}};
static const int POINT_BOUNDS[POINT_VALUES][2] = {{0, 1535}, {0, 1023}};
static const int CLOTH_BOUNDS[POINT_VALUES][2] = {{2, 1533}, {2, 1021}};

/* SHA-256 (FIPS 180-4): the first 32 bits of the fractional parts of the cube roots of the first 64 primes, and of the
 * square roots of the first 8. */
static const uint32_t SHA_K[SHA_ROUNDS] = {
	0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01,
	0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
	0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147,
	0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
	0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08,
	0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
	0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
static const uint32_t SHA_INIT[SHA_WORDS] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};

typedef struct { char *s; size_t size; } text_t;

/* Text built piece by piece; `text_item` puts a comma before every item after the first. */
static void text_vadd(text_t *t, const char *format, va_list args) {
	va_list copy;
	va_copy(copy, args);
	int n = vsnprintf(NULL, 0, format, copy);
	va_end(copy);
	char *more = n < 0 ? NULL : realloc(t->s, t->size + (size_t)n + 1);
	if (!more) return;
	t->s = more;
	vsnprintf(t->s + t->size, (size_t)n + 1, format, args);
	t->size += (size_t)n;
}

static void text_add(text_t *t, const char *format, ...) {
	va_list args;
	va_start(args, format);
	text_vadd(t, format, args);
	va_end(args);
}

static void text_item(text_t *t, const char *format, ...) {
	va_list args;
	if (t->size) text_add(t, ", ");
	va_start(args, format);
	text_vadd(t, format, args);
	va_end(args);
}

static const char *text_str(const text_t *t) { return t->s ? t->s : ""; }

static void text_free(text_t *t) {
	free(t->s);
	t->s = NULL;
	t->size = 0;
}

static text_t names_text(const char *const *names, int count) {
	text_t t = {0};
	for (int i = 0; i < count; i++) text_item(&t, "%s", names[i]);
	return t;
}

static void problemv(problems_t *out, const char *format, va_list args) {
	va_list copy;
	va_copy(copy, args);
	int n = vsnprintf(NULL, 0, format, copy);
	va_end(copy);
	char *text = n < 0 ? NULL : malloc((size_t)n + 1);
	char **items = text ? realloc(out->items, sizeof *items * ((size_t)out->count + 1)) : NULL;
	if (!items) {
		free(text);
		return;
	}
	vsnprintf(text, (size_t)n + 1, format, args);
	items[out->count++] = text;
	out->items = items;
}

static void problemf(problems_t *out, const char *format, ...) {
	va_list args;
	va_start(args, format);
	problemv(out, format, args);
	va_end(args);
}

/* Python's `is not None` and `in` on the value, and the types json.h gives it. An absent key is NULL. */
static bool present(const json_t *v) { return v && v->kind != JSON_NULL; }
static bool is_object(const json_t *v) { return v && v->kind == JSON_OBJECT; }
static bool is_array(const json_t *v) { return v && v->kind == JSON_ARRAY; }
static bool is_string(const json_t *v) { return v && v->kind == JSON_STRING; }
static bool is_string_eq(const json_t *v, const char *s) { return is_string(v) && !strcmp(v->string, s); }
/* isinstance(v, (int, float)): a JSON bool counts, as True does in Python. */
static bool is_real(const json_t *v) { return v && (v->kind == JSON_NUMBER || v->kind == JSON_BOOL); }
/* type(v) is int */
static bool is_int(const json_t *v) { return v && v->kind == JSON_NUMBER && v->integer; }
static double real_number(const json_t *v) { return is_real(v) ? v->number : NAN; }
static double number_value(const json_t *v) { return v && v->kind == JSON_NUMBER ? v->number : NAN; }
static double coord(const json_t *array, int index) { return real_number(json_at(array, index)); }
static const json_t *children(const json_t *node, json_kind_t kind) { return node && node->kind == kind ? node->first : NULL; }

/* Python's truthiness. */
static bool truthy(const json_t *v) {
	if (!v) return false;
	switch (v->kind) {
	case JSON_NULL: return false;
	case JSON_BOOL:
	case JSON_NUMBER: return v->number != 0;
	case JSON_STRING: return v->string[0] != 0;
	default: return v->count > 0;
	}
}

/* Python's len(): an absent value is empty, and a value without a length gives -1. */
static int py_len(const json_t *v) {
	if (!v) return 0;
	switch (v->kind) {
	case JSON_ARRAY:
	case JSON_OBJECT: return v->count;
	case JSON_STRING: {
		int n = 0;
		for (const char *p = v->string; *p; p++)
			if ((*p & 0xC0) != 0x80) n++;
		return n;
	}
	default: return -1;
	}
}

/* lo < v <= hi, or lo <= v <= hi when not `open_low`. A value that is not a number is outside. */
static bool in_range(const json_t *v, double low, double high, bool open_low) {
	if (!is_real(v)) return false;
	return (open_low ? low < v->number : low <= v->number) && v->number <= high;
}

static bool name_in(const char *name, const char *const *names, int count) {
	for (int i = 0; i < count; i++)
		if (!strcmp(name, names[i])) return true;
	return false;
}

static bool string_in(const json_t *v, const char *const *names, int count) { return is_string(v) && name_in(v->string, names, count); }

static bool has_name(const json_t *array, const char *name) {
	for (const json_t *c = children(array, JSON_ARRAY); c; c = c->next)
		if (is_string_eq(c, name)) return true;
	return false;
}

static int compare_names(const void *a, const void *b) { return strcmp(*(const char *const *)a, *(const char *const *)b); }

/* Keys of an object, or strings of a list, that `known` lacks. Sorted in byte order, without repeats. The caller frees
 * the array, not its strings. */
static const char **unknown_names(const json_t *node, const char *const *known, int known_count, int *count) {
	const char **names = malloc(sizeof *names * ((size_t)(node ? node->count : 0) + 1));
	*count = 0;
	if (!names) return NULL;
	for (const json_t *c = node ? node->first : NULL; c; c = c->next) {
		const char *name = node->kind == JSON_OBJECT ? c->key : is_string(c) ? c->string : NULL;
		if (name && !name_in(name, known, known_count)) names[(*count)++] = name;
	}
	qsort(names, (size_t)*count, sizeof *names, compare_names);
	int unique = 0;
	for (int i = 0; i < *count; i++)
		if (!unique || strcmp(names[unique - 1], names[i])) names[unique++] = names[i];
	*count = unique;
	return names;
}

/* A value below the one before it: `above(a, y, b, z)` is a problem unless y < z. */
static void above(problems_t *out, const char *label, const char *upper, double y, const char *lower, double z) {
	if (!(y < z)) problemf(out, "%s: %s (y=%g) must be above %s (y=%g)", label, upper, y, lower, z);
}

static bool int_pair(const json_t *values, const int bounds[POINT_VALUES][2]) {
	if (!is_array(values) || values->count != POINT_VALUES) return false;
	for (int i = 0; i < POINT_VALUES; i++) {
		const json_t *v = json_at(values, i);
		if (!is_int(v) || v->number < bounds[i][0] || v->number > bounds[i][1]) return false;
	}
	return true;
}

/* A path of rows going down, each row a front x, a row, a profile x and two positive radii. */
static bool tress_path_ok(const json_t *path) {
	if (!is_array(path) || path->count < KNOT_PATH_MIN) return false;
	double previous = NAN;
	bool first = true;
	for (const json_t *row = path->first; row; row = row->next) {
		if (!is_array(row) || row->count != TRESS_ROW_VALUES) return false;
		for (int i = 0; i < TRESS_ROW_VALUES; i++)
			if (!is_real(json_at(row, i))) return false;
		if (!(json_at(row, 3)->number > 0 && json_at(row, 4)->number > 0)) return false;
		double y = json_at(row, 1)->number;
		if (!first && previous >= y) return false;
		previous = y;
		first = false;
	}
	return true;
}

static bool descends(const json_t *path) {
	if (!is_array(path) || path->count < KNOT_PATH_MIN) return false;
	double previous = NAN;
	bool first = true;
	for (const json_t *point = path->first; point; point = point->next) {
		double y = coord(point, 1);
		if (!first && !(y > previous)) return false;
		previous = y;
		first = false;
	}
	return true;
}

static bool inset_ok(const json_t *inset) {
	if (!is_array(inset) || inset->count != POINT_VALUES) return false;
	for (const json_t *c = inset->first; c; c = c->next)
		if (!in_range(c, 0, INSET_MAX, true)) return false;
	return true;
}

static bool knot_ok(const json_t *knot) {
	if (!is_array(knot)) return false;
	for (const json_t *path = knot->first; path; path = path->next) {
		if (!is_array(path) || path->count < KNOT_PATH_MIN) return false;
		for (const json_t *station = path->first; station; station = station->next)
			if (!is_array(station) || station->count != KNOT_STATION_VALUES) return false;
	}
	return true;
}

static bool hat_brim_ok(const json_t *brim) {
	if (!is_object(brim) || brim->count != 4) return false;
	const json_t *front = json_get(brim, "front"), *side = json_get(brim, "side"), *thickness = json_get(brim, "thickness"),
	             *cloth = json_get(brim, "cloth");
	if (!front || !side || !thickness || !cloth) return false;
	if (!int_pair(front, FRONT_BOUNDS) || !(json_at(front, 0)->number < json_at(front, 1)->number)) return false;
	if (!is_array(side) || side->count != POINT_VALUES) return false;
	for (const json_t *point = side->first; point; point = point->next)
		if (!int_pair(point, POINT_BOUNDS)) return false;
	if (!(json_at(json_at(side, 0), 0)->number < json_at(json_at(side, 1), 0)->number)) return false;
	if (!in_range(thickness, 0, BRIM_THICKNESS_MAX, true)) return false;
	return int_pair(cloth, CLOTH_BOUNDS);
}

static bool stations_ok(const json_t *node) {
	if (!is_object(node) || node->count != SPEC_COUNT(ARM_NAMES)) return false;
	for (int i = 0; i < SPEC_COUNT(ARM_NAMES); i++) {
		const json_t *v = json_get(node, ARM_NAMES[i]);
		if (!is_array(v) || v->count != ARM_VALUES) return false;
	}
	return true;
}

static void view_points(const char *view, const char *const **names, int *count) {
	if (!strcmp(view, POINT_VIEWS[0])) {
		*names = FRONT_NAMES;
		*count = SPEC_COUNT(FRONT_NAMES);
	} else if (!strcmp(view, POINT_VIEWS[1])) {
		*names = SIDE_NAMES;
		*count = SPEC_COUNT(SIDE_NAMES);
	} else {
		*names = NULL;
		*count = 0;
	}
}

static bool point_pair(const json_t *p) { return is_array(p) && p->count == POINT_VALUES && is_real(p->first) && is_real(p->first->next); }

/* Returns false when a landmark is missing, which is then the only problem. */
static bool check_landmarks(problems_t *out, const json_t *marks) {
	text_t absent = {0};
	for (int i = 0; i < SPEC_COUNT(LANDMARKS); i++)
		if (!present(json_get(marks, LANDMARKS[i]))) text_item(&absent, "%s", LANDMARKS[i]);
	if (absent.size) {
		problemf(out, "unmeasured head.landmarks: %s", text_str(&absent));
		text_free(&absent);
		return false;
	}
	text_free(&absent);
	double brow[SPEC_COUNT(BROW_ORDER)];
	for (int i = 0; i < SPEC_COUNT(BROW_ORDER); i++) brow[i] = coord(json_get(marks, BROW_ORDER[i]), 1);
	for (int i = 0; i + 1 < SPEC_COUNT(BROW_ORDER); i++) above(out, "head.landmarks", BROW_ORDER[i], brow[i], BROW_ORDER[i + 1], brow[i + 1]);
	double inner = coord(json_get(marks, "innerEye"), 0), iris = coord(json_get(marks, "iris"), 0), outer = coord(json_get(marks, "outerEye"), 0);
	if (!(inner < iris && iris < outer)) problemf(out, "head.landmarks: innerEye, iris and outerEye must run outwards from the axis");
	return true;
}

static void check_eye(problems_t *out, const json_t *head, const json_t *marks) {
	double eye = real_number(json_get(json_get(head, "front"), "eyeY")), iris = coord(json_get(marks, "iris"), 1);
	if (isnan(eye) || isnan(iris)) problemf(out, "head.front.eyeY and head.landmarks.iris must be numbers");
	else if (fabs(iris - eye) > EYE_REACH) problemf(out, "head.front.eyeY does not match the iris landmark");
}

static void check_levels(problems_t *out, const json_t *levels) {
	for (const json_t *a = children(levels, JSON_OBJECT); a && a->next; a = a->next)
		above(out, "body.levels", a->key, real_number(a), a->next->key, real_number(a->next));
}

/* The elbow and the knee lie on their marks, and the limbs are drawn at the same height in both views. */
static void check_joints(problems_t *out, const json_t *body) {
	const json_t *arm = json_get(body, "arm"), *side = json_get(body, "sideArm"), *levels = json_get(body, "levels");
	double arm_y[ARM_STATIONS], side_y[ARM_STATIONS];
	for (int i = 0; i < ARM_STATIONS; i++) {
		arm_y[i] = coord(json_get(arm, ARM_NAMES[i]), 1);
		side_y[i] = coord(json_get(side, ARM_NAMES[i]), 1);
	}
	const char *const level_keys[] = {"collar", "fork", "knee", "floor"};
	for (int i = 0; i < SPEC_COUNT(level_keys); i++)
		if (!json_get(levels, level_keys[i])) {
			problemf(out, "body.levels needs collar, fork, knee and floor");
			return;
		}
	double collar = real_number(json_get(levels, "collar")), fork = real_number(json_get(levels, "fork"));
	double knee = real_number(json_get(levels, "knee")), floor = real_number(json_get(levels, "floor"));
	struct limb {
		const char *name;
		double start, joint, end;
		const double *share;
	} limbs[] = {
		{"elbow in body.arm", arm_y[ARM_SHOULDER], arm_y[ARM_ELBOW], arm_y[ARM_WRIST], ELBOW_SHARE},
		{"knee in body.levels", fork, knee, floor, KNEE_SHARE},
	};
	for (int i = 0; i < SPEC_COUNT(limbs); i++) {
		const struct limb *l = &limbs[i];
		if (l->end == l->start) {
			problemf(out, "the %s has no length", l->name);
			continue;
		}
		double share = (l->joint - l->start) / (l->end - l->start), low = l->share[0], high = l->share[1];
		if (!(share >= low && share <= high))
			problemf(out,
			         "the %s lies %.0f%% of the way down its limb, usual are %.0f%% to %.0f%%. Move it to row %.0f or thereabouts, where the drawing bends",
			         l->name, share * 100, low * 100, high * 100, l->start + (low + high) / 2 * (l->end - l->start));
	}
	double tall = floor - collar;
	for (int i = 0; i < ARM_STATIONS; i++)
		if (fabs(arm_y[i] - side_y[i]) > LEVEL_SHARE * tall)
			problemf(out, "the %s stands at row %.0f in body.arm and at row %.0f in body.sideArm", ARM_NAMES[i], arm_y[i], side_y[i]);
}

static void check_limbs(problems_t *out, const json_t *body) {
	if (!stations_ok(json_get(body, "arm")) || !stations_ok(json_get(body, "sideArm"))) {
		text_t stations = names_text(ARM_NAMES, SPEC_COUNT(ARM_NAMES));
		problemf(out, "body.arm and body.sideArm need %s, each an x, a y and a half width", text_str(&stations));
		text_free(&stations);
		return;
	}
	check_joints(out, body);
}

/* Every point of the trunk is within reach of its view's axis. */
static void check_marks(problems_t *out, const json_t *body, const char *name) {
	const json_t *points = json_get(body, "points"), *axes = json_get(body, "axes");
	if (!is_object(axes)) problemf(out, "body.axes must be an object");
	if (points && !is_object(points)) problemf(out, "body.points must be an object");
	for (const json_t *view = children(points, JSON_OBJECT); view; view = view->next) {
		const char *const *usual = NULL;
		int count = 0;
		view_points(view->key, &usual, &count);
		for (const json_t *p = children(view, JSON_OBJECT); p; p = p->next) {
			if (!name_in(p->key, usual, count)) {
				text_t choose = count ? names_text(usual, count) : names_text(POINT_VIEWS, SPEC_COUNT(POINT_VIEWS));
				problemf(out, "unknown body.points.%s.%s, choose from %s", view->key, p->key, text_str(&choose));
				text_free(&choose);
			} else if (!point_pair(p)) {
				problemf(out, "body.points.%s.%s is an x and a y in sheet pixels", view->key, p->key);
			} else if (fabs(coord(p, 0) - real_number(json_get(axes, view->key))) > VIEW_REACH) {
				problemf(out, "body.points.%s.%s lies outside the %s view", view->key, p->key, view->key);
			}
		}
	}
	text_t absent = {0};
	for (int v = 0; v < SPEC_COUNT(POINT_VIEWS); v++) {
		const char *const *usual = NULL;
		int count = 0;
		view_points(POINT_VIEWS[v], &usual, &count);
		for (int k = 0; k < count; k++)
			if (!json_get(json_get(points, POINT_VIEWS[v]), usual[k])) text_item(&absent, "%s.%s", POINT_VIEWS[v], usual[k]);
	}
	if (absent.size)
		problemf(out,
		         "missing body.points: %s. Read them from the drawing with `python -m tools.characters fill %s`, then look at the proofs",
		         text_str(&absent), name);
	text_free(&absent);
}

static void check_paint(problems_t *out, const json_t *root, const char *name) {
	const json_t *paint = json_get(root, "paint");
	text_t absent = {0};
	for (int i = 0; i < SPEC_COUNT(PAINT); i++)
		if (!json_get(paint, PAINT[i])) text_item(&absent, "%s", PAINT[i]);
	if (absent.size) {
		problemf(out, "missing paint: %s. Search the drawing with `python -m tools.characters fill %s`, then look at the proofs", text_str(&absent), name);
		text_free(&absent);
		return;
	}
	text_free(&absent);
	int unknown_count;
	const char **unknown = unknown_names(paint, PAINT, SPEC_COUNT(PAINT), &unknown_count);
	text_t choose = names_text(PAINT, SPEC_COUNT(PAINT));
	for (int i = 0; i < unknown_count; i++) problemf(out, "unknown paint.%s, choose from %s", unknown[i], text_str(&choose));
	text_free(&choose);
	free(unknown);

	const json_t *garment = json_get(root, "garment"), *sleeve = json_get(garment, "sleeve");
	const json_t *edges = json_get(paint, "edges");
	bool edges_ok = is_array(edges);
	for (const json_t *e = children(edges, JSON_ARRAY); e; e = e->next) {
		bool view_ok = is_string_eq(json_get(e, "view"), "front") || is_string_eq(json_get(e, "view"), "back");
		if (!is_object(e) || !view_ok || !descends(json_get(e, "path"))) edges_ok = false;
	}
	if (!edges_ok) problemf(out, "paint.edges need a view, front or back, and a path of at least two points going down");

	const json_t *stripe = json_get(paint, "stripe");
	if (present(stripe)) {
		if (is_string_eq(json_get(sleeve, "kind"), "bare"))
			problemf(out, "paint.stripe runs down a sleeve, and this arm is bare. Set it to null");
		if (!inset_ok(json_get(stripe, "inset")))
			problemf(out, "paint.stripe.inset is the width of the stripe at the outline of the front and the back view, up to 24 sheet pixels");
		if (!descends(json_get(stripe, "path")))
			problemf(out, "paint.stripe.path is the middle of the stripe in the profile, from the collar down to the cuff");
		if (!in_range(json_get(stripe, "half"), 0, HALF_WIDTH_MAX, true))
			problemf(out, "paint.stripe.half is half the width of the stripe in the profile, in sheet pixels");
	}

	const json_t *bands = json_get(paint, "bands");
	if (!is_array(bands)) problemf(out, "paint.bands need three side heights and trunk.front and trunk.back from centre to side");
	for (const json_t *band = children(bands, JSON_ARRAY); band; band = band->next) {
		const json_t *trunk = json_get(band, "trunk");
		if (py_len(json_get(band, "side")) != 3 || py_len(json_get(trunk, "front")) < 2 || py_len(json_get(trunk, "back")) < 2)
			problemf(out, "paint.bands need three side heights and trunk.front and trunk.back from centre to side");
	}

	const json_t *covers = json_get(paint, "covers");
	bool covers_ok = is_array(covers);
	for (const json_t *cover = children(covers, JSON_ARRAY); cover; cover = cover->next)
		if (py_len(json_get(cover, "area")) < 3 || !truthy(json_get(cover, "what"))) covers_ok = false;
	if (!covers_ok) problemf(out, "paint.covers need an area of at least three corners, and say what lies there");

	const json_t *props = json_get(root, "props");
	bool worn_any = false;
	for (int i = 0; i < SPEC_COUNT(COLOURED); i++)
		if (has_name(props, COLOURED[i])) worn_any = true;
	text_t list = {0};
	for (int i = 0; i < SPEC_COUNT(COLOURED); i++)
		if (!worn_any || has_name(props, COLOURED[i])) text_item(&list, "%s", COLOURED[i]);
	if (truthy(json_get(paint, "accents")) != worn_any)
		problemf(out, "paint.accents are the three colours, dark to light, of %s%s", text_str(&list),
		         worn_any ? ". State them" : ". None of them is worn, so set it to null");
	text_free(&list);
}

static void check_knot(problems_t *out, const json_t *root) {
	const json_t *body = json_get(root, "body"), *knot = json_get(body, "knot"), *props = json_get(root, "props");
	const json_t *accents = json_get(json_get(root, "paint"), "accents");
	bool waist = has_name(props, "waistKnot");
	if (waist != (knot != NULL))
		problemf(out, "the prop waistKnot and body.knot belong together. Each sleeve is a path of x, y and half width");
	else if (knot && !knot_ok(knot))
		problemf(out, "body.knot needs at least two stations of x, y and half width per sleeve");
	if (waist && (truthy(accents) || py_len(knot) > 2))
		problemf(out, "the tied sleeves, two at most, take the place of the accents on the atlas. Set paint.accents to null");
}

static void check_sizes(problems_t *out, const json_t *sizes) {
	if (!is_object(sizes)) {
		problemf(out, "measurements must be an object");
		return;
	}
	if (!in_range(json_get(sizes, "height"), HEIGHT_MIN, HEIGHT_MAX, false))
		problemf(out, "measurements.height must be the standing height in metres");
	text_t choose = {0};
	for (int i = 0; i < SPEC_COUNT(MEASURE_NAMES); i++)
		if (!name_in(MEASURE_NAMES[i], POINT_GIRTHS, SPEC_COUNT(POINT_GIRTHS))) text_item(&choose, "%s", MEASURE_NAMES[i]);
	for (const json_t *m = sizes->first; m; m = m->next) {
		if (name_in(m->key, POINT_GIRTHS, SPEC_COUNT(POINT_GIRTHS)))
			problemf(out, "measurements.%s is a point. Move body.points.front.%s instead", m->key, m->key);
		else if (strcmp(m->key, "height") && !name_in(m->key, MEASURE_NAMES, SPEC_COUNT(MEASURE_NAMES)))
			problemf(out, "unknown measurements.%s, choose from %s", m->key, text_str(&choose));
		else if (!is_real(m) || m->number <= 0)
			problemf(out, "measurements.%s must be a positive number. Leave it out to read it from the drawing", m->key);
	}
	text_free(&choose);
}

static void check_head_sides(problems_t *out, const json_t *head) {
	const json_t *half = json_get(json_get(head, "front"), "half"), *ear = json_get(json_get(head, "side"), "behindEar");
	if (!is_string_eq(half, "left") && !is_string_eq(half, "right")) problemf(out, "head.front.half must be left or right");
	if (ear && !is_string_eq(ear, "hair") && !is_string_eq(ear, "skin"))
		problemf(out, "head.side.behindEar is hair, or skin for a bald or closely cropped head");
}

static void check_sleeve(problems_t *out, const json_t *garment) {
	const json_t *sleeve = json_get(garment, "sleeve");
	if (!string_in(json_get(sleeve, "kind"), SLEEVES, SPEC_COUNT(SLEEVES))) {
		text_t choices = names_text(SLEEVES, SPEC_COUNT(SLEEVES));
		problemf(out, "garment.sleeve.kind must be one of %s", text_str(&choices));
		text_free(&choices);
	}
	const json_t *armpit = json_get(sleeve, "armpit");
	if (armpit && !in_range(armpit, 0, ARMPIT_MAX, false))
		problemf(out, "garment.sleeve.armpit is a share of the height from 0 to 0.06. Leave it out for the usual ease");
}

static void check_hair(problems_t *out, const json_t *hair) {
	if (!truthy(hair)) return;
	if (!is_object(hair)) {
		problemf(out, "head.hair must be an object");
		return;
	}
	int unknown_count;
	const char **unknown = unknown_names(hair, HAIR_KEYS, SPEC_COUNT(HAIR_KEYS), &unknown_count);
	for (int i = 0; i < unknown_count; i++) problemf(out, "unknown head.hair.%s", unknown[i]);
	free(unknown);

	const json_t *fullness = json_get(hair, "fullness");
	if (fullness && !in_range(fullness, FULLNESS_MIN, FULLNESS_MAX, false))
		problemf(out, "head.hair.fullness is 2 for an ellipse and up to 8 for tall, square hair");

	const json_t *curls = json_get(hair, "curls");
	if (truthy(curls) && !(is_object(curls) && in_range(json_get(curls, "count"), 0, CURLS_COUNT_MAX, true) &&
	                       in_range(json_get(curls, "height"), 0, CURLS_HEIGHT_MAX, true)))
		problemf(out, "head.hair.curls needs a count up to 80 and a height up to 0.6 of the size of a triangle");

	const json_t *locks = json_get(hair, "locks");
	if (locks && !is_array(locks)) problemf(out, "head.hair.locks need a view, a root and a tip in sheet pixels");
	for (const json_t *lock = children(locks, JSON_ARRAY); lock; lock = lock->next) {
		bool ok = is_object(lock) && string_in(json_get(lock, "view"), VIEW_NAMES, VIEWS) && py_len(json_get(lock, "root")) == POINT_VALUES &&
		          py_len(json_get(lock, "tip")) == POINT_VALUES;
		if (!ok) problemf(out, "head.hair.locks need a view, a root and a tip in sheet pixels");
	}

	const json_t *tresses = json_get(hair, "tresses");
	bool tresses_good = !tresses || is_array(tresses);
	for (const json_t *path = children(tresses, JSON_ARRAY); path; path = path->next)
		if (!tress_path_ok(path)) tresses_good = false;
	if (!tresses_good)
		problemf(out, "head.hair.tresses needs descending paths of front x, row, profile x and two positive radii");

	const json_t *bun = json_get(hair, "bun");
	if (truthy(bun) && (!is_object(bun) || py_len(json_get(bun, "side")) != POINT_VALUES || py_len(json_get(bun, "back")) != POINT_VALUES ||
	                    py_len(json_get(bun, "half")) != POINT_VALUES))
		problemf(out, "head.hair.bun needs its middle in side and back, and half its width and height");
}

static void check_hatbrim(problems_t *out, const json_t *head, const json_t *props) {
	const json_t *brim = json_get(head, "hatBrim");
	if (has_name(props, "hatBrim") != (brim != NULL))
		problemf(out, "the prop hatBrim and head.hatBrim belong together");
	else if (brim && !hat_brim_ok(brim))
		problemf(out, "head.hatBrim needs two front columns, two profile points, a thickness and a cloth sample in sheet pixels");
}

static void check_tie(problems_t *out, const json_t *root) {
	const json_t *body = json_get(root, "body"), *tie = json_get(body, "tie");
	bool accents = truthy(json_get(json_get(root, "paint"), "accents"));
	if (has_name(json_get(root, "props"), "tie") != (tie != NULL))
		problemf(out, "the prop tie and body.tie belong together. The outline of the blade is read in the front view");
	else if (tie && (py_len(tie) < TIE_CORNERS || accents))
		problemf(out, "body.tie needs at least three corners, and paint.accents must be null, because the tie takes their place on the atlas");
}

static void check_props(problems_t *out, const json_t *props) {
	int count;
	const char **unknown = unknown_names(props, PROPS, SPEC_COUNT(PROPS), &count);
	if (count) {
		text_t list = {0};
		for (int i = 0; i < count; i++) text_item(&list, "%s", unknown[i]);
		problemf(out, "unknown props: %s", text_str(&list));
		text_free(&list);
	}
	free(unknown);
}

/* Structural errors that do not need the drawing. */
static problems_t spec_problems(const spec_t *spec) {
	problems_t out = {0};
	const json_t *root = spec->json;
	text_t missing = {0};
	if (!root) {
		problemf(&out, "no specification was read");
		return out;
	}
	for (int i = 0; i < SPEC_COUNT(SECTIONS); i++)
		if (!json_get(root, SECTIONS[i])) text_item(&missing, "%s", SECTIONS[i]);
	bool any_missing = missing.size > 0;
	if (any_missing) problemf(&out, "missing %s", text_str(&missing));
	text_free(&missing);
	if (any_missing) return out;

	for (int i = 0; i < SPEC_COUNT(OBJECT_SECTIONS); i++)
		if (!is_object(json_get(root, OBJECT_SECTIONS[i]))) problemf(&out, "%s must be an object", OBJECT_SECTIONS[i]);
	if (!is_array(json_get(root, "props"))) problemf(&out, "props must be a list");

	const json_t *head = json_get(root, "head"), *body = json_get(root, "body"), *marks = json_get(head, "landmarks");
	const json_t *name_node = json_get(root, "name");
	const char *name = is_string(name_node) ? name_node->string : "";
	if (!is_object(marks)) problemf(&out, "head.landmarks must be an object");
	if (!check_landmarks(&out, marks)) return out;
	check_eye(&out, head, marks);
	check_levels(&out, json_get(body, "levels"));
	check_limbs(&out, body);
	check_marks(&out, body, name);
	check_paint(&out, root, name);
	check_knot(&out, root);
	check_sizes(&out, json_get(root, "measurements"));
	check_head_sides(&out, head);
	check_sleeve(&out, json_get(root, "garment"));
	check_hair(&out, json_get(head, "hair"));
	check_hatbrim(&out, head, json_get(root, "props"));
	check_tie(&out, root);
	check_props(&out, json_get(root, "props"));
	return out;
}

static void spec_values(const json_t *array, double *out, int count) {
	for (int i = 0; i < count; i++) out[i] = number_value(json_at(array, i));
}

static double widest_value(const json_t *object) {
	double widest = NAN;
	for (const json_t *c = children(object, JSON_OBJECT); c; c = c->next)
		if (c->kind == JSON_NUMBER && (isnan(widest) || c->number > widest)) widest = c->number;
	return widest;
}

/* Fills the typed fields from the tree. Whatever is missing or not a number is NAN. */
static void spec_fill(spec_t *spec, const json_t *root) {
	const json_t *measurements = json_get(root, "measurements"), *head = json_get(root, "head");
	const json_t *body = json_get(root, "body"), *points = json_get(body, "points"), *width = json_get(body, "halfWidth");
	spec->height = number_value(json_get(measurements, "height"));
	for (int v = 0; v < VIEWS; v++) spec->axes[v] = number_value(json_get(json_get(body, "axes"), VIEW_NAMES[v]));
	for (int l = 0; l < LEVELS; l++) spec->levels[l] = number_value(json_get(json_get(body, "levels"), LEVEL_NAMES[l]));
	spec->half_chest = number_value(json_get(width, "chest"));
	spec->half_hem = number_value(json_get(width, "hem"));
	spec->half_widest = widest_value(width);
	for (int s = 0; s < ARM_STATIONS; s++) {
		spec_values(json_get(json_get(body, "arm"), ARM_NAMES[s]), spec->arm[s], ARM_VALUES);
		spec_values(json_get(json_get(body, "sideArm"), ARM_NAMES[s]), spec->side_arm[s], ARM_VALUES);
	}
	spec_values(json_get(body, "sideHand"), spec->side_hand, ARM_VALUES);
	for (int p = 0; p < FRONT_POINTS; p++) spec_values(json_get(json_get(points, "front"), FRONT_NAMES[p]), spec->front[p], POINT_VALUES);
	for (int p = 0; p < SIDE_POINTS; p++) spec_values(json_get(json_get(points, "side"), SIDE_NAMES[p]), spec->side[p], POINT_VALUES);
	for (int m = 0; m < MEASURES; m++) spec->stated[m] = number_value(json_get(measurements, MEASURE_NAMES[m]));
	spec->chin_front = number_value(json_at(json_get(json_get(head, "landmarks"), "chin"), 1));
	spec->chin_side = number_value(json_get(json_get(head, "side"), "chinY"));
	spec->shorts = truthy(json_get(json_get(root, "garment"), "shorts"));
}

static char *join_path(const char *folder, const char *name, const char *extension) {
	size_t size = strlen(folder) + 1 + strlen(name) + strlen(extension);
	char *path = malloc(size + 1);
	if (path) snprintf(path, size + 1, "%s/%s%s", folder, name, extension);
	return path;
}

/* The whole file, or false when it cannot be read. */
static bool read_file(const char *path, uint8_t **data, size_t *size) {
	FILE *file = fopen(path, "rb");
	size_t capacity = FILE_CHUNK, used = 0, got;
	uint8_t *buffer = file ? malloc(capacity) : NULL;
	if (!buffer) {
		if (file) fclose(file);
		return false;
	}
	while ((got = fread(buffer + used, 1, capacity - used, file)) > 0) {
		used += got;
		if (used == capacity) {
			uint8_t *more = realloc(buffer, capacity * 2);
			if (!more) {
				free(buffer);
				fclose(file);
				return false;
			}
			buffer = more;
			capacity *= 2;
		}
	}
	bool ok = !ferror(file);
	fclose(file);
	if (!ok) {
		free(buffer);
		return false;
	}
	*data = buffer;
	*size = used;
	return true;
}

static uint32_t sha_rotate(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

static void sha_block(uint32_t state[SHA_WORDS], const uint8_t *p) {
	uint32_t w[SHA_ROUNDS], v[SHA_WORDS];
	for (int i = 0; i < 16; i++)
		w[i] = ((uint32_t)p[4 * i] << 24) | ((uint32_t)p[4 * i + 1] << 16) | ((uint32_t)p[4 * i + 2] << 8) | (uint32_t)p[4 * i + 3];
	for (int i = 16; i < SHA_ROUNDS; i++) {
		uint32_t s0 = sha_rotate(w[i - 15], 7) ^ sha_rotate(w[i - 15], 18) ^ (w[i - 15] >> 3);
		uint32_t s1 = sha_rotate(w[i - 2], 17) ^ sha_rotate(w[i - 2], 19) ^ (w[i - 2] >> 10);
		w[i] = w[i - 16] + s0 + w[i - 7] + s1;
	}
	memcpy(v, state, sizeof v);
	for (int i = 0; i < SHA_ROUNDS; i++) {
		uint32_t big1 = sha_rotate(v[4], 6) ^ sha_rotate(v[4], 11) ^ sha_rotate(v[4], 25);
		uint32_t choice = (v[4] & v[5]) ^ (~v[4] & v[6]);
		uint32_t t1 = v[7] + big1 + choice + SHA_K[i] + w[i];
		uint32_t big0 = sha_rotate(v[0], 2) ^ sha_rotate(v[0], 13) ^ sha_rotate(v[0], 22);
		uint32_t majority = (v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]);
		memmove(v + 1, v, (SHA_WORDS - 1) * sizeof *v);
		v[4] += t1;
		v[0] = t1 + big0 + majority;
	}
	for (int i = 0; i < SHA_WORDS; i++) state[i] += v[i];
}

static void sha256_hex(const uint8_t *data, size_t size, char hex[SHA_DIGEST_HEX + 1]) {
	uint32_t state[SHA_WORDS];
	uint8_t tail[2 * SHA_BLOCK] = {0};
	size_t whole = size - size % SHA_BLOCK, left = size - whole;
	size_t blocks = left + 1 + SHA_LENGTH_BYTES <= SHA_BLOCK ? 1 : 2;
	uint64_t bits = (uint64_t)size * 8;
	memcpy(state, SHA_INIT, sizeof state);
	for (size_t i = 0; i < whole; i += SHA_BLOCK) sha_block(state, data + i);
	memcpy(tail, data + whole, left);
	tail[left] = SHA_PAD;
	for (int i = 0; i < SHA_LENGTH_BYTES; i++) tail[blocks * SHA_BLOCK - 1 - (size_t)i] = (uint8_t)(bits >> (8 * i));
	for (size_t i = 0; i < blocks * SHA_BLOCK; i += SHA_BLOCK) sha_block(state, tail + i);
	for (int i = 0; i < SHA_WORDS * 4; i++) snprintf(hex + 2 * i, 3, "%02x", (state[i / 4] >> (24 - 8 * (i % 4))) & 0xffu);
	hex[SHA_DIGEST_HEX] = 0;
}

static void spec_free(spec_t *spec) {
	json_free(spec->json);
	memset(spec, 0, sizeof *spec);
}

static void problems_free(problems_t *problems) {
	for (int i = 0; i < problems->count; i++) free(problems->items[i]);
	free(problems->items);
	problems->items = NULL;
	problems->count = 0;
}

static bool spec_read(spec_t *spec, const char *folder, const char *name, char error[CHARACTER_ERROR]) {
	char *file = join_path(folder, name, ".json");
	uint8_t *text = NULL;
	size_t size = 0;
	json_t *root;
	memset(spec, 0, sizeof *spec);
	if (!file) return character_fail(error, "out of memory");
	if (!read_file(file, &text, &size)) {
		snprintf(error, CHARACTER_ERROR, "No specification %.400s. Start one with: python -m tools.characters new %.100s DRAWING.png", file, name);
		free(file);
		return false;
	}
	root = json_parse((const char *)text, size, error);
	free(text);
	if (!root) {
		free(file);
		return false;
	}
	if (root->kind != JSON_OBJECT) {
		json_free(root);
		snprintf(error, CHARACTER_ERROR, "%.400s holds no JSON object", file);
		free(file);
		return false;
	}
	free(file);
	spec->json = root;
	spec_fill(spec, root);
	return true;
}

/* The specification, its structural problems, and the checks against the drawing. Returns false on a read failure
 * (then `error` is set and there are no problems) and when there is any problem. */
static bool spec_load(spec_t *spec, const char *folder, const char *name, problems_t *problems, char error[CHARACTER_ERROR]) {
	char *art = join_path(folder, name, ".jpg");
	struct stat info;
	if (!art) return character_fail(error, "out of memory");
	if (!spec_read(spec, folder, name, error)) {
		free(art);
		return false;
	}
	*problems = spec_problems(spec);
	if (stat(art, &info) || !S_ISREG(info.st_mode)) {
		problemf(problems, "missing drawing %s", art);
	} else {
		const json_t *sha = json_get(spec->json, "drawingSHA256");
		if (sha && sha->kind == JSON_NULL) {
			problemf(problems, "this is an unchecked draft. Compare the points with `python -m tools.characters proof %s`, correct them, then run `python -m tools.characters accept %s`", name, name);
		} else if (sha) {
			uint8_t *data = NULL;
			size_t size = 0;
			char hex[SHA_DIGEST_HEX + 1];
			if (!read_file(art, &data, &size)) {
				problems_free(problems);
				snprintf(error, CHARACTER_ERROR, "cannot read %.400s", art);
				free(art);
				return false;
			}
			sha256_hex(data, size, hex);
			free(data);
			if (!is_string(sha) || strcmp(sha->string, hex))
				problemf(problems, "the drawing changed after it was measured. Check every point with `python -m tools.characters proof %s`, then run `python -m tools.characters accept %s`", name, name);
		}
	}
	free(art);
	return problems->count == 0;
}

#endif
