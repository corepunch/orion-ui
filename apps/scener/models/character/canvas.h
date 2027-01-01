#ifndef CHARACTER_CANVAS_H
#define CHARACTER_CANVAS_H
/* Painting on the charts of the atlas: rasterised triangles, the blend of the views and the texels that reach the atlas. sheets.py in Python. */
#include "body.h"

#define CANVAS_ATLAS_SIZE 128                 /* the panel table is in samples of this atlas */
#define CANVAS_VALUES_MAX ((size_t)1 << 28)   /* samples times channels of one plane */
#define CANVAS_TURN .45                       /* Half the difference between two facings over which one view passes into the next. */
#define CANVAS_ALIKE 35                       /* Difference of colour up to which two views show the same thing in another light. */
#define CANVAS_TONE 3                         /* Texels over which light and shade are told from lines. */
#define CANVAS_LINE 1.2                       /* Half width in texels of the joint between the lines of two views. */
#define CANVAS_OWN .12                        /* Price of a texel painted by the view that sees it worse, times the difference. */
#define CANVAS_CUT_REACH 2                    /* Columns a cut may move between two rows. */
#define CANVAS_CUT_STIFF .06                  /* Price of every column a cut moves. */
#define CANVAS_GAP_CAP 150                    /* Colour distances above this cost the same. */
#define CANVAS_INSIDE -1e-6                   /* Barycentric weights down to this still lie inside a triangle. */
#define CANVAS_COVER_FLOOR 1e-6
#define CANVAS_BYTE_MAX 255

/* Pixel boxes on the 128-pixel atlas: left, top, right, bottom, in GROUP_NAMES order. */
static const int CANVAS_PANELS[GROUPS][4] = {
	{0, 0, 50, 116},    /* torso */
	{50, 0, 104, 64},   /* trousers */
	{50, 64, 86, 116},  /* service-arm */
	{0, 116, 50, 128},  /* ankle */
	{50, 116, 112, 128}, /* shoe */
	{104, 36, 119, 64}, /* sole */
	{120, 36, 124, 57}, /* cuff */
	{104, 0, 128, 36},  /* hand */
	{86, 64, 128, 106}, /* head */
	{86, 106, 110, 116}, /* neck */
};

typedef struct {
	const uint8_t *mask;
	const plane_t *cover, *gentle;
	int fine, soft, wide;
} canvas_blend_t;

typedef struct {
	double *gap, *turn;
	uint8_t *cut;
	plane_t lean, lead, low, other;
} canvas_work_t;

static int canvas_reach(double reach) {
	double r = nearbyint(reach);
	return r > 0 ? (int)r : 0;
}

static int canvas_clamp_index(int i, int count) { return i < 0 ? 0 : i >= count ? count - 1 : i; }

static int canvas_span(double value, int low, int high) {
	if (!(value > low)) return low;
	if (!(value < high)) return high;
	return (int)value;
}

static double canvas_clip01(double v) {
	v = v < 0 ? 0 : v;
	return v > 1 ? 1 : v;
}

static uint8_t canvas_byte(float v) {
	if (isnan(v) || v < 0) return 0;
	return v > CANVAS_BYTE_MAX ? CANVAS_BYTE_MAX : (uint8_t)v;
}

static bool plane_make(plane_t *plane, int width, int height, int channels, char error[CHARACTER_ERROR]) {
	*plane = (plane_t){0};
	if (width < 0 || height < 0 || channels < 1) return character_fail(error, "A canvas has no size");
	if (width && height && (size_t)width > CANVAS_VALUES_MAX / ((size_t)height * (size_t)channels)) return character_fail(error, "A canvas is too large");
	size_t count = (size_t)width * (size_t)height * (size_t)channels;
	plane->at = calloc(count ? count : 1, sizeof *plane->at);
	if (!plane->at) return character_fail(error, "Out of memory");
	plane->width = width, plane->height = height, plane->channels = channels;
	return true;
}

static void plane_free(plane_t *plane) {
	free(plane->at);
	*plane = (plane_t){0};
}

static bool canvas_copy(const plane_t *from, plane_t *to, char error[CHARACTER_ERROR]) {
	if (!plane_make(to, from->width, from->height, from->channels, error)) return false;
	memcpy(to->at, from->at, sizeof *to->at * (size_t)from->width * (size_t)from->height * (size_t)from->channels);
	return true;
}

static int canvas_scale(int sample, int width) { return (int)nearbyint((double)sample * width / CANVAS_ATLAS_SIZE); }

static box_t canvas_panel(group_t group, int width) {
	const int *p = CANVAS_PANELS[group];
	return (box_t){canvas_scale(p[0], width), canvas_scale(p[1], width), canvas_scale(p[2], width), canvas_scale(p[3], width)};
}

static box_t box_times(box_t box, int fine) { return (box_t){box.left * fine, box.top * fine, box.right * fine, box.bottom * fine}; }

/* Inverse of a 3x3 matrix by its adjugate. False when it has no inverse. */
static bool canvas_invert(const double m[3][3], double inv[3][3]) {
	double det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
	if (det == 0) return false;
	inv[0][0] = (m[1][1] * m[2][2] - m[1][2] * m[2][1]) / det;
	inv[0][1] = (m[0][2] * m[2][1] - m[0][1] * m[2][2]) / det;
	inv[0][2] = (m[0][1] * m[1][2] - m[0][2] * m[1][1]) / det;
	inv[1][0] = (m[1][2] * m[2][0] - m[1][0] * m[2][2]) / det;
	inv[1][1] = (m[0][0] * m[2][2] - m[0][2] * m[2][0]) / det;
	inv[1][2] = (m[0][2] * m[1][0] - m[0][0] * m[1][2]) / det;
	inv[2][0] = (m[1][0] * m[2][1] - m[1][1] * m[2][0]) / det;
	inv[2][1] = (m[0][1] * m[2][0] - m[0][0] * m[2][1]) / det;
	inv[2][2] = (m[0][0] * m[1][1] - m[0][1] * m[1][0]) / det;
	return true;
}

static void canvas_raster_triangle(const double (*uv)[2], const double *values, int channels, const int *tri, box_t box, plane_t *out, uint8_t *mask) {
	double m[3][3], inv[3][3];
	double lo_x = fmin(fmin(uv[tri[0]][0], uv[tri[1]][0]), uv[tri[2]][0]), hi_x = fmax(fmax(uv[tri[0]][0], uv[tri[1]][0]), uv[tri[2]][0]);
	double lo_y = fmin(fmin(uv[tri[0]][1], uv[tri[1]][1]), uv[tri[2]][1]), hi_y = fmax(fmax(uv[tri[0]][1], uv[tri[1]][1]), uv[tri[2]][1]);
	int x0 = canvas_span(floor(lo_x), box.left, box.right), x1 = canvas_span(ceil(hi_x), box.left, box.right);
	int y0 = canvas_span(floor(lo_y), box.top, box.bottom), y1 = canvas_span(ceil(hi_y), box.top, box.bottom);
	if (x1 <= x0 || y1 <= y0) return;
	for (int k = 0; k < 3; k++) m[k][0] = uv[tri[k]][0], m[k][1] = uv[tri[k]][1], m[k][2] = 1;
	if (!canvas_invert(m, inv)) return;
	int width = box.right - box.left;
	for (int y = y0; y < y1; y++)
		for (int x = x0; x < x1; x++) {
			const double p[3] = {x + .5, y + .5, 1};
			double w[3];
			for (int j = 0; j < 3; j++) w[j] = p[0] * inv[0][j] + p[1] * inv[1][j] + p[2] * inv[2][j];
			if (w[0] < CANVAS_INSIDE || w[1] < CANVAS_INSIDE || w[2] < CANVAS_INSIDE) continue;
			size_t at = (size_t)(y - box.top) * width + (x - box.left);
			mask[at] = 1;
			for (int c = 0; c < channels; c++)
				out->at[at * channels + c] = (float)(w[0] * values[tri[0] * channels + c] + w[1] * values[tri[1] * channels + c] + w[2] * values[tri[2] * channels + c]);
		}
}

static bool canvas_raster(const double (*uv)[2], const double *values, int channels, const int (*faces)[3], int count, box_t box, plane_t *out, uint8_t **mask,
                          char error[CHARACTER_ERROR]) {
	*out = (plane_t){0};
	*mask = NULL;
	int width = box.right - box.left, height = box.bottom - box.top;
	if (width < 0 || height < 0) return character_fail(error, "A canvas box is inside out");
	if (!plane_make(out, width, height, channels, error)) return false;
	*mask = calloc((size_t)width * height + 1, 1);
	if (!*mask) {
		plane_free(out);
		return character_fail(error, "Out of memory");
	}
	for (int f = 0; f < count; f++) canvas_raster_triangle(uv, values, channels, faces[f], box, out, *mask);
	return true;
}

/* Mean over the window of `reach` samples to either side, with the ends repeated. */
static void canvas_mean(const double *in, double *out, int count, int reach) {
	double sum = 0;
	for (int j = -reach; j <= reach; j++) sum += in[canvas_clamp_index(j, count)];
	for (int i = 0; i < count; i++) {
		if (i) sum += in[canvas_clamp_index(i + reach, count)] - in[canvas_clamp_index(i - reach - 1, count)];
		out[i] = sum / (2 * reach + 1);
	}
}

static void canvas_soften_line(float *at, size_t base, size_t step, int count, int reach, double *in, double *out) {
	for (int i = 0; i < count; i++) in[i] = at[base + i * step];
	canvas_mean(in, out, count, reach);
	for (int i = 0; i < count; i++) at[base + i * step] = (float)out[i];
}

/* Columns first, then rows, as sheets.soften does. */
static bool canvas_soften_plane(plane_t *plane, int reach, char error[CHARACTER_ERROR]) {
	if (reach <= 0) return true;
	int width = plane->width, height = plane->height, channels = plane->channels, longest = width > height ? width : height;
	double *in = calloc((size_t)longest + 1, sizeof *in), *out = calloc((size_t)longest + 1, sizeof *out);
	if (!in || !out) {
		free(in), free(out);
		return character_fail(error, "Out of memory");
	}
	for (int x = 0; x < width; x++)
		for (int c = 0; c < channels; c++) canvas_soften_line(plane->at, (size_t)x * channels + c, (size_t)width * channels, height, reach, in, out);
	for (int y = 0; y < height; y++)
		for (int c = 0; c < channels; c++) canvas_soften_line(plane->at, (size_t)y * width * channels + c, channels, width, reach, in, out);
	free(in), free(out);
	return true;
}

static bool plane_soften(plane_t *plane, double reach, char error[CHARACTER_ERROR]) { return canvas_soften_plane(plane, canvas_reach(reach), error); }

/* Cut for the first of two views: `lead` is set where the first view leads. Python's cut. */
static bool canvas_cut(const double *gap, const plane_t *left, const plane_t *right, const uint8_t *mask, int fine, uint8_t *lead,
                       char error[CHARACTER_ERROR]) {
	int width = left->width, height = left->height, count = width * height;
	memset(lead, 0, (size_t)count + 1);
	if (!count) return true;
	double *total = calloc((size_t)count, sizeof *total);
	int *source = calloc((size_t)count, sizeof *source);
	if (!total || !source) {
		free(total), free(source);
		return character_fail(error, "Out of memory");
	}
	for (int y = 0; y < height; y++) {
		double ahead = 0, after = 0;
		double *cost = total + (size_t)y * width;
		for (int x = 0; x < width; x++) {
			size_t i = (size_t)y * width + x;
			double worse = fmin(fmax(right->at[i] - left->at[i], -1), 1) * (mask[i] ? 1 : 0) * CANVAS_OWN / fine;
			cost[x] = ahead;
			ahead += fmax(worse, 0);
		}
		for (int x = width - 1; x >= 0; x--) {
			size_t i = (size_t)y * width + x;
			double worse = fmin(fmax(right->at[i] - left->at[i], -1), 1) * (mask[i] ? 1 : 0) * CANVAS_OWN / fine;
			after += fmax(-worse, 0);
			cost[x] = ((mask[i] ? fmin(gap[i], CANVAS_GAP_CAP) / CANVAS_GAP_CAP : 0) + cost[x]) + after;
		}
	}
	for (int y = 1; y < height; y++)
		for (int x = 0; x < width; x++) {
			double best = 0;
			int best_d = 0;
			bool found = false;
			for (int d = -CANVAS_CUT_REACH; d <= CANVAS_CUT_REACH; d++) {
				int col = x - d;
				if (col < 0 || col >= width) continue;
				double way = total[(size_t)(y - 1) * width + col] + CANVAS_CUT_STIFF * abs(d);
				if (!found || way < best) best = way, best_d = d, found = true;
			}
			total[(size_t)y * width + x] += best;
			source[(size_t)y * width + x] = x - best_d;
		}
	int j = 0;
	for (int x = 1; x < width; x++)
		if (total[(size_t)(height - 1) * width + x] < total[(size_t)(height - 1) * width + j]) j = x;
	for (int y = height - 1; y >= 0; y--) {
		for (int x = 0; x < j; x++) lead[(size_t)y * width + x] = 1;
		j = source[(size_t)y * width + j];
	}
	free(total), free(source);
	return true;
}

static bool canvas_work_make(canvas_work_t *work, int width, int height, char error[CHARACTER_ERROR]) {
	int count = width * height;
	*work = (canvas_work_t){0};
	work->gap = calloc((size_t)count + 1, sizeof *work->gap);
	work->turn = calloc((size_t)count + 1, sizeof *work->turn);
	work->cut = calloc((size_t)count + 1, 1);
	if (!work->gap || !work->turn || !work->cut) return character_fail(error, "Out of memory");
	return plane_make(&work->lean, width, height, 1, error) && plane_make(&work->lead, width, height, 1, error);
}

static void canvas_work_free(canvas_work_t *work) {
	free(work->gap), free(work->turn), free(work->cut);
	plane_free(&work->lean), plane_free(&work->lead), plane_free(&work->low), plane_free(&work->other);
	*work = (canvas_work_t){0};
}

/* Colour of `image` over the mask, softened and divided by the cover. Python's tone. */
static bool canvas_tone(const plane_t *image, const canvas_blend_t *blend, plane_t *out, char error[CHARACTER_ERROR]) {
	int count = image->width * image->height, channels = image->channels;
	if (!plane_make(out, image->width, image->height, channels, error)) return false;
	for (int i = 0; i < count; i++)
		for (int c = 0; c < channels; c++) out->at[(size_t)i * channels + c] = blend->mask[i] ? image->at[(size_t)i * channels + c] : 0;
	if (!canvas_soften_plane(out, blend->wide, error)) return false;
	for (int i = 0; i < count; i++)
		for (int c = 0; c < channels; c++) out->at[(size_t)i * channels + c] = (float)(out->at[(size_t)i * channels + c] / blend->cover->at[i]);
	return true;
}

/* Distance of the two colours after softening by `blend->soft`, per sample. */
static bool canvas_gap(const plane_t *left, const plane_t *right, const canvas_blend_t *blend, double *gap, char error[CHARACTER_ERROR]) {
	plane_t a = {0}, b = {0};
	bool ok = canvas_copy(left, &a, error) && canvas_copy(right, &b, error) && canvas_soften_plane(&a, blend->soft, error) &&
	          canvas_soften_plane(&b, blend->soft, error);
	int count = left->width * left->height, channels = left->channels;
	for (int i = 0; ok && i < count; i++) {
		double sum = 0;
		for (int c = 0; c < channels; c++) {
			double d = (double)a.at[(size_t)i * channels + c] - b.at[(size_t)i * channels + c];
			sum += d * d;
		}
		gap[i] = sqrt(sum);
	}
	plane_free(&a), plane_free(&b);
	return ok;
}

/* The lean of the facings over the mask, with `turn` as the smooth passage between the views. */
static bool canvas_turn(const plane_t *a, const plane_t *b, const canvas_blend_t *blend, canvas_work_t *work, char error[CHARACTER_ERROR]) {
	int count = a->width * a->height;
	for (int i = 0; i < count; i++) work->lean.at[i] = (float)(((double)a->at[i] - b->at[i]) * (blend->mask[i] ? 1 : 0));
	if (!canvas_soften_plane(&work->lean, blend->wide, error)) return false;
	for (int i = 0; i < count; i++) {
		double lean = work->lean.at[i] / blend->cover->at[i];
		double t = canvas_clip01(lean / (2 * CANVAS_TURN) + .5);
		work->turn[i] = t * t * (3 - 2 * t);
	}
	return true;
}

/* One view joined after the ones before it: Python's loop body of join. */
static bool canvas_join_step(const canvas_blend_t *blend, const plane_t *left, const plane_t *right, const plane_t *a, const plane_t *b, const plane_t *cur,
                             plane_t *next, char error[CHARACTER_ERROR]) {
	int width = cur->width, height = cur->height, channels = cur->channels, count = width * height;
	canvas_work_t work;
	plane_t low = {0}, other = {0};
	if (!canvas_work_make(&work, width, height, error)) goto fail;
	if (!canvas_gap(left, right, blend, work.gap, error) || !canvas_turn(a, b, blend, &work, error)) goto fail;
	if (!canvas_cut(work.gap, a, b, blend->mask, blend->fine, work.cut, error)) goto fail;
	for (int i = 0; i < count; i++) work.lead.at[i] = work.cut[i];
	if (!canvas_soften_plane(&work.lead, blend->soft, error) || !canvas_tone(cur, blend, &low, error) || !canvas_tone(right, blend, &other, error)) goto fail;
	for (int i = 0; i < count; i++) {
		double t = work.turn[i], lead = work.lead.at[i];
		lead = fmin(fmax(lead, canvas_clip01(4 * t - 3)), canvas_clip01(4 * t));
		lead = lead + (t - lead) * (blend->gentle ? blend->gentle->at[i] : 0);
		double sum = 0;
		for (int c = 0; c < channels; c++) {
			double d = (double)low.at[(size_t)i * channels + c] - other.at[(size_t)i * channels + c];
			sum += d * d;
		}
		double apart = canvas_clip01((sqrt(sum) - CANVAS_ALIKE) / CANVAS_ALIKE);
		double shade = t + (lead - t) * apart;
		for (int c = 0; c < channels; c++) {
			size_t k = (size_t)i * channels + c;
			double lo = low.at[k], ot = other.at[k];
			next->at[k] = (float)((((cur->at[k] - lo) * lead + (right->at[k] - ot) * (1 - lead)) + lo * shade) + ot * (1 - shade));
		}
	}
	canvas_work_free(&work);
	plane_free(&low), plane_free(&other);
	return true;
fail:
	canvas_work_free(&work);
	plane_free(&low), plane_free(&other);
	return false;
}

static bool canvas_cover(const uint8_t *mask, int width, int height, int wide, plane_t *cover, char error[CHARACTER_ERROR]) {
	if (!plane_make(cover, width, height, 1, error)) return false;
	int count = width * height;
	for (int i = 0; i < count; i++) cover->at[i] = mask[i] ? 1 : 0;
	if (!canvas_soften_plane(cover, wide, error)) return false;
	for (int i = 0; i < count; i++) cover->at[i] = (float)fmax(cover->at[i], CANVAS_COVER_FLOOR);
	return true;
}

static bool plane_join(const plane_t *const *colours, const plane_t *const *facings, int views, const uint8_t *mask, int fine, const plane_t *gentle, plane_t *out,
                       char error[CHARACTER_ERROR]) {
	*out = (plane_t){0};
	if (views < 1 || fine < 1) return character_fail(error, "A chart needs a view and a texel of samples");
	int width = colours[0]->width, height = colours[0]->height;
	for (int v = 0; v < views; v++)
		if (colours[v]->width != width || colours[v]->height != height || facings[v]->width != width || facings[v]->height != height)
			return character_fail(error, "The views of a chart differ in size");
	if (gentle && (gentle->width != width || gentle->height != height)) return character_fail(error, "The gentle mask differs in size");
	plane_t cover = {0}, cur = {0};
	if (!canvas_cover(mask, width, height, canvas_reach(CANVAS_TONE * fine), &cover, error)) goto fail;
	canvas_blend_t blend = {mask, &cover, gentle, fine, canvas_reach(CANVAS_LINE * fine), canvas_reach(CANVAS_TONE * fine)};
	if (!canvas_copy(colours[0], &cur, error)) goto fail;
	for (int v = 0; v + 1 < views; v++) {
		plane_t next = {0};
		if (!plane_make(&next, width, height, cur.channels, error) || !canvas_join_step(&blend, colours[v], colours[v + 1], facings[v], facings[v + 1], &cur, &next, error)) {
			plane_free(&next);
			goto fail;
		}
		plane_free(&cur);
		cur = next;
	}
	plane_free(&cover);
	*out = cur;
	return true;
fail:
	plane_free(&cover), plane_free(&cur);
	return false;
}

static bool plane_shrink(plane_t *colour, uint8_t **mask, int fine, char error[CHARACTER_ERROR]) {
	if (fine < 1) return character_fail(error, "A chart shrinks by a whole number of samples");
	if (colour->width % fine || colour->height % fine) return character_fail(error, "A chart does not shrink evenly");
	int width = colour->width / fine, height = colour->height / fine, channels = colour->channels, texels = width * height;
	plane_t small = {0};
	if (!plane_make(&small, width, height, channels, error)) return false;
	uint8_t *kept = calloc((size_t)texels + 1, 1);
	int *hit = calloc((size_t)texels + 1, sizeof *hit);
	double *total = calloc((size_t)texels * channels + 1, sizeof *total);
	if (!kept || !hit || !total) {
		free(kept), free(hit), free(total), plane_free(&small);
		return character_fail(error, "Out of memory");
	}
	for (int y = 0; y < colour->height; y++)
		for (int x = 0; x < colour->width; x++) {
			size_t i = (size_t)y * colour->width + x, t = (size_t)(y / fine) * width + x / fine;
			if (!(*mask)[i]) continue;
			hit[t]++;
			for (int c = 0; c < channels; c++) total[t * channels + c] += colour->at[i * channels + c];
		}
	for (int t = 0; t < texels; t++) {
		double n = hit[t] > 1 ? hit[t] : 1;
		for (int c = 0; c < channels; c++) small.at[(size_t)t * channels + c] = (float)(total[(size_t)t * channels + c] / n);
		kept[t] = hit[t] > 0;
	}
	free(hit), free(total);
	plane_free(colour);
	free(*mask);
	*colour = small;
	*mask = kept;
	return true;
}

/* Extends the painted texels into their neighbours, one shift at a time. */
static bool plane_spread(plane_t *colour, uint8_t *mask, int steps, char error[CHARACTER_ERROR]) {
	int width = colour->width, height = colour->height, channels = colour->channels, count = width * height;
	uint8_t *take = calloc((size_t)count + 1, 1);
	if (!take) return character_fail(error, "Out of memory");
	for (int s = 0; s < steps; s++)
		for (int k = 0; k < 4; k++) {
			static const int SHIFT[4][2] = {{1, 0}, {-1, 0}, {1, 1}, {-1, 1}};
			int shift = SHIFT[k][0], axis = SHIFT[k][1];
			memset(take, 0, (size_t)count + 1);
			for (int y = 0; y < height; y++)
				for (int x = 0; x < width; x++) {
					size_t i = (size_t)y * width + x;
					int sy = axis == 0 ? y - shift : y, sx = axis == 1 ? x - shift : x;
					if (mask[i] || sy < 0 || sy >= height || sx < 0 || sx >= width || !mask[(size_t)sy * width + sx]) continue;
					size_t from = (size_t)sy * width + sx;
					take[i] = 1;
					for (int c = 0; c < channels; c++) colour->at[i * channels + c] = colour->at[from * channels + c];
				}
			for (int i = 0; i < count; i++) mask[i] |= take[i];
		}
	free(take);
	return true;
}

static void canvas_paste(atlas_t *atlas, box_t box, const plane_t *colour, const uint8_t *mask) {
	if (colour->channels < 3) return;
	for (int y = 0; y < colour->height; y++)
		for (int x = 0; x < colour->width; x++) {
			int px = box.left + x, py = box.top + y;
			size_t i = (size_t)y * colour->width + x;
			if (px < 0 || py < 0 || px >= atlas->width || py >= atlas->width || (mask && !mask[i])) continue;
			for (int c = 0; c < 3; c++) atlas->rgb[((size_t)py * atlas->width + px) * 3 + c] = canvas_byte(colour->at[i * colour->channels + c]);
		}
}
#endif
