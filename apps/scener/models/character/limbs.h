#ifndef CHARACTER_LIMBS_H
#define CHARACTER_LIMBS_H
/* The first charts of the sleeves, trousers, ankles and shoes after the cut: the panels of pixel_uv.layout that these garments
 * use. The layout works on the 128-pixel atlas, and vertex.chart holds its texels doubled. Needs body.h before it. */
#include "body.h"

#pragma STDC FP_CONTRACT OFF

#define LIMBS_ATLAS 128
#define LIMBS_MASTER 512                /* uv of the body on the 512-pixel master */
#define LIMBS_PITCH .012                /* relax: the scale the triangles keep, in metres per texel */
#define LIMBS_STRENGTH .22              /* relax: stiffness towards the first chart */
#define LIMBS_ROUNDS 7                  /* relax: steps of the rotation fit at most */
#define LIMBS_HALVINGS 16               /* relax: halvings of a step that would fold a triangle */
#define LIMBS_FOLD .25                  /* relax: a triangle keeps this share of its first area */
#define LIMBS_SIDES .02                 /* both sides of a garment agree on the master to this many pixels */
#define LIMBS_DECIMALS 1000.            /* numpy rounds the rows of a cylinder to 3 decimals */
#define LIMBS_RTOL 1e-5                 /* numpy.isclose */
#define LIMBS_ATOL 1e-8
#define LIMBS_EDGE .5                   /* the box of a panel is half a texel inside its pixels */

typedef struct {
	const char *name;
	int master[4];             /* left, top, right, bottom on the 512-pixel master, from the jacket layout */
	int atlas[4];              /* the same panel on the 128-pixel atlas: pixel_uv.PANELS */
	bool cylinder;             /* measured round the leg, then pitched along it */
	bool seam;                 /* the opposite generator of the cylinder is the side seam */
	bool standing;             /* relaxed in the standing pose, not in the bind pose */
} limbs_panel_t;
static const limbs_panel_t LIMBS_PANELS[] = {
	{"trousers", {0, 352, 128, 512}, {50, 0, 104, 64}, true, true, false},
	{"service-arm", {224, 272, 320, 512}, {50, 64, 86, 116}, false, false, true},
	{"ankle", {128, 464, 224, 490}, {0, 116, 50, 128}, true, false, false},
	{"shoe", {128, 376, 224, 464}, {50, 116, 112, 128}, true, false, false},
};
#define LIMBS_PANEL_COUNT ((int)(sizeof LIMBS_PANELS / sizeof *LIMBS_PANELS))

typedef struct {
	vec_t points[MESH_VERTICES], stance[MESH_VERTICES];
	double uv[MESH_VERTICES][2];
	double chart[MESH_VERTICES][2];   /* texels of the 128-pixel atlas, where laid */
	bool laid[MESH_VERTICES];
	int (*tri)[3];                    /* every face of the body, group by group */
	int tris;
} limbs_t;

typedef struct { double key; int index; } limbs_key_t;

static bool limbs_fail(char error[CHARACTER_ERROR], const char *format, const char *name) {
	snprintf(error, CHARACTER_ERROR, format, name);
	return false;
}

static bool limbs_isclose(double a, double b) { return fabs(a - b) <= LIMBS_ATOL + LIMBS_RTOL * fabs(b); }

static double limbs_sign(double v) { return (v > 0) - (v < 0); }

/* The signed area of a triangle of pixels. */
static double limbs_signed(const double a[2], const double b[2], const double c[2]) {
	return (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1]);
}

/* numpy.round(value, 3). */
static double limbs_round3(double value) { return nearbyint(value * LIMBS_DECIMALS) / LIMBS_DECIMALS; }

/* Ascending by key, then by index: numpy's order for distinct keys, with the first of equal ones first. */
static int limbs_key_cmp(const void *a, const void *b) {
	const limbs_key_t *x = a, *y = b;
	if (x->key != y->key) return x->key < y->key ? -1 : 1;
	return (x->index > y->index) - (x->index < y->index);
}

/* Inverts the m by m matrix `a` by Gauss-Jordan elimination with partial pivoting, into `inv`. */
static bool limbs_invert(const double *a, int m, double *inv, char error[CHARACTER_ERROR]) {
	double *w = malloc(sizeof *w * (size_t)m * (size_t)m);
	if (!w) return character_fail(error, "Out of memory");
	memcpy(w, a, sizeof *w * (size_t)m * (size_t)m);
	memset(inv, 0, sizeof *inv * (size_t)m * (size_t)m);
	for (int i = 0; i < m; i++) inv[i * m + i] = 1;
	for (int c = 0; c < m; c++) {
		int pivot = c;
		for (int r = c + 1; r < m; r++)
			if (fabs(w[r * m + c]) > fabs(w[pivot * m + c])) pivot = r;
		if (w[pivot * m + c] == 0) {
			free(w);
			return character_fail(error, "Singular matrix");
		}
		for (int k = 0; k < m; k++) {
			double t = w[c * m + k];
			w[c * m + k] = w[pivot * m + k], w[pivot * m + k] = t;
			t = inv[c * m + k], inv[c * m + k] = inv[pivot * m + k], inv[pivot * m + k] = t;
		}
		double scale = w[c * m + c];
		for (int k = 0; k < m; k++) w[c * m + k] /= scale, inv[c * m + k] /= scale;
		for (int r = 0; r < m; r++) {
			if (r == c || w[r * m + c] == 0) continue;
			double factor = w[r * m + c];
			for (int k = 0; k < m; k++) w[r * m + k] -= factor * w[c * m + k], inv[r * m + k] -= factor * inv[c * m + k];
		}
	}
	free(w);
	return true;
}

/* Relaxation of one panel. Everything is a fixed-size work array of the fit, freed by limbs_fit_free on every path. */
typedef struct {
	double (*base)[2], (*delta)[2], (*residual)[2], (*proposed)[2];
	double (*turn)[2][2];      /* per triangle: the rotation target of its two axes */
	double (*grad)[2][3];      /* per triangle: the derivative of the two axes by its corners */
	double *gram, *weight, *orient, *minimum;
	int *free[2], count[2];
	double *inverse[2];
	bool *blocked;
} limbs_fit_t;

static void limbs_fit_free(limbs_fit_t *f) {
	free(f->base), free(f->delta), free(f->residual), free(f->proposed), free(f->turn), free(f->grad);
	free(f->gram), free(f->weight), free(f->orient), free(f->minimum), free(f->blocked);
	for (int k = 0; k < 2; k++) free(f->free[k]), free(f->inverse[k]);
	memset(f, 0, sizeof *f);
}

static bool limbs_fit_take(limbs_fit_t *f, int n, int faces, char error[CHARACTER_ERROR]) {
	f->base = calloc((size_t)n, sizeof *f->base), f->delta = calloc((size_t)n, sizeof *f->delta);
	f->residual = calloc((size_t)n, sizeof *f->residual), f->proposed = calloc((size_t)n, sizeof *f->proposed);
	f->turn = calloc((size_t)faces, sizeof *f->turn), f->grad = calloc((size_t)faces, sizeof *f->grad);
	f->gram = calloc((size_t)n * (size_t)n, sizeof *f->gram), f->weight = calloc((size_t)faces, sizeof *f->weight);
	f->orient = calloc((size_t)faces, sizeof *f->orient), f->minimum = calloc((size_t)faces, sizeof *f->minimum);
	f->blocked = calloc((size_t)n, sizeof *f->blocked);
	for (int k = 0; k < 2; k++) {
		f->free[k] = calloc((size_t)n, sizeof *f->free[k]);
		f->inverse[k] = calloc((size_t)n * (size_t)n, sizeof *f->inverse[k]);
	}
	bool ok = f->base && f->delta && f->residual && f->proposed && f->turn && f->grad && f->gram && f->weight && f->orient && f->minimum
	          && f->blocked && f->free[0] && f->free[1] && f->inverse[0] && f->inverse[1];
	return ok || character_fail(error, "Out of memory");
}

/* The geometry of every triangle in the rest pose, and its orientation on the chart. */
static void limbs_fit_frames(limbs_fit_t *f, const vec_t *points, const int (*tri)[3], int faces, const double (*base)[2]) {
	for (int t = 0; t < faces; t++) {
		vec_t p = points[tri[t][0]], u = vec_sub(points[tri[t][1]], p), v = vec_sub(points[tri[t][2]], p);
		double area = vec_length(vec_cross(u, v)), length = vec_length(u);
		double x = vec_dot(u, v) / length, orient = limbs_sign(limbs_signed(base[tri[t][0]], base[tri[t][1]], base[tri[t][2]]));
		double y = orient * area / length;
		f->orient[t] = orient;
		f->weight[t] = area;
		f->minimum[t] = LIMBS_FOLD * fabs(limbs_signed(base[tri[t][0]], base[tri[t][1]], base[tri[t][2]]));
		f->grad[t][0][0] = -1 / length, f->grad[t][0][1] = 1 / length, f->grad[t][0][2] = 0;
		f->grad[t][1][0] = (x / length - 1) / y, f->grad[t][1][1] = (-x / length) / y, f->grad[t][1][2] = 1 / y;
	}
}

/* The normal equations of the fit: the sum over the triangles of the area times the outer product of the derivatives. */
static void limbs_fit_gram(limbs_fit_t *f, const int (*tri)[3], int n, int faces) {
	for (int t = 0; t < faces; t++)
		for (int k = 0; k < 2; k++)
			for (int a = 0; a < 3; a++)
				for (int b = 0; b < 3; b++)
					f->gram[tri[t][a] * n + tri[t][b]] += f->grad[t][k][a] * f->weight[t] * f->grad[t][k][b];
}

/* The free corners of one axis, and the inverse of their stiffened normal equations. */
static bool limbs_fit_inverse(limbs_fit_t *f, int k, int n, const bool (*fixed)[2], double strength, char error[CHARACTER_ERROR]) {
	int m = 0;
	for (int i = 0; i < n; i++)
		if (!fixed[i][k]) f->free[k][m++] = i;
	f->count[k] = m;
	double *block = calloc((size_t)m * (size_t)m + 1, sizeof *block);
	if (!block) return character_fail(error, "Out of memory");
	for (int a = 0; a < m; a++)
		for (int b = 0; b < m; b++) block[a * m + b] = f->gram[f->free[k][a] * n + f->free[k][b]] + (a == b ? strength : 0);
	bool ok = m == 0 || limbs_invert(block, m, f->inverse[k], error);
	free(block);
	return ok;
}

/* One step of the rotation fit. Returns false when no step of the fit can be taken without folding a triangle. */
static bool limbs_fit_step(limbs_fit_t *f, const int (*tri)[3], int n, int faces, double (*chart)[2], double pitch, double strength) {
	for (int t = 0; t < faces; t++) {
		double d[2][2];
		for (int k = 0; k < 2; k++)
			for (int c = 0; c < 2; c++) {
				d[k][c] = 0;
				for (int j = 0; j < 3; j++) d[k][c] += f->grad[t][k][j] * chart[tri[t][j]][c];
			}
		double theta = atan2(d[0][1] - d[1][0], d[0][0] + d[1][1]);
		double cs = cos(theta) / pitch, sn = sin(theta) / pitch;
		f->turn[t][0][0] = cs, f->turn[t][0][1] = sn, f->turn[t][1][0] = -sn, f->turn[t][1][1] = cs;
	}
	memset(f->residual, 0, sizeof *f->residual * (size_t)n);
	for (int t = 0; t < faces; t++)
		for (int k = 0; k < 2; k++)
			for (int j = 0; j < 3; j++)
				for (int c = 0; c < 2; c++)
					f->residual[tri[t][j]][c] += f->grad[t][k][j] * (f->weight[t] * f->turn[t][k][c]);
	for (int i = 0; i < n; i++)
		for (int c = 0; c < 2; c++) {
			double pulled = 0;
			for (int m = 0; m < n; m++) pulled += f->gram[i * n + m] * chart[m][c];
			f->residual[i][c] = f->residual[i][c] - pulled + strength * (f->base[i][c] - chart[i][c]);
		}
	memset(f->delta, 0, sizeof *f->delta * (size_t)n);
	for (int k = 0; k < 2; k++) {
		int m = f->count[k];
		for (int a = 0; a < m; a++) {
			double sum = 0;
			for (int b = 0; b < m; b++) sum += f->inverse[k][a * m + b] * f->residual[f->free[k][b]][k];
			f->delta[f->free[k][a]][k] = sum;
		}
	}
	double low[2] = {f->base[0][0], f->base[0][1]}, high[2] = {f->base[0][0], f->base[0][1]};
	for (int i = 1; i < n; i++)
		for (int c = 0; c < 2; c++) {
			low[c] = f->base[i][c] < low[c] ? f->base[i][c] : low[c];
			high[c] = f->base[i][c] > high[c] ? f->base[i][c] : high[c];
		}
	for (int attempt = 0; attempt < LIMBS_HALVINGS; attempt++) {
		for (int i = 0; i < n; i++)
			for (int c = 0; c < 2; c++) {
				double v = chart[i][c] + f->delta[i][c];
				v = v < low[c] ? low[c] : v;
				f->proposed[i][c] = v > high[c] ? high[c] : v;
			}
		bool any = false;
		memset(f->blocked, 0, sizeof *f->blocked * (size_t)n);
		for (int t = 0; t < faces; t++) {
			const double *a = f->proposed[tri[t][0]], *b = f->proposed[tri[t][1]], *c = f->proposed[tri[t][2]];
			if (f->orient[t] * limbs_signed(a, b, c) < f->minimum[t]) {
				any = true;
				for (int j = 0; j < 3; j++) f->blocked[tri[t][j]] = true;
			}
		}
		if (!any) {
			memcpy(chart, f->proposed, sizeof *chart * (size_t)n);
			return true;
		}
		for (int i = 0; i < n; i++)
			if (f->blocked[i])
				for (int c = 0; c < 2; c++) f->delta[i][c] *= .5;
	}
	return false;
}

/* pixel_uv.relax: fits the rotations of the triangles at a constant pitch, and changes `chart` in place. */
static bool limbs_relax(const vec_t *points, int n, const int (*tri)[3], int faces, double (*chart)[2], const bool (*fixed)[2], double pitch,
                        double strength, char error[CHARACTER_ERROR]) {
	limbs_fit_t f;
	bool ok = false;
	memset(&f, 0, sizeof f);
	if (!limbs_fit_take(&f, n, faces, error)) goto done;
	memcpy(f.base, chart, sizeof *chart * (size_t)n);
	limbs_fit_frames(&f, points, tri, faces, (const double (*)[2])f.base);
	limbs_fit_gram(&f, tri, n, faces);
	for (int k = 0; k < 2; k++)
		if (!limbs_fit_inverse(&f, k, n, fixed, strength, error)) goto done;
	for (int round = 0; round < LIMBS_ROUNDS; round++)
		if (!limbs_fit_step(&f, tri, n, faces, chart, pitch, strength)) break;
	ok = true;
done:
	limbs_fit_free(&f);
	return ok;
}

/* pixel_uv.cylinder: measures the circumference of every row of the panel and pitches the rows along the centre line. */
static bool limbs_cylinder(const vec_t *points, const double (*uv)[2], double (*chart)[2], int count, const double box[4], char error[CHARACTER_ERROR]) {
	limbs_key_t *keys = malloc(sizeof *keys * (size_t)count);
	vec_t *centre = malloc(sizeof *centre * (size_t)count);
	double *arc = malloc(sizeof *arc * (size_t)count), *along = malloc(sizeof *along * (size_t)count);
	int *start = malloc(sizeof *start * ((size_t)count + 1));
	int rows = 0;
	if (!keys || !centre || !arc || !along || !start) {
		free(keys), free(centre), free(arc), free(along), free(start);
		return character_fail(error, "Out of memory");
	}
	for (int r = 0; r < count; r++) keys[r] = (limbs_key_t){limbs_round3(uv[r][1]), r};
	qsort(keys, (size_t)count, sizeof *keys, limbs_key_cmp);
	for (int a = 0; a < count; rows++) {
		int b = a;
		while (b < count && keys[b].key == keys[a].key) b++;
		start[rows] = a;
		for (int k = a; k < b; k++) keys[k].key = uv[keys[k].index][0];
		qsort(keys + a, (size_t)(b - a), sizeof *keys, limbs_key_cmp);
		arc[a] = 0;
		for (int k = a + 1; k < b; k++) arc[k] = arc[k - 1] + vec_length(vec_sub(points[keys[k].index], points[keys[k - 1].index]));
		for (int k = a; k < b; k++) chart[keys[k].index][0] = box[0] + (box[2] - box[0]) * arc[k] / arc[b - 1];
		vec_t sum = vec(0, 0, 0);
		for (int k = a; k < b - 1; k++) sum = vec_add(sum, points[keys[k].index]);
		centre[rows] = vec(sum.x / (b - a - 1), sum.y / (b - a - 1), sum.z / (b - a - 1));
		a = b;
	}
	start[rows] = count;
	along[0] = 0;
	for (int g = 1; g < rows; g++) along[g] = along[g - 1] + vec_length(vec_sub(centre[g], centre[g - 1]));
	for (int g = 0; g < rows; g++) {
		double t = along[g] / along[rows - 1];
		for (int k = start[g]; k < start[g + 1]; k++) chart[keys[k].index][1] = box[1] + (box[3] - box[1]) * t;
	}
	free(keys), free(centre), free(arc), free(along), free(start);
	return true;
}

/* The work arrays of one panel: its faces, vertices and the fit. Freed by limbs_work_free on every path. */
typedef struct {
	int *full, *side, *ids, *where, *reps, *rep_of, (*local)[3];
	bool *used, *side_used;
	double (*source)[2], (*chart)[2], (*target)[2], (*uvr)[2];
	bool (*fixed)[2];
	vec_t *posed, *pr;
	int nfull, nside, nids, nreps;
} limbs_work_t;

static void limbs_work_free(limbs_work_t *w) {
	free(w->full), free(w->side), free(w->ids), free(w->where), free(w->reps), free(w->rep_of), free(w->local);
	free(w->used), free(w->side_used), free(w->source), free(w->chart), free(w->target), free(w->uvr), free(w->fixed);
	free(w->posed), free(w->pr);
	memset(w, 0, sizeof *w);
}

static bool limbs_work_take(limbs_work_t *w, int n, int tris, char error[CHARACTER_ERROR]) {
	w->full = calloc((size_t)tris, sizeof *w->full), w->side = calloc((size_t)tris, sizeof *w->side);
	w->local = calloc((size_t)tris, sizeof *w->local), w->ids = calloc((size_t)n, sizeof *w->ids);
	w->where = calloc((size_t)n, sizeof *w->where), w->reps = calloc((size_t)n, sizeof *w->reps);
	w->rep_of = calloc((size_t)n, sizeof *w->rep_of), w->used = calloc((size_t)n, sizeof *w->used);
	w->side_used = calloc((size_t)n, sizeof *w->side_used), w->source = calloc((size_t)n, sizeof *w->source);
	w->chart = calloc((size_t)n, sizeof *w->chart), w->target = calloc((size_t)n, sizeof *w->target);
	w->uvr = calloc((size_t)n, sizeof *w->uvr), w->fixed = calloc((size_t)n, sizeof *w->fixed);
	w->posed = calloc((size_t)n, sizeof *w->posed), w->pr = calloc((size_t)n, sizeof *w->pr);
	bool ok = w->full && w->side && w->local && w->ids && w->where && w->reps && w->rep_of && w->used && w->side_used && w->source && w->chart
	          && w->target && w->uvr && w->fixed && w->posed && w->pr;
	return ok || character_fail(error, "Out of memory");
}

/* Copies the uv of the body, with the master rows that the cut moved the sleeves to. Every value has the atlas's float32 rounding. */
static void limbs_uv(limbs_t *lb, const mesh_t *mesh, const double *base, const double rows[MESH_VERTICES]) {
	for (int i = 0; i < mesh->vertices; i++) {
		for (int c = 0; c < 2; c++) lb->uv[i][c] = (double)(float)base[2 * i + c] * LIMBS_MASTER;
		if (!isnan(rows[i])) lb->uv[i][1] = rows[i];
	}
}

static bool limbs_all_faces(limbs_t *lb, const mesh_t *mesh, char error[CHARACTER_ERROR]) {
	lb->tris = 0;
	for (int g = 0; g < GROUPS; g++) lb->tris += mesh->faces[g];
	lb->tri = malloc(sizeof *lb->tri * (size_t)(lb->tris > 0 ? lb->tris : 1));
	if (!lb->tri) return character_fail(error, "Out of memory");
	int t = 0;
	for (int g = 0; g < GROUPS; g++)
		for (int f = 0; f < mesh->faces[g]; f++, t++) memcpy(lb->tri[t], mesh->face[g][f], sizeof lb->tri[t]);
	return true;
}

/* Sets the chart of the faces of one panel. The faces are those whose corners all lie in the panel on the master. */
static bool limbs_panel(limbs_t *lb, const mesh_t *mesh, const limbs_panel_t *p, char error[CHARACTER_ERROR]) {
	const int n = mesh->vertices, l = p->master[0], t = p->master[1], r = p->master[2], b = p->master[3];
	const double x0 = p->atlas[0] + LIMBS_EDGE, y0 = p->atlas[1] + LIMBS_EDGE, x1 = p->atlas[2] - LIMBS_EDGE, y1 = p->atlas[3] - LIMBS_EDGE;
	const double start[2] = {x0, y0}, span[2] = {x1 - x0, y1 - y0}, bounds[4] = {x0, y0, x1, y1};
	const double seam = (l + r) / 2.;
	limbs_work_t w;
	bool ok = false;
	memset(&w, 0, sizeof w);
	if (!limbs_work_take(&w, n, lb->tris, error)) goto done;
	for (int j = 0; j < lb->tris; j++) {
		bool inside = true;
		for (int k = 0; k < 3; k++) {
			const double *q = lb->uv[lb->tri[j][k]];
			inside = inside && q[0] >= l && q[0] < r && q[1] >= t && q[1] < b;
		}
		if (inside) w.full[w.nfull++] = j;
	}
	if (!w.nfull) {
		limbs_fail(error, "No faces in %s", p->name);
		goto done;
	}
	for (int i = 0; i < w.nfull; i++)
		for (int k = 0; k < 3; k++) w.used[lb->tri[w.full[i]][k]] = true;
	for (int v = 0; v < n; v++) {
		w.where[v] = w.used[v] ? w.nids : -1;
		if (w.used[v]) w.ids[w.nids++] = v;
	}
	/* Affine map of the panel's uv extent onto the atlas box. */
	double low[2] = {LIMBS_MASTER, LIMBS_MASTER}, high[2] = {-LIMBS_MASTER, -LIMBS_MASTER};
	for (int i = 0; i < w.nids; i++) {
		memcpy(w.source[i], lb->uv[w.ids[i]], sizeof w.source[i]);
		for (int c = 0; c < 2; c++) {
			low[c] = w.source[i][c] < low[c] ? w.source[i][c] : low[c];
			high[c] = w.source[i][c] > high[c] ? w.source[i][c] : high[c];
		}
	}
	for (int i = 0; i < w.nids; i++)
		for (int c = 0; c < 2; c++) w.chart[i][c] = start[c] + (w.source[i][c] - low[c]) / (high[c] - low[c]) * span[c];
	/* Faces whose corners have a positive mean x lie on the left side, and only that side is parameterized. */
	for (int i = 0; i < w.nfull; i++) {
		const int *tri = lb->tri[w.full[i]];
		double mean = (lb->points[tri[0]].x + lb->points[tri[1]].x + lb->points[tri[2]].x) / 3;
		if (!(mean > 0)) continue;
		w.side[w.nside++] = w.full[i];
		for (int k = 0; k < 3; k++) w.side_used[tri[k]] = true;
	}
	for (int v = 0; v < n; v++) {
		w.rep_of[v] = w.side_used[v] ? w.nreps : -1;
		if (w.side_used[v]) w.reps[w.nreps++] = v;
	}
	for (int i = 0; i < w.nside; i++)
		for (int k = 0; k < 3; k++) w.local[i][k] = w.rep_of[lb->tri[w.side[i]][k]];
	for (int r = 0; r < w.nreps; r++) {
		const int at = w.where[w.reps[r]];
		for (int c = 0; c < 2; c++) {
			w.target[r][c] = w.chart[at][c];
			w.fixed[r][c] = limbs_isclose(w.target[r][c], start[c]) || limbs_isclose(w.target[r][c], start[c] + span[c]);
		}
		memcpy(w.uvr[r], lb->uv[w.reps[r]], sizeof w.uvr[r]);
		w.pr[r] = lb->points[w.reps[r]];
	}
	if (p->cylinder && !limbs_cylinder(w.pr, (const double (*)[2])w.uvr, w.target, w.nreps, bounds, error)) goto done;
	if (p->seam)
		for (int r = 0; r < w.nreps; r++)
			if (limbs_isclose(w.uvr[r][0], seam)) {
				w.target[r][0] = (x0 + x1) / 2;
				w.fixed[r][0] = true;
			}
	for (int r = 0; r < w.nreps; r++) w.posed[r] = p->standing ? lb->stance[w.reps[r]] : lb->points[w.reps[r]];
	if (!limbs_relax(w.posed, w.nreps, (const int (*)[3])w.local, w.nside, w.target, (const bool (*)[2])w.fixed, LIMBS_PITCH, LIMBS_STRENGTH, error))
		goto done;
	/* Each vertex takes the chart of the mirrored station on the other side, which must lie at the same place on the master. */
	for (int i = 0; i < w.nids; i++) {
		int twin = 0;
		double best = 0;
		for (int r = 0; r < w.nreps; r++) {
			double dx = w.source[i][0] - w.uvr[r][0], dy = w.source[i][1] - w.uvr[r][1], d = dx * dx + dy * dy;
			if (r == 0 || d < best) twin = r, best = d;
		}
		for (int c = 0; c < 2; c++)
			if (fabs(w.source[i][c] - w.uvr[twin][c]) > LIMBS_SIDES) {
				limbs_fail(error, "Asymmetric %s station layout", p->name);
				goto done;
			}
		memcpy(w.chart[i], w.target[twin], sizeof w.chart[i]);
	}
	for (int j = 0; j < w.nfull; j++) {
		const int *tri = lb->tri[w.full[j]];
		int a = w.where[tri[0]], b = w.where[tri[1]], c = w.where[tri[2]];
		double orientation = limbs_sign(limbs_signed(w.source[a], w.source[b], w.source[c]));
		if (limbs_signed(w.chart[a], w.chart[b], w.chart[c]) * orientation <= 0) {
			limbs_fail(error, "Folded %s panel", p->name);
			goto done;
		}
	}
	for (int i = 0; i < w.nids; i++) {
		memcpy(lb->chart[w.ids[i]], w.chart[i], sizeof lb->chart[w.ids[i]]);
		lb->laid[w.ids[i]] = true;
	}
	ok = true;
done:
	limbs_work_free(&w);
	return ok;
}

/* First charts of the sleeves, trousers, ankles and shoes after the cut. `rows` holds the master row of every moved sleeve vertex. */
static bool limbs_lay(mesh_t *mesh, const rig_t *rig, const store_t *base, const char *fit, const double rows[MESH_VERTICES], char error[CHARACTER_ERROR]) {
	const bone_t *standing = rig_standing(rig);
	const double *uv;
	char name[STORE_NAME];
	limbs_t *lb;
	bool ok = false;
	if (!standing) return character_fail(error, "The skeleton has no standing pose");
	snprintf(name, sizeof name, "%s.uv", fit);
	if (!(uv = store_need(base, name, "f8", 2 * mesh->vertices, NULL, error))) return false;
	if (!(lb = calloc(1, sizeof *lb))) return character_fail(error, "Out of memory");
	if (!limbs_all_faces(lb, mesh, error)) goto done;
	limbs_uv(lb, mesh, uv, rows);
	mesh_pose(mesh, rig->bind, lb->points, NULL);
	mesh_pose(mesh, standing, lb->stance, NULL);
	for (int p = 0; p < LIMBS_PANEL_COUNT; p++)
		if (!limbs_panel(lb, mesh, &LIMBS_PANELS[p], error)) goto done;
	for (int i = 0; i < mesh->vertices; i++)
		if (lb->laid[i])
			for (int c = 0; c < 2; c++) mesh->vertex[i].chart[c] = lb->chart[i][c] * ((double)ATLAS_TEXELS / LIMBS_ATLAS);
	ok = true;
done:
	free(lb->tri);
	free(lb);
	return ok;
}
#endif
