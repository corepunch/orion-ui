/* A character of basemesh from its specification and its turnaround drawing.
   <model plugin="character" characters="../characters" character="NAME" atlas="256"/>
   `characters` is the folder of the specifications, `body` the file that `python -m tools.characters base` writes. */
#include "../../model_plugin.h"
#include "make.h"

#define ROUGHNESS 1.0f
#define PATH_SIZE 2048

/* scener wants the rest pose from the parent and the way back from the bound pose. */
static void add_joints(const scener_model_builder_t *b, const rig_t *rig) {
	const bone_t *stand = rig_standing(rig);
	for (int j = 0; j < rig->joints; j++) {
		const int parent = rig->parents[j];
		const bone_t *bind = &rig->bind[j];
		turn_t turn = stand[j].turn;
		vec_t move = stand[j].move, back = turn_back(&bind->turn, vec_scale(bind->move, -1));
		float inverse[16] = {0};
		if (parent >= 0) {
			const turn_t *up = &stand[parent].turn;
			for (int i = 0; i < 3; i++) {
				vec_t column = turn_back(up, vec(stand[j].turn.at[0][i], stand[j].turn.at[1][i], stand[j].turn.at[2][i]));
				for (int k = 0; k < 3; k++) turn.at[k][i] = column.at[k];
			}
			move = bone_local(&stand[parent], move);
		}
		for (int i = 0; i < 3; i++) {
			for (int k = 0; k < 3; k++) inverse[4 * k + i] = (float)bind->turn.at[k][i];
			inverse[12 + i] = (float)back.at[i];
		}
		inverse[15] = 1;
		/* The largest of the four squares keeps the division safe. */
		const double (*m)[3] = turn.at;
		double q[4], four[4] = {1 + m[0][0] - m[1][1] - m[2][2], 1 - m[0][0] + m[1][1] - m[2][2], 1 - m[0][0] - m[1][1] + m[2][2], 1 + m[0][0] + m[1][1] + m[2][2]};
		int most = 0;
		for (int i = 1; i < 4; i++) if (four[i] > four[most]) most = i;
		const double skew[3] = {m[2][1] - m[1][2], m[0][2] - m[2][0], m[1][0] - m[0][1]};
		for (int i = 0; i < 3; i++) q[i] = most == 3 ? skew[i] : i == most ? four[most] : m[i][most] + m[most][i];
		q[3] = most == 3 ? four[3] : skew[most];
		double size = sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
		b->joint(b->context, &(scener_model_joint_t){parent, {(float)move.x, (float)move.y, (float)move.z},
			{(float)(q[0] / size), (float)(q[1] / size), (float)(q[2] / size), (float)(q[3] / size)}, {1, 1, 1}, inverse});
	}
}

static scener_model_vertex_t corner(vec_t point, vec_t normal, double u, double v, float shade) {
	return (scener_model_vertex_t){{(float)point.x, (float)point.y, (float)point.z}, {(float)normal.x, (float)normal.y, (float)normal.z}, {(float)u, (float)v}, shade, {0}, {0}};
}

/* Two-sided, for sleeves, hems and the cards of a key ring show their backs. */
static void add_part(const scener_model_builder_t *b, const scener_model_vertex_t *vertices, int nvertices, const uint32_t *triangles, int ntriangles, int image) {
	b->part(b->context, &(scener_model_part_t){vertices, triangles, nvertices, ntriangles, image, {1, 1, 1}, ROUGHNESS, 0, false, true});
}

static int add_atlas(const scener_model_builder_t *b, const atlas_t *atlas) {
	const int count = atlas->width * atlas->width;
	uint8_t *pixels = malloc(4 * (size_t)count);
	if (!pixels) return -1;
	for (int i = 0; i < count; i++) {
		memcpy(pixels + 4 * i, atlas->rgb + 3 * i, 3);
		pixels[4 * i + 3] = 255;
	}
	const int image = b->image(b->context, &(scener_model_image_t){pixels, atlas->width, atlas->width, false, false});
	free(pixels);
	return image;
}

static bool add_parts(const scener_model_builder_t *b, const body_t *body, int image) {
	const mesh_t *mesh = &body->mesh;
	scener_model_vertex_t *vertices = malloc(sizeof *vertices * MESH_VERTICES);
	uint32_t *triangles = malloc(sizeof *triangles * GROUPS * MESH_GROUP_FACES * 3);
	vec_t points[MESH_VERTICES], normals[MESH_VERTICES];
	bool good = vertices && triangles;
	int count = 0;
	mesh_pose(mesh, body->rig.bind, points, normals);
	for (int i = 0; good && i < mesh->vertices; i++) {
		const vertex_t *v = &mesh->vertex[i];
		vertices[i] = corner(points[i], normals[i], v->chart[0] / ATLAS_TEXELS, v->chart[1] / ATLAS_TEXELS, v->shade);
		for (int k = 0; k < v->holds; k++) {
			vertices[i].joint[k] = (uint16_t)v->hold[k].joint;
			vertices[i].weight[k] = v->hold[k].weight;
		}
	}
	for (int g = 0; good && g < GROUPS; g++)
		for (int f = 0; f < mesh->faces[g]; f++)
			for (int k = 0; k < 3; k++) triangles[count++] = (uint32_t)mesh->face[g][f][k];
	if (good) add_part(b, vertices, mesh->vertices, triangles, count / 3, image);
	for (int w = 0; good && w < body->worn; w++) {
		const wear_t *wear = &body->wear[w];
		for (int i = 0; i < wear->points; i++) {
			vertices[i] = corner(wear->point[i], wear->normal[i], wear->tex[i][0], wear->tex[i][1], 1);
			vertices[i].joint[0] = (uint16_t)wear->joint;
			vertices[i].weight[0] = 1;
		}
		for (int i = 0; i < 3 * wear->faces; i++) triangles[i] = (uint32_t)wear->face[i / 3][i % 3];
		add_part(b, vertices, wear->points, triangles, wear->faces, image);
	}
	free(vertices);
	free(triangles);
	return good;
}

static void place(char out[PATH_SIZE], const char *folder, const char *path) {
	snprintf(out, PATH_SIZE, "%s%s%s", path[0] == '/' ? "" : folder, path[0] == '/' || !folder[0] ? "" : "/", path);
}

static const char *build(const scener_model_builder_t *b) {
	static char error[CHARACTER_ERROR];
	char folder[PATH_SIZE], base[PATH_SIZE];
	const char *name = b->attribute(b->context, "character", ""), *characters = b->attribute(b->context, "characters", "characters");
	const char *file = b->attribute(b->context, "body", "");
	if (!name[0] || strpbrk(name, "/\\")) return "character needs the name of a specification, without a path";
	place(folder, b->folder, characters);
	if (file[0]) place(base, b->folder, file);
	else if (snprintf(base, sizeof base, "%s/../build/characters/base.bin", folder) >= PATH_SIZE) return "characters is too long a path";
	const char *width = b->attribute(b->context, "atlas", "256");
	if (strcmp(width, "256") && strcmp(width, "512")) return "atlas is 256 or 512";
	atlas_t atlas = {!strcmp(width, "512") ? 512 : 256, NULL};
	body_t *body = body_make(folder, name, base, &atlas, error);
	if (!body) return error;
	add_joints(b, &body->rig);
	const int image = add_atlas(b, &atlas);
	free(atlas.rgb);
	bool good = image >= 0 && add_parts(b, body, image);
	body_free(body);
	return good ? NULL : "Out of memory";
}

SCENER_MODEL_API const scener_model_plugin_t *scener_get_model_plugin(void) {
	static const scener_model_plugin_t plugin = {SCENER_MODEL_ABI, "character", build};
	return &plugin;
}
