/* A human body lofted through the cross-sections of an XML file, with the head of basemesh on top.
   <model plugin="humanoid" src="human.xml"/>   The schema below is the file format; docs/humanoid-format.md is made from it. */
#include <scener/mesh.h>
#include <scener/schema.h>
#include <stdlib.h>
#include <string.h>
#include "head.h"

#define CM .01f
#define HEAD_UNIT .01f          /* cm to one unit of head.h */
#define RING HEAD_RING          /* corners of a torso section: the open edge of the head */
#define LEG_RING (RING / 2 + 2) /* half a torso section, its two middle corners and the fork */
#define SECTIONS 24
#define JOINT_BLEND .4f
#define TOE_BLEND 4             /* cm */

/* The joints of the middle, then those of the left side; those of the right side follow in the same order. */
enum { HIPS, SPINE, CHEST, NECK, HEAD, COLLAR, SHOULDER, ELBOW, WRIST, HIP, KNEE, ANKLE, TOE, WRITTEN_JOINTS };
#define LEFT COLLAR
#define SIDE_JOINTS (WRITTEN_JOINTS - LEFT)
#define JOINTS (WRITTEN_JOINTS + SIDE_JOINTS)

static const struct { const char *name; int parent; } rig[WRITTEN_JOINTS] = { /* named as in Mixamo's rig */
	{"Hips", -1}, {"Spine", HIPS}, {"Spine2", SPINE}, {"Neck", CHEST}, {"Head", NECK},
	{"Shoulder", CHEST}, {"Arm", COLLAR}, {"ForeArm", SHOULDER}, {"Hand", ELBOW}, {"UpLeg", HIPS}, {"Leg", HIP}, {"Foot", KNEE}, {"ToeBase", ANKLE},
};

typedef struct { char id[24]; float at, width, depth, z, round; } section_t;
typedef struct { section_t section[SECTIONS]; int count; } part_t;
typedef struct {
	char name[64];
	float height, color[3], hand_length, head_scale;
	vec3 joint[WRITTEN_JOINTS];
	part_t torso, arm, hand, leg, foot;
} human_t;

/* The file */

#define SECTION_FIELDS(place_, help_, high_) { \
	SCENER_TEXT(section_t, id, "id", "Its name", .optional = true), \
	SCENER_NUMBER(section_t, at, place_, help_, .high = high_, .step = .01f), \
	SCENER_NUMBER(section_t, width, "width", "From side to side, cm", .low = .5f, .high = 80), \
	SCENER_NUMBER(section_t, depth, "depth", "From front to back, cm", .low = .5f, .high = 80), \
	SCENER_NUMBER(section_t, z, "z", "How far its middle lies forward, cm", .low = -30, .high = 30, .optional = true), \
	SCENER_NUMBER(section_t, round, "round", "1 is an ellipse, 0 a box", .high = 1, .step = .01f, .optional = true, .fallback = 1), \
	{0}}
static const scener_field_t level_fields[] = SECTION_FIELDS("y", "Height above the floor, cm", 250);
static const scener_field_t limb_fields[] = SECTION_FIELDS("at", "Place on the limb, in joints: 0 shoulder or hip, 1 elbow or knee, 2 wrist or ankle", 2);
static const scener_field_t hand_section_fields[] = SECTION_FIELDS("at", "0 at the wrist, 1 at the fingertips", 1);
#define SECTION(fields_) {"section", "A cross-section.", fields_, sizeof(section_t)}
static const scener_schema_t level = SECTION(level_fields), limb = SECTION(limb_fields), hand_section = SECTION(hand_section_fields);

#define JOINT(index_, name_, help_) SCENER_POINT(human_t, joint[index_], name_, help_)
static const scener_field_t torso_joint_fields[] = {
	JOINT(HIPS, "hips", "x y z, cm"), JOINT(SPINE, "spine", "Above the hips"), JOINT(CHEST, "chest", "Above the spine"), JOINT(NECK, "neck", "Above the chest"), {0}};
static const scener_field_t arm_joint_fields[] = {
	JOINT(COLLAR, "collar", "x y z of the left side, cm"), JOINT(SHOULDER, "shoulder", ""), JOINT(ELBOW, "elbow", ""), JOINT(WRIST, "wrist", ""), {0}};
static const scener_field_t leg_joint_fields[] = {
	JOINT(HIP, "hip", "x y z of the left side, cm"), JOINT(KNEE, "knee", ""), JOINT(ANKLE, "ankle", ""), JOINT(TOE, "toe", "Where the foot bends"), {0}};
#define JOINTS_OF(fields_) {"joints", "Where its bones start.", fields_, sizeof(human_t)}
static const scener_schema_t torso_joints = JOINTS_OF(torso_joint_fields), arm_joints = JOINTS_OF(arm_joint_fields), leg_joints = JOINTS_OF(leg_joint_fields);

#define SECTIONS_OF(part_, schema_, help_, order_) SCENER_LIST(human_t, part_.section, part_.count, schema_, help_, .least = 2, .order = order_)
static const scener_field_t torso_fields[] = {SCENER_GROUP(&torso_joints), SECTIONS_OF(torso, &level, "From the crotch up to the neck", "y"), {0}};
static const scener_field_t arm_fields[] = {SCENER_GROUP(&arm_joints), SECTIONS_OF(arm, &limb, "From the shoulder to the wrist", "at"), {0}};
static const scener_field_t hand_fields[] = {
	SCENER_NUMBER(human_t, hand_length, "length", "From the wrist to the fingertips, cm", .low = 1, .high = 40), SECTIONS_OF(hand, &hand_section, "From the wrist to the fingertips", "at"), {0}};
static const scener_field_t leg_fields[] = {SCENER_GROUP(&leg_joints), SECTIONS_OF(leg, &limb, "From the hip to the ankle", "at"), {0}};
static const scener_field_t foot_fields[] = {SECTIONS_OF(foot, &level, "From the ankle down to the sole. z counts from the ankle", "-y"), {0}};
static const scener_field_t head_fields[] = {
	SCENER_NUMBER(human_t, joint[HEAD].y, "y", "Height of the chin, cm", .low = 20, .high = 250),
	SCENER_NUMBER(human_t, joint[HEAD].z, "z", "How far it lies forward, cm", .low = -30, .high = 30, .optional = true),
	SCENER_NUMBER(human_t, head_scale, "scale", "1 is 28 cm from chin to crown", .low = .3f, .high = 3, .step = .01f, .optional = true, .fallback = 1), {0}};

#define PART(name_, help_) {#name_, help_, name_##_fields, sizeof(human_t)}
static const scener_schema_t torso = PART(torso, "The trunk. Each arm grows out of it between the sections `armpit` and `shoulders`, which it must have.");
static const scener_schema_t arm = PART(arm, "The left arm."), hand = PART(hand, "The left hand."), leg = PART(leg, "The left leg."), foot = PART(foot, "The left foot.");
static const scener_schema_t head = PART(head, "The head, which is a finished mesh.");
static const scener_field_t human_fields[] = {
	SCENER_TEXT(human_t, name, "name", "Whose body it is", .optional = true),
	SCENER_NUMBER(human_t, height, "height", "Scales the whole figure to this, cm. 0 leaves it as its sections make it", .high = 300, .step = .5f, .optional = true),
	SCENER_COLOR(human_t, color, "color", "Of the skin"),
	SCENER_GROUP(&torso), SCENER_GROUP(&arm), SCENER_GROUP(&hand), SCENER_GROUP(&leg), SCENER_GROUP(&foot), SCENER_GROUP(&head), {0}};
static const scener_schema_t human = {"character", "A human figure. Centimetres, Y up, front +Z, its left at +X. Only the left side is written; the right mirrors it.", human_fields, sizeof(human_t)};

/* The body */

static int find_section(const part_t *p, const char *id) {
	for (int i = 0; i < p->count; i++) if (!strcmp(p->section[i].id, id)) return i;
	return -1;
}

static station_t station(const section_t *s, vec3 centre, vec3 first, vec3 along, skin_t skin) {
	return (station_t){vadd(centre, v3(0, 0, s->z)), first, along, s->width, s->depth, s->round, skin};
}

static ring_t add_head(mesh_t *m, const human_t *h) {
	ring_t neck = {0};
	for (int i = 0; i < HEAD_VERTICES; i++) {
		const int16_t *p = head_vertices[i];
		const uint32_t v = mesh_vertex(m, vadd(h->joint[HEAD], vscale(v3(p[0], p[1], p[2]), HEAD_UNIT * h->head_scale)), (skin_t){NECK, HEAD, i < RING ? .5f : 1});
		if (i < RING) ring_add(&neck, v);
	}
	for (int i = 0; i < HEAD_TRIANGLES; i++) mesh_triangle(m, head_triangles[i][0], head_triangles[i][1], head_triangles[i][2]);
	return neck;
}

/* Corners run from the front round by the left: 3 is the left side and 9 the right. The sides stay open where the arms grow out. */
static void add_torso(mesh_t *m, const human_t *h, const ring_t *neck, int armpit, int shoulders, ring_t rings[SECTIONS]) {
	static const int carriers[] = {HIPS, HIPS, SPINE, CHEST, NECK, HEAD};
	for (int i = 0; i < h->torso.count; i++) {
		const section_t *s = &h->torso.section[i];
		station_t level_station = station(s, v3(0, s->at, 0), v3(0, 0, 1), v3(0, 1, 0), path_skin(carriers, 5, path_place_at_height(h->joint, 5, s->at), JOINT_BLEND));
		level_station.width = s->depth; level_station.depth = s->width; /* its first corner looks forward */
		rings[i] = mesh_ring(m, &level_station, RING);
		if (!i) continue;
		if (i <= armpit || i > shoulders) { mesh_bridge(m, &rings[i - 1], &rings[i]); continue; }
		mesh_bridge_sides(m, &rings[i - 1], &rings[i], 4, 4);
		mesh_bridge_sides(m, &rings[i - 1], &rings[i], 10, 4);
	}
	mesh_bridge(m, &rings[h->torso.count - 1], neck);
}

static uint32_t corner(const mesh_t *m, const ring_t *ring, int k) { return ring->at[m->mirror ? (RING - k) % RING : k]; }

/* Round the hole from its top: down the front and up the back. */
static ring_t arm_hole(const mesh_t *m, const ring_t *torso_rings, int armpit, int shoulders) {
	ring_t hole = {0};
	ring_add(&hole, corner(m, &torso_rings[shoulders], 3));
	for (int i = shoulders; i >= armpit; i--) ring_add(&hole, corner(m, &torso_rings[i], 2));
	ring_add(&hole, corner(m, &torso_rings[armpit], 3));
	for (int i = armpit; i <= shoulders; i++) ring_add(&hole, corner(m, &torso_rings[i], 4));
	return hole;
}

static void add_arm(mesh_t *m, const human_t *h, ring_t hole) {
	static const int carriers[] = {COLLAR, SHOULDER, ELBOW, WRIST};
	const vec3 *joint = &h->joint[SHOULDER], upper = vnorm(vsub(joint[1], joint[0])), lower = vnorm(vsub(joint[2], joint[1]));
	const vec3 path[] = {joint[0], joint[1], joint[2], vadd(joint[2], vscale(lower, h->hand_length))};
	station_t stations[2 * SECTIONS];
	int count = 0;
	for (int i = 0; i < h->arm.count + h->hand.count; i++) {
		const bool is_hand = i >= h->arm.count;
		const section_t *s = is_hand ? &h->hand.section[i - h->arm.count] : &h->arm.section[i];
		const float place = s->at + (is_hand ? 2 : 0);
		const vec3 along = vnorm(lerp(upper, lower, fminf(fmaxf(place - .5f, 0), 1)));
		stations[count++] = station(s, path_point(path, 4, place), vnorm(vcross(v3(0, 0, 1), along)), along, path_skin(carriers, 3, place, JOINT_BLEND));
	}
	mesh_skin(m, &hole, 0, hole.count, (skin_t){CHEST, SHOULDER, .35f});
	const ring_t tips = mesh_loft(m, &hole, 0, stations, count);
	mesh_cap(m, &tips);
}

/* Half of the lowest torso section and the fork between the legs make the top of a leg, from the inside round by the back. */
static ring_t leg_top(const mesh_t *m, const ring_t *crotch, uint32_t fork) {
	ring_t top = {0};
	ring_add(&top, fork);
	for (int k = RING / 2; k >= 0; k--) ring_add(&top, corner(m, crotch, k));
	return top;
}

static void add_leg(mesh_t *m, const human_t *h, ring_t top) {
	static const int carriers[] = {HIPS, HIP, KNEE, ANKLE};
	const vec3 *joint = &h->joint[HIP], ankle = h->joint[ANKLE], inward = v3(-1, 0, 0), down = v3(0, -1, 0);
	station_t stations[SECTIONS];
	for (int i = 0; i < h->leg.count; i++) {
		const section_t *s = &h->leg.section[i];
		stations[i] = station(s, path_point(joint, 3, s->at), inward, down, path_skin(carriers, 3, s->at, JOINT_BLEND));
	}
	mesh_skin(m, &top, 2, LEG_RING - 3, (skin_t){HIPS, HIP, .5f});
	ring_t last = mesh_loft(m, &top, 0, stations, h->leg.count);
	for (int i = 0; i < h->foot.count; i++) {
		const section_t *s = &h->foot.section[i];
		const station_t at = station(s, v3(ankle.x, s->at, ankle.z), inward, down, (skin_t){ANKLE, ANKLE, 0});
		const ring_t ring = mesh_loft(m, &last, 0, &at, 1);
		for (int k = 0; k < ring.count && !m->failed; k++)
			mesh_skin(m, &ring, k, 1, (skin_t){ANKLE, TOE, fminf(fmaxf((m->vertex[ring.at[k]].position[2] - h->joint[TOE].z) / TOE_BLEND + .5f, 0), 1)});
		last = ring;
	}
	mesh_cap(m, &last);
}

static void add_body(mesh_t *m, const human_t *h, int armpit, int shoulders) {
	ring_t rings[SECTIONS];
	const ring_t neck = add_head(m, h);
	add_torso(m, h, &neck, armpit, shoulders, rings);
	const uint32_t fork = mesh_vertex(m, v3(0, h->torso.section[0].at, h->torso.section[0].z), (skin_t){HIPS, HIPS, 0});
	m->side_first = LEFT; m->side_count = SIDE_JOINTS;
	for (int side = 0; side < 2; side++) {
		m->mirror = side;
		add_arm(m, h, arm_hole(m, rings, armpit, shoulders));
		add_leg(m, h, leg_top(m, &rings[0], fork));
	}
}

static void add_joints(const scener_model_builder_t *b, const human_t *h, float scale) {
	for (int j = 0; j < JOINTS; j++) {
		const bool right = j >= WRITTEN_JOINTS;
		const int from = right ? j - SIDE_JOINTS : j, up = rig[from].parent;
		const vec3 move = vscale(up < 0 ? h->joint[from] : vsub(h->joint[from], h->joint[up]), scale);
		b->joint(b->context, &(scener_model_joint_t){right && up >= LEFT ? up + SIDE_JOINTS : up, {right ? -move.x : move.x, move.y, move.z}, {0, 0, 0, 1}, {1, 1, 1}, NULL});
	}
}

static const char *build(const scener_model_builder_t *b) {
	static human_t h;
	const char *problem = scener_model_read(b, &human, &h);
	if (problem) return problem;
	const int armpit = find_section(&h.torso, "armpit"), shoulders = find_section(&h.torso, "shoulders");
	if (armpit < 0 || shoulders <= armpit) return "<torso> needs the sections armpit and shoulders, in that order";
	for (int j = SPINE; j <= HEAD; j++) if (h.joint[j].y <= h.joint[j - 1].y) return "hips, spine, chest, neck and head lie above each other";
	mesh_t mesh = {0};
	vec3 low, high;
	add_body(&mesh, &h, armpit, shoulders);
	mesh_bounds(&mesh, &low, &high);
	const float scale = CM * (h.height > 0 ? h.height / high.y : 1);
	mesh_scale(&mesh, scale);
	mesh_normals(&mesh);
	add_joints(b, &h, scale);
	const bool good = mesh_part(&mesh, b, h.color, .8f);
	mesh_free(&mesh);
	return good ? NULL : "out of memory";
}

SCENER_MODEL_API const scener_model_plugin_t *scener_get_model_plugin(void) {
	static const scener_model_plugin_t plugin = {SCENER_MODEL_ABI, "humanoid", build, &human};
	return &plugin;
}
