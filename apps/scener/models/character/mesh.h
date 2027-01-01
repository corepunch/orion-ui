#ifndef CHARACTER_MESH_H
#define CHARACTER_MESH_H
/* Reading the base body, and what every step does to a mesh and a skeleton. */
#include "body.h"

static const char STORE_MAGIC[16] = "scener body 1";
#define STORE_NAME 40
#define STORE_KIND 4
#define STORE_HEAD (STORE_NAME + STORE_KIND + sizeof(uint32_t))
#define STORE_ALIGN 8

/* Size of one value, or 0 for an unknown type. */
static size_t store_width(const char *kind) {
	return !strncmp(kind, "i4", STORE_KIND) || !strncmp(kind, "f4", STORE_KIND) ? 4 : !strncmp(kind, "f8", STORE_KIND) ? 8 : !strncmp(kind, "u1", STORE_KIND);
}

/* Walks the arrays. Returns the next offset, or 0 when the file is cut short. */
static size_t store_next(const store_t *store, size_t at, uint32_t *count) {
	if (store->size - at < STORE_HEAD) return 0;
	const char *kind = (const char *)store->data + at + STORE_NAME;
	memcpy(count, store->data + at + STORE_NAME + STORE_KIND, sizeof *count);
	size_t width = store_width(kind), bytes = (size_t)*count * width;
	bytes += -bytes % STORE_ALIGN;
	return !width || store->size - at - STORE_HEAD < bytes || store->data[at + STORE_NAME - 1] ? 0 : at + STORE_HEAD + bytes;
}

static bool store_read(store_t *store, const char *path, char error[CHARACTER_ERROR]) {
	*store = (store_t){0};
	FILE *file = fopen(path, "rb");
	if (!file) {
		snprintf(error, CHARACTER_ERROR, "Cannot open %s. Build the shared character body with the native character-base target", path);
		return false;
	}
	long size = fseek(file, 0, SEEK_END) ? -1 : ftell(file);
	rewind(file);
	bool good = size >= (long)sizeof STORE_MAGIC && (store->data = malloc((size_t)size)) && fread(store->data, 1, (size_t)size, file) == (size_t)size;
	fclose(file);
	store->size = good ? (size_t)size : 0;
	good = good && !memcmp(store->data, STORE_MAGIC, sizeof STORE_MAGIC);
	uint32_t count;
	for (size_t at = sizeof STORE_MAGIC; good && at < store->size; good = at != 0)
		at = store_next(store, at, &count);
	if (good) return true;
	store_free(store);
	snprintf(error, CHARACTER_ERROR, "%s is not a body file. Rebuild the shared character body with the native character-base target", path);
	return false;
}

static void store_free(store_t *store) {
	free(store->data);
	*store = (store_t){0};
}

static const void *store_get(const store_t *store, const char *name, const char *kind, int *count) {
	uint32_t n;
	*count = 0;
	for (size_t at = sizeof STORE_MAGIC, next; at < store->size; at = next) {
		next = store_next(store, at, &n);
		if (!next) return NULL;
		if (strncmp((const char *)store->data + at, name, STORE_NAME)) continue;
		if (strncmp((const char *)store->data + at + STORE_NAME, kind, STORE_KIND)) return NULL;
		*count = (int)n;
		return store->data + at + STORE_HEAD;
	}
	return NULL;
}

/* An array that must be there, with `want` values or any number of them when want is -1. */
static const void *store_need(const store_t *store, const char *name, const char *kind, int want, int *count, char error[CHARACTER_ERROR]) {
	int n;
	const void *data = store_get(store, name, kind, &n);
	if (data && (want < 0 || n == want)) {
		if (count) *count = n;
		return data;
	}
	snprintf(error, CHARACTER_ERROR, "The body file has no usable `%s`. Rebuild the shared character body with the native character-base target", name);
	return NULL;
}

static vec_t turn_apply(const turn_t *m, vec_t v) {
	vec_t out;
	for (int i = 0; i < 3; i++) out.at[i] = m->at[i][0] * v.x + m->at[i][1] * v.y + m->at[i][2] * v.z;
	return out;
}

static vec_t turn_back(const turn_t *m, vec_t v) {
	vec_t out;
	for (int i = 0; i < 3; i++) out.at[i] = m->at[0][i] * v.x + m->at[1][i] * v.y + m->at[2][i] * v.z;
	return out;
}

static turn_t turn_times(const turn_t *a, const turn_t *b) {
	turn_t out;
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 3; j++) out.at[i][j] = a->at[i][0] * b->at[0][j] + a->at[i][1] * b->at[1][j] + a->at[i][2] * b->at[2][j];
	return out;
}

static turn_t turn_times_back(const turn_t *a, const turn_t *b) {
	turn_t out;
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 3; j++) out.at[i][j] = a->at[i][0] * b->at[j][0] + a->at[i][1] * b->at[j][1] + a->at[i][2] * b->at[j][2];
	return out;
}

static turn_t turn_aim(vec_t from, vec_t to) {
	vec_t a = vec_scale(from, 1 / vec_length(from)), b = vec_scale(to, 1 / vec_length(to)), c = vec_cross(a, b);
	turn_t cross = {{{0, -c.z, c.y}, {c.z, 0, -c.x}, {-c.y, c.x, 0}}}, out = turn_times(&cross, &cross);
	double share = 1 / (1 + vec_dot(a, b));
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 3; j++) out.at[i][j] = (i == j) + cross.at[i][j] + out.at[i][j] * share;
	return out;
}

static turn_t turn_forward(double angle) {
	double c = cos(angle), s = sin(angle);
	return (turn_t){{{c, -s, 0}, {s, c, 0}, {0, 0, 1}}};
}

static vec_t turn_solve(const turn_t *m, vec_t v) {
	vec_t a = vec(m->at[0][0], m->at[1][0], m->at[2][0]), b = vec(m->at[0][1], m->at[1][1], m->at[2][1]), c = vec(m->at[0][2], m->at[1][2], m->at[2][2]);
	double whole = vec_dot(a, vec_cross(b, c));
	return vec(vec_dot(v, vec_cross(b, c)) / whole, vec_dot(a, vec_cross(v, c)) / whole, vec_dot(a, vec_cross(b, v)) / whole);
}

static vec_t bone_place(const bone_t *bone, vec_t v) { return vec_add(turn_apply(&bone->turn, v), bone->move); }
static vec_t bone_local(const bone_t *bone, vec_t v) { return turn_back(&bone->turn, vec_sub(v, bone->move)); }

/* Homogeneous 4x4 matrices, row after row. */
static void rig_bones(bone_t *bones, const double *values, int joints) {
	for (int j = 0; j < joints; j++, values += 16)
		for (int i = 0; i < 3; i++) {
			for (int k = 0; k < 3; k++) bones[j].turn.at[i][k] = values[4 * i + k];
			bones[j].move.at[i] = values[4 * i + 3];
		}
}

static bool rig_take(rig_t *rig, const store_t *store, char error[CHARACTER_ERROR]) {
	static const char *const TAKES[] = {"idle", "walk", "run", "jump", "jump-running"};
	int count, length;
	*rig = (rig_t){0};
	const int32_t *parents = store_need(store, "rig.parents", "i4", -1, &count, error);
	const char *names = store_need(store, "rig.names", "u1", -1, &length, error);
	if (!parents || !names || count < 1 || count > RIG_JOINTS) return parents && names ? character_fail(error, "The skeleton has too many joints") : false;
	rig->joints = count;
	for (int j = 0, k = 0, i = 0; i <= length; i++) {
		if (i == length || names[i] == '\n') { j++, k = 0; continue; }
		if (j >= count || k >= RIG_NAME - 1) return character_fail(error, "The skeleton has a name that does not fit");
		rig->names[j][k++] = names[i];
	}
	for (int j = 0; j < count; j++) {
		rig->parents[j] = parents[j];
		if (parents[j] >= j || parents[j] < -1) return character_fail(error, "A joint of the skeleton comes before its parent");
	}
	const double *bind = store_need(store, "rig.bind", "f8", count * 16, NULL, error);
	if (!bind) return false;
	rig_bones(rig->bind, bind, count);
	for (size_t t = 0; t < sizeof TAKES / sizeof *TAKES; t++) {
		char name[STORE_NAME];
		int values;
		snprintf(name, sizeof name, "rig.take.%s", TAKES[t]);
		const double *data = store_get(store, name, "f8", &values);
		if (!data) continue;
		if (values < count * 16 || values % (count * 16)) {
			rig_free(rig);
			return character_fail(error, "A body clip has an incomplete joint frame; rebuild the shared character body with the native character-base target");
		}
		char rate_name[STORE_NAME], loop_name[STORE_NAME], end_name[STORE_NAME];
		snprintf(rate_name, sizeof rate_name, "rig.fps.%s", TAKES[t]);
		snprintf(loop_name, sizeof loop_name, "rig.loop.%s", TAKES[t]);
		snprintf(end_name, sizeof end_name, "rig.includesLoopEnd.%s", TAKES[t]);
		int rates, loops, ends;
		const double *rate = store_get(store, rate_name, "f8", &rates);
		const int32_t *loop = store_get(store, loop_name, "i4", &loops), *end = store_get(store, end_name, "i4", &ends);
		if (!rate || rates != 1 || !isfinite(rate[0]) || rate[0] <= 0 || !loop || loops != 1 || (loop[0] != 0 && loop[0] != 1) ||
		    !end || ends != 1 || (end[0] != 0 && end[0] != 1)) {
			rig_free(rig);
			return character_fail(error, "The body file has incomplete clip timing; rebuild the shared character body with the native character-base target");
		}
		take_t *take = &rig->take[rig->takes];
		take->fps = rate[0];
		take->loop = loop[0] != 0;
		take->includes_loop_end = end[0] != 0;
		take->frames = values / (count * 16);
		take->pose = malloc(sizeof *take->pose * (size_t)take->frames);
		if (!take->pose) { rig_free(rig); return character_fail(error, "Out of memory"); }
		snprintf(take->name, sizeof take->name, "%s", TAKES[t]);
		for (int f = 0; f < take->frames; f++) rig_bones(take->pose[f], data + f * count * 16, count);
		rig->takes++;
	}
	if (rig_standing(rig)) return true;
	rig_free(rig);
	return character_fail(error, "The body file has no standing pose");
}

static bool rig_copy(rig_t *to, const rig_t *from) {
	*to = *from;
	to->takes = 0;
	for (int t = 0; t < from->takes; t++) {
		size_t bytes = sizeof *to->take[t].pose * (size_t)from->take[t].frames;
		if (!(to->take[t].pose = malloc(bytes))) { rig_free(to); return false; }
		memcpy(to->take[t].pose, from->take[t].pose, bytes);
		to->takes++;
	}
	return true;
}

static void rig_free(rig_t *rig) {
	for (int t = 0; t < rig->takes; t++) free(rig->take[t].pose);
	*rig = (rig_t){0};
}

static int rig_joint(const rig_t *rig, const char *name) {
	for (int j = 0; j < rig->joints; j++)
		if (!strcmp(rig->names[j], name)) return j;
	return -1;
}

static int rig_side(const rig_t *rig, bool left, const char *name) {
	char full[RIG_NAME * 2];
	snprintf(full, sizeof full, "%s%s", left ? "Left" : "Right", name);
	return rig_joint(rig, full);
}

static bool rig_under(const rig_t *rig, int joint, int root) {
	while (joint >= 0 && joint != root) joint = rig->parents[joint];
	return joint == root;
}

static const bone_t *rig_standing(const rig_t *rig) {
	for (int t = 0; t < rig->takes; t++)
		if (!strcmp(rig->take[t].name, "idle")) return rig->take[t].pose[0];
	return NULL;
}

static bool mesh_lists(list_t *lists, int *count, const store_t *store, const char *prefix, int vertices, char error[CHARACTER_ERROR]) {
	uint32_t n;
	*count = 0;
	for (size_t at = sizeof STORE_MAGIC, next; at < store->size; at = next) {
		next = store_next(store, at, &n);
		const char *name = (const char *)store->data + at;
		if (strncmp(name, prefix, strlen(prefix))) continue;
		name += strlen(prefix);
		if (n > MESH_LIST || *count == MESH_LISTS || strlen(name) >= RIG_NAME) return character_fail(error, "A list of the body file does not fit");
		list_t *list = &lists[(*count)++];
		*list = (list_t){.count = (int)n};
		strcpy(list->name, name);
		memcpy(list->at, store->data + at + STORE_HEAD, n * sizeof(int32_t));
		for (uint32_t i = 0; i < n; i++)
			if (list->at[i] < 0 || list->at[i] >= vertices) return character_fail(error, "A list of the body file names a missing vertex");
	}
	return true;
}

static bool mesh_take(mesh_t *mesh, const store_t *store, const char *fit, char error[CHARACTER_ERROR]) {
	static const char *const PARTS[] = {"starts", "joint", "weight", "point", "normal"};
	static const char *const KINDS[] = {"i4", "i4", "f4", "f4", "f4"};
	char name[CHARACTER_ERROR];
	const void *part[5];
	int counts[5], charts, joints, n;
	for (int i = 0; i < 5; i++) {
		snprintf(name, sizeof name, "%.24s.%s", fit, PARTS[i]);
		if (!(part[i] = store_need(store, name, KINDS[i], -1, &counts[i], error))) return false;
	}
	const int32_t *starts = part[0], *joint = part[1];
	const float *weight = part[2], *point = part[3], *normal = part[4];
	memset(mesh, 0, sizeof *mesh);
	mesh->vertices = n = counts[0] - 1;
	if (n < 1 || n > MESH_VERTICES || counts[2] != counts[1] || counts[3] != 3 * counts[1] || counts[4] != 3 * counts[1])
		return character_fail(error, "The base body does not fit");
	const double *chart = store_need(store, "mesh.chart", "f8", 2 * n, &charts, error);
	const float *shade = store_need(store, "mesh.shade", "f4", n, NULL, error);
	if (!chart || !shade || !store_need(store, "rig.parents", "i4", -1, &joints, error)) return false;
	for (int i = 0; i < n; i++) {
		vertex_t *v = &mesh->vertex[i];
		v->holds = starts[i + 1] - starts[i];
		if (starts[i] < 0 || v->holds < 1 || v->holds > MESH_HOLDS || starts[i + 1] > counts[1]) return character_fail(error, "The base body has a loose vertex");
		for (int k = 0; k < v->holds; k++) {
			int r = starts[i] + k;
			if (joint[r] < 0 || joint[r] >= joints) return character_fail(error, "The base body hangs on a missing joint");
			v->hold[k] = (hold_t){joint[r], weight[r], {point[3 * r], point[3 * r + 1], point[3 * r + 2]}, {normal[3 * r], normal[3 * r + 1], normal[3 * r + 2]}};
		}
		v->chart[0] = chart[2 * i];
		v->chart[1] = chart[2 * i + 1];
		v->shade = shade[i];
	}
	for (int g = 0; g < GROUPS; g++) {
		snprintf(name, sizeof name, "faces.%s", GROUP_NAMES[g]);
		const int32_t *faces = store_need(store, name, "i4", -1, &counts[0], error);
		if (!faces) return false;
		if (counts[0] % 3 || counts[0] / 3 > MESH_GROUP_FACES) return character_fail(error, "The base body has too many triangles");
		for (int i = 0; i < counts[0]; i++)
			if (faces[i] < 0 || faces[i] >= n) return character_fail(error, "A triangle of the base body has a missing vertex");
		mesh->faces[g] = counts[0] / 3;
		memcpy(mesh->face[g], faces, (size_t)counts[0] * sizeof(int32_t));
	}
	return mesh_lists(mesh->section, &mesh->sections, store, "section.", n, error) && mesh_lists(mesh->anchor, &mesh->anchors, store, "anchor.", n, error);
}

static const list_t *mesh_find(const list_t *lists, int count, const char *name) {
	for (int i = 0; i < count; i++)
		if (!strcmp(lists[i].name, name)) return &lists[i];
	return NULL;
}

static const list_t *mesh_section(const mesh_t *mesh, const char *name) { return mesh_find(mesh->section, mesh->sections, name); }
static const list_t *mesh_anchor(const mesh_t *mesh, const char *name) { return mesh_find(mesh->anchor, mesh->anchors, name); }

static const list_t *mesh_side(const mesh_t *mesh, const char *name, bool left) {
	char full[RIG_NAME * 2];
	snprintf(full, sizeof full, "%s%c", name, left ? 'L' : 'R');
	return mesh_section(mesh, full);
}

static void mesh_pose(const mesh_t *mesh, const bone_t *bones, vec_t *points, vec_t *normals) {
	for (int i = 0; i < mesh->vertices; i++) {
		const vertex_t *v = &mesh->vertex[i];
		vec_t p = {0}, n = {0};
		for (int k = 0; k < v->holds; k++) {
			const hold_t *h = &v->hold[k];
			p = vec_add(p, vec_scale(bone_place(&bones[h->joint], vec(h->point[0], h->point[1], h->point[2])), h->weight));
			n = vec_add(n, vec_scale(turn_apply(&bones[h->joint].turn, vec(h->normal[0], h->normal[1], h->normal[2])), h->weight));
		}
		points[i] = p;
		if (normals) normals[i] = vec_scale(n, 1 / vec_length(n));
	}
}

static void mesh_hold(mesh_t *mesh, int vertex, const bone_t *bones, const share_t *shares, int count, vec_t point, vec_t normal) {
	vertex_t *v = &mesh->vertex[vertex];
	v->holds = count;
	for (int k = 0; k < count; k++) {
		vec_t p = bone_local(&bones[shares[k].joint], point), n = turn_back(&bones[shares[k].joint].turn, normal);
		v->hold[k] = (hold_t){shares[k].joint, (float)shares[k].weight, {(float)p.x, (float)p.y, (float)p.z}, {(float)n.x, (float)n.y, (float)n.z}};
	}
}

static void mesh_used(const mesh_t *mesh, group_t group, bool *used) {
	for (int f = 0; f < mesh->faces[group]; f++)
		for (int k = 0; k < 3; k++) used[mesh->face[group][f][k]] = true;
}

typedef struct { vec_t place; int index; } spot_t;
static int mesh_spot_order(const void *a, const void *b) {
	const spot_t *p = a, *q = b;
	for (int k = 0; k < 3; k++)
		if (p->place.at[k] != q->place.at[k]) return p->place.at[k] < q->place.at[k] ? -1 : 1;
	return p->index - q->index;
}

static int mesh_weld(const vec_t *points, int count, int decimals, int *weld) {
	spot_t spots[MESH_VERTICES];
	double scale = pow(10, decimals);
	int found = 0;
	for (int i = 0; i < count; i++) {
		spots[i] = (spot_t){points[i], i};
		for (int k = 0; k < 3 && decimals >= 0; k++) spots[i].place.at[k] = nearbyint(points[i].at[k] * scale) / scale;
	}
	qsort(spots, (size_t)count, sizeof *spots, mesh_spot_order);
	for (int i = 0; i < count; i++) {
		const double *p = spots[i].place.at, *q = spots[i ? i - 1 : 0].place.at;
		found += !i || p[0] != q[0] || p[1] != q[1] || p[2] != q[2];
		weld[spots[i].index] = found - 1;
	}
	return found;
}

static bool mesh_compact(mesh_t *mesh, bool first, int *remap, char error[CHARACTER_ERROR]) {
	bool used[MESH_VERTICES] = {false};
	int own[MESH_VERTICES], to[MESH_VERTICES], count = 0;
	for (int g = 0; g < GROUPS; g++) mesh_used(mesh, g, used);
	for (int i = 0; i < mesh->vertices; i++) {
		own[i] = mesh->vertex[i].weld;
		to[i] = used[i] ? count++ : -1;
	}
	for (int s = 0; s < mesh->sections; s++)
		for (int k = 0; k < mesh->section[s].count; k++) {
			int *at = &mesh->section[s].at[k], copy = to[*at];
			for (int i = 0; i < mesh->vertices && to[*at] < 0; i++)
				if (used[i] && own[i] == own[*at]) {
					copy = to[i];
					if (first) break;
				}
			if (copy < 0) return character_fail(error, "A section of the body lost a station");
			*at = copy;
		}
	for (int a = 0; a < mesh->anchors; a++) {
		list_t old = mesh->anchor[a], *list = &mesh->anchor[a];
		list->count = 0;
		for (int i = 0; i < mesh->vertices; i++) {
			bool same = false;
			for (int k = 0; k < old.count && used[i]; k++) same |= own[old.at[k]] == own[i];
			if (!same) continue;
			if (list->count == MESH_LIST) return character_fail(error, "A mark of the face has too many copies");
			list->at[list->count++] = to[i];
		}
	}
	for (int g = 0; g < GROUPS; g++)
		for (int f = 0; f < mesh->faces[g]; f++)
			for (int k = 0; k < 3; k++) mesh->face[g][f][k] = to[mesh->face[g][f][k]];
	for (int i = 0; i < mesh->vertices; i++) {
		if (used[i]) mesh->vertex[to[i]] = mesh->vertex[i];
		if (remap) remap[i] = to[i];
	}
	mesh->vertices = count;
	return true;
}

static bool mesh_add_face(mesh_t *mesh, group_t group, int a, int b, int c, char error[CHARACTER_ERROR]) {
	if (mesh->faces[group] == MESH_GROUP_FACES) return character_fail(error, "The body has too many triangles");
	int *face = mesh->face[group][mesh->faces[group]++];
	face[0] = a, face[1] = b, face[2] = c;
	return true;
}
#endif
