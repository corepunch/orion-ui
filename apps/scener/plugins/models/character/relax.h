#ifndef CHARACTER_RELAX_H
#define CHARACTER_RELAX_H
/* Relaxes the texture charts of the fitted body, as chart_relax.py does. All points of a chart move together. The torso keeps its
 * rectangle and its middle, the sleeves their rectangles. The head and the neck have a free outline, and their faces get texels by
 * their wish. Every chart is judged at rest and in the steps of the walk. */
#include "body.h"

#pragma STDC FP_CONTRACT OFF

#define RELAX_ROUNDS 400                /* steps of the descent at most */
#define RELAX_BLOCK 128                 /* numpy sums blocks of this many numbers in one go */
#define RELAX_KEEP 11                   /* steps of the descent that the quasi-Newton update keeps before the newest one */
#define RELAX_POWERS 2
static const double RELAX_POWER[RELAX_POWERS] = {3, 6}; /* weight of the worst triangle against the mean, at first and in the end */
#define RELAX_WALK "walk"
#define RELAX_WALK_FIRST 1              /* walk-001, walk-004, ... walk-037 */
#define RELAX_WALK_STEP 3
#define RELAX_WALK_COUNT 13
#define RELAX_POSES (RELAX_WALK_COUNT + 1) /* the bind pose comes first */
#define RELAX_CHIN "chin"
#define RELAX_DECIMALS 1000.            /* numpy rounds the charts to 3 decimals to tell the points apart */
#define RELAX_CENTRE .56                /* half width share around the placket that stays fixed */
#define RELAX_BACK .2                   /* the same around the spine */
#define RELAX_PLACKET .16               /* the same between the collar and the shoulder line, where no pocket lies */
#define RELAX_YOKE 34                   /* rows on either side of the shoulder fold that this holds for */
#define RELAX_COLLAR 10                 /* rows on either side of the shoulder fold that hold the neck opening */
#define RELAX_FOLD_BAND 1.2             /* rows on either side of the fold that are held still */
#define RELAX_SPINE 1.                  /* a point this far from the middle lies on the back or the front, not the spine */
#define RELAX_EVEN .9                   /* share of the weight that does not depend on the size of a triangle */
#define RELAX_WALL .02                  /* stiffness of the edge of a panel */
#define RELAX_EDGE .6                   /* a point this close to the end of a panel lies on its edge */
#define RELAX_INSIDE .25                /* the descent keeps this far inside a panel */
#define RELAX_MARGIN .5                 /* the stiffness of the edge starts this far inside a panel */
#define RELAX_HEAD_FILL .86             /* share of the panel a chart with a free outline should cover */
#define RELAX_NECK_FILL .75
#define RELAX_FEATURES_SHARE .30        /* a face looks forward from in front of this depth */
#define RELAX_FEATURES_TEXELS 1.6       /* and gets so many times the texels */
#define RELAX_EAR_SHARE .375            /* an ear lies further from the axis than this share of the head */
#define RELAX_EAR_TEXELS 3.
#define RELAX_CROWN_SHARE .80           /* hair above this share of the head */
#define RELAX_CROWN_TEXELS .45
#define RELAX_STEP_MIN 1e-9             /* a step smaller than this is not tried */
#define RELAX_CURVE 1e-12
#define RELAX_FALL -1e-10
#define RELAX_VALUE_DROP 1e-4
#define RELAX_DONE 1e-7

/* The panels of the charts in the order of chart_relax.FREE, with their box on the 256 pixel atlas and their settings. */
typedef enum { RELAX_SHAPE_TORSO, RELAX_SHAPE_SLEEVE, RELAX_SHAPE_CUFF, RELAX_SHAPE_HEAD, RELAX_SHAPE_TROUSERS } relax_shape_t;
typedef struct {
	group_t group;
	int left, top, right, bottom;
	relax_shape_t shape;
	double size;                    /* pull towards an even size: SIZE in Python */
	double fill;                    /* the share of the panel a free outline covers: FILL in Python, 0 otherwise */
} relax_panel_t;
static const relax_panel_t RELAX_PANELS[] = {
	{GROUP_TORSO, 0, 0, 100, 232, RELAX_SHAPE_TORSO, .3, 0.},
	{GROUP_SLEEVE, 100, 128, 172, 232, RELAX_SHAPE_SLEEVE, 1., 0.},
	{GROUP_CUFF, 240, 72, 248, 114, RELAX_SHAPE_CUFF, 0., 0.},
	{GROUP_HEAD, 172, 128, 256, 212, RELAX_SHAPE_HEAD, 1., RELAX_HEAD_FILL},
	{GROUP_NECK, 172, 212, 220, 232, RELAX_SHAPE_HEAD, 1., RELAX_NECK_FILL},
	{GROUP_TROUSERS, 100, 0, 208, 128, RELAX_SHAPE_TROUSERS, 1.6, 0.},
};

typedef struct { double x, y; int vertex; } relax_point_t;
typedef struct {
	int vertices, faces, used, keys, triangles;
	relax_point_t point[MESH_VERTICES];
	double keyxy[MESH_VERTICES][2];      /* the rounded chart, one row per distinct place, sorted */
	int index[MESH_VERTICES];            /* the place of every vertex */
	int position[MESH_VERTICES];         /* the number of a used place among the points that move, or -1 */
	int used_key[MESH_VERTICES];
	bool mark[MESH_VERTICES], border[MESH_VERTICES], vertex_mark[MESH_VERTICES];
	double xy[MESH_VERTICES][2], free[MESH_VERTICES][2];
	double slope[MESH_VERTICES][2], trial[MESH_VERTICES][2], trial_slope[MESH_VERTICES][2], movable[MESH_VERTICES][2];
	double way[MESH_VERTICES][2], step[MESH_VERTICES][2], change[MESH_VERTICES][2], grad[MESH_VERTICES][2];
	double past_step[RELAX_KEEP + 1][MESH_VERTICES][2], past_change[RELAX_KEEP + 1][MESH_VERTICES][2], past_rate[RELAX_KEEP + 1];
	int past;
	double scratch[MESH_VERTICES];
	int corner[MESH_GROUP_FACES][3], ordered[MESH_GROUP_FACES][3];
	int sorted[MESH_GROUP_FACES][3], edge[3 * MESH_GROUP_FACES][2];
	double size[MESH_GROUP_FACES], area[MESH_GROUP_FACES], wish[MESH_GROUP_FACES], share[MESH_GROUP_FACES];
	double face_slope[MESH_GROUP_FACES][2][2];
	double frames[RELAX_POSES][MESH_GROUP_FACES][2][2]; /* per pose and face: the matrix that turns chart edges into the cloth */
	double flat[RELAX_POSES * MESH_GROUP_FACES];  /* products that numpy would sum in one array */
	double penalty[2 * MESH_VERTICES];
	double power, even, lo[2], hi[2], wall_lo[2], wall_hi[2];
} relax_chart_t;

static double relax_pow(double x, double e) { return e == 2 ? x * x : pow(x, e); }

/* numpy.add.reduce of a contiguous array: eight partial sums in blocks of 128, halves beyond that. */
static double relax_sum(const double *a, size_t n) {
	if (n < 8) {
		double r = 0.;
		for (size_t i = 0; i < n; i++) r += a[i];
		return r;
	}
	if (n <= RELAX_BLOCK) {
		double r[8];
		memcpy(r, a, sizeof r);
		size_t i = 8;
		for (; i < n - n % 8; i += 8)
			for (int j = 0; j < 8; j++) r[j] += a[i + j];
		double res = ((r[0] + r[1]) + (r[2] + r[3])) + ((r[4] + r[5]) + (r[6] + r[7]));
		for (; i < n; i++) res += a[i];
		return res;
	}
	size_t half = n / 2;
	half -= half % 8;
	return relax_sum(a, half) + relax_sum(a + half, n - half);
}

static double relax_round(double value) { return nearbyint(value * RELAX_DECIMALS) / RELAX_DECIMALS; }

static int relax_point_cmp(const void *a, const void *b) {
	const relax_point_t *p = a, *q = b;
	if (p->x != q->x) return p->x < q->x ? -1 : 1;
	if (p->y != q->y) return p->y < q->y ? -1 : 1;
	return (p->vertex > q->vertex) - (p->vertex < q->vertex);
}

static int relax_int3_cmp(const void *a, const void *b) {
	const int *p = a, *q = b;
	for (int k = 0; k < 3; k++)
		if (p[k] != q[k]) return p[k] < q[k] ? -1 : 1;
	return 0;
}

static int relax_pair_cmp(const void *a, const void *b) {
	const int *p = a, *q = b;
	for (int k = 0; k < 2; k++)
		if (p[k] != q[k]) return p[k] < q[k] ? -1 : 1;
	return 0;
}

/* numpy.unique(chart.round(3), axis=0, return_inverse=True) over every vertex of the mesh. */
static void relax_keys(relax_chart_t *rc, const mesh_t *mesh) {
	rc->vertices = mesh->vertices;
	for (int v = 0; v < rc->vertices; v++)
		rc->point[v] = (relax_point_t){relax_round(mesh->vertex[v].chart[0]), relax_round(mesh->vertex[v].chart[1]), v};
	qsort(rc->point, (size_t)rc->vertices, sizeof rc->point[0], relax_point_cmp);
	rc->keys = 0;
	for (int i = 0; i < rc->vertices; i++) {
		const relax_point_t *p = &rc->point[i];
		if (i == 0 || p->x != rc->point[i - 1].x || p->y != rc->point[i - 1].y) {
			rc->keyxy[rc->keys][0] = p->x, rc->keyxy[rc->keys][1] = p->y;
			rc->keys++;
		}
		rc->index[p->vertex] = rc->keys - 1;
	}
}

/* The points that the faces use, in the order of their places, and the corners of the faces as numbers of those points. */
static void relax_corners(relax_chart_t *rc, const mesh_t *mesh, group_t group) {
	rc->faces = mesh->faces[group];
	memset(rc->mark, 0, sizeof rc->mark);
	for (int f = 0; f < rc->faces; f++)
		for (int k = 0; k < 3; k++) rc->mark[rc->index[mesh->face[group][f][k]]] = true;
	rc->used = 0;
	for (int key = 0; key < rc->keys; key++) {
		rc->position[key] = -1;
		if (!rc->mark[key]) continue;
		rc->position[key] = rc->used;
		rc->used_key[rc->used] = key;
		rc->xy[rc->used][0] = rc->keyxy[key][0], rc->xy[rc->used][1] = rc->keyxy[key][1];
		rc->used++;
	}
	for (int f = 0; f < rc->faces; f++)
		for (int k = 0; k < 3; k++) rc->corner[f][k] = rc->position[rc->index[mesh->face[group][f][k]]];
}

static void relax_sort3(int *t) {
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 2; j++)
			if (t[j] > t[j + 1]) {
				const int swap = t[j];
				t[j] = t[j + 1], t[j + 1] = swap;
			}
}

/* Marks the points on an edge that one unique triangle has. numpy.unique of the sorted triangles, then of their edges. */
static void relax_border(relax_chart_t *rc) {
	for (int f = 0; f < rc->faces; f++) {
		memcpy(rc->sorted[f], rc->corner[f], sizeof rc->sorted[f]);
		relax_sort3(rc->sorted[f]);
	}
	qsort(rc->sorted, (size_t)rc->faces, sizeof rc->sorted[0], relax_int3_cmp);
	int tris = 0;
	for (int f = 0; f < rc->faces; f++)
		if (tris == 0 || relax_int3_cmp(rc->sorted[f], rc->sorted[tris - 1])) memcpy(rc->sorted[tris++], rc->sorted[f], sizeof rc->sorted[0]);
	rc->triangles = tris;
	for (int t = 0; t < tris; t++) {
		const int *s = rc->sorted[t];
		rc->edge[3 * t][0] = s[0], rc->edge[3 * t][1] = s[1];
		rc->edge[3 * t + 1][0] = s[1], rc->edge[3 * t + 1][1] = s[2];
		rc->edge[3 * t + 2][0] = s[0], rc->edge[3 * t + 2][1] = s[2];
	}
	qsort(rc->edge, (size_t)(3 * tris), sizeof rc->edge[0], relax_pair_cmp);
	memset(rc->border, 0, sizeof rc->border);
	for (int i = 0; i < 3 * tris;) {
		int j = i + 1;
		while (j < 3 * tris && !relax_pair_cmp(rc->edge[i], rc->edge[j])) j++;
		if (j - i == 1) rc->border[rc->edge[i][0]] = rc->border[rc->edge[i][1]] = true;
		i = j;
	}
}

/* chart_relax's free functions: per point, whether each coordinate may move. `border` is set for the points on the edge. */
static void relax_free_torso(relax_chart_t *rc, const relax_panel_t *p) {
	const int n = rc->used;
	const double middle = (p->left + p->right) / 2., half = (p->right - p->left) / 2., fold = (p->top + p->bottom) / 2.;
	double most = -INFINITY, low = INFINITY, high = -INFINITY;
	for (int i = 0; i < n; i++) {
		rc->scratch[i] = fabs(rc->xy[i][0] - middle);
		if (rc->scratch[i] > most) most = rc->scratch[i];
		if (rc->xy[i][1] < fold && rc->xy[i][1] < low) low = rc->xy[i][1];
		if (rc->xy[i][1] > high) high = rc->xy[i][1];
	}
	for (int i = 0; i < n; i++) {
		const double y = rc->xy[i][1], away = rc->scratch[i];
		const bool side = away > most - RELAX_EDGE, folded = fabs(y - fold) < RELAX_FOLD_BAND;
		const bool end = y < low + RELAX_EDGE || y > high - RELAX_EDGE;
		const double centre = y < fold ? RELAX_BACK : y < fold + RELAX_YOKE ? RELAX_PLACKET : RELAX_CENTRE;
		const bool free = away / half > centre && !folded && !end && (!rc->border[i] || side);
		const bool collar = fabs(y - fold) < RELAX_COLLAR && !folded && away > RELAX_SPINE && !side;
		const bool axis = away < RELAX_SPINE && fabs(y - fold) < RELAX_YOKE && !folded;
		rc->free[i][0] = (free && !side) || collar;
		rc->free[i][1] = free || axis;
	}
}

static void relax_extremes(const relax_chart_t *rc, int coord, double *low, double *high) {
	*low = INFINITY, *high = -INFINITY;
	for (int i = 0; i < rc->used; i++) {
		if (rc->xy[i][coord] < *low) *low = rc->xy[i][coord];
		if (rc->xy[i][coord] > *high) *high = rc->xy[i][coord];
	}
}

static void relax_free_sleeve(relax_chart_t *rc) {
	double xlow, xhigh, ylow, yhigh;
	relax_extremes(rc, 0, &xlow, &xhigh), relax_extremes(rc, 1, &ylow, &yhigh);
	for (int i = 0; i < rc->used; i++) {
		const double x = rc->xy[i][0], y = rc->xy[i][1];
		const bool side = x < xlow + RELAX_EDGE || x > xhigh - RELAX_EDGE, end = y < ylow + RELAX_EDGE || y > yhigh - RELAX_EDGE;
		rc->free[i][0] = !side, rc->free[i][1] = !end;
	}
}

static void relax_free_cuff(relax_chart_t *rc) {
	double ylow, yhigh;
	relax_extremes(rc, 1, &ylow, &yhigh);
	for (int i = 0; i < rc->used; i++) {
		const double y = rc->xy[i][1];
		const bool end = y < ylow + RELAX_EDGE || y > yhigh - RELAX_EDGE;
		rc->free[i][0] = 0., rc->free[i][1] = !end;
	}
}

/* The head and the neck: both halves of the head meet on the profile line in front, which stays straight. */
static void relax_free_head(relax_chart_t *rc) {
	double xlow, xhigh;
	relax_extremes(rc, 0, &xlow, &xhigh);
	for (int i = 0; i < rc->used; i++) {
		rc->free[i][0] = rc->xy[i][0] > xlow + RELAX_EDGE, rc->free[i][1] = 1.;
	}
}

static void relax_free_trousers(relax_chart_t *rc) {
	double xlow, xhigh, ylow, yhigh;
	relax_extremes(rc, 0, &xlow, &xhigh), relax_extremes(rc, 1, &ylow, &yhigh);
	for (int i = 0; i < rc->used; i++) {
		const double x = rc->xy[i][0], y = rc->xy[i][1];
		const bool side = x < xlow + RELAX_EDGE || x > xhigh - RELAX_EDGE, top = y < ylow + RELAX_EDGE, hem = y > yhigh - RELAX_EDGE;
		const bool rise = rc->border[i] && !side && !top && !hem;
		rc->free[i][0] = !rc->border[i] || top || rise;
		rc->free[i][1] = !rc->border[i] || rise || (side && !top && !hem);
	}
}

static void relax_free(relax_chart_t *rc, const relax_panel_t *p) {
	switch (p->shape) {
	case RELAX_SHAPE_TORSO: relax_free_torso(rc, p); break;
	case RELAX_SHAPE_SLEEVE: relax_free_sleeve(rc); break;
	case RELAX_SHAPE_CUFF: relax_free_cuff(rc); break;
	case RELAX_SHAPE_HEAD: relax_free_head(rc); break;
	case RELAX_SHAPE_TROUSERS: relax_free_trousers(rc); break;
	}
}

/* Texels each face of the head should get, against an even share. An ear is small and full of detail: `_wish` in Python. */
static void relax_wish_head(relax_chart_t *rc, const mesh_t *mesh, const list_t *chin, const vec_t *points, group_t group) {
	double sum = 0;
	for (int i = 0; i < chin->count; i++) sum += points[chin->at[i]].y;
	const double low = sum / chin->count;
	memset(rc->vertex_mark, 0, sizeof rc->vertex_mark);
	for (int f = 0; f < rc->faces; f++)
		for (int k = 0; k < 3; k++) rc->vertex_mark[mesh->face[group][f][k]] = true;
	double high = -INFINITY, depth_low = INFINITY, depth_high = -INFINITY;
	for (int v = 0; v < mesh->vertices; v++) {
		if (!rc->vertex_mark[v]) continue;
		if (points[v].y > high) high = points[v].y;
		if (points[v].z < depth_low) depth_low = points[v].z;
		if (points[v].z > depth_high) depth_high = points[v].z;
	}
	const double span = high - low, depth = depth_high - depth_low;
	for (int f = 0; f < rc->faces; f++) {
		const int *c = mesh->face[group][f];
		const vec_t a = points[c[0]], b = points[c[1]], d = points[c[2]];
		const vec_t mid = vec((a.x + b.x + d.x) / 3., (a.y + b.y + d.y) / 3., (a.z + b.z + d.z) / 3.);
		const double away = fabs(mid.x) / span, height = (mid.y - low) / span;
		const bool ahead = (mid.z - depth_low) / depth > 1 - RELAX_FEATURES_SHARE;
		rc->wish[f] = away > RELAX_EAR_SHARE ? RELAX_EAR_TEXELS : height > RELAX_CROWN_SHARE ? RELAX_CROWN_TEXELS
		                                                                       : ahead ? RELAX_FEATURES_TEXELS : 1.;
	}
}

/* The triangle's chart-to-cloth matrix and its area on the mesh: `_frames` in Python. */
static void relax_matrix(vec_t a, vec_t b, vec_t c, double m[2][2], double *area) {
	const vec_t u = vec_sub(b, a), v = vec_sub(c, a);
	const double length = sqrt(vec_dot(u, u));
	const double x = vec_dot(u, v) / length;
	const double y = sqrt(vec_dot(vec_cross(u, v), vec_cross(u, v))) / length;
	m[0][0] = 1 / length, m[0][1] = 0.;
	m[1][0] = -x / (length * y), m[1][1] = 1 / y;
	*area = length * y / 2;
}

/* Faces that run the other way round are turned, as chart_relax.relax does before it reads the frames. */
static void relax_orient(relax_chart_t *rc, const mesh_t *mesh, group_t group) {
	for (int f = 0; f < rc->faces; f++) {
		const int *c = rc->corner[f];
		const double ax = rc->xy[c[0]][0], ay = rc->xy[c[0]][1];
		const double bx = rc->xy[c[1]][0] - ax, by = rc->xy[c[1]][1] - ay, cx = rc->xy[c[2]][0] - ax, cy = rc->xy[c[2]][1] - ay;
		rc->size[f] = (bx * cy - by * cx) / 2;
		const bool turn = rc->size[f] < 0;
		for (int k = 0; k < 3; k++) {
			const int from = turn && k == 1 ? 2 : turn && k == 2 ? 1 : k;
			rc->ordered[f][k] = mesh->face[group][f][from];
		}
		if (turn) {
			const int swap = rc->corner[f][1];
			rc->corner[f][1] = rc->corner[f][2], rc->corner[f][2] = swap;
		}
	}
}

static void relax_frames(relax_chart_t *rc, const vec_t (*pose)[MESH_VERTICES]) {
	double unused;
	for (int p = 0; p < RELAX_POSES; p++)
		for (int f = 0; f < rc->faces; f++) {
			const int *c = rc->ordered[f];
			relax_matrix(pose[p][c[0]], pose[p][c[1]], pose[p][c[2]], rc->frames[p][f], p == 0 ? &rc->area[f] : &unused);
		}
}

/* The cost of the chart and its slope, as _Chart in Python. `false` when a triangle turns over: Python's infinite cost. */
static bool relax_cost(relax_chart_t *rc, int n, double (*xy)[2], double (*slope)[2], double *value) {
	memset(rc->face_slope, 0, sizeof rc->face_slope);
	for (int p = 0; p < RELAX_POSES; p++)
		for (int f = 0; f < rc->faces; f++) {
			const int *c = rc->corner[f];
			const double ax = xy[c[0]][0], ay = xy[c[0]][1];
			const double ux = xy[c[1]][0] - ax, uy = xy[c[1]][1] - ay, vx = xy[c[2]][0] - ax, vy = xy[c[2]][1] - ay;
			const double (*fr)[2] = rc->frames[p][f];
			/* numpy's matmul (BLAS) rounds the first product, then fuses the second into the sum. */
			const double j[2][2] = {{fma(fr[0][1], vx, fr[0][0] * ux), fma(fr[0][1], vy, fr[0][0] * uy)},
			                        {fma(fr[1][1], vx, fr[1][0] * ux), fma(fr[1][1], vy, fr[1][0] * uy)}};
			const double det = j[0][0] * j[1][1] - j[0][1] * j[1][0];
			if (det <= 0) return false;
			const double size = ((j[0][0] * j[0][0] + j[0][1] * j[0][1]) + j[1][0] * j[1][0]) + j[1][1] * j[1][1];
			const double shape = size / (2 * det), even = (det + 1 / det) / 2;
			const double cost = shape * pow(even, rc->even);
			const double rate = rc->share[f] * rc->power * relax_pow(cost, rc->power - 1) / RELAX_POSES;
			const double turned[2][2] = {{j[1][1], -j[1][0]}, {-j[0][1], j[0][0]}};
			const double pull = pow(even, rc->even);
			const double about = rc->even * shape * pow(even, rc->even - 1) * (1 - pow(det, -2)) / 2 - pull * shape / det;
			double s[2][2];
			for (int i = 0; i < 2; i++)
				for (int k = 0; k < 2; k++) s[i][k] = (j[i][k] * (pull / det) + turned[i][k] * about) * rate;
			for (int i = 0; i < 2; i++)
				for (int k = 0; k < 2; k++) rc->face_slope[f][i][k] += fma(fr[1][i], s[1][k], fr[0][i] * s[0][k]);
			rc->flat[p * rc->faces + f] = rc->share[f] * pow(cost, rc->power);
		}
	for (int i = 0; i < n; i++) rc->grad[i][0] = rc->grad[i][1] = 0.;
	for (int f = 0; f < rc->faces; f++)
		for (int k = 0; k < 2; k++) rc->grad[rc->corner[f][1]][k] += rc->face_slope[f][0][k];
	for (int f = 0; f < rc->faces; f++)
		for (int k = 0; k < 2; k++) rc->grad[rc->corner[f][2]][k] += rc->face_slope[f][1][k];
	for (int f = 0; f < rc->faces; f++)
		for (int k = 0; k < 2; k++) rc->grad[rc->corner[f][0]][k] += -(rc->face_slope[f][0][k] + rc->face_slope[f][1][k]);
	for (int i = 0; i < n; i++)
		for (int k = 0; k < 2; k++) {
			const double high = xy[i][k] - rc->wall_hi[k], low = rc->wall_lo[k] - xy[i][k];
			const double over = (high > 0 ? high : 0) - (low > 0 ? low : 0);
			rc->penalty[i * 2 + k] = over * over;
			slope[i][k] = rc->grad[i][k] + 2 * RELAX_WALL * over;
		}
	const double total = relax_sum(rc->flat, (size_t)(RELAX_POSES * rc->faces)) / RELAX_POSES;
	*value = total + RELAX_WALL * relax_sum(rc->penalty, (size_t)(2 * n));
	return true;
}

/* numpy's (a * b).sum() over the points of a chart, in the order of numpy's summation. */
static double relax_product_sum(relax_chart_t *rc, const double (*a)[2], const double (*b)[2], int n) {
	for (int i = 0; i < n; i++)
		for (int k = 0; k < 2; k++) rc->flat[2 * i + k] = a[i][k] * b[i][k];
	return relax_sum(rc->flat, (size_t)(2 * n));
}

/* Moves the points of the chart down the cost, as `_descend` in Python: a quasi-Newton step kept within the panel. */
static bool relax_descend(relax_chart_t *rc, int n, char error[CHARACTER_ERROR]) {
	for (int i = 0; i < n; i++)
		for (int k = 0; k < 2; k++) rc->xy[i][k] = fmin(fmax(rc->xy[i][k], rc->lo[k]), rc->hi[k]);
	double value = 0;
	if (!relax_cost(rc, n, rc->xy, rc->slope, &value))
		return character_fail(error, "Initial UVs fold or collapse inside the panel. Check the fitted cross-sections.");
	rc->past = 0;
	for (int round = 0; round < RELAX_ROUNDS; round++) {
		for (int i = 0; i < n; i++)
			for (int k = 0; k < 2; k++) {
				const bool blocked = (rc->xy[i][k] <= rc->lo[k] && rc->slope[i][k] > 0) || (rc->xy[i][k] >= rc->hi[k] && rc->slope[i][k] < 0);
				rc->movable[i][k] = rc->free[i][k] * (blocked ? 0. : 1.);
				rc->way[i][k] = rc->slope[i][k] * rc->movable[i][k];
			}
		double share[RELAX_KEEP + 1];
		for (int s = rc->past - 1; s >= 0; s--) {
			share[s] = rc->past_rate[s] * relax_product_sum(rc, rc->past_step[s], rc->way, n);
			for (int i = 0; i < n; i++)
				for (int k = 0; k < 2; k++) rc->way[i][k] = rc->way[i][k] - share[s] * rc->past_change[s][i][k];
		}
		if (rc->past) {
			const int last = rc->past - 1;
			const double stepped = relax_product_sum(rc, rc->past_step[last], rc->past_change[last], n);
			const double changed = relax_product_sum(rc, rc->past_change[last], rc->past_change[last], n);
			for (int i = 0; i < n; i++)
				for (int k = 0; k < 2; k++) rc->way[i][k] = rc->way[i][k] * stepped / changed;
		}
		for (int s = 0; s < rc->past; s++) {
			const double coef = share[s] - rc->past_rate[s] * relax_product_sum(rc, rc->past_change[s], rc->way, n);
			for (int i = 0; i < n; i++)
				for (int k = 0; k < 2; k++) rc->way[i][k] = rc->way[i][k] + coef * rc->past_step[s][i][k];
		}
		for (int i = 0; i < n; i++)
			for (int k = 0; k < 2; k++) rc->way[i][k] = -rc->way[i][k] * rc->movable[i][k];
		double fall = relax_product_sum(rc, rc->way, rc->slope, n);
		if (fall >= 0) {
			rc->past = 0;
			for (int i = 0; i < n; i++)
				for (int k = 0; k < 2; k++) rc->way[i][k] = -rc->slope[i][k] * rc->movable[i][k];
			fall = relax_product_sum(rc, rc->way, rc->slope, n);
		}
		if (fall > RELAX_FALL) break;
		double most = 0;
		for (int i = 0; i < n; i++)
			for (int k = 0; k < 2; k++)
				if (fabs(rc->way[i][k]) > most) most = fabs(rc->way[i][k]);
		double size = 2 / most;
		size = size < 1. ? size : 1.;
		bool taken = false;
		double at = 0;
		while (size > RELAX_STEP_MIN) {
			for (int i = 0; i < n; i++)
				for (int k = 0; k < 2; k++) {
					rc->trial[i][k] = fmin(fmax(rc->xy[i][k] + size * rc->way[i][k], rc->lo[k]), rc->hi[k]);
					rc->step[i][k] = rc->trial[i][k] - rc->xy[i][k];
				}
			const double change_in_value = relax_product_sum(rc, rc->step, rc->slope, n);
			if (!relax_cost(rc, n, rc->trial, rc->trial_slope, &at)) at = INFINITY;
			if (change_in_value < 0 && at < value + RELAX_VALUE_DROP * change_in_value) {
				taken = true;
				break;
			}
			size /= 2;
		}
		if (!taken) break;
		for (int i = 0; i < n; i++)
			for (int k = 0; k < 2; k++) rc->change[i][k] = (rc->trial_slope[i][k] - rc->slope[i][k]) * rc->free[i][k];
		const double curve = relax_product_sum(rc, rc->step, rc->change, n);
		if (curve > RELAX_CURVE) {
			if (rc->past > RELAX_KEEP) {
				for (int s = 1; s < rc->past; s++) {
					memcpy(rc->past_step[s - 1], rc->past_step[s], sizeof rc->past_step[s]);
					memcpy(rc->past_change[s - 1], rc->past_change[s], sizeof rc->past_change[s]);
					rc->past_rate[s - 1] = rc->past_rate[s];
				}
				rc->past = RELAX_KEEP;
			}
			memcpy(rc->past_step[rc->past], rc->step, sizeof rc->step);
			memcpy(rc->past_change[rc->past], rc->change, sizeof rc->change);
			rc->past_rate[rc->past++] = 1 / curve;
		}
		const bool done = value - at < RELAX_DONE * value;
		memcpy(rc->xy, rc->trial, sizeof rc->xy);
		memcpy(rc->slope, rc->trial_slope, sizeof rc->slope);
		value = at;
		if (done) break;
	}
	return true;
}

/* Relaxes one panel's chart and writes its points back into the vertices of its faces: `relax` in Python. */
static bool relax_panel(relax_chart_t *rc, mesh_t *mesh, const relax_panel_t *p, const vec_t (*pose)[MESH_VERTICES], const list_t *chin,
                        char error[CHARACTER_ERROR]) {
	relax_keys(rc, mesh);
	relax_corners(rc, mesh, p->group);
	if (rc->faces < 1) return character_fail(error, "A panel of the body has no faces");
	relax_border(rc);
	relax_free(rc, p);
	relax_orient(rc, mesh, p->group);
	relax_frames(rc, pose);
	if (p->shape == RELAX_SHAPE_HEAD && p->group == GROUP_HEAD) relax_wish_head(rc, mesh, chin, pose[0], p->group);
	else
		for (int f = 0; f < rc->faces; f++) rc->wish[f] = 1.;
	const int faces = rc->faces;
	for (int f = 0; f < faces; f++) {
		rc->flat[f] = fabs(rc->size[f]);
		rc->penalty[f] = rc->area[f] * rc->wish[f];
	}
	const double size_sum = relax_sum(rc->flat, (size_t)faces), area_sum = relax_sum(rc->penalty, (size_t)faces);
	const double twice = size_sum / rc->triangles * faces / size_sum;
	const double width = p->right - p->left, height = p->bottom - p->top;
	const double goal = fmax(size_sum, twice * p->fill * width * height);
	for (int f = 0; f < faces; f++) {
		const double density = rc->wish[f] * goal / area_sum;
		rc->share[f] = rc->area[f] * rc->wish[f] / area_sum;
		rc->share[f] = (1 - RELAX_EVEN) * rc->share[f] + RELAX_EVEN / faces;
		const double scale = sqrt(density);
		for (int p2 = 0; p2 < RELAX_POSES; p2++)
			for (int i = 0; i < 2; i++)
				for (int k = 0; k < 2; k++) rc->frames[p2][f][i][k] /= scale;
	}
	rc->even = p->size;
	rc->lo[0] = p->left + RELAX_INSIDE, rc->lo[1] = p->top + RELAX_INSIDE;
	rc->hi[0] = p->right - RELAX_INSIDE, rc->hi[1] = p->bottom - RELAX_INSIDE;
	rc->wall_lo[0] = p->left + RELAX_MARGIN, rc->wall_lo[1] = p->top + RELAX_MARGIN;
	rc->wall_hi[0] = p->right - RELAX_MARGIN, rc->wall_hi[1] = p->bottom - RELAX_MARGIN;
	for (int r = 0; r < RELAX_POWERS; r++) {
		rc->power = RELAX_POWER[r];
		if (!relax_descend(rc, rc->used, error)) return false;
	}
	for (int f = 0; f < faces; f++)
		for (int k = 0; k < 3; k++) {
			const int v = mesh->face[p->group][f][k], at = rc->position[rc->index[v]];
			mesh->vertex[v].chart[0] = rc->xy[at][0], mesh->vertex[v].chart[1] = rc->xy[at][1];
		}
	return true;
}

/* The poses of the walk, the bind pose first. Each is the vertices' places in one pose. */
static bool relax_poses(const mesh_t *mesh, const rig_t *rig, vec_t (*pose)[MESH_VERTICES], char error[CHARACTER_ERROR]) {
	int walk = -1;
	for (int t = 0; t < rig->takes; t++)
		if (!strcmp(rig->take[t].name, RELAX_WALK)) walk = t;
	if (walk < 0) return character_fail(error, "The skeleton has no walk");
	mesh_pose(mesh, rig->bind, pose[0], NULL);
	for (int i = 0; i < RELAX_WALK_COUNT; i++) {
		const int frame = RELAX_WALK_FIRST + i * RELAX_WALK_STEP;
		if (frame >= rig->take[walk].frames) return character_fail(error, "The walk has too few frames for its poses");
		mesh_pose(mesh, rig->take[walk].pose[frame], pose[i + 1], NULL);
	}
	return true;
}

/* chart_relax.body: every chart that the fit has reshaped. `around` receives the column of every vertex from before. */
static bool relax_body(mesh_t *mesh, const rig_t *rig, double around[MESH_VERTICES], char error[CHARACTER_ERROR]) {
	const list_t *chin = mesh_anchor(mesh, RELAX_CHIN);
	if (!chin || chin->count < 1) return character_fail(error, "The body has no chin to place its head by");
	for (int v = 0; v < mesh->vertices; v++) around[v] = mesh->vertex[v].chart[0];
	relax_chart_t *rc = calloc(1, sizeof *rc);
	vec_t (*pose)[MESH_VERTICES] = calloc(RELAX_POSES, sizeof *pose);
	if (!rc || !pose) {
		free(rc), free(pose);
		return character_fail(error, "Out of memory");
	}
	bool ok = relax_poses(mesh, rig, pose, error);
	for (size_t k = 0; ok && k < sizeof RELAX_PANELS / sizeof *RELAX_PANELS; k++) ok = relax_panel(rc, mesh, &RELAX_PANELS[k], pose, chin, error);
	free(rc), free(pose);
	return ok;
}

#endif
