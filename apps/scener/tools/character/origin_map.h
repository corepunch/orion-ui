#ifndef SCENER_CHARACTER_ORIGIN_MAP_H
#define SCENER_CHARACTER_ORIGIN_MAP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>

typedef struct { int v[3]; } character_origin_face_t;

static int character_origin_sign(double value) { return value > 0 ? 1 : value < 0 ? -1 : 0; }

/* Splits vertices used on both sides of the projected portrait. `front` is
 * per vertex, `winding` is the authored face sign, and x is projected mm. */
static bool character_origin_split(int vertices, int faces, const bool *front, const double *x, const double *y,
				   const int *winding, character_origin_face_t *triangles,
				   int *source, int capacity, int *out_vertices) {
	if (vertices < 1 || faces < 1 || capacity < vertices) return false;
	bool *negative = calloc((size_t)faces, sizeof *negative);
	bool *left = calloc((size_t)vertices, sizeof *left), *right = calloc((size_t)vertices, sizeof *right);
	int *copy = malloc((size_t)vertices * sizeof *copy);
	int *side_by_face = malloc((size_t)faces * sizeof *side_by_face);
	if (!negative || !left || !right || !copy || !side_by_face) { free(negative); free(left); free(right); free(copy); free(side_by_face); return false; }
	for (int f = 0; f < faces; f++) {
		character_origin_face_t t = triangles[f];
		if (t.v[0] < 0 || t.v[0] >= vertices || t.v[1] < 0 || t.v[1] >= vertices || t.v[2] < 0 || t.v[2] >= vertices || !winding[f]) goto fail;
		double area = (x[t.v[1]] - x[t.v[0]]) * (y[t.v[2]] - y[t.v[0]]) -
		              (y[t.v[1]] - y[t.v[0]]) * (x[t.v[2]] - x[t.v[0]]);
		const int side = -character_origin_sign(winding[f]) * character_origin_sign(area);
		side_by_face[f] = side;
		negative[f] = front[t.v[0]] && front[t.v[1]] && front[t.v[2]] &&
		              (side * x[t.v[0]] < 0 || side * x[t.v[1]] < 0 || side * x[t.v[2]] < 0);
		for (int k = 0; k < 3; k++) {
			int v = t.v[k];
			if (negative[f] && side * x[v] < 0) left[v] = true;
			else right[v] = true;
		}
	}
	int count = vertices;
	for (int v = 0; v < vertices; v++) {
		copy[v] = -1;
		if (left[v] && right[v]) {
			if (count == capacity) goto fail;
			copy[v] = count;
			source[count++] = source[v];
		}
	}
	for (int f = 0; f < faces; f++) if (negative[f]) {
		const int side = side_by_face[f];
		for (int k = 0; k < 3; k++) {
			int v = triangles[f].v[k];
			if (side * x[v] < 0 && copy[v] >= 0) triangles[f].v[k] = copy[v];
		}
	}
	*out_vertices = count;
	free(negative); free(left); free(right); free(copy); free(side_by_face);
	return true;
fail:
	free(negative); free(left); free(right); free(copy); free(side_by_face);
	return false;
}

/* Reconnect the two exposed mouth returns. This mirrors close_lips: use the
 * maximum-U copy at each welded point and retain authored face winding. */
static bool character_origin_close_lips(int vertices, int faces, const bool *corner, const int *weld,
					const double *x, const double *y, const double *u,
					character_origin_face_t *triangles) {
	int cut[2], tips[2], count = 0;
	for (int f = 0; f < faces; f++) {
		int n = 0;
		for (int k = 0; k < 3; k++) n += corner[triangles[f].v[k]];
		if (n == 2) { if (count == 2) return false; cut[count++] = f; }
	}
	if (count != 2) return false;
	for (int c = 0; c < 2; c++) {
		int n = 0;
		for (int k = 0; k < 3; k++) if (!corner[triangles[cut[c]].v[k]]) tips[c] = triangles[cut[c]].v[k], n++;
		if (n != 1) return false;
	}
	int top = y[tips[0]] > y[tips[1]] ? tips[0] : tips[1], base = top == tips[0] ? tips[1] : tips[0];
	for (int k = 0; k < 2; k++) {
		int best = -1;
		for (int f = 0; f < faces; f++) if (f != cut[0] && f != cut[1])
			for (int j = 0; j < 3; j++) {
				int v = triangles[f].v[j];
				if (weld[v] == weld[k ? base : top] &&
				    (best < 0 || u[v] > u[best] || (u[v] == u[best] && v < best))) best = v;
			}
		if (best < 0) return false;
		if (k) base = best; else top = best;
	}
	for (int c = 0; c < 2; c++) {
		int f = cut[c], side = c ? 1 : -1, outer = -1, outer_weld = -1;
		for (int k = 0; k < 3; k++) {
			int v = triangles[f].v[k];
			if (corner[v] && side * x[v] > 0) { outer_weld = weld[v]; break; }
		}
		if (outer_weld < 0) return false;
		for (int g = 0; g < faces; g++) if (g != cut[0] && g != cut[1])
			for (int k = 0; k < 3; k++) {
				int v = triangles[g].v[k];
				if (weld[v] == outer_weld &&
				    (outer < 0 || u[v] > u[outer] || (u[v] == u[outer] && v < outer))) outer = v;
			}
		if (outer < 0) return false;
		triangles[f] = c ? (character_origin_face_t){{top, base, outer}} : (character_origin_face_t){{top, outer, base}};
		const int a = triangles[f].v[0], b = triangles[f].v[1], d = triangles[f].v[2];
		if ((x[b] - x[a]) * (y[d] - y[a]) - (y[b] - y[a]) * (x[d] - x[a]) <= 0) return false;
	}
	(void)vertices;
	return true;
}

/* Split the shared brow/lid edge, append one source-less vertex per eye, and
 * add the second triangle for each of the two incident faces. */
static bool character_origin_crease(int vertices, int *face_count, int face_capacity,
				    const bool *brow, const bool *lid, character_origin_face_t *triangles,
				    int *source, int source_capacity, int *out_vertices) {
	typedef struct { int a, b, count; } edge_t;
	edge_t edges[2] = {{0}};
	int cuts[4], slots[4], cut_count = 0, edge_count = 0;
	for (int f = 0; f < *face_count; f++) {
		int a = -1, b = -1;
		for (int k = 0; k < 3; k++) {
			int v = triangles[f].v[k];
			if (brow[v]) a = v;
			if (lid[v]) b = v;
		}
		if (a < 0 || b < 0) continue;
		if (cut_count == 4) return false;
		int slot = -1;
		for (int e = 0; e < edge_count; e++) if (edges[e].a == a && edges[e].b == b) slot = e;
		if (slot < 0) { if (edge_count == 2) return false; slot = edge_count; edges[edge_count++] = (edge_t){a, b, 0}; }
		edges[slot].count++;
		cuts[cut_count] = f; slots[cut_count++] = slot;
	}
	if (edge_count != 2 || cut_count != 4 || edges[0].count != 2 || edges[1].count != 2 ||
	    vertices + 2 > source_capacity || *face_count + 4 > face_capacity) return false;
	if (edges[1].a < edges[0].a || (edges[1].a == edges[0].a && edges[1].b < edges[0].b)) {
		edge_t tmp = edges[0]; edges[0] = edges[1]; edges[1] = tmp;
		for (int i = 0; i < cut_count; i++) slots[i] = 1 - slots[i];
	}
	for (int e = 0; e < 2; e++) source[vertices + e] = -1;
	for (int i = 0; i < cut_count; i++) {
		character_origin_face_t old = triangles[cuts[i]];
		int k = 0;
		while (k < 3 && (brow[old.v[k]] || lid[old.v[k]])) k++;
		if (k == 3) return false;
		int a = old.v[(k + 1) % 3], b = old.v[(k + 2) % 3], c = old.v[k];
		int crease = vertices + slots[i];
		triangles[cuts[i]] = (character_origin_face_t){{a, crease, c}};
		triangles[(*face_count)++] = (character_origin_face_t){{crease, b, c}};
	}
	*out_vertices = vertices + 2;
	return true;
}

/* Continue each fold toward the brow tail and replace the old outer-eye
 * diagonal, matching the authored crease fan after the edge split. */
static bool character_origin_fold(int vertices, int faces, const bool *brow, const bool *outer,
				  const bool *tail, character_origin_face_t *triangles) {
	for (int slot = 0; slot < 2; slot++) {
		int crease = vertices + slot, arch = -1;
		for (int f = 0; f < faces; f++) for (int k = 0; k < 3; k++)
			if (triangles[f].v[k] == crease) for (int j = 0; j < 3; j++)
				if (brow[triangles[f].v[j]]) arch = triangles[f].v[j];
		if (arch < 0) return false;
		int fan[2] = {-1, -1}, count = 0;
		for (int f = 0; f < faces; f++) {
			bool has_arch = false, has_outer = false;
			for (int k = 0; k < 3; k++) { has_arch |= triangles[f].v[k] == arch; has_outer |= outer[triangles[f].v[k]]; }
			if (has_arch && has_outer) { if (count == 2) return false; fan[count++] = f; }
		}
		if (count != 2) return false;
		int fold = -1, old = -1, eye = -1;
		for (int i = 0; i < 2; i++) {
			bool has_crease = false;
			for (int k = 0; k < 3; k++) has_crease |= triangles[fan[i]].v[k] == crease;
			if (has_crease) fold = fan[i]; else old = fan[i];
		}
		if (fold < 0 || old < 0) return false;
		for (int k = 0; k < 3; k++) if (outer[triangles[old].v[k]]) eye = triangles[old].v[k];
		int brow_tail = -1;
		for (int k = 0; k < 3; k++) if (tail[triangles[old].v[k]]) brow_tail = triangles[old].v[k];
		if (eye < 0 || brow_tail < 0) return false;
		for (int k = 0; k < 3; k++) {
			if (triangles[fold].v[k] == arch) triangles[fold].v[k] = brow_tail;
			if (triangles[old].v[k] == eye) triangles[old].v[k] = crease;
		}
	}
	return true;
}

#endif
