/* humanoid CHARACTER.xml OUT.glb: the body of the humanoid plugin as a skinned glTF file.
   humanoid --format: the reference of CHARACTER.xml as Markdown. */
#include "../plugins/models/humanoid/model_humanoid.c"
#include <stdio.h>

#define COUNT(a) ((int)(sizeof(a) / sizeof *(a)))

#define JSON_SIZE 16384
#define VERTEX_SIZE sizeof(scener_model_vertex_t)
_Static_assert(sizeof(scener_model_vertex_t) == 60, "vertices are written as they are, 4-byte aligned");

typedef struct {
	const char *src, *out;
	char json[JSON_SIZE];
	int length, joints;
	vec3 place[JOINTS];        /* in the model */
	int parent[JOINTS];
	float move[JOINTS][3];
	bool good;
} glb_t;

#define ADD(...) (g->length += snprintf(g->json + g->length, g->length < JSON_SIZE ? (size_t)(JSON_SIZE - g->length) : 0, __VA_ARGS__))

static const char *glb_attribute(void *context, const char *key, const char *fallback) { return strcmp(key, "src") ? fallback : ((glb_t *)context)->src; }

static int glb_joint(void *context, const scener_model_joint_t *j) {
	glb_t *g = context;
	const vec3 move = v3(j->move[0], j->move[1], j->move[2]);
	g->parent[g->joints] = j->parent;
	memcpy(g->move[g->joints], j->move, sizeof j->move);
	g->place[g->joints] = j->parent < 0 ? move : vadd(g->place[j->parent], move);
	return g->joints++;
}

static void add_nodes(glb_t *g) {
	for (int j = 0; j < g->joints; j++) {
		const int from = j < WRITTEN_JOINTS ? j : j - SIDE_JOINTS;
		ADD("{\"name\":\"%s%s\",\"translation\":[%g,%g,%g]", j < LEFT ? "" : j == from ? "Left" : "Right", rig[from].name, g->move[j][0], g->move[j][1], g->move[j][2]);
		const char *separator = ",\"children\":[";
		for (int c = j + 1; c < g->joints; c++) if (g->parent[c] == j) { ADD("%s%d", separator, c); separator = ","; }
		ADD("%s},", *separator == ',' && !separator[1] ? "]" : "");
	}
	ADD("{\"name\":\"Body\",\"mesh\":0,\"skin\":0}");
}

static int glb_part(void *context, const scener_model_part_t *p) {
	glb_t *g = context;
	const uint32_t vertices = (uint32_t)p->nvertices * VERTEX_SIZE, triangles = (uint32_t)p->ntriangles * 3 * sizeof(uint32_t), binds = (uint32_t)g->joints * sizeof(mat4);
	vec3 low = v3(INFINITY, INFINITY, INFINITY), high = vscale(low, -1);
	for (int i = 0; i < p->nvertices; i++) {
		const float *at = p->vertices[i].position;
		low = v3(fminf(low.x, at[0]), fminf(low.y, at[1]), fminf(low.z, at[2])); high = v3(fmaxf(high.x, at[0]), fmaxf(high.y, at[1]), fmaxf(high.z, at[2]));
	}
	ADD("{\"asset\":{\"version\":\"2.0\",\"generator\":\"Scener humanoid\"},\"scene\":0,\"scenes\":[{\"nodes\":[0,%d]}],\"nodes\":[", g->joints);
	add_nodes(g);
	ADD("],\"skins\":[{\"inverseBindMatrices\":5,\"joints\":[");
	for (int j = 0; j < g->joints; j++) ADD("%s%d", j ? "," : "", j);
	ADD("]}],\"materials\":[{\"name\":\"Skin\",\"pbrMetallicRoughness\":{\"baseColorFactor\":[%g,%g,%g,1],\"metallicFactor\":%g,\"roughnessFactor\":%g}}],"
		"\"meshes\":[{\"name\":\"Body\",\"primitives\":[{\"attributes\":{\"POSITION\":0,\"NORMAL\":1,\"JOINTS_0\":2,\"WEIGHTS_0\":3},\"indices\":4,\"material\":0}]}],",
		p->color[0], p->color[1], p->color[2], p->metallic, p->roughness);
	ADD("\"accessors\":[{\"bufferView\":0,\"byteOffset\":%zu,\"componentType\":5126,\"count\":%d,\"type\":\"VEC3\",\"min\":[%.9g,%.9g,%.9g],\"max\":[%.9g,%.9g,%.9g]},",
		offsetof(scener_model_vertex_t, position), p->nvertices, low.x, low.y, low.z, high.x, high.y, high.z);
	static const struct { size_t offset; int type; const char *shape; } rest[] = {{offsetof(scener_model_vertex_t, normal), 5126, "VEC3"},
		{offsetof(scener_model_vertex_t, joint), 5123, "VEC4"}, {offsetof(scener_model_vertex_t, weight), 5126, "VEC4"}};
	for (int i = 0; i < COUNT(rest); i++)
		ADD("{\"bufferView\":0,\"byteOffset\":%zu,\"componentType\":%d,\"count\":%d,\"type\":\"%s\"},", rest[i].offset, rest[i].type, p->nvertices, rest[i].shape);
	ADD("{\"bufferView\":1,\"componentType\":5125,\"count\":%d,\"type\":\"SCALAR\"},{\"bufferView\":2,\"componentType\":5126,\"count\":%d,\"type\":\"MAT4\"}],", p->ntriangles * 3, g->joints);
	ADD("\"bufferViews\":[{\"buffer\":0,\"byteLength\":%u,\"byteStride\":%zu,\"target\":34962},{\"buffer\":0,\"byteOffset\":%u,\"byteLength\":%u,\"target\":34963},"
		"{\"buffer\":0,\"byteOffset\":%u,\"byteLength\":%u}],\"buffers\":[{\"byteLength\":%u}]}", vertices, VERTEX_SIZE, vertices, triangles, vertices + triangles, binds, vertices + triangles + binds);
	while (g->length % 4) ADD(" ");
	if (g->length >= JSON_SIZE) return 0;
	mat4 bind[JOINTS];
	for (int j = 0; j < g->joints; j++) bind[j] = mat4_translate(vscale(g->place[j], -1));
	const uint32_t json = (uint32_t)g->length, bin = vertices + triangles + binds;
	const uint32_t head[] = {0x46546C67, 2, 28 + json + bin, json, 0x4E4F534A}, body[] = {bin, 0x004E4942};
	FILE *f = fopen(g->out, "wb");
	if (!f) return 0;
	g->good = fwrite(head, sizeof head, 1, f) && fwrite(g->json, json, 1, f) && fwrite(body, sizeof body, 1, f) &&
		fwrite(p->vertices, vertices, 1, f) && fwrite(p->triangles, triangles, 1, f) && fwrite(bind, binds, 1, f);
	g->good = !fclose(f) && g->good;
	return 0;
}

int main(int argc, char **argv) {
	if (argc == 2 && !strcmp(argv[1], "--format")) {
		printf("# The humanoid file\n\nMade from the plugin's schema by `make scener-docs`. Do not edit.\n");
		scener_schema_describe(&human, stdout);
		return 0;
	}
	if (argc != 3) { fprintf(stderr, "usage: humanoid CHARACTER.xml OUT.glb | humanoid --format\n"); return 2; }
	static glb_t glb;
	glb.src = argv[1]; glb.out = argv[2];
	const char *problem = build(&(scener_model_builder_t){.context = &glb, .folder = "", .attribute = glb_attribute, .joint = glb_joint, .part = glb_part});
	if (problem || !glb.good) { fprintf(stderr, "humanoid: %s\n", problem ? problem : "the GLB could not be written"); return 1; }
	return 0;
}
