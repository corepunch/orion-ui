#ifndef CHARACTER_HAIR_H
#define CHARACTER_HAIR_H
/* Curls and locks raised out of the painted head, and the bun and tresses that hang outside it: hair.py in Python.
 * numpy's default generator is reproduced: PCG64 seeded through a SeedSequence, with 32-bit draws that keep the spare half. */
#include "body.h"

#define HAIR_BROW .06                 /* the hair of the forehead starts this far above the brows, against the head */
#define HAIR_LARGEST 1.3              /* largest curl against the usual one */
#define HAIR_STRETCH 4.5              /* longest texel of a curl against its width */
#define HAIR_UNEVEN .45               /* by how much the height of a curl varies */
#define HAIR_LEAN .30                 /* how far the top of a curl leans to one side, against its size */
#define HAIR_SHARES 21                /* steps of linspace(1, 0, 21) along which a raised point is eased */
#define HAIR_CURL_SEED 1              /* numpy seeds of the curls and of the bun */
#define HAIR_BUN_SEED 2
#define HAIR_TURNS 6                  /* corners of every ring of a bun */
#define HAIR_RINGS 3
#define HAIR_LOOSE .10                /* how far the coils of a bun stand in and out */
#define HAIR_BUN_LEFT 224             /* the place of a bun on the atlas */
#define HAIR_BUN_UP 212
#define HAIR_BUN_RIGHT 256
#define HAIR_BUN_DOWN 245
#define HAIR_BUN_POLE .62             /* the knot points up and back, this far above its root */
#define HAIR_TRESS_SIDES 6
#define HAIR_TRESS_SWATCHES 6
#define HAIR_TRESS_COLUMNS 5          /* x, y, z, r, d of one point of a tress */
#define HAIR_ADDED_BUN_POINTS (1 + HAIR_TURNS * HAIR_RINGS)
#define HAIR_ADDED_BUN_FACES (HAIR_TURNS + (HAIR_RINGS - 1) * 2 * HAIR_TURNS + HAIR_TURNS - 2)
#define HAIR_SMALL 1e-12              /* numpy.linalg.norm is divided by at least this */

static const double HAIR_RING_DEGREES[HAIR_RINGS] = {48, 92, 138};
static const int HAIR_TRESS_SWATCH[HAIR_TRESS_SWATCHES] = {0, 1, 2, 1, 0, 6};

/* numpy.random.default_rng: PCG64 with XSL-RR output, seeded through SeedSequence. */
__extension__ typedef unsigned __int128 hair_wide_t;
#define HAIR_PCG_MULTIPLIER ((((hair_wide_t)0x2360ED051FC65DA4ULL) << 64) | (hair_wide_t)0x4385DF649FCCF645ULL)
#define HAIR_SEED_INIT_A 0x43b0d7e5u
#define HAIR_SEED_MULT_A 0x931e8875u
#define HAIR_SEED_INIT_B 0x8b51f9ddu
#define HAIR_SEED_MULT_B 0x58f38dedu
#define HAIR_SEED_MIX_LEFT 0xca01f9ddu
#define HAIR_SEED_MIX_RIGHT 0x4973f715u
#define HAIR_SEED_SHIFT 16
#define HAIR_SEED_POOL 4
#define HAIR_SEED_WORDS 8
#define HAIR_DOUBLE_SCALE (1.0 / 9007199254740992.0)

typedef struct {
	hair_wide_t state, inc;
	bool buffered; /* the high half of the last 64-bit draw waits for the next 32-bit one */
	uint32_t held;
} hair_rng_t;

static uint32_t hair_hashmix(uint32_t value, uint32_t *hash, uint32_t mult) {
	value ^= *hash;
	*hash *= mult;
	value *= *hash;
	return value ^ (value >> HAIR_SEED_SHIFT);
}

static uint32_t hair_mix(uint32_t x, uint32_t y) {
	const uint32_t result = HAIR_SEED_MIX_LEFT * x - HAIR_SEED_MIX_RIGHT * y;
	return result ^ (result >> HAIR_SEED_SHIFT);
}

/* SeedSequence(seed).generate_state(4, uint64): the low 32-bit word of each value comes first. */
static void hair_seed_words(uint32_t seed, uint64_t words[4]) {
	uint32_t pool[HAIR_SEED_POOL], hash = HAIR_SEED_INIT_A, out[HAIR_SEED_WORDS];
	for (int i = 0; i < HAIR_SEED_POOL; i++) pool[i] = hair_hashmix(i == 0 ? seed : 0, &hash, HAIR_SEED_MULT_A);
	for (int s = 0; s < HAIR_SEED_POOL; s++)
		for (int d = 0; d < HAIR_SEED_POOL; d++)
			if (s != d) pool[d] = hair_mix(pool[d], hair_hashmix(pool[s], &hash, HAIR_SEED_MULT_A));
	hash = HAIR_SEED_INIT_B;
	for (int i = 0; i < HAIR_SEED_WORDS; i++) out[i] = hair_hashmix(pool[i % HAIR_SEED_POOL], &hash, HAIR_SEED_MULT_B);
	for (int i = 0; i < 4; i++) words[i] = (uint64_t)out[2 * i] | ((uint64_t)out[2 * i + 1] << 32);
}

static hair_wide_t hair_step(hair_rng_t *rng) {
	const hair_wide_t before = rng->state;
	rng->state = before * HAIR_PCG_MULTIPLIER + rng->inc;
	return before;
}

static void hair_rng_seed(hair_rng_t *rng, uint32_t seed) {
	uint64_t words[4];
	hair_seed_words(seed, words);
	const hair_wide_t start = ((hair_wide_t)words[0] << 64) | words[1], sequence = ((hair_wide_t)words[2] << 64) | words[3];
	rng->inc = (sequence << 1) | 1;
	rng->state = 0;
	hair_step(rng);
	rng->state += start;
	hair_step(rng);
	rng->buffered = false;
	rng->held = 0;
}

/* Advances the state, then gives its XSL-RR output. */
static uint64_t hair_next64(hair_rng_t *rng) {
	hair_step(rng);
	const hair_wide_t now = rng->state;
	const uint64_t folded = (uint64_t)(now >> 64) ^ (uint64_t)now;
	const unsigned turn = (unsigned)(now >> 122);
	return (folded >> turn) | (folded << ((0u - turn) & 63));
}

static uint32_t hair_next32(hair_rng_t *rng) {
	if (rng->buffered) {
		rng->buffered = false;
		return rng->held;
	}
	const uint64_t next = hair_next64(rng);
	rng->buffered = true;
	rng->held = (uint32_t)(next >> 32);
	return (uint32_t)next;
}

/* Generator.uniform(low, high) for one value. */
static double hair_uniform(hair_rng_t *rng, double low, double high) {
	return low + (high - low) * ((double)(hair_next64(rng) >> 11) * HAIR_DOUBLE_SCALE);
}

/* Generator.integers(bound) for a bound below 2^32: Lemire's method with numpy's rejection. */
static uint32_t hair_integers(hair_rng_t *rng, uint32_t bound) {
	uint64_t m = (uint64_t)hair_next32(rng) * bound;
	uint32_t leftover = (uint32_t)(m & 0xFFFFFFFFu);
	if (leftover < bound) {
		const uint32_t threshold = (0xFFFFFFFFu - (bound - 1)) % bound;
		while (leftover < threshold) {
			m = (uint64_t)hair_next32(rng) * bound;
			leftover = (uint32_t)(m & 0xFFFFFFFFu);
		}
	}
	return (uint32_t)(m >> 32);
}

/* numpy.linalg.lstsq of [points 1] against `to`: a 4 by 3 map, from centred normal equations in double. */
static bool affine_fit(const vec_t *from, const vec_t *to, int count, double map[4][3]) {
	if (count < 1) return false;
	vec_t mean_from = vec(0, 0, 0), mean_to = vec(0, 0, 0);
	for (int i = 0; i < count; i++) mean_from = vec_add(mean_from, from[i]), mean_to = vec_add(mean_to, to[i]);
	mean_from = vec(mean_from.x / count, mean_from.y / count, mean_from.z / count);
	mean_to = vec(mean_to.x / count, mean_to.y / count, mean_to.z / count);
	double normal[3][3] = {{0}}, right[3][3] = {{0}};
	for (int i = 0; i < count; i++) {
		const vec_t a = vec_sub(from[i], mean_from), b = vec_sub(to[i], mean_to);
		for (int p = 0; p < 3; p++)
			for (int q = 0; q < 3; q++) normal[p][q] += a.at[p] * a.at[q], right[p][q] += a.at[p] * b.at[q];
	}
	const double spread = normal[0][0] + normal[1][1] + normal[2][2];
	const double whole = normal[0][0] * (normal[1][1] * normal[2][2] - normal[1][2] * normal[2][1]) -
	                     normal[0][1] * (normal[1][0] * normal[2][2] - normal[1][2] * normal[2][0]) +
	                     normal[0][2] * (normal[1][0] * normal[2][1] - normal[1][1] * normal[2][0]);
	if (!(fabs(whole) > 1e-12 * spread * spread * spread / 27)) return false;
	const double inverse[3][3] = {
	    {(normal[1][1] * normal[2][2] - normal[1][2] * normal[2][1]) / whole, (normal[0][2] * normal[2][1] - normal[0][1] * normal[2][2]) / whole,
	     (normal[0][1] * normal[1][2] - normal[0][2] * normal[1][1]) / whole},
	    {(normal[1][2] * normal[2][0] - normal[1][0] * normal[2][2]) / whole, (normal[0][0] * normal[2][2] - normal[0][2] * normal[2][0]) / whole,
	     (normal[0][2] * normal[1][0] - normal[0][0] * normal[1][2]) / whole},
	    {(normal[1][0] * normal[2][1] - normal[1][1] * normal[2][0]) / whole, (normal[0][1] * normal[2][0] - normal[0][0] * normal[2][1]) / whole,
	     (normal[0][0] * normal[1][1] - normal[0][1] * normal[1][0]) / whole}};
	for (int p = 0; p < 3; p++)
		for (int q = 0; q < 3; q++) {
			map[p][q] = 0;
			for (int k = 0; k < 3; k++) map[p][q] += inverse[p][k] * right[k][q];
		}
	for (int q = 0; q < 3; q++) map[3][q] = mean_to.at[q] - (mean_from.x * map[0][q] + mean_from.y * map[1][q] + mean_from.z * map[2][q]);
	return true;
}

/* A point times a 4 by 3 map: `np.r_[point, 1] @ map`. */
static vec_t affine_apply(const double map[4][3], vec_t v) {
	vec_t out;
	for (int q = 0; q < 3; q++) out.at[q] = v.x * map[0][q] + v.y * map[1][q] + v.z * map[2][q] + map[3][q];
	return out;
}

static double hair_number(const json_t *value) { return value && value->kind == JSON_NUMBER ? value->number : NAN; }

/* Python's truth of a value of the specification. */
static bool hair_truthy(const json_t *value) {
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

static bool hair_right_half(const skull_t *skull) {
	const json_t *half = json_get(json_get(skull->head, "front"), "half");
	return half && half->kind == JSON_STRING && !strcmp(half->string, "right");
}

static double hair_axis(const skull_t *skull, const char *view) { return hair_number(json_get(json_get(skull->head, view), "axis")); }

/* numpy.linalg.norm of a vector of three. */
static double hair_norm(vec_t v) { return sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

/* v divided by its length, at least 1e-12 as hair.py does for normals. */
static vec_t hair_unit(vec_t v) {
	const double length = fmax(hair_norm(v), HAIR_SMALL);
	return vec(v.x / length, v.y / length, v.z / length);
}

/* numpy's mean of three points: their sum, divided by three. */
static vec_t hair_mean3(vec_t a, vec_t b, vec_t c) {
	return vec((a.x + b.x + c.x) / 3, (a.y + b.y + c.y) / 3, (a.z + b.z + c.z) / 3);
}

/* The value of the byte with this rank (from 0) among the counted bytes. */
static int hair_value_at(const int *counts, int rank) {
	int seen = 0;
	for (int v = 0; v < 256; v++) {
		seen += counts[v];
		if (seen > rank) return v;
	}
	return 255;
}

/* numpy.median of counted bytes: the middle one, or the mean of the two middle ones. */
static double hair_median_counts(const int *counts, int total) {
	if (!total) return NAN;
	const int low = hair_value_at(counts, (total - 1) / 2), high = hair_value_at(counts, total / 2);
	return total % 2 ? low : ((double)low + high) / 2;
}

/* The colours that hair.py compares a triangle with: the hair of the back drawing, and the cheek. */
typedef struct {
	const skull_t *skull;
	picture_t *picture;
	double hair[3], skin[3];
} hair_look_t;

static bool hair_look(hair_look_t *look, char error[CHARACTER_ERROR]) {
	const sheet_t *sheet = look->picture->sheet;
	const box_t back = sheet->heads[VIEW_BACK];
	const int bottom = (back.top + back.bottom) / 2;
	int counts[3][256] = {{0}}, total = 0;
	for (int y = back.top; y < bottom; y++)
		for (int x = back.left; x < back.right; x++) {
			const size_t at = (size_t)y * sheet->width + x;
			if (!look->picture->solid[at] || look->picture->covered[at]) continue;
			total++;
			for (int c = 0; c < 3; c++) counts[c][look->picture->rgb[3 * at + c]]++;
		}
	for (int c = 0; c < 3; c++) look->hair[c] = hair_median_counts(counts[c], total);
	const double *cheek = skull_mark(look->skull, "cheek");
	const double way = hair_right_half(look->skull) ? 1 : -1;
	const double axis = hair_axis(look->skull, "front");
	if (!picture_sample(look->picture, axis + way * .8 * cheek[0], cheek[1], 3, look->skin))
		return character_fail(error, "Not enough memory to blur the drawing");
	return true;
}

static double hair_distance(const double *a, const double *b) {
	const double x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
	return sqrt(x * x + y * y + z * z);
}

/* Whether the drawing shows hair on each triangle: hair.py's `_hairy`. */
static bool hair_hairy(picture_t *picture, const skull_t *skull, const vec_t *middle, const vec_t *normal, const bool *rim, int count, bool *hairy,
                       char error[CHARACTER_ERROR]) {
	hair_look_t look = {skull, picture, {0}, {0}};
	if (!hair_look(&look, error)) return false;
	const double high_from = skull_height(skull, skull_mark(skull, "browPeak")[1]) + HAIR_BROW;
	for (int i = 0; i < count; i++) {
		double places[VIEWS][2], seen[VIEWS][3];
		skull_places(skull, vec(fabs(middle[i].x), middle[i].y, middle[i].z), places);
		for (int v = 0; v < VIEWS; v++)
			if (!picture_sample(picture, places[v][0], places[v][1], 2, seen[v])) return character_fail(error, "Not enough memory to blur the drawing");
		int best = 0;
		double most = normal[i].z;
		if (fabs(normal[i].x) > most) best = 1, most = fabs(normal[i].x);
		if (-normal[i].z > most) best = 2;
		const bool alike = hair_distance(seen[best], look.hair) < hair_distance(seen[best], look.skin);
		hairy[i] = alike && (middle[i].y > high_from || middle[i].z < 0) && !rim[i];
	}
	return true;
}

/* The two singular values of the 3 by 2 matrix with these columns: the larger from the Gram matrix, the smaller from the area. */
static void hair_singular(vec_t first, vec_t second, double *larger, double *smaller) {
	const double aa = vec_dot(first, first), cc = vec_dot(second, second), bb = vec_dot(first, second);
	const double spread = aa - cc;
	const double top = ((aa + cc) + sqrt(spread * spread + 4 * bb * bb)) / 2;
	*larger = sqrt(top);
	*smaller = top > 0 ? vec_length(vec_cross(first, second)) / *larger : 0;
}

/* hair.py's `ease` for one triangle. Its corners, their texels and the top of the raised point. Returns true with a point
 * lower than `top` when the texels stay within STRETCH. */
static bool hair_ease_one(const vec_t *corner, const double (*texel)[2], vec_t top, vec_t *point) {
	const vec_t middle = hair_mean3(corner[0], corner[1], corner[2]);
	const double mean[2] = {(texel[0][0] + texel[1][0] + texel[2][0]) / 3, (texel[0][1] + texel[1][1] + texel[2][1]) / 3};
	double flat[3][2][2];
	for (int c = 0; c < 3; c++)
		for (int uv = 0; uv < 2; uv++) flat[c][uv][0] = texel[c][uv] - mean[uv], flat[c][uv][1] = texel[(c + 1) % 3][uv] - mean[uv];
	const double step = -1. / (HAIR_SHARES - 1);
	for (int j = 0; j < HAIR_SHARES; j++) {
		const double share = j == HAIR_SHARES - 1 ? 0 : j * step + 1;
		const vec_t trial = vec_add(middle, vec_scale(vec_sub(top, middle), share));
		bool ok = true;
		for (int c = 0; c < 3 && ok; c++) {
			const vec_t first = vec_sub(corner[c], trial), second = vec_sub(corner[(c + 1) % 3], trial);
			const double det = flat[c][0][0] * flat[c][1][1] - flat[c][0][1] * flat[c][1][0];
			const double inv[2][2] = {{flat[c][1][1] / det, -flat[c][0][1] / det}, {-flat[c][1][0] / det, flat[c][0][0] / det}};
			vec_t column[2];
			for (int m = 0; m < 2; m++) column[m] = vec_add(vec_scale(first, inv[0][m]), vec_scale(second, inv[1][m]));
			double larger, smaller;
			hair_singular(column[0], column[1], &larger, &smaller);
			ok = larger <= HAIR_STRETCH * smaller;
		}
		if (ok) {
			*point = trial;
			return share > 0;
		}
	}
	return false;
}

/* The raised points of the head: one per triangle, marked in `set`. */
typedef struct {
	bool *set;
	vec_t *point;
	const vec_t *corner, *middle, *normal;
	const double *size;
	const bool *hairy;
	int count;
} hair_tops_t;

/* hair.py's `tops` for the locks. */
static bool hair_locks(const json_t *locks, const skull_t *skull, hair_tops_t *tops, char error[CHARACTER_ERROR]) {
	const bool right = hair_right_half(skull);
	const double scale = skull->scale, factor = skull->factor;
	const int count = tops->count;
	double (*spot)[2] = malloc(sizeof *spot * (size_t)(count > 0 ? count : 1));
	if (!spot) return character_fail(error, "Not enough memory for the locks of the hair");
	for (int index = 0; index < locks->count; index++) {
		const json_t *lock = json_at(locks, index);
		const json_t *name = json_get(lock, "view"), *root_json = json_get(lock, "root"), *tip_json = json_get(lock, "tip");
		int view = -1;
		for (int v = 0; name && name->kind == JSON_STRING && v < VIEWS; v++)
			if (!strcmp(name->string, VIEW_NAMES[v])) view = v;
		if (view < 0 || !root_json || !tip_json) {
			free(spot);
			return character_fail(error, "A lock needs a front, side or back view, a root and a tip");
		}
		const double root[2] = {hair_number(json_at(root_json, 0)), hair_number(json_at(root_json, 1))};
		const double step[2] = {hair_number(json_at(tip_json, 0)) - root[0], hair_number(json_at(tip_json, 1)) - root[1]};
		const double reach = json_get(lock, "out") ? hair_number(json_get(lock, "out")) : 0;
		for (int i = 0; i < count; i++) {
			double places[VIEWS][2];
			skull_places(skull, vec(fabs(tops->middle[i].x), tops->middle[i].y, tops->middle[i].z), places);
			spot[i][0] = places[view][0], spot[i][1] = places[view][1];
		}
		vec_t move;
		if (view == VIEW_SIDE) {
			move = vec(0, -step[1] * scale, -step[0] * factor);
		} else {
			const double axis = hair_axis(skull, VIEW_NAMES[view]);
			const double gap = root[0] - axis;
			const double away = gap > 0 ? 1 : gap < 0 ? -1 : 1;
			move = vec(step[0] * away * scale, -step[1] * scale, 0);
			const double half = (right == (view == VIEW_FRONT)) ? 1 : -1;
			for (int i = 0; i < count; i++) {
				if ((spot[i][0] - axis) * half < 0) spot[i][0] = 2 * axis - spot[i][0];
				spot[i][0] = axis + fabs(spot[i][0] - axis) * away;
			}
		}
		for (int way = 1; way >= -1; way -= 2) {
			int best = -1;
			double nearest = INFINITY;
			for (int i = 0; i < count; i++) {
				const double facing = view == VIEW_FRONT ? tops->normal[i].z : view == VIEW_SIDE ? fabs(tops->normal[i].x) : -tops->normal[i].z;
				if (tops->set[i] || !tops->hairy[i] || !(facing > .1) || !(way * tops->middle[i].x >= 0)) continue;
				const double dx = spot[i][0] - root[0], dy = spot[i][1] - root[1];
				const double distance = sqrt(dx * dx + dy * dy);
				if (distance < nearest) nearest = distance, best = i;
			}
			if (best < 0) continue;
			const vec_t m = tops->middle[best], n = tops->normal[best];
			const vec_t along = vec(move.x * way, move.y, move.z);
			const vec_t beside = vec(n.x * reach * scale, n.y * reach * scale, n.z * reach * scale);
			tops->point[best] = vec_add(vec_add(m, along), beside);
			tops->set[best] = true;
		}
	}
	free(spot);
	return true;
}

/* numpy.argsort with its default quicksort, which is not stable: an introsort with insertion sort for short runs, and the same
 * partitions, so that equal keys come out in numpy's order. */
#define HAIR_SORT_SMALL 15
static void hair_sort_heap(const double *v, int *a, int n) {
	for (int l = n >> 1; l > 0; --l) {
		const int tmp = a[l - 1];
		int i = l, j = l << 1;
		while (j <= n) {
			if (j < n && v[a[j - 1]] < v[a[j]]) j++;
			if (!(v[tmp] < v[a[j - 1]])) break;
			a[i - 1] = a[j - 1], i = j, j += j;
		}
		a[i - 1] = tmp;
	}
	for (int m = n; m > 1;) {
		const int tmp = a[m - 1];
		a[m - 1] = a[0];
		m--;
		int i = 1, j = 2;
		while (j <= m) {
			if (j < m && v[a[j - 1]] < v[a[j]]) j++;
			if (!(v[tmp] < v[a[j - 1]])) break;
			a[i - 1] = a[j - 1], i = j, j += j;
		}
		a[i - 1] = tmp;
	}
}

static void hair_swap(int *a, int *b) {
	const int t = *a;
	*a = *b, *b = t;
}

static void hair_argsort(const double *v, int count, int *t) {
	for (int i = 0; i < count; i++) t[i] = i;
	if (count < 2) return;
	int low[64], high[64], depth[64], pushed = 0;
	int pl = 0, pr = count - 1, cdepth = 0;
	for (int n = count; n > 1; n >>= 1) cdepth += 2;
	for (;;) {
		if (cdepth < 0) {
			hair_sort_heap(v, t + pl, pr - pl + 1);
		} else {
			while (pr - pl > HAIR_SORT_SMALL) {
				const int pm = pl + ((pr - pl) >> 1);
				if (v[t[pm]] < v[t[pl]]) hair_swap(&t[pm], &t[pl]);
				if (v[t[pr]] < v[t[pm]]) hair_swap(&t[pr], &t[pm]);
				if (v[t[pm]] < v[t[pl]]) hair_swap(&t[pm], &t[pl]);
				const double pivot = v[t[pm]];
				int pi = pl, pj = pr - 1;
				hair_swap(&t[pm], &t[pj]);
				for (;;) {
					do pi++; while (v[t[pi]] < pivot);
					do pj--; while (pivot < v[t[pj]]);
					if (pi >= pj) break;
					hair_swap(&t[pi], &t[pj]);
				}
				hair_swap(&t[pi], &t[pr - 1]);
				if (pi - pl < pr - pi) {
					low[pushed] = pi + 1, high[pushed] = pr;
					pr = pi - 1;
				} else {
					low[pushed] = pl, high[pushed] = pi - 1;
					pl = pi + 1;
				}
				depth[pushed++] = --cdepth;
			}
			for (int pi = pl + 1; pi <= pr; ++pi) {
				const int vi = t[pi];
				const double pivot = v[vi];
				int pj = pi, pk = pi - 1;
				while (pj > pl && pivot < v[t[pk]]) t[pj--] = t[pk--];
				t[pj] = vi;
			}
		}
		if (!pushed) break;
		pushed--;
		pl = low[pushed], pr = high[pushed], cdepth = depth[pushed];
	}
}

/* hair.py's `tops` for the curls. The draws of the generator come in the order of the Python code. */
static bool hair_curls(const json_t *curls, hair_tops_t *tops, char error[CHARACTER_ERROR]) {
	const double limit = hair_number(json_get(curls, "count")), height = hair_number(json_get(curls, "height"));
	if (!(limit >= 0) || !(height == height)) return character_fail(error, "Curls need a count and a height");
	const int count = tops->count;
	int *order = malloc(sizeof *order * (size_t)(count > 0 ? count : 1));
	double *key = malloc(sizeof *key * (size_t)(count > 0 ? count : 1));
	if (!order || !key) {
		free(order), free(key);
		return character_fail(error, "Not enough memory for the curls of the hair");
	}
	for (int i = 0; i < count; i++) key[i] = -tops->size[i] * (tops->hairy[i] ? 1 : 0);
	hair_argsort(key, count, order);
	free(key);
	hair_rng_t rng;
	hair_rng_seed(&rng, HAIR_CURL_SEED);
	int taken = 0;
	for (int k = 0; k < count && taken < limit; k++) {
		const int i = order[k];
		if (!tops->hairy[i] || tops->set[i]) continue;
		taken++;
		const double lift = height * (1 + HAIR_UNEVEN * hair_uniform(&rng, -1, 1));
		const vec_t side = vec_sub(tops->corner[3 * i + hair_integers(&rng, 3)], tops->middle[i]);
		const double lean = HAIR_LEAN * hair_uniform(&rng, 0, 1);
		const vec_t up = vec_scale(tops->normal[i], lift * tops->size[i]);
		tops->point[i] = vec_add(vec_add(tops->middle[i], up), vec_scale(side, lean));
		tops->set[i] = true;
	}
	free(order);
	return true;
}

/* Working arrays of the steps that read the head. Heap memory: they are too large for a thread's stack. */
typedef struct {
	vec_t points[MESH_VERTICES], places[MESH_VERTICES];
	vec_t from[MESH_VERTICES], to[MESH_VERTICES];
	bool used[MESH_VERTICES];
	int head[MESH_VERTICES];
	vec_t corner[MESH_GROUP_FACES * 3], middle[MESH_GROUP_FACES], normal[MESH_GROUP_FACES], point[MESH_GROUP_FACES], smooth[MESH_GROUP_FACES];
	double size[MESH_GROUP_FACES], texel[MESH_GROUP_FACES * 3][2];
	bool ear[MESH_GROUP_FACES], hairy[MESH_GROUP_FACES], set[MESH_GROUP_FACES];
	int made[3 * MESH_GROUP_FACES][3], kept[MESH_GROUP_FACES][3];
	int ids[MESH_GROUP_FACES];
	int counts[RIG_JOINTS];
} hair_work_t;

/* Drops the lifted triangles from the head group and adds three triangles for each, around a new point that the head gets. */
static bool hair_grow_head(mesh_t *mesh, const rig_t *rig, hair_work_t *w, int joint, const double to[4][3], int added, char error[CHARACTER_ERROR]) {
	const int vertices = mesh->vertices, faces = mesh->faces[GROUP_HEAD];
	const int(*face)[3] = mesh->face[GROUP_HEAD];
	(void)rig;
	int weld_top = 0;
	for (int i = 0; i < vertices; i++)
		if (mesh->vertex[i].weld > weld_top) weld_top = mesh->vertex[i].weld;
	for (int i = 0; i < added; i++) w->places[vertices + i] = w->point[w->ids[i]];
	for (int k = 0; k < 3; k++)
		for (int i = 0; i < added; i++) {
			const int *v = face[w->ids[i]];
			int *t = w->made[k * added + i];
			t[0] = v[k], t[1] = v[(k + 1) % 3], t[2] = vertices + i;
		}
	int kept = 0;
	for (int f = 0; f < faces; f++) {
		bool lifted = false;
		for (int i = 0; i < added; i++) lifted = lifted || w->ids[i] == f;
		if (!lifted) memcpy(w->kept[kept++], face[f], sizeof w->kept[0]);
	}
	for (int t = 0; t < 3 * added; t++) memcpy(w->kept[kept++], w->made[t], sizeof w->kept[0]);
	/* The new point takes the normal of the three triangles that it closes, so its foot stays soft. */
	for (int i = 0; i < added; i++) {
		vec_t sum = vec(0, 0, 0);
		for (int k = 0; k < 3; k++) {
			const int *t = w->made[k * added + i];
			const vec_t a = w->places[t[0]], b = w->places[t[1]], c = w->places[t[2]];
			sum = vec_add(sum, vec_cross(vec_sub(b, a), vec_sub(c, a)));
		}
		const double length = hair_norm(sum);
		w->smooth[i] = vec(sum.x / length, sum.y / length, sum.z / length);
	}
	const double det = to[0][0] * (to[1][1] * to[2][2] - to[1][2] * to[2][1]) - to[0][1] * (to[1][0] * to[2][2] - to[1][2] * to[2][0]) +
	                   to[0][2] * (to[1][0] * to[2][1] - to[1][1] * to[2][0]);
	const double cube = cbrt(det);
	double turn[3][3];
	for (int k = 0; k < 3; k++)
		for (int j = 0; j < 3; j++) turn[k][j] = to[k][j] / cube;
	for (int i = 0; i < added; i++) {
		const int at = vertices + i, source = w->ids[i];
		const int *v = face[source];
		vertex_t *vertex = &mesh->vertex[at];
		const vec_t local_point = affine_apply(to, w->places[at]), n = w->smooth[i];
		vec_t local_normal;
		for (int j = 0; j < 3; j++) local_normal.at[j] = n.x * turn[0][j] + n.y * turn[1][j] + n.z * turn[2][j];
		vertex->holds = 1;
		vertex->hold[0] = (hold_t){joint, 1.f, {(float)local_point.x, (float)local_point.y, (float)local_point.z},
		                           {(float)local_normal.x, (float)local_normal.y, (float)local_normal.z}};
		vertex->weld = weld_top + 1 + i;
		for (int c = 0; c < 2; c++) vertex->chart[c] = (mesh->vertex[v[0]].chart[c] + mesh->vertex[v[1]].chart[c] + mesh->vertex[v[2]].chart[c]) / 3;
		vertex->shade = mesh->vertex[v[0]].shade;
	}
	mesh->vertices = vertices + added;
	mesh->faces[GROUP_HEAD] = kept;
	memcpy(mesh->face[GROUP_HEAD], w->kept, sizeof(int) * 3 * (size_t)kept);
	(void)error;
	return true;
}

/* hair.py's `grow`: curls and locks on the head, which change the head group in place. */
static bool hair_grow(mesh_t *mesh, const rig_t *rig, const skull_t *skull, picture_t *picture, char error[CHARACTER_ERROR]) {
	const json_t *hair = json_get(skull->head, "hair");
	const json_t *curls = json_get(hair, "curls"), *locks = json_get(hair, "locks");
	if (!hair_truthy(curls) && !hair_truthy(locks)) return true;
	hair_work_t *w = calloc(1, sizeof *w);
	if (!w) return character_fail(error, "Not enough memory for the hair");
	const int vertices = mesh->vertices, faces = mesh->faces[GROUP_HEAD];
	const int(*face)[3] = mesh->face[GROUP_HEAD];
	bool ok = false;
	mesh_pose(mesh, rig->bind, w->points, NULL);
	skull_local(mesh, w->points, w->places);
	mesh_used(mesh, GROUP_HEAD, w->used);
	double widest = 0;
	for (int i = 0; i < vertices; i++)
		if (w->used[i] && fabs(w->places[i].x) > widest) widest = fabs(w->places[i].x);
	for (int f = 0; f < faces; f++)
		for (int k = 0; k < 3; k++) w->corner[3 * f + k] = w->places[face[f][k]];
	for (int f = 0; f < faces; f++) {
		const vec_t *c = &w->corner[3 * f];
		const double reach = fmax(fabs(c[0].x), fmax(fabs(c[1].x), fabs(c[2].x)));
		w->middle[f] = hair_mean3(c[0], c[1], c[2]);
		w->normal[f] = hair_unit(vec_cross(vec_sub(c[1], c[0]), vec_sub(c[2], c[0])));
		w->ear[f] = reach > .97 * widest;
		w->size[f] = vec_length(vec_cross(vec_sub(c[1], c[0]), vec_sub(c[2], c[0]))) / 2;
		w->size[f] = sqrt(w->size[f]);
		w->set[f] = false;
	}
	if (!hair_hairy(picture, skull, w->middle, w->normal, w->ear, faces, w->hairy, error)) goto done;
	int hairy_count = 0;
	for (int f = 0; f < faces; f++)
		if (w->hairy[f]) w->ids[hairy_count++] = f;
	if (hairy_count) {
		double *sizes = malloc(sizeof(double) * (size_t)hairy_count);
		if (!sizes) {
			character_fail(error, "Not enough memory for the hair");
			goto done;
		}
		for (int k = 0; k < hairy_count; k++) sizes[k] = w->size[w->ids[k]];
		const double cap = HAIR_LARGEST * drawing_median(sizes, hairy_count);
		free(sizes);
		for (int f = 0; f < faces; f++) w->size[f] = fmin(w->size[f], cap);
	}
	hair_tops_t tops = {w->set, w->point, w->corner, w->middle, w->normal, w->size, w->hairy, faces};
	if (hair_truthy(locks) && !hair_locks(locks, skull, &tops, error)) goto done;
	if (hair_truthy(curls) && !hair_curls(curls, &tops, error)) goto done;
	int lifted = 0;
	for (int f = 0; f < faces; f++) {
		if (!w->set[f]) continue;
		for (int k = 0; k < 3; k++) {
			const double *texel = mesh->vertex[face[f][k]].chart;
			w->texel[3 * f + k][0] = texel[0], w->texel[3 * f + k][1] = texel[1];
		}
		vec_t point;
		if (hair_ease_one(&w->corner[3 * f], &w->texel[3 * f], w->point[f], &point)) w->point[f] = point;
		else w->set[f] = false;
	}
	for (int f = 0; f < faces; f++)
		if (w->set[f]) w->ids[lifted++] = f;
	if (!lifted) {
		character_fail(error, "No triangle of the head shows hair, so nothing can be raised");
		goto done;
	}
	/* The head points that hang on one bone. The bone with most of them gives the map from the drawing to it. */
	memset(w->counts, 0, sizeof w->counts);
	int head_count = 0;
	for (int i = 0; i < vertices; i++) {
		if (!w->used[i]) continue;
		w->head[head_count++] = i;
		if (mesh->vertex[i].holds == 1) w->counts[mesh->vertex[i].hold[0].joint]++;
	}
	int joint = -1;
	for (int j = 0; j < rig->joints; j++)
		if (w->counts[j] && (joint < 0 || w->counts[j] > w->counts[joint])) joint = j;
	if (joint < 0) {
		character_fail(error, "No point of the head hangs on one bone");
		goto done;
	}
	int rows = 0;
	for (int k = 0; k < head_count; k++) {
		const vertex_t *vertex = &mesh->vertex[w->head[k]];
		if (vertex->holds != 1 || vertex->hold[0].joint != joint) continue;
		const hold_t *hold = &vertex->hold[0];
		w->from[rows] = w->places[w->head[k]];
		w->to[rows] = vec(hold->point[0], hold->point[1], hold->point[2]);
		rows++;
	}
	double to[4][3];
	if (!affine_fit(w->from, w->to, rows, to)) {
		character_fail(error, "The points of the head do not span space");
		goto done;
	}
	if (mesh->vertices + lifted > MESH_VERTICES || faces + 2 * lifted > MESH_GROUP_FACES) {
		character_fail(error, "The body has too many points or triangles after the hair");
		goto done;
	}
	ok = hair_grow_head(mesh, rig, w, joint, to, lifted, error);
done:
	free(w);
	return ok;
}

/* Faces of one bun, in the order of hair.py: the top fan, the rings between, then the root that closes the volume. */
static bool hair_bun_faces(wear_t *wear, const int start, vec_t middle, char error[CHARACTER_ERROR]) {
	int faces[HAIR_ADDED_BUN_FACES][3], count = 0;
	#define AT(ring, k) (start + 1 + (ring) * HAIR_TURNS + ((k) % HAIR_TURNS))
	for (int k = 0; k < HAIR_TURNS; k++) faces[count][0] = start, faces[count][1] = AT(0, k), faces[count][2] = AT(0, k + 1), count++;
	for (int ring = 0; ring < HAIR_RINGS - 1; ring++)
		for (int k = 0; k < HAIR_TURNS; k++) {
			const int j = k + ring % 2;
			faces[count][0] = AT(ring, k), faces[count][1] = AT(ring + 1, j), faces[count][2] = AT(ring, k + 1), count++;
			faces[count][0] = AT(ring, k + 1), faces[count][1] = AT(ring + 1, j), faces[count][2] = AT(ring + 1, j + 1), count++;
		}
	for (int k = 1; k < HAIR_TURNS - 1; k++)
		faces[count][0] = AT(HAIR_RINGS - 1, 0), faces[count][1] = AT(HAIR_RINGS - 1, k + 1), faces[count][2] = AT(HAIR_RINGS - 1, k), count++;
	#undef AT
	for (int f = 0; f < count; f++) {
		const vec_t a = wear->point[faces[f][0]], b = wear->point[faces[f][1]], c = wear->point[faces[f][2]];
		const bool outward = vec_dot(vec_cross(vec_sub(b, a), vec_sub(c, a)), vec_sub(a, middle)) > 0;
		const int *t = faces[f];
		int *out = wear->face[wear->faces++];
		out[0] = t[0], out[1] = outward ? t[1] : t[2], out[2] = outward ? t[2] : t[1];
	}
	(void)error;
	return true;
}

/* A bun of hair: rings of points around a knot, which hang from the head. hair.py's `bun`. */
static bool hair_bun(wear_t *wear, const mesh_t *mesh, const rig_t *rig, const skull_t *skull, char error[CHARACTER_ERROR]) {
	const json_t *bun = json_get(json_get(skull->head, "hair"), "bun");
	const json_t *side = json_get(bun, "side"), *half = json_get(bun, "half");
	if (!side || !half) return character_fail(error, "A bun needs a side and a half");
	const double column = hair_number(json_at(side, 0)), row = hair_number(json_at(side, 1));
	const double wide_half = hair_number(json_at(half, 0)), tall_half = hair_number(json_at(half, 1));
	if (wear->points + HAIR_ADDED_BUN_POINTS > WEAR_POINTS || wear->faces + HAIR_ADDED_BUN_FACES > WEAR_POINTS)
		return character_fail(error, "The wearables have too many points");
	hair_work_t *w = calloc(1, sizeof *w);
	if (!w) return character_fail(error, "Not enough memory for the bun");
	bool ok = false;
	const int vertices = mesh->vertices;
	mesh_pose(mesh, rig->bind, w->points, NULL);
	skull_local(mesh, w->points, w->places);
	mesh_used(mesh, GROUP_HEAD, w->used);
	int head_count = 0;
	for (int i = 0; i < vertices; i++)
		if (w->used[i]) {
			w->from[head_count] = w->places[i];
			w->to[head_count] = vec_scale(w->points[i], 1000);
			head_count++;
		}
	double to[4][3];
	if (!affine_fit(w->from, w->to, head_count, to)) {
		character_fail(error, "The points of the head do not span space");
		goto done;
	}
	const double scale = skull->scale, factor = skull->factor;
	const double profile_row = drawing_interp(row, skull->rows[1], skull->rows[0], skull->knots);
	const double level = row > skull->rows[1][0] ? skull_height(skull, profile_row) : 1 + (skull->rows[1][0] - row) * factor;
	const vec_t centre = vec(0, level, skull_depth(skull, column));
	const double wide = wide_half * scale, tall = tall_half * factor, deep = wide_half * factor;
	vec_t pole = vec_sub(centre, vec(0, HAIR_BUN_POLE, 0));
	const double pole_length = hair_norm(pole);
	pole = vec(pole.x / pole_length, pole.y / pole_length, pole.z / pole_length);
	const vec_t aside = vec(1, 0, 0), over = vec_cross(pole, aside);
	hair_rng_t rng;
	hair_rng_seed(&rng, HAIR_BUN_SEED);
	const double outer = HAIR_RING_DEGREES[HAIR_RINGS - 1] * (M_PI / 180);
	const vec_t top = vec_add(centre, vec(pole.x * wide, pole.y * tall, pole.z * deep));
	vec_t ring[HAIR_RINGS][HAIR_TURNS];
	double texel[HAIR_RINGS][HAIR_TURNS][2];
	for (int k = 0; k < HAIR_RINGS; k++) {
		const double turn = HAIR_RING_DEGREES[k] * (M_PI / 180);
		double away[HAIR_TURNS];
		for (int i = 0; i < HAIR_TURNS; i++) away[i] = 1 + HAIR_LOOSE * hair_uniform(&rng, -1, 1);
		for (int i = 0; i < HAIR_TURNS; i++) {
			const double around = ((i + .5 * (k % 2)) * 2 * M_PI) / HAIR_TURNS;
			const vec_t beside = vec_add(vec_scale(aside, cos(around)), vec_scale(over, sin(around)));
			const vec_t way = vec_add(vec_scale(pole, cos(turn)), vec_scale(beside, sin(turn)));
			ring[k][i] = vec_add(centre, vec(way.x * away[i] * wide, way.y * away[i] * tall, way.z * away[i] * deep));
			const double share = (.5 * turn) / outer;
			texel[k][i][0] = .5 + share * cos(around), texel[k][i][1] = .5 + share * -sin(around);
		}
	}
	const int start = wear->points;
	const double left = HAIR_BUN_LEFT + .5, up = HAIR_BUN_UP + .5, span_u = HAIR_BUN_RIGHT - HAIR_BUN_LEFT - 1, span_v = HAIR_BUN_DOWN - HAIR_BUN_UP - 1;
	wear->point[start] = affine_apply(to, top);
	wear->tex[start][0] = (left + .5 * span_u) / 256, wear->tex[start][1] = (up + .5 * span_v) / 256;
	for (int k = 0; k < HAIR_RINGS; k++)
		for (int i = 0; i < HAIR_TURNS; i++) {
			const int at = start + 1 + k * HAIR_TURNS + i;
			wear->point[at] = affine_apply(to, ring[k][i]);
			wear->tex[at][0] = (left + texel[k][i][0] * span_u) / 256, wear->tex[at][1] = (up + texel[k][i][1] * span_v) / 256;
		}
	wear->points = start + HAIR_ADDED_BUN_POINTS;
	ok = hair_bun_faces(wear, start, affine_apply(to, centre), error);
done:
	free(w);
	return ok;
}

/* Mirrored, tapering lengths of hair that fall outside the neck. hair.py's `tresses`. */
static bool hair_tresses(wear_t *wear, const mesh_t *mesh, const rig_t *rig, const skull_t *skull, char error[CHARACTER_ERROR]) {
	const json_t *paths = json_get(json_get(skull->head, "hair"), "tresses");
	if (!paths || paths->kind != JSON_ARRAY) return character_fail(error, "Tresses need a list of paths");
	hair_work_t *w = calloc(1, sizeof *w);
	if (!w) return character_fail(error, "Not enough memory for the tresses");
	bool ok = false;
	const int vertices = mesh->vertices;
	mesh_pose(mesh, rig->bind, w->points, NULL);
	skull_local(mesh, w->points, w->places);
	mesh_used(mesh, GROUP_HEAD, w->used);
	int head_count = 0;
	for (int i = 0; i < vertices; i++)
		if (w->used[i]) {
			w->from[head_count] = w->places[i];
			w->to[head_count] = vec_scale(w->points[i], 1000);
			head_count++;
		}
	double to[4][3];
	if (!affine_fit(w->from, w->to, head_count, to)) {
		character_fail(error, "The points of the head do not span space");
		goto done;
	}
	const double axis = hair_axis(skull, "front"), scale = skull->scale, factor = skull->factor;
	const double reach = hair_norm(vec(to[0][0], to[0][1], to[0][2]));
	for (int p = 0; p < paths->count; p++) {
		const json_t *path = json_at(paths, p);
		const int count = path ? path->count : 0;
		if (count > MESH_VERTICES || count > 2 * MESH_GROUP_FACES) {
			character_fail(error, "A tress has too many points");
			goto done;
		}
		/* The path as read, then its points on the head and their radii: the work arrays are free here. */
		vec_t *centre = w->points;
		for (int i = 0; i < count; i++) {
			const json_t *row = json_at(path, i);
			const double x = hair_number(json_at(row, 0)), y = hair_number(json_at(row, 1)), z = hair_number(json_at(row, 2));
			const double r = hair_number(json_at(row, 3)), d = hair_number(json_at(row, 4));
			w->texel[i][0] = r * scale * reach, w->texel[i][1] = d * factor * reach;
			centre[i] = vec(x, y, z);
		}
		for (int sign = -1; sign <= 1; sign += 2) {
			for (int i = 0; i < count; i++) {
				const vec_t at = centre[i];
				const vec_t side = vec(sign * (at.x - axis) * scale, skull_height(skull, at.y), skull_depth(skull, at.z));
				w->to[i] = affine_apply(to, side);
			}
			if (!wear_form(wear, w->to, w->texel, count, HAIR_TRESS_SWATCH, HAIR_TRESS_SWATCHES, 1, HAIR_TRESS_SIDES, vec(1, 0, 0), -1, error)) goto done;
		}
	}
	ok = true;
done:
	free(w);
	return ok;
}

#endif
