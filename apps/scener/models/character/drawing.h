#ifndef DRAWING_H
#define DRAWING_H
/* Edges of the drawn figure in metres, by height above the floor: the class Drawing of measurements.py, without its table.
 * Lengths are in metres unless a name says pixels. */
#include "character.h"

#define DRAWING_HEAD_BAND_LOW .87    /* heights around the nose, against the stature */
#define DRAWING_HEAD_BAND_HIGH .95
#define DRAWING_HEAD_BAND_STEP .005
#define DRAWING_FUSED 1.2            /* a trunk this much wider than its measured width includes an arm */
#define DRAWING_CALM_LOW .30         /* beyond these heights a moved point of the profile changes nothing */
#define DRAWING_CALM_HIGH .84
#define DRAWING_HEAD_SHARE_LOW .08   /* sizes tried when a head drawing is matched with the figure */
#define DRAWING_HEAD_SHARE_HIGH .20
#define DRAWING_SAG .045             /* from the fork of wide shorts to the gap between their legs, in metres */
#define DRAWING_NECK_LOW .82         /* the neck is the narrowest row between these heights */
#define DRAWING_NECK_HIGH .91
#define DRAWING_HAND_CLEAR .9        /* a hand hangs clear of the body beyond this share of the half width of the hem */

enum {
	DRAWING_READ_REACH = 4,       /* an edge averaged over a few rows, so one loose thread does not move a ring */
	DRAWING_RUN_SAMPLES = 200,    /* pixels searched sideways from the axis for runs of figure */
	DRAWING_TRUNK_REACH = 200,    /* pixels searched sideways from the axis for the edge of the trunk */
	DRAWING_ARM_REACH = 60,       /* pixels searched sideways from an arm for its edge */
	DRAWING_MATCH_MARGIN = 12,    /* pixels beside a head counted against it when it is matched with the figure */
	DRAWING_HAND_REACH = 260,     /* pixels from the axis within which a hand is searched */
	DRAWING_KNOTS = 8,
	DRAWING_PRECISION = 22,       /* fraction bits of resampling weights, as in Pillow */
};

static const view_t DRAWING_ACROSS[2] = {VIEW_FRONT, VIEW_BACK}; /* views that show the width of the body */
static const double DRAWING_GIRTH_SHARE[GIRTHS] = {.70, .60, .50}; /* shares of the height where the trunk is taken */
static const int DRAWING_GIRTH_FRONT[GIRTHS] = {FRONT_CHEST, FRONT_WAIST, FRONT_HIPS};
static const int DRAWING_GIRTH_MEASURE[GIRTHS] = {MEASURE_CHEST, MEASURE_WAIST, MEASURE_HIPS};
static const double DRAWING_CALM[2] = {DRAWING_CALM_LOW, DRAWING_CALM_HIGH};

typedef struct { double at, value; } drawing_knot_t;

static int drawing_order(const void *a, const void *b) {
	const drawing_knot_t *p = a, *q = b;
	if (p->at != q->at) return p->at < q->at ? -1 : 1;
	if (p->value != q->value) return p->value < q->value ? -1 : 1;
	return 0;
}

static int drawing_compare(const void *a, const void *b) {
	const double p = *(const double *)a, q = *(const double *)b;
	return (p > q) - (p < q);
}

static double drawing_mean(const double *v, int n) {
	double sum = 0;
	for (int i = 0; i < n; i++) sum += v[i];
	return sum / n;
}

/* Sorts v. The mean of the middle two when the count is even, as numpy does. */
static double drawing_median(double *v, int n) {
	if (!n) return NAN;
	qsort(v, n, sizeof *v, drawing_compare);
	return n % 2 ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) / 2;
}

/* numpy.interp: xs ascending, clamped outside, and the last of equal xs below x. */
static double drawing_interp(double x, const double *xs, const double *ys, int n) {
	if (x < xs[0]) return ys[0];
	if (x >= xs[n - 1]) return ys[n - 1];
	int j = 0;
	while (j + 2 < n && xs[j + 1] <= x) j++;
	const double slope = (ys[j + 1] - ys[j]) / (xs[j + 1] - xs[j]);
	return slope * (x - xs[j]) + ys[j];
}

/* Sorted as Python sorts its (x, y) tuples, then interpolated. */
static double drawing_interp_knots(drawing_knot_t *knots, int n, double x) {
	double xs[DRAWING_KNOTS], ys[DRAWING_KNOTS];
	qsort(knots, n, sizeof *knots, drawing_order);
	for (int i = 0; i < n; i++) {
		xs[i] = knots[i].at;
		ys[i] = knots[i].value;
	}
	return drawing_interp(x, xs, ys, n);
}

/* Python's round to the nearest integer, halves to even, kept within [lo, hi]. */
static int drawing_clamp(double v, int lo, int hi) {
	double r = nearbyint(v);
	if (!(r >= lo)) r = lo; /* NAN too */
	if (r > hi) r = hi;
	return (int)r;
}

/* round(v, 1), the value nearest to the one-decimal text. */
static double drawing_round1(double v) {
	char text[64];
	snprintf(text, sizeof text, "%.1f", v);
	return strtod(text, NULL);
}

/* numpy.arange with a float step: the second value is start + step, the rest follow the first difference. */
static double drawing_arange(double start, double step, int i) {
	if (i == 0) return start;
	const double second = start + step;
	if (i == 1) return second;
	return start + i * (second - start);
}

static double drawing_broader(const drawing_t *d) {
	return (d->pixels[MEASURE_SHOULDERS] - d->read[MEASURE_SHOULDERS]) / 2 * d->scale[VIEW_FRONT];
}

static bool drawing_has_side(const drawing_t *d) {
	for (int i = 0; i < SIDE_POINTS; i++)
		if (!isnan(d->spec->side[i][0])) return true;
	return false;
}

/* The edge of the figure of one column in the row nearest `row`, averaged over a few rows. */
static double drawing_read_edge(const double *line, int n, double row) {
	enum { SPAN = 2 * DRAWING_READ_REACH + 1 };
	const int i = drawing_clamp(row, DRAWING_READ_REACH, n - DRAWING_READ_REACH - 1);
	double v[SPAN];
	for (int k = 0; k < SPAN; k++) v[k] = line[i - DRAWING_READ_REACH + k];
	return drawing_median(v, SPAN);
}

/* Near and far edge of the run of figure along row y closest to `offset` from the axis. */
static void drawing_run(const drawing_t *d, int y, double axis, int way, double offset, double *near, double *far) {
	const sheet_t *s = d->sheet;
	uint8_t line[DRAWING_RUN_SAMPLES];
	run_t runs[DRAWING_RUN_SAMPLES];
	for (int k = 0; k < DRAWING_RUN_SAMPLES; k++) {
		const int x = drawing_clamp(axis + way * (double)k, 0, s->width - 1);
		line[k] = s->figure[(size_t)y * s->width + x];
	}
	const int found = mask_runs(line, DRAWING_RUN_SAMPLES, 1, 0, runs, DRAWING_RUN_SAMPLES);
	double a = offset, b = offset;
	if (found) {
		double best = INFINITY;
		for (int i = 0; i < found; i++) {
			const double key = fmax(fmax(runs[i].from - offset, offset - runs[i].to), 0.);
			if (key < best) {
				best = key;
				a = runs[i].from;
				b = runs[i].to;
			}
		}
	}
	*near = a != 0 ? a + 2 : 0;
	*far = b - 2;
}

/* Rows of the profile's shoe, from the side view. Right end outside. */
static void drawing_shoe_rows(const drawing_t *d, int *lo, int *hi) {
	const int H = d->sheet->height;
	*lo = drawing_clamp(drawing_row(d, VIEW_SIDE, .07), 0, H);
	*hi = drawing_clamp(drawing_row(d, VIEW_SIDE, .015), 0, H);
}

static void drawing_foot_rows(const drawing_t *d, int *lo, int *hi) {
	const int H = d->sheet->height;
	*lo = drawing_clamp(drawing_row(d, VIEW_SIDE, .05), 0, H);
	*hi = drawing_clamp(drawing_row(d, VIEW_SIDE, .01), 0, H);
}

static double drawing_triangle(double x) {
	if (x < 0) x = -x;
	return x < 1 ? 1 - x : 0;
}

static int drawing_taps(int in, int out) {
	const double scale = (double)in / out;
	return (int)ceil(scale < 1 ? 1 : scale) * 2 + 1;
}

/* Pillow's precompute_coeffs for BILINEAR: where each output sample starts, how many inputs it takes, and 22-bit weights. */
static void drawing_coeffs(int in, int out, int stride, int *first, int *count, int *weight, double *k) {
	const double scale = (double)in / out;
	const double filterscale = scale < 1 ? 1 : scale;
	const double ss = 1 / filterscale;
	for (int xx = 0; xx < out; xx++) {
		const double center = (xx + .5) * scale;
		int xmin = (int)(center - filterscale + .5);
		if (xmin < 0) xmin = 0;
		int xmax = (int)(center + filterscale + .5);
		if (xmax > in) xmax = in;
		xmax -= xmin;
		double total = 0;
		for (int x = 0; x < xmax; x++) {
			k[x] = drawing_triangle((x + xmin - center + .5) * ss);
			total += k[x];
		}
		if (total != 0)
			for (int x = 0; x < xmax; x++) k[x] /= total;
		first[xx] = xmin;
		count[xx] = xmax;
		for (int x = 0; x < xmax; x++)
			weight[xx * stride + x] = (int)(k[x] < 0 ? -.5 + k[x] * (1 << DRAWING_PRECISION) : .5 + k[x] * (1 << DRAWING_PRECISION));
	}
}

static uint8_t drawing_clip8(long long sum) {
	sum >>= DRAWING_PRECISION;
	return sum < 0 ? 0 : sum > 255 ? 255 : (uint8_t)sum;
}

static uint8_t *drawing_hpass(const uint8_t *src, int w, int h, int ow) {
	const int stride = drawing_taps(w, ow);
	int *first = malloc(sizeof *first * ow), *count = malloc(sizeof *count * ow);
	int *weight = malloc(sizeof *weight * ow * stride);
	double *k = malloc(sizeof *k * (stride + 2));
	uint8_t *out = malloc((size_t)ow * h);
	if (!first || !count || !weight || !k || !out) {
		free(first); free(count); free(weight); free(k); free(out);
		return NULL;
	}
	drawing_coeffs(w, ow, stride, first, count, weight, k);
	for (int y = 0; y < h; y++)
		for (int xx = 0; xx < ow; xx++) {
			long long sum = 1 << (DRAWING_PRECISION - 1);
			for (int x = 0; x < count[xx]; x++) sum += (long long)src[(size_t)y * w + first[xx] + x] * weight[xx * stride + x];
			out[(size_t)y * ow + xx] = drawing_clip8(sum);
		}
	free(first); free(count); free(weight); free(k);
	return out;
}

static uint8_t *drawing_vpass(const uint8_t *src, int ow, int h, int oh) {
	const int stride = drawing_taps(h, oh);
	int *first = malloc(sizeof *first * oh), *count = malloc(sizeof *count * oh);
	int *weight = malloc(sizeof *weight * oh * stride);
	double *k = malloc(sizeof *k * (stride + 2));
	uint8_t *out = malloc((size_t)ow * oh);
	if (!first || !count || !weight || !k || !out) {
		free(first); free(count); free(weight); free(k); free(out);
		return NULL;
	}
	drawing_coeffs(h, oh, stride, first, count, weight, k);
	for (int yy = 0; yy < oh; yy++)
		for (int x = 0; x < ow; x++) {
			long long sum = 1 << (DRAWING_PRECISION - 1);
			for (int y = 0; y < count[yy]; y++) sum += (long long)src[(size_t)(first[yy] + y) * ow + x] * weight[yy * stride + y];
			out[(size_t)yy * ow + x] = drawing_clip8(sum);
		}
	free(first); free(count); free(weight); free(k);
	return out;
}

/* Pillow's resize to (ow, oh) with BILINEAR: horizontal pass first, then vertical, each only when its size changes. NULL when out of memory. */
static uint8_t *drawing_resize(const uint8_t *src, int w, int h, int ow, int oh) {
	uint8_t *mid = NULL, *out;
	const uint8_t *a = src;
	if (ow != w) {
		mid = drawing_hpass(src, w, h, ow);
		if (!mid) return NULL;
		a = mid;
	}
	if (oh != h) {
		out = drawing_vpass(a, ow, h, oh);
	} else {
		out = malloc((size_t)ow * h);
		if (out) memcpy(out, a, (size_t)ow * h);
	}
	free(mid);
	return out;
}

/* Extent of the head's match with the figure at the best size and shift of the body box. */
static bool drawing_match(const sheet_t *sheet, view_t view, double chin, int *best_rows, char error[CHARACTER_ERROR]) {
	const int W = sheet->width, H = sheet->height;
	const box_t head = sheet->heads[view], body = sheet->body[view];
	const int hl = head.left, ht = head.top, hw = head.right - head.left;
	const int hh = drawing_clamp(chin, 0, H) - ht;
	if (hw <= 0 || hh <= 0) return character_fail(error, "A head drawing in the sheet is empty");
	const int l = body.left, t = body.top, cw = body.right - body.left, span = body.bottom - body.top;
	uint8_t *src = malloc((size_t)hw * hh);
	if (!src) return character_fail(error, "The sheet does not fit in memory");
	for (int y = 0; y < hh; y++)
		for (int x = 0; x < hw; x++) src[y * hw + x] = sheet->figure[(size_t)(ht + y) * W + hl + x] ? 255 : 0;
	int best = 0;
	double score_best = 0;
	for (int rows = (int)nearbyint(DRAWING_HEAD_SHARE_LOW * span); rows < (int)nearbyint(DRAWING_HEAD_SHARE_HIGH * span); rows++) {
		if (rows < 1) continue;
		int size = (int)nearbyint((double)(hw * rows) / hh);
		if (size < 1) size = 1;
		if (size > cw) break;
		const int fh = t + rows <= H ? rows : H - t;
		const int nw = (rows + 63) / 64;
		uint8_t *resized = drawing_resize(src, hw, hh, size, rows);
		uint64_t *hb = calloc((size_t)size * nw, sizeof *hb), *fb = calloc((size_t)cw * nw, sizeof *fb);
		int *cnt = malloc(sizeof *cnt * (cw + 1));
		if (!resized || !hb || !fb || !cnt) {
			free(resized); free(hb); free(fb); free(cnt); free(src);
			return character_fail(error, "The sheet does not fit in memory");
		}
		for (int c = 0; c < size; c++)
			for (int y = 0; y < rows; y++)
				if (resized[y * size + c] > 127) hb[c * nw + y / 64] |= 1ULL << (y % 64);
		for (int x = 0; x < cw; x++)
			for (int y = 0; y < fh; y++)
				if (sheet->figure[(size_t)(t + y) * W + l + x]) fb[x * nw + y / 64] |= 1ULL << (y % 64);
		int area = 0;
		for (int i = 0; i < size * nw; i++) area += __builtin_popcountll(hb[i]);
		cnt[0] = 0;
		for (int x = 0; x < cw; x++) {
			int column = 0;
			for (int w = 0; w < nw; w++) column += __builtin_popcountll(fb[x * nw + w]);
			cnt[x + 1] = cnt[x] + column;
		}
		for (int x = 0; x <= cw - size; x++) {
			int both = 0;
			for (int c = 0; c < size; c++)
				for (int w = 0; w < nw; w++) both += __builtin_popcountll(fb[(x + c) * nw + w] & hb[c * nw + w]);
			if (!both) continue;
			const int hi = drawing_clamp(x + size + DRAWING_MATCH_MARGIN, 0, cw), lo = drawing_clamp(x - DRAWING_MATCH_MARGIN, 0, cw);
			const int part = cnt[hi] - cnt[lo];
			const double score = (double)both / (part + area - both);
			if (score > score_best || (score == score_best && rows > best)) {
				score_best = score;
				best = rows;
			}
		}
		free(resized); free(hb); free(fb); free(cnt);
	}
	free(src);
	*best_rows = best;
	return true;
}

/* Top of the head, as the mean of the two matches, in metres. */
static bool drawing_head(drawing_t *d, double *value, char error[CHARACTER_ERROR]) {
	int front, side;
	if (!drawing_match(d->sheet, VIEW_FRONT, d->spec->chin_front, &front, error)) return false;
	if (!drawing_match(d->sheet, VIEW_SIDE, d->spec->chin_side, &side, error)) return false;
	const double a = front * d->scale[VIEW_FRONT], b = side * d->scale[VIEW_SIDE];
	*value = ((a + b) / 2) / d->scale[VIEW_FRONT];
	return true;
}

/* Row and width of the shoulders, in pixels. */
static bool drawing_shoulders(drawing_t *d, double *row, double *width, char error[CHARACTER_ERROR]) {
	const spec_t *sp = d->spec;
	if (d->spread_arms) {
		*row = nearbyint(sp->arm[ARM_SHOULDER][1]);
		*width = 2 * (fabs(sp->arm[ARM_SHOULDER][0] - sp->axes[VIEW_FRONT]) + sp->arm[ARM_SHOULDER][2]);
		return true;
	}
	const sheet_t *s = d->sheet;
	const box_t b = s->body[VIEW_FRONT];
	const int tall = b.bottom - b.top, W = s->width;
	int *wide = malloc(sizeof *wide * tall);
	if (!wide) return character_fail(error, "The sheet does not fit in memory");
	for (int i = 0; i < tall; i++) {
		int first = -1, last = -1;
		for (int x = b.left; x < b.right; x++)
			if (s->figure[(size_t)(b.top + i) * W + x]) {
				if (first < 0) first = x - b.left;
				last = x - b.left;
			}
		wide[i] = first < 0 ? 0 : last - first + 1;
	}
	const double reference = wide[drawing_clamp(.25 * tall, 0, tall - 1)] * .91;
	int found = -1;
	for (int i = 0; i < tall && found < 0; i++)
		if (wide[i] > reference && i > .14 * tall) found = i;
	if (found < 0) {
		free(wide);
		return character_fail(error, "The drawing has no row where the shoulders turn into the arms");
	}
	*row = b.top + found;
	*width = wide[found];
	free(wide);
	return true;
}

/* Row and width of the narrowest part of the neck, in pixels. */
static bool drawing_neck(drawing_t *d, double *row, double *width, char error[CHARACTER_ERROR]) {
	const sheet_t *s = d->sheet;
	const box_t b = s->body[VIEW_FRONT];
	const int H = s->height, W = s->width;
	const int low = drawing_clamp(drawing_row(d, VIEW_FRONT, DRAWING_NECK_LOW * d->stature), 0, H);
	const int high = drawing_clamp(drawing_row(d, VIEW_FRONT, DRAWING_NECK_HIGH * d->stature), 0, H);
	bool found = false;
	for (int y = high; y < low; y++) {
		int first = -1, last = -1;
		for (int x = b.left; x < b.right; x++)
			if (s->figure[(size_t)y * W + x]) {
				if (first < 0) first = x;
				last = x;
			}
		if (first < 0) continue;
		const double w = last - first + 1;
		if (!found || w < *width) {
			found = true;
			*width = w;
			*row = y;
		}
	}
	return found ? true : character_fail(error, "The neck has no width between its two heights");
}

static bool drawing_legs(const drawing_t *d, double *out, char error[CHARACTER_ERROR]) {
	const sheet_t *s = d->sheet;
	const int W = s->width, H = s->height;
	const double axis = nearbyint(d->spec->axes[VIEW_FRONT]);
	const int c0 = drawing_clamp(axis - 8, 0, W), c1 = drawing_clamp(axis + 9, 0, W);
	const int rows = drawing_clamp(d->floor[VIEW_FRONT] - 4, 0, H);
	if (c1 <= c0 || rows <= 0) return character_fail(error, "The front view has no room between the legs");
	int best = 0;
	for (int c = c0; c < c1; c++) {
		int j = 0;
		while (j < rows && !s->figure[(size_t)(rows - 1 - j) * W + c]) j++;
		if (j == rows) j = 0;
		if (j > best) best = j;
	}
	*out = 4 + best;
	return true;
}

static bool drawing_feet(const drawing_t *d, double *out, char error[CHARACTER_ERROR]) {
	int lo, hi;
	drawing_foot_rows(d, &lo, &hi);
	if (hi <= lo) return character_fail(error, "The feet have no profile between their heights");
	double low = d->left[lo], high = d->right[lo];
	for (int y = lo; y < hi; y++) {
		if (d->left[y] < low) low = d->left[y];
		if (d->right[y] > high) high = d->right[y];
	}
	*out = (high - low + 4) * d->scale[VIEW_SIDE] / d->scale[VIEW_FRONT];
	return true;
}

/* Distance from the axis and height of the lower end of the drawn hands, in metres. */
static bool drawing_tip_drawn(drawing_t *d, char error[CHARACTER_ERROR]) {
	const sheet_t *s = d->sheet;
	const spec_t *sp = d->spec;
	const double axis = sp->axes[VIEW_FRONT], floor = d->floor[VIEW_FRONT], scale = d->scale[VIEW_FRONT];
	const box_t b = s->body[VIEW_FRONT];
	const int W = s->width, H = s->height;
	if (d->spread_arms) {
		const double *elbow = sp->arm[ARM_ELBOW], *wrist = sp->arm[ARM_WRIST];
		double dx = wrist[0] - elbow[0], dy = wrist[1] - elbow[1];
		const double length = sqrt(dx * dx + dy * dy);
		dx /= length;
		dy /= length;
		double top = -INFINITY;
		int kept = 0;
		for (int y = b.top; y < b.bottom; y++)
			for (int x = b.left; x < b.right; x++) {
				if (!s->figure[(size_t)y * W + x]) continue;
				const double px = x - wrist[0], py = y - wrist[1];
				if (fabs(px * -dy + py * dx) > 2 * wrist[2]) continue;
				const double along = px * dx + py * dy;
				if (!kept || along > top) top = along;
				kept++;
			}
		if (!kept) return character_fail(error, "No hand hangs clear of the body in the front view");
		double sx = 0, sy = 0;
		int used = 0;
		for (int y = b.top; y < b.bottom; y++)
			for (int x = b.left; x < b.right; x++) {
				if (!s->figure[(size_t)y * W + x]) continue;
				const double px = x - wrist[0], py = y - wrist[1];
				if (fabs(px * -dy + py * dx) > 2 * wrist[2]) continue;
				if (px * dx + py * dy < top - 2) continue;
				sx += px;
				sy += py;
				used++;
			}
		const double end_x = sx / used + wrist[0], end_y = sy / used + wrist[1];
		d->tip[0] = fabs(end_x - axis) * scale;
		d->tip[1] = (floor - end_y) * scale;
		return true;
	}
	const double clear = DRAWING_HAND_CLEAR * sp->half_hem;
	const int from = drawing_clamp(nearbyint(sp->levels[LEVEL_HEM]) - 40, 0, H);
	const int to = drawing_clamp(nearbyint(sp->levels[LEVEL_KNEE]) + 20, 0, H);
	double *xs = malloc(sizeof *xs * W);
	if (!xs) return character_fail(error, "The sheet does not fit in memory");
	double sum[2] = {0, 0};
	int tips = 0;
	for (int way = -1; way <= 1; way += 2) {
		bool have = false;
		double low_y = 0, low_x = 0;
		for (int y = from; y < to; y++) {
			int n = 0;
			for (int x = 0; x < W; x++)
				if (s->figure[(size_t)y * W + x]) xs[n++] = (x - axis) * way;
			qsort(xs, n, sizeof *xs, drawing_compare);
			int m = 0;
			for (int i = 0; i < n; i++)
				if (xs[i] > 0 && xs[i] < DRAWING_HAND_REACH) xs[m++] = xs[i];
			if (!m) continue;
			int start = 0;
			for (int i = 1; i < m; i++)
				if (xs[i] - xs[i - 1] > 2) start = i;
			const int len = m - start;
			if (len > 3 && xs[start] > clear && xs[start] > xs[0]) {
				double total = 0;
				for (int i = start; i < m; i++) total += xs[i];
				have = true;
				low_y = y;
				low_x = total / len;
			}
		}
		if (have) {
			sum[0] += low_x * scale;
			sum[1] += (floor - low_y) * scale;
			tips++;
		}
	}
	free(xs);
	if (!tips) return character_fail(error, "No hand hangs clear of the body in the front view");
	d->tip[0] = sum[0] / tips;
	d->tip[1] = sum[1] / tips;
	return true;
}

/* Arm length in metres, from the shoulder row to the hand. */
static double drawing_arms_drawn(const drawing_t *d) {
	const double scale = d->scale[VIEW_FRONT], axis = d->spec->axes[VIEW_FRONT], floor = d->floor[VIEW_FRONT];
	if (!d->spread_arms) return (drawing_height(d, d->shoulder_row) - d->tip[1]) / scale;
	const int stations[3] = {ARM_SHOULDER, ARM_ELBOW, ARM_WRIST};
	double p[4][2];
	for (int i = 0; i < 3; i++) {
		p[i][0] = fabs(d->spec->arm[stations[i]][0] - axis);
		p[i][1] = floor - d->spec->arm[stations[i]][1];
	}
	p[3][0] = d->tip[0] / scale;
	p[3][1] = d->tip[1] / scale;
	double sum = 0;
	for (int i = 0; i < 3; i++) {
		const double dx = p[i + 1][0] - p[i][0], dy = p[i + 1][1] - p[i][1];
		sum += sqrt(dx * dx + dy * dy);
	}
	return sum;
}

/* Girth of the hem in metres: where the shorts open and where both edges still show cloth. Fails with no hem in the drawing. */
static bool drawing_hem(const drawing_t *d, double *hem, char error[CHARACTER_ERROR]) {
	const double *lv = d->spec->levels;
	const double start = lv[LEVEL_FORK] + 20, stop = lv[LEVEL_KNEE] + .4 * (lv[LEVEL_SHOE] - lv[LEVEL_KNEE]);
	const double len = ceil(stop - start);
	if (!(len > 12)) return character_fail(error, "The shorts have no hem in the drawing");
	const int n = (int)len;
	double *rows = malloc(sizeof *rows * n), *inner = malloc(sizeof *inner * n), *outer = malloc(sizeof *outer * n);
	if (!rows || !inner || !outer) {
		free(rows); free(inner); free(outer);
		return character_fail(error, "The sheet does not fit in memory");
	}
	for (int i = 0; i < n; i++) {
		rows[i] = drawing_arange(start, 1, i);
		drawing_leg(d, drawing_height(d, rows[i]), &inner[i], &outer[i]);
	}
	int inside = 0, outside = 0;
	double rise_best = 0, fall_best = 0;
	for (int j = 0; j + 12 < n; j++) {
		const double rise = inner[j + 12] - inner[j], fall = outer[j] - outer[j + 12];
		if (j == 0 || rise > rise_best) {
			rise_best = rise;
			inside = j;
		}
		if (j == 0 || fall > fall_best) {
			fall_best = fall;
			outside = j;
		}
	}
	hem[0] = drawing_height(d, (rows[inside] + rows[outside]) / 2 + 6);
	hem[1] = drawing_height(d, rows[inside < outside ? inside : outside]);
	free(rows); free(inner); free(outer);
	return true;
}

/* Reads the sheet and specification into `d`. Returns false and leaves `d` empty when something is missing. */
static bool drawing_build(drawing_t *d, const sheet_t *sheet, const spec_t *spec, char error[CHARACTER_ERROR]) {
	const int H = sheet->height;
	if (H <= 2 * DRAWING_READ_REACH) return character_fail(error, "The drawing is too small");
	d->sheet = sheet;
	d->spec = spec;
	d->stature = spec->height;
	for (int v = 0; v < VIEWS; v++) {
		const int span = sheet->body[v].bottom - sheet->body[v].top;
		if (span <= 0) return character_fail(error, "A figure in the sheet has no height");
		d->scale[v] = d->stature / span;
		d->floor[v] = sheet->body[v].bottom;
	}
	d->spread_arms = fabs(spec->arm[ARM_WRIST][0] - spec->arm[ARM_SHOULDER][0]) > (spec->arm[ARM_WRIST][1] - spec->arm[ARM_SHOULDER][1]) / 2;
	d->left = malloc(sizeof *d->left * H);
	d->right = malloc(sizeof *d->right * H);
	if (!d->left || !d->right) return character_fail(error, "The sheet does not fit in memory");
	sheet_edges(sheet, spec->axes[VIEW_SIDE], 128, d->left, d->right);
	for (int v = 0; v < 2; v++)
		for (int side = 0; side < 2; side++) {
			double *edge = d->trunk[v][side] = malloc(sizeof *edge * H);
			if (!edge) return character_fail(error, "The sheet does not fit in memory");
			sheet_span(sheet, spec->axes[DRAWING_ACROSS[v]], DRAWING_TRUNK_REACH, side ? 1 : -1, edge);
		}
	int lo, hi;
	drawing_shoe_rows(d, &lo, &hi);
	if (hi <= lo) return character_fail(error, "The drawing shows no shoe in profile");
	double low = d->left[lo], high = d->right[lo];
	for (int y = lo; y < hi; y++) {
		if (d->left[y] < low) low = d->left[y];
		if (d->right[y] > high) high = d->right[y];
	}
	d->shoe_middle = (low + high) / 2;

	double value[MEASURES];
	if (!drawing_shoulders(d, &d->shoulder_row, &value[MEASURE_SHOULDERS], error)) return false;
	if (!drawing_neck(d, &d->neck_row, &value[MEASURE_NECK], error)) return false;
	if (!drawing_head(d, &value[MEASURE_HEAD], error)) return false;
	for (int g = 0; g < GIRTHS; g++) value[DRAWING_GIRTH_MEASURE[g]] = 2 * drawing_girth(d, DRAWING_GIRTH_SHARE[g] * d->stature) / d->scale[VIEW_FRONT];
	if (!drawing_tip_drawn(d, error)) return false;
	value[MEASURE_ARMS] = drawing_arms_drawn(d);
	if (!drawing_legs(d, &value[MEASURE_LEGS], error)) return false;
	if (!drawing_feet(d, &value[MEASURE_FEET], error)) return false;
	for (int m = 0; m < MEASURES; m++) d->read[m] = drawing_round1(value[m]);

	for (int m = 0; m < MEASURES; m++) d->pixels[m] = isnan(spec->stated[m]) ? d->read[m] : spec->stated[m];
	const double axis = spec->axes[VIEW_FRONT];
	if (!isnan(spec->front[FRONT_NECK][0])) {
		d->pixels[MEASURE_NECK] = 2 * fabs(spec->front[FRONT_NECK][0] - axis);
		d->neck_row = spec->front[FRONT_NECK][1];
	}
	for (int g = 0; g < GIRTHS; g++)
		if (!isnan(spec->front[DRAWING_GIRTH_FRONT[g]][0])) d->pixels[DRAWING_GIRTH_MEASURE[g]] = 2 * fabs(spec->front[DRAWING_GIRTH_FRONT[g]][0] - axis);
	if (spec->shorts) {
		if (!drawing_hem(d, d->hem, error)) return false;
	} else {
		d->hem[0] = d->hem[1] = NAN;
	}
	return true;
}

/* Everything that is used as a row or a column is stated, and lies on the drawing or near it. */
static bool drawing_complete(const spec_t *spec, const sheet_t *sheet) {
	const double far = sheet->width + sheet->height;
	const struct { const double *values; int count; } groups[] = {
		{spec->axes, VIEWS}, {spec->levels, LEVELS}, {&spec->half_chest, 1}, {&spec->half_hem, 1}, {&spec->half_widest, 1},
		{&spec->arm[0][0], ARM_STATIONS * 3}, {&spec->side_arm[0][0], ARM_STATIONS * 3}, {&spec->chin_front, 1}, {&spec->chin_side, 1},
	};
	for (size_t g = 0; g < sizeof groups / sizeof *groups; g++)
		for (int i = 0; i < groups[g].count; i++)
			if (!(fabs(groups[g].values[i]) <= far)) return false; /* NAN too */
	return true;
}

static bool drawing_take(drawing_t *drawing, const sheet_t *sheet, const spec_t *spec, char error[CHARACTER_ERROR]) {
	memset(drawing, 0, sizeof *drawing);
	if (!(isfinite(spec->height) && spec->height > 0)) return character_fail(error, "The specification states no positive height");
	if (!drawing_complete(spec, sheet)) return character_fail(error, "An axis, a level, a half width, an arm or a chin is missing or lies far outside the drawing");
	if (!drawing_build(drawing, sheet, spec, error)) {
		drawing_free(drawing);
		return false;
	}
	return true;
}

static void drawing_free(drawing_t *drawing) {
	free(drawing->left);
	free(drawing->right);
	for (int i = 0; i < 4; i++) free(drawing->trunk[i / 2][i % 2]);
	memset(drawing, 0, sizeof *drawing);
}

static double drawing_metres(const drawing_t *drawing, measure_t measure) {
	return drawing->pixels[measure] * drawing->scale[VIEW_FRONT];
}

static double drawing_row(const drawing_t *drawing, view_t view, double height) {
	return drawing->floor[view] - height / drawing->scale[view];
}

static double drawing_height(const drawing_t *drawing, double row) {
	return (drawing->floor[VIEW_FRONT] - row) * drawing->scale[VIEW_FRONT];
}

static double drawing_girth_read(const void *context, double height) {
	return drawing_girth(context, height);
}

static double drawing_girth(const drawing_t *drawing, double height) {
	const int n = drawing->sheet->height;
	const double limit = DRAWING_FUSED * drawing->spec->half_widest;
	double out[4];
	int count = 0;
	for (int v = 0; v < 2; v++) {
		const view_t view = DRAWING_ACROSS[v];
		const double axis = drawing->spec->axes[view], row = drawing_row(drawing, view, height);
		for (int side = 0; side < 2; side++) {
			const double half = fabs(drawing_read_edge(drawing->trunk[v][side], n, row) - axis);
			if (half < limit) out[count++] = half * drawing->scale[view];
		}
	}
	return count ? drawing_mean(out, count) : drawing->spec->half_chest * drawing->scale[VIEW_FRONT];
}

/* Half width of `height` by `read`, led through the stated widths. `more` gives further (height, factor) pairs. */
static double drawing_widen(const drawing_t *drawing, double height, double (*read)(const void *context, double height), const void *context,
                            const double (*more)[2], int nmore) {
	drawing_knot_t knots[DRAWING_KNOTS];
	int n = 0;
	for (int k = 0; k < nmore; k++) knots[n++] = (drawing_knot_t){more[k][0], more[k][1]};
	const double axis = drawing->spec->axes[VIEW_FRONT], scale = drawing->scale[VIEW_FRONT];
	for (int key = 0; key < 1 + GIRTHS; key++) {
		const int point = key == 0 ? FRONT_ARMPIT : DRAWING_GIRTH_FRONT[key - 1];
		const double *place = drawing->spec->front[point];
		if (!isnan(place[0])) {
			const double level = (drawing->floor[VIEW_FRONT] - place[1]) * scale;
			const double want = fabs(place[0] - axis) * scale;
			knots[n++] = (drawing_knot_t){level, want / read(context, level)};
		} else if (key > 0) {
			knots[n++] = (drawing_knot_t){DRAWING_GIRTH_SHARE[key - 1] * drawing->stature, 1.};
		}
	}
	return read(context, height) * drawing_interp_knots(knots, n, height);
}

static double drawing_trunk(const drawing_t *drawing, double height) {
	static const double more[1][2] = {{0., 1.}};
	return drawing_widen(drawing, height, drawing_girth_read, drawing, more, 1);
}

/* Inner and outer edge of one leg, measured from the body axis, in metres. */
static void drawing_leg(const drawing_t *drawing, double height, double *inner, double *outer) {
	const int H = drawing->sheet->height;
	double in_v[4], out_v[4];
	int count = 0;
	for (int v = 0; v < 2; v++) {
		const view_t view = DRAWING_ACROSS[v];
		const double axis = drawing->spec->axes[view], scale = drawing->scale[view];
		const double row = nearbyint(drawing_row(drawing, view, height));
		const double offset = .56 * drawing->spec->half_hem;
		const int lo = drawing_clamp(row - 4, 0, H), hi = drawing_clamp(row + 5, 0, H);
		for (int way = -1; way <= 1; way += 2) {
			double near[9], far[9];
			int k = 0;
			for (int y = lo; y < hi; y++) drawing_run(drawing, y, axis, way, offset, &near[k], &far[k]), k++;
			in_v[count] = drawing_median(near, k) * scale;
			out_v[count] = drawing_median(far, k) * scale;
			count++;
		}
	}
	*inner = drawing_mean(in_v, count);
	*outer = drawing_median(out_v, count);
}

/* Back and front edge as drawn, in metres. The drawing faces left. */
static void drawing_profile_drawn(const drawing_t *drawing, double height, double *back, double *front) {
	const int H = drawing->sheet->height;
	const double row = drawing_row(drawing, VIEW_SIDE, height), minus = -drawing->scale[VIEW_SIDE];
	*back = (drawing_read_edge(drawing->right, H, row) - drawing->shoe_middle) * minus;
	*front = (drawing_read_edge(drawing->left, H, row) - drawing->shoe_middle) * minus;
}

/* Back and front edge led through the stated points of the profile. */
static void drawing_profile(const drawing_t *drawing, double height, double *back, double *front) {
	double found[2];
	drawing_profile_drawn(drawing, height, &found[0], &found[1]);
	if (!drawing_has_side(drawing)) {
		*back = found[0];
		*front = found[1];
		return;
	}
	const spec_t *sp = drawing->spec;
	double out[2];
	for (int k = 0; k < 2; k++) {
		drawing_knot_t knots[DRAWING_KNOTS];
		int n = 0;
		for (int c = 0; c < 2; c++) knots[n++] = (drawing_knot_t){DRAWING_CALM[c] * drawing->stature, 0.};
		for (int g = 0; g < GIRTHS; g++) {
			const int index = 2 * g + (1 - k);
			const double *place = sp->side[index];
			double level = DRAWING_GIRTH_SHARE[g] * drawing->stature, change = 0;
			if (!isnan(place[0])) {
				level = (drawing->floor[VIEW_SIDE] - place[1]) * drawing->scale[VIEW_SIDE];
				double drawn[2];
				drawing_profile_drawn(drawing, level, &drawn[0], &drawn[1]);
				change = drawing_ahead(drawing, place[0]) - drawn[k];
			}
			knots[n++] = (drawing_knot_t){level, change};
		}
		out[k] = found[k] + drawing_interp_knots(knots, n, height);
	}
	*back = out[0];
	*front = out[1];
}

/* Distance of a column of the profile in front of the middle of the shoe, in metres. */
static double drawing_ahead(const drawing_t *drawing, double column) {
	return (drawing->shoe_middle - column) * drawing->scale[VIEW_SIDE];
}

static void drawing_fingertip(const drawing_t *drawing, double *away, double *height) {
	*away = drawing->tip[0] + drawing_broader(drawing);
	*height = drawing->tip[1] - (drawing->pixels[MEASURE_ARMS] - drawing->read[MEASURE_ARMS]) * drawing->scale[VIEW_FRONT];
}

/* Girth of the drawn arm at station t, in metres. 0 is the shoulder, 2 the elbow, 3 the wrist. */
static double drawing_limb(const drawing_t *drawing, double station) {
	const spec_t *sp = drawing->spec;
	const double ts[3] = {0, 2, 3}, ly[3] = {sp->arm[ARM_SHOULDER][1], sp->arm[ARM_ELBOW][1], sp->arm[ARM_WRIST][1]};
	double ay[4], ax[4], ah[4], sy[4], sh[4];
	for (int s = 0; s < ARM_STATIONS; s++) {
		ay[s] = sp->arm[s][1];
		ax[s] = sp->arm[s][0];
		ah[s] = sp->arm[s][2];
		sy[s] = sp->side_arm[s][1];
		sh[s] = sp->side_arm[s][2];
	}
	const double y = drawing_interp(station, ts, ly, 3);
	if (drawing->spread_arms)
		return drawing_interp(y, ay, ah, 4) * drawing->scale[VIEW_FRONT] + drawing_interp(y, sy, sh, 4) * drawing->scale[VIEW_SIDE];
	const double x = drawing_interp(y, ay, ax, 4);
	const double depth = 2 * drawing_interp(y, sy, sh, 4);
	const int n = drawing->sheet->height;
	double *span = malloc(sizeof *span * n);
	if (!span) return NAN;
	sheet_span(drawing->sheet, x, DRAWING_ARM_REACH, 1, span);
	double width = drawing_read_edge(span, n, y);
	sheet_span(drawing->sheet, x, DRAWING_ARM_REACH, -1, span);
	width -= drawing_read_edge(span, n, y);
	free(span);
	return (width > 1.45 * depth ? depth : (width + depth) / 2) * drawing->scale[VIEW_FRONT];
}

/* Fraction of the upper arm where the measured sleeve station lies. */
static double drawing_sleeve_end(const drawing_t *drawing) {
	const double (*arm)[3] = drawing->spec->arm;
	const double a = sqrt(pow(arm[ARM_SLEEVE][0] - arm[ARM_SHOULDER][0], 2) + pow(arm[ARM_SLEEVE][1] - arm[ARM_SHOULDER][1], 2));
	const double b = sqrt(pow(arm[ARM_ELBOW][0] - arm[ARM_SLEEVE][0], 2) + pow(arm[ARM_ELBOW][1] - arm[ARM_SLEEVE][1], 2));
	return a / (a + b);
}

/* Distance of the tip of the nose in front of the middle of the shoes, in metres. */
static double drawing_nose(const drawing_t *drawing) {
	const double start = DRAWING_HEAD_BAND_LOW, step = DRAWING_HEAD_BAND_STEP;
	const int n = (int)ceil((DRAWING_HEAD_BAND_HIGH - start) / step);
	double best = NAN;
	for (int i = 0; i < n; i++) {
		double back, front;
		drawing_profile(drawing, drawing->stature * drawing_arange(start, step, i), &back, &front);
		if (i == 0 || front > best) best = front;
	}
	return best;
}

static double drawing_stance(const drawing_t *drawing) {
	double inner, outer;
	drawing_leg(drawing, .4 * drawing_height(drawing, drawing->spec->levels[LEVEL_SHOE]), &inner, &outer);
	return (inner + outer) / 2;
}

/* Distance of the middle of the drawn arm from the body axis at `height`, in metres. */
static double drawing_reach(const drawing_t *drawing, double height) {
	const spec_t *sp = drawing->spec;
	const double broader = drawing_broader(drawing), axis = sp->axes[VIEW_FRONT], scale = drawing->scale[VIEW_FRONT];
	double tip, low;
	drawing_fingertip(drawing, &tip, &low);
	double xs[ARM_STATIONS + 1], ys[ARM_STATIONS + 1];
	for (int s = 0; s < ARM_STATIONS; s++) {
		xs[s] = -drawing_height(drawing, sp->arm[s][1]);
		ys[s] = fabs(sp->arm[s][0] - axis) * scale + broader;
	}
	xs[ARM_STATIONS] = -low;
	ys[ARM_STATIONS] = tip;
	return drawing_interp(-height, xs, ys, ARM_STATIONS + 1);
}

/* Height of the fork above the floor, in metres. */
static double drawing_fork(const drawing_t *drawing) {
	return drawing_metres(drawing, MEASURE_LEGS) + (drawing->spec->shorts ? DRAWING_SAG : 0.);
}

/* Length of a shoe in profile and its width from the front, in metres. */
static void drawing_shoe(const drawing_t *drawing, double *length, double *width) {
	double inner, outer;
	drawing_leg(drawing, .4 * drawing_height(drawing, drawing->spec->levels[LEVEL_SHOE]), &inner, &outer);
	*length = drawing_metres(drawing, MEASURE_FEET);
	*width = outer - inner;
}

static void drawing_bar(bar_t *bars, int *n, view_t view, measure_t measure, double x0, double y0, double x1, double y1) {
	bars[*n] = (bar_t){view, measure, {x0, y0}, {x1, y1}};
	(*n)++;
}

/* Where each measurement lies on the sheet: a view, a measure and two ends. */
static int drawing_bars(const drawing_t *drawing, bar_t bars[DRAWING_BARS]) {
	const spec_t *sp = drawing->spec;
	const sheet_t *s = drawing->sheet;
	const double axis = sp->axes[VIEW_FRONT], scale = drawing->scale[VIEW_FRONT];
	const double *size = drawing->pixels;
	int n = 0;
	drawing_bar(bars, &n, VIEW_FRONT, MEASURE_NECK, axis - size[MEASURE_NECK] / 2, drawing->neck_row, axis + size[MEASURE_NECK] / 2, drawing->neck_row);
	drawing_bar(bars, &n, VIEW_FRONT, MEASURE_SHOULDERS, axis - size[MEASURE_SHOULDERS] / 2, drawing->shoulder_row, axis + size[MEASURE_SHOULDERS] / 2,
	            drawing->shoulder_row);
	for (int g = 0; g < GIRTHS; g++) {
		const double *place = sp->front[DRAWING_GIRTH_FRONT[g]];
		const double level = isnan(place[0]) ? DRAWING_GIRTH_SHARE[g] * drawing->stature : (drawing->floor[VIEW_FRONT] - place[1]) * scale;
		const double y = drawing_row(drawing, VIEW_FRONT, level);
		const int m = DRAWING_GIRTH_MEASURE[g];
		drawing_bar(bars, &n, VIEW_FRONT, (measure_t)m, axis - size[m] / 2, y, axis + size[m] / 2, y);
	}
	const box_t body = s->body[VIEW_FRONT];
	drawing_bar(bars, &n, VIEW_FRONT, MEASURE_HEAD, body.right - 14, body.top, body.right - 14, body.top + size[MEASURE_HEAD]);
	if (drawing->spread_arms) {
		double away, low;
		drawing_fingertip(drawing, &away, &low);
		const double path[4][2] = {
		    {sp->arm[ARM_SHOULDER][0], sp->arm[ARM_SHOULDER][1]},
		    {sp->arm[ARM_ELBOW][0], sp->arm[ARM_ELBOW][1]},
		    {sp->arm[ARM_WRIST][0], sp->arm[ARM_WRIST][1]},
		    {axis - away / scale, drawing_row(drawing, VIEW_FRONT, low)},
		};
		for (int i = 0; i < 3; i++)
			drawing_bar(bars, &n, VIEW_FRONT, MEASURE_ARMS, path[i][0], path[i][1], path[i + 1][0], path[i + 1][1]);
	} else {
		const double x = body.left + 4;
		drawing_bar(bars, &n, VIEW_FRONT, MEASURE_ARMS, x, drawing->shoulder_row, x, drawing->shoulder_row + size[MEASURE_ARMS]);
	}
	const double floor = body.bottom;
	drawing_bar(bars, &n, VIEW_FRONT, MEASURE_LEGS, axis, floor - size[MEASURE_LEGS], axis, floor);
	int lo, hi;
	drawing_foot_rows(drawing, &lo, &hi);
	double toe = NAN;
	if (hi > lo) {
		toe = drawing->left[lo];
		for (int y = lo; y < hi; y++)
			if (drawing->left[y] < toe) toe = drawing->left[y];
		toe -= 2;
	}
	const double y = drawing->floor[VIEW_SIDE] - 3;
	drawing_bar(bars, &n, VIEW_SIDE, MEASURE_FEET, toe, y, toe + size[MEASURE_FEET] * scale / drawing->scale[VIEW_SIDE], y);
	return n;
}

#endif
