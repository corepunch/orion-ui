#ifndef SCENER_MESH_H
#define SCENER_MESH_H
#include <orion/math/math3d.h>
#include <scener/model.h>

/** # Meshes
 * A growing mesh and the operations a plugin describes a shape with: rings, lofts, bridges and caps, the way 3ds Max plugins use
 * Mesh and its utilities. Sizes are the plugin's own until `mesh_scale`. Triangles are counterclockwise from outside.
 *
 * ```c
 * mesh_t mesh = {0};
 * const station_t vase[] = {
 *     {.centre = {0, 0, 0},  .first = {0, 0, 1}, .along = {0, 1, 0}, .width = 10, .depth = 10, .round = 1},
 *     {.centre = {0, 20, 0}, .first = {0, 0, 1}, .along = {0, 1, 0}, .width = 16, .depth = 16, .round = 1},
 * };
 * ring_t top = mesh_loft(&mesh, NULL, 12, vase, 2);
 * mesh_cap(&mesh, &top);
 * mesh_normals(&mesh);
 * mesh_part(&mesh, builder, color, .8f);
 * mesh_free(&mesh);
 * ```
 *
 * Nothing has to be checked on the way: when memory runs out the mesh stops growing and `mesh_part` returns false.
 */

#define RING_MAX 64

/** What moves a vertex: joint `from` by `1 - weight` and joint `to` by `weight`. */
typedef struct { int from, to; float weight; } skin_t;

/** A closed loop of vertices, by index. */
typedef struct { int count; uint32_t at[RING_MAX]; } ring_t;

/** A cross-section in space. `first` points from the centre to the first corner and `along` the way the loft goes; both are unit
 * vectors at right angles. Corners run counterclockwise seen against `along`. */
typedef struct {
	vec3 centre, first, along;
	float width;               /* across `first`, from side to side */
	float depth;               /* the other way */
	float round;               /* 1 an ellipse, 0 a box */
	skin_t skin;
} station_t;

/** The mesh. Start from `{0}`. */
typedef struct {
	scener_model_vertex_t *vertex;
	uint32_t (*triangle)[3];
	int vertices, triangles, vertex_capacity, triangle_capacity;
	bool mirror;               /* what is added now is mirrored in x: build one side, set this, and build it again */
	int side_first, side_count; /* joints from side_first on belong to the plain side; their mirror images follow side_count later */
	bool failed;
} mesh_t;

/** Frees the mesh and empties it. */
void mesh_free(mesh_t *mesh);

/** Adds a vertex and returns its index. */
uint32_t mesh_vertex(mesh_t *mesh, vec3 position, skin_t skin);

/** Adds a triangle. */
void mesh_triangle(mesh_t *mesh, uint32_t a, uint32_t b, uint32_t c);

/** Adds two triangles. */
void mesh_quad(mesh_t *mesh, uint32_t a, uint32_t b, uint32_t c, uint32_t d);

/** Adds the `corners` of a cross-section, without faces. */
ring_t mesh_ring(mesh_t *mesh, const station_t *station, int corners);

/** Adds a vertex that exists already to a ring, to go round a hole or along an edge. */
void ring_add(ring_t *ring, uint32_t vertex);

/** Joins `count` sides of two rings, from corner `first` on. Rings have as many corners as each other. */
void mesh_bridge_sides(mesh_t *mesh, const ring_t *from, const ring_t *to, int first, int count);

/** Joins two rings all round. */
void mesh_bridge(mesh_t *mesh, const ring_t *from, const ring_t *to);

/** Lofts through cross-sections and returns the last ring. It grows out of `from`, or starts open with `corners` when that is NULL. */
ring_t mesh_loft(mesh_t *mesh, const ring_t *from, int corners, const station_t *stations, int count);

/** Closes a ring with a fan round its middle. */
void mesh_cap(mesh_t *mesh, const ring_t *ring);

/** Gives `count` corners of a ring, from `first` on, another skin. */
void mesh_skin(mesh_t *mesh, const ring_t *ring, int first, int count, skin_t skin);

/** Scales the whole mesh about the origin. */
void mesh_scale(mesh_t *mesh, float scale);

/** The corners of the box round the mesh. */
void mesh_bounds(const mesh_t *mesh, vec3 *low, vec3 *high);

/** Makes smooth normals. Edges are sharp only where vertices are not shared. */
void mesh_normals(mesh_t *mesh);

/** Hands the mesh to Scener as one part without a texture. `color` is linear. False when memory ran out. */
bool mesh_part(const mesh_t *mesh, const scener_model_builder_t *builder, const float color[3], float roughness);

/** # Paths
 * A chain of points, such as the joints of a limb. A place on it counts points: 1.5 is half way from the second to the third. */

/** The point at a place. Places past the ends lie on the first or last segment, drawn out. */
vec3 path_point(const vec3 *points, int count, float place);

/** The place at height `y` on a path that only rises. */
float path_place_at_height(const vec3 *points, int count, float y);

/** The skin at a place on a limb. `joints` has one more entry than the limb has points: the joint that carries the limb comes first.
 * Skin passes from one joint to the next over `blend` of a segment, centred on the point between them. */
skin_t path_skin(const int *joints, int count, float place, float blend);
#endif
