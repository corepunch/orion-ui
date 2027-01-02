#ifndef CHARACTER_EARS_H
#define CHARACTER_EARS_H
/* The groove behind each ear, where the head folds back to two hidden points. Hair fills it, so the rim is joined to the hair round them.
 * Python's ears.py. */
#include "body.h"

#define EARS_BEYOND 84           /* EAR in skull.py: beyond, low, high and front */
#define EARS_LOW 1684
#define EARS_HIGH 1756
#define EARS_FRONT -14
#define EARS_JOINED 3            /* a root of the ear is joined to at least so many points of its rim */
#define EARS_SLIVER .25          /* smallest share of its area on the chart that a triangle may keep */
#define EARS_SIZE_FLOOR 1e-12
#define EARS_FILL_LIMIT 128      /* longest loop that fill tabulates */

static double ears_sign(double v) { return (double)((v > 0) - (v < 0)); }

static double ears_round2(double v) { return nearbyint(v * 100) / 100; }

/* Copies of one point at one place of the chart count as one: the first of them is the number here. */
static void ears_copies(const mesh_t *mesh, int *first) {
	for (int v = 0; v < mesh->vertices; v++) {
		const vertex_t *a = &mesh->vertex[v];
		for (int u = 0; u <= v; u++) {
			const vertex_t *b = &mesh->vertex[u];
			if (b->weld == a->weld && ears_round2(b->chart[0]) == ears_round2(a->chart[0]) && ears_round2(b->chart[1]) == ears_round2(a->chart[1])) {
				first[v] = u;
				break;
			}
		}
	}
}

static void ears_rims(const mesh_t *mesh, const rig_t *rig, bool rim[MESH_VERTICES]) {
	vec_t points[MESH_VERTICES];
	bool head[MESH_VERTICES] = {false};
	mesh_pose(mesh, rig->bind, points, NULL);
	mesh_used(mesh, GROUP_HEAD, head);
	for (int i = 0; i < mesh->vertices; i++) {
		const double away = points[i].x * 1000, height = points[i].y * 1000, depth = points[i].z * 1000;
		rim[i] = head[i] && fabs(away) > EARS_BEYOND && height > EARS_LOW && height < EARS_HIGH && depth < EARS_FRONT;
	}
}

/* The two welded points behind the left ear at which its rim meets the skull. `faces` are of the chart's copies. */
static bool ears_roots(const int (*faces)[3], int count, const int *weld, const vec_t *points, const bool *rim, int hidden[2],
                       char error[CHARACTER_ERROR]) {
	int left[MESH_GROUP_FACES], nleft = 0;
	bool ear[MESH_VERTICES] = {false}, seen[MESH_VERTICES] = {false};
	int order[MESH_VERTICES], norder = 0, joined[MESH_VERTICES], njoined = 0;
	double away[MESH_VERTICES];
	for (int f = 0; f < count; f++)
		if (((points[faces[f][0]].x + points[faces[f][1]].x) + points[faces[f][2]].x) / 3 > 0) left[nleft++] = f;
	for (int l = 0; l < nleft; l++)
		for (int c = 0; c < 3; c++) {
			const int v = faces[left[l]][c];
			if (rim[v]) ear[weld[v]] = true;
		}
	for (int l = 0; l < nleft; l++)
		for (int c = 0; c < 3; c++) {
			const int w = weld[faces[left[l]][c]];
			if (!seen[w]) seen[w] = true, order[norder++] = w;
			away[w] = points[faces[left[l]][c]].x;
		}
	for (int o = 0; o < norder; o++) {
		const int w = order[o];
		if (ear[w]) continue;
		bool near_ear[MESH_VERTICES] = {false};
		int others = 0;
		for (int l = 0; l < nleft; l++) {
			bool touches = false;
			for (int c = 0; c < 3; c++) touches = touches || weld[faces[left[l]][c]] == w;
			if (!touches) continue;
			for (int c = 0; c < 3; c++) {
				const int u = weld[faces[left[l]][c]];
				if (ear[u] && !near_ear[u]) near_ear[u] = true, others++;
			}
		}
		if (others >= EARS_JOINED) joined[njoined++] = w;
	}
	if (njoined < 2) return character_fail(error, "An ear needs two points at which its rim meets the skull");
	int pick[2] = {-1, -1};
	for (int p = 0; p < 2; p++)
		for (int j = 0; j < njoined; j++) {
			if (j == pick[0]) continue;
			if (pick[p] < 0 || away[joined[j]] < away[joined[pick[p]]]) pick[p] = j;
		}
	hidden[0] = joined[pick[0]], hidden[1] = joined[pick[1]];
	return true;
}

/* The closed loop of the patch's edges, in the order in which they are joined. */
static bool ears_border(const int (*faces)[3], int count, int *out, int *outcount, char error[CHARACTER_ERROR]) {
	int ea[3 * MESH_GROUP_FACES], eb[3 * MESH_GROUP_FACES], edges = 0;
	int step[MESH_VERTICES];
	for (int v = 0; v < MESH_VERTICES; v++) step[v] = -1;
	for (int f = 0; f < count; f++)
		for (int c = 0; c < 3; c++) ea[edges] = faces[f][c], eb[edges] = faces[f][(c + 1) % 3], edges++;
	for (int e = 0; e < edges; e++) {
		bool back = false;
		for (int g = 0; g < edges && !back; g++) back = ea[g] == eb[e] && eb[g] == ea[e];
		if (!back) step[ea[e]] = eb[e];
	}
	int nstep = 0, first = -1;
	for (int v = 0; v < MESH_VERTICES; v++)
		if (step[v] >= 0) {
			nstep++;
			if (first < 0) first = v;
		}
	if (first < 0) return character_fail(error, "The patch behind an ear is not one loop");
	*outcount = 0;
	out[(*outcount)++] = first;
	int here = first;
	for (;;) {
		if (step[here] < 0) return character_fail(error, "The patch behind an ear is not one loop");
		here = step[here];
		if (here == first) break;
		out[(*outcount)++] = here;
		if (*outcount > nstep) return character_fail(error, "The patch behind an ear is not one loop");
	}
	if (*outcount != nstep) return character_fail(error, "The patch behind an ear has a hole");
	return true;
}

static double ears_area(const double (*chart)[2], int i, int j, int k) {
	const double ax = chart[j][0] - chart[i][0], ay = chart[j][1] - chart[i][1];
	const double bx = chart[k][0] - chart[i][0], by = chart[k][1] - chart[i][1];
	return (ax * by - ay * bx) / 2;
}

static double ears_cost(const vec_t *place, const double (*chart)[2], int i, int j, int k, double sign, double least) {
	if (sign * ears_area(chart, i, j, k) <= least) return INFINITY;
	const vec_t a = place[i], b = place[j], c = place[k];
	const vec_t ab = vec_sub(b, a), bc = vec_sub(c, b), ca = vec_sub(a, c);
	const double size = vec_length(vec_cross(ab, vec_sub(c, a)));
	const double total = vec_dot(ab, ab) + vec_dot(bc, bc) + vec_dot(ca, ca);
	return total / (size > EARS_SIZE_FLOOR ? size : EARS_SIZE_FLOOR);
}

/* Python compares (cost, triangles) pairs: on equal costs the shorter-first lexicographic order of the triangles decides. */
static bool ears_less(const int (*a)[3], int na, const int (*b)[3], int nb) {
	for (int t = 0; t < na && t < nb; t++)
		for (int c = 0; c < 3; c++)
			if (a[t][c] != b[t][c]) return a[t][c] < b[t][c];
	return na < nb;
}

/* Triangles over a closed loop of points. Every triangle keeps a share of its chart's area, and all are as even as they can be. */
static bool ears_fill(const vec_t *place, const double (*chart)[2], int count, int (*out)[3], int *outcount, char error[CHARACTER_ERROR]) {
	*outcount = 0;
	if (count < 3) return true;
	if (count > EARS_FILL_LIMIT) return character_fail(error, "The patch behind an ear is too long to fill");
	double whole = 0;
	for (int i = 0; i < count; i++) {
		const int j = (i + 1) % count;
		whole += chart[i][0] * chart[j][1] - chart[i][1] * chart[j][0];
	}
	whole /= 2;
	const double sign = ears_sign(whole), least = EARS_SLIVER * fabs(whole) / count / 4;
	const int n = count;
	double *cost = malloc(sizeof *cost * (size_t)n * n);
	int *length = malloc(sizeof *length * (size_t)n * n);
	int (*tri)[3] = malloc(sizeof *tri * (size_t)n * n * n);
	int (*cand)[3] = malloc(sizeof *cand * (size_t)n);
	if (!cost || !length || !tri || !cand) {
		free(cost), free(length), free(tri), free(cand);
		return character_fail(error, "Out of memory");
	}
	for (int i = 0; i < n; i++)
		for (int k = i; k < n && k - i < 2; k++) cost[i * n + k] = 0, length[i * n + k] = 0;
	for (int span = 2; span < n; span++)
		for (int i = 0; i + span < n; i++) {
			const int k = i + span, slot = i * n + k;
			bool found = false;
			cost[slot] = INFINITY, length[slot] = 0;
			for (int j = i + 1; j < k; j++) {
				const double here = ears_cost(place, chart, i, j, k, sign, least);
				if (!isfinite(here)) continue;
				const int left = i * n + j, right = j * n + k;
				const double total = (here * here + cost[left]) + cost[right];
				int len = 0;
				for (int t = 0; t < length[left]; t++) cand[len][0] = tri[left * n + t][0], cand[len][1] = tri[left * n + t][1], cand[len][2] = tri[left * n + t][2], len++;
				for (int t = 0; t < length[right]; t++) cand[len][0] = tri[right * n + t][0], cand[len][1] = tri[right * n + t][1], cand[len][2] = tri[right * n + t][2], len++;
				cand[len][0] = i, cand[len][1] = j, cand[len][2] = k, len++;
				if (!found || total < cost[slot] || (total == cost[slot] && ears_less(cand, len, &tri[slot * n], length[slot]))) {
					found = true;
					cost[slot] = total, length[slot] = len;
					for (int t = 0; t < len; t++) tri[slot * n + t][0] = cand[t][0], tri[slot * n + t][1] = cand[t][1], tri[slot * n + t][2] = cand[t][2];
				}
			}
		}
	const int top = 0 * n + n - 1;
	const bool ok = isfinite(cost[top]);
	if (ok)
		for (int t = 0; t < length[top]; t++) out[t][0] = tri[top * n + t][0], out[t][1] = tri[top * n + t][1], out[t][2] = tri[top * n + t][2];
	if (ok) *outcount = length[top];
	free(cost), free(length), free(tri), free(cand);
	if (!ok) return character_fail(error, "The patch behind an ear cannot be filled without a fold on its chart");
	return true;
}

static bool ears_cover(mesh_t *mesh, const rig_t *rig, const bool rim[MESH_VERTICES], char error[CHARACTER_ERROR]) {
	const int vertices = mesh->vertices, count = mesh->faces[GROUP_HEAD];
	vec_t points[MESH_VERTICES];
	int weld[MESH_VERTICES], first[MESH_VERTICES];
	int faces[MESH_GROUP_FACES][3], single[MESH_GROUP_FACES][3];
	bool lost[MESH_GROUP_FACES] = {false};
	int made[2 * MESH_GROUP_FACES][3], nmade = 0;
	mesh_pose(mesh, rig->bind, points, NULL);
	for (int v = 0; v < vertices; v++) weld[v] = mesh->vertex[v].weld, first[v] = v;
	ears_copies(mesh, first);
	memcpy(faces, mesh->face[GROUP_HEAD], sizeof faces[0] * (size_t)count);
	for (int f = 0; f < count; f++)
		for (int c = 0; c < 3; c++) single[f][c] = first[faces[f][c]];
	for (int way = 1; way >= -1; way -= 2) {
		vec_t mirrored[MESH_VERTICES];
		bool side[MESH_VERTICES];
		for (int v = 0; v < vertices; v++) {
			mirrored[v] = vec(points[v].x * way, points[v].y, points[v].z);
			side[v] = rim[v] && mirrored[v].x > 0;
		}
		int hidden[2];
		if (!ears_roots(single, count, weld, mirrored, side, hidden, error)) return false;
		bool gone[MESH_GROUP_FACES] = {false};
		int gone_faces[MESH_GROUP_FACES][3], ngone = 0;
		for (int f = 0; f < count; f++) {
			for (int c = 0; c < 3; c++) {
				const int w = weld[faces[f][c]];
				gone[f] = gone[f] || w == hidden[0] || w == hidden[1];
			}
			if (gone[f]) memcpy(gone_faces[ngone++], single[f], sizeof single[f]);
		}
		int loop[MESH_VERTICES], nloop = 0, tris[MESH_VERTICES][3], ntris = 0;
		if (!ears_border(gone_faces, ngone, loop, &nloop, error)) return false;
		vec_t place[MESH_VERTICES];
		double chart[MESH_VERTICES][2];
		for (int i = 0; i < nloop; i++) {
			place[i] = points[loop[i]];
			chart[i][0] = mesh->vertex[loop[i]].chart[0], chart[i][1] = mesh->vertex[loop[i]].chart[1];
		}
		if (!ears_fill(place, chart, nloop, tris, &ntris, error)) return false;
		for (int t = 0; t < ntris; t++) {
			made[nmade][0] = loop[tris[t][0]], made[nmade][1] = loop[tris[t][1]], made[nmade][2] = loop[tris[t][2]];
			nmade++;
		}
		for (int f = 0; f < count; f++) lost[f] = lost[f] || gone[f];
	}
	mesh->faces[GROUP_HEAD] = 0;
	for (int f = 0; f < count; f++)
		if (!lost[f] && !mesh_add_face(mesh, GROUP_HEAD, faces[f][0], faces[f][1], faces[f][2], error)) return false;
	for (int t = 0; t < nmade; t++)
		if (!mesh_add_face(mesh, GROUP_HEAD, made[t][0], made[t][1], made[t][2], error)) return false;
	return mesh_compact(mesh, false, NULL, error);
}

#endif
