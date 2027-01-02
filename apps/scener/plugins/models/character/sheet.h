/* Reads a turnaround sheet: paper is found by filling inwards from the border, then three body boxes stand above three head boxes.
 * jpeg.h supplies jpeg_read and must be included before this file. */
#include "character.h"

enum {
	PAPER_LIGHT = 236,         /* darkest channel of paper, with its soft antialiasing */
	PAPER_PURE = 252,          /* paper enclosed by limbs or curls, painted exactly white */
	PAPER_ENCLOSED_STEPS = 2,
	ROW_FIGURE_MIN = 8,        /* a row is a band of figure when it holds more than this */
	ROW_GAP = 3,
	COLUMN_FIGURE_MIN = 3,
	COLUMN_GAP = 12,
	BODY_FIGURE_MIN = 4,
	FIGURE_ROWS = 2,
};

static const char ROWS_ERROR[] = "The sheet needs three standing figures above three heads, with paper between the rows";
static const char COLUMNS_ERROR[] = "Each row needs front, left-facing profile and back views, with paper between them";

/* Marks q and queues it, once. Each pixel enters the stack at most once, so the stack never overflows. */
static void sheet_visit(size_t q, const uint8_t *light, int threshold, uint8_t *mark, size_t *stack, size_t *top) {
	if (!mark[q] && light[q] >= threshold) {
		mark[q] = 1;
		stack[(*top)++] = q;
	}
}

/* Marks every pixel 4-connected through light >= threshold to a seed, skipping what is already marked.
 * A NULL seed means the border. */
static void sheet_fill(const uint8_t *seed, const uint8_t *light, int threshold, uint8_t *mark, size_t *stack, int w, int h) {
	size_t top = 0, n = (size_t)w * h;
	for (size_t p = 0; p < n; p++) {
		int x = (int)(p % w), y = (int)(p / w);
		bool seeded = seed ? seed[p] : (x == 0 || y == 0 || x == w - 1 || y == h - 1);
		if (seeded) sheet_visit(p, light, threshold, mark, stack, &top);
	}
	while (top) {
		size_t p = stack[--top];
		int x = (int)(p % w), y = (int)(p / w);
		if (x > 0) sheet_visit(p - 1, light, threshold, mark, stack, &top);
		if (x < w - 1) sheet_visit(p + 1, light, threshold, mark, stack, &top);
		if (y > 0) sheet_visit(p - w, light, threshold, mark, stack, &top);
		if (y < h - 1) sheet_visit(p + w, light, threshold, mark, stack, &top);
	}
}

/* Each step keeps a pixel only if every neighbour inside the picture is set; the picture edge does not erode. */
static void sheet_erode(uint8_t *mask, uint8_t *scratch, int w, int h, int steps) {
	size_t n = (size_t)w * h;
	for (int step = 0; step < steps; step++) {
		for (int y = 0; y < h; y++) {
			for (int x = 0; x < w; x++) {
				size_t p = (size_t)y * w + x;
				scratch[p] = mask[p] && (y == 0 || mask[p - w]) && (y == h - 1 || mask[p + w]) && (x == 0 || mask[p - 1]) && (x == w - 1 || mask[p + 1]);
			}
		}
		memcpy(mask, scratch, n);
	}
}

static int mask_runs(const uint8_t *mask, int count, int stride, int gap, run_t *runs, int max) {
	int found = 0, last_to = 0;
	for (int i = 0; i < count;) {
		if (!mask[(size_t)i * stride]) {
			i++;
			continue;
		}
		int from = i;
		while (i < count && mask[(size_t)i * stride]) i++;
		if (found && from - last_to <= gap) {
			if (found <= max) runs[found - 1].to = i;
		} else {
			if (found < max) runs[found] = (run_t){from, i};
			found++;
		}
		last_to = i;
	}
	return found;
}

/* Longest first, ties in position order, as Python's stable sort leaves them. */
static int by_length(const void *a, const void *b) {
	const run_t *p = a, *q = b;
	int longer = (q->to - q->from) - (p->to - p->from);
	return longer ? longer : p->from - q->from;
}

static int by_position(const void *a, const void *b) {
	const run_t *p = a, *q = b;
	return p->from - q->from;
}

/* Slice bounds with NumPy's rules: negative indices count from the end, and both clamp to the length. */
static void sheet_bounds(int start, int stop, int n, int *lo, int *hi) {
	if (start < 0) start += n;
	if (stop < 0) stop += n;
	start = start < 0 ? 0 : start > n ? n : start;
	stop = stop < 0 ? 0 : stop > n ? n : stop;
	*lo = start;
	*hi = stop < start ? start : stop;
}

/* Picks the two or three longest runs, then keeps them in position order. Fails when there are too few. */
static bool sheet_pick(run_t *runs, int found, int need, char error[CHARACTER_ERROR], const char *message) {
	if (found < need) return character_fail(error, message);
	qsort(runs, found, sizeof *runs, by_length);
	qsort(runs, need, sizeof *runs, by_position);
	return true;
}

static bool sheet_isolate(sheet_t *sheet, char error[CHARACTER_ERROR]) {
	const int w = sheet->width, h = sheet->height, span = w > h ? w : h, cap = span / 2 + 2;
	const uint8_t *figure = sheet->figure;
	run_t *runs = malloc(sizeof *runs * cap), band[FIGURE_ROWS];
	uint8_t *mask = malloc(span);
	int *sums = malloc(sizeof *sums * w);
	box_t found[FIGURE_ROWS][VIEWS];
	bool ok = false;
	if (!runs || !mask || !sums) {
		character_fail(error, "The sheet does not fit in memory");
		goto done;
	}
	for (int y = 0; y < h; y++) {
		int count = 0;
		for (int x = 0; x < w; x++) count += figure[(size_t)y * w + x];
		mask[y] = count > ROW_FIGURE_MIN;
	}
	int rows = mask_runs(mask, h, 1, ROW_GAP, runs, cap);
	if (!sheet_pick(runs, rows, FIGURE_ROWS, error, ROWS_ERROR)) goto done;
	for (int r = 0; r < FIGURE_ROWS; r++) band[r] = runs[r];
	for (int r = 0; r < FIGURE_ROWS; r++) {
		int top = band[r].from, bottom = band[r].to;
		for (int x = 0; x < w; x++) sums[x] = 0;
		for (int y = top; y < bottom; y++)
			for (int x = 0; x < w; x++) sums[x] += figure[(size_t)y * w + x];
		for (int x = 0; x < w; x++) mask[x] = sums[x] > COLUMN_FIGURE_MIN;
		int columns = mask_runs(mask, w, 1, COLUMN_GAP, runs, cap);
		if (!sheet_pick(runs, columns, VIEWS, error, COLUMNS_ERROR)) goto done;
		for (int v = 0; v < VIEWS; v++) {
			int left = runs[v].from, right = runs[v].to, first = -1, last = -1;
			for (int y = top; y < bottom; y++) {
				int count = 0;
				for (int x = left; x < right; x++) count += figure[(size_t)y * w + x];
				if (count > BODY_FIGURE_MIN) {
					if (first < 0) first = y;
					last = y;
				}
			}
			if (first < 0) {
				character_fail(error, COLUMNS_ERROR);
				goto done;
			}
			found[r][v] = (box_t){left, first, right, last + 1};
		}
	}
	for (int v = 0; v < VIEWS; v++) {
		sheet->body[v] = found[0][v];
		sheet->heads[v] = found[1][v];
	}
	ok = true;
done:
	free(runs);
	free(mask);
	free(sums);
	return ok;
}

static void sheet_free(sheet_t *sheet) {
	free(sheet->rgb);
	free(sheet->figure);
	memset(sheet, 0, sizeof *sheet);
}

static bool sheet_read(sheet_t *sheet, const char *path, char error[CHARACTER_ERROR]) {
	memset(sheet, 0, sizeof *sheet);
	int w = 0, h = 0;
	uint8_t *rgb = jpeg_read(path, &w, &h, error);
	if (!rgb) return false;
	sheet->rgb = rgb;
	sheet->width = w;
	sheet->height = h;
	size_t n = (size_t)w * h;
	uint8_t *light = malloc(n), *paper = calloc(n, 1), *enclosed = malloc(n), *scratch = malloc(n);
	size_t *stack = malloc(sizeof *stack * n);
	if (!light || !paper || !enclosed || !scratch || !stack) {
		free(light); free(paper); free(enclosed); free(scratch); free(stack);
		sheet_free(sheet);
		return character_fail(error, "The sheet does not fit in memory");
	}
	for (size_t p = 0; p < n; p++) {
		const uint8_t *pixel = rgb + 3 * p;
		int m = pixel[0];
		if (pixel[1] < m) m = pixel[1];
		if (pixel[2] < m) m = pixel[2];
		light[p] = (uint8_t)m;
	}
	sheet_fill(NULL, light, PAPER_LIGHT, paper, stack, w, h);
	for (size_t p = 0; p < n; p++) enclosed[p] = light[p] >= PAPER_PURE && !paper[p];
	sheet_erode(enclosed, scratch, w, h, PAPER_ENCLOSED_STEPS);
	sheet_fill(enclosed, light, PAPER_LIGHT, paper, stack, w, h);
	for (size_t p = 0; p < n; p++) paper[p] = !paper[p];
	sheet->figure = paper;
	free(light); free(enclosed); free(scratch); free(stack);
	if (!sheet_isolate(sheet, error)) {
		sheet_free(sheet);
		return false;
	}
	return true;
}

/* Per row, the figure's edges around a column, narrowed by 2 pixels. A row without figure gives the column itself. */
static void sheet_edges(const sheet_t *sheet, double centre, double reach, double *left, double *right) {
	const int w = sheet->width, h = sheet->height;
	const int c = (int)nearbyint(centre), r = (int)nearbyint(reach);
	const int lo = c - r < 0 ? 0 : c - r;
	int from, to;
	sheet_bounds(lo, c + r, w, &from, &to);
	for (int y = 0; y < h; y++) {
		const uint8_t *row = sheet->figure + (size_t)y * w;
		int first = -1, last = -1;
		for (int x = from; x < to; x++) {
			if (!row[x]) continue;
			if (first < 0) first = x;
			last = x;
		}
		left[y] = (first < 0 ? c : first) + 2.;
		right[y] = (first < 0 ? c : last + 1) - 2.;
	}
}

/* Per row, how far the connected figure run through `column` reaches towards `step`, less 2 pixels. */
static void sheet_span(const sheet_t *sheet, double column, double reach, int step, double *out) {
	const int w = sheet->width, h = sheet->height;
	const int c = (int)nearbyint(column), r = (int)nearbyint(reach);
	int from, to;
	if (step > 0) sheet_bounds(c, c + r, w, &from, &to);
	else sheet_bounds(c - r < 0 ? 0 : c - r, c + 1, w, &from, &to);
	const int width = to - from;
	for (int y = 0; y < h; y++) {
		const uint8_t *row = sheet->figure + (size_t)y * w;
		int length = 0;
		while (length < width && row[step > 0 ? from + length : to - 1 - length]) length++;
		out[y] = c + step * fmax(length - 2., 0.);
	}
}

/* Per column, the top of the figure above `row`, or `row` itself where no figure lies above the paper gap. */
static void sheet_ridge(const sheet_t *sheet, int row, int *out) {
	const int w = sheet->width, h = sheet->height;
	int from, to;
	sheet_bounds(0, row, h, &from, &to);
	for (int x = 0; x < w; x++) {
		out[x] = row;
		bool seen = false;
		for (int k = 0; k < to; k++) {
			uint8_t f = sheet->figure[(size_t)(to - 1 - k) * w + x];
			if (!f && seen) {
				out[x] = row - k;
				break;
			}
			if (f) seen = true;
		}
	}
}
