#ifndef OUTLINE_H
#define OUTLINE_H
/* The drawn half of silhouettes._View.row: what the drawing shows at one height, and the axis it is measured from.
 * Lengths are in sheet pixels. Needs sheet.h (mask_runs) before it. */
#include "character.h"

enum {
	OUTLINE_MARGIN = 24,       /* crop margin around a figure box */
	OUTLINE_MIN_RUN = 2,       /* runs of this many pixels or fewer are dropped */
	OUTLINE_NEAR = 4,          /* two trunk runs this close to the axis are the legs */
	OUTLINE_ARM_MIN = 14,      /* narrowest arm half width, in pixels */
};
static const double OUTLINE_ANKLE_FROM = .04, OUTLINE_ANKLE_TO = .12, OUTLINE_ANKLE_STEP = .005;

/* The figure's box with its margin, in the crop that Python works in. Rows and columns are crop-local. */
typedef struct {
	const sheet_t *sheet;
	int x0, y0, cols, floor, tall, top, left, right, cap;
} outline_crop_t;

static void outline_crop(const drawing_t *drawing, view_t view, outline_crop_t *c) {
	const box_t *box = &drawing->sheet->body[view];
	int right = box->right + OUTLINE_MARGIN;
	c->sheet = drawing->sheet;
	c->x0 = box->left - OUTLINE_MARGIN > 0 ? box->left - OUTLINE_MARGIN : 0;
	c->y0 = box->top - OUTLINE_MARGIN > 0 ? box->top - OUTLINE_MARGIN : 0;
	c->floor = box->bottom - c->y0;
	c->tall = box->bottom - box->top;
	c->top = box->top;
	c->left = box->left;
	c->right = box->right;
	c->cols = (right < drawing->sheet->width ? right : drawing->sheet->width) - c->x0;
	c->cap = c->cols / 2 + 2; /* maximal runs in a row never exceed this */
}

/* The crop row of a share of the height, truncated as Python's int(). */
static int outline_height_row(const outline_crop_t *c, double share) { return (int)(c->floor - share * c->tall); }

/* Runs of figure in a crop row, clipped to the box and longer than OUTLINE_MIN_RUN. A row outside the box is empty. */
static int outline_runs(const outline_crop_t *c, int row, run_t *runs) {
	if (row < c->top - c->y0 || row >= c->floor) return 0;
	const int lo = c->left - c->x0, hi = c->right - c->x0;
	const uint8_t *pixels = c->sheet->figure + (size_t)(c->y0 + row) * c->sheet->width + c->x0;
	int count = mask_runs(pixels, c->cols, 1, 0, runs, c->cap), found = 0;
	for (int i = 0; i < count && i < c->cap; i++) {
		int from = runs[i].from > lo ? runs[i].from : lo;
		int to = runs[i].to < hi ? runs[i].to : hi;
		if (to - from > OUTLINE_MIN_RUN) runs[found++] = (run_t){from, to};
	}
	return found;
}

/* Middle of the narrowest row around the ankle, in the crop. The first of equal rows wins, as Python's min does. */
static bool outline_ankle(const outline_crop_t *c, run_t *runs, double *middle) {
	const int steps = (int)ceil((OUTLINE_ANKLE_TO - OUTLINE_ANKLE_FROM) / OUTLINE_ANKLE_STEP);
	bool found = false;
	int best = 0;
	for (int i = 0; i < steps; i++) {
		double share = OUTLINE_ANKLE_FROM + i * OUTLINE_ANKLE_STEP;
		int n = outline_runs(c, outline_height_row(c, share), runs);
		if (!n) continue;
		int width = runs[n - 1].to - runs[0].from;
		if (!found || width < best) {
			found = true;
			best = width;
			*middle = (runs[0].from + runs[n - 1].to) / 2.0;
		}
	}
	return found;
}

static bool outline_axis(const drawing_t *drawing, view_t view, double *axis, char error[CHARACTER_ERROR]) {
	if (view == VIEW_SIDE) {
		outline_crop_t c;
		outline_crop(drawing, view, &c);
		run_t *runs = malloc(sizeof *runs * c.cap);
		if (!runs) return character_fail(error, "The sheet does not fit in memory");
		bool ok = outline_ankle(&c, runs, axis);
		free(runs);
		if (!ok) return character_fail(error, "The profile has no row around the ankle to take its axis from");
		*axis += c.x0;
	} else {
		*axis = drawing->spec->axes[view];
	}
	if (!isfinite(*axis)) return character_fail(error, "The body axis is not a finite column");
	return true;
}

/* Linear interpolation over the arm stations, which run down the sheet. */
static double outline_station(double y, const double *rows, const double *values) {
	for (int s = 0; s + 1 < ARM_STATIONS; s++) {
		if (y <= rows[s + 1]) {
			double span = rows[s + 1] - rows[s];
			return span ? values[s] + (y - rows[s]) / span * (values[s + 1] - values[s]) : values[s + 1];
		}
	}
	return values[ARM_STATIONS - 1];
}

/* Distance of the drawn front-view arm from the axis, and its half width, at a sheet row. False outside the arm. */
static bool outline_arm_at(const spec_t *spec, int y, double *distance, double *half) {
	const int last = ARM_STATIONS - 1;
	double x[ARM_STATIONS], rows[ARM_STATIONS], widths[ARM_STATIONS];
	for (int s = 0; s < ARM_STATIONS; s++) {
		x[s] = spec->arm[s][0];
		rows[s] = spec->arm[s][1];
		widths[s] = spec->arm[s][2];
	}
	double hand = spec->side_hand[1], radius = spec->side_hand[2];
	/* A hand foreshortened in profile ends higher than its front projection. */
	if (fabs(x[last] - x[0]) > (rows[last] - rows[0]) / 2) hand = rows[last] + fabs(rows[last] - rows[last - 1]);
	if (!(rows[0] <= y && y <= hand + 3 * radius)) return false;
	double centre, size;
	if (y > rows[last]) { /* the hand continues the line of the forearm */
		centre = x[last] + (x[last] - x[1]) / (rows[last] - rows[1]) * (y - rows[last]);
		size = radius;
	} else {
		centre = outline_station(y, rows, x);
		size = outline_station(y, rows, widths);
	}
	*distance = spec->axes[VIEW_FRONT] - centre;
	*half = OUTLINE_ARM_MIN > size ? OUTLINE_ARM_MIN : size;
	return true;
}

/* Splits a drawn row into trunk and arm runs. False when they are fused, or above the armpit with no arm to tell them apart. */
static bool outline_separate(const spec_t *spec, int y, const run_t *runs, int n, double axis, run_t *trunk, int *nt, run_t *limbs, int *nl) {
	double distance, half;
	*nt = *nl = 0;
	if (!outline_arm_at(spec, y, &distance, &half)) {
		if (y < spec->arm[ARM_SHOULDER][1]) return false;
		memcpy(trunk, runs, sizeof *runs * n);
		*nt = n;
		return true;
	}
	double inner = distance - 2 * half - 4; /* nothing of the trunk or legs starts beyond */
	for (int i = 0; i < n; i++) {
		int a = runs[i].from, b = runs[i].to;
		double near = a - axis;
		if (axis - b > near) near = axis - b;
		if (near < 0) near = 0;
		if (near < inner && ((a <= axis + distance && axis + distance < b) || (a <= axis - distance && axis - distance < b))) return false;
		if (near >= inner) limbs[(*nl)++] = runs[i];
		else trunk[(*nt)++] = runs[i];
	}
	return true;
}

static outline_row_t outline_row(const drawing_t *drawing, view_t view, double axis, double share) {
	outline_row_t r = {NAN, NAN, NAN, NAN, NAN, NAN, NAN, NAN, NAN};
	outline_crop_t c;
	outline_crop(drawing, view, &c);
	run_t *buffer = malloc(sizeof *buffer * 3 * c.cap);
	if (!buffer) return r;
	run_t *drawn = buffer, *trunk = buffer + c.cap, *limbs = buffer + 2 * c.cap;
	int row = outline_height_row(&c, share);
	int n = outline_runs(&c, row, drawn);
	double local = axis - c.x0;
	if (view == VIEW_SIDE) {
		if (n) {
			r.depth = drawn[n - 1].to - drawn[0].from;
			r.front = local - drawn[0].from;
			r.back = drawn[n - 1].to - local;
		}
	} else {
		int nt, nl;
		bool split = outline_separate(drawing->spec, row + c.y0, drawn, n, local, trunk, &nt, limbs, &nl);
		if (view == VIEW_FRONT && n) r.total = drawn[n - 1].to - drawn[0].from;
		if (split && nt) {
			r.width = trunk[nt - 1].to - trunk[0].from;
			r.left = local - trunk[0].from;
			r.right = trunk[nt - 1].to - local;
			if (nt == 2 && trunk[0].to <= local + OUTLINE_NEAR && trunk[1].from >= local - OUTLINE_NEAR)
				r.leg = ((trunk[0].to - trunk[0].from) + (trunk[1].to - trunk[1].from)) / 2.0;
		}
		/* Mean paper between each arm and the trunk. */
		if (view == VIEW_FRONT && split && nt && nl) {
			bool has_left = false, has_right = false;
			int nearest_left = 0, nearest_right = 0;
			for (int i = 0; i < nl; i++) {
				double middle = (limbs[i].from + limbs[i].to) / 2.0;
				if (middle < local && (!has_left || limbs[i].to > nearest_left)) {
					has_left = true;
					nearest_left = limbs[i].to;
				} else if (middle > local && (!has_right || limbs[i].from < nearest_right)) {
					has_right = true;
					nearest_right = limbs[i].from;
				}
			}
			if (has_left && has_right) r.gap = (trunk[0].from - nearest_left + nearest_right - trunk[nt - 1].to) / 2.0;
		}
	}
	free(buffer);
	return r;
}
#endif
