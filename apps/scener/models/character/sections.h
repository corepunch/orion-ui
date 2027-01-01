#ifndef CHARACTER_SECTIONS_H
#define CHARACTER_SECTIONS_H
/* sections.h. Cross-sections of the drawn body: Sections and Arm in sections.py. The trunk follows the crease beside a hanging arm,
 * so every height has its own trunk width and an arm with an inner and an outer edge. Borrows the drawing, the sheet and the picture. */
#include "body.h"

#define SECTIONS_GAP_LOW .50         /* heights between the wrist and the neck where the trunk is traced, against the stature */
#define SECTIONS_GAP_HIGH .86
#define SECTIONS_BAND_LOW .72        /* an armhole stays within these shares of the ribs below it */
#define SECTIONS_BAND_HIGH 1.10
#define SECTIONS_PULL .10            /* cost of a sideways step against a row without any line */
#define SECTIONS_NARROW .055         /* a trunk has at least this half width, against the stature */
#define SECTIONS_TRUNK_FROM .54      /* the crease is read above this height, against the stature */
#define SECTIONS_ARMPIT .735         /* height of the armpit, against the stature */
#define SECTIONS_MOVED 1.5           /* sheet pixels from the edge read here to a point that somebody has moved off it */
#define SECTIONS_TRACE .012          /* the edges are averaged over a few rows; this far inside the last one they are clean */
#define SECTIONS_SPAN_LOW .5         /* an arm's edges are looked for between these shares of its marked half depth */
#define SECTIONS_SPAN_HIGH 1.6
#define SECTIONS_BARE_BARE .8        /* stations where the profile shows a bare arm */
#define SECTIONS_BARE_ROLLED 1.2
#define SECTIONS_SHORT_AFTER .06     /* a short sleeve bares the arm this far past its own sleeve end */
#define SECTIONS_HEM_LOW .15         /* stations of the arm between which the hem of an open sleeve is looked for */
#define SECTIONS_HEM_HIGH 1.55
#define SECTIONS_HEM_STEP .005
#define SECTIONS_HEM_SKIN 1.3        /* past this station the arm is bare */
#define SECTIONS_HEM_SLANT .2        /* the hem is at most this much higher or lower at the edge of the arm than in its middle */
#define SECTIONS_HEM_CLEAR 40.       /* cloth differs from the skin by this much at least */
#define SECTIONS_HEM_HALF .8         /* the samples across an arm run from minus to plus this, in half widths */
#define SECTIONS_HEM_MIDDLE .55      /* samples within this of the middle of the arm are the middle */
#define SECTIONS_HEM_EDGE .45        /* samples beyond this from the middle are the edges */
#define SECTIONS_HEM_WORN .55        /* cloth has at least this share of its usual colour change */
#define SECTIONS_HEM_SHARE .75       /* the cloth colour is read at this percentile */
#define SECTIONS_GAIN_LOW -40.       /* colour change across a bare arm, clipped to these */
#define SECTIONS_GAIN_HIGH 80.
#define SECTIONS_COST_CLIP 60.       /* a pixel this much lighter than its neighbours costs more */
#define SECTIONS_COST_BLOCK 2.       /* cost of a pixel where no line may be followed */
#define SECTIONS_COST_TONE 6.
#define SECTIONS_COST_STEP 25.
#define SECTIONS_GREY_BLUR .8

enum {
	SECTIONS_GAP = 2,            /* paper columns a gap must have to count */
	SECTIONS_DRIFT = 2,          /* sheet columns a trace may move sideways between two rows */
	SECTIONS_SMOOTH = 3,         /* reach of the smoothing of the traced lines */
	SECTIONS_TRACE_REACH = 3,    /* columns a trace reads beyond the outline */
	SECTIONS_SKIN_HALF = 4,      /* columns either side of the middle of an arm that are read for skin */
	SECTIONS_SKIN_REACH = 12,    /* reach of the smoothing of the skin colour of a bare arm */
	SECTIONS_LINE_REACH = 4,     /* reach of the smoothing of the line followed across a bare arm */
	SECTIONS_ROLL = 2,           /* rows either side averaged in the paint */
	SECTIONS_STRONG_DRIFT = 1,  /* sideways steps the strongest line may take between rows */
	SECTIONS_PAIRWISE_BLOCK = 128, /* numpy sums blocks this long without splitting them */
	SECTIONS_SIDE_GRAB = 3,      /* columns either side of a sample that are averaged */
	SECTIONS_ASIDE = 17,         /* samples across an open sleeve */
	SECTIONS_WINDOW = 7,         /* window of the median of the cloth colour */
	SECTIONS_PAD = 3,            /* pad of that window */
	SECTIONS_GREY_OFFSET = 3,    /* columns either side of a pixel read for its nearest neighbour */
	SECTIONS_STEP_OFFSET = 2,    /* columns either side of a pixel read for its step */
	SECTIONS_WAYS = 2,           /* sides of a figure: -1 and 1 */
	SECTIONS_VIEWS_TRACED = 2    /* front and back */
};

static const char SECTIONS_NO_MEMORY[] = "The drawing does not fit in memory";
static const char SECTIONS_NO_ROOM[] = "The drawing has no room beside the trunk";
static const char SECTIONS_NO_PATH[] = "The drawing has no path along the trunk";
static const char SECTIONS_NO_ARM[] = "The drawing has no arm where the sleeve is read";

/* numpy.interp(-height, -heights, values) where heights fall down the rows. */
static double sections_reverse(const double *heights, const double *values, int n, double height) {
	const double x = -height;
	if (x < -heights[0]) return values[0];
	if (x >= -heights[n - 1]) return values[n - 1];
	int j = 0;
	while (j + 2 < n && -heights[j + 1] <= x) j++;
	const double from = -heights[j], to = -heights[j + 1];
	const double slope = (values[j + 1] - values[j]) / (to - from);
	return slope * (x - from) + values[j];
}

/* `values` padded by `reach` at both ends with their edge values. */
static void sections_pad(const double *values, int count, int reach, double *out) {
	for (int i = 0; i < count + 2 * reach; i++) {
		int at = i - reach;
		at = at < 0 ? 0 : at >= count ? count - 1 : at;
		out[i] = values[at];
	}
}

/* numpy's pairwise sum of `n` values, in the same order, so the means of windows agree to the last bit. */
static double sections_pairwise(const double *a, int n) {
	if (n < 8) {
		double res = 0;
		for (int i = 0; i < n; i++) res += a[i];
		return res;
	}
	if (n <= SECTIONS_PAIRWISE_BLOCK) {
		double r[8];
		int i;
		for (int j = 0; j < 8; j++) r[j] = a[j];
		for (i = 8; i < n - n % 8; i += 8)
			for (int j = 0; j < 8; j++) r[j] += a[i + j];
		double res = ((r[0] + r[1]) + (r[2] + r[3])) + ((r[4] + r[5]) + (r[6] + r[7]));
		for (; i < n; i++) res += a[i];
		return res;
	}
	int half = n / 2;
	half -= half % 8;
	return sections_pairwise(a, half) + sections_pairwise(a + half, n - half);
}

/* Median, then mean, over `reach` rows to each side: `smooth` in Python. In place. */
static bool rows_smooth(double *values, int count, int reach) {
	if (count <= 0) return true;
	const int span = 2 * reach + 1, padded = count + 2 * reach;
	double *pad = malloc(sizeof *pad * padded), *middle = malloc(sizeof *middle * count), *window = malloc(sizeof *window * span);
	if (!pad || !middle || !window) {
		free(pad), free(middle), free(window);
		return false;
	}
	sections_pad(values, count, reach, pad);
	for (int i = 0; i < count; i++) {
		memcpy(window, pad + i, sizeof *window * span);
		middle[i] = drawing_median(window, span);
	}
	sections_pad(middle, count, reach, pad);
	for (int i = 0; i < count; i++) values[i] = sections_pairwise(pad + i, span) / span;
	free(pad), free(middle), free(window);
	return true;
}

/* Index of the best connected line down `gain` (rows by columns), moving one column a row at most. */
static bool sections_strongest(const double *gain, int rows, int cols, int *line, char error[CHARACTER_ERROR]) {
	double *total = malloc(sizeof *total * cols), *next = malloc(sizeof *next * cols);
	int *source = malloc(sizeof *source * (size_t)rows * cols);
	if (!total || !next || !source) {
		free(total), free(next), free(source);
		return character_fail(error, SECTIONS_NO_MEMORY);
	}
	for (int k = 0; k < cols; k++) total[k] = gain[k];
	for (int i = 1; i < rows; i++) {
		for (int k = 0; k < cols; k++) {
			double best = -INFINITY;
			int pick = 0;
			for (int b = 0; b < 2 * SECTIONS_STRONG_DRIFT + 1; b++) {
				const int s = b - 1, from = k - s;
				double value = from >= 0 && from < cols ? total[from] - SECTIONS_PULL * abs(s) : -INFINITY;
				if (value > best) best = value, pick = b;
			}
			source[(size_t)i * cols + k] = k - (pick - 1);
			next[k] = best + gain[(size_t)i * cols + k];
		}
		for (int k = 0; k < cols; k++) total[k] = next[k];
	}
	int last = 0;
	for (int k = 1; k < cols; k++)
		if (total[k] > total[last]) last = k;
	if (rows > 0) {
		line[rows - 1] = last;
		for (int i = rows - 1; i > 0; i--) line[i - 1] = source[(size_t)i * cols + line[i]];
	}
	free(total), free(next), free(source);
	return true;
}

/* Darkness of every pixel of the drawing, as Sections.cost: 1 where the lines are cheap to follow. */
static bool sections_cost(const sheet_t *sheet, double *cost, char error[CHARACTER_ERROR]) {
	const int w = sheet->width, h = sheet->height;
	const size_t n = (size_t)w * h;
	uint8_t *lum = malloc(n), *blur = malloc(n);
	if (!lum || !blur) {
		free(lum), free(blur);
		return character_fail(error, SECTIONS_NO_MEMORY);
	}
	for (size_t i = 0; i < n; i++) {
		const uint8_t *p = sheet->rgb + 3 * i;
		lum[i] = (uint8_t)((p[0] * 19595u + p[1] * 38470u + p[2] * 7471u + 0x8000u) >> 16);
	}
	if (!picture_blur(lum, blur, w, h, 1, SECTIONS_GREY_BLUR)) {
		free(lum), free(blur);
		return character_fail(error, SECTIONS_NO_MEMORY);
	}
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			const uint8_t *row = blur + (size_t)y * w;
			const int left = ((x - SECTIONS_GREY_OFFSET) % w + w) % w, right = (x + SECTIONS_GREY_OFFSET) % w;
			const int near2 = ((x - SECTIONS_STEP_OFFSET) % w + w) % w, far2 = (x + SECTIONS_STEP_OFFSET) % w;
			const double grey = row[x];
			const double near = fmin(row[left], row[right]);
			const double step = fabs((double)row[near2] - row[far2]);
			double lift = near - grey;
			lift = lift < 0 ? 0 : lift > SECTIONS_COST_CLIP ? SECTIONS_COST_CLIP : lift;
			cost[(size_t)y * w + x] = 1 / (1 + lift / SECTIONS_COST_TONE + step / SECTIONS_COST_STEP);
		}
	}
	free(lum), free(blur);
	return true;
}

/* One side of one view: per row from `top`, the trunk edge, the inner edge of the arm and the outline, in sheet columns. */
typedef struct {
	int top, rows;
	double *trunk, *arm, *outer;
} sections_way_t;

static void sections_way_free(sections_way_t *way) {
	free(way->trunk), free(way->arm), free(way->outer);
	memset(way, 0, sizeof *way);
}

/* Cheapest way up along the dark lines from (start, x) to the line of the shoulder. path[i] is the column at row start - i. */
static bool sections_climb(const sheet_t *sheet, const double *cost, int axis, int start, int high, double x, const double *outer, int top,
                           int rows, int reach, int *path, int *used, char error[CHARACTER_ERROR]) {
	const int w = sheet->width;
	if (high < top || start - top >= rows) return character_fail(error, SECTIONS_NO_PATH);
	while (high < start && outer[high - top] < 1.05 * x) high++;
	const int count = start - high + 1;
	const int rx = (int)nearbyint(x);
	if (count <= 0 || rx < 0 || rx >= reach) return character_fail(error, SECTIONS_NO_PATH);
	double *block = malloc(sizeof *block * (size_t)count * reach), *total = malloc(sizeof *total * reach), *next = malloc(sizeof *next * reach);
	int *source = malloc(sizeof *source * (size_t)count * reach);
	if (!block || !total || !next || !source) {
		free(block), free(total), free(next), free(source);
		return character_fail(error, SECTIONS_NO_MEMORY);
	}
	for (int i = 0; i < count; i++) {
		const int y = start - i, r = y - top;
		for (int k = 0; k < reach; k++) {
			const int left = axis - k, right = axis + k;
			if (left < 0 || right >= w) {
				free(block), free(total), free(next), free(source);
				return character_fail(error, SECTIONS_NO_ROOM);
			}
			const double mean = (cost[(size_t)y * w + left] + cost[(size_t)y * w + right]) / 2;
			const bool inside = k < outer[r] - 3, band = k > SECTIONS_BAND_LOW * x && k < SECTIONS_BAND_HIGH * x;
			block[(size_t)i * reach + k] = inside && band ? mean : SECTIONS_COST_BLOCK;
		}
	}
	for (int k = 0; k < reach; k++) total[k] = k == rx ? 0 : INFINITY;
	for (int i = 1; i < count; i++) {
		for (int k = 0; k < reach; k++) {
			double best = INFINITY;
			int pick = 0;
			for (int b = 0; b < 2 * SECTIONS_DRIFT + 1; b++) {
				const int s = b - SECTIONS_DRIFT, from = ((k - s) % reach + reach) % reach;
				const double value = total[from] + SECTIONS_PULL * abs(s);
				if (b == 0 || value < best) best = value, pick = b;
			}
			source[(size_t)i * reach + k] = k - (pick - SECTIONS_DRIFT);
			next[k] = best + block[(size_t)i * reach + k];
		}
		for (int k = 0; k < reach; k++) total[k] = next[k];
	}
	int j = 0;
	for (int k = 1; k < reach; k++)
		if (total[k] < total[j]) j = k;
	*used = count;
	for (int i = count - 1; i >= 0; i--) {
		path[i] = j;
		if (i > 0) {
			j = source[(size_t)i * reach + j];
			j = j < 0 ? 0 : j >= reach ? reach - 1 : j;
		}
	}
	free(block), free(total), free(next), free(source);
	return true;
}

/* Traces both sides of one view as Sections._trace does. */
static bool sections_trace_view(const drawing_t *drawn, const double *cost, view_t view, sections_way_t way[SECTIONS_WAYS], char error[CHARACTER_ERROR]) {
	const sheet_t *sheet = drawn->sheet;
	const int w = sheet->width;
	const box_t box = sheet->body[view];
	const int top = box.top, rows = box.bottom - box.top;
	const int axis = (int)nearbyint(drawn->spec->axes[view]);
	const int span = fmax(axis - box.left, box.right - axis);
	const int reach = fmin(axis - box.left, box.right - axis) + SECTIONS_TRACE_REACH;
	const int columns = span + SECTIONS_TRACE_REACH;
	const double scale = drawn->scale[view], stature = drawn->stature;
	if (rows <= 0 || top < 0 || box.bottom > sheet->height) return character_fail(error, SECTIONS_NO_ROOM);
	if (axis - (columns - 1) < 0 || axis + (columns - 1) >= w) return character_fail(error, SECTIONS_NO_ROOM);
	const int low = (int)nearbyint(drawing_row(drawn, view, SECTIONS_GAP_LOW * stature));
	const int high = (int)nearbyint(drawing_row(drawn, view, SECTIONS_GAP_HIGH * stature));
	const int limit = low;
	const double least = SECTIONS_NARROW * stature / scale;
	int start_y[SECTIONS_WAYS], nstarts = 0;
	double start_x[SECTIONS_WAYS];
	bool *has = malloc(sizeof *has * rows);
	int *gap_lo = malloc(sizeof *gap_lo * rows), *gap_hi = malloc(sizeof *gap_hi * rows);
	for (int wi = 0; wi < SECTIONS_WAYS; wi++) {
		way[wi] = (sections_way_t){top, rows, malloc(sizeof(double) * rows), malloc(sizeof(double) * rows), malloc(sizeof(double) * rows)};
	}
	bool ok = has && gap_lo && gap_hi && way[0].trunk && way[0].arm && way[0].outer && way[1].trunk && way[1].arm && way[1].outer;
	if (!ok) {
		free(has), free(gap_lo), free(gap_hi);
		for (int wi = 0; wi < SECTIONS_WAYS; wi++) sections_way_free(&way[wi]);
		return character_fail(error, SECTIONS_NO_MEMORY);
	}
	for (int wi = 0; wi < SECTIONS_WAYS; wi++) {
		const int dir = wi == 0 ? -1 : 1;
		sections_way_t *out = &way[wi];
		for (int r = 0; r < rows; r++) {
			const int y = top + r;
			out->outer[r] = 0;
			for (int k = 0; k < columns; k++)
				if (sheet->figure[(size_t)y * w + axis + dir * k]) out->outer[r] = k + 1;
			out->trunk[r] = out->outer[r];
			out->arm[r] = out->outer[r];
			has[r] = false;
		}
		for (int y = high; y < limit; y++) {
			const int r = y - top;
			if (r < 0 || r >= rows) {
				free(has), free(gap_lo), free(gap_hi);
				sections_way_free(&way[0]), sections_way_free(&way[1]);
				return character_fail(error, SECTIONS_NO_ROOM);
			}
			int count = 0, first = -1, last = -1;
			for (int k = 0; k < (int)out->outer[r]; k++) {
				if (sheet->figure[(size_t)(top + r) * w + axis + dir * k] || !((double)k > least)) continue;
				if (first < 0) first = k;
				last = k, count++;
			}
			if (count >= SECTIONS_GAP) has[r] = true, gap_lo[r] = first, gap_hi[r] = last + 1;
		}
		int lowered = limit;
		if (drawn->spread_arms) {
			int best_len = 0, best_last = -1, run = 0, prev = 0;
			for (int y = high; y < limit; y++) {
				if (!has[y - top]) continue;
				run = run > 0 && y == prev + 1 ? run + 1 : 1;
				prev = y;
				if (run > best_len) best_len = run, best_last = y;
			}
			if (best_len > 0) lowered = best_last + 1;
		}
		int start = lowered;
		while (start - 1 >= high && has[start - 1 - top]) start--;
		for (int y = start; y < lowered; y++) out->trunk[y - top] = gap_lo[y - top], out->arm[y - top] = gap_hi[y - top];
		if (start < lowered) {
			start_y[nstarts] = start;
			start_x[nstarts] = (gap_lo[start - top] + gap_hi[start - top]) / 2.;
			nstarts++;
		}
	}
	free(has), free(gap_lo), free(gap_hi);
	if (nstarts > 0) {
		int start = start_y[0];
		for (int s = 1; s < nstarts; s++) start = start_y[s] > start ? start_y[s] : start;
		const double x = drawing_mean(start_x, nstarts);
		double *line = malloc(sizeof *line * rows);
		int *path = malloc(sizeof *path * rows);
		if (!line || !path) {
			free(line), free(path);
			sections_way_free(&way[0]), sections_way_free(&way[1]);
			return character_fail(error, SECTIONS_NO_MEMORY);
		}
		for (int r = 0; r < rows; r++) line[r] = fmin(way[0].outer[r], way[1].outer[r]);
		const int high_row = (int)nearbyint(drawing_row(drawn, view, SECTIONS_GAP_HIGH * stature));
		int used = 0;
		if (!sections_climb(sheet, cost, axis, start, high_row, x, line, top, rows, reach, path, &used, error)) {
			free(line), free(path);
			sections_way_free(&way[0]), sections_way_free(&way[1]);
			return false;
		}
		for (int i = 0; i < used; i++) {
			const int r = start - i - top;
			for (int wi = 0; wi < SECTIONS_WAYS; wi++) {
				sections_way_t *out = &way[wi];
				if (out->trunk[r] == out->outer[r]) out->trunk[r] = out->arm[r] = fmin(path[i], out->outer[r]);
			}
		}
		free(line), free(path);
	}
	return true;
}

/* Half width of the trunk as Sections._ribs: as drawn low down, as the traced line above TRUNK_FROM. */
static double sections_ribs(const void *context, double height) {
	const trunk_t *trunk = context;
	if (height < SECTIONS_TRUNK_FROM * trunk->drawn->stature) return drawing_girth(trunk->drawn, height);
	return sections_reverse(trunk->heights, trunk->trunk, trunk->rows, height);
}

static void trunk_free(trunk_t *trunk) {
	free(trunk->heights), free(trunk->trunk), free(trunk->arm), free(trunk->outer);
	memset(trunk, 0, sizeof *trunk);
}

static bool trunk_take(trunk_t *trunk, const drawing_t *drawn, char error[CHARACTER_ERROR]) {
	memset(trunk, 0, sizeof *trunk);
	trunk->drawn = drawn;
	const double stature = drawn->stature, step = drawn->scale[VIEW_FRONT];
	const int n = (int)ceil(stature / step);
	if (n <= 0) return character_fail(error, SECTIONS_NO_ROOM);
	const size_t area = (size_t)drawn->sheet->width * drawn->sheet->height;
	double *cost = malloc(sizeof *cost * area);
	trunk->heights = malloc(sizeof(double) * n), trunk->trunk = malloc(sizeof(double) * n);
	trunk->arm = malloc(sizeof(double) * n), trunk->outer = malloc(sizeof(double) * n);
	double *acc_trunk = malloc(sizeof(double) * n), *acc_arm = malloc(sizeof(double) * n), *acc_outer = malloc(sizeof(double) * n);
	sections_way_t traced[SECTIONS_VIEWS_TRACED][SECTIONS_WAYS];
	memset(traced, 0, sizeof traced);
	if (!cost || !trunk->heights || !trunk->trunk || !trunk->arm || !trunk->outer || !acc_trunk || !acc_arm || !acc_outer) {
		free(cost), free(acc_trunk), free(acc_arm), free(acc_outer), trunk_free(trunk);
		return character_fail(error, SECTIONS_NO_MEMORY);
	}
	trunk->rows = n;
	const double delta = (stature - step) - stature;
	for (int i = 0; i < n; i++) trunk->heights[i] = stature + i * delta;
	if (!sections_cost(drawn->sheet, cost, error)) goto fail;
	const view_t views[SECTIONS_VIEWS_TRACED] = {VIEW_FRONT, VIEW_BACK};
	for (int v = 0; v < SECTIONS_VIEWS_TRACED; v++)
		if (!sections_trace_view(drawn, cost, views[v], traced[v], error)) goto fail;
	for (int i = 0; i < n; i++) acc_trunk[i] = acc_arm[i] = acc_outer[i] = 0;
	for (int v = 0; v < SECTIONS_VIEWS_TRACED; v++) {
		const view_t view = views[v];
		for (int wi = 0; wi < SECTIONS_WAYS; wi++) {
			const sections_way_t *found = &traced[v][wi];
			double *xs = malloc(sizeof(double) * found->rows);
			if (!xs) {
				free(xs), free(cost), free(acc_trunk), free(acc_arm), free(acc_outer);
				trunk_free(trunk);
				sections_way_free(&traced[0][0]), sections_way_free(&traced[0][1]), sections_way_free(&traced[1][0]), sections_way_free(&traced[1][1]);
				return character_fail(error, SECTIONS_NO_MEMORY);
			}
			for (int r = 0; r < found->rows; r++) xs[r] = found->top + r;
			for (int i = 0; i < n; i++) {
				const double y = drawn->floor[view] - trunk->heights[i] / drawn->scale[view];
				acc_trunk[i] += drawing_interp(y, xs, found->trunk, found->rows) * drawn->scale[view];
				acc_arm[i] += drawing_interp(y, xs, found->arm, found->rows) * drawn->scale[view];
				acc_outer[i] += drawing_interp(y, xs, found->outer, found->rows) * drawn->scale[view];
			}
			free(xs);
		}
	}
	const double traces = SECTIONS_VIEWS_TRACED * SECTIONS_WAYS;
	for (int i = 0; i < n; i++) trunk->trunk[i] = acc_trunk[i] / traces, trunk->arm[i] = acc_arm[i] / traces, trunk->outer[i] = acc_outer[i] / traces;
	if (!rows_smooth(trunk->trunk, n, SECTIONS_SMOOTH) || !rows_smooth(trunk->arm, n, SECTIONS_SMOOTH) || !rows_smooth(trunk->outer, n, SECTIONS_SMOOTH)) {
		free(cost), free(acc_trunk), free(acc_arm), free(acc_outer);
		trunk_free(trunk);
		sections_way_free(&traced[0][0]), sections_way_free(&traced[0][1]), sections_way_free(&traced[1][0]), sections_way_free(&traced[1][1]);
		return character_fail(error, SECTIONS_NO_MEMORY);
	}
	free(cost), free(acc_trunk), free(acc_arm), free(acc_outer);
	sections_way_free(&traced[0][0]), sections_way_free(&traced[0][1]), sections_way_free(&traced[1][0]), sections_way_free(&traced[1][1]);
	return true;
fail:
	free(cost), free(acc_trunk), free(acc_arm), free(acc_outer);
	trunk_free(trunk);
	sections_way_free(&traced[0][0]), sections_way_free(&traced[0][1]), sections_way_free(&traced[1][0]), sections_way_free(&traced[1][1]);
	return false;
}

static double trunk_half(const trunk_t *trunk, double height) { return drawing_widen(trunk->drawn, height, sections_ribs, trunk, NULL, 0); }

static double trunk_outer(const trunk_t *trunk, double height) { return sections_reverse(trunk->heights, trunk->outer, trunk->rows, height); }

static double trunk_inner(const trunk_t *trunk, double height) { return sections_reverse(trunk->heights, trunk->arm, trunk->rows, height); }

/* Height of the line from the neck over the shoulder at a distance from the axis. */
static double trunk_ridge(const trunk_t *trunk, double away) {
	const drawing_t *d = trunk->drawn;
	const double neck = drawing_height(d, d->neck_row), low = .7 * d->stature;
	double *xs = malloc(sizeof *xs * trunk->rows), *ys = malloc(sizeof *ys * trunk->rows);
	if (!xs || !ys) {
		free(xs), free(ys);
		return NAN;
	}
	int m = 0;
	double running = -INFINITY;
	for (int i = 0; i < trunk->rows; i++) {
		if (!(trunk->heights[i] <= neck && trunk->heights[i] >= low)) continue;
		running = trunk->outer[i] > running ? trunk->outer[i] : running;
		xs[m] = running + m * 1e-9;
		ys[m] = trunk->heights[i];
		m++;
	}
	const double out = m ? drawing_interp(away, xs, ys, m) : NAN;
	free(xs), free(ys);
	return out;
}

static bool trunk_moved_front(const trunk_t *trunk, front_point_t point) {
	const drawing_t *d = trunk->drawn;
	const double *place = d->spec->front[point];
	if (isnan(place[0])) return false;
	const double across = place[0], height = (d->floor[VIEW_FRONT] - place[1]) * d->scale[VIEW_FRONT];
	const double away = fabs(across - d->spec->axes[VIEW_FRONT]);
	if (point == FRONT_NECK) return fabs(away - d->read[MEASURE_NECK] / 2) > SECTIONS_MOVED;
	return fabs(away - sections_ribs(trunk, height) / d->scale[VIEW_FRONT]) > SECTIONS_MOVED;
}

static bool trunk_moved_side(const trunk_t *trunk, side_point_t point) {
	const drawing_t *d = trunk->drawn;
	const double *place = d->spec->side[point];
	if (isnan(place[0])) return false;
	const double across = place[0], height = (d->floor[VIEW_SIDE] - place[1]) * d->scale[VIEW_SIDE];
	double back, front;
	drawing_profile_drawn(d, height, &back, &front);
	const double edge = point % 2 == 1 ? back : front;
	return fabs(drawing_ahead(d, across) - edge) > SECTIONS_MOVED * d->scale[VIEW_SIDE];
}

/* Index of the hem among the steps, as Arm._last_cloth. Returns 1 when found, 0 when not, and the station in *value. */
static int sections_last_cloth(const double *line, const double *steps, int count, double *value) {
	double *away = malloc(sizeof *away * count), *smooth = malloc(sizeof *smooth * count), *scratch = malloc(sizeof *scratch * (count > 3 ? count : 3));
	double *cloth = malloc(sizeof *cloth * count), *window = malloc(sizeof *window * SECTIONS_WINDOW), *pad = malloc(sizeof *pad * (count + 2 * SECTIONS_PAD));
	int found = -1;
	if (!away || !smooth || !scratch || !cloth || !window || !pad) {
		free(away), free(smooth), free(scratch), free(cloth), free(window), free(pad);
		return -1;
	}
	double bare[3];
	int ncloth = 0;
	for (int c = 0; c < 3; c++) {
		int m = 0;
		for (int i = 0; i < count; i++)
			if (steps[i] > SECTIONS_HEM_SKIN) scratch[m++] = line[(size_t)i * 3 + c];
		bare[c] = m ? drawing_median(scratch, m) : 0;
	}
	for (int i = 0; i < count; i++) {
		double sum = 0;
		for (int c = 0; c < 3; c++) {
			const double d = line[(size_t)i * 3 + c] - bare[c];
			sum += d * d;
		}
		away[i] = sqrt(sum);
	}
	sections_pad(away, count, SECTIONS_PAD, pad);
	for (int i = 0; i < count; i++) {
		memcpy(window, pad + i, sizeof *window * SECTIONS_WINDOW);
		smooth[i] = drawing_median(window, SECTIONS_WINDOW);
	}
	for (int i = 0; i < count; i++)
		if (steps[i] <= SECTIONS_HEM_SKIN) cloth[ncloth++] = smooth[i];
	if (ncloth == 0) {
		free(away), free(smooth), free(scratch), free(cloth), free(window), free(pad);
		return 0;
	}
	for (int i = 0; i < ncloth; i++) scratch[i] = cloth[i];
	qsort(scratch, ncloth, sizeof *scratch, drawing_compare);
	const double pos = SECTIONS_HEM_SHARE * (ncloth - 1);
	const int lo = (int)floor(pos), hi = lo + 1 < ncloth ? lo + 1 : lo;
	const double share = scratch[lo] + (pos - lo) * (scratch[hi] - scratch[lo]);
	for (int i = 0; i < count; i++)
		if (steps[i] <= SECTIONS_HEM_SKIN && smooth[i] > SECTIONS_HEM_WORN * share) found = i;
	if (!(share > SECTIONS_HEM_CLEAR && found >= 0)) found = -1;
	if (found >= 0) *value = steps[found];
	free(away), free(smooth), free(scratch), free(cloth), free(window), free(pad);
	return found >= 0 ? 1 : 0;
}

/* Soft colour of the paper-free drawing, averaged over a few rows as Sheet.paint is in Python. */
static double sections_paint(const sheet_t *sheet, int row, int col, int c) {
	double sum = 0;
	for (int k = -SECTIONS_ROLL; k <= SECTIONS_ROLL; k++) {
		const int y = ((row - k) % sheet->height + sheet->height) % sheet->height;
		sum += sheet->rgb[3 * ((size_t)y * sheet->width + col) + c];
	}
	return sum / (2 * SECTIONS_ROLL + 1);
}

/* Distance from the skin colour of the mean of three columns beside `at` in direction `dir`. NAN outside the drawing. */
static double sections_edge(const sheet_t *sheet, int row, int at, int dir, const double *skin) {
	double mean[3] = {0, 0, 0};
	for (int k = 1; k <= SECTIONS_SIDE_GRAB; k++) {
		const int col = at + dir * k;
		if (col < 0 || col >= sheet->width) return NAN;
		for (int c = 0; c < 3; c++) mean[c] += sections_paint(sheet, row, col, c);
	}
	double sum = 0;
	for (int c = 0; c < 3; c++) {
		const double d = mean[c] / SECTIONS_SIDE_GRAB - skin[c];
		sum += d * d;
	}
	return sqrt(sum);
}

typedef struct {
	int count;
	double *middle, *rows, *half; /* the bare arm in profile: middle, row and half depth */
} sections_profile_t;

static void sections_profile_free(sections_profile_t *profile) {
	free(profile->middle), free(profile->rows), free(profile->half);
	memset(profile, 0, sizeof *profile);
}

/* Arm._profile: the middle and half depth of the bare arm in profile, read from its two edges. `found` is false for sleeves that do not bare it. */
static bool sections_profile(const drawing_t *d, const double *x, const double *y, const double *r, sections_profile_t *out, bool *found,
                             char error[CHARACTER_ERROR]) {
	memset(out, 0, sizeof *out);
	*found = false;
	const json_t *kind_json = json_get(json_get(json_get(d->spec->json, "garment"), "sleeve"), "kind");
	const char *kind = kind_json && kind_json->kind == JSON_STRING ? kind_json->string : "";
	double start;
	if (!strcmp(kind, "short")) start = drawing_sleeve_end(d) + SECTIONS_SHORT_AFTER;
	else if (!strcmp(kind, "bare")) start = SECTIONS_BARE_BARE;
	else if (!strcmp(kind, "rolled")) start = SECTIONS_BARE_ROLLED;
	else return true;
	*found = true;
	const double ts[3] = {0, 1, 2}, ys3[3] = {y[0], y[2], y[3]};
	const int first = (int)nearbyint(drawing_interp(start, ts, ys3, 3)), last = (int)nearbyint(y[3]);
	const int n = last - first + 1;
	if (n <= 0) return character_fail(error, SECTIONS_NO_ARM);
	const sheet_t *sheet = d->sheet;
	const int w = sheet->width;
	double *middle = malloc(sizeof *middle * n), *half = malloc(sizeof *half * n), *rows = malloc(sizeof *rows * n);
	double *skin = malloc(sizeof *skin * n * 3), *channel = malloc(sizeof *channel * n), *scratch = malloc(sizeof *scratch * (2 * SECTIONS_SKIN_HALF + 1));
	out->middle = malloc(sizeof *out->middle * n), out->rows = malloc(sizeof *out->rows * n), out->half = malloc(sizeof *out->half * n);
	if (!middle || !half || !rows || !skin || !channel || !scratch || !out->middle || !out->rows || !out->half) {
		free(middle), free(half), free(rows), free(skin), free(channel), free(scratch);
		sections_profile_free(out);
		return character_fail(error, SECTIONS_NO_MEMORY);
	}
	double max_half = 0;
	for (int i = 0; i < n; i++) {
		const double row = first + i;
		rows[i] = row;
		middle[i] = drawing_interp(row, y, x, ARM_STATIONS);
		half[i] = drawing_interp(row, y, r, ARM_STATIONS);
		max_half = half[i] > max_half ? half[i] : max_half;
	}
	for (int i = 0; i < n; i++) {
		const int at = (int)nearbyint(middle[i]), lo = at - SECTIONS_SKIN_HALF < 0 ? 0 : at - SECTIONS_SKIN_HALF;
		const int hi = at + SECTIONS_SKIN_HALF + 1 > w ? w : at + SECTIONS_SKIN_HALF + 1;
		for (int c = 0; c < 3; c++) {
			int m = 0;
			for (int col = lo; col < hi; col++) scratch[m++] = sections_paint(sheet, (int)rows[i], col, c);
			if (m == 0) {
				free(middle), free(half), free(rows), free(skin), free(channel), free(scratch);
				sections_profile_free(out);
				return character_fail(error, SECTIONS_NO_ARM);
			}
			skin[i * 3 + c] = drawing_median(scratch, m);
		}
	}
	for (int c = 0; c < 3; c++) {
		for (int i = 0; i < n; i++) channel[i] = skin[i * 3 + c];
		rows_smooth(channel, n, SECTIONS_SKIN_REACH);
		for (int i = 0; i < n; i++) skin[i * 3 + c] = channel[i];
	}
	const int away_count = (int)nearbyint(SECTIONS_SPAN_HIGH * max_half) + 1;
	double *gain = malloc(sizeof *gain * n * away_count), *found_way = malloc(sizeof *found_way * n * 2);
	int *line = malloc(sizeof *line * n);
	double *smooth = malloc(sizeof *smooth * n);
	if (!gain || !found_way || !line || !smooth) {
		free(middle), free(half), free(rows), free(skin), free(channel), free(scratch), free(gain), free(found_way), free(line), free(smooth);
		sections_profile_free(out);
		return character_fail(error, SECTIONS_NO_MEMORY);
	}
	for (int wi = 0; wi < SECTIONS_WAYS; wi++) {
		const int dir = wi == 0 ? -1 : 1;
		for (int i = 0; i < n * away_count; i++) gain[i] = -1;
		for (int i = 0; i < n; i++) {
			const int row = (int)rows[i];
			for (int a = 0; a < away_count; a++) {
				if (!(a >= SECTIONS_SPAN_LOW * half[i] && a <= SECTIONS_SPAN_HIGH * half[i])) continue;
				const int at = (int)nearbyint(middle[i] + dir * a);
				const double inside = sections_edge(sheet, row, at, -dir, skin + 3 * i), outside = sections_edge(sheet, row, at, dir, skin + 3 * i);
				if (isnan(inside) || isnan(outside)) {
					free(middle), free(half), free(rows), free(skin), free(channel), free(scratch), free(gain), free(found_way), free(line), free(smooth);
					sections_profile_free(out);
					return character_fail(error, SECTIONS_NO_ARM);
				}
				double change = outside - inside;
				change = change < SECTIONS_GAIN_LOW ? SECTIONS_GAIN_LOW : change > SECTIONS_GAIN_HIGH ? SECTIONS_GAIN_HIGH : change;
				gain[(size_t)i * away_count + a] = change / SECTIONS_GAIN_HIGH;
			}
		}
		if (!sections_strongest(gain, n, away_count, line, error)) {
			free(middle), free(half), free(rows), free(skin), free(channel), free(scratch), free(gain), free(found_way), free(line), free(smooth);
			sections_profile_free(out);
			return false;
		}
		for (int i = 0; i < n; i++) smooth[i] = line[i];
		rows_smooth(smooth, n, SECTIONS_LINE_REACH);
		for (int i = 0; i < n; i++) found_way[wi * n + i] = middle[i] + dir * smooth[i];
	}
	for (int i = 0; i < n; i++) {
		const double front = found_way[i], back = found_way[n + i];
		out->middle[i] = (front + back) / 2;
		out->rows[i] = rows[i];
		out->half[i] = (back - front) / 2;
	}
	out->count = n;
	free(middle), free(half), free(rows), free(skin), free(channel), free(scratch), free(gain), free(found_way), free(line), free(smooth);
	return true;
}

static void arm_free(arm_t *arm) {
	for (int k = 0; k < 3; k++) free(arm->side[k]), arm->side[k] = NULL;
	memset(arm, 0, sizeof *arm);
}

/* Arm._lines: centre, half width and half depth at station t. */
static void sections_lines(const arm_t *arm, double t, vec_t *centre, double *half, double *depth) {
	const trunk_t *trunk = arm->body;
	const drawing_t *d = trunk->drawn;
	const double ts[3] = {0, 1, 2};
	const double y = drawing_interp(t, ts, arm->stops, 3);
	if (d->spread_arms) {
		const double row = drawing_row(d, VIEW_FRONT, y);
		double fy[ARM_STATIONS], fh[ARM_STATIONS];
		for (int s = 0; s < ARM_STATIONS; s++) fy[s] = arm->front[s][1], fh[s] = arm->front[s][2];
		*half = drawing_interp(row, fy, fh, ARM_STATIONS) * d->scale[VIEW_FRONT];
		centre->z = sections_reverse(arm->side[0], arm->side[1], arm->stations, y);
		*depth = sections_reverse(arm->side[0], arm->side[2], arm->stations, y);
		centre->x = drawing_reach(d, y);
		centre->y = y;
		return;
	}
	const double row = fmax(y, SECTIONS_GAP_LOW * d->stature + 2 * SECTIONS_TRACE);
	const double inner = trunk_inner(trunk, row), outer = trunk_outer(trunk, row);
	double middle = (inner + outer) / 2;
	*half = (outer - inner) / 2;
	middle += drawing_reach(d, y) - drawing_reach(d, row);
	if (y > arm->armpit) {
		const double share = (y - arm->armpit) / (arm->shoulder - arm->armpit);
		middle += share * (arm->start - middle);
		*half = outer - middle;
	}
	centre->z = sections_reverse(arm->side[0], arm->side[1], arm->stations, y);
	*depth = sections_reverse(arm->side[0], arm->side[2], arm->stations, y);
	centre->x = middle + arm->spread;
	centre->y = y;
}

static vec_t arm_centre(const arm_t *arm, double station) {
	vec_t point;
	double half, depth;
	sections_lines(arm, station, &point, &half, &depth);
	return point;
}

/* Arm.section: centre, outward direction, half width and half depth. A NAN `read` measures the station itself. */
static section_t arm_section(const arm_t *arm, double station, double read) {
	section_t out;
	double half, depth;
	sections_lines(arm, station, &out.centre, &half, &depth);
	const double measured = isnan(read) ? station : read;
	vec_t unused;
	double measured_half, measured_depth;
	sections_lines(arm, measured, &unused, &measured_half, &measured_depth);
	const vec_t from = arm_centre(arm, fmax(station - .12, 0.)), to = arm_centre(arm, fmin(station + .12, 2.));
	vec_t ahead = {{to.x - from.x, to.y - from.y, to.z - from.z}};
	const double length = sqrt(ahead.x * ahead.x + ahead.y * ahead.y + ahead.z * ahead.z);
	ahead.x /= length, ahead.y /= length, ahead.z /= length;
	const double across = hypot(ahead.x, ahead.y);
	out.outward = (vec_t){{-ahead.y / across, ahead.x / across, 0.}};
	if (arm->body->drawn->spread_arms) {
		out.wide = measured_half, out.deep = measured_depth;
	} else {
		out.wide = measured_half * out.outward.x, out.deep = measured_depth * across;
	}
	return out;
}

/* Arm._hems: per view, the hem at the middle of the arm and, where the cloth differs, towards its edges. */
static bool sections_hems(arm_t *arm, picture_t *picture, char error[CHARACTER_ERROR]) {
	const drawing_t *d = arm->body->drawn;
	const int n = (int)ceil((SECTIONS_HEM_HIGH - SECTIONS_HEM_LOW) / SECTIONS_HEM_STEP);
	if (n <= 0) return character_fail(error, SECTIONS_NO_ARM);
	double aside[SECTIONS_ASIDE];
	for (int j = 0; j < SECTIONS_ASIDE; j++)
		aside[j] = j == SECTIONS_ASIDE - 1 ? SECTIONS_HEM_HALF : -SECTIONS_HEM_HALF + j * (2 * SECTIONS_HEM_HALF / (SECTIONS_ASIDE - 1));
	double *steps = malloc(sizeof *steps * n), *cx = malloc(sizeof *cx * n), *cy = malloc(sizeof *cy * n), *ox = malloc(sizeof *ox * n);
	double *oy = malloc(sizeof *oy * n), *wide = malloc(sizeof *wide * n), *samples = malloc(sizeof *samples * n * SECTIONS_ASIDE * 3);
	double *lines = malloc(sizeof *lines * n * 3), *scratch = malloc(sizeof *scratch * SECTIONS_ASIDE);
	double *left = malloc(sizeof *left * n * 3), *right = malloc(sizeof *right * n * 3);
	if (!steps || !cx || !cy || !ox || !oy || !wide || !samples || !lines || !scratch || !left || !right) {
		free(steps), free(cx), free(cy), free(ox), free(oy), free(wide), free(samples), free(lines), free(scratch), free(left), free(right);
		return character_fail(error, SECTIONS_NO_MEMORY);
	}
	for (int i = 0; i < n; i++) {
		steps[i] = SECTIONS_HEM_LOW + i * ((SECTIONS_HEM_LOW + SECTIONS_HEM_STEP) - SECTIONS_HEM_LOW);
		const section_t s = arm_section(arm, steps[i], NAN);
		cx[i] = s.centre.x, cy[i] = s.centre.y, ox[i] = s.outward.x, oy[i] = s.outward.y, wide[i] = s.wide;
	}
	const bool spread = d->spread_arms;
	const int views = spread ? 2 : 3;
	const view_t view_of[2] = {VIEW_FRONT, VIEW_BACK};
	const double ts[3] = {0, 1, 2};
	double side_x[3], side_y[3], side_r[3];
	if (!spread) {
		const int pick[3] = {0, 2, 3};
		for (int k = 0; k < 3; k++) side_x[k] = d->spec->side_arm[pick[k]][0], side_y[k] = d->spec->side_arm[pick[k]][1], side_r[k] = d->spec->side_arm[pick[k]][2];
	}
	for (int p = 0; p < views; p++) {
		for (int i = 0; i < n; i++) {
			const double column = spread ? 0 : drawing_interp(steps[i], ts, side_x, 3);
			const double row = spread ? 0 : drawing_interp(steps[i], ts, side_y, 3);
			const double reach = spread ? 0 : drawing_interp(steps[i], ts, side_r, 3);
			for (int j = 0; j < SECTIONS_ASIDE; j++) {
				double x, y;
				if (p < 2) {
					const view_t view = view_of[p];
					const int dir = p == 0 ? -1 : 1;
					const double spot_x = cx[i] + ox[i] * (wide[i] * aside[j]), spot_y = cy[i] + oy[i] * (wide[i] * aside[j]);
					x = d->spec->axes[view] + dir * spot_x / d->scale[view];
					y = d->floor[view] - spot_y / d->scale[view];
				} else {
					x = column + reach * aside[j];
					y = row;
				}
				if (!picture_sample(picture, x, y, 1, samples + ((size_t)i * SECTIONS_ASIDE + j) * 3)) {
					free(steps), free(cx), free(cy), free(ox), free(oy), free(wide), free(samples), free(lines), free(scratch), free(left), free(right);
					return character_fail(error, SECTIONS_NO_MEMORY);
				}
			}
		}
		for (int i = 0; i < n; i++) {
			for (int c = 0; c < 3; c++) {
				int m = 0, ml = 0, mr = 0;
				double lo_vals[SECTIONS_ASIDE], hi_vals[SECTIONS_ASIDE];
				for (int j = 0; j < SECTIONS_ASIDE; j++) {
					const double v = samples[((size_t)i * SECTIONS_ASIDE + j) * 3 + c];
					if (fabs(aside[j]) < SECTIONS_HEM_MIDDLE) scratch[m++] = v;
					if (aside[j] < -SECTIONS_HEM_EDGE) lo_vals[ml++] = v;
					if (aside[j] > SECTIONS_HEM_EDGE) hi_vals[mr++] = v;
				}
				lines[(size_t)i * 3 + c] = drawing_median(scratch, m);
				left[(size_t)i * 3 + c] = drawing_median(lo_vals, ml);
				right[(size_t)i * 3 + c] = drawing_median(hi_vals, mr);
			}
		}
		const double *groups[3] = {lines, left, right};
		double mid_value = 0;
		const int mid = sections_last_cloth(groups[0], steps, n, &mid_value);
		if (mid < 0) {
			free(steps), free(cx), free(cy), free(ox), free(oy), free(wide), free(samples), free(lines), free(scratch), free(left), free(right);
			return character_fail(error, SECTIONS_NO_MEMORY);
		}
		if (mid == 0) {
			arm->hems[p][0] = drawing_sleeve_end(d);
			arm->hem_count[p] = 1;
			continue;
		}
		arm->hems[p][0] = mid_value;
		arm->hem_count[p] = 1;
		for (int g = 1; g < 3; g++) {
			double t = 0;
			const int found = sections_last_cloth(groups[g], steps, n, &t);
			if (found < 0) {
				free(steps), free(cx), free(cy), free(ox), free(oy), free(wide), free(samples), free(lines), free(scratch), free(left), free(right);
				return character_fail(error, SECTIONS_NO_MEMORY);
			}
			if (found && fabs(t - mid_value) < SECTIONS_HEM_SLANT) arm->hems[p][arm->hem_count[p]++] = t;
		}
	}
	arm->hem_views = views;
	free(steps), free(cx), free(cy), free(ox), free(oy), free(wide), free(samples), free(lines), free(scratch), free(left), free(right);
	return true;
}

static bool arm_take(arm_t *arm, const trunk_t *trunk, picture_t *picture, char error[CHARACTER_ERROR]) {
	const drawing_t *d = trunk->drawn;
	const spec_t *sp = d->spec;
	const double stature = d->stature, fs = d->scale[VIEW_FRONT], ss = d->scale[VIEW_SIDE];
	memset(arm, 0, sizeof *arm);
	arm->body = trunk;
	arm->armpit = SECTIONS_ARMPIT * stature;
	arm->spread = drawing_broader(d);
	const double elbow = drawing_height(d, sp->arm[ARM_ELBOW][1]), wrist = drawing_height(d, sp->arm[ARM_WRIST][1]);
	double sx[ARM_STATIONS], sy[ARM_STATIONS], sr[ARM_STATIONS];
	for (int s = 0; s < ARM_STATIONS; s++) sx[s] = sp->side_arm[s][0], sy[s] = sp->side_arm[s][1], sr[s] = sp->side_arm[s][2];
	if (d->spread_arms) {
		for (int s = 0; s < ARM_STATIONS; s++)
			for (int k = 0; k < 3; k++) arm->front[s][k] = sp->arm[s][k];
		const double x0 = arm->front[ARM_SHOULDER][0], y0 = arm->front[ARM_SHOULDER][1], r0 = arm->front[ARM_SHOULDER][2];
		arm->radius = r0 * fs;
		arm->start = fabs(x0 - sp->axes[VIEW_FRONT]) * fs;
		arm->shoulder = drawing_height(d, y0);
		arm->top = trunk_ridge(trunk, arm->start);
		arm->stops[0] = arm->shoulder, arm->stops[1] = elbow, arm->stops[2] = wrist;
		const double usual = drawing_height(d, arm->front[ARM_SLEEVE][1]);
		const double *place = sp->front[FRONT_ARMPIT];
		arm->armpit = isnan(place[0]) ? usual : (d->floor[VIEW_FRONT] - place[1]) * fs;
		arm->stations = ARM_STATIONS;
		for (int k = 0; k < 3; k++) arm->side[k] = malloc(sizeof(double) * ARM_STATIONS);
		if (!arm->side[0] || !arm->side[1] || !arm->side[2]) {
			arm_free(arm);
			return character_fail(error, SECTIONS_NO_MEMORY);
		}
		for (int s = 0; s < ARM_STATIONS; s++) {
			arm->side[0][s] = drawing_height(d, sy[s]);
			arm->side[1][s] = drawing_ahead(d, sx[s]);
			arm->side[2][s] = sr[s] * ss;
		}
	} else {
		const double outer_armpit = trunk_outer(trunk, arm->armpit), inner_armpit = trunk_inner(trunk, arm->armpit);
		const double radius = (outer_armpit - inner_armpit) / 2, away = outer_armpit - radius;
		arm->radius = radius;
		arm->top = trunk_ridge(trunk, away);
		arm->shoulder = arm->top - radius;
		arm->start = fmin(away, trunk_outer(trunk, arm->shoulder) - .8 * radius);
		arm->stops[0] = arm->shoulder, arm->stops[1] = elbow, arm->stops[2] = wrist;
		sections_profile_t profile;
		bool found = false;
		if (!sections_profile(d, sx, sy, sr, &profile, &found, error)) {
			arm_free(arm);
			return false;
		}
		int above = 0;
		if (found)
			for (int s = 0; s < ARM_STATIONS; s++) above += sy[s] < profile.rows[0] - 2;
		const int total = (found ? above : ARM_STATIONS) + (found ? profile.count : 0);
		double *ax = malloc(sizeof *ax * total), *ay = malloc(sizeof *ay * total), *ar = malloc(sizeof *ar * total);
		for (int k = 0; k < 3; k++) arm->side[k] = malloc(sizeof(double) * total);
		if (!ax || !ay || !ar || !arm->side[0] || !arm->side[1] || !arm->side[2]) {
			free(ax), free(ay), free(ar), sections_profile_free(&profile), arm_free(arm);
			return character_fail(error, SECTIONS_NO_MEMORY);
		}
		int m = 0;
		for (int s = 0; s < ARM_STATIONS; s++) {
			if (found && !(sy[s] < profile.rows[0] - 2)) continue;
			ax[m] = sx[s], ay[m] = sy[s], ar[m] = sr[s];
			m++;
		}
		if (found)
			for (int i = 0; i < profile.count; i++) ax[m] = profile.middle[i], ay[m] = profile.rows[i], ar[m] = profile.half[i], m++;
		for (int i = 0; i < total; i++) {
			const double row = fs > 0 ? d->floor[VIEW_FRONT] - (d->floor[VIEW_SIDE] - ay[i]) * ss / fs : 0;
			arm->side[0][i] = drawing_height(d, row);
			arm->side[1][i] = drawing_ahead(d, ax[i]);
			arm->side[2][i] = ar[i] * ss;
		}
		arm->stations = total;
		free(ax), free(ay), free(ar);
		sections_profile_free(&profile);
	}
	if (!sections_hems(arm, picture, error)) {
		arm_free(arm);
		return false;
	}
	return true;
}

/* Station where an open sleeve ends: the mean over the first two views of their middle hem. */
static double arm_hem(const arm_t *arm) {
	const int views = arm->hem_views < 2 ? arm->hem_views : 2;
	double sum = 0;
	for (int v = 0; v < views; v++) sum += arm->hems[v][0];
	return views ? sum / views : NAN;
}

/* Lowest and highest station of the drawn hems. */
static void arm_hem_reach(const arm_t *arm, double *low, double *high) {
	double lo = INFINITY, hi = -INFINITY;
	for (int v = 0; v < arm->hem_views; v++)
		for (int i = 0; i < arm->hem_count[v]; i++) {
			lo = arm->hems[v][i] < lo ? arm->hems[v][i] : lo;
			hi = arm->hems[v][i] > hi ? arm->hems[v][i] : hi;
		}
	*low = lo, *high = hi;
}

#endif
