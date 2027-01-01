#ifndef CHARACTER_FACES_H
#define CHARACTER_FACES_H
/* heads.py: the colour of the head and the neck on the atlas, read where each point stands on the three drawings.
 * Each view paints its own part of the surface, up to a cut where it agrees with the next. A smile is drawn at rest first. */
#include "body.h"

#define FACES_FINE 4              /* garments.FINE: samples along each side of a texel. A long texel would show one sample as teeth */
#define FACES_TONE 3              /* sheets.TONE: texels over which light and shade are told from lines */
#define FACES_ALIKE 45            /* garments.ALIKE: colours further apart than that are different cloths, not one in another light */
#define FACES_BLUR .8             /* the drawing is blurred by this many texels of the 256-pixel atlas */
#define FACES_CHEEK .32           /* depth in front of the ear where the face begins, against the head */
#define FACES_OUTER .24           /* distance from the axis up to which the front view leads in any case */
#define FACES_TEMPLE .75          /* head start of the front view above the brows */
#define FACES_FADE .06            /* half the width of the ramp at the edge of the face */
#define FACES_RIM 8               /* sheet pixels at the outline of the hair where paper shines through */
#define FACES_NOSE .02            /* width of the ramp around the side of the nose */
#define FACES_EAR .018            /* the rim of an ear stands this far off the side of the head */
#define FACES_AROUND_LOW .10      /* reach of an ear below its drawn ends */
#define FACES_AROUND_HIGH .04     /* and above them */
#define FACES_BEHIND -.2          /* a triangle of the ear that looks back further than this is its rear */
#define FACES_TURN_LOW .45        /* TURNS = linspace(.45, .95, 6): how far a cheek is turned to the side, where the light of both views is compared */
#define FACES_TURN_HIGH .95
#define FACES_TURNS 6
#define FACES_SKIN .035           /* skin differs from the cheek by this much at most, in its shares of red, green and blue */
#define FACES_LIFT_LOW 1.         /* the least the front view is lightened */
#define FACES_LIFT_HIGH 1.4       /* and the most */
#define FACES_ENOUGH 300          /* samples that make a comparison count */
#define FACES_DIM_ROOT .70        /* light on the rear of an ear, at its root */
#define FACES_DIM_RIM .98         /* and at its rim */
#define FACES_WORN_DECIMALS 5     /* the neck meets the clothes where the rounded points agree */
#define FACES_WELD_DECIMALS 6     /* the rounding that makes the ears of the head agree */
#define FACES_CHANNELS 15         /* per corner: place 3, normal 3, ear 1, rear 1, collar 7 */
#define FACES_COLLAR 8            /* the first collar value: 1 where the neck meets the clothes, then six places on the drawings */
#define FACES_PI 3.141592653589793
#define FACES_CORNERS (3 * 2 * MESH_GROUP_FACES)

typedef struct {
	double axis, half, eye, mouth, jaw, iris[2];
} faces_frame_t;

typedef struct {
	double line, width, upper, lower, outer, colour[3];
} faces_rest_t;

typedef struct {
	vec_t points[MESH_VERTICES], normals[MESH_VERTICES], places[MESH_VERTICES];
	int weld[MESH_VERTICES];
	stand_t stand;
	int faces, head_faces;
	bool ear[2 * MESH_GROUP_FACES], rear[2 * MESH_GROUP_FACES];
	int tri[2 * MESH_GROUP_FACES][3];
	double uv[FACES_CORNERS][2];
	double values[FACES_CORNERS * FACES_CHANNELS];
	double collar[MESH_VERTICES][7];
	double *edge[VIEWS][2];      /* per row of the sheet: the left and the right edge of the front and back views */
	int rows;                    /* rows of the sheet */
	faces_frame_t frame;
	faces_rest_t rest;
	bool rested;
	double rest_tone[3];
	double turns[FACES_TURNS];
	bool lit;
	double light_tone[3], light[FACES_TURNS][3];
} faces_work_t;

/* A chart's planes. Every plane has the samples of the mask's chart; `found` has FACES_CHANNELS values per sample. */
typedef struct {
	plane_t found, rgb[VIEWS], stood[VIEWS], across, ahead, wide_across, wide_ahead, turn, facing, behind, below, clear[VIEWS], colour, body;
	uint8_t *mask;
} faces_chart_t;

static double faces_clip(double v, double lo, double hi) {
	const double t = v < lo ? lo : v;
	return t > hi ? hi : t;
}

/* numpy.maximum and numpy.minimum carry NAN. */
static double faces_max(double a, double b) { return isnan(a) || isnan(b) ? NAN : b > a ? b : a; }
static double faces_min(double a, double b) { return isnan(a) || isnan(b) ? NAN : b < a ? b : a; }

/* The smooth step of heads.py: clip to [0, 1], then t*t*(3 - 2t). */
static double faces_smooth(double t) {
	t = faces_clip(t, 0, 1);
	return t * t * (3 - 2 * t);
}

/* heads._ramp: the smooth step of a value over a width. */
static double faces_ramp(double value, double width) { return faces_smooth(value / width); }

static double faces_mix(double a, double b, double t) { return a + (b - a) * t; }

/* numpy.interp over the rows 0, 1, ..., n-1, clamped at both ends. */
static double faces_rows(const double *values, int n, double y) {
	if (isnan(y)) return NAN;
	if (y < 0) return values[0];
	if (y >= n - 1) return values[n - 1];
	const int j = (int)floor(y);
	const double slope = values[j + 1] - values[j];
	return slope * (y - j) + values[j];
}

/* A sample index from a coordinate, as numpy indexes an array: truncated, and negative from the end. */
static bool faces_index(double v, int n, int *out) {
	if (!(v > -2147483649. && v < 2147483648.)) return false;
	int i = (int)v;
	if (i < 0) i += n;
	if (i < 0 || i >= n) return false;
	*out = i;
	return true;
}

/* drawing[row, column] for heads.repose. Fails where numpy would raise. */
static bool faces_pick(const picture_t *picture, double u, double v, double out[3]) {
	const int w = picture->sheet->width, h = picture->sheet->height;
	int column, row;
	if (!faces_index(u, w, &column) || !faces_index(v, h, &row)) return false;
	const uint8_t *at = picture->rgb + ((size_t)row * w + column) * 3;
	for (int c = 0; c < 3; c++) out[c] = at[c];
	return true;
}

static uint8_t faces_byte(double v) {
	v = faces_clip(v, 0, 255);
	return isnan(v) ? 0 : (uint8_t)floor(v);
}

static double faces_round(double v, int decimals) {
	const double scale = pow(10, decimals);
	return nearbyint(v * scale) / scale;
}

/* The rest of the drawn head: the frame of heads.frame that the expression reads. Fails on a missing value. */
static bool faces_read_frame(const json_t *spec, faces_frame_t *frame, char error[CHARACTER_ERROR]) {
	const json_t *head = json_get(spec, "head"), *front = json_get(head, "front"), *landmarks = json_get(head, "landmarks");
	const json_t *half = json_get(front, "half");
	double axis, eye, jaw, mouth;
	if (!skull_number(json_get(front, "axis"), &axis) || !skull_number(json_get(front, "eyeY"), &eye) ||
	    !skull_number(json_get(front, "jawHalf"), &jaw) || !skull_number(json_at(json_get(landmarks, "mouth"), 1), &mouth) ||
	    !skull_pair(json_get(landmarks, "iris"), frame->iris))
		return character_fail(error, "The head has no axis, eye, jaw, mouth or iris to draw the smile on");
	frame->axis = axis, frame->eye = eye, frame->jaw = jaw, frame->mouth = mouth;
	frame->half = half && half->kind == JSON_STRING && !strcmp(half->string, "right") ? 1 : -1;
	return true;
}

/* The expression of the specification: the lips and the smile. Absent or empty, the drawing is not changed. */
static bool faces_read_rest(const json_t *spec, faces_rest_t *rest, bool *rested, char error[CHARACTER_ERROR]) {
	const json_t *expression = json_get(spec, "expression"), *colour = json_get(expression, "irisColour");
	*rested = skull_truthy(expression);
	if (!*rested) return true;
	if (!skull_number(json_get(expression, "mouthY"), &rest->line) || !skull_number(json_get(expression, "halfWidth"), &rest->width) ||
	    !skull_number(json_get(expression, "upperLip"), &rest->upper) || !skull_number(json_get(expression, "lowerLip"), &rest->lower) ||
	    !skull_number(json_get(expression, "smileHalf"), &rest->outer))
		return character_fail(error, "The expression of the specification has no mouth, lips or smile");
	if (!colour || colour->kind != JSON_ARRAY || colour->count != 3 || !skull_number(json_at(colour, 0), &rest->colour[0]) ||
	    !skull_number(json_at(colour, 1), &rest->colour[1]) || !skull_number(json_at(colour, 2), &rest->colour[2]))
		return character_fail(error, "The iris of the expression has no colour of three values");
	return true;
}

/* heads.repose for one sample. `x` and `y` lie inside the sheet. Fails where the drawing has no pixel. */
static bool faces_repose(const picture_t *picture, const faces_rest_t *rest, double axis, const double iris[2], const double tone[3], double x, double y,
                         double out[3]) {
	const double line = rest->line, width = rest->width, upper = rest->upper, lower = rest->lower, outer = rest->outer;
	const double dx = x - axis, ix = iris[0], iy = iris[1];
	double original[3], colour[3], skin[3], top[3], bottom[3], cheek[3], upper_rgb[3], lower_rgb[3], v[3];
	const double eye = exp(-pow((dx - ix) / 21, 4) - ((y - iy) / 14) * ((y - iy) / 14));
	const double sy = y - .14 * (y - iy) * eye;
	if (!faces_pick(picture, x, sy, original)) return false;
	const double ex = (dx - ix) / 16, ey = (y - iy) - 2 * ex;
	const double arch = pow(1 - faces_min(ex * ex, 1), .67);
	const double above = ey + 5.2 * arch, below = 4 * arch - ey;
	const double opening = faces_smooth(above / 1.5) * faces_smooth(below / 1.5) * faces_smooth((1 - fabs(ex)) / .15);
	const double sclera[3] = {203, 162, 122}, dark[3] = {22, 16, 13};
	const double hyp = hypot(dx - ix, ey + 1);
	const double glint = 80 * exp(-((dx - ix + 2) * (dx - ix + 2) + (ey + 2) * (ey + 2)) / 2);
	for (int c = 0; c < 3; c++) {
		colour[c] = faces_mix(sclera[c], rest->colour[c], faces_smooth((7 - hyp) / 1.4));
		colour[c] = faces_mix(colour[c], dark[c], faces_smooth((4 - hyp) / 1.4));
		colour[c] += glint;
		original[c] = faces_mix(original[c], colour[c], opening * .91);
	}
	const double closed = exp(-(above / 1.7) * (above / 1.7)) * faces_smooth((1.12 - fabs(ex)) / .25);
	const double paint[3] = {.28, .26, .30};
	for (int c = 0; c < 3; c++) original[c] = faces_mix(original[c], tone[c] * paint[c], closed);

	const double u = dx / width, t = y - line;
	const double lip = 1 - faces_smooth((u - .72) / .34);
	const double high = line - upper - 4 - 7 * faces_smooth((u - .55) / .70), low = line + lower + 6;
	if (!faces_pick(picture, x, high + faces_min(0, y - high), top) || !faces_pick(picture, x, low + faces_max(0, y - low), bottom) ||
	    !faces_pick(picture, axis + outer + dx * .17, y, cheek))
		return false;
	const double mixed = faces_smooth((y - high) / (low - high));
	const double band = faces_smooth((u - .65) / .55);
	const double ripple = (sin(x * 5 + y * 3) + sin(y * .95 - x * .64)) * 2.5;
	const double fade = 1 - .16 * exp(-((t - lower - 2) / 4) * ((t - lower - 2) / 4)) * lip;
	const double seam = 3.2 * u * u - .8 * exp(-((u - .34) / .23) * ((u - .34) / .23));
	const double apex = upper * (1 - .80 * u * u) + 1.4 * exp(-((u - .24) / .16) * ((u - .24) / .16));
	const double base = lower * (1 - u * u);
	const double r = t - seam;
	const double shadow = exp(-((r + apex + 2) / 4) * ((r + apex + 2) / 4)) * faces_smooth((1.14 - u) / .2);
	const double umask = faces_smooth((r + apex + 1) / 2) * faces_smooth((1.05 - u) / .11) * faces_smooth((1 - r) / 2);
	const double lmask = faces_smooth((base - r + 1) / 2) * faces_smooth((1 - u) / .23) * faces_smooth((r + 1) / 2);
	const double shade = 1 - .23 * u + .08 * cos(dx * .65);
	const double under = 24 * exp(-((r - 5) / 2.4) * ((r - 5) / 2.4) - (u / .6) * (u / .6));
	const double split = exp(-(r / 1.53) * (r / 1.53)) * faces_smooth((1.08 - u) / .11);
	const double tanned[3] = {.30, .21, .24}, lit_upper[3] = {.88, .73, .69}, lit_lower[3] = {1.09, 1.02, 1.03};
	const double amt = faces_smooth((y - high + 3) / 6) * faces_smooth((low + 5 - y) / 6) * faces_smooth((outer + 7 - dx) / 9);
	for (int c = 0; c < 3; c++) {
		skin[c] = faces_mix(top[c], bottom[c], mixed);
		skin[c] = faces_mix(skin[c], cheek[c], band * .70);
		skin[c] = faces_mix(skin[c], tone[c], .46 * lip);
		skin[c] += ripple;
		skin[c] *= fade;
		skin[c] *= 1 - .16 * shadow;
		upper_rgb[c] = tone[c] * lit_upper[c] * shade;
		lower_rgb[c] = tone[c] * lit_lower[c] * shade;
		lower_rgb[c] += under;
		skin[c] = faces_mix(faces_mix(skin[c], upper_rgb[c], umask), lower_rgb[c], lmask);
		skin[c] = faces_mix(skin[c], tone[c] * tanned[c], split);
		v[c] = faces_mix(original[c], skin[c], amt);
		out[c] = faces_byte(v[c]);
	}
	return true;
}

/* heads._rested: the front view with the smile of the drawing at rest, for one sample at `x`, `y`. */
static bool faces_rest_sample(const faces_work_t *w, const picture_t *picture, double x, double y, double rgb[3], char error[CHARACTER_ERROR]) {
	const faces_frame_t *f = &w->frame;
	const double moved = f->axis + fabs(x - f->axis);
	const double inside_x = faces_clip(moved, 1, picture->sheet->width - 2), inside_y = faces_clip(y, 1, picture->sheet->height - 2);
	double neutral[3];
	if (!faces_repose(picture, &w->rest, f->axis, f->iris, w->rest_tone, inside_x, inside_y, neutral))
		return character_fail(error, "The smile lies outside the drawing");
	const bool use = y > f->eye - 24 && y < f->mouth + 33 && moved - f->axis < f->jaw;
	if (use)
		for (int c = 0; c < 3; c++) rgb[c] = neutral[c];
	return true;
}

/* The cheek colour of heads._rested: the median of thirteen samples beside the eye. */
static bool faces_rest_tone(faces_work_t *w, picture_t *picture, char error[CHARACTER_ERROR]) {
	double cheek[13][3], column[13];
	const faces_frame_t *f = &w->frame;
	for (int k = 0; k < 13; k++)
		if (!picture_sample(picture, f->axis + f->half * (.6 * f->iris[0] + (k - 6)), f->eye + 14, 0, cheek[k]))
			return character_fail(error, "The cheek lies outside the drawing");
	for (int c = 0; c < 3; c++) {
		for (int k = 0; k < 13; k++) column[k] = cheek[k][c];
		w->rest_tone[c] = drawing_median(column, 13);
	}
	return true;
}

/* heads._skin: how surely a colour is the skin of this face, by its hue and not by its light. */
static double faces_skin(const double rgb[3], const double tone[3]) {
	const double sum = rgb[0] + rgb[1] + rgb[2], total = tone[0] + tone[1] + tone[2], light = faces_max(sum, 1);
	double away = 0;
	for (int c = 0; c < 3; c++) {
		const double d = rgb[c] / light - tone[c] / total;
		away += d * d;
	}
	return faces_clip(2 - sqrt(away) / FACES_SKIN, 0, 1) * faces_clip(sum / total / .35 - 1, 0, 1);
}

static void faces_turns(double turns[FACES_TURNS]) {
	const double step = (FACES_TURN_HIGH - FACES_TURN_LOW) / (FACES_TURNS - 1);
	for (int i = 0; i < FACES_TURNS; i++) turns[i] = i * step + FACES_TURN_LOW;
	turns[FACES_TURNS - 1] = FACES_TURN_HIGH;
}

/* Sets `w->light` when the cheek of the front view and of the profile agree enough. Python's _lift. */
static bool faces_lift(faces_work_t *w, const faces_chart_t *c, const uint8_t *cheek, char error[CHARACTER_ERROR]) {
	const plane_t *front = &c->rgb[VIEW_FRONT], *side = &c->rgb[VIEW_SIDE];
	const int count = front->width * front->height;
	const double step = w->turns[1] - w->turns[0];
	int cheeks = 0;
	w->lit = false;
	for (int i = 0; i < count; i++) cheeks += cheek[i] ? 1 : 0;
	if (cheeks < FACES_ENOUGH) return true;
	double *work = malloc(sizeof *work * (3 * (size_t)count + 1));
	uint8_t *bare = calloc((size_t)count + 1, 1);
	if (!work || !bare) {
		free(work), free(bare);
		return character_fail(error, "Out of memory");
	}
	double tone[3];
	for (int ch = 0; ch < 3; ch++) {
		int k = 0;
		for (int i = 0; i < count; i++)
			if (cheek[i]) work[k++] = front->at[(size_t)i * 3 + ch];
		tone[ch] = drawing_median(work, k);
	}
	for (int i = 0; i < count; i++) {
		double f[3], s[3];
		for (int ch = 0; ch < 3; ch++) f[ch] = front->at[(size_t)i * 3 + ch], s[ch] = side->at[(size_t)i * 3 + ch];
		bare[i] = cheek[i] && faces_skin(f, tone) > .5 && faces_skin(s, tone) > .5;
	}
	double xs[FACES_TURNS], ys[3][FACES_TURNS];
	int good = 0;
	for (int t = 0; t < FACES_TURNS; t++) {
		int n = 0;
		for (int i = 0; i < count; i++)
			if (bare[i] && fabs(c->turn.at[i] - w->turns[t]) < step) n++;
		if (n < FACES_ENOUGH) continue;
		for (int ch = 0; ch < 3; ch++) {
			int k = 0;
			for (int i = 0; i < count; i++) {
				if (!(bare[i] && fabs(c->turn.at[i] - w->turns[t]) < step)) continue;
				work[k++] = log(faces_max(side->at[(size_t)i * 3 + ch], 1) / faces_max(front->at[(size_t)i * 3 + ch], 1));
			}
			ys[ch][good] = drawing_median(work, k);
		}
		xs[good++] = w->turns[t];
	}
	if (good) {
		for (int t = 0; t < FACES_TURNS; t++)
			for (int ch = 0; ch < 3; ch++) w->light[t][ch] = faces_clip(exp(drawing_interp(w->turns[t], xs, ys[ch], good)), FACES_LIFT_LOW, FACES_LIFT_HIGH);
		memcpy(w->light_tone, tone, sizeof tone);
		w->lit = true;
	}
	free(work), free(bare);
	return true;
}

/* heads._inside: the place on the front or the back view, kept off its outline. */
static double faces_inside(const faces_work_t *w, view_t view, double x, double y) {
	const double left = faces_rows(w->edge[view][0], w->rows, y), right = faces_rows(w->edge[view][1], w->rows, y);
	const double inner = faces_clip(x, left + FACES_RIM, right - FACES_RIM);
	return inner + faces_clip(.5 * (inner - x), -.7 * FACES_RIM, .7 * FACES_RIM);
}

/* The colour of each view at every sample, and the front view with its smile at rest. */
static bool faces_views(faces_work_t *w, faces_chart_t *c, picture_t *picture, const skull_t *skull, double blur, bool head, char error[CHARACTER_ERROR]) {
	const int count = c->found.width * c->found.height;
	for (int i = 0; i < count; i++) {
		float *at = c->found.at + (size_t)i * FACES_CHANNELS;
		double places[VIEWS][2], spot[VIEWS][2], rgb[VIEWS][3];
		at[0] = (float)fabs(at[0]);
		skull_places(skull, vec(at[0], at[1], at[2]), places);
		spot[VIEW_FRONT][0] = faces_inside(w, VIEW_FRONT, places[VIEW_FRONT][0], places[VIEW_FRONT][1]);
		spot[VIEW_FRONT][1] = places[VIEW_FRONT][1];
		spot[VIEW_SIDE][0] = places[VIEW_SIDE][0];
		spot[VIEW_SIDE][1] = places[VIEW_SIDE][1];
		spot[VIEW_BACK][0] = faces_inside(w, VIEW_BACK, places[VIEW_BACK][0], places[VIEW_BACK][1]);
		spot[VIEW_BACK][1] = places[VIEW_BACK][1];
		for (int v = 0; v < VIEWS; v++)
			if (!picture_sample(picture, spot[v][0], spot[v][1], blur, rgb[v])) return character_fail(error, "The drawing could not be sampled");
		if (head && w->rested && !faces_rest_sample(w, picture, spot[VIEW_FRONT][0], spot[VIEW_FRONT][1], rgb[VIEW_FRONT], error)) return false;
		for (int v = 0; v < VIEWS; v++)
			for (int ch = 0; ch < 3; ch++) c->rgb[v].at[(size_t)i * 3 + ch] = (float)rgb[v][ch];
	}
	return true;
}

/* The facing of the surface towards each view, averaged over a few texels, and the turn from the front to the profile. */
static bool faces_turn(faces_chart_t *c, char error[CHARACTER_ERROR]) {
	const int count = c->found.width * c->found.height;
	for (int i = 0; i < count; i++) {
		const float *at = c->found.at + (size_t)i * FACES_CHANNELS;
		const bool inside = c->mask[i] != 0;
		c->across.at[i] = (float)fabs(at[3]);
		c->ahead.at[i] = at[5];
		c->wide_across.at[i] = inside ? c->across.at[i] : 0;
		c->wide_ahead.at[i] = inside ? c->ahead.at[i] : 0;
	}
	for (int k = 0; k < 2; k++)
		if (!plane_soften(&c->wide_across, FACES_TONE * FACES_FINE, error) || !plane_soften(&c->wide_ahead, FACES_TONE * FACES_FINE, error)) return false;
	for (int i = 0; i < count; i++)
		c->turn.at[i] = (float)(atan2(c->wide_across.at[i], c->wide_ahead.at[i]) / (FACES_PI / 2));
	return true;
}

/* heads.paint: the light of the front view is the light of the profile, per turn. Head only; the neck keeps it. */
static bool faces_light(faces_work_t *w, const faces_chart_t *c, const skull_t *skull, char error[CHARACTER_ERROR]) {
	const int count = c->found.width * c->found.height;
	uint8_t *cheek = calloc((size_t)count + 1, 1);
	if (!cheek) return character_fail(error, "Out of memory");
	const double low = skull_height(skull, skull_mark(skull, "base")[1]), brow = skull_height(skull, skull_mark(skull, "browPeak")[1]);
	for (int i = 0; i < count; i++) {
		const float *at = c->found.at + (size_t)i * FACES_CHANNELS;
		const bool ear = at[6] > .5;
		cheek[i] = c->mask[i] && !ear && c->ahead.at[i] > 0 && at[1] < brow && at[1] > low - FACES_CHEEK / 4;
	}
	const bool ok = faces_lift(w, c, cheek, error);
	free(cheek);
	return ok;
}

/* heads.paint: the front view as light as the profile. Hair, eyes and cloth keep their own light. */
static bool faces_lifted(const faces_work_t *w, faces_chart_t *c, char error[CHARACTER_ERROR]) {
	if (!w->lit) return true;
	plane_t *front = &c->rgb[VIEW_FRONT], bare = {0};
	const int count = front->width * front->height;
	double gains[3][FACES_TURNS];
	if (!plane_make(&bare, front->width, front->height, 1, error)) return false;
	for (int ch = 0; ch < 3; ch++)
		for (int t = 0; t < FACES_TURNS; t++) gains[ch][t] = w->light[t][ch];
	for (int i = 0; i < count; i++) {
		double rgb[3];
		for (int ch = 0; ch < 3; ch++) rgb[ch] = front->at[(size_t)i * 3 + ch];
		bare.at[i] = (float)faces_skin(rgb, w->light_tone);
	}
	for (int k = 0; k < 2; k++)
		if (!plane_soften(&bare, FACES_TONE * FACES_FINE, error)) {
			plane_free(&bare);
			return false;
		}
	for (int i = 0; i < count; i++) {
		const double turn = c->turn.at[i], share = bare.at[i];
		for (int ch = 0; ch < 3; ch++) {
			const double gain = drawing_interp(turn, w->turns, gains[ch], FACES_TURNS);
			float *at = front->at + (size_t)i * 3 + ch;
			*at = (float)(*at * (1 + (gain - 1) * share));
		}
	}
	plane_free(&bare);
	return true;
}

/* heads.paint: the nose, the face and the ears. Each rule fades in, and the profile sees the side of the nose. Sets the facings. */
static void faces_shape(faces_chart_t *c, const skull_t *skull) {
	const double wing = skull_mark(skull, "ala")[0] * skull->scale;
	const double low = skull_height(skull, skull_mark(skull, "base")[1]), high = skull_height(skull, skull_mark(skull, "bridge")[1]);
	const double brow = skull_height(skull, skull_mark(skull, "browPeak")[1]), ear_row = skull_height(skull, skull->ear[1]);
	const int count = c->found.width * c->found.height;
	for (int i = 0; i < count; i++) {
		const float *at = c->found.at + (size_t)i * FACES_CHANNELS;
		const double px = at[0], py = at[1], pz = at[2], across = c->across.at[i], ahead = c->ahead.at[i];
		const double nose = faces_ramp(wing - px, FACES_NOSE) * faces_ramp(py - low, FACES_NOSE) * faces_ramp(high - py, FACES_NOSE);
		const double lead = faces_clip((across - .8 * ahead) / .3, 0, 1) * nose;
		for (int ch = 0; ch < 3; ch++) {
			float *front = c->rgb[VIEW_FRONT].at + (size_t)i * 3 + ch;
			const double side = c->rgb[VIEW_SIDE].at[(size_t)i * 3 + ch];
			*front = (float)(*front + (side - *front) * lead);
		}
		const double face = faces_ramp(pz - FACES_CHEEK + FACES_FADE, 2 * FACES_FADE) * faces_ramp(FACES_OUTER + FACES_FADE - px, 2 * FACES_FADE);
		const double browness = faces_ramp(py - brow, 2 * FACES_FADE);
		double facing = faces_max(ahead + FACES_TEMPLE * browness, ahead + face * faces_max(across + .4 - ahead, 0)), behind = -ahead;
		if (at[6] > .5) facing = -1, behind = -1;
		c->facing.at[i] = (float)facing;
		c->behind.at[i] = (float)behind;
		c->below.at[i] = (float)(faces_ramp(ear_row + 2 * FACES_FADE - py, 2 * FACES_FADE) * (ahead < 0));
	}
}

/* The colour of the ears: their rims show the side of the head, and the rear of an ear shows plain skin. */
static bool faces_ear_colour(faces_chart_t *c, const skull_t *skull, char error[CHARACTER_ERROR]) {
	const int count = c->found.width * c->found.height;
	const plane_t *side = &c->rgb[VIEW_SIDE];
	bool any_rear = false;
	for (int i = 0; i < count; i++) {
		const float *at = c->found.at + (size_t)i * FACES_CHANNELS;
		if (at[6] > .5)
			for (int ch = 0; ch < 3; ch++) c->colour.at[(size_t)i * 3 + ch] = side->at[(size_t)i * 3 + ch];
		any_rear = any_rear || (at[7] > .5 && c->mask[i]);
	}
	if (!any_rear) return true;
	double *work = malloc(sizeof *work * (3 * (size_t)count + 1));
	if (!work) return character_fail(error, "Out of memory");
	double plain[3];
	for (int ch = 0; ch < 3; ch++) {
		int k = 0;
		for (int i = 0; i < count; i++) {
			const float *at = c->found.at + (size_t)i * FACES_CHANNELS;
			if (at[6] > .5 && !(at[7] > .5) && c->mask[i]) work[k++] = side->at[(size_t)i * 3 + ch];
		}
		plain[ch] = drawing_median(work, k);
	}
	free(work);
	for (int i = 0; i < count; i++) {
		const float *at = c->found.at + (size_t)i * FACES_CHANNELS;
		if (!(at[7] > .5)) continue;
		const double root = faces_clip((at[0] - skull_width(skull, at[1])) / (4 * FACES_EAR), 0, 1);
		for (int ch = 0; ch < 3; ch++) c->colour.at[(size_t)i * 3 + ch] = (float)(plain[ch] * (FACES_DIM_ROOT + (FACES_DIM_RIM - FACES_DIM_ROOT) * root));
	}
	return true;
}

/* Index of the first largest of three values, as numpy.argmax. */
static int faces_argmax3(const double v[3]) {
	int best = 0;
	for (int k = 1; k < 3 && !isnan(v[best]); k++)
		if (isnan(v[k]) || v[k] > v[best]) best = k;
	return best;
}

/* A sample column or row of a sheet of n pixels, from a coordinate that may be no number. */
static int faces_clamp_index(double v, int n) {
	if (isnan(v)) v = 0;
	return (int)faces_clip(v, 0, n - 1);
}

/* The neck as the drawing of the whole body shows it, and where nothing worn covers it there. Python's _standing. */
static bool faces_standing(faces_chart_t *c, picture_t *picture, double blur, char error[CHARACTER_ERROR]) {
	const int width = c->found.width, height = c->found.height, count = width * height;
	const plane_t *colours[VIEWS], *facings[VIEWS] = {&c->ahead, &c->across, &c->behind};
	for (int i = 0; i < count; i++) {
		const float *at = c->found.at + (size_t)i * FACES_CHANNELS;
		for (int k = 0; k < VIEWS; k++) {
			const double x = at[FACES_COLLAR + 1 + 2 * k], y = at[FACES_COLLAR + 2 + 2 * k];
			double rgb[3];
			if (!picture_sample(picture, x, y, blur, rgb)) return character_fail(error, "The drawing could not be sampled");
			for (int ch = 0; ch < 3; ch++) c->stood[k].at[(size_t)i * 3 + ch] = (float)rgb[ch];
			const int column = faces_clamp_index(x, picture->sheet->width), row = faces_clamp_index(y, picture->sheet->height);
			const size_t at_pixel = (size_t)row * picture->sheet->width + column;
			c->clear[k].at[i] = picture->solid[at_pixel] && !picture->covered[at_pixel] ? 1 : 0;
		}
	}
	for (int k = 0; k < VIEWS; k++) colours[k] = &c->stood[k];
	if (!plane_join(colours, facings, VIEWS, c->mask, FACES_FINE, NULL, &c->body, error)) return false;
	for (int i = 0; i < count; i++) {
		const float *at = c->found.at + (size_t)i * FACES_CHANNELS;
		const double facing[3] = {c->ahead.at[i], c->across.at[i], c->behind.at[i]};
		const double open = c->clear[faces_argmax3(facing)].at[i];
		double gap = 0;
		for (int ch = 0; ch < 3; ch++) {
			const double d = c->body.at[(size_t)i * 3 + ch] - c->colour.at[(size_t)i * 3 + ch];
			gap += d * d;
		}
		const double alike = faces_clip(2 - sqrt(gap) / FACES_ALIKE, 0, 1), weight = at[FACES_COLLAR] * open * alike;
		for (int ch = 0; ch < 3; ch++) {
			float *colour = c->colour.at + (size_t)i * 3 + ch;
			*colour = (float)(*colour + (c->body.at[(size_t)i * 3 + ch] - *colour) * weight);
		}
	}
	return true;
}

static int faces_int_compare(const void *a, const void *b) {
	const int x = *(const int *)a, y = *(const int *)b;
	return (x > y) - (x < y);
}

/* The vertex of corner k of face f: head faces come first, then neck faces. */
static int faces_vertex(const mesh_t *mesh, const faces_work_t *w, int f, int k) {
	return f < w->head_faces ? mesh->face[GROUP_HEAD][f][k] : mesh->face[GROUP_NECK][f - w->head_faces][k];
}

/* Where the neck meets the clothes, and the places of every point on the three drawings. Python's _collar. */
static void faces_collar(faces_work_t *w, const mesh_t *mesh, const drawing_t *drawn) {
	bool torso[MESH_VERTICES] = {false};
	double worn[MESH_VERTICES][3];
	int count = 0;
	mesh_used(mesh, GROUP_TORSO, torso);
	for (int v = 0; v < mesh->vertices; v++)
		if (torso[v]) {
			for (int k = 0; k < 3; k++) worn[count][k] = faces_round(w->points[v].at[k], FACES_WORN_DECIMALS);
			count++;
		}
	const double *axes = drawn->spec->axes;
	for (int v = 0; v < mesh->vertices; v++) {
		double rounded[3];
		bool meets = false;
		for (int k = 0; k < 3; k++) rounded[k] = faces_round(w->points[v].at[k], FACES_WORN_DECIMALS);
		for (int j = 0; j < count && !meets; j++) meets = worn[j][0] == rounded[0] && worn[j][1] == rounded[1] && worn[j][2] == rounded[2];
		const double x = w->stand.point[v].x, y = w->stand.point[v].y, z = w->stand.point[v].z;
		const double *scale = drawn->scale;
		w->collar[v][0] = meets ? 1 : 0;
		w->collar[v][1] = axes[VIEW_FRONT] + x / scale[VIEW_FRONT];
		w->collar[v][2] = drawn->floor[VIEW_FRONT] - y / scale[VIEW_FRONT];
		w->collar[v][3] = w->stand.toe - z / scale[VIEW_SIDE];
		w->collar[v][4] = drawn->floor[VIEW_SIDE] - y / scale[VIEW_SIDE];
		w->collar[v][5] = axes[VIEW_BACK] - x / scale[VIEW_BACK];
		w->collar[v][6] = drawn->floor[VIEW_BACK] - y / scale[VIEW_BACK];
	}
}

/* Hair stands off the skull, so an ear has no rear. Its fan is the point that most of its rim is joined to. Python's _ears with hair. */
static bool faces_hair_ears(faces_work_t *w, const mesh_t *mesh, const bool rim[MESH_VERTICES], char error[CHARACTER_ERROR]) {
	int ids[3 * 2 * MESH_GROUP_FACES];
	mesh_weld(w->places, mesh->vertices, FACES_WELD_DECIMALS, w->weld);
	for (int way = 1; way >= -1; way -= 2) {
		int n = 0;
		for (int f = 0; f < w->faces; f++) {
			const int a = faces_vertex(mesh, w, f, 0), b = faces_vertex(mesh, w, f, 1), c = faces_vertex(mesh, w, f, 2);
			if (!w->ear[f] || !(way * (w->places[a].x + w->places[b].x + w->places[c].x) > 0)) continue;
			const int corner[3] = {a, b, c};
			for (int k = 0; k < 3; k++)
				if (!rim[corner[k]]) ids[n++] = w->weld[corner[k]];
		}
		if (!n) return character_fail(error, "attempt to get argmax of an empty sequence");
		qsort(ids, (size_t)n, sizeof *ids, faces_int_compare);
		int target = ids[0], most = 0;
		for (int i = 0; i < n;) {
			int j = i;
			while (j < n && ids[j] == ids[i]) j++;
			if (j - i > most) most = j - i, target = ids[i];
			i = j;
		}
		for (int f = 0; f < w->faces; f++) {
			const int a = faces_vertex(mesh, w, f, 0), b = faces_vertex(mesh, w, f, 1), c = faces_vertex(mesh, w, f, 2);
			if (!w->ear[f] || !(way * (w->places[a].x + w->places[b].x + w->places[c].x) > 0)) continue;
			w->ear[f] = w->weld[a] == target || w->weld[b] == target || w->weld[c] == target;
		}
	}
	return true;
}

/* Per face, whether it belongs to an ear, and whether it is the rear of one. Python's _ears. */
static bool faces_ears(faces_work_t *w, const mesh_t *mesh, const skull_t *skull, bool hair, char error[CHARACTER_ERROR]) {
	const double low = skull_height(skull, skull->ear[1]) - FACES_AROUND_LOW, high = skull_height(skull, skull->ear[0]) + FACES_AROUND_HIGH;
	bool rim[MESH_VERTICES];
	for (int v = 0; v < mesh->vertices; v++) {
		const vec_t p = w->places[v];
		rim[v] = fabs(p.x) - skull_width(skull, p.y) > FACES_EAR && p.y > low && p.y < high && fabs(p.z) < .2;
	}
	for (int f = 0; f < w->faces; f++) {
		const int a = faces_vertex(mesh, w, f, 0), b = faces_vertex(mesh, w, f, 1), c = faces_vertex(mesh, w, f, 2);
		w->ear[f] = rim[a] || rim[b] || rim[c];
		w->rear[f] = false;
	}
	if (hair) return faces_hair_ears(w, mesh, rim, error);
	for (int f = 0; f < w->faces; f++) {
		const vec_t a = w->places[faces_vertex(mesh, w, f, 0)], b = w->places[faces_vertex(mesh, w, f, 1)], c = w->places[faces_vertex(mesh, w, f, 2)];
		const vec_t flat = vec_cross(vec_sub(b, a), vec_sub(c, a));
		w->rear[f] = w->ear[f] && flat.z < FACES_BEHIND * vec_length(flat);
	}
	return true;
}

/* The corners of every face: its places, normals, ear flags and collar, and its chart in samples of the atlas. */
static void faces_corners(faces_work_t *w, const mesh_t *mesh, int width) {
	for (int f = 0; f < w->faces; f++)
		for (int k = 0; k < 3; k++) {
			const int c = 3 * f + k, v = faces_vertex(mesh, w, f, k);
			double *value = w->values + (size_t)c * FACES_CHANNELS;
			const bool head = f < w->head_faces;
			w->tri[f][k] = c;
			for (int j = 0; j < 2; j++) w->uv[c][j] = mesh->vertex[v].chart[j] / ATLAS_TEXELS * width * FACES_FINE;
			for (int j = 0; j < 3; j++) value[j] = w->places[v].at[j], value[3 + j] = w->normals[v].at[j];
			value[6] = head && w->ear[f] ? 1 : 0;
			value[7] = head && w->rear[f] ? 1 : 0;
			for (int j = 0; j < 7; j++) value[FACES_COLLAR + j] = w->collar[v][j];
		}
}

/* Planes of one chart. The neck also has the three views of its own drawn spots. */
static bool faces_chart_make(faces_chart_t *c, int width, int height, bool neck, char error[CHARACTER_ERROR]) {
	plane_t *one[] = {&c->across, &c->ahead, &c->wide_across, &c->wide_ahead, &c->turn, &c->facing, &c->behind, &c->below, &c->clear[0], &c->clear[1],
	                  &c->clear[2]};
	for (size_t i = 0; i < sizeof one / sizeof one[0]; i++)
		if (!plane_make(one[i], width, height, 1, error)) return false;
	for (int k = 0; k < VIEWS; k++) {
		if (!plane_make(&c->rgb[k], width, height, 3, error)) return false;
		if (neck && !plane_make(&c->stood[k], width, height, 3, error)) return false;
	}
	return true;
}

static void faces_chart_free(faces_chart_t *c) {
	plane_free(&c->found), plane_free(&c->across), plane_free(&c->ahead), plane_free(&c->wide_across), plane_free(&c->wide_ahead);
	plane_free(&c->turn), plane_free(&c->facing), plane_free(&c->behind), plane_free(&c->below), plane_free(&c->colour), plane_free(&c->body);
	for (int k = 0; k < VIEWS; k++) plane_free(&c->rgb[k]), plane_free(&c->stood[k]), plane_free(&c->clear[k]);
	free(c->mask);
	*c = (faces_chart_t){0};
}

/* Paints one key, the head or the neck, on the atlas. */
static bool faces_key(faces_work_t *w, atlas_t *atlas, picture_t *picture, const skull_t *skull, group_t key, double blur, char error[CHARACTER_ERROR]) {
	const box_t area = canvas_panel(key, atlas->width);
	faces_chart_t c = {0};
	const plane_t *colours[VIEWS] = {&c.rgb[VIEW_FRONT], &c.rgb[VIEW_SIDE], &c.rgb[VIEW_BACK]};
	const plane_t *facings[VIEWS] = {&c.facing, &c.across, &c.behind};
	bool ok = canvas_raster(w->uv, w->values, FACES_CHANNELS, w->tri, w->faces, box_times(area, FACES_FINE), &c.found, &c.mask, error) &&
	          faces_chart_make(&c, c.found.width, c.found.height, key == GROUP_NECK, error) &&
	          faces_views(w, &c, picture, skull, blur, key == GROUP_HEAD, error) && faces_turn(&c, error);
	if (ok && key == GROUP_HEAD) ok = faces_light(w, &c, skull, error);
	ok = ok && faces_lifted(w, &c, error);
	if (ok) {
		faces_shape(&c, skull);
		ok = plane_join(colours, facings, VIEWS, c.mask, FACES_FINE, &c.below, &c.colour, error) && faces_ear_colour(&c, skull, error);
	}
	if (ok && key == GROUP_NECK) ok = faces_standing(&c, picture, blur, error);
	ok = ok && plane_shrink(&c.colour, &c.mask, FACES_FINE, error) && plane_spread(&c.colour, c.mask, atlas->width / 128, error);
	if (ok) canvas_paste(atlas, area, &c.colour, c.mask);
	faces_chart_free(&c);
	return ok;
}

static bool faces_edges(faces_work_t *w, const picture_t *picture, const json_t *head, char error[CHARACTER_ERROR]);

/* Everything the two keys read: the drawn head, the fitted points and the smile. Fails on a drawing or a specification that cannot be read. */
static bool faces_setup(faces_work_t *w, const mesh_t *mesh, const rig_t *rig, const skull_t *skull, const drawing_t *drawn, picture_t *picture,
                        int width, char error[CHARACTER_ERROR]) {
	const json_t *spec = drawn->spec->json, *head = json_get(spec, "head"), *side = json_get(head, "side"), *behind = json_get(side, "behindEar");
	if (!side) return character_fail(error, "The head has no side view");
	if (!skull_mark(skull, "ala") || !skull_mark(skull, "base") || !skull_mark(skull, "bridge") || !skull_mark(skull, "browPeak"))
		return character_fail(error, "The head has no landmarks of the face");
	const bool hair = !behind || (behind->kind == JSON_STRING && !strcmp(behind->string, "hair"));
	mesh_pose(mesh, rig->bind, w->points, w->normals);
	skull_local(mesh, w->points, w->places);
	if (!stand_take(&w->stand, mesh, rig, drawn, error)) return false;
	w->rows = picture->sheet->height;
	faces_turns(w->turns);
	if (!faces_read_rest(spec, &w->rest, &w->rested, error)) return false;
	if (w->rested && (!faces_read_frame(spec, &w->frame, error) || !faces_rest_tone(w, picture, error))) return false;
	if (!faces_edges(w, picture, head, error)) return false;
	w->head_faces = mesh->faces[GROUP_HEAD];
	w->faces = w->head_faces + mesh->faces[GROUP_NECK];
	faces_collar(w, mesh, drawn);
	if (!faces_ears(w, mesh, skull, hair, error)) return false;
	faces_corners(w, mesh, width);
	return true;
}

/* Per view, the edges of the figure on the sheet: what `_inside` reads for the front and the back. */
static bool faces_edges(faces_work_t *w, const picture_t *picture, const json_t *head, char error[CHARACTER_ERROR]) {
	const sheet_t *sheet = picture->sheet;
	const view_t views[2] = {VIEW_FRONT, VIEW_BACK};
	for (int i = 0; i < 2; i++) {
		const view_t view = views[i];
		double axis;
		if (!skull_number(json_get(json_get(head, VIEW_NAMES[view]), "axis"), &axis)) return character_fail(error, "The head has no axis in a view");
		w->edge[view][0] = malloc(sizeof **w->edge * (size_t)sheet->height + 1);
		w->edge[view][1] = malloc(sizeof **w->edge * (size_t)sheet->height + 1);
		if (!w->edge[view][0] || !w->edge[view][1]) return character_fail(error, "Out of memory");
		sheet_edges(sheet, axis, (sheet->heads[view].right - sheet->heads[view].left) / 2., w->edge[view][0], w->edge[view][1]);
	}
	return true;
}

static void faces_free(faces_work_t *w) {
	for (int v = 0; v < VIEWS; v++)
		for (int s = 0; s < 2; s++) free(w->edge[v][s]);
}

/* `paint` of heads.py: the head and the neck on the atlas. Only the panels of the head and the neck change. */
static bool faces_paint(atlas_t *atlas, const mesh_t *mesh, const rig_t *rig, const skull_t *skull, const drawing_t *drawn, picture_t *picture,
                        char error[CHARACTER_ERROR]) {
	if (atlas->width < 1) return character_fail(error, "The atlas has no width");
	faces_work_t *w = calloc(1, sizeof *w);
	if (!w) return character_fail(error, "Out of memory");
	const double blur = FACES_BLUR * ATLAS_TEXELS / atlas->width;
	const bool ok = faces_setup(w, mesh, rig, skull, drawn, picture, atlas->width, error) && faces_key(w, atlas, picture, skull, GROUP_HEAD, blur, error) &&
	                faces_key(w, atlas, picture, skull, GROUP_NECK, blur, error);
	faces_free(w);
	free(w);
	return ok;
}
#endif
