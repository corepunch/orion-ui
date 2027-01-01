#ifndef CHARACTER_PICTURE_H
#define CHARACTER_PICTURE_H
/* The colours of the drawing with its covers painted and the gaps filled from all sides: the rest of Sheet in Python.
 * sheet.h must be included before this file. */
#include <stddef.h>
#include "body.h"

enum {
	PICTURE_CURLS = 28,            /* depth of loose curls inside the outline of a head, in sheet pixels */
	PICTURE_MIXED = 2,             /* pixels beside a glimpse of paper that are mixed with it */
	PICTURE_SOLID_STEPS = 2,       /* the figure is eroded this far before its fill is trusted */
	PICTURE_GLIMPSE_LIGHT = 176,   /* a glimpse of paper is lighter than this ... */
	PICTURE_GLIMPSE_CHROMA = 48,   /* ... and has less colour than this */
	PICTURE_PASSES = 3,            /* box blurs that make up one Gaussian blur */
	PICTURE_SOFT_LEVELS = 4,
	PICTURE_RADIUS_STEPS = 64,     /* enough whole boxes for any radius that is read */
	PICTURE_LEVEL_MAX = 32,        /* pyramid levels of the inpainting, far more than a sheet needs */
	PICTURE_LIMIT = 1 << 20,       /* a polygon corner beyond this is not drawn */
};

static const char PICTURE_COVER_AREA[] = "paint.covers need an area of at least three corners";
static const char PICTURE_COVER_FILL[] = "paint.covers fill needs three colours from 0 to 255";
static const char PICTURE_COVER_CORNER[] = "paint.covers corners need two coordinates that fit in the drawing";

typedef struct { int top, bottom, x, y; float dx; } picture_edge_t; /* through x, y */
typedef struct { float *colour, *weight; int h, w; } picture_level_t;

static int picture_compare_float(const void *a, const void *b) {
	const float p = *(const float *)a, q = *(const float *)b;
	return (p > q) - (p < q);
}

/* Pillow's ROUND_UP and ROUND_DOWN: halves go towards the middle of the span. */
static int picture_round_up(float f) { return (int)(f >= 0 ? floorf(f + 0.5f) : -floorf(-f + 0.5f)); }
static int picture_round_down(float f) { return (int)(f >= 0 ? ceilf(f - 0.5f) : -ceilf(-f - 0.5f)); }

static void picture_span(uint8_t *mask, int w, int h, int y, int from, int to) {
	if (y < 0 || y >= h) return;
	from = from < 0 ? 0 : from;
	to = to > w - 1 ? w - 1 : to;
	for (int x = from; x <= to; x++) mask[(size_t)y * w + x] = 1;
}

static float picture_at(const picture_edge_t *edge, int y) { return (float)(y - edge->y) * edge->dx + (float)edge->x; }

/* A corner whose two edges leave to the same side is drawn on until it meets the row beside it. Without this a flat tip comes apart. */
static float picture_corner(const picture_edge_t *edge, int at, int y, int last) {
	const picture_edge_t *own = &edge[at];
	const float here = picture_at(own, y);
	const int beside = y == last ? y - 1 : y + 1;
	if (own->dx == 0 || here != roundf(here)) return here;
	for (int k = 0; k < at; k++) {
		const picture_edge_t *other = &edge[k];
		if (own->dx > 0 ? other->dx <= 0 : other->dx >= 0) continue;
		if (y < other->top || y > other->bottom || picture_at(other, y) != here || beside < other->top || beside > other->bottom) continue;
		const float a = picture_at(own, beside), b = picture_at(other, beside);
		const bool rightwards = (own->dx > 0) != (y == own->bottom);
		return rightwards ? fmaxf(fminf(a, b) - 1, here) : fminf(fmaxf(a, b) + 1, here);
	}
	return here;
}

/* Sets the pixels that the polygon covers, as ImageDraw.polygon with a fill does. Flat edges are spans of their own. */
static bool picture_polygon(uint8_t *mask, int w, int h, const int (*point)[2], int n, char error[CHARACTER_ERROR]) {
	picture_edge_t *edge = malloc(sizeof *edge * (size_t)n);
	float *xx = malloc(sizeof *xx * 2 * (size_t)n);
	if (!edge || !xx) {
		free(edge);
		free(xx);
		return character_fail(error, "The drawing does not fit in memory");
	}
	int edges = 0, first = n ? point[0][1] : 0, last = first;
	for (int i = 0; i < n; i++) {
		const int *a = point[i], *b = point[(i + 1) % n];
		first = a[1] < first ? a[1] : first, last = a[1] > last ? a[1] : last;
		if (a[1] == b[1]) picture_span(mask, w, h, a[1], a[0] < b[0] ? a[0] : b[0], a[0] < b[0] ? b[0] : a[0]);
		else edge[edges++] = (picture_edge_t){a[1] < b[1] ? a[1] : b[1], a[1] < b[1] ? b[1] : a[1], a[0], a[1], (float)(b[0] - a[0]) / (float)(b[1] - a[1])};
	}
	last = last < h ? last : h;
	for (int y = first < 0 ? 0 : first; y <= last; y++) {
		int count = 0;
		for (int e = 0; e < edges; e++) {
			if (y < edge[e].top || y > edge[e].bottom) continue;
			if (y == edge[e].bottom && y < last) xx[count] = xx[count + 1] = picture_at(&edge[e], y), count += 2;
			else xx[count++] = picture_corner(edge, e, y, last);
		}
		qsort(xx, (size_t)count, sizeof *xx, picture_compare_float);
		for (int k = 0; k + 1 < count; k += 2) picture_span(mask, w, h, y, picture_round_up(xx[k]), picture_round_down(xx[k + 1]));
	}
	free(edge);
	free(xx);
	return true;
}

/* Parses FILL as a colour, or reports that the cover has none. */
static bool picture_colour(const json_t *fill, uint8_t colour[3], bool *painted, char error[CHARACTER_ERROR]) {
	*painted = false;
	if (!fill || fill->kind == JSON_NULL || (fill->kind == JSON_BOOL && !fill->number)) return true;
	if (fill->kind == JSON_ARRAY && fill->count == 0) return true;
	if (fill->kind != JSON_ARRAY || fill->count != 3) return character_fail(error, PICTURE_COVER_FILL);
	for (int c = 0; c < 3; c++) {
		const json_t *v = json_at(fill, c);
		if (!v || v->kind != JSON_NUMBER || !(v->number >= 0 && v->number <= 255)) return character_fail(error, PICTURE_COVER_FILL);
		colour[c] = (uint8_t)v->number;
	}
	*painted = true;
	return true;
}

/* The corners of one cover as whole pixel positions. */
static bool picture_corners(const json_t *area, int (**point)[2], int *n, char error[CHARACTER_ERROR]) {
	if (!area || area->kind != JSON_ARRAY || area->count < 3) return character_fail(error, PICTURE_COVER_AREA);
	*n = area->count;
	*point = malloc(sizeof **point * (size_t)*n);
	if (!*point) return character_fail(error, "The drawing does not fit in memory");
	int i = 0;
	for (const json_t *p = area->first; p; p = p->next, i++) {
		const json_t *x = json_at(p, 0), *y = json_at(p, 1);
		if (p->kind != JSON_ARRAY || p->count != 2 || !x || !y || x->kind != JSON_NUMBER || y->kind != JSON_NUMBER ||
		    !(fabs(x->number) < PICTURE_LIMIT) || !(fabs(y->number) < PICTURE_LIMIT)) {
			free(*point);
			return character_fail(error, PICTURE_COVER_CORNER);
		}
		(*point)[i][0] = (int)x->number;
		(*point)[i][1] = (int)y->number;
	}
	return true;
}

/* Colours stated for covers are painted over the drawing, and covers without a colour are marked. Both in order. */
static bool picture_covers(picture_t *picture, const sheet_t *sheet, const spec_t *spec, uint8_t *mask, char error[CHARACTER_ERROR]) {
	const int w = sheet->width, h = sheet->height;
	const size_t n = (size_t)w * h;
	const json_t *covers = json_get(json_get(spec->json, "paint"), "covers");
	for (const json_t *cover = covers && covers->kind == JSON_ARRAY ? covers->first : NULL; cover; cover = cover->next) {
		uint8_t colour[3];
		bool painted;
		int (*point)[2] = NULL;
		int count = 0;
		if (!picture_colour(json_get(cover, "fill"), colour, &painted, error)) return false;
		if (!picture_corners(json_get(cover, "area"), &point, &count, error)) return false;
		memset(mask, 0, n);
		bool ok = picture_polygon(mask, w, h, point, count, error);
		free(point);
		if (!ok) return false;
		for (size_t p = 0; p < n; p++) {
			if (!mask[p]) continue;
			if (painted) memcpy(picture->rgb + 3 * p, colour, 3);
			else picture->covered[p] = 1;
		}
	}
	return true;
}

/* Paper that is glimpsed between loose strands close to a head's outline. `light` is the darkest channel of the drawing. */
static bool picture_fringe(const picture_t *picture, const sheet_t *sheet, const uint8_t *light, uint8_t *out, char error[CHARACTER_ERROR]) {
	const int w = sheet->width, h = sheet->height;
	int top = h;
	for (int v = 0; v < VIEWS; v++)
		if (sheet->heads[v].top < top) top = sheet->heads[v].top;
	const int rows = h - top, padded_w = w + 2 * PICTURE_CURLS, padded_h = rows + 2 * PICTURE_CURLS;
	const size_t n = (size_t)w * h, big = (size_t)padded_w * padded_h, band = (size_t)rows * w;
	uint8_t *region = calloc(big, 1), *scratch = malloc(big), *near = malloc(band), *mixed = malloc(band);
	if (!region || !scratch || !near || !mixed) {
		free(region); free(scratch); free(near); free(mixed);
		return character_fail(error, "The drawing does not fit in memory");
	}
	memset(out, 0, n);
	for (int y = 0; y < rows; y++)
		for (int x = 0; x < w; x++)
			region[(size_t)(y + PICTURE_CURLS) * padded_w + x + PICTURE_CURLS] = sheet->figure[(size_t)(y + top) * w + x];
	sheet_erode(region, scratch, padded_w, padded_h, PICTURE_CURLS);
	for (int y = 0; y < rows; y++)
		for (int x = 0; x < w; x++) {
			size_t p = (size_t)(y + top) * w + x, q = (size_t)y * w + x;
			bool inside = sheet->figure[p] && !region[(size_t)(y + PICTURE_CURLS) * padded_w + x + PICTURE_CURLS];
			near[q] = inside;
			const uint8_t *s = picture->rgb + 3 * p;
			int hi = s[0] > s[1] ? s[0] : s[1], lo = s[0] < s[1] ? s[0] : s[1];
			hi = hi > s[2] ? hi : s[2];
			lo = lo < s[2] ? lo : s[2];
			bool glimpsed = inside && light[p] > PICTURE_GLIMPSE_LIGHT && hi - lo < PICTURE_GLIMPSE_CHROMA;
			mixed[q] = !glimpsed;
		}
	sheet_erode(mixed, scratch, w, rows, PICTURE_MIXED);
	for (int y = 0; y < rows; y++)
		for (int x = 0; x < w; x++) {
			size_t q = (size_t)y * w + x;
			out[(size_t)(y + top) * w + x] = near[q] && !mixed[q];
		}
	free(region); free(scratch); free(near); free(mixed);
	return true;
}

/* Push-pull interpolation. Known pixels stay exact, gaps blend from all sides. Float32 as in numpy. */
static bool picture_inpaint(const uint8_t *rgb, const uint8_t *known, int w, int h, float *out, char error[CHARACTER_ERROR]) {
	picture_level_t level[PICTURE_LEVEL_MAX];
	int count = 0;
	size_t n = (size_t)w * h;
	level[0].colour = malloc(sizeof(float) * 3 * n);
	level[0].weight = malloc(sizeof(float) * n);
	if (!level[0].colour || !level[0].weight) {
		free(level[0].colour); free(level[0].weight);
		return character_fail(error, "The drawing does not fit in memory");
	}
	level[0].h = h, level[0].w = w;
	for (size_t p = 0; p < n; p++) {
		level[0].weight[p] = known[p] ? 1.f : 0.f;
		for (int c = 0; c < 3; c++) level[0].colour[3 * p + c] = known[p] ? (float)rgb[3 * p + c] : 0.f;
	}
	count = 1;
	while ((level[count - 1].h > 2 || level[count - 1].w > 2) && count < PICTURE_LEVEL_MAX) {
		const picture_level_t *fine = &level[count - 1];
		picture_level_t *coarse = &level[count];
		coarse->h = (fine->h + 1) / 2, coarse->w = (fine->w + 1) / 2;
		size_t cells = (size_t)coarse->h * coarse->w;
		coarse->colour = malloc(sizeof(float) * 3 * cells);
		coarse->weight = malloc(sizeof(float) * cells);
		if (!coarse->colour || !coarse->weight) {
			free(coarse->colour); free(coarse->weight);
			for (int k = 0; k < count; k++) { free(level[k].colour); free(level[k].weight); }
			return character_fail(error, "The drawing does not fit in memory");
		}
		for (int i = 0; i < coarse->h; i++)
			for (int j = 0; j < coarse->w; j++) {
				float sum[3] = {0, 0, 0}, mass = 0;
				for (int a = 0; a < 2; a++)
					for (int b = 0; b < 2; b++) {
						int y = 2 * i + a, x = 2 * j + b;
						if (y >= fine->h || x >= fine->w) continue;
						size_t q = (size_t)y * fine->w + x;
						for (int c = 0; c < 3; c++) sum[c] += fine->colour[3 * q + c];
						mass += fine->weight[q];
					}
				float scale = 1.f / (mass > 1.f ? mass : 1.f);
				size_t o = (size_t)i * coarse->w + j;
				for (int c = 0; c < 3; c++) coarse->colour[3 * o + c] = sum[c] * scale;
				coarse->weight[o] = mass * scale;
			}
		count++;
	}
	const picture_level_t *top = &level[count - 1];
	float *filled = malloc(sizeof(float) * 3 * (size_t)top->h * top->w);
	if (!filled) {
		for (int k = 0; k < count; k++) { free(level[k].colour); free(level[k].weight); }
		return character_fail(error, "The drawing does not fit in memory");
	}
	for (size_t q = 0; q < (size_t)top->h * top->w; q++) {
		float mass = top->weight[q] > 1e-9f ? top->weight[q] : 1e-9f;
		for (int c = 0; c < 3; c++) filled[3 * q + c] = top->colour[3 * q + c] / mass;
	}
	for (int k = count - 2; k >= 0; k--) {
		const picture_level_t *fine = &level[k];
		const int fh = fine->h, fw = fine->w, cw = (fw + 1) / 2;
		float *next = malloc(sizeof(float) * 3 * (size_t)fh * fw);
		if (!next) {
			free(filled);
			for (int j = 0; j < count; j++) { free(level[j].colour); free(level[j].weight); }
			return character_fail(error, "The drawing does not fit in memory");
		}
		/* The coarse level, repeated, then a light tent filter. Rolls wrap around the edges of the level. */
		for (int i = 0; i < fh; i++)
			for (int j = 0; j < fw; j++) {
				int up = (i + fh - 1) % fh, left = (j + fw - 1) % fw;
				for (int c = 0; c < 3; c++) {
					float a = filled[3 * ((size_t)(i / 2) * cw + j / 2) + c];
					float b = filled[3 * ((size_t)(up / 2) * cw + j / 2) + c];
					float d = filled[3 * ((size_t)(i / 2) * cw + left / 2) + c];
					float e = filled[3 * ((size_t)(up / 2) * cw + left / 2) + c];
					float tent = (((a + b) + d) + e) / 4.f;
					size_t q = (size_t)i * fw + j;
					next[3 * q + c] = fine->colour[3 * q + c] + tent * (1.f - fine->weight[q]);
				}
			}
		free(filled);
		filled = next;
	}
	memcpy(out, filled, sizeof(float) * 3 * n);
	free(filled);
	for (int k = 0; k < count; k++) { free(level[k].colour); free(level[k].weight); }
	return true;
}

/* Box radius of one pass: three boxes of this radius have the variance of a Gaussian of `sigma`. Boxes may be fractional,
 * the last one weighs less at both ends. Returns -1 when no radius fits. */
static double picture_radius(double sigma) {
	const double v = sigma * sigma / PICTURE_PASSES;
	double s2 = 0;
	for (int whole = 0; whole < PICTURE_RADIUS_STEPS; whole++) {
		if (whole) s2 += (double)whole * whole;
		double den = 2 * v - 2 * (double)(whole + 1) * (whole + 1);
		if (den == 0) continue;
		double part = (2 * s2 - v * (2 * whole + 1)) / den;
		if (part >= 0 && part < 1) return whole + part;
	}
	return -1;
}

/* One pass of a box blur along a line, as Pillow: weights in 24 bits, the ends of the box counted at the edge values. */
static void picture_line(uint8_t *at, int n, ptrdiff_t stride, int reach, uint32_t whole, uint32_t part, uint8_t *line) {
	for (int i = 0; i < n; i++) line[i] = at[i * stride];
	for (int i = 0; i < n; i++) {
		uint64_t acc = 0;
		for (int k = -reach; k <= reach; k++) {
			int at_k = i + k;
			acc += line[at_k < 0 ? 0 : at_k >= n ? n - 1 : at_k];
		}
		int left = i - reach - 1, right = i + reach + 1;
		uint64_t edges = line[left < 0 ? 0 : left] + (uint64_t)line[right >= n ? n - 1 : right];
		uint64_t total = acc * whole + edges * part + (1u << 23);
		at[i * stride] = (uint8_t)(total >> 24);
	}
}

static bool picture_blur(const uint8_t *from, uint8_t *to, int width, int height, int channels, double radius) {
	const double box = picture_radius(radius);
	if (box < 0) return false;
	const int reach = (int)floor(box);
	const float box32 = (float)box;
	const float span = 2.f * box32 + 1.f;
	const uint32_t whole = (uint32_t)(16777216.f / span);
	const uint32_t part = ((1u << 24) - (uint32_t)(2 * reach + 1) * whole) / 2;
	const size_t n = (size_t)width * height * channels;
	const int longest = width > height ? width : height;
	uint8_t *line = malloc((size_t)longest);
	if (!line) return false;
	memcpy(to, from, n);
	for (int pass = 0; pass < PICTURE_PASSES; pass++)
		for (int y = 0; y < height; y++)
			for (int c = 0; c < channels; c++)
				picture_line(to + ((size_t)y * width) * channels + c, width, channels, reach, whole, part, line);
	for (int pass = 0; pass < PICTURE_PASSES; pass++)
		for (int x = 0; x < width; x++)
			for (int c = 0; c < channels; c++)
				picture_line(to + (size_t)x * channels + c, height, (ptrdiff_t)width * channels, reach, whole, part, line);
	free(line);
	return true;
}

static bool picture_take(picture_t *picture, const sheet_t *sheet, const spec_t *spec, char error[CHARACTER_ERROR]) {
	memset(picture, 0, sizeof *picture);
	picture->sheet = sheet;
	const int w = sheet->width, h = sheet->height;
	const size_t n = (size_t)w * h;
	picture->rgb = malloc(3 * n);
	picture->covered = calloc(n, 1);
	picture->solid = malloc(n);
	picture->filled = malloc(sizeof(float) * 3 * n);
	uint8_t *light = malloc(n), *mask = malloc(n), *fringe = malloc(n), *eroded = malloc(n), *scratch = malloc(n);
	if (!picture->rgb || !picture->covered || !picture->solid || !picture->filled || !light || !mask || !fringe || !eroded || !scratch) {
		free(light); free(mask); free(fringe); free(eroded); free(scratch);
		picture_free(picture);
		return character_fail(error, "The drawing does not fit in memory");
	}
	for (size_t p = 0; p < n; p++) {
		const uint8_t *s = sheet->rgb + 3 * p;
		uint8_t lo = s[0] < s[1] ? s[0] : s[1];
		light[p] = lo < s[2] ? lo : s[2];
	}
	memcpy(picture->rgb, sheet->rgb, 3 * n);
	bool ok = picture_covers(picture, sheet, spec, mask, error) && picture_fringe(picture, sheet, light, fringe, error);
	if (ok) {
		memcpy(eroded, sheet->figure, n);
		sheet_erode(eroded, scratch, w, h, PICTURE_SOLID_STEPS);
		for (size_t p = 0; p < n; p++) {
			picture->solid[p] = eroded[p] && !fringe[p];
			mask[p] = picture->solid[p] && !picture->covered[p];
		}
		ok = picture_inpaint(picture->rgb, mask, w, h, picture->filled, error);
	}
	free(light); free(mask); free(fringe); free(eroded); free(scratch);
	if (!ok) picture_free(picture);
	return ok;
}

static void picture_free(picture_t *picture) {
	free(picture->rgb);
	free(picture->covered);
	free(picture->solid);
	free(picture->filled);
	for (int k = 0; k < PICTURE_SOFT_LEVELS; k++) free(picture->soft[k]);
	memset(picture, 0, sizeof *picture);
}

/* Colour of one of the three tints at a sheet position, bilinear and as Sheet._bilinear sums it. */
static bool picture_soft(picture_t *picture, int blur) {
	if (picture->soft[blur]) return true;
	const int w = picture->sheet->width, h = picture->sheet->height;
	const size_t n = (size_t)w * h;
	uint8_t *bytes = malloc(3 * n), *blurred = malloc(3 * n);
	if (!bytes || !blurred) {
		free(bytes);
		free(blurred);
		return false;
	}
	for (size_t p = 0; p < 3 * n; p++) {
		float v = picture->filled[p];
		v = v < 0 ? 0 : v > 255 ? 255 : v;
		bytes[p] = (uint8_t)v;
	}
	bool ok = picture_blur(bytes, blurred, w, h, 3, blur);
	free(bytes);
	if (!ok) {
		free(blurred);
		return false;
	}
	picture->soft[blur] = blurred;
	return true;
}

static bool picture_sample(picture_t *picture, double x, double y, int blur, double rgb[3]) {
	const int w = picture->sheet->width, h = picture->sheet->height;
	if (blur && !picture_soft(picture, blur)) return false;
	x = x - .5, y = y - .5;
	/* A place that is no number reads the first pixel. */
	x = !(x >= 0) ? 0 : x > w - 1.001 ? w - 1.001 : x;
	y = !(y >= 0) ? 0 : y > h - 1.001 ? h - 1.001 : y;
	const int i = (int)y, j = (int)x;
	const double v = y - i, u = x - j;
	const double weight[4] = {(1 - v) * (1 - u), (1 - v) * u, v * (1 - u), v * u};
	const int spot[4][2] = {{i, j}, {i, j + 1}, {i + 1, j}, {i + 1, j + 1}};
	for (int c = 0; c < 3; c++) rgb[c] = 0;
	for (int k = 0; k < 4; k++) {
		size_t at = 3 * ((size_t)spot[k][0] * w + spot[k][1]);
		for (int c = 0; c < 3; c++) {
			double value = blur ? picture->soft[blur][at + c] : picture->filled[at + c];
			rgb[c] += weight[k] * value;
		}
	}
	return true;
}

#endif
