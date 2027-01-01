#ifndef CHARACTER_CROWN_H
#define CHARACTER_CROWN_H
/* The even crown of the head: the chart of the dome moves towards even texels, with the perimeter and the face fixed. landmarks.crown_uv in Python. */
#include "body.h"

#define CROWN_DECIMALS 10000.0                /* chart.round(4) */
#define CROWN_REACH 2                         /* shifts of up to this many texels each way */
#define CROWN_SHIFTS 25                       /* (2 * CROWN_REACH + 1) squared */
#define CROWN_CENTRE 12                       /* the shift that moves nothing */
#define CROWN_FLOOR 1e-10                     /* least area in the score of a triangle */
#define CROWN_BELOW .061                      /* metres below the top of the head that keep their place */
#define CROWN_MILLIMETRES 1000.0              /* the positions go through millimetres and back, as in Python */
#define CROWN_METRES .001
static const double CROWN_STEPS[4] = {1., .5, .25, .125};

typedef struct { double x, y; int index; } crown_spot_t;
typedef struct { int low, high, side; } crown_edge_t;

typedef struct {
	vec_t points[MESH_VERTICES], xyz[MESH_VERTICES];
	double xy[MESH_VERTICES][2], key[MESH_VERTICES][2], metric[MESH_GROUP_FACES][3], area[MESH_GROUP_FACES], det_centre[MESH_GROUP_FACES];
	crown_spot_t spot[MESH_VERTICES];
	crown_edge_t edge[3 * MESH_GROUP_FACES];
	int shift[CROWN_SHIFTS][2];
	int local[MESH_VERTICES], head[MESH_VERTICES], idx[MESH_VERTICES], active[MESH_GROUP_FACES];
	int fl[MESH_GROUP_FACES][3], el[MESH_GROUP_FACES][3];
	bool fixed[MESH_VERTICES], appear[MESH_VERTICES], used[MESH_VERTICES];
	int count, keys, faces;
} crown_t;

static int crown_spot_order(const void *a, const void *b) {
	const crown_spot_t *p = a, *q = b;
	if (p->x != q->x) return p->x < q->x ? -1 : 1;
	if (p->y != q->y) return p->y < q->y ? -1 : 1;
	return p->index - q->index;
}

static int crown_edge_order(const void *a, const void *b) {
	const crown_edge_t *p = a, *q = b;
	if (p->low != q->low) return p->low < q->low ? -1 : 1;
	return p->high - q->high;
}

/* The head's vertices in order, their places in metres at rest and their charts. */
static void crown_heads(const mesh_t *mesh, const rig_t *rig, crown_t *c) {
	mesh_used(mesh, GROUP_HEAD, c->used);
	for (int v = 0; v < mesh->vertices; v++) {
		c->local[v] = -1;
		if (c->used[v]) c->local[v] = c->count, c->head[c->count++] = v;
	}
	mesh_pose(mesh, rig->bind, c->points, NULL);
	for (int i = 0; i < c->count; i++) {
		int v = c->head[i];
		c->xyz[i] = vec_scale(vec_scale(c->points[v], CROWN_MILLIMETRES), CROWN_METRES);
		c->xy[i][0] = mesh->vertex[v].chart[0], c->xy[i][1] = mesh->vertex[v].chart[1];
	}
}

/* numpy.unique of the rounded charts: the distinct places, in order, and which one each vertex is. */
static void crown_keys(crown_t *c) {
	for (int i = 0; i < c->count; i++) {
		c->spot[i] = (crown_spot_t){nearbyint(c->xy[i][0] * CROWN_DECIMALS) / CROWN_DECIMALS, nearbyint(c->xy[i][1] * CROWN_DECIMALS) / CROWN_DECIMALS, i};
	}
	qsort(c->spot, (size_t)c->count, sizeof *c->spot, crown_spot_order);
	c->keys = 0;
	for (int s = 0; s < c->count; s++) {
		crown_spot_t *spot = &c->spot[s];
		if (!s || spot->x != c->key[c->keys - 1][0] || spot->y != c->key[c->keys - 1][1]) {
			c->key[c->keys][0] = spot->x, c->key[c->keys][1] = spot->y;
			c->keys++;
		}
		c->idx[spot->index] = c->keys - 1;
	}
}

/* Each triangle of the head by its local vertices and by its places, with the metric and area of the rest pose. */
static void crown_faces(const mesh_t *mesh, crown_t *c) {
	c->faces = mesh->faces[GROUP_HEAD];
	for (int f = 0; f < c->faces; f++) {
		for (int k = 0; k < 3; k++) c->fl[f][k] = c->local[mesh->face[GROUP_HEAD][f][k]], c->el[f][k] = c->idx[c->fl[f][k]];
		vec_t a = c->xyz[c->fl[f][0]], u = vec_sub(c->xyz[c->fl[f][1]], a), v = vec_sub(c->xyz[c->fl[f][2]], a);
		c->metric[f][0] = vec_dot(v, v), c->metric[f][1] = -2 * vec_dot(u, v), c->metric[f][2] = vec_dot(u, u);
		c->area[f] = vec_length(vec_cross(u, v));
	}
}

/* Edges of the triangles that lie on one side of the fold are the perimeter. Their places and the low ones stay. */
static void crown_fixed(crown_t *c) {
	for (int f = 0; f < c->faces; f++)
		for (int k = 0; k < 3; k++) {
			int a = c->el[f][k], b = c->el[f][(k + 2) % 3], other = c->el[f][(k + 1) % 3];
			int low = a < b ? a : b, high = a < b ? b : a;
			double along[2] = {c->key[high][0] - c->key[low][0], c->key[high][1] - c->key[low][1]};
			double across[2] = {c->key[other][0] - c->key[low][0], c->key[other][1] - c->key[low][1]};
			double side = along[0] * across[1] - along[1] * across[0];
			c->edge[3 * f + k] = (crown_edge_t){low, high, side > 0 ? 1 : side < 0 ? -1 : 0};
			c->appear[a] = c->appear[b] = c->appear[other] = true;
		}
	qsort(c->edge, (size_t)(3 * c->faces), sizeof *c->edge, crown_edge_order);
	for (int s = 0; s < 3 * c->faces;) {
		int e = s, pos = 0, neg = 0;
		for (; e < 3 * c->faces && c->edge[e].low == c->edge[s].low && c->edge[e].high == c->edge[s].high; e++) {
			pos += c->edge[e].side > 0;
			neg += c->edge[e].side < 0;
		}
		if (!pos || !neg) c->fixed[c->edge[s].low] = c->fixed[c->edge[s].high] = true;
		s = e;
	}
	double top = c->xyz[0].y;
	for (int i = 1; i < c->count; i++) top = fmax(top, c->xyz[i].y);
	for (int i = 0; i < c->count; i++)
		if (c->xyz[i].y < top - CROWN_BELOW) c->fixed[c->idx[i]] = true;
}

/* The triangle with one corner moved by `shift` times `step`. Python's trials. */
static void crown_trial(const crown_t *c, int f, int key, const int *shift, double step, double p[3][2]) {
	for (int k = 0; k < 3; k++) {
		bool corner = c->el[f][k] == key;
		p[k][0] = c->xy[c->fl[f][k]][0] + (corner ? shift[0] * step : 0);
		p[k][1] = c->xy[c->fl[f][k]][1] + (corner ? shift[1] * step : 0);
	}
}

/* Frobenius norm squared over determinant: aspect plus inverse aspect. Sets `det` to the determinant of the trial. */
static double crown_score(const crown_t *c, int f, const double p[3][2], double *det) {
	double j[2] = {p[1][0] - p[0][0], p[1][1] - p[0][1]}, k[2] = {p[2][0] - p[0][0], p[2][1] - p[0][1]};
	*det = j[0] * k[1] - j[1] * k[0];
	double m0 = j[0] * j[0] + j[1] * j[1], m1 = j[0] * k[0] + j[1] * k[1], m2 = k[0] * k[0] + k[1] * k[1];
	return ((m0 * c->metric[f][0] + m1 * c->metric[f][1]) + m2 * c->metric[f][2]) / (c->area[f] * fmax(fabs(*det), CROWN_FLOOR));
}

/* Worst score over the triangles of one shift. NaN wins, as numpy's max does. */
static double crown_worst(const crown_t *c, int key, int s, double step, int active) {
	double worst = 0, p[3][2];
	bool first = true;
	for (int n = 0; n < active; n++) {
		int f = c->active[n];
		double det, score;
		crown_trial(c, f, key, c->shift[s], step, p);
		score = crown_score(c, f, p, &det);
		if (det * c->det_centre[n] <= 0) score = INFINITY;
		if (isnan(score)) return NAN;
		if (first || score > worst) worst = score, first = false;
	}
	return worst;
}

/* Moves the places of one key by the shift that leaves the worst triangle least bad. Python's crown_uv loop body. */
static void crown_move(crown_t *c, int key, double step) {
	int active = 0;
	double p[3][2];
	for (int f = 0; f < c->faces; f++)
		if (c->el[f][0] == key || c->el[f][1] == key || c->el[f][2] == key) c->active[active++] = f;
	for (int n = 0; n < active; n++) {
		double det;
		crown_trial(c, c->active[n], key, (const int[2]){0, 0}, step, p);
		crown_score(c, c->active[n], p, &det);
		c->det_centre[n] = det;
	}
	double worst[CROWN_SHIFTS];
	int best = -1;
	for (int s = 0; s < CROWN_SHIFTS; s++) {
		worst[s] = crown_worst(c, key, s, step, active);
		if (best < 0 || (!isnan(worst[best]) && (isnan(worst[s]) || worst[s] < worst[best]))) best = s;
	}
	if (!(worst[best] < worst[CROWN_CENTRE])) return;
	for (int i = 0; i < c->count; i++)
		if (c->idx[i] == key) c->xy[i][0] += c->shift[best][0] * step, c->xy[i][1] += c->shift[best][1] * step;
}

static bool crown_even(mesh_t *mesh, const rig_t *rig, char error[CHARACTER_ERROR]) {
	crown_t *c = calloc(1, sizeof *c);
	if (!c) return character_fail(error, "Out of memory");
	for (int s = 0; s < CROWN_SHIFTS; s++) c->shift[s][0] = s / (2 * CROWN_REACH + 1) - CROWN_REACH, c->shift[s][1] = s % (2 * CROWN_REACH + 1) - CROWN_REACH;
	crown_heads(mesh, rig, c);
	crown_keys(c);
	crown_faces(mesh, c);
	crown_fixed(c);
	for (int n = 0; n < 4; n++)
		for (int key = 0; key < c->keys; key++)
			if (c->appear[key] && !c->fixed[key]) crown_move(c, key, CROWN_STEPS[n]);
	for (int i = 0; i < c->count; i++) mesh->vertex[c->head[i]].chart[0] = c->xy[i][0], mesh->vertex[c->head[i]].chart[1] = c->xy[i][1];
	free(c);
	return true;
}
#endif
