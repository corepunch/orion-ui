/* A human body lofted through the cross-sections of an XML file, with the head of basemesh on top.
   <model plugin="humanoid" src="human.xml"/>   The format is explained in characters/humanoid/human.xml.
   Only the left side is written. The right side is the same call with mesh->side = -1. */
#include "../../model_plugin.h"
#include <orion/math/math3d.h>
#include <libxml/parser.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "head.h"

#define CM .01f
#define RING HEAD_RING          /* corners of a torso section: the open edge of the head */
#define SECTIONS 24
#define RING_MAX (6 + 2 * SECTIONS)
#define VERTICES 8192
#define JOINT_BLEND .4f         /* of a bone's length, over which skin passes from one bone to the next */
#define TOE_BLEND 4             /* cm */
#define PATH_SIZE 2048
#define COUNT(a) ((int)(sizeof(a) / sizeof *(a)))

enum { TORSO, ARM, HAND, LEG, FOOT, GROUPS };
enum { HIPS, SPINE, CHEST, NECK, HEAD, SPINE_JOINTS };
enum { COLLAR, SHOULDER, ELBOW, WRIST, HIP, KNEE, ANKLE, TOE, SIDE_JOINTS };
#define LEFT SPINE_JOINTS
#define JOINTS (SPINE_JOINTS + 2 * SIDE_JOINTS)

static const char *const group_names[GROUPS] = {"torso", "arm", "hand", "leg", "foot"};
static const struct { const char *name, *key; int group, parent; } joint_info[LEFT + SIDE_JOINTS] = { /* named as in Mixamo's rig */
	{"Hips", "hips", TORSO, -1}, {"Spine", "spine", TORSO, HIPS}, {"Spine2", "chest", TORSO, SPINE}, {"Neck", "neck", TORSO, CHEST}, {"Head", NULL, TORSO, NECK},
	{"Shoulder", "collar", ARM, CHEST}, {"Arm", "shoulder", ARM, LEFT + COLLAR}, {"ForeArm", "elbow", ARM, LEFT + SHOULDER}, {"Hand", "wrist", ARM, LEFT + ELBOW},
	{"UpLeg", "hip", LEG, HIPS}, {"Leg", "knee", LEG, LEFT + HIP}, {"Foot", "ankle", LEG, LEFT + KNEE}, {"ToeBase", "toe", LEG, LEFT + ANKLE},
};

typedef struct { float at, width, depth, z, round; } section_t;
typedef struct {
	section_t section[GROUPS][SECTIONS];
	int count[GROUPS], armpit, shoulders;
	vec3 joint[LEFT + SIDE_JOINTS];
	float hand, head_scale, height, color[3];
} human_t;

typedef struct { int from, to; float weight; } hold_t; /* weight of `to`; the rest holds to `from` */
typedef struct {
	scener_model_vertex_t vertex[VERTICES];
	uint32_t triangle[VERTICES * 2][3];
	int vertices, triangles, side;
} mesh_t;

static char error[512];
#define FAIL(...) (snprintf(error, sizeof error, __VA_ARGS__), false)

/* Reading */

static float clamp01(float v) { return fminf(fmaxf(v, 0), 1); }

static bool numbers(xmlNodePtr n, const char *key, float *out, int count) {
	char *text = (char *)xmlGetProp(n, BAD_CAST key), *at = text, *end;
	int got = 0;
	for (; at && got < count; got++, at = end) { out[got] = strtof(at, &end); if (end == at || !isfinite(out[got])) break; }
	bool good = got == count && !at[strspn(at, " ")];
	xmlFree(text);
	return good || FAIL("line %ld: <%s> needs %s with %d number%s", xmlGetLineNo(n), (const char *)n->name, key, count, count > 1 ? "s" : "");
}

static bool number(xmlNodePtr n, const char *key, float *out) { return !xmlHasProp(n, BAD_CAST key) || numbers(n, key, out, 1); }

static xmlNodePtr child(xmlNodePtr n, const char *name) {
	for (n = xmlFirstElementChild(n); n; n = xmlNextElementSibling(n)) if (xmlStrEqual(n->name, BAD_CAST name)) return n;
	return NULL;
}

static bool read_group(human_t *h, xmlNodePtr root, int group) {
	const bool level = group == TORSO || group == FOOT;
	xmlNodePtr top = child(root, group_names[group]), joints = top ? child(top, "joints") : NULL;
	if (!top) return FAIL("<character> needs <%s>", group_names[group]);
	for (int j = 0; j < COUNT(joint_info); j++) if (joint_info[j].group == group && joint_info[j].key) {
		if (!joints) return FAIL("<%s> needs <joints>", group_names[group]);
		if (!numbers(joints, joint_info[j].key, &h->joint[j].x, 3)) return false;
	}
	for (xmlNodePtr n = xmlFirstElementChild(top); n; n = xmlNextElementSibling(n)) if (xmlStrEqual(n->name, BAD_CAST "section")) {
		const int i = h->count[group];
		if (i == SECTIONS) return FAIL("<%s> has more than %d sections", group_names[group], SECTIONS);
		section_t *s = &h->section[group][i];
		s->round = 1;
		if (!numbers(n, level ? "y" : "at", &s->at, 1) || !numbers(n, "width", &s->width, 1) || !numbers(n, "depth", &s->depth, 1) ||
			!number(n, "z", &s->z) || !number(n, "round", &s->round)) return false;
		if (s->width <= 0 || s->depth <= 0) return FAIL("line %ld: width and depth are above 0", xmlGetLineNo(n));
		if (i && (group == FOOT ? s->at >= s[-1].at : s->at <= s[-1].at)) return FAIL("line %ld: the sections of <%s> are out of order", xmlGetLineNo(n), group_names[group]);
		xmlChar *id = xmlGetProp(n, BAD_CAST "id");
		if (group == TORSO && xmlStrEqual(id, BAD_CAST "armpit")) h->armpit = i;
		if (group == TORSO && xmlStrEqual(id, BAD_CAST "shoulders")) h->shoulders = i;
		xmlFree(id);
		h->count[group]++;
	}
	return h->count[group] > 1 || FAIL("<%s> needs two sections or more", group_names[group]);
}

static bool read_human(human_t *h, xmlNodePtr root) {
	*h = (human_t){.armpit = -1, .shoulders = -1, .head_scale = 1};
	if (!root || !xmlStrEqual(root->name, BAD_CAST "character")) return FAIL("the file needs a <character>");
	for (int g = 0; g < GROUPS; g++) if (!read_group(h, root, g)) return false;
	xmlNodePtr head = child(root, "head");
	if (!head) return FAIL("<character> needs <head>");
	if (!numbers(head, "y", &h->joint[HEAD].y, 1) || !number(head, "z", &h->joint[HEAD].z) || !number(head, "scale", &h->head_scale) ||
		!numbers(child(root, "hand"), "length", &h->hand, 1) || !number(root, "height", &h->height)) return false;
	if (h->armpit < 0 || h->shoulders <= h->armpit) return FAIL("<torso> needs the sections armpit and shoulders, in that order");
	if (h->height < 0 || h->head_scale <= 0 || h->hand <= 0) return FAIL("height, head scale and hand length are above 0");
	unsigned rgb = 0xcccccc;
	char *color = (char *)xmlGetProp(root, BAD_CAST "color");
	const bool good = !color || sscanf(color, "#%6x", &rgb) == 1;
	xmlFree(color);
	for (int i = 0; i < 3; i++) h->color[i] = powf((float)(rgb >> (16 - 8 * i) & 255) / 255, 2.2f);
	return good || FAIL("color is #rrggbb");
}

/* Lofting */

static void set_hold(mesh_t *m, uint32_t v, hold_t hold) {
	const int from = hold.weight < 1 ? hold.from : hold.to, to = hold.weight > 0 && hold.to != from ? hold.to : -1, right = m->side < 0 ? SIDE_JOINTS : 0;
	scener_model_vertex_t *at = &m->vertex[v];
	at->joint[0] = (uint16_t)(from + (from < LEFT ? 0 : right));
	at->joint[1] = (uint16_t)(to < 0 ? 0 : to + (to < LEFT ? 0 : right));
	at->weight[1] = to < 0 ? 0 : hold.weight;
	at->weight[0] = 1 - at->weight[1];
}

static uint32_t add_vertex(mesh_t *m, vec3 p, hold_t hold) {
	if (m->vertices == VERTICES) return 0; /* unreachable: SECTIONS bounds the mesh */
	m->vertex[m->vertices] = (scener_model_vertex_t){.position = {p.x * (float)m->side, p.y, p.z}, .shade = 1};
	set_hold(m, (uint32_t)m->vertices, hold);
	return (uint32_t)m->vertices++;
}

static void add_triangle(mesh_t *m, uint32_t a, uint32_t b, uint32_t c) {
	uint32_t *t = m->triangle[m->triangles++];
	t[0] = a; t[1] = m->side < 0 ? c : b; t[2] = m->side < 0 ? b : c;
}

/* The corners of a section round the direction `along`, from `first` on. */
static void add_ring(mesh_t *m, uint32_t *ring, int n, vec3 centre, vec3 first, vec3 along, float across, float other, float round, hold_t hold) {
	const vec3 second = vcross(along, first);
	for (int k = 0; k < n; k++) {
		const float turn = radians_from_degrees(360.f * (float)k / (float)n), c = cosf(turn), s = sinf(turn);
		const float reach = round + (1 - round) / fmaxf(fabsf(c), fabsf(s));
		ring[k] = add_vertex(m, vadd(centre, vadd(vscale(first, c * reach * across / 2), vscale(second, s * reach * other / 2))), hold);
	}
}

static void bridge(mesh_t *m, const uint32_t *from, const uint32_t *to, int n) {
	for (int k = 0, next = 1; k < n; k++, next = (k + 1) % n) {
		add_triangle(m, from[k], from[next], to[next]);
		add_triangle(m, from[k], to[next], to[k]);
	}
}

static void close_ring(mesh_t *m, const uint32_t *ring, int n, hold_t hold) {
	vec3 sum = {0};
	for (int k = 0; k < n; k++) { const float *p = m->vertex[ring[k]].position; sum = vadd(sum, v3(p[0] * (float)m->side, p[1], p[2])); }
	const uint32_t middle = add_vertex(m, vscale(sum, 1.f / (float)n), hold);
	for (int k = 0; k < n; k++) add_triangle(m, ring[k], ring[(k + 1) % n], middle);
}

/* A place on a chain of bones, in joints: 1.5 is half way from the second joint to the third. */
static vec3 chain_point(const vec3 *joint, int count, float t) {
	const int i = (int)fminf(fmaxf(t, 0), (float)count - 2);
	return lerp(joint[i], joint[i + 1], t - (float)i);
}

static hold_t chain_hold(int parent, int first, int count, float t) {
	const int i = (int)fminf(fmaxf(roundf(t), 0), (float)count - 1);
	return (hold_t){i ? first + i - 1 : parent, first + i, clamp01((t - (float)i) / JOINT_BLEND + .5f)};
}

static void add_head(mesh_t *m, const human_t *h) {
	for (int i = 0; i < HEAD_VERTICES; i++) {
		const int16_t *p = head_vertices[i];
		add_vertex(m, vadd(h->joint[HEAD], vscale(v3(p[0], p[1], p[2]), CM * h->head_scale)), (hold_t){NECK, HEAD, i < RING ? .5f : 1});
	}
	for (int i = 0; i < HEAD_TRIANGLES; i++) add_triangle(m, head_triangles[i][0], head_triangles[i][1], head_triangles[i][2]);
}

static void add_torso(mesh_t *m, const human_t *h, uint32_t ring[SECTIONS][RING]) {
	const uint32_t hole[] = {2, 3, RING - 4, RING - 3}; /* the sides of the torso, where the arms grow out */
	static const uint32_t neck[RING] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
	const int count = h->count[TORSO];
	for (int i = 0; i < count; i++) {
		const section_t *s = &h->section[TORSO][i];
		int j = HIPS;
		while (j < NECK && s->at >= h->joint[j + 1].y) j++;
		const float t = (float)j + (s->at - h->joint[j].y) / (h->joint[j + 1].y - h->joint[j].y);
		add_ring(m, ring[i], RING, v3(0, s->at, s->z), v3(0, 0, 1), v3(0, 1, 0), s->depth, s->width, s->round, chain_hold(HIPS, HIPS, SPINE_JOINTS, t));
		if (!i) continue;
		if (i <= h->armpit || i > h->shoulders) { bridge(m, ring[i - 1], ring[i], RING); continue; }
		for (uint32_t k = 0; k < RING; k++) if (k != hole[0] && k != hole[1] && k != hole[2] && k != hole[3]) {
			const uint32_t next = (k + 1) % RING;
			add_triangle(m, ring[i - 1][k], ring[i - 1][next], ring[i][next]);
			add_triangle(m, ring[i - 1][k], ring[i][next], ring[i][k]);
		}
	}
	bridge(m, ring[count - 1], neck, RING);
}

/* A corner of the torso as the side being built sees it. */
static uint32_t torso_corner(const mesh_t *m, const uint32_t *ring, int k) { return ring[m->side < 0 ? (RING - k) % RING : k]; }

static void add_arm(mesh_t *m, const human_t *h, uint32_t torso[SECTIONS][RING]) {
	uint32_t last[RING_MAX], ring[RING_MAX];
	int n = 0;
	last[n++] = torso_corner(m, torso[h->shoulders], 3);
	for (int i = h->shoulders; i >= h->armpit; i--) last[n++] = torso_corner(m, torso[i], 2);
	last[n++] = torso_corner(m, torso[h->armpit], 3);
	for (int i = h->armpit; i <= h->shoulders; i++) last[n++] = torso_corner(m, torso[i], 4);
	for (int k = 0; k < n; k++) set_hold(m, last[k], (hold_t){CHEST, LEFT + SHOULDER, .35f});
	const vec3 *joint = &h->joint[LEFT + SHOULDER];
	const vec3 upper = vnorm(vsub(joint[1], joint[0])), lower = vnorm(vsub(joint[2], joint[1]));
	const vec3 chain[] = {joint[0], joint[1], joint[2], vadd(joint[2], vscale(lower, h->hand))};
	hold_t hold = {0};
	for (int g = ARM; g <= HAND; g++) for (int i = 0; i < h->count[g]; i++) {
		const section_t *s = &h->section[g][i];
		const float t = s->at + (g == HAND ? 2 : 0);
		const vec3 along = vnorm(lerp(upper, lower, clamp01(t - .5f))), up = vnorm(vcross(v3(0, 0, 1), along));
		hold = chain_hold(LEFT + COLLAR, LEFT + SHOULDER, 3, t);
		add_ring(m, ring, n, vadd(chain_point(chain, COUNT(chain), t), v3(0, 0, s->z)), up, along, s->width, s->depth, s->round, hold);
		bridge(m, last, ring, n);
		memcpy(last, ring, sizeof last);
	}
	close_ring(m, last, n, hold);
}

/* Half of the lowest torso section and the point between the legs make the top of a leg. */
static void add_leg(mesh_t *m, const human_t *h, const uint32_t *torso, uint32_t fork) {
	enum { N = RING / 2 + 2 };
	uint32_t last[N] = {fork}, ring[N];
	for (int k = 1; k < N; k++) last[k] = torso_corner(m, torso, N - 1 - k);
	for (int k = 2; k < N - 1; k++) set_hold(m, last[k], (hold_t){HIPS, LEFT + HIP, .5f});
	const vec3 *joint = &h->joint[LEFT + HIP], ankle = joint[2];
	for (int g = LEG; g <= FOOT; g++) for (int i = 0; i < h->count[g]; i++) {
		const section_t *s = &h->section[g][i];
		const vec3 centre = vadd(g == LEG ? chain_point(joint, 3, s->at) : v3(ankle.x, s->at, ankle.z), v3(0, 0, s->z));
		add_ring(m, ring, N, centre, v3(-1, 0, 0), v3(0, -1, 0), s->width, s->depth, s->round, chain_hold(HIPS, LEFT + HIP, 3, g == LEG ? s->at : 3));
		for (int k = 0; g == FOOT && k < N; k++)
			set_hold(m, ring[k], (hold_t){LEFT + ANKLE, LEFT + TOE, clamp01((m->vertex[ring[k]].position[2] - joint[3].z) / TOE_BLEND + .5f)});
		bridge(m, last, ring, N);
		memcpy(last, ring, sizeof last);
	}
	close_ring(m, last, N, (hold_t){LEFT + ANKLE, LEFT + TOE, 0});
}

static void add_normals(mesh_t *m) {
	#define AT(v) ((vec3 *)m->vertex[v].position)
	#define NORMAL(v) ((vec3 *)m->vertex[v].normal)
	for (int i = 0; i < m->triangles; i++) {
		const uint32_t *t = m->triangle[i];
		const vec3 face = vcross(vsub(*AT(t[1]), *AT(t[0])), vsub(*AT(t[2]), *AT(t[0])));
		for (int k = 0; k < 3; k++) *NORMAL(t[k]) = vadd(*NORMAL(t[k]), face);
	}
	for (int v = 0; v < m->vertices; v++) *NORMAL(v) = vnorm(*NORMAL(v));
}

static void make_mesh(mesh_t *m, const human_t *h) {
	uint32_t torso[SECTIONS][RING];
	m->side = 1;
	add_head(m, h); /* first, for the torso ends in its first corners */
	add_torso(m, h, torso);
	const section_t *s = &h->section[TORSO][0];
	const uint32_t fork = add_vertex(m, v3(0, s->at, s->z), (hold_t){HIPS, HIPS, 0});
	for (m->side = 1; m->side >= -1; m->side -= 2) { add_arm(m, h, torso); add_leg(m, h, torso[0], fork); }
	add_normals(m);
}

/* Scener */

static void emit(const scener_model_builder_t *b, const human_t *h, mesh_t *m) {
	float top = 0;
	for (int v = 0; v < m->vertices; v++) top = fmaxf(top, m->vertex[v].position[1]);
	const float scale = CM * (h->height > 0 ? h->height / top : 1);
	for (int j = 0; j < JOINTS; j++) {
		const bool right = j >= LEFT + SIDE_JOINTS;
		const int from = right ? j - SIDE_JOINTS : j, up = joint_info[from].parent;
		const vec3 move = vmul(up < 0 ? h->joint[from] : vsub(h->joint[from], h->joint[up]), v3(right ? -scale : scale, scale, scale));
		b->joint(b->context, &(scener_model_joint_t){right && up >= LEFT ? up + SIDE_JOINTS : up, {move.x, move.y, move.z}, {0, 0, 0, 1}, {1, 1, 1}, NULL});
	}
	for (int v = 0; v < m->vertices; v++) *AT(v) = vscale(*AT(v), scale);
	b->part(b->context, &(scener_model_part_t){m->vertex, m->triangle[0], m->vertices, m->triangles, -1, {h->color[0], h->color[1], h->color[2]}, .8f, 0, false, false});
}

/* `xml` holds the character itself and takes the place of the file: the panel's unsaved draft. */
static const char *build(const scener_model_builder_t *b) {
	const char *src = b->attribute(b->context, "src", ""), *xml = b->attribute(b->context, "xml", "");
	char path[PATH_SIZE];
	if (!src[0] && !xml[0]) return "humanoid needs src, the path of a character XML file";
	snprintf(path, sizeof path, "%s%s%s", src[0] == '/' ? "" : b->folder, src[0] == '/' || !b->folder[0] ? "" : "/", src);
	const int quiet = XML_PARSE_NONET | XML_PARSE_NOERROR | XML_PARSE_NOWARNING;
	xmlDocPtr doc = xml[0] ? xmlReadMemory(xml, (int)strlen(xml), NULL, NULL, quiet) : xmlReadFile(path, NULL, quiet);
	if (!doc) { FAIL("cannot read %.400s as XML", xml[0] ? "the draft" : path); return error; }
	human_t human;
	const bool good = read_human(&human, xmlDocGetRootElement(doc));
	xmlFreeDoc(doc);
	if (!good) return error;
	mesh_t *mesh = calloc(1, sizeof *mesh);
	if (!mesh) return "out of memory";
	make_mesh(mesh, &human);
	emit(b, &human, mesh);
	free(mesh);
	return NULL;
}

SCENER_MODEL_API const scener_model_plugin_t *scener_get_model_plugin(void) {
	static const scener_model_plugin_t plugin = {SCENER_MODEL_ABI, "humanoid", build};
	return &plugin;
}
