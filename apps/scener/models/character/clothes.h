#ifndef CHARACTER_CLOTHES_H
#define CHARACTER_CLOTHES_H
/* garments.py: the colour of the clothes, the legs and the hands on the atlas. Trousers, ankles, shoes and soles are painted whole.
 * The torso, the sleeves and the cuffs are painted where their masks are set. The hands are the shades of the base in the colour of the drawn hand. */
#include "body.h"

enum {
	GARMENTS_FINE = 4,             /* samples along each side of a texel. A long texel would show one sample as teeth */
	GARMENTS_LEVELS = 160,         /* cross sections that measure the outline of a leg */
	GARMENTS_LEG_SPAN = 140,       /* sheet pixels searched sideways for the run of a leg */
	GARMENTS_LEG_READ = 128,       /* sheet pixels searched for the edges of the legs in the profile */
	GARMENTS_LEG_HEM = 3,          /* rows below the hem of the shorts where the legs start */
	GARMENTS_LEG_SHOE = 8,         /* rows above the shoe at which the legs end in the profile */
	GARMENTS_FORK_FADE = 24,       /* rows above the fork over which the shadow of the trunk is kept out of the legs */
	GARMENTS_FORK_SPAN = 40,       /* rows over which that shadow fades out */
	GARMENTS_POWER = 4,            /* views are weighted by their facing to this power */
	GARMENTS_BOOT_WALL = 3,        /* rows that the boot stays above the floor */
	GARMENTS_CHEEK = 13,           /* drawn colours across the cheek that make the tone of the skin */
	GARMENTS_CHEEK_REACH = 6,      /* ... this many on either side of the middle */
	GARMENTS_CHEEK_DROP = 14,      /* rows below the eye at which the cheek is read */
	GARMENTS_WRIST = 22,           /* the hand lies this far past the end of the arm, in sheet pixels */
	GARMENTS_WRIST_RADIUS = 12,    /* and the radius that gives its colour, in sheet pixels */
	GARMENTS_KEY = 64,             /* room for the name of a hand array in base.bin */
	GARMENTS_OUTLINE = GARMENTS_LEVELS - 2,  /* levels between the first and the last of the outline */
};
#define GARMENTS_PI 3.14159265358979323846
#define GARMENTS_ATLAS_SAMPLES 256  /* skin.uv is the chart over this many texels, and the panels are read at this size first */
#define GARMENTS_BLUR .9            /* half a texel of the 256-pixel atlas covers about one sheet pixel */
#define GARMENTS_SEEN_FLOOR .004    /* a view that sees nothing still counts a little */
#define GARMENTS_WEIGHT_FLOOR 1e-9
#define GARMENTS_RANGE_FLOOR 1e-6   /* the range of a leg is at least this wide */
#define GARMENTS_HEM_SHARE .61      /* the legs of shorts are read this far from the axis, against the hem */
#define GARMENTS_LONG_SHARE .56     /* the same for trousers */
#define GARMENTS_ASIDE_LOW .03      /* a leg is read from this share across */
#define GARMENTS_ASIDE_SPAN .94     /* and over this share of its width */
#define GARMENTS_LEG_DEPTH .47      /* half the depth of a leg, against its width */
#define GARMENTS_BOOT_TOP .96       /* the sole is read from this share of the boot */
#define GARMENTS_BOOT_DEPTH .035    /* over this share of the boot */
#define GARMENTS_SOLE_LIGHT .72     /* the sole is darker than the boot */
#define GARMENTS_BOOT_STEP .2       /* shares of the foot at which the boot shades change */
#define GARMENTS_BOOT_TOE .685
#define GARMENTS_BOOT_LIGHT_HEEL .6
#define GARMENTS_BOOT_LIGHT_TOE .98
#define GARMENTS_BOOT_DARK .02
#define GARMENTS_CHEEK_IRIS .6     /* the cheek lies this share of the iris from the axis */
#define GARMENTS_SHADE 9            /* sheet pixels below the armpit where the arm throws its shadow on the trunk */
#define GARMENTS_HEM 7              /* the same under a short sleeve, where paper parts the arm from the trunk */
#define GARMENTS_STRIP_FROM 2       /* the cloth beside the flank that gives its colour, in sheet pixels inside its edge */
#define GARMENTS_STRIP_COUNT 7      /* and the number of places read there */
#define GARMENTS_PLAIN 17           /* rows over which folds are taken out of that colour. Its hems and stripes stay sharp */
#define GARMENTS_FOLD_REACH 7       /* reach of a fold on the flank in sheet pixels */
#define GARMENTS_FOLD_LIGHT .16     /* the most a fold may lighten or darken */
#define GARMENTS_TEAR 13            /* how far folds may shift the drawn edge of a panel, in sheet pixels */
#define GARMENTS_CLEAR 4            /* cloth beside a panel is read this far from its edge, in sheet pixels */
#define GARMENTS_SEAM .035          /* reach of that passage over the shoulder seam, against the length of the chart */
#define GARMENTS_ALIKE 45           /* colours further apart than that are different cloths, not one in another light */
#define GARMENTS_CAP 12             /* width over which the profile takes over on a bare shoulder, in sheet pixels */
#define GARMENTS_CAP_FADE 4         /* the same over the height and the depth of the cap */
#define GARMENTS_FADE 24            /* sheet pixels under the armpit over which the shadow of the arm grows to its full width */
#define GARMENTS_INSIDE 7           /* distance to the outline of the shoulder, where the colour is mixed with paper */
#define GARMENTS_FADEIN 10          /* sheet pixels over which the cloth in view passes into the mean on the flank */
#define GARMENTS_STEADY 8           /* rows over which the traced edge of the trunk is evened out */
#define GARMENTS_BAND_REACH 36      /* sheet pixels from the middle of a band to where its pull ends */
#define GARMENTS_BAND_FALL 20       /* and the sheet pixels over which that pull fades */
#define GARMENTS_TORSO_BLUR .6      /* the colour of the trunk is read at this share of the blur */
#define GARMENTS_EDGE_REACH 1       /* rows over which the cut of a painted edge is smoothed */
#define GARMENTS_EDGE_PAD 3         /* and the median over the rows of the found edge */
#define GARMENTS_SIDE_READ 1.5      /* sheet pixels either side of a painted edge, where its dark line is read */
#define GARMENTS_EDGE 2.5           /* sheet pixels between a sampled point and the edge of the arm */
#define GARMENTS_INK 5              /* half width of the drawn shadow between a spread arm and the trunk, in sheet pixels */
#define GARMENTS_JOIN 8             /* sheet pixels past the armhole over which the sleeve begins to wrap the arm */
#define GARMENTS_SHY .5             /* what the profile gives up under a short hem, where the shadow of the sleeve frames the arm */
#define GARMENTS_ALONG 97           /* places along a spread arm where its middle and its width are read */
#define GARMENTS_CLEAR_HEM .008     /* skin is read this far below a hem, clear of its drawn line, in metres */
#define GARMENTS_DARK_LOW .22       /* light on the arm deep inside a sleeve */
#define GARMENTS_DARK_HIGH .48      /* and where it leaves the hem */
#define GARMENTS_SHADOW .045        /* the sleeve throws its shadow this far down the arm, in metres */
#define GARMENTS_STRETCH .08        /* length of the sleeve above its hem that takes up a hem lower than drawn, in metres */
enum { CLOTHES_TRACE_TRUNK, CLOTHES_TRACE_INNER, CLOTHES_TRACE_OUTER };

/* Traced edges of one view and way, as sheet rows: the trunk edge, the inner edge of the arm and the outline. */
typedef struct {
	int rows;
	double *x, *trunk, *inner, *outer; /* x is the sheet row of each value */
} clothes_traced_t;

/* A painted panel with a path on the drawing. Its cut moves the drawn edge by `shift` on each row. */
typedef struct {
	view_t view;
	int count;
	double *x, *y;       /* the path, top to bottom */
	double mean;         /* of x */
	int rows;
	double *row, *shift; /* the rows it covers, and the shift of each */
} clothes_edge_t;

/* A band drawn across the trunk: its middle on the front and the back, at the sides of the sleeve, and its path across the trunk. */
typedef struct {
	double front, back, side[3];
	int count[2];
	double *trunk[2], *grid[2];
} clothes_band_t;

/* garments.py `_opening`: the distance of every point below the hem of an open sleeve, and the hem and inner rings with the arm in them. */
typedef struct {
	int vertices;
	double late, low, hem_max, inner_min; /* how far the cloth runs past the hem, and the lowest point of the arm in it */
	double *below;                        /* per vertex, distance below the hem */
	double (*along)[3];                   /* per vertex, direction of the middle line where the point stands */
	bool *hem, *inner;                    /* per vertex, on the hem ring and on the inner ring */
} clothes_open_t;

/* The arm as the sleeve reads it: the middle line at ALONG stations, and the section at each station. */
typedef struct {
	double line[GARMENTS_ALONG][3], outward[GARMENTS_ALONG][3], half[GARMENTS_ALONG], depth[GARMENTS_ALONG], way[GARMENTS_ALONG][2];
} clothes_wrap_t;

typedef struct {
	const mesh_t *mesh;
	const rig_t *rig;
	const arm_t *arm;
	const spec_t *spec;
	const drawing_t *drawn;
	const sheet_t *sheet;
	picture_t *picture;
	double blur;                       /* of the colours read from the drawing */
	int width;                         /* of the atlas */
	double top, fork, knee, opening;   /* heights of the seat, the fork, the knee and the ankle */
	double *front_in, *front_out, *back_in, *back_out, *side_front, *side_rear; /* per row of the sheet */
	double *level;                     /* the outline levels of the legs, ascending */
	double *low[2], *high[2];          /* across and along the outline at each level */
	vec_t *bind;                       /* the mesh in the bind pose */
	double (*uv)[2];                   /* chart in samples of the atlas, as Python's skin.uv * width */
	double *values;                    /* vertex values of one raster: four per vertex for legs, six for the torso and sleeves */
	plane_t legs[2];                   /* trousers and ankle: share round the leg, height, and the shares across and along */
	stand_t *stand;                    /* the standing body, where the torso is read */
	clothes_open_t *open;              /* the open sleeve, if any: the hem and the arm inside it */
	double armpit, toe, covered;       /* height of the armpit and of the toe, and the hem of a short sleeve */
	bool has_covered, bare, stripe_on;
	double inside[VIEWS];              /* inset of the stripe, per view */
	clothes_traced_t traced[VIEWS][2]; /* per view, the ways -1 and 1 */
	int *ridge[VIEWS];                 /* per column, the top of the shoulder */
	double *plain[VIEWS][2];           /* per row, the colour beside each flank, channel by channel */
	double *plain_rows;                /* row + .5 of each row of the sheet */
	clothes_edge_t *edge;
	int edges;
	clothes_band_t *band;
	int bands;
	double stripe_half, stripe_end;
	double *stripe_x, *stripe_y;       /* path of the stripe, top to bottom */
	int stripes;
} clothes_t;

/* numpy.linspace(0, 2, ALONG)[i]. */
static double clothes_station(int i) { return i * (2.0 / (GARMENTS_ALONG - 1)); }

/* garments.py `_opening`: the ring ids of a name on both sides, and the vertices that share a rounded place with one of them. */
static int clothes_ring_flags(const clothes_t *c, const char *name, bool *flags, int *ids) {
	const int n = c->mesh->vertices;
	int k = 0;
	for (int side = 0; side < 2; side++) {
		const list_t *ring = mesh_side(c->mesh, name, side == 0);
		if (ring)
			for (int i = 0; i < ring->count; i++) ids[k++] = ring->at[i];
	}
	for (int v = 0; v < n; v++) {
		const vec_t p = c->stand->point[v];
		const double q[3] = {nearbyint(p.x * 1e5), nearbyint(p.y * 1e5), nearbyint(p.z * 1e5)};
		flags[v] = false;
		for (int i = 0; i < k && !flags[v]; i++) {
			const vec_t r = c->stand->point[ids[i]];
			flags[v] = nearbyint(r.x * 1e5) == q[0] && nearbyint(r.y * 1e5) == q[1] && nearbyint(r.z * 1e5) == q[2];
		}
	}
	return k;
}

static double clothes_max(double a, double b) { return a != a || b != b ? NAN : a > b ? a : b; } /* numpy.maximum keeps NaN */
static double clothes_clip(double v, double lo, double hi) { return v != v ? v : v < lo ? lo : v > hi ? hi : v; }

/* numpy.interp for ascending xs: clamped outside, and the segment that holds x. */
static double clothes_interp(double x, const double *xs, const double *ys, int n) {
	if (x != x) return NAN;
	if (x < xs[0]) return ys[0];
	if (x >= xs[n - 1]) return ys[n - 1];
	int lo = 0, hi = n - 1;
	while (hi - lo > 1) {
		const int mid = (lo + hi) / 2;
		if (xs[mid] <= x) lo = mid;
		else hi = mid;
	}
	const double slope = (ys[lo + 1] - ys[lo]) / (xs[lo + 1] - xs[lo]);
	return slope * (x - xs[lo]) + ys[lo];
}

/* np.clip(v.astype(int), 0, count - 1). NaN and negative places read the first row. */
static int clothes_row(double v, int count) {
	if (!(v >= 0)) return 0;
	if (v >= count - 1) return count - 1;
	return (int)v;
}

/* Value i of numpy.linspace(low, high, GARMENTS_LEVELS). Numpy computes it as i * step + low. */
static double clothes_level(double low, double high, int i) {
	const double step = (high - low) / (GARMENTS_LEVELS - 1);
	return i * step + low;
}

static void clothes_open_free(clothes_open_t *o);

static void clothes_free(clothes_t *c) {
	for (int k = 0; k < 2; k++) plane_free(&c->legs[k]), free(c->low[k]), free(c->high[k]);
	free(c->front_in), free(c->front_out), free(c->back_in), free(c->back_out), free(c->side_front), free(c->side_rear);
	free(c->level), free(c->bind), free(c->uv), free(c->values);
	for (int v = 0; v < VIEWS; v++) {
		free(c->ridge[v]);
		for (int w = 0; w < 2; w++) {
			clothes_traced_t *t = &c->traced[v][w];
			free(t->x), free(t->trunk), free(t->inner), free(t->outer);
			free(c->plain[v][w]);
		}
	}
	for (int i = 0; i < c->edges; i++) free(c->edge[i].x), free(c->edge[i].y), free(c->edge[i].row), free(c->edge[i].shift);
	for (int b = 0; b < c->bands; b++)
		for (int k = 0; k < 2; k++) free(c->band[b].trunk[k]), free(c->band[b].grid[k]);
	free(c->edge), free(c->band), free(c->stripe_x), free(c->stripe_y), free(c->plain_rows), free(c->stand), clothes_open_free(c->open);
	memset(c, 0, sizeof *c);
}

static bool clothes_take(clothes_t *c, const mesh_t *mesh, const rig_t *rig, const arm_t *arm, picture_t *picture, int width, char error[CHARACTER_ERROR]) {
	memset(c, 0, sizeof *c);
	c->mesh = mesh, c->rig = rig, c->arm = arm, c->drawn = arm->body->drawn, c->spec = c->drawn->spec, c->sheet = c->drawn->sheet;
	c->picture = picture, c->width = width, c->blur = GARMENTS_BLUR * GARMENTS_ATLAS_SAMPLES / width;
	const int rows = c->sheet->height;
	double **lines[] = {&c->front_in, &c->front_out, &c->back_in, &c->back_out, &c->side_front, &c->side_rear};
	for (size_t k = 0; k < sizeof lines / sizeof lines[0]; k++) {
		*lines[k] = calloc((size_t)rows + 1, sizeof **lines[k]);
		if (!*lines[k]) return character_fail(error, "Out of memory");
	}
	c->level = calloc(GARMENTS_OUTLINE, sizeof *c->level);
	c->low[0] = calloc(GARMENTS_OUTLINE, sizeof *c->low[0]), c->low[1] = calloc(GARMENTS_OUTLINE, sizeof *c->low[1]);
	c->high[0] = calloc(GARMENTS_OUTLINE, sizeof *c->high[0]), c->high[1] = calloc(GARMENTS_OUTLINE, sizeof *c->high[1]);
	c->bind = calloc((size_t)mesh->vertices + 1, sizeof *c->bind);
	c->uv = calloc((size_t)mesh->vertices + 1, sizeof *c->uv);
	c->values = calloc((size_t)mesh->vertices * 6 + 1, sizeof *c->values);
	if (!c->level || !c->low[0] || !c->low[1] || !c->high[0] || !c->high[1] || !c->bind || !c->uv || !c->values) return character_fail(error, "Out of memory");
	return true;
}

/* Faces of a group whose mean x lies on the left side of the body. */
static int clothes_left_faces(const clothes_t *c, group_t group, int (*out)[3]) {
	int count = 0;
	for (int f = 0; f < c->mesh->faces[group]; f++) {
		const int *tri = c->mesh->face[group][f];
		if ((c->bind[tri[0]].x + c->bind[tri[1]].x + c->bind[tri[2]].x) / 3 > 0) {
			out[count][0] = tri[0], out[count][1] = tri[1], out[count][2] = tri[2];
			count++;
		}
	}
	return count;
}

/* The trouser and ankle charts of leg_places: the colour of every sample, spread over its texels. */
static bool clothes_leg_rasters(clothes_t *c, const double *around, char error[CHARACTER_ERROR]) {
	static const group_t KEYS[2] = {GROUP_TROUSERS, GROUP_ANKLE};
	const int fine = c->width * GARMENTS_FINE;
	const mesh_t *mesh = c->mesh;
	mesh_pose(mesh, c->rig->bind, c->bind, NULL);
	for (int v = 0; v < mesh->vertices; v++)
		for (int k = 0; k < 2; k++) c->uv[v][k] = mesh->vertex[v].chart[k] / GARMENTS_ATLAS_SAMPLES * fine;
	for (int k = 0; k < 2; k++) {
		const group_t group = KEYS[k];
		const box_t panel = canvas_panel(group, GARMENTS_ATLAS_SAMPLES), box = canvas_panel(group, fine);
		const double left = panel.left, right = panel.right;
		int (*faces)[3] = calloc((size_t)mesh->faces[group] + 1, sizeof *faces);
		uint8_t *mask = NULL;
		if (!faces) return character_fail(error, "Out of memory");
		const int count = clothes_left_faces(c, group, faces);
		for (int v = 0; v < mesh->vertices; v++) {
			c->values[4 * v] = (around[v] - left) / (right - left);
			c->values[4 * v + 1] = c->bind[v].x, c->values[4 * v + 2] = c->bind[v].y, c->values[4 * v + 3] = c->bind[v].z;
		}
		bool ok = canvas_raster(c->uv, c->values, 4, faces, count, box, &c->legs[k], &mask, error);
		free(faces);
		if (ok) ok = plane_spread(&c->legs[k], mask, fine / 32, error);
		free(mask);
		if (!ok) return false;
	}
	return true;
}

/* Mean height of a ring of the mesh in the bind pose. */
static bool clothes_ring_mean(const clothes_t *c, const char *name, double *out, char error[CHARACTER_ERROR]) {
	const list_t *ring = mesh_section(c->mesh, name);
	if (!ring || !ring->count) return character_fail(error, "The body has no rings at the seat, the thighs and the knees");
	double sum = 0;
	for (int i = 0; i < ring->count; i++) sum += c->bind[ring->at[i]].y;
	*out = sum / ring->count;
	return true;
}

/* The outline of both legs: for every level, the lowest and the highest place across and along it. */
static bool clothes_outline(clothes_t *c, char error[CHARACTER_ERROR]) {
	static const group_t KEYS[2] = {GROUP_TROUSERS, GROUP_ANKLE};
	int total = 0;
	for (int k = 0; k < 2; k++) total += c->mesh->faces[KEYS[k]];
	int (*faces)[3] = calloc((size_t)total + 1, sizeof *faces);
	if (!faces) return character_fail(error, "Out of memory");
	int count = 0;
	for (int k = 0; k < 2; k++) count += clothes_left_faces(c, KEYS[k], faces + count);
	if (!count) return free(faces), character_fail(error, "The body has no trousers on the left side");
	double floor_y = INFINITY, top_y = -INFINITY;
	for (int f = 0; f < count; f++)
		for (int e = 0; e < 3; e++) floor_y = fmin(floor_y, c->bind[faces[f][e]].y), top_y = fmax(top_y, c->bind[faces[f][e]].y);
	for (int j = 0; j < GARMENTS_OUTLINE; j++) {
		c->level[j] = clothes_level(floor_y, top_y, j + 1);
		c->low[0][j] = c->low[1][j] = c->high[0][j] = c->high[1][j] = NAN;
	}
	for (int f = 0; f < count; f++)
		for (int e = 0; e < 3; e++) {
			const vec_t a = c->bind[faces[f][e]], b = c->bind[faces[f][(e + 1) % 3]];
			if (a.y == b.y) continue;
			for (int j = 0; j < GARMENTS_OUTLINE; j++) {
				const double part = (c->level[j] - a.y) / (b.y - a.y);
				if (!(part >= 0 && part <= 1)) continue;
				const double across[2] = {a.x + (b.x - a.x) * part, a.z + (b.z - a.z) * part};
				for (int k = 0; k < 2; k++) {
					c->low[k][j] = isnan(c->low[k][j]) ? across[k] : fmin(c->low[k][j], across[k]);
					c->high[k][j] = isnan(c->high[k][j]) ? across[k] : fmax(c->high[k][j], across[k]);
				}
			}
		}
	free(faces);
	return true;
}

/* Each sample of a leg chart: its share round the leg, height, and the share across and along the leg at that height. */
static void clothes_shares(clothes_t *c) {
	for (int k = 0; k < 2; k++) {
		plane_t *p = &c->legs[k];
		for (size_t s = 0; s < (size_t)p->width * p->height; s++) {
			float *v = p->at + 4 * s;
			const double around = v[0], x = v[1], height = v[2], z = v[3];
			const double range_x = clothes_max(clothes_interp(height, c->level, c->high[0], GARMENTS_OUTLINE) -
			                                   clothes_interp(height, c->level, c->low[0], GARMENTS_OUTLINE), GARMENTS_RANGE_FLOOR);
			const double range_z = clothes_max(clothes_interp(height, c->level, c->high[1], GARMENTS_OUTLINE) -
			                                   clothes_interp(height, c->level, c->low[1], GARMENTS_OUTLINE), GARMENTS_RANGE_FLOOR);
			const double share_x = clothes_clip((x - clothes_interp(height, c->level, c->low[0], GARMENTS_OUTLINE)) / range_x, 0, 1);
			const double share_z = clothes_clip((z - clothes_interp(height, c->level, c->low[1], GARMENTS_OUTLINE)) / range_z, 0, 1);
			v[0] = around, v[1] = height, v[2] = share_x, v[3] = share_z;
		}
	}
}

/* The heights the legs are read at, from the mesh and from the chart of the ankle. */
static bool clothes_heights(clothes_t *c, char error[CHARACTER_ERROR]) {
	double knee_left, knee_pair;
	if (!clothes_ring_mean(c, "seat", &c->top, error) || !clothes_ring_mean(c, "thighL", &c->fork, error)) return false;
	if (!clothes_ring_mean(c, "calfKneeL", &knee_left, error) || !clothes_ring_mean(c, "calfKneePairL", &knee_pair, error)) return false;
	c->knee = (knee_left + knee_pair) / 2;
	const plane_t *ankle = &c->legs[1];
	double sum = 0;
	for (int x = 0; x < ankle->width; x++) sum += ankle->at[4 * ((size_t)(ankle->height - 1) * ankle->width + x) + 1];
	c->opening = sum / ankle->width;
	return true;
}

/* The rows of a leg in the profile: where its inner and outer edges lie in the drawing, row by row. Python's leg_edges. */
static bool clothes_edges(const clothes_t *c, double axis, int way, double offset, double *in, double *out, char error[CHARACTER_ERROR]) {
	const int rows = c->sheet->height;
	double *inner = calloc((size_t)rows + 1, sizeof *inner), *outer = calloc((size_t)rows + 1, sizeof *outer);
	if (!inner || !outer) {
		free(inner), free(outer);
		return character_fail(error, "Out of memory");
	}
	sheet_span(c->sheet, axis + way * offset, GARMENTS_LEG_SPAN, -way, inner);
	sheet_span(c->sheet, axis + way * offset, GARMENTS_LEG_SPAN, way, outer);
	const double fork = c->spec->levels[LEVEL_FORK], floor = c->spec->levels[LEVEL_FLOOR];
	for (int row = 0; row < rows; row++) {
		if (inner[row] != outer[row] || !(row >= fork && row <= floor)) continue;
		double near, far;
		drawing_run(c->drawn, row, axis, way, offset, &near, &far);
		inner[row] = axis + way * near, outer[row] = axis + way * far;
	}
	for (int row = 0; row < rows; row++) in[row] = axis + way * clothes_max(0, (inner[row] - axis) * way), out[row] = outer[row];
	free(inner), free(outer);
	return true;
}

static bool clothes_legs_edges(clothes_t *c, char error[CHARACTER_ERROR]) {
	const bool shorts = c->spec->shorts;
	const double offset = c->spec->half_hem * (shorts ? GARMENTS_HEM_SHARE : GARMENTS_LONG_SHARE);
	const double front = c->spec->axes[VIEW_FRONT], back = c->spec->axes[VIEW_BACK], side = c->spec->axes[VIEW_SIDE];
	if (!clothes_edges(c, front, 1, offset, c->front_in, c->front_out, error) || !clothes_edges(c, back, -1, offset, c->back_in, c->back_out, error))
		return false;
	sheet_edges(c->sheet, side, GARMENTS_LEG_READ, c->side_front, c->side_rear);
	return true;
}

static bool clothes_legs(clothes_t *c, const double *around, char error[CHARACTER_ERROR]) {
	if (!clothes_leg_rasters(c, around, error) || !clothes_outline(c, error)) return false;
	clothes_shares(c);
	return clothes_heights(c, error) && clothes_legs_edges(c, error);
}

/* One sample of a leg: the colour of both views of the leg and of the hanging arm's shadow, blended by how each faces the sample. */
static bool clothes_leg_rgb(const clothes_t *c, const float *place, double rgb[3]) {
	const double u = place[0], height = place[1], aside = place[2], ahead = place[3];
	const double across = -cos(u * 2 * GARMENTS_PI), depth = sin(u * 2 * GARMENTS_PI);
	const double xs[4] = {-c->top, -c->fork, -c->knee, -c->opening};
	const double ys[4] = {c->spec->levels[LEVEL_HEM] + GARMENTS_LEG_HEM, c->spec->levels[LEVEL_FORK], c->spec->levels[LEVEL_KNEE],
	                      c->spec->levels[LEVEL_SHOE] - GARMENTS_LEG_SHOE};
	const double y = clothes_interp(-height, xs, ys, 4);
	const int i = clothes_row(y, c->sheet->height);
	const double fork = c->spec->levels[LEVEL_FORK];
	const double share = GARMENTS_ASIDE_LOW + GARMENTS_ASIDE_SPAN * aside;
	const double x_front = c->front_in[i] + (c->front_out[i] - c->front_in[i]) * share;
	const double x_back = c->back_in[i] + (c->back_out[i] - c->back_in[i]) * share;
	const double middle = (c->side_front[i] + c->side_rear[i]) / 2, radius = (c->side_rear[i] - c->side_front[i]) * GARMENTS_LEG_DEPTH;
	const double outside = across * clothes_clip((y - fork + GARMENTS_FORK_FADE) / GARMENTS_FORK_SPAN, 0, 1);
	const double x_side = middle + (1 - 2 * ahead) * radius;
	const double facing[3] = {depth, -depth, outside};
	const double at[3][2] = {{x_front, y}, {x_back, y}, {x_side, y}};
	double total[3] = {0, 0, 0}, mass = 0;
	for (int k = 0; k < 3; k++) {
		double colour[3], seen = 0;
		if (!picture_look(c->picture, at[k][0], at[k][1], k == 2, c->blur, colour, &seen)) return false;
		const double weight = pow(clothes_max(facing[k], 0), GARMENTS_POWER) * (seen + GARMENTS_SEEN_FLOOR) + GARMENTS_WEIGHT_FLOOR;
		for (int ch = 0; ch < 3; ch++) total[ch] += colour[ch] * weight;
		mass += weight;
	}
	for (int ch = 0; ch < 3; ch++) rgb[ch] = total[ch] / mass;
	return true;
}

/* Paints a whole leg chart, trousers or ankle, on the atlas. */
static bool clothes_leg_paint(const clothes_t *c, int k, atlas_t *atlas, char error[CHARACTER_ERROR]) {
	static const group_t KEYS[2] = {GROUP_TROUSERS, GROUP_ANKLE};
	const box_t box = canvas_panel(KEYS[k], c->width * GARMENTS_FINE);
	plane_t colour = {0};
	uint8_t *mask = NULL;
	if (!plane_make(&colour, box.right - box.left, box.bottom - box.top, 3, error)) return false;
	mask = calloc((size_t)colour.width * colour.height + 1, 1);
	bool ok = mask != NULL;
	if (!ok) character_fail(error, "Out of memory");
	for (size_t s = 0; ok && s < (size_t)colour.width * colour.height; s++) {
		double rgb[3];
		ok = clothes_leg_rgb(c, c->legs[k].at + 4 * s, rgb);
		if (!ok) character_fail(error, "The drawing cannot be read");
		for (int ch = 0; ok && ch < 3; ch++) colour.at[3 * s + ch] = (float)rgb[ch];
		if (ok) mask[s] = 1;
	}
	ok = ok && plane_shrink(&colour, &mask, GARMENTS_FINE, error);
	if (ok) canvas_paste(atlas, canvas_panel(KEYS[k], c->width), &colour, NULL);
	free(mask), plane_free(&colour);
	return ok;
}

/* A boot or a sole: the drawn shade of the shoe along the foot, from the toe to the heel. */
static bool clothes_boot_paint(const clothes_t *c, atlas_t *atlas, group_t group, bool sole, char error[CHARACTER_ERROR]) {
	const box_t box = canvas_panel(group, c->width);
	const int w = box.right - box.left, h = box.bottom - box.top;
	const double shoe = c->spec->levels[LEVEL_SHOE], floor = c->spec->levels[LEVEL_FLOOR];
	const double xs[4] = {0, GARMENTS_BOOT_STEP, GARMENTS_BOOT_TOE, 1};
	const double ys[4] = {GARMENTS_BOOT_LIGHT_HEEL, GARMENTS_BOOT_LIGHT_TOE, GARMENTS_BOOT_DARK, GARMENTS_BOOT_LIGHT_HEEL};
	plane_t colour = {0};
	if (!plane_make(&colour, w, h, 3, error)) return false;
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			const double u = (x + .5) / w;
			double v = (y + .5) / h;
			if (sole) v = GARMENTS_BOOT_TOP + v * GARMENTS_BOOT_DEPTH;
			const double row = shoe + v * (floor - shoe - GARMENTS_BOOT_WALL);
			const int i = clothes_row(row, c->sheet->height);
			const double t = clothes_interp(u, xs, ys, 4);
			const double at = c->side_front[i] + (c->side_rear[i] - c->side_front[i]) * t;
			double rgb[3], seen = 0;
			if (!picture_look(c->picture, at, row, false, c->blur, rgb, &seen)) return plane_free(&colour), character_fail(error, "The drawing cannot be read");
			const double scale = sole ? GARMENTS_SOLE_LIGHT : 1;
			for (int ch = 0; ch < 3; ch++) colour.at[((size_t)y * w + x) * 3 + ch] = (float)(rgb[ch] * scale);
		}
	canvas_paste(atlas, box, &colour, NULL);
	plane_free(&colour);
	return true;
}

static bool clothes_json_number(const json_t *value, double *out) {
	if (!value || value->kind != JSON_NUMBER) return false;
	*out = value->number;
	return true;
}

/* heads.py `tone`: the median of the drawn colours across the cheek, in the row GARMENTS_CHEEK_DROP below the eye. */
static bool clothes_tone(const clothes_t *c, double tone[3], char error[CHARACTER_ERROR]) {
	const json_t *head = json_get(c->spec->json, "head"), *front = json_get(head, "front");
	const json_t *half = json_get(front, "half");
	double axis, eye, iris;
	if (!clothes_json_number(json_get(front, "axis"), &axis) || !clothes_json_number(json_get(front, "eyeY"), &eye) ||
	    !clothes_json_number(json_at(json_get(json_get(head, "landmarks"), "iris"), 0), &iris))
		return character_fail(error, "The head has no front view or iris to read the skin from");
	const double side = half && half->kind == JSON_STRING && half->string && !strcmp(half->string, "right") ? 1 : -1;
	double rgb[GARMENTS_CHEEK][3];
	for (int k = 0; k < GARMENTS_CHEEK; k++) {
		const double x = axis + side * (GARMENTS_CHEEK_IRIS * iris + (k - GARMENTS_CHEEK_REACH));
		if (!picture_look(c->picture, x, eye + GARMENTS_CHEEK_DROP, false, 0, rgb[k], NULL)) return character_fail(error, "The drawing cannot be read");
	}
	for (int ch = 0; ch < 3; ch++) {
		double column[GARMENTS_CHEEK];
		for (int k = 0; k < GARMENTS_CHEEK; k++) column[k] = rgb[k][ch];
		tone[ch] = drawing_median(column, GARMENTS_CHEEK);
	}
	return true;
}

static uint8_t clothes_byte(double v) {
	if (v != v || v < 0) return 0;
	return v > 255 ? 255 : (uint8_t)v;
}

/* Colours of the drawn hand beside the wrist: one list per channel. Returns how many, or -1 without memory. */
static int clothes_hand_drawn(const clothes_t *c, double *drawn[3]) {
	const double *wrist = c->spec->arm[ARM_WRIST], *elbow = c->spec->arm[ARM_ELBOW];
	const double length = hypot(wrist[0] - elbow[0], wrist[1] - elbow[1]), reach = GARMENTS_WRIST_RADIUS * GARMENTS_WRIST_RADIUS;
	const double x = wrist[0] + (wrist[0] - elbow[0]) / length * GARMENTS_WRIST, y = wrist[1] + (wrist[1] - elbow[1]) / length * GARMENTS_WRIST;
	const int room = (2 * GARMENTS_WRIST_RADIUS + 1) * (2 * GARMENTS_WRIST_RADIUS + 1);
	int n = 0;
	for (int ch = 0; ch < 3; ch++)
		if (!(drawn[ch] = calloc((size_t)room, sizeof **drawn))) return -1;
	for (int row = 0; row < c->sheet->height; row++)
		for (int col = 0; col < c->sheet->width; col++) {
			const size_t i = (size_t)row * c->sheet->width + col;
			if (!((col - x) * (col - x) + (row - y) * (row - y) < reach) || !c->picture->solid[i] || c->picture->covered[i] || n == room) continue;
			for (int ch = 0; ch < 3; ch++) drawn[ch][n] = c->picture->rgb[3 * i + ch];
			n++;
		}
	return n;
}

/* The base holds the lines and shades of the hand as shares of its skin. The skin is the one of the drawn hand, or of the cheek when none is drawn.
 * Python rounds the shaded skin of the cheek to whole levels and tints that. Without the rounding in between, a few texels lie some levels beside it. */
static bool clothes_hands(const clothes_t *c, atlas_t *atlas, const store_t *base, char error[CHARACTER_ERROR]) {
	const json_t *profile = json_get(json_get(c->spec->json, "garment"), "profile");
	const box_t box = canvas_panel(GROUP_HAND, atlas->width);
	const int w = box.right - box.left, n = w * (box.bottom - box.top);
	char key[GARMENTS_KEY];
	double tone[3], *drawn[3] = {NULL}, *skin = calloc((size_t)n, 3 * sizeof *skin), *pick = calloc((size_t)n, sizeof *pick);
	int count = 0, hands = 0, seen = -1;
	if (!profile || profile->kind != JSON_STRING || !profile->string) {
		free(skin), free(pick);
		return character_fail(error, "The garment has no profile");
	}
	const char *name = strrchr(profile->string, '/');
	snprintf(key, sizeof key, "hand.%s.%d", name ? name + 1 : profile->string, atlas->width);
	const float *shades = store_get(base, key, "f4", &count);
	bool ok = (shades && count == n) || character_fail(error, "The base has no shades of the hand for this profile");
	ok = ok && ((skin && pick && (seen = clothes_hand_drawn(c, drawn)) >= 0) || character_fail(error, "Out of memory")) && clothes_tone(c, tone, error);
	for (int t = 0; ok && t < n; t++)
		for (int ch = 0; ch < 3; ch++) skin[3 * t + ch] = isnan(shades[t]) ? 0 : clothes_clip(tone[ch] * (1 + shades[t]), 0, 255);
	for (int ch = 0; ok && seen && ch < 3; ch++) {
		hands = 0;
		for (int t = 0; t < n; t++)
			if (!isnan(shades[t])) pick[hands++] = skin[3 * t + ch];
		if (!hands) break;
		const double share = drawing_median(drawn[ch], seen) / fmax(drawing_median(pick, hands), 1);
		for (int t = 0; t < n; t++) skin[3 * t + ch] *= share;
	}
	for (int t = 0; ok && t < n; t++)
		for (int ch = 0; ch < 3; ch++) atlas->rgb[3 * ((size_t)(box.top + t / w) * atlas->width + box.left + t % w) + ch] = clothes_byte(skin[3 * t + ch]);
	for (int ch = 0; ch < 3; ch++) free(drawn[ch]);
	free(skin), free(pick);
	return ok;
}

static double clothes_min(double a, double b) { return a != a || b != b ? NAN : a < b ? a : b; }
static double clothes_sign(double v) { return v > 0 ? 1 : v < 0 ? -1 : 0; }

/* garments.py `_near`: how firmly a row `offset` pixels from a band follows it. */
static double clothes_near(double offset) { return clothes_clip((GARMENTS_BAND_REACH - fabs(offset)) / GARMENTS_BAND_FALL, 0, 1); }

/* numpy.linspace(0, 1, n)[i]. */
static double clothes_grid(int n, int i) { return i == n - 1 ? 1 : i * (1.0 / (n - 1)); }

/* garments.py `_follow`: a row moves towards its place `offset` pixels from a band, and stays on its own side of the band. */
static double clothes_follow(double row, double middle, double offset) {
	row = row + clothes_near(offset) * (middle + offset - row);
	const double edge = middle + clothes_clip(offset, -GARMENTS_BAND_REACH, GARMENTS_BAND_REACH);
	return offset < 0 ? clothes_min(row, edge) : clothes_max(row, edge);
}

/* garments.py `level_trunk` for one view: rows across the trunk, each following the bands that lie on its own view. */
static double clothes_trunk_level(const clothes_t *c, view_t view, double across, double y) {
	const int side = view == VIEW_BACK;
	for (int b = 0; b < c->bands; b++) {
		const clothes_band_t *band = &c->band[b];
		const double offset = y - band->trunk[side][0];
		const double near = clothes_near(offset);
		y = y + near * (clothes_interp(across, band->grid[side], band->trunk[side], band->count[side]) - band->trunk[side][0]);
	}
	return y;
}

/* garments.py `level_sleeve` for the side: the sleeve's row at the side follows the band that it has on the trunk. */
static double clothes_side_level(const clothes_t *c, double depth, double front0, double side0, double back0) {
	const double drop[3] = {-1, 0, 1};
	double side = side0;
	for (int b = 0; b < c->bands; b++) {
		const clothes_band_t *band = &c->band[b];
		const double ahead = front0 - band->trunk[0][0], behind = back0 - band->trunk[1][0];
		const double level = (ahead + behind) / 2;
		const double middle = clothes_interp(-depth, drop, band->side, 3);
		const double row = side + clothes_near(level) * (middle + level - side);
		const double edge = middle + clothes_clip(level, -GARMENTS_BAND_REACH, GARMENTS_BAND_REACH);
		side = level < 0 ? clothes_min(row, edge) : clothes_max(row, edge);
	}
	return side;
}

typedef struct { double front, side, back; } clothes_rows_t;

/* garments.py `_rows` for the torso: the sheet row of a sample in the front, side and back view, with the drawn bands laid level. */
static clothes_rows_t clothes_rows(const clothes_t *c, double x, double y, double ahead) {
	const drawing_t *d = c->drawn;
	const clothes_rows_t plain = {d->floor[VIEW_FRONT] - y / d->scale[VIEW_FRONT], d->floor[VIEW_SIDE] - y / d->scale[VIEW_SIDE],
	                              d->floor[VIEW_BACK] - y / d->scale[VIEW_BACK]};
	if (!c->bands) return plain;
	const double side = clothes_side_level(c, clothes_clip(ahead, -1, 1), plain.front, plain.side, plain.back);
	const double away = fabs(x) / d->scale[VIEW_FRONT] / c->spec->half_chest;
	return (clothes_rows_t){clothes_trunk_level(c, VIEW_FRONT, away, plain.front), side, clothes_trunk_level(c, VIEW_BACK, away, plain.back)};
}

/* garments.py `_edge`: the sheet distance from the axis to the trunk or an edge of the arm at a height. `way` is -1 or 1. */
static double clothes_edge(const clothes_t *c, view_t view, int way, double height, int line) {
	const clothes_traced_t *t = &c->traced[view][way > 0];
	const double y = c->drawn->floor[view] - height / c->drawn->scale[view];
	const double *values = line == CLOTHES_TRACE_TRUNK ? t->trunk : line == CLOTHES_TRACE_INNER ? t->inner : t->outer;
	return clothes_interp(y, t->x, values, t->rows);
}

static double clothes_sides(const clothes_t *c, view_t view, int way, double height, int line) { return clothes_edge(c, view, way > 0 ? 1 : -1, height, line); }

/* garments.py `_top`: the sheet row just inside the top of the shoulder in `view`. */
static double clothes_top(const clothes_t *c, view_t view, double column) {
	return c->ridge[view][clothes_row(column, c->sheet->width)] + c->inside[view];
}

/* garments.py `_shift` over the rows of one painted edge: zero outside its rows. */
static double clothes_shift(const clothes_edge_t *e, double row) {
	if (row < e->row[0] || row > e->row[e->rows - 1]) return 0;
	return clothes_interp(row, e->row, e->shift, e->rows);
}

/* garments.py `_straight`: columns moved so that the wavy edge of a painted panel lies on its cut line. */
static double clothes_straight(const clothes_t *c, view_t view, double column, double row) {
	double moved = column;
	for (int i = 0; i < c->edges; i++) {
		const clothes_edge_t *e = &c->edge[i];
		if (e->view != view) continue;
		const double away = fabs(column - clothes_interp(row, e->y, e->x, e->count));
		moved = moved + clothes_shift(e, row) * clothes_clip(1 - away / (2 * GARMENTS_TEAR), 0, 1);
	}
	return moved;
}

/* garments.py `_beside`: a column moved outwards until it is clear of a painted panel. */
static double clothes_beside(const clothes_t *c, view_t view, int way, double column, double row) {
	for (int i = 0; i < c->edges; i++) {
		const clothes_edge_t *e = &c->edge[i];
		const double side = clothes_sign(e->mean - c->spec->axes[view]);
		if (e->view != view) continue;
		const double clear = clothes_interp(row, e->y, e->x, e->count) + way * GARMENTS_CLEAR;
		const bool near = way == side && row >= e->y[0] && row <= e->y[e->count - 1];
		if (near) column = way * clothes_max(way * column, way * clear);
	}
	return column;
}

/* garments.py `_edge` for a painted panel: the shift of the drawn edge on each of its rows, from the dark line of the drawing. */
static bool clothes_edge_prepare(clothes_t *c, clothes_edge_t *e, char error[CHARACTER_ERROR]) {
	const int first = (int)nearbyint(e->y[0]), last = (int)nearbyint(e->y[e->count - 1]), n = last - first + 1;
	const int steps = 2 * GARMENTS_TEAR + 1;
	if (n < 1) return character_fail(error, "paint.edges need a path going down");
	e->rows = n;
	double *line = calloc((size_t)n, sizeof *line), *found = calloc((size_t)n, sizeof *found), *most = calloc((size_t)n, sizeof *most);
	double *sharp_row = calloc((size_t)n, sizeof *sharp_row), *sharp_found = calloc((size_t)n, sizeof *sharp_found);
	double *shift = calloc((size_t)n, sizeof *shift), *window = calloc((size_t)steps + 8, sizeof *window);
	e->row = calloc((size_t)n, sizeof *e->row), e->shift = calloc((size_t)n, sizeof *e->shift);
	bool ok = line && found && most && sharp_row && sharp_found && shift && window && e->row && e->shift;
	int sharp = 0;
	for (int k = 0; ok && k < n; k++) {
		e->row[k] = first + k;
		line[k] = clothes_interp(e->row[k], e->y, e->x, e->count);
		double best = -1;
		for (int s = 0; ok && s < steps; s++) {
			const double offset = s - GARMENTS_TEAR, row = e->row[k] + .5;
			double left[3], right[3], change = 0;
			ok = picture_look(c->picture, line[k] + offset - GARMENTS_SIDE_READ, row, false, 1, left, NULL) &&
			     picture_look(c->picture, line[k] + offset + GARMENTS_SIDE_READ, row, false, 1, right, NULL);
			for (int ch = 0; ch < 3; ch++) change += (right[ch] - left[ch]) * (right[ch] - left[ch]);
			change = sqrt(change);
			if (change > best) best = change, found[k] = offset;
		}
		most[k] = best;
	}
	if (!ok) goto fail;
	{
		double *sorted = malloc(sizeof *sorted * (size_t)n);
		if (!sorted) {
			free(line), free(found), free(most), free(sharp_row), free(sharp_found), free(shift), free(window);
			return character_fail(error, "Out of memory");
		}
		memcpy(sorted, most, sizeof *sorted * (size_t)n);
		const double cut = .4 * drawing_median(sorted, n);
		free(sorted);
		for (int k = 0; k < n; k++)
			if (most[k] > cut) sharp_row[sharp] = e->row[k], sharp_found[sharp] = found[k], sharp++;
	}
	if (!sharp) {
		free(line), free(found), free(most), free(sharp_row), free(sharp_found), free(shift), free(window);
		return character_fail(error, "The drawing has no line to follow on a painted panel");
	}
	for (int k = 0; k < n; k++) shift[k] = clothes_interp(e->row[k], sharp_row, sharp_found, sharp);
	for (int k = 0; k < n; k++) {
		for (int j = 0; j < 7; j++) window[j] = shift[clothes_row(k - 3 + j, n)];
		e->shift[k] = drawing_median(window, 7);
	}
	rows_smooth(e->shift, n, GARMENTS_EDGE_REACH);
	free(line), free(found), free(most), free(sharp_row), free(sharp_found), free(shift), free(window);
	return true;
fail:
	free(line), free(found), free(most), free(sharp_row), free(sharp_found), free(shift), free(window);
	return character_fail(error, "The drawing cannot be read");
}

/* garments.py `_plain`: the colour of the cloth beside a flank on every row, folds taken out, channel by channel. */
static bool clothes_plain_table(clothes_t *c, view_t view, int way, char error[CHARACTER_ERROR]) {
	const int rows = c->sheet->height, cols = GARMENTS_STRIP_COUNT;
	const double scale = c->drawn->scale[view];
	double *line = calloc((size_t)rows * 3 + 1, sizeof *line), *table = calloc((size_t)rows * 3 + 1, sizeof *table);
	double *window = calloc((size_t)2 * GARMENTS_PLAIN + 1, sizeof *window), *strip = calloc((size_t)cols * 3, sizeof *strip);
	if (!line || !table || !window || !strip) return free(line), free(table), free(window), free(strip), character_fail(error, "Out of memory");
	bool ok = true;
	for (int r = 0; ok && r < rows; r++) {
		const double height = (c->drawn->floor[view] - r) * scale;
		const double shade = c->has_covered ? GARMENTS_HEM : GARMENTS_SHADE * clothes_clip((c->armpit - height) / scale / GARMENTS_FADE, 0, 1);
		const double edge = clothes_edge(c, view, way, height, CLOTHES_TRACE_TRUNK) - shade;
		for (int k = 0; ok && k < cols; k++) {
			const double column = clothes_beside(c, view, way, c->spec->axes[view] + way * (edge - (GARMENTS_STRIP_FROM + k)), r);
			double rgb[3], seen = 0;
			ok = picture_look(c->picture, clothes_straight(c, view, column, r), r + .5, false, 0, rgb, &seen);
			for (int ch = 0; ch < 3; ch++) strip[3 * k + ch] = rgb[ch];
		}
		for (int ch = 0; ch < 3; ch++) {
			double column[GARMENTS_STRIP_COUNT];
			for (int k = 0; k < cols; k++) column[k] = strip[3 * k + ch];
			line[3 * r + ch] = drawing_median(column, cols);
		}
	}
	for (int r = 0; ok && r < rows; r++)
		for (int ch = 0; ch < 3; ch++) {
			for (int k = 0; k < 2 * GARMENTS_PLAIN + 1; k++) window[k] = line[3 * clothes_row(r - GARMENTS_PLAIN + k, rows) + ch];
			table[(size_t)ch * rows + r] = drawing_median(window, 2 * GARMENTS_PLAIN + 1);
		}
	free(line), free(window), free(strip);
	if (!ok) return free(table), character_fail(error, "The drawing cannot be read");
	c->plain[view][way > 0] = table;
	return true;
}

/* garments.py `_plain` for one sample: the table read at its row. */
static void clothes_plain(const clothes_t *c, view_t view, int way, double row, double rgb[3]) {
	const double *table = c->plain[view][way > 0];
	for (int ch = 0; ch < 3; ch++) rgb[ch] = clothes_interp(row, c->plain_rows, table + (size_t)ch * c->sheet->height, c->sheet->height);
}

/* garments.py `_trunk` for one sample, in the view that sees it. `rows` is its sheet row in that view. */
static bool clothes_trunk_sample(const clothes_t *c, view_t view, const float *f, double rows, double blur, double rgb[3]) {
	const double x = f[0], y = f[1], scale = c->drawn->scale[view], axis = c->spec->axes[view];
	const bool low = y < c->armpit;
	const int way = (x < 0 ? -1 : 1) * (view == VIEW_FRONT ? 1 : -1);
	const double away = fabs(x) / scale;
	double limit = clothes_sides(c, view, way, y, CLOTHES_TRACE_TRUNK) - GARMENTS_SHADE * clothes_clip((c->armpit - y) / scale / GARMENTS_FADE, 0, 1);
	bool flank = low && away > limit;
	if (c->has_covered) {
		const double hem = c->drawn->floor[view] - c->covered / scale + GARMENTS_SHADE;
		const double under = clothes_sides(c, view, way, (c->drawn->floor[view] - clothes_max(rows, 2 * hem - rows)) * scale, CLOTHES_TRACE_TRUNK) - GARMENTS_HEM;
		if (flank && rows < hem) rows = 2 * hem - rows;
		limit = low ? clothes_max(limit, under) : limit;
		flank = flank && away > limit;
	}
	const double ridge = clothes_top(c, view, axis + way * away);
	const double top = clothes_sides(c, view, way, (c->drawn->floor[view] - clothes_max(rows, ridge)) * scale, CLOTHES_TRACE_OUTER) - GARMENTS_INSIDE;
	double spread = flank ? limit : low ? away : clothes_min(away, top);
	if (c->drawn->spread_arms && !low) spread = away;
	const double column = axis + way * spread;
	const double level = low ? rows : clothes_max(rows, clothes_top(c, view, column));
	double seen = 0;
	if (!picture_look(c->picture, clothes_straight(c, view, column, level), level, false, blur, rgb, &seen)) return false;
	double soft[3];
	clothes_plain(c, view, way, rows, soft);
	const double beyond_at = axis + way * (limit - clothes_max(away - limit, 0) - GARMENTS_STRIP_FROM);
	const double beyond = clothes_straight(c, view, clothes_beside(c, view, way, beyond_at, rows), rows);
	double light[2];
	const double blurs[2] = {clothes_max(blur, 1), GARMENTS_FOLD_REACH};
	for (int k = 0; k < 2; k++) {
		double lit[3];
		if (!picture_look(c->picture, beyond, rows, false, blurs[k], lit, NULL)) return false;
		light[k] = (lit[0] + lit[1] + lit[2]) / 3;
	}
	const double fold = clothes_clip(light[0] / clothes_max(light[1], 1), 1 - GARMENTS_FOLD_LIGHT, 1 + GARMENTS_FOLD_LIGHT);
	const double mix = clothes_clip((away - limit) / GARMENTS_FADEIN + 1, 0, 1) * low;
	for (int ch = 0; ch < 3; ch++) {
		const double folded = soft[ch] * fold;
		rgb[ch] = rgb[ch] + (folded - rgb[ch]) * mix;
	}
	return true;
}

/* garments.py `_striped`: the stripe of the sleeve laid over the cloth from the collar to the cuff. */
static bool clothes_striped(const clothes_t *c, double colour[3], bool seen, double z, double row, double blur) {
	if (!c->stripes) return true;
	const double columns = c->toe - z / c->drawn->scale[VIEW_SIDE];
	const double away = fabs(columns - clothes_interp(row, c->stripe_y, c->stripe_x, c->stripes));
	const double worn = clothes_clip(c->stripe_half + .5 - away, 0, 1) * clothes_clip(c->stripe_end - row + .5, 0, 1) * (seen ? 1 : 0);
	double band[3];
	if (!picture_look(c->picture, columns, clothes_max(row, c->stripe_y[0]), false, blur, band, NULL)) return false;
	for (int ch = 0; ch < 3; ch++) colour[ch] = colour[ch] + (band[ch] - colour[ch]) * worn;
	return true;
}

/* garments.py `colour` for the seam: the light of the back and the front passes over the shoulder, where they meet. */
static bool clothes_seam(plane_t *shirt, const uint8_t *mask, char error[CHARACTER_ERROR]) {
	const int width = shirt->width, height = shirt->height, fold = height / 2;
	const double band = GARMENTS_SEAM * height;
	int lines = 0;
	for (int line = 0; line < height; line++) lines += fabs(line + .5 - fold) < band;
	float *delta = calloc((size_t)lines * width * 3 + 1, sizeof *delta);
	if (!delta) return character_fail(error, "Out of memory");
	int k = 0;
	for (int line = 0; line < height; line++) {
		if (!(fabs(line + .5 - fold) < band)) continue;
		const int over = clothes_row(2 * fold - 1 - line, height);
		const double near_row = .5 * clothes_clip(1 - fabs(line + .5 - fold) / band, 0, 1);
		for (int col = 0; col < width; col++) {
			const size_t sl = (size_t)line * width + col, so = (size_t)over * width + col;
			double change[3], norm = 0;
			for (int ch = 0; ch < 3; ch++) change[ch] = shirt->at[so * 3 + ch] - shirt->at[sl * 3 + ch], norm += change[ch] * change[ch];
			const double near = near_row * (mask[sl] && mask[so] ? 1 : 0) * clothes_clip(2 - sqrt(norm) / GARMENTS_ALIKE, 0, 1);
			for (int ch = 0; ch < 3; ch++) delta[((size_t)k * width + col) * 3 + ch] = (float)(change[ch] * near);
		}
		k++;
	}
	k = 0;
	for (int line = 0; line < height; line++) {
		if (!(fabs(line + .5 - fold) < band)) continue;
		for (int col = 0; col < width * 3; col++) shirt->at[(size_t)line * width * 3 + col] += delta[(size_t)k * width * 3 + col];
		k++;
	}
	free(delta);
	return true;
}

/* garments.py `colour` for the torso: every view paints its half, the seam over the shoulder is softened, a bare shoulder is cut at the arm and the stripe is laid. */
static bool clothes_torso_colour(clothes_t *c, const plane_t *found, const uint8_t *mask, double blur, plane_t *colour, char error[CHARACTER_ERROR]) {
	const int width = found->width, height = found->height, fold = height / 2;
	if (!plane_make(colour, width, height, 3, error)) return false;
	for (int r = 0; r < height; r++)
		for (int col = 0; col < width; col++) {
			const size_t s = (size_t)r * width + col;
			if (!mask[s]) continue;
			const float *f = found->at + 6 * s;
			const view_t view = r < fold ? VIEW_BACK : VIEW_FRONT;
			const clothes_rows_t rows = clothes_rows(c, f[0], f[1], f[5]);
			double rgb[3];
			if (!clothes_trunk_sample(c, view, f, view == VIEW_BACK ? rows.back : rows.front, blur, rgb)) {
				plane_free(colour);
				return character_fail(error, "The drawing cannot be read");
			}
			for (int ch = 0; ch < 3; ch++) colour->at[3 * s + ch] = (float)rgb[ch];
		}
	if (!clothes_seam(colour, mask, error)) return plane_free(colour), false;
	const double side = c->drawn->scale[VIEW_SIDE];
	const double limit = c->bare ? clothes_min(clothes_sides(c, VIEW_FRONT, -1, c->armpit, CLOTHES_TRACE_TRUNK) * c->drawn->scale[VIEW_FRONT],
	                                           clothes_sides(c, VIEW_BACK, 1, c->armpit, CLOTHES_TRACE_TRUNK) * c->drawn->scale[VIEW_BACK]) : 0;
	for (int r = 0; r < height; r++)
		for (int col = 0; col < width; col++) {
			const size_t s = (size_t)r * width + col;
			if (!mask[s]) continue;
			const float *f = found->at + 6 * s;
			const double x = f[0], y = f[1], z = f[2];
			const clothes_rows_t rows = clothes_rows(c, x, y, f[5]);
			double shirt[3];
			for (int ch = 0; ch < 3; ch++) shirt[ch] = colour->at[3 * s + ch];
			if (c->bare) {
				const double middle = sections_reverse(c->arm->side[0], c->arm->side[1], c->arm->stations, y);
				const double reach = sections_reverse(c->arm->side[0], c->arm->side[2], c->arm->stations, y);
				const double cap = clothes_clip((fabs(x) - limit) / side / GARMENTS_CAP + .75, 0, 1) * clothes_clip((y - c->armpit) / side / GARMENTS_CAP_FADE, 0, 1) *
				                   clothes_clip((reach - fabs(z - middle)) / side / GARMENTS_CAP_FADE, 0, 1);
				double cut[3];
				if (!picture_look(c->picture, c->toe - z / side, rows.side, false, blur, cut, NULL)) return plane_free(colour), character_fail(error, "The drawing cannot be read");
				for (int ch = 0; ch < 3; ch++) shirt[ch] = shirt[ch] + (cut[ch] - shirt[ch]) * cap;
			}
			if (!clothes_striped(c, shirt, y > c->armpit, z, rows.side, blur)) return plane_free(colour), character_fail(error, "The drawing cannot be read");
			for (int ch = 0; ch < 3; ch++) colour->at[3 * s + ch] = (float)shirt[ch];
		}
	return true;
}

static bool clothes_json_pairs(const json_t *array, double **x, double **y, int *count, char error[CHARACTER_ERROR]) {
	if (!array || array->kind != JSON_ARRAY || array->count < 1) return character_fail(error, "paint paths need at least one point");
	*count = array->count;
	*x = calloc((size_t)*count, sizeof **x), *y = calloc((size_t)*count, sizeof **y);
	if (!*x || !*y) return character_fail(error, "Out of memory");
	for (int k = 0; k < *count; k++) {
		const json_t *point = json_at(array, k);
		if (!point || point->kind != JSON_ARRAY || point->count != 2 || !clothes_json_number(json_at(point, 0), &(*x)[k]) || !clothes_json_number(json_at(point, 1), &(*y)[k]))
			return character_fail(error, "paint paths need points of two numbers");
	}
	return true;
}

static bool clothes_json_list(const json_t *array, double *out, int count) {
	if (!array || array->kind != JSON_ARRAY || array->count != count) return false;
	for (int k = 0; k < count; k++)
		if (!clothes_json_number(json_at(array, k), &out[k])) return false;
	return true;
}

/* The bands of the paint: their middle on the front, the back and the sides of the sleeve, and their paths across the trunk. */
static bool clothes_bands_take(clothes_t *c, const json_t *bands, char error[CHARACTER_ERROR]) {
	static const char *VIEW_NAMES[2] = {"front", "back"};
	c->bands = bands && bands->kind == JSON_ARRAY ? bands->count : 0;
	c->band = calloc((size_t)c->bands + 1, sizeof *c->band);
	if (!c->band) return character_fail(error, "Out of memory");
	for (int b = 0; b < c->bands; b++) {
		const json_t *band = json_at(bands, b), *trunk = json_get(band, "trunk");
		clothes_band_t *out = &c->band[b];
		if (!clothes_json_number(json_get(band, "front"), &out->front) || !clothes_json_number(json_get(band, "back"), &out->back) ||
		    !clothes_json_list(json_get(band, "side"), out->side, 3) || !trunk)
			return character_fail(error, "paint.bands need front, back, three side heights and trunk paths");
		for (int k = 0; k < 2; k++) {
			const json_t *path = json_get(trunk, VIEW_NAMES[k]);
			if (!path || path->kind != JSON_ARRAY || path->count < 2) return character_fail(error, "paint.bands need trunk paths of at least two points");
			out->count[k] = path->count;
			out->trunk[k] = calloc((size_t)path->count, sizeof *out->trunk[k]), out->grid[k] = calloc((size_t)path->count, sizeof *out->grid[k]);
			if (!out->trunk[k] || !out->grid[k]) return character_fail(error, "Out of memory");
			for (int i = 0; i < path->count; i++) {
				if (!clothes_json_number(json_at(path, i), &out->trunk[k][i])) return character_fail(error, "paint.bands need numbers along the trunk");
				out->grid[k][i] = clothes_grid(path->count, i);
			}
		}
	}
	return true;
}

/* The painted panels whose cut lines are straightened in the drawing, and their paths. */
static bool clothes_edges_take(clothes_t *c, const json_t *edges, char error[CHARACTER_ERROR]) {
	c->edges = edges && edges->kind == JSON_ARRAY ? edges->count : 0;
	c->edge = calloc((size_t)c->edges + 1, sizeof *c->edge);
	if (!c->edge) return character_fail(error, "Out of memory");
	for (int i = 0; i < c->edges; i++) {
		const json_t *edge = json_at(edges, i), *view = json_get(edge, "view");
		clothes_edge_t *out = &c->edge[i];
		if (!view || view->kind != JSON_STRING || !view->string) return character_fail(error, "paint.edges need a view");
		out->view = !strcmp(view->string, "front") ? VIEW_FRONT : !strcmp(view->string, "back") ? VIEW_BACK : VIEW_SIDE;
		if (!clothes_json_pairs(json_get(edge, "path"), &out->x, &out->y, &out->count, error)) return false;
		out->mean = 0;
		for (int k = 0; k < out->count; k++) out->mean += out->x[k];
		out->mean /= out->count;
	}
	return true;
}

/* The stripe down the outside of the sleeve, from its path, the width of its half and the end of the path. */
static bool clothes_stripe_take(clothes_t *c, const json_t *stripe, char error[CHARACTER_ERROR]) {
	c->stripe_on = stripe && stripe->kind == JSON_OBJECT;
	if (!c->stripe_on) return true;
	if (!clothes_json_pairs(json_get(stripe, "path"), &c->stripe_x, &c->stripe_y, &c->stripes, error) || !clothes_json_number(json_get(stripe, "half"), &c->stripe_half))
		return character_fail(error, "paint.stripe needs a path and a half width");
	c->stripe_end = c->stripe_y[c->stripes - 1];
	return true;
}

/* garments.py `Projection.__init__` and the traced edges of `body.traced`: each view and way, with the trunk and inner edge smoothed over the steady rows. */
static bool clothes_trace(clothes_t *c, char error[CHARACTER_ERROR]) {
	const sheet_t *sheet = c->sheet;
	static const view_t VIEWS_TRACED[2] = {VIEW_FRONT, VIEW_BACK};
	double *cost = calloc((size_t)sheet->width * sheet->height + 1, sizeof *cost);
	if (!cost) return character_fail(error, "Out of memory");
	bool ok = sections_cost(sheet, cost, error);
	for (int v = 0; ok && v < 2; v++) {
		sections_way_t way[SECTIONS_WAYS];
		memset(way, 0, sizeof way);
		ok = sections_trace_view(c->drawn, cost, VIEWS_TRACED[v], way, error);
		for (int w = 0; ok && w < SECTIONS_WAYS; w++) {
			clothes_traced_t *t = &c->traced[VIEWS_TRACED[v]][w];
			t->rows = way[w].rows;
			t->x = calloc((size_t)t->rows + 1, sizeof *t->x);
			if (!t->x) ok = character_fail(error, "Out of memory");
			for (int r = 0; ok && r < t->rows; r++) t->x[r] = way[w].top + r;
			/* the way is owned by the traced edges from here on */
			t->trunk = way[w].trunk, t->inner = way[w].arm, t->outer = way[w].outer;
			way[w].trunk = way[w].arm = way[w].outer = NULL;
			ok = ok && rows_smooth(t->trunk, t->rows, GARMENTS_STEADY) && rows_smooth(t->inner, t->rows, GARMENTS_STEADY);
		}
		sections_way_free(&way[0]), sections_way_free(&way[1]);
	}
	free(cost);
	return ok ? true : character_fail(error, "The drawing cannot be traced");
}

/* The set-up of the torso: stand, bare and covered flags, the inset, bands, edges and stripe from the paint, ridges and plain tables. */
static bool clothes_trunk_take(clothes_t *c, char error[CHARACTER_ERROR]) {
	const json_t *paint = json_get(c->spec->json, "paint"), *garment = json_get(c->spec->json, "garment");
	const json_t *kind = json_get(json_get(garment, "sleeve"), "kind");
	const bool is_kind_string = kind && kind->kind == JSON_STRING && kind->string;
	const int height = c->sheet->height, width = c->sheet->width;
	c->stand = calloc(1, sizeof *c->stand);
	if (!c->stand) return character_fail(error, "Out of memory");
	if (!stand_take(c->stand, c->mesh, c->rig, c->drawn, error)) return false;
	c->armpit = c->stand->armpit, c->toe = c->stand->toe;
	c->bare = is_kind_string && !strcmp(kind->string, "bare");
	c->has_covered = is_kind_string && !strcmp(kind->string, "short");
	if (c->has_covered) {
		const section_t hem = arm_section(c->arm, arm_hem(c->arm), NAN);
		c->covered = hem.centre.y - hem.outward.y * hem.wide;
	}
	const json_t *stripe = json_get(paint, "stripe"), *inset = stripe && stripe->kind == JSON_OBJECT ? json_get(stripe, "inset") : NULL;
	c->inside[VIEW_FRONT] = c->inside[VIEW_BACK] = GARMENTS_INSIDE;
	if (inset && inset->kind == JSON_ARRAY && inset->count == 2 &&
	    (!clothes_json_number(json_at(inset, 0), &c->inside[VIEW_FRONT]) || !clothes_json_number(json_at(inset, 1), &c->inside[VIEW_BACK])))
		return character_fail(error, "paint.stripe inset needs two numbers");
	if (!clothes_stripe_take(c, stripe, error) || !clothes_bands_take(c, json_get(paint, "bands"), error) || !clothes_edges_take(c, json_get(paint, "edges"), error) ||
	    !clothes_trace(c, error))
		return false;
	for (int v = 0; v < 2; v++) {
		const view_t view = v ? VIEW_BACK : VIEW_FRONT;
		const int chest = (int)nearbyint(c->drawn->floor[view] - c->armpit / c->drawn->scale[view]);
		c->ridge[view] = calloc((size_t)width + 1, sizeof *c->ridge[view]);
		if (!c->ridge[view]) return character_fail(error, "Out of memory");
		sheet_ridge(c->sheet, chest, c->ridge[view]);
	}
	for (int i = 0; i < c->edges; i++)
		if (!clothes_edge_prepare(c, &c->edge[i], error)) return false;
	c->plain_rows = calloc((size_t)height + 1, sizeof *c->plain_rows);
	if (!c->plain_rows) return character_fail(error, "Out of memory");
	for (int r = 0; r < height; r++) c->plain_rows[r] = r + .5;
	for (int v = 0; v < 2; v++) {
		const view_t view = v ? VIEW_BACK : VIEW_FRONT;
		for (int w = 0; w < 2; w++)
			if (!clothes_plain_table(c, view, w ? 1 : -1, error)) return false;
	}
	return true;
}

/* garments.py `colour` and the paint of the torso: the raster of its points and normals, the colour on the fine chart, then the atlas. */
static bool clothes_torso_paint(clothes_t *c, atlas_t *atlas, char error[CHARACTER_ERROR]) {
	const group_t group = GROUP_TORSO;
	const int fine = c->width * GARMENTS_FINE, count = c->mesh->faces[group];
	const box_t box = canvas_panel(group, c->width), fine_box = box_times(box, GARMENTS_FINE);
	const int vertices = c->mesh->vertices;
	int (*faces)[3] = calloc((size_t)count + 1, sizeof *faces);
	uint8_t *mask = NULL;
	plane_t found = {0}, colour = {0};
	if (!faces) return character_fail(error, "Out of memory");
	for (int v = 0; v < vertices; v++)
		for (int k = 0; k < 2; k++) c->uv[v][k] = c->mesh->vertex[v].chart[k] / GARMENTS_ATLAS_SAMPLES * fine;
	for (int v = 0; v < vertices; v++) {
		const vec_t p = c->stand->point[v], n = c->stand->normal[v];
		c->values[6 * v] = p.x, c->values[6 * v + 1] = p.y, c->values[6 * v + 2] = p.z;
		c->values[6 * v + 3] = n.x, c->values[6 * v + 4] = n.y, c->values[6 * v + 5] = n.z;
	}
	for (int f = 0; f < count; f++)
		for (int k = 0; k < 3; k++) faces[f][k] = c->mesh->face[group][f][k];
	bool ok = canvas_raster(c->uv, c->values, 6, faces, count, fine_box, &found, &mask, error);
	free(faces);
	ok = ok && clothes_torso_colour(c, &found, mask, GARMENTS_TORSO_BLUR * c->blur, &colour, error);
	ok = ok && plane_shrink(&colour, &mask, GARMENTS_FINE, error);
	ok = ok && plane_spread(&colour, mask, c->width / 32, error);
	if (ok) canvas_paste(atlas, box, &colour, mask);
	plane_free(&found), plane_free(&colour), free(mask);
	return ok;
}

static bool clothes_opening_take(clothes_t *c, char error[CHARACTER_ERROR]) {
	const json_t *kind = json_get(json_get(json_get(c->spec->json, "garment"), "sleeve"), "kind");
	const bool short_sleeve = kind && kind->kind == JSON_STRING && kind->string && !strcmp(kind->string, "short");
	const bool rolled = kind && kind->kind == JSON_STRING && kind->string && !strcmp(kind->string, "rolled");
	c->open = NULL;
	if (!short_sleeve && !rolled) return true;
	const char *pair[2] = {short_sleeve ? "forearmPair" : "forearmLower", short_sleeve ? "forearm" : "forearmHem"};
	const int n = c->mesh->vertices;
	clothes_open_t *o = calloc(1, sizeof *o);
	if (!o) return character_fail(error, "Out of memory");
	o->below = calloc((size_t)n + 1, sizeof *o->below), o->along = calloc((size_t)n + 1, sizeof *o->along);
	o->hem = calloc((size_t)n + 1, sizeof *o->hem), o->inner = calloc((size_t)n + 1, sizeof *o->inner);
	double (*line)[3] = calloc(GARMENTS_ALONG, sizeof *line), start[GARMENTS_ALONG], grid[GARMENTS_ALONG];
	if (!o->below || !o->along || !o->hem || !o->inner || !line) {
		free(o->below), free(o->along), free(o->hem), free(o->inner), free(o), free(line);
		return character_fail(error, "Out of memory");
	}
	for (int i = 0; i < GARMENTS_ALONG; i++) {
		const vec_t p = arm_centre(c->arm, clothes_station(i));
		line[i][0] = p.x, line[i][1] = p.y, line[i][2] = p.z, grid[i] = clothes_station(i);
	}
	start[0] = 0;
	for (int i = 1; i < GARMENTS_ALONG; i++) {
		double d[3], len = 0;
		for (int k = 0; k < 3; k++) d[k] = line[i][k] - line[i - 1][k], len += d[k] * d[k];
		start[i] = start[i - 1] + sqrt(len);
	}
	for (int v = 0; v < n; v++) {
		const vec_t p = c->stand->point[v];
		const double place[3] = {fabs(p.x), fabs(p.y), p.z};
		double best = INFINITY, bestpart = 0;
		int near = 0;
		for (int s = 0; s + 1 < GARMENTS_ALONG; s++) {
			double steps[3], rel[3], lensq = 0, dot = 0, part, dist = 0;
			for (int k = 0; k < 3; k++) steps[k] = line[s + 1][k] - line[s][k], lensq += steps[k] * steps[k];
			for (int k = 0; k < 3; k++) rel[k] = place[k] - line[s][k], dot += rel[k] * steps[k];
			part = clothes_clip(dot / lensq, 0, 1);
			for (int k = 0; k < 3; k++) dist += (rel[k] - part * steps[k]) * (rel[k] - part * steps[k]);
			dist = sqrt(dist);
			if (dist < best) best = dist, near = s, bestpart = part;
		}
		{
			double steps[3], longs = 0;
			for (int k = 0; k < 3; k++) steps[k] = line[near + 1][k] - line[near][k], longs += steps[k] * steps[k];
			longs = sqrt(longs);
			o->along[v][0] = steps[0] / longs, o->along[v][1] = steps[1] / longs, o->along[v][2] = steps[2] / longs;
			o->below[v] = start[near] + bestpart * longs;
		}
	}
	int *ids = calloc((size_t)n * 2 + 1, sizeof *ids);
	if (!ids) return character_fail(error, "Out of memory");
	const int hem_ids = clothes_ring_flags(c, pair[0], o->hem, ids);
	double hem_sum = 0;
	for (int i = 0; i < hem_ids; i++) hem_sum += o->below[ids[i]];
	const double hem_mean = hem_sum / hem_ids;
	clothes_ring_flags(c, pair[1], o->inner, ids);
	free(ids);
	for (int v = 0; v < n; v++) o->below[v] = o->below[v] - hem_mean;
	double low_t, high_t;
	arm_hem_reach(c->arm, &low_t, &high_t);
	const double first = clothes_interp(low_t, grid, start, GARMENTS_ALONG) - hem_mean;
	const double last = clothes_interp(high_t, grid, start, GARMENTS_ALONG) - hem_mean;
	o->late = clothes_max(-first, 0), o->low = clothes_max(last, 0);
	o->hem_max = -INFINITY, o->inner_min = INFINITY;
	for (int v = 0; v < n; v++) {
		if (o->hem[v]) o->hem_max = fmax(o->hem_max, o->below[v]);
		if (o->inner[v]) o->inner_min = fmin(o->inner_min, o->below[v]);
	}
	o->inner_min = fmin(o->inner_min, -1e-4);
	o->vertices = n;
	free(line);
	c->open = o;
	return true;
}

static void clothes_open_free(clothes_open_t *o) {
	if (!o) return;
	free(o->below), free(o->along), free(o->hem), free(o->inner), free(o);
}

/* garments.py `_wrap` stations: the middle line of the arm, its sections and their turning. */
static bool clothes_wrap_take(clothes_t *c, clothes_wrap_t *w) {
	for (int i = 0; i < GARMENTS_ALONG; i++) {
		const vec_t p = arm_centre(c->arm, clothes_station(i));
		const section_t s = arm_section(c->arm, clothes_station(i), NAN);
		w->line[i][0] = p.x, w->line[i][1] = p.y, w->line[i][2] = p.z;
		w->outward[i][0] = s.outward.x, w->outward[i][1] = s.outward.y, w->outward[i][2] = s.outward.z;
		w->half[i] = s.wide, w->depth[i] = s.deep;
	}
	/* numpy.gradient along the stations, then unit length */
	for (int i = 0; i < GARMENTS_ALONG; i++) {
		const int a = i == 0 ? 0 : i - 1, b = i == GARMENTS_ALONG - 1 ? GARMENTS_ALONG - 1 : i + 1;
		const double span = i == 0 || i == GARMENTS_ALONG - 1 ? 1 : 2;
		double gx = (w->line[b][0] - w->line[a][0]) / span, gy = (w->line[b][1] - w->line[a][1]) / span;
		const double len = sqrt(gx * gx + gy * gy);
		w->way[i][0] = gx / len, w->way[i][1] = gy / len;
	}
	return true;
}

/* garments.py `_arm`: the arm as the front or the back view shows it. */
static bool clothes_arm_sample(const clothes_t *c, view_t view, double x, double y, double rows, double blur, double rgb[3]) {
	const int way = view == VIEW_FRONT ? -1 : 1;
	const double scale = c->drawn->scale[view];
	double away = fabs(x) / scale;
	const double outer = clothes_sides(c, view, way, y, CLOTHES_TRACE_OUTER) - GARMENTS_EDGE;
	const double inner = clothes_min(clothes_sides(c, view, way, y, CLOTHES_TRACE_INNER) + GARMENTS_EDGE, outer);
	const double turned = clothes_clip(away > outer ? 2 * outer - away : away < inner ? 2 * inner - away : away, inner, outer);
	const bool low = y < c->armpit;
	away = low ? turned : clothes_min(away, outer - c->inside[view] + GARMENTS_EDGE);
	const double column = c->spec->axes[view] + way * away;
	double seen = 0;
	const double row = low ? rows : clothes_max(rows, clothes_top(c, view, column));
	return picture_look(c->picture, column, row, false, blur, rgb, &seen);
}

/* garments.py `_wrapped`: a spread arm as the front or the back view shows it. */
static bool clothes_wrapped_sample(const clothes_t *c, const clothes_wrap_t *w, view_t view, double x, double y, double z, double blur, double rgb[3]) {
	const double scale = c->drawn->scale[view];
	double place[2] = {fabs(x), y};
	int near = 0;
	double best = INFINITY;
	for (int i = 0; i < GARMENTS_ALONG; i++) {
		const double dx = place[0] - w->line[i][0], dy = place[1] - w->line[i][1];
		const double d = dx * dx + dy * dy;
		if (d < best) best = d, near = i;
	}
	const double offx = place[0] - w->line[near][0], offy = place[1] - w->line[near][1];
	const double along = offx * w->way[near][0] + offy * w->way[near][1];
	const double across = (offx * w->outward[near][0] + offy * w->outward[near][1]) / w->half[near];
	const double ahead = fabs(z - w->line[near][2]) / w->depth[near];
	const double turn = atan2(across, ahead) / (GARMENTS_PI / 2);
	double spot[2];
	for (int k = 0; k < 2; k++) spot[k] = w->line[near][k] + w->way[near][k] * along + w->outward[near][k] * (turn * (w->half[near] - GARMENTS_EDGE * scale));
	const int side = view == VIEW_FRONT ? -1 : 1;
	const double seam = clothes_sides(c, view, side, c->armpit, CLOTHES_TRACE_TRUNK) * scale + GARMENTS_INK * scale;
	const double push = clothes_max(seam - spot[0], 0) / clothes_max(w->way[near][0], .3);
	for (int k = 0; k < 2; k++) spot[k] = spot[k] + w->way[near][k] * push;
	const bool beside = fabs(place[0] - seam + GARMENTS_INK * scale) < GARMENTS_INK * scale;
	if (beside && y > c->armpit) place[0] = 2 * seam - place[0];
	const double worn = clothes_clip((place[0] - seam) / scale / GARMENTS_JOIN, 0, 1);
	const double share = y > c->armpit ? worn : 1;
	for (int k = 0; k < 2; k++) spot[k] = place[k] + (spot[k] - place[k]) * share;
	const double column = c->spec->axes[view] + side * spot[0] / scale;
	const double row = c->drawn->floor[view] - spot[1] / scale;
	double seen = 0;
	return picture_look(c->picture, column, clothes_max(row, clothes_top(c, view, column) - c->inside[view] + GARMENTS_EDGE), false, blur, rgb, &seen);
}

/* garments.py `_rows` for the sleeve: the front, the side and the back row, with every drawn band laid level. */
static clothes_rows_t clothes_sleeve_rows(const clothes_t *c, double y, double ahead) {
	const drawing_t *d = c->drawn;
	clothes_rows_t rows = {d->floor[VIEW_FRONT] - y / d->scale[VIEW_FRONT], d->floor[VIEW_SIDE] - y / d->scale[VIEW_SIDE], d->floor[VIEW_BACK] - y / d->scale[VIEW_BACK]};
	if (!c->bands) return rows;
	const double depth = clothes_clip(ahead, -1, 1), drop[3] = {-1, 0, 1};
	const double front0 = rows.front, back0 = rows.back;
	for (int b = 0; b < c->bands; b++) {
		const clothes_band_t *band = &c->band[b];
		const double ahead_b = front0 - band->trunk[0][0], behind_b = back0 - band->trunk[1][0];
		const double level = (ahead_b + behind_b) / 2;
		rows.front = clothes_follow(rows.front, band->front, ahead_b);
		rows.side = clothes_follow(rows.side, clothes_interp(-depth, drop, band->side, 3), level);
		rows.back = clothes_follow(rows.back, band->back, behind_b);
	}
	return rows;
}

/* garments.py `_emerging`: the light of the lining of an open sleeve and of the arm inside it. Moves the points of `found` as Python does. */
static bool clothes_emerging(clothes_t *c, const int (*faces)[3], int count, const box_t box, plane_t *found, plane_t *light, char error[CHARACTER_ERROR]) {
	const clothes_open_t *o = c->open;
	double (*uv)[2] = calloc((size_t)count * 3 + 1, sizeof *uv);
	double *values = calloc((size_t)count * 3 * 7 + 1, sizeof *values);
	int (*corner)[3] = calloc((size_t)count + 1, sizeof *corner);
	uint8_t *mask = NULL;
	plane_t seen = {0};
	bool ok = uv && values && corner;
	if (!ok) return free(uv), free(values), free(corner), character_fail(error, "Out of memory");
	for (int f = 0; f < count; f++) {
		const bool hem = o->hem[faces[f][0]] || o->hem[faces[f][1]] || o->hem[faces[f][2]];
		const bool inner = o->inner[faces[f][0]] || o->inner[faces[f][1]] || o->inner[faces[f][2]];
		const double sides[3] = {hem && inner, inner && !hem, hem && !inner};
		for (int k = 0; k < 3; k++) {
			const int v = faces[f][k], at = 3 * f + k;
			uv[at][0] = c->uv[v][0], uv[at][1] = c->uv[v][1];
			values[at * 7] = o->below[v];
			values[at * 7 + 1] = o->along[v][0], values[at * 7 + 2] = o->along[v][1], values[at * 7 + 3] = o->along[v][2];
			values[at * 7 + 4] = sides[0], values[at * 7 + 5] = sides[1], values[at * 7 + 6] = sides[2];
			corner[f][k] = at;
		}
	}
	ok = canvas_raster(uv, values, 7, corner, count, box, &seen, &mask, error);
	free(uv), free(values), free(corner);
	if (!ok) return false;
	const int width = seen.width, height = seen.height;
	if (!plane_make(light, width, height, 1, error)) return free(mask), plane_free(&seen), false;
	for (int i = 0; i < width * height; i++) {
		light->at[i] = 1;
		if (!mask[i]) continue;
		const float *s = seen.at + (size_t)i * 7;
		const double below = s[0], along[3] = {s[1], s[2], s[3]};
		const bool lining = s[4] > .5, arm = s[5] > .5, cloth = s[6] > .5;
		float *p = found->at + (size_t)i * 6;
		const double lift = (arm ? 2 * clothes_max(GARMENTS_CLEAR_HEM + o->low - below, 0) : 0) - (lining ? GARMENTS_CLEAR_HEM + o->late : 0);
		for (int k = 0; k < 3; k++) p[k] += (float)(along[k] * lift);
		const double end = o->late + GARMENTS_CLEAR_HEM, past = clothes_max(below + end + GARMENTS_STRETCH, 0);
		const double drop = cloth ? past * (1 - GARMENTS_STRETCH / (o->hem_max + end + GARMENTS_STRETCH)) : 0;
		for (int k = 0; k < 3; k++) p[k] -= (float)(along[k] * drop);
		const double deep = clothes_clip(below / o->inner_min, 0, 1);
		const double tone = below < 0 ? GARMENTS_DARK_HIGH + (GARMENTS_DARK_LOW - GARMENTS_DARK_HIGH) * deep
		                              : GARMENTS_DARK_HIGH + (1 - GARMENTS_DARK_HIGH) * pow(clothes_clip(below / GARMENTS_SHADOW, 0, 1), .7);
		light->at[i] = (float)((lining || arm) ? tone : 1.);
	}
	free(mask), plane_free(&seen);
	return true;
}

/* Values of the vertices for the rasters of the torso and the sleeves: points shifted as the stand, and normals. */
static void clothes_set_values(clothes_t *c) {
	for (int v = 0; v < c->mesh->vertices; v++) {
		const vec_t p = c->stand->point[v], n = c->stand->normal[v];
		c->values[6 * v] = p.x, c->values[6 * v + 1] = p.y, c->values[6 * v + 2] = p.z;
		c->values[6 * v + 3] = n.x, c->values[6 * v + 4] = n.y, c->values[6 * v + 5] = n.z;
	}
}

/* garments.py `colour` for a sleeve: the colour of every texel of the fine chart, all of it, as join blurs across the mask. */
static bool clothes_sleeve_colour(clothes_t *c, const plane_t *found, const plane_t *light, const uint8_t *mask, const clothes_wrap_t *wrap, double blur,
                                  plane_t *out, char error[CHARACTER_ERROR]) {
	const int width = found->width, height = found->height, count = width * height;
	const double side_scale = c->drawn->scale[VIEW_SIDE];
	plane_t front = {0}, back = {0}, side = {0}, ahead_f = {0}, back_f = {0}, across_f = {0}, both = {0};
	double *rows_side = calloc((size_t)count + 1, sizeof *rows_side), *zs = calloc((size_t)count + 1, sizeof *zs), *ys = calloc((size_t)count + 1, sizeof *ys);
	uint8_t *outside = calloc((size_t)count + 1, 1);
	bool ok = rows_side && zs && ys && outside && plane_make(&front, width, height, 3, error) && plane_make(&back, width, height, 3, error) &&
	          plane_make(&side, width, height, 3, error) && plane_make(&ahead_f, width, height, 1, error) && plane_make(&back_f, width, height, 1, error) &&
	          plane_make(&across_f, width, height, 1, error) && plane_make(&both, width, height, 3, error);
	if (!ok) {
		character_fail(error, "Out of memory");
		free(rows_side), free(zs), free(ys), free(outside);
		plane_free(&front), plane_free(&back), plane_free(&side), plane_free(&ahead_f), plane_free(&back_f), plane_free(&across_f), plane_free(&both);
		return false;
	}
	const int stations = c->arm->stations;
	double turn_sum = 0;
	for (int i = 0; i < count; i++) {
		const float *f = found->at + (size_t)i * 6;
		const double x = f[0], y = f[1], z = f[2], across = f[3], ahead = f[5];
		const clothes_rows_t rows = clothes_sleeve_rows(c, y, clothes_clip(ahead, -1, 1));
		double rgb[3];
		if (c->drawn->spread_arms) {
			clothes_wrapped_sample(c, wrap, VIEW_FRONT, x, y, z, blur, rgb);
			for (int ch = 0; ch < 3; ch++) front.at[3 * i + ch] = (float)rgb[ch];
			clothes_wrapped_sample(c, wrap, VIEW_BACK, x, y, z, blur, rgb);
			for (int ch = 0; ch < 3; ch++) back.at[3 * i + ch] = (float)rgb[ch];
		} else {
			clothes_arm_sample(c, VIEW_FRONT, x, y, rows.front, blur, rgb);
			for (int ch = 0; ch < 3; ch++) front.at[3 * i + ch] = (float)rgb[ch];
			clothes_arm_sample(c, VIEW_BACK, x, y, rows.back, blur, rgb);
			for (int ch = 0; ch < 3; ch++) back.at[3 * i + ch] = (float)rgb[ch];
		}
		const double middle = sections_reverse(c->arm->side[0], c->arm->side[1], stations, y);
		const double reach = sections_reverse(c->arm->side[0], c->arm->side[2], stations, y) - GARMENTS_EDGE * side_scale;
		double aside = z - middle;
		if (fabs(aside) > reach) aside = clothes_sign(aside) * clothes_max(2 * reach - fabs(aside), 0);
		double side_rgb[3];
		picture_look(c->picture, c->toe - (middle + aside) / side_scale, rows.side, false, blur, side_rgb, NULL);
		for (int ch = 0; ch < 3; ch++) side.at[3 * i + ch] = (float)side_rgb[ch];
		double across_v = across;
		if (c->has_covered) across_v = across_v - GARMENTS_SHY * clothes_clip(1 - (c->covered - y) / side_scale / (3 * GARMENTS_FADE), 0, 1) * (y < c->covered);
		across_f.at[i] = (float)across_v;
		ahead_f.at[i] = (float)ahead;
		back_f.at[i] = (float)-ahead;
		rows_side[i] = rows.side, zs[i] = z, ys[i] = y, outside[i] = across > 0;
		if (mask[i]) turn_sum += ahead * (double)(i % width - (width - 1) / 2.0);
	}
	const int turn = turn_sum > 0 ? -1 : 1;
	/* the order of the views across the chart: front, side and back, or reversed */
	const plane_t *colours[3], *facings[3];
	const plane_t *both_colours[2], *both_facings[2];
	if (turn > 0) {
		colours[0] = &front, facings[0] = &ahead_f, colours[1] = &side, facings[1] = &across_f, colours[2] = &back, facings[2] = &back_f;
		both_colours[0] = &front, both_facings[0] = &ahead_f, both_colours[1] = &back, both_facings[1] = &back_f;
	} else {
		colours[0] = &back, facings[0] = &back_f, colours[1] = &side, facings[1] = &across_f, colours[2] = &front, facings[2] = &ahead_f;
		both_colours[0] = &back, both_facings[0] = &back_f, both_colours[1] = &front, both_facings[1] = &ahead_f;
	}
	if (c->drawn->spread_arms) {
		ok = plane_join(both_colours, both_facings, 2, mask, GARMENTS_FINE, NULL, out, error);
		if (ok && light) for (int i = 0; i < count * 3; i++) out->at[i] *= light->at[i / 3];
		goto done;
	}
	if (c->stripe_on) {
		ok = plane_join(both_colours, both_facings, 2, mask, GARMENTS_FINE, NULL, &both, error);
		for (int i = 0; ok && i < count; i++) {
			const double weight = clothes_clip(rows_side[i] - c->stripe_end + .5, 0, 1) * clothes_clip((ys[i] - c->covered) / side_scale / 4 + 1, 0, 1);
			for (int ch = 0; ch < 3; ch++) side.at[3 * i + ch] = (float)(side.at[3 * i + ch] + (both.at[3 * i + ch] - side.at[3 * i + ch]) * weight);
		}
	}
	ok = ok && plane_join(colours, facings, 3, mask, GARMENTS_FINE, NULL, out, error);
	if (ok) {
			/* the stripe is laid over the joined cloth, then the light multiplies it */
		plane_t striped_plane = {0};
		ok = plane_make(&striped_plane, width, height, 3, error);
		if (ok) {
			for (int i = 0; i < count; i++) {
				double rgb[3];
				for (int ch = 0; ch < 3; ch++) rgb[ch] = out->at[3 * i + ch];
				ok = clothes_striped(c, rgb, outside[i], zs[i], rows_side[i], blur);
				const double lit = light ? light->at[i] : 1;
				for (int ch = 0; ch < 3; ch++) striped_plane.at[3 * i + ch] = (float)(rgb[ch] * lit);
				if (!ok) break;
			}
			plane_free(out);
			*out = striped_plane;
		}
	}
done:
	free(rows_side), free(zs), free(ys), free(outside);
	plane_free(&front), plane_free(&back), plane_free(&side), plane_free(&ahead_f), plane_free(&back_f), plane_free(&across_f), plane_free(&both);
	if (!ok) return character_fail(error, "The drawing cannot be read");
	return true;
}

/* The service arm or the cuff: the raster of the sleeve's faces on the left side, its colour, shrunk and spread, and pasted. */
static bool clothes_sleeve_paint(clothes_t *c, atlas_t *atlas, group_t group, char error[CHARACTER_ERROR]) {
	const int count = c->mesh->faces[group];
	const box_t box = canvas_panel(group, c->width), fine_box = box_times(box, GARMENTS_FINE);
	int (*faces)[3] = calloc((size_t)count + 1, sizeof *faces);
	int n = 0;
	uint8_t *mask = NULL;
	plane_t found = {0}, light = {0}, colour = {0};
	clothes_wrap_t *wrap = calloc(1, sizeof *wrap);
	if (!faces || !wrap) return free(faces), free(wrap), character_fail(error, "Out of memory");
	clothes_set_values(c);
	for (int f = 0; f < count; f++) {
		const int *tri = c->mesh->face[group][f];
		const double mean = (c->values[6 * tri[0]] + c->values[6 * tri[1]] + c->values[6 * tri[2]]) / 3;
		if (mean > 0) faces[n][0] = tri[0], faces[n][1] = tri[1], faces[n][2] = tri[2], n++;
	}
	for (int v = 0; v < c->mesh->vertices; v++)
		for (int k = 0; k < 2; k++) c->uv[v][k] = c->mesh->vertex[v].chart[k] / GARMENTS_ATLAS_SAMPLES * (c->width * GARMENTS_FINE);
	bool ok = clothes_opening_take(c, error) && clothes_wrap_take(c, wrap) && canvas_raster(c->uv, c->values, 6, faces, n, fine_box, &found, &mask, error);
	if (ok && c->open) ok = clothes_emerging(c, faces, n, fine_box, &found, &light, error);
	ok = ok && clothes_sleeve_colour(c, &found, c->open ? &light : NULL, mask, wrap, GARMENTS_TORSO_BLUR * c->blur, &colour, error);
	ok = ok && plane_shrink(&colour, &mask, GARMENTS_FINE, error);
	ok = ok && plane_spread(&colour, mask, c->width / 32, error);
	if (ok) canvas_paste(atlas, box, &colour, mask);
	free(faces), free(wrap), free(mask);
	plane_free(&found), plane_free(&light), plane_free(&colour);
	clothes_open_free(c->open), c->open = NULL;
	return ok;
}

static bool clothes_paint(atlas_t *atlas, const mesh_t *mesh, const rig_t *rig, const arm_t *arm, picture_t *picture, const store_t *base,
                          const double around[MESH_VERTICES], char error[CHARACTER_ERROR]) {
	clothes_t c;
	bool ok = clothes_take(&c, mesh, rig, arm, picture, atlas->width, error) && picture_behind(picture, c.spec, error) &&
	          clothes_hands(&c, atlas, base, error) && clothes_legs(&c, around, error) &&
	          clothes_leg_paint(&c, 0, atlas, error) && clothes_leg_paint(&c, 1, atlas, error) &&
	          clothes_boot_paint(&c, atlas, GROUP_SHOE, false, error) && clothes_boot_paint(&c, atlas, GROUP_SOLE, true, error) &&
	          clothes_trunk_take(&c, error) && clothes_torso_paint(&c, atlas, error) && clothes_sleeve_paint(&c, atlas, GROUP_SLEEVE, error) &&
	          clothes_sleeve_paint(&c, atlas, GROUP_CUFF, error);
	clothes_free(&c);
	return ok;
}

#endif
