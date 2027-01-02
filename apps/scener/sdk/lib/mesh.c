#include <scener/mesh.h>
#include <stdlib.h>
#include <string.h>

#define FIRST_CAPACITY 256

static float clamp01(float v) { return fminf(fmaxf(v, 0), 1); }
static vec3 from_floats(const float *f) { return v3(f[0], f[1], f[2]); }
static void to_floats(float *f, vec3 v) { f[0] = v.x; f[1] = v.y; f[2] = v.z; }
static vec3 to_side(const mesh_t *m, vec3 v) { return v3(m->mirror ? -v.x : v.x, v.y, v.z); }

/* Room for one more; the mesh keeps what it has when there is none. */
static bool grow(mesh_t *m, void *list, int count, int *capacity, size_t size) {
	void **at = list;
	if (m->failed || count < *capacity) return !m->failed;
	const int next = *capacity ? *capacity * 2 : FIRST_CAPACITY;
	void *grown = realloc(*at, (size_t)next * size);
	if (!grown) { m->failed = true; return false; }
	*at = grown;
	*capacity = next;
	return true;
}

static uint16_t side_joint(const mesh_t *m, int joint) { return (uint16_t)(m->mirror && joint >= m->side_first ? joint + m->side_count : joint); }

static void set_skin(const mesh_t *m, scener_model_vertex_t *v, skin_t s) {
	const bool one = s.from == s.to || s.weight <= 0 || s.weight >= 1;
	v->joint[0] = side_joint(m, one && s.weight >= 1 ? s.to : s.from);
	v->joint[1] = one ? 0 : side_joint(m, s.to);
	v->weight[1] = one ? 0 : s.weight;
	v->weight[0] = 1 - v->weight[1];
}

void mesh_free(mesh_t *m) { free(m->vertex); free(m->triangle); *m = (mesh_t){0}; }

uint32_t mesh_vertex(mesh_t *m, vec3 position, skin_t skin) {
	if (!grow(m, &m->vertex, m->vertices, &m->vertex_capacity, sizeof *m->vertex)) return 0;
	scener_model_vertex_t *v = &m->vertex[m->vertices];
	*v = (scener_model_vertex_t){.shade = 1};
	to_floats(v->position, to_side(m, position));
	set_skin(m, v, skin);
	return (uint32_t)m->vertices++;
}

void mesh_triangle(mesh_t *m, uint32_t a, uint32_t b, uint32_t c) {
	if (!grow(m, &m->triangle, m->triangles, &m->triangle_capacity, sizeof *m->triangle)) return;
	uint32_t *t = m->triangle[m->triangles++];
	t[0] = a; t[1] = m->mirror ? c : b; t[2] = m->mirror ? b : c;
}

void mesh_quad(mesh_t *m, uint32_t a, uint32_t b, uint32_t c, uint32_t d) { mesh_triangle(m, a, b, c); mesh_triangle(m, a, c, d); }

void ring_add(ring_t *ring, uint32_t vertex) { if (ring->count < RING_MAX) ring->at[ring->count++] = vertex; }

ring_t mesh_ring(mesh_t *m, const station_t *s, int corners) {
	const vec3 x = vscale(s->first, s->width / 2), y = vscale(vcross(s->along, s->first), s->depth / 2);
	ring_t ring = {0};
	for (int k = 0; k < corners; k++) {
		const float turn = radians_from_degrees(360.f * (float)k / (float)corners), c = cosf(turn), d = sinf(turn);
		const float reach = s->round + (1 - s->round) / fmaxf(fabsf(c), fabsf(d));
		ring_add(&ring, mesh_vertex(m, vadd(s->centre, vadd(vscale(x, c * reach), vscale(y, d * reach))), s->skin));
	}
	return ring;
}

void mesh_bridge_sides(mesh_t *m, const ring_t *from, const ring_t *to, int first, int count) {
	for (int i = first; i < first + count; i++) {
		const int k = i % from->count, next = (i + 1) % from->count;
		mesh_quad(m, from->at[k], from->at[next], to->at[next], to->at[k]);
	}
}

void mesh_bridge(mesh_t *m, const ring_t *from, const ring_t *to) { mesh_bridge_sides(m, from, to, 0, from->count); }

ring_t mesh_loft(mesh_t *m, const ring_t *from, int corners, const station_t *stations, int count) {
	ring_t last = from ? *from : (ring_t){0};
	for (int i = 0; i < count; i++) {
		const ring_t ring = mesh_ring(m, &stations[i], from ? from->count : corners);
		if (last.count) mesh_bridge(m, &last, &ring);
		last = ring;
	}
	return last;
}

void mesh_cap(mesh_t *m, const ring_t *ring) {
	vec3 sum = {0};
	if (m->failed || !ring->count) return;
	for (int k = 0; k < ring->count; k++) sum = vadd(sum, from_floats(m->vertex[ring->at[k]].position));
	const uint32_t middle = mesh_vertex(m, to_side(m, vscale(sum, 1.f / (float)ring->count)), (skin_t){0});
	if (m->failed) return;
	memcpy(m->vertex[middle].joint, m->vertex[ring->at[0]].joint, sizeof m->vertex->joint);
	memcpy(m->vertex[middle].weight, m->vertex[ring->at[0]].weight, sizeof m->vertex->weight);
	for (int k = 0; k < ring->count; k++) mesh_triangle(m, ring->at[k], ring->at[(k + 1) % ring->count], middle);
}

void mesh_skin(mesh_t *m, const ring_t *ring, int first, int count, skin_t skin) {
	for (int k = first; !m->failed && k < first + count; k++) set_skin(m, &m->vertex[ring->at[k % ring->count]], skin);
}

void mesh_scale(mesh_t *m, float scale) {
	for (int i = 0; i < m->vertices; i++) to_floats(m->vertex[i].position, vscale(from_floats(m->vertex[i].position), scale));
}

void mesh_bounds(const mesh_t *m, vec3 *low, vec3 *high) {
	*low = *high = m->vertices ? from_floats(m->vertex[0].position) : v3(0, 0, 0);
	for (int i = 1; i < m->vertices; i++) {
		const float *p = m->vertex[i].position;
		*low = v3(fminf(low->x, p[0]), fminf(low->y, p[1]), fminf(low->z, p[2]));
		*high = v3(fmaxf(high->x, p[0]), fmaxf(high->y, p[1]), fmaxf(high->z, p[2]));
	}
}

void mesh_normals(mesh_t *m) {
	for (int i = 0; i < m->vertices; i++) to_floats(m->vertex[i].normal, v3(0, 0, 0));
	for (int i = 0; i < m->triangles; i++) {
		scener_model_vertex_t *v[3];
		for (int k = 0; k < 3; k++) v[k] = &m->vertex[m->triangle[i][k]];
		const vec3 a = from_floats(v[0]->position), face = vcross(vsub(from_floats(v[1]->position), a), vsub(from_floats(v[2]->position), a));
		for (int k = 0; k < 3; k++) to_floats(v[k]->normal, vadd(from_floats(v[k]->normal), face)); /* larger faces count for more */
	}
	for (int i = 0; i < m->vertices; i++) to_floats(m->vertex[i].normal, vnorm(from_floats(m->vertex[i].normal)));
}

bool mesh_part(const mesh_t *m, const scener_model_builder_t *b, const float color[3], float roughness) {
	if (m->failed || !m->triangles) return false;
	b->part(b->context, &(scener_model_part_t){.vertices = m->vertex, .triangles = m->triangle[0], .nvertices = m->vertices, .ntriangles = m->triangles,
		.image = -1, .color = {color[0], color[1], color[2]}, .roughness = roughness});
	return true;
}

vec3 path_point(const vec3 *points, int count, float place) {
	const int i = (int)fminf(fmaxf(floorf(place), 0), (float)count - 2);
	return lerp(points[i], points[i + 1], place - (float)i);
}

float path_place_at_height(const vec3 *points, int count, float y) {
	int i = 0;
	while (i < count - 2 && y >= points[i + 1].y) i++;
	return (float)i + (y - points[i].y) / (points[i + 1].y - points[i].y);
}

skin_t path_skin(const int *joints, int count, float place, float blend) {
	const int i = (int)fminf(fmaxf(roundf(place), 0), (float)count - 1);
	return (skin_t){joints[i], joints[i + 1], clamp01((place - (float)i) / blend + .5f)};
}
