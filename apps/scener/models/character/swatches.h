#ifndef CHARACTER_SWATCHES_H
#define CHARACTER_SWATCHES_H
/* The strand and accent swatches, the bun, the tied sleeves, the tie and the strap of the bag: `paint` of accessories.py and paint_bun of hair.py.
 * They touch only their own panels. */
#include "body.h"

enum {
	SWATCHES_LEFT = 224,            /* accessory swatches and the hair chart, in 256-pixel texels */
	SWATCHES_TOP = 212,
	SWATCHES_COLUMNS = 4,           /* swatches across the 4 by 4 grid */
	SWATCHES_SLOTS = 16,            /* swatches on the grid */
	SWATCHES_STRANDS = 8,           /* strand swatches come first, the accents after them */
	SWATCHES_CELL_WIDTH = 8,        /* texels of one swatch */
	SWATCHES_CELL_HEIGHT = 11,
	SWATCHES_MIDDLE = 3,            /* the row where a strand lies flattest */
	SWATCHES_PERIOD = 3,            /* rows in the ripple of a strand */
	SWATCHES_BRIM_TOP = 14,         /* a hat brim takes the last two swatches */
	SWATCHES_BRIM_BOTTOM = 15,
	SWATCHES_CLOTH_REACH = 2,       /* the cloth of a hat brim is read in a window of 5 by 5 pixels */
	SWATCHES_CLOTH_AREA = (2 * SWATCHES_CLOTH_REACH + 1) * (2 * SWATCHES_CLOTH_REACH + 1),
	SWATCHES_SLEEVES = 2,           /* tied sleeves: the first two paths of body.knot */
	SWATCHES_CROP_SHARE = 4,        /* a crop of the drawing may be this many times the drawing */
	SWATCHES_DEFAULT_ACCENTS = 3,
	SWATCHES_BUN_RINGS = 138,       /* degrees from the outer pole of a bun to its last ring */
};
#define SWATCHES_PI 3.14159265358979323846
#define SWATCHES_LIMIT 1e9             /* pixel coordinates beyond this are refused before they become ints */
#define SWATCHES_SLANT .20             /* how far a strand leans with the square of its distance from the middle row */
#define SWATCHES_RIPPLE .35            /* a strand's ripple, in rows */
#define SWATCHES_WAVE_SLOW 2.5
#define SWATCHES_WAVE_SLOW_AMP 15
#define SWATCHES_WAVE_FAST 5.2
#define SWATCHES_WAVE_FAST_AMP 6
#define SWATCHES_BRIM_DARK .88         /* the lower edge of a brim is darker than its cloth */
#define SWATCHES_BLUR .9               /* blur of every sample, in sheet pixels, over the atlas scale */
#define SWATCHES_SLEEVE_EDGE 1.5       /* the sleeve sides repeat its edge, this much in from the half width */
#define SWATCHES_BOX_SUPPORT .5        /* a box filter reaches half a sample to either side */
#define SWATCHES_BUN_REACH .82         /* how far the knot of a bun reaches out of its outline */
#define SWATCHES_BUN_ROOT .25          /* and how far it comes back past a quarter turn */
#define SWATCHES_BUN_TINT .35          /* the root of the knot lies in its shade */
#define SWATCHES_BUN_TINT_FROM 80      /* degrees where the shade begins ... */
#define SWATCHES_BUN_TINT_SPAN 50      /* ... and how many degrees it takes to reach full strength */
#define SWATCHES_BUN_AWAY 1e-6         /* the centre of a bun is not a division by zero */
#define SWATCHES_STRAP_SLOPE .285      /* the strap rises with the body at this slope ... */
#define SWATCHES_STRAP_SHIFT .162      /* ... and sits this far from the axis */
#define SWATCHES_STRAP_WIDTH .032      /* half the width of the strap in metres */
#define SWATCHES_STRAP_EDGE .025       /* its outer band is darker */
#define SWATCHES_STRAP_LOW -.04        /* the strap stops this far below the waist */
#define SWATCHES_STRAP_GRADIENT .12    /* the plane's gradient is never smaller, so the strap keeps its width around the ribs */
#define SWATCHES_STRAP_NORMAL 1e-9
#define SWATCHES_STRAP_BUCKLE .70      /* the buckle lies at this level ... */
#define SWATCHES_STRAP_BUCKLE_WIDTH .044
#define SWATCHES_STRAP_PIN .021        /* ... and its pin in the middle */
#define SWATCHES_STRAP_PIN_LEVEL .025

static const int SWATCHES_SHIFT[SWATCHES_STRANDS] = {-9, 0, 9, 18, 30, 47, -5, 5};  /* strand colours, against the hair */
static const int SWATCHES_DEFAULT_ACCENT[3] = {57, 48, 42};                       /* when the specification gives no accents */
static const int SWATCHES_SLEEVE_BOX[SWATCHES_SLEEVES][4] = {{224, 234, 240, 256}, {240, 234, 256, 256}}; /* tied sleeves, in place of the accents */
static const int SWATCHES_BUN_BOX[4] = {224, 212, 256, 245};                      /* the place of a bun on the atlas */
static const int SWATCHES_STRAP_DARK[3] = {42, 37, 34};
static const int SWATCHES_STRAP_LIGHT[3] = {66, 58, 51};
static const int SWATCHES_STRAP_BUCKLE_COLOUR[3] = {130, 119, 88};
static const int SWATCHES_STRAP_PIN_COLOUR[3] = {41, 37, 33};

static const char SWATCHES_ACCENTS[] = "paint.accents needs a list of colours, or null";
static const char SWATCHES_ACCENT_VALUES[] = "paint.accents needs colours of three values from 0 to 255";
static const char SWATCHES_CLOTH[] = "head.hatBrim needs a cloth sample inside the drawing";
static const char SWATCHES_BUN[] = "A bun needs its middle in back, and half its width and height";
static const char SWATCHES_TIE[] = "body.tie needs at least three corners inside the drawing";
static const char SWATCHES_TIE_AREA[] = "The tie lies outside the drawing";
static const char SWATCHES_HAIR[] = "The hair of the back drawing has no colour";
static const char SWATCHES_KNOT[] = "body.knot needs at least two stations of x, y and half width per sleeve";
static const char SWATCHES_STRAP_SECTIONS[] = "The strap needs the shoulderLoop and hips sections of the mesh";
static const char SWATCHES_SAMPLE[] = "The drawing could not be sampled";

/* Readers of JSON numbers: a number, a pair and a triple. They fail on any other kind. */
static bool swatches_number(const json_t *v, double *out) {
	if (!v || v->kind != JSON_NUMBER) return false;
	*out = v->number;
	return true;
}

static bool swatches_pair(const json_t *p, double out[2]) {
	return is_array(p) && p->count == 2 && swatches_number(json_at(p, 0), &out[0]) && swatches_number(json_at(p, 1), &out[1]);
}

static bool swatches_triple(const json_t *p, double out[3]) {
	return is_array(p) && p->count == 3 && swatches_number(json_at(p, 0), &out[0]) && swatches_number(json_at(p, 1), &out[1]) &&
	       swatches_number(json_at(p, 2), &out[2]);
}

static bool swatches_pixel(double v) { return fabs(v) < SWATCHES_LIMIT; }

static int swatches_inside(int v, int limit) { return v < 0 ? 0 : v > limit ? limit : v; }

static double swatches_positive(double v) { return v < 0 ? 0 : v; }

/* np.clip(v, low, high): minimum(maximum(v, low), high). */
static double swatches_clip(double v, double low, double high) {
	const double r = v < low ? low : v;
	return r > high ? high : r;
}

static double swatches_radians(double degrees) { return degrees * (SWATCHES_PI / 180); }

/* np.uint8 of a clipped value: NaN and negatives are 0, and the fraction is cut. */
static uint8_t swatches_byte(double v) { return v > 0 ? (v > 255 ? 255 : (uint8_t)v) : 0; }

static void swatches_put(atlas_t *atlas, int x, int y, const uint8_t rgb[3]) {
	if (x < 0 || y < 0 || x >= atlas->width || y >= atlas->width) return;
	memcpy(atlas->rgb + 3 * ((size_t)y * atlas->width + x), rgb, 3);
}

/* Median colour of the hair in the upper half of the rear head drawing, the covers left out. */
static bool swatches_hair(const picture_t *picture, double colour[3], char error[CHARACTER_ERROR]) {
	const sheet_t *sheet = picture->sheet;
	const box_t head = sheet->heads[VIEW_BACK];
	const int w = sheet->width;
	const int x0 = swatches_inside(head.left, w), x1 = swatches_inside(head.right, w);
	const int y0 = swatches_inside(head.top, sheet->height), y1 = swatches_inside((head.top + head.bottom) / 2, sheet->height);
	const int n = x1 > x0 && y1 > y0 ? (x1 - x0) * (y1 - y0) : 0;
	double *v = malloc(sizeof *v * (size_t)(n + 1));
	if (!v) return character_fail(error, "Out of memory");
	for (int c = 0; c < 3; c++) {
		int k = 0;
		for (int y = y0; y < y1; y++)
			for (int x = x0; x < x1; x++) {
				const size_t i = (size_t)y * w + x;
				if (picture->solid[i] && !picture->covered[i]) v[k++] = picture->rgb[3 * i + c];
			}
		if (!k) {
			free(v);
			return character_fail(error, SWATCHES_HAIR);
		}
		colour[c] = drawing_median(v, k);
	}
	free(v);
	return true;
}

/* Median colour of the cloth beside a hat brim: a window of the rear drawing. */
static bool swatches_cloth(const picture_t *picture, const json_t *cloth, double colour[3], char error[CHARACTER_ERROR]) {
	double at[2];
	if (!swatches_pair(cloth, at) || !swatches_pixel(at[0]) || !swatches_pixel(at[1])) return character_fail(error, SWATCHES_CLOTH);
	const sheet_t *sheet = picture->sheet;
	const int x = (int)at[0], y = (int)at[1], r = SWATCHES_CLOTH_REACH;
	const int x0 = swatches_inside(x - r, sheet->width), x1 = swatches_inside(x + r + 1, sheet->width);
	const int y0 = swatches_inside(y - r, sheet->height), y1 = swatches_inside(y + r + 1, sheet->height);
	double v[SWATCHES_CLOTH_AREA];
	for (int c = 0; c < 3; c++) {
		int k = 0;
		for (int yy = y0; yy < y1; yy++)
			for (int xx = x0; xx < x1; xx++) {
				const size_t i = (size_t)yy * sheet->width + xx;
				v[k++] = picture->rgb[3 * i + c];
			}
		if (!k) return character_fail(error, SWATCHES_CLOTH);
		colour[c] = drawing_median(v, k);
	}
	return true;
}

/* accessories.py's colours: eight strands, then the accents, repeated to sixteen swatches, and the lower brim. */
static bool swatches_colours(const spec_t *spec, picture_t *picture, double colour[SWATCHES_SLOTS][3], char error[CHARACTER_ERROR]) {
	double shade[3];
	if (!swatches_hair(picture, shade, error)) return false;
	for (int s = 0; s < SWATCHES_STRANDS; s++)
		for (int c = 0; c < 3; c++) colour[s][c] = swatches_clip(shade[c] + SWATCHES_SHIFT[s], 0, 255);
	const json_t *accents = json_get(json_get(spec->json, "paint"), "accents");
	int count = SWATCHES_STRANDS;
	if (truthy(accents)) {
		if (!is_array(accents)) return character_fail(error, SWATCHES_ACCENTS);
		for (const json_t *a = accents->first; a; a = a->next, count++) {
			double rgb[3];
			if (!swatches_triple(a, rgb)) return character_fail(error, SWATCHES_ACCENT_VALUES);
			for (int c = 0; c < 3; c++)
				if (!(rgb[c] >= 0 && rgb[c] < 256)) return character_fail(error, SWATCHES_ACCENT_VALUES);
			if (count < SWATCHES_SLOTS)
				for (int c = 0; c < 3; c++) colour[count][c] = (int)rgb[c];
		}
	} else {
		for (int a = 0; a < SWATCHES_DEFAULT_ACCENTS; a++, count++)
			if (count < SWATCHES_SLOTS)
				for (int c = 0; c < 3; c++) colour[count][c] = SWATCHES_DEFAULT_ACCENT[c];
	}
	for (int s = count; s < SWATCHES_SLOTS; s++)
		for (int c = 0; c < 3; c++) colour[s][c] = colour[0][c];
	if (has_name(json_get(spec->json, "props"), "hatBrim")) {
		double cloth[3];
		if (!swatches_cloth(picture, json_get(json_get(json_get(spec->json, "head"), "hatBrim"), "cloth"), cloth, error)) return false;
		for (int c = 0; c < 3; c++) {
			colour[SWATCHES_BRIM_TOP][c] = cloth[c];
			colour[SWATCHES_BRIM_BOTTOM][c] = cloth[c] * SWATCHES_BRIM_DARK;
		}
	}
	return true;
}

/* Each swatch: strands that ripple over an 8 by 11 block, or a plain block for an accent. Nearest-neighbour scaling to the atlas. */
static void swatches_cells(atlas_t *atlas, const double (*colour)[3]) {
	const int scale = atlas->width / ATLAS_TEXELS;
	for (int index = 0; index < SWATCHES_SLOTS; index++) {
		const int left = (SWATCHES_LEFT + SWATCHES_CELL_WIDTH * (index % SWATCHES_COLUMNS)) * scale;
		const int top = (SWATCHES_TOP + SWATCHES_CELL_HEIGHT * (index / SWATCHES_COLUMNS)) * scale;
		if (index >= SWATCHES_STRANDS) {
			uint8_t flat[3];
			for (int c = 0; c < 3; c++) flat[c] = swatches_byte(colour[index][c]);
			for (int y = 0; y < SWATCHES_CELL_HEIGHT * scale; y++)
				for (int x = 0; x < SWATCHES_CELL_WIDTH * scale; x++) swatches_put(atlas, left + x, top + y, flat);
			continue;
		}
		for (int row = 0; row < SWATCHES_CELL_HEIGHT; row++)
			for (int col = 0; col < SWATCHES_CELL_WIDTH; col++) {
				const double sweep = col + SWATCHES_SLANT * ((row - SWATCHES_MIDDLE) * (row - SWATCHES_MIDDLE)) + (row % SWATCHES_PERIOD) * SWATCHES_RIPPLE + index;
				const double strand = sin(sweep * SWATCHES_WAVE_SLOW) * SWATCHES_WAVE_SLOW_AMP + sin(sweep * SWATCHES_WAVE_FAST) * SWATCHES_WAVE_FAST_AMP;
				uint8_t rgb[3];
				for (int c = 0; c < 3; c++) rgb[c] = swatches_byte(colour[index][c] + strand);
				for (int dy = 0; dy < scale; dy++)
					for (int dx = 0; dx < scale; dx++) swatches_put(atlas, left + col * scale + dx, top + row * scale + dy, rgb);
			}
	}
}

/* Pillow's box filter taps for `in` samples onto `out`, with 22-bit weights. stride is enough taps for any output. */
static int swatches_stride(int in, int out) {
	const double scale = (double)in / out;
	const double filterscale = scale < 1 ? 1 : scale;
	return 2 * (int)ceil(SWATCHES_BOX_SUPPORT * filterscale) + 2;
}

static double swatches_box(double x) { return x > -.5 && x <= .5 ? 1 : 0; }

static void swatches_coeffs(int in, int out, int stride, int *first, int *count, int *weight, double *k) {
	const double scale = (double)in / out;
	const double filterscale = scale < 1 ? 1 : scale;
	const double support = SWATCHES_BOX_SUPPORT * filterscale;
	const double ss = 1 / filterscale;
	for (int xx = 0; xx < out; xx++) {
		const double center = (xx + .5) * scale;
		int xmin = (int)(center - support + .5);
		if (xmin < 0) xmin = 0;
		int xmax = (int)(center + support + .5);
		if (xmax > in) xmax = in;
		xmax -= xmin;
		double total = 0;
		for (int x = 0; x < xmax; x++) {
			k[x] = swatches_box((x + xmin - center + .5) * ss);
			total += k[x];
		}
		if (total != 0)
			for (int x = 0; x < xmax; x++) k[x] /= total;
		first[xx] = xmin;
		count[xx] = xmax;
		for (int x = 0; x < xmax; x++) weight[xx * stride + x] = (int)(k[x] < 0 ? -.5 + k[x] * (1 << DRAWING_PRECISION) : .5 + k[x] * (1 << DRAWING_PRECISION));
	}
}

/* Horizontal pass over the rows of three bytes per sample. NULL without memory. */
static uint8_t *swatches_hpass(const uint8_t *src, int w, int h, int ow) {
	const int stride = swatches_stride(w, ow);
	int *first = malloc(sizeof *first * (size_t)ow), *count = malloc(sizeof *count * (size_t)ow);
	int *weight = malloc(sizeof *weight * (size_t)ow * (size_t)stride);
	double *k = malloc(sizeof *k * (size_t)stride);
	uint8_t *out = malloc((size_t)ow * h * 3 + 1);
	if (!first || !count || !weight || !k || !out) {
		free(first), free(count), free(weight), free(k), free(out);
		return NULL;
	}
	swatches_coeffs(w, ow, stride, first, count, weight, k);
	for (int y = 0; y < h; y++)
		for (int xx = 0; xx < ow; xx++)
			for (int c = 0; c < 3; c++) {
				long long sum = 1LL << (DRAWING_PRECISION - 1);
				for (int x = 0; x < count[xx]; x++) sum += (long long)src[((size_t)y * w + first[xx] + x) * 3 + c] * weight[xx * stride + x];
				out[((size_t)y * ow + xx) * 3 + c] = drawing_clip8(sum);
			}
	free(first), free(count), free(weight), free(k);
	return out;
}

/* Vertical pass, as the horizontal one. */
static uint8_t *swatches_vpass(const uint8_t *src, int ow, int h, int oh) {
	const int stride = swatches_stride(h, oh);
	int *first = malloc(sizeof *first * (size_t)oh), *count = malloc(sizeof *count * (size_t)oh);
	int *weight = malloc(sizeof *weight * (size_t)oh * (size_t)stride);
	double *k = malloc(sizeof *k * (size_t)stride);
	uint8_t *out = malloc((size_t)ow * oh * 3 + 1);
	if (!first || !count || !weight || !k || !out) {
		free(first), free(count), free(weight), free(k), free(out);
		return NULL;
	}
	swatches_coeffs(h, oh, stride, first, count, weight, k);
	for (int yy = 0; yy < oh; yy++)
		for (int x = 0; x < ow; x++)
			for (int c = 0; c < 3; c++) {
				long long sum = 1LL << (DRAWING_PRECISION - 1);
				for (int y = 0; y < count[yy]; y++) sum += (long long)src[((size_t)(first[yy] + y) * ow + x) * 3 + c] * weight[yy * stride + y];
				out[((size_t)yy * ow + x) * 3 + c] = drawing_clip8(sum);
			}
	free(first), free(count), free(weight), free(k);
	return out;
}

/* Pillow's resize to (ow, oh) with BOX: horizontal pass first, each only when its size changes. NULL without memory. */
static uint8_t *swatches_resample(const uint8_t *src, int w, int h, int ow, int oh) {
	uint8_t *mid = NULL, *out;
	const uint8_t *a = src;
	if (ow != w) {
		mid = swatches_hpass(src, w, h, ow);
		if (!mid) return NULL;
		a = mid;
	}
	if (oh != h) {
		out = swatches_vpass(a, ow, h, oh);
	} else {
		out = malloc((size_t)ow * h * 3 + 1);
		if (out) memcpy(out, a, (size_t)ow * h * 3);
	}
	free(mid);
	return out;
}

/* The knot of the back drawing, spread over the bun from its outer pole. paint_bun in Python. */
static bool swatches_bun(atlas_t *atlas, picture_t *picture, const spec_t *spec, char error[CHARACTER_ERROR]) {
	const json_t *bun = json_get(json_get(json_get(spec->json, "head"), "hair"), "bun");
	double back[2], half[2];
	if (!swatches_pair(json_get(bun, "back"), back) || !swatches_pair(json_get(bun, "half"), half)) return character_fail(error, SWATCHES_BUN);
	const int scale = atlas->width / ATLAS_TEXELS;
	const int left = SWATCHES_BUN_BOX[0] * scale, top = SWATCHES_BUN_BOX[1] * scale;
	const int w = (SWATCHES_BUN_BOX[2] - SWATCHES_BUN_BOX[0]) * scale, h = (SWATCHES_BUN_BOX[3] - SWATCHES_BUN_BOX[1]) * scale;
	const double blur = SWATCHES_BLUR / scale;
	for (int row = 0; row < h; row++)
		for (int col = 0; col < w; col++) {
			const double v = (row + .5) / h * 2 - 1, u = (col + .5) / w * 2 - 1;
			const double away = hypot(u, v);
			const double turn = swatches_radians(fmin(away * SWATCHES_BUN_RINGS, SWATCHES_BUN_RINGS));
			const double reach = SWATCHES_BUN_REACH * sin(fmin(turn, SWATCHES_PI / 2)) - SWATCHES_BUN_ROOT * swatches_positive(turn - SWATCHES_PI / 2);
			const double near = fmax(away, SWATCHES_BUN_AWAY);
			const double x = back[0] + (u / near * reach) * half[0], y = back[1] + (v / near * reach) * half[1];
			double rgb[3];
			if (!picture_sample(picture, x, y, blur, rgb)) return character_fail(error, SWATCHES_SAMPLE);
			const double shade = swatches_clip((turn - swatches_radians(SWATCHES_BUN_TINT_FROM)) / swatches_radians(SWATCHES_BUN_TINT_SPAN), 0, 1);
			const double factor = 1 - SWATCHES_BUN_TINT * shade;
			uint8_t out[3];
			for (int c = 0; c < 3; c++) out[c] = swatches_byte(rgb[c] * factor);
			swatches_put(atlas, left + col, top + row, out);
		}
	return true;
}

/* One tied sleeve: the colour of the front drawing along its path, spread over its box on the atlas. */
static bool swatches_sleeve(atlas_t *atlas, picture_t *picture, const json_t *path, const int *box, char error[CHARACTER_ERROR]) {
	if (!is_array(path) || path->count < 2) return character_fail(error, SWATCHES_KNOT);
	const int n = path->count, scale = atlas->width / ATLAS_TEXELS;
	double *station = malloc(sizeof *station * 3 * (size_t)n), *xs = malloc(sizeof *xs * (size_t)n), *ys = malloc(sizeof *ys * (size_t)n),
	       *half = malloc(sizeof *half * (size_t)n);
	if (!station || !xs || !ys || !half) {
		free(station), free(xs), free(ys), free(half);
		return character_fail(error, "Out of memory");
	}
	int k = 0;
	for (const json_t *p = path->first; p; p = p->next, k++)
		if (!swatches_triple(p, station + 3 * k)) {
			free(station), free(xs), free(ys), free(half);
			return character_fail(error, SWATCHES_KNOT);
		}
	double lo = INFINITY, hi = -INFINITY;
	for (int i = 0; i < n; i++) {
		xs[i] = station[3 * i], ys[i] = station[3 * i + 1], half[i] = station[3 * i + 2];
		lo = fmin(lo, xs[i] - half[i]);
		hi = fmax(hi, xs[i] + half[i]);
	}
	const int left = box[0] * scale, top = box[1] * scale, w = (box[2] - box[0]) * scale, h = (box[3] - box[1]) * scale;
	const double blur = SWATCHES_BLUR / scale;
	bool ok = true;
	for (int row = 0; ok && row < h; row++)
		for (int col = 0; ok && col < w; col++) {
			const double v = (row + .5) / h, u = (col + .5) / w;
			const double rows = ys[0] + v * (ys[n - 1] - ys[0]);
			const double across = lo + u * (hi - lo);
			const double middle = drawing_interp(rows, ys, xs, n), wide = drawing_interp(rows, ys, half, n) - SWATCHES_SLEEVE_EDGE;
			double rgb[3];
			if (!picture_sample(picture, swatches_clip(across, middle - wide, middle + wide), rows, blur, rgb)) ok = character_fail(error, SWATCHES_SAMPLE);
			uint8_t out[3];
			for (int c = 0; ok && c < 3; c++) out[c] = swatches_byte(rgb[c]);
			if (ok) swatches_put(atlas, left + col, top + row, out);
		}
	free(station), free(xs), free(ys), free(half);
	return ok;
}

/* The tied sleeves: the first two paths of body.knot. */
static bool swatches_sleeves(atlas_t *atlas, picture_t *picture, const spec_t *spec, char error[CHARACTER_ERROR]) {
	const json_t *knot = json_get(json_get(spec->json, "body"), "knot");
	if (!is_array(knot)) return character_fail(error, SWATCHES_KNOT);
	int index = 0;
	for (const json_t *path = knot->first; path && index < SWATCHES_SLEEVES; path = path->next, index++)
		if (!swatches_sleeve(atlas, picture, path, SWATCHES_SLEEVE_BOX[index], error)) return false;
	return true;
}

/* The drawn blade of a tie: the crop of its outline in the front drawing, shrunk by the box filter onto its sleeve box. */
static bool swatches_tie(atlas_t *atlas, const picture_t *picture, const spec_t *spec, char error[CHARACTER_ERROR]) {
	const json_t *tie = json_get(json_get(spec->json, "body"), "tie");
	if (!is_array(tie) || tie->count < 1) return character_fail(error, SWATCHES_TIE);
	double lo[2] = {INFINITY, INFINITY}, hi[2] = {-INFINITY, -INFINITY};
	for (const json_t *p = tie->first; p; p = p->next) {
		double at[2];
		if (!swatches_pair(p, at) || !swatches_pixel(at[0]) || !swatches_pixel(at[1])) return character_fail(error, SWATCHES_TIE);
		for (int k = 0; k < 2; k++) {
			lo[k] = fmin(lo[k], at[k]);
			hi[k] = fmax(hi[k], at[k]);
		}
	}
	const sheet_t *sheet = picture->sheet;
	const int left = (int)nearbyint(lo[0]), top = (int)nearbyint(lo[1]), right = (int)nearbyint(hi[0]), bottom = (int)nearbyint(hi[1]);
	const int cw = right - left, ch = bottom - top;
	if (cw <= 0 || ch <= 0 || (long long)cw * ch > (long long)SWATCHES_CROP_SHARE * sheet->width * sheet->height) return character_fail(error, SWATCHES_TIE_AREA);
	uint8_t *crop = calloc((size_t)cw * ch * 3 + 1, 1);
	if (!crop) return character_fail(error, "Out of memory");
	for (int y = 0; y < ch; y++) {
		const int sy = top + y;
		if (sy < 0 || sy >= sheet->height) continue;
		for (int x = 0; x < cw; x++) {
			const int sx = left + x;
			if (sx >= 0 && sx < sheet->width) memcpy(crop + ((size_t)y * cw + x) * 3, sheet->rgb + ((size_t)sy * sheet->width + sx) * 3, 3);
		}
	}
	const int scale = atlas->width / ATLAS_TEXELS, *box = SWATCHES_SLEEVE_BOX[0];
	const int l = box[0] * scale, t = box[1] * scale, rw = (box[2] - box[0]) * scale, rh = (box[3] - box[1]) * scale;
	uint8_t *small = swatches_resample(crop, cw, ch, rw, rh);
	if (!small) {
		free(crop);
		return character_fail(error, "Out of memory");
	}
	for (int y = 0; y < rh; y++)
		for (int x = 0; x < rw; x++) swatches_put(atlas, l + x, t + y, small + ((size_t)y * rw + x) * 3);
	free(crop), free(small);
	return true;
}

/* The mean of the vertices of a section, summed in order as numpy does over axis 0. */
static vec_t swatches_mean(const vec_t *points, const list_t *list) {
	vec_t sum = vec(0, 0, 0);
	for (int i = 0; i < list->count; i++) sum = vec_add(sum, points[list->at[i]]);
	return vec(sum.x / list->count, sum.y / list->count, sum.z / list->count);
}

typedef struct { vec_t top, waist; double rise, lean; } swatches_strap_t; /* lean: the slope of the plane across the cloth */

/* Whether a texel lies in the strap, and its colour. v: x, y, z, then the normal. */
static bool swatches_strap_texel(const swatches_strap_t *s, const float *v, uint8_t colour[3]) {
	double n[3] = {v[3], v[4], v[5]};
	const double length = sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]), divisor = fmax(length, SWATCHES_STRAP_NORMAL);
	for (int k = 0; k < 3; k++) n[k] /= divisor;
	const double plane[3] = {1, s->lean, 0};
	const double dot = n[0] * plane[0] + n[1] * plane[1] + n[2] * plane[2];
	double g[3];
	for (int k = 0; k < 3; k++) g[k] = plane[k] - dot * n[k];
	const double gradient = sqrt(g[0] * g[0] + g[1] * g[1] + g[2] * g[2]);
	const double a = v[0], z = v[2];
	const double level = (v[1] - s->waist.y) / s->rise;
	const double axis = s->waist.x + level * (s->top.x - s->waist.x);
	const double distance = fabs(a - axis - (level * SWATCHES_STRAP_SLOPE - SWATCHES_STRAP_SHIFT)) / fmax(gradient, SWATCHES_STRAP_GRADIENT);
	const bool band = distance < SWATCHES_STRAP_WIDTH && level > SWATCHES_STRAP_LOW;
	const int *shade = distance < SWATCHES_STRAP_EDGE ? SWATCHES_STRAP_DARK : SWATCHES_STRAP_LIGHT;
	for (int k = 0; k < 3; k++) colour[k] = (uint8_t)shade[k];
	const double buckle = fabs(level - SWATCHES_STRAP_BUCKLE);
	if (buckle < SWATCHES_STRAP_BUCKLE_WIDTH && z > s->top.z) {
		const bool pin = distance < SWATCHES_STRAP_PIN && buckle < SWATCHES_STRAP_PIN_LEVEL;
		const int *metal = pin ? SWATCHES_STRAP_PIN_COLOUR : SWATCHES_STRAP_BUCKLE_COLOUR;
		for (int k = 0; k < 3; k++) colour[k] = (uint8_t)metal[k];
	}
	return band;
}

/* The bag strap through both shirt panels, in the standing pose. Only the texels of the band are written. */
static bool swatches_strap(atlas_t *atlas, const mesh_t *mesh, const rig_t *rig, char error[CHARACTER_ERROR]) {
	const int width = atlas->width, vertices = mesh->vertices, count = mesh->faces[GROUP_TORSO];
	const list_t *shoulder = mesh_section(mesh, "shoulderLoop"), *hips = mesh_section(mesh, "hips");
	if (!shoulder || !hips || shoulder->count < 1 || hips->count < 1) return character_fail(error, SWATCHES_STRAP_SECTIONS);
	for (int k = 0; k < shoulder->count; k++)
		if (shoulder->at[k] < 0 || shoulder->at[k] >= vertices) return character_fail(error, SWATCHES_STRAP_SECTIONS);
	for (int k = 0; k < hips->count; k++)
		if (hips->at[k] < 0 || hips->at[k] >= vertices) return character_fail(error, SWATCHES_STRAP_SECTIONS);
	if (vertices < 1 || vertices > MESH_VERTICES || count < 0 || count > MESH_GROUP_FACES) return character_fail(error, SWATCHES_STRAP_SECTIONS);
	vec_t points[MESH_VERTICES], normals[MESH_VERTICES];
	mesh_pose(mesh, rig_standing(rig), points, normals);
	swatches_strap_t s;
	s.top = swatches_mean(points, shoulder), s.waist = swatches_mean(points, hips);
	s.rise = s.top.y - s.waist.y;
	s.lean = -(s.top.x - s.waist.x + SWATCHES_STRAP_SLOPE) / s.rise;
	double (*uv)[2] = malloc(sizeof *uv * (size_t)vertices);
	double *values = malloc(sizeof *values * 6 * (size_t)vertices);
	int (*faces)[3] = malloc(sizeof *faces * (size_t)count + 1);
	uint8_t *mask = NULL;
	plane_t found = {0};
	const box_t box = canvas_panel(GROUP_TORSO, width);
	bool ok = uv && values && faces;
	if (!ok) {
		free(uv), free(values), free(faces);
		return character_fail(error, "Out of memory");
	}
	for (int v = 0; v < vertices; v++) {
		for (int k = 0; k < 2; k++) uv[v][k] = mesh->vertex[v].chart[k] / ATLAS_TEXELS * width;
		values[6 * v] = points[v].x, values[6 * v + 1] = points[v].y, values[6 * v + 2] = points[v].z;
		values[6 * v + 3] = normals[v].x, values[6 * v + 4] = normals[v].y, values[6 * v + 5] = normals[v].z;
	}
	for (int f = 0; f < count; f++)
		for (int k = 0; k < 3; k++) faces[f][k] = mesh->face[GROUP_TORSO][f][k];
	ok = canvas_raster(uv, values, 6, faces, count, box, &found, &mask, error);
	if (ok) {
		const int bw = box.right - box.left, bh = box.bottom - box.top;
		for (int y = 0; y < bh; y++)
			for (int x = 0; x < bw; x++) {
				const size_t i = (size_t)y * bw + x;
				uint8_t colour[3];
				if (mask[i] && swatches_strap_texel(&s, found.at + i * 6, colour)) swatches_put(atlas, box.left + x, box.top + y, colour);
			}
	}
	free(uv), free(values), free(faces), free(mask);
	plane_free(&found);
	return ok;
}

/* The whole of accessories.py's paint for one atlas, in its order. Every picture comes from `picture`. */
static bool swatches_paint(atlas_t *atlas, const mesh_t *mesh, const rig_t *rig, const spec_t *spec, picture_t *picture, char error[CHARACTER_ERROR]) {
	if (atlas->width < ATLAS_TEXELS) return character_fail(error, "The atlas is smaller than 256 texels");
	double colour[SWATCHES_SLOTS][3];
	if (!swatches_colours(spec, picture, colour, error)) return false;
	swatches_cells(atlas, colour);
	const json_t *props = json_get(spec->json, "props");
	if (json_get(json_get(json_get(spec->json, "head"), "hair"), "bun") && !swatches_bun(atlas, picture, spec, error)) return false;
	if (has_name(props, "waistKnot") && !swatches_sleeves(atlas, picture, spec, error)) return false;
	if (has_name(props, "tie") && !swatches_tie(atlas, picture, spec, error)) return false;
	if (has_name(props, "bag") && !swatches_strap(atlas, mesh, rig, error)) return false;
	return true;
}
#endif
