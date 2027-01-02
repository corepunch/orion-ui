/* Runs one step of the character body, for test_character_body.py to compare.
 *
 *     character_body FOLDER NAME BEFORE EXTRA OUT
 * BEFORE is the body before the step, EXTRA holds further input under `in.`, and OUT receives what the step makes.
 * -DPART_<NAME> chooses the step and compiles nothing but what it needs. */
#if defined(PART_CLOTHES) || defined(PART_FACES) || defined(PART_SWATCHES)
#define WITH_PAINT
#endif
#ifdef PART_ALL
#include "../../plugins/models/character/make.h"
#else
#include "../../plugins/models/character/json.h"
#include "../../plugins/models/character/spec.h"
#include "../../plugins/models/character/jpeg.h"
#include "../../plugins/models/character/sheet.h"
#include "../../plugins/models/character/drawing.h"
#include "../../plugins/models/character/mesh.h"
#if defined(PART_PICTURE) || defined(PART_SECTIONS) || defined(PART_LOOPS) || defined(PART_TORSO) || defined(PART_STANCE) || defined(PART_MEASURE) || defined(PART_FOLLOW) || defined(PART_HAIR) || defined(PART_WEAR) || defined(WITH_PAINT)
#include "../../plugins/models/character/picture.h"
#endif
#if defined(PART_SECTIONS) || defined(PART_LOOPS) || defined(PART_TORSO) || defined(PART_STANCE) || defined(PART_MEASURE) || defined(PART_FOLLOW) || defined(PART_WEAR) || defined(PART_CLOTHES)
#include "../../plugins/models/character/sections.h"
#define WITH_SECTIONS
#endif
#if defined(PART_CUTS) || defined(PART_PORTRAIT)
#include "../../plugins/models/character/cuts.h"
#endif
#if defined(PART_PORTRAIT)
#include "../../plugins/models/character/portrait.h"
#include "../../plugins/models/character/crown.h"
#include "../../plugins/models/character/limbs.h"
#endif
#if defined(PART_FACES) || defined(PART_SKULL) || defined(PART_HAIR) || defined(PART_WEAR)
#include "../../plugins/models/character/skull.h"
#endif
#if defined(PART_EARS)
#include "../../plugins/models/character/ears.h"
#endif
#if defined(PART_UNFOLD) || defined(PART_SIMPLIFY) || defined(PART_LOOPS) || defined(PART_TORSO) || defined(PART_FOLLOW) || defined(PART_WEAR)
#include "../../plugins/models/character/yoke.h"
#endif
#if defined(PART_TORSO) || defined(PART_STANCE) || defined(PART_FOLLOW)
#include "../../plugins/models/character/torso.h"
#endif
#if defined(PART_MEASURE) || defined(PART_APPLY)
#include "../../plugins/models/character/fitting.h"
#endif
#if defined(PART_FOLLOW)
#include "../../plugins/models/character/follow.h"
#endif
#if defined(PART_WEAR)
#include "../../plugins/models/character/wear.h"
#endif
#if defined(PART_HAIR) || defined(PART_WEAR)
#include "../../plugins/models/character/hair.h"
#endif
#if defined(PART_RELAX)
#include "../../plugins/models/character/relax.h"
#endif
#if defined(WITH_PAINT) || defined(PART_CANVAS)
#include "../../plugins/models/character/canvas.h"
#endif
#if defined(WITH_PAINT)
#include "../../plugins/models/character/stand.h"
#endif
#if defined(PART_CLOTHES)
#include "../../plugins/models/character/clothes.h"
#elif defined(PART_FACES)
#include "../../plugins/models/character/faces.h"
#elif defined(PART_SWATCHES)
#include "../../plugins/models/character/swatches.h"
#endif
#endif

static FILE *out_file;
static char error[CHARACTER_ERROR];
#define TRY(call) do { if (!(call)) { fprintf(stderr, "%s: %s\n", #call, error); exit(1); } } while (0)

static void put(const char *name, const char *kind, const void *values, int count) {
	char head[STORE_NAME + STORE_KIND] = {0};
	uint32_t n = (uint32_t)count;
	size_t bytes = count * store_width(kind);
	snprintf(head, STORE_NAME, "%s", name);
	memcpy(head + STORE_NAME, kind, 2);
	fwrite(head, 1, sizeof head, out_file);
	fwrite(&n, sizeof n, 1, out_file);
	fwrite(values, 1, bytes, out_file);
	fwrite("\0\0\0\0\0\0\0", 1, -bytes % STORE_ALIGN, out_file);
}

static void put_bones(const char *name, const bone_t (*pose)[RIG_JOINTS], int frames, int joints) {
	double *m = calloc((size_t)frames * joints * 16, sizeof *m);
	for (int f = 0; f < frames; f++)
		for (int j = 0; j < joints; j++)
			for (int i = 0; i < 4; i++)
				for (int k = 0; k < 4; k++)
					m[((f * joints + j) * 4 + i) * 4 + k] = i == 3 ? k == 3 : k == 3 ? pose[f][j].move.at[i] : pose[f][j].turn.at[i][k];
	put(name, "f8", m, frames * joints * 16);
	free(m);
}

static void put_rig(const rig_t *rig) {
	int names = 0;
	char text[RIG_JOINTS * RIG_NAME], label[STORE_NAME];
	for (int j = 0; j < rig->joints; j++) names += snprintf(text + names, sizeof text - names, j ? "\n%s" : "%s", rig->names[j]);
	put("rig.names", "u1", text, names);
	put("rig.parents", "i4", rig->parents, rig->joints);
	put_bones("rig.bind", &rig->bind, 1, rig->joints);
	for (int t = 0; t < rig->takes; t++) {
		snprintf(label, sizeof label, "rig.take.%s", rig->take[t].name);
		put_bones(label, (const bone_t (*)[RIG_JOINTS])rig->take[t].pose, rig->take[t].frames, rig->joints);
		snprintf(label, sizeof label, "rig.fps.%s", rig->take[t].name);
		put(label, "f8", &rig->take[t].fps, 1);
		snprintf(label, sizeof label, "rig.loop.%s", rig->take[t].name);
		int32_t loop = rig->take[t].loop;
		put(label, "i4", &loop, 1);
		snprintf(label, sizeof label, "rig.includesLoopEnd.%s", rig->take[t].name);
		int32_t end = rig->take[t].includes_loop_end;
		put(label, "i4", &end, 1);
	}
}

static void put_mesh(const mesh_t *mesh, const rig_t *rig) {
	static vec_t points[MESH_VERTICES], normals[MESH_VERTICES];
	static double chart[MESH_VERTICES][2];
	static float shade[MESH_VERTICES], weight[MESH_VERTICES * MESH_HOLDS], place[MESH_VERTICES * MESH_HOLDS][3], normal[MESH_VERTICES * MESH_HOLDS][3];
	static int weld[MESH_VERTICES], starts[MESH_VERTICES + 1], joint[MESH_VERTICES * MESH_HOLDS];
	char label[STORE_NAME];
	int n = mesh->vertices, r = 0;
	mesh_pose(mesh, rig->bind, points, normals);
	for (int i = 0; i < n; i++) {
		const vertex_t *v = &mesh->vertex[i];
		chart[i][0] = v->chart[0], chart[i][1] = v->chart[1], shade[i] = v->shade, weld[i] = v->weld;
		for (int k = 0; k < v->holds; k++, r++) {
			joint[r] = v->hold[k].joint, weight[r] = v->hold[k].weight;
			memcpy(place[r], v->hold[k].point, sizeof place[r]);
			memcpy(normal[r], v->hold[k].normal, sizeof normal[r]);
		}
		starts[i + 1] = r;
	}
	put("mesh.points", "f8", points, 3 * n);
	put("mesh.normals", "f8", normals, 3 * n);
	put("mesh.chart", "f8", chart, 2 * n);
	put("mesh.shade", "f4", shade, n);
	put("mesh.weld", "i4", weld, n);
	put("body.starts", "i4", starts, n + 1);
	put("body.joint", "i4", joint, r);
	put("body.weight", "f4", weight, r);
	put("body.point", "f4", place, 3 * r);
	put("body.normal", "f4", normal, 3 * r);
	for (int g = 0; g < GROUPS; g++) {
		snprintf(label, sizeof label, "faces.%s", GROUP_NAMES[g]);
		put(label, "i4", mesh->face[g], 3 * mesh->faces[g]);
	}
	for (int s = 0; s < mesh->sections; s++) {
		snprintf(label, sizeof label, "section.%s", mesh->section[s].name);
		put(label, "i4", mesh->section[s].at, mesh->section[s].count);
	}
	for (int a = 0; a < mesh->anchors; a++) {
		snprintf(label, sizeof label, "anchor.%s", mesh->anchor[a].name);
		put(label, "i4", mesh->anchor[a].at, mesh->anchor[a].count);
	}
	put_rig(rig);
}

static const double *input(const store_t *extra, const char *name, int *count) {
	int n;
	const double *data = store_get(extra, name, "f8", &n);
	if (!data) {
		fprintf(stderr, "no input %s\n", name);
		exit(1);
	}
	if (count) *count = n;
	return data;
}

static void put_places(const char *name, const places_t *places) {
	char label[STORE_NAME];
	snprintf(label, sizeof label, "%s.at", name);
	put(label, "i4", places->vertex, places->count);
	snprintf(label, sizeof label, "%s.place", name);
	put(label, "f8", places->place, 3 * places->count);
}

#if defined(WITH_PAINT) || defined(PART_ALL)
/* Every painter starts on an atlas of this colour, which shows what it leaves alone. */
static atlas_t unpainted(int width) {
	static const uint8_t UNPAINTED[3] = {255, 0, 255};
	atlas_t atlas = {width, malloc((size_t)width * width * 3)};
	for (int i = 0; i < width * width; i++) memcpy(atlas.rgb + 3 * i, UNPAINTED, 3);
	return atlas;
}

static void put_atlas(atlas_t *atlas) {
	char name[STORE_NAME];
	snprintf(name, sizeof name, "atlas.%d", atlas->width);
	put(name, "u1", atlas->rgb, atlas->width * atlas->width * 3);
	free(atlas->rgb);
}
#endif

#ifndef PART_ALL
/* What the drawing gives. Only what the part needs is taken. */
static spec_t spec;
static sheet_t sheet;
static drawing_t drawn;
#ifdef CHARACTER_PICTURE_H
static picture_t picture;
#endif
#ifdef WITH_SECTIONS
static trunk_t trunk;
static arm_t arm;
#endif

#ifdef PART_PICTURE
static void run(const store_t *extra) {
	size_t n = (size_t)sheet.width * sheet.height;
	int count;
	const double *spots = input(extra, "in.spots", &count);
	double *rgb = malloc(sizeof(double) * 3 * count / 2);
	uint8_t *grey = malloc(n), *light = malloc(n);
	put("picture.covered", "u1", picture.covered, (int)n);
	put("picture.solid", "u1", picture.solid, (int)n);
	enum { DOWN = 5, ALONG = 7 };
	int tall = (sheet.height + DOWN - 1) / DOWN, wide = (sheet.width + ALONG - 1) / ALONG, k = 0;
	uint8_t *some = malloc((size_t)tall * wide * 3);
	float *filled = malloc(sizeof(float) * tall * wide * 3);
	for (int y = 0; y < sheet.height; y += DOWN)
		for (int x = 0; x < sheet.width; x += ALONG)
			for (int c = 0; c < 3; c++, k++) {
				some[k] = picture.rgb[3 * ((size_t)y * sheet.width + x) + c];
				filled[k] = picture.filled[3 * ((size_t)y * sheet.width + x) + c];
			}
	put("picture.rgb", "u1", some, k);
	put("picture.filled", "f4", filled, k);
	for (int blur = 0; blur < 4; blur++) {
		char name[STORE_NAME];
		for (int i = 0; i < count / 2; i++)
			if (!picture_sample(&picture, spots[2 * i], spots[2 * i + 1], blur, rgb + 3 * i)) exit(1);
		snprintf(name, sizeof name, "picture.blur.%d", blur);
		put(name, "f8", rgb, 3 * count / 2);
	}
	for (size_t i = 0; i < n; i++) light[i] = (uint8_t)((sheet.rgb[3 * i] * 19595u + sheet.rgb[3 * i + 1] * 38470u + sheet.rgb[3 * i + 2] * 7471u + 0x8000) >> 16);
	if (!picture_blur(light, grey, sheet.width, sheet.height, 1, .8)) exit(1);
	TRY(picture_behind(&picture, &spec, error));
	put("picture.behindSeen", "u1", picture.behind_seen, (int)n);
	double (*look)[4] = malloc(sizeof *look * count / 2);
	for (int i = 0; i < count / 2; i++) TRY(picture_look(&picture, spots[2 * i], spots[2 * i + 1], true, .9, look[i], &look[i][3]));
	put("picture.behind", "f8", look, 2 * count);
	for (int i = 0; i < count / 2; i++) TRY(picture_look(&picture, spots[2 * i], spots[2 * i + 1], false, .27, look[i], &look[i][3]));
	put("picture.fine", "f8", look, 2 * count);
	free(look);
	put("picture.grey", "u1", grey, (int)n);
	free(rgb), free(grey), free(light), free(some), free(filled);
}
#endif

#ifdef PART_SECTIONS
static void put_sections(const char *name, const double *stations, int n, bool other) {
	double rows[64][8];
	for (int i = 0; i < n && i < 64; i++) {
		section_t s = arm_section(&arm, stations[i], other ? fmod(stations[i] + .3, 2) : NAN);
		memcpy(rows[i], s.centre.at, sizeof s.centre);
		memcpy(rows[i] + 3, s.outward.at, sizeof s.outward);
		rows[i][6] = s.wide, rows[i][7] = s.deep;
	}
	put(name, "f8", rows, 8 * n);
}

static void run(const store_t *extra) {
	int n;
	const double *h = input(extra, "in.heights", &n);
	double *half = malloc(sizeof(double) * n), *ridge = malloc(sizeof(double) * n);
	put("trunk.heights", "f8", trunk.heights, trunk.rows);
	put("trunk.trunk", "f8", trunk.trunk, trunk.rows);
	put("trunk.arm", "f8", trunk.arm, trunk.rows);
	put("trunk.outer", "f8", trunk.outer, trunk.rows);
	for (int i = 0; i < n; i++) half[i] = trunk_half(&trunk, h[i]), ridge[i] = trunk_ridge(&trunk, h[i] / 4);
	put("trunk.half", "f8", half, n);
	put("trunk.ridge", "f8", ridge, n);
	free(half), free(ridge);
	int front[FRONT_POINTS], side[SIDE_POINTS];
	for (int i = 0; i < FRONT_POINTS; i++) front[i] = trunk_moved_front(&trunk, i);
	for (int i = 0; i < SIDE_POINTS; i++) side[i] = trunk_moved_side(&trunk, i);
	put("trunk.moved.front", "i4", front, FRONT_POINTS);
	put("trunk.moved.side", "i4", side, SIDE_POINTS);
	double numbers[] = {arm.armpit, arm.spread, arm.radius, arm.start, arm.top, arm.shoulder, arm.stops[0], arm.stops[1], arm.stops[2]};
	put("arm.numbers", "f8", numbers, 9);
	double *table = malloc(sizeof(double) * 3 * arm.stations);
	for (int k = 0; k < 3; k++) memcpy(table + k * arm.stations, arm.side[k], sizeof(double) * arm.stations);
	put("arm.side", "f8", table, 3 * arm.stations);
	free(table);
	const double *stations = input(extra, "in.stations", &n);
	put_sections("arm.sections", stations, n, false);
	put_sections("arm.read", stations, n, true);
	double hem[3] = {arm_hem(&arm)}, hems[12];
	arm_hem_reach(&arm, &hem[1], &hem[2]);
	put("arm.hem", "f8", hem, 3);
	n = 0;
	for (int v = 0; v < arm.hem_views; v++) {
		hems[n++] = arm.hem_count[v];
		for (int i = 0; i < arm.hem_count[v]; i++) hems[n++] = arm.hems[v][i];
	}
	put("arm.hems", "f8", hems, n);
}
#endif

#if !defined(PART_PICTURE) && !defined(PART_SECTIONS)
static mesh_t *mesh;
static char fit[64] = "body";
static rig_t rig;
#endif

#endif

#if defined(PART_WEAR) || defined(PART_ALL)
static void put_wear(const wear_t *parts, int count) {
	put("wear.count", "i4", &count, 1);
	for (int i = 0; i < count; i++) {
		char name[STORE_NAME];
		const wear_t *w = &parts[i];
		snprintf(name, sizeof name, "wear.%d.joint", i), put(name, "i4", &w->joint, 1);
		snprintf(name, sizeof name, "wear.%d.point", i), put(name, "f8", w->point, 3 * w->points);
		snprintf(name, sizeof name, "wear.%d.normal", i), put(name, "f8", w->normal, 3 * w->points);
		snprintf(name, sizeof name, "wear.%d.tex", i), put(name, "f8", w->tex, 2 * w->points);
		snprintf(name, sizeof name, "wear.%d.face", i), put(name, "i4", w->face, 3 * w->faces);
	}
}
#endif

#ifdef PART_ALL
int main(int argc, char **argv) {
	if (argc != 6) return 2;
	/* As body_make, but with both atlases, and painted on a colour that shows what stays empty. */
	sources_t sources = {0};
	body_t *body = calloc(1, sizeof *body), *whole = NULL;
	atlas_t atlas[2] = {unpainted(256), unpainted(512)}, made = {256, NULL};
	bool good = body && sources_take(&sources, argv[1], argv[2], argv[3], error) && make_shape(body, &sources, error) && make_sound(body, argv[2], error);
	for (int i = 0; i < 2; i++) good = good && make_paint(body, &sources, &atlas[i], error);
	good = good && hair_grow(&body->mesh, &body->rig, &sources.skull, &sources.picture, error);
	sources_free(&sources);
	if (good) good = (whole = body_make(argv[1], argv[2], argv[3], &made, error)) != NULL;
	body_free(whole);
	free(made.rgb);
	if (!good) body_free(body), free(atlas[0].rgb), free(atlas[1].rgb);
	TRY(good);
	TRY(out_file = fopen(argv[5], "wb"));
	fwrite(STORE_MAGIC, 1, sizeof STORE_MAGIC, out_file);
	put_mesh(&body->mesh, &body->rig);
	put_wear(body->wear, body->worn);
	put_atlas(&atlas[0]), put_atlas(&atlas[1]);
	fclose(out_file);
	body_free(body);
	return 0;
}
#else
#if defined(PART_HAIR)
static void grow(void) {
	skull_t skull;
	TRY(skull_take(&skull, &sheet, &spec, 1, error));
	TRY(hair_grow(mesh, &rig, &skull, &picture, error));
	skull_free(&skull);
}
#endif

#ifdef PART_CUTS
static void run(const store_t *extra, const store_t *before) {
	(void)before;
	TRY(cuts_cut(mesh, &rig, &spec, *input(extra, "in.hem", NULL), NULL, error));
	put_mesh(mesh, &rig);
}
#elif defined(PART_PORTRAIT)
static void run(const store_t *extra, const store_t *before) {
	static double rows[MESH_VERTICES];
	TRY(cuts_cut(mesh, &rig, &spec, *input(extra, "in.hem", NULL), rows, error));
	TRY(limbs_lay(mesh, &rig, before, fit, rows, error));
	TRY(portrait_fit(mesh, &rig, before, &spec, error));
	TRY(crown_even(mesh, &rig, error));
	put_mesh(mesh, &rig);
}
#elif defined(PART_SKULL)
static void run(const store_t *extra, const store_t *before) {
	(void)before;
	skull_t skull;
	int n, h = sheet.height;
	TRY(skull_take(&skull, &sheet, &spec, 1, error));
	double numbers[] = {skull.crowns[0], skull.crowns[1], skull.crowns[2], skull.chin, skull.scale, skull.factor, skull.ear[0], skull.ear[1]}, rows[12];
	put("skull.numbers", "f8", numbers, 8);
	put("skull.outer", "f8", skull.outer, h), put("skull.half", "f8", skull.half, h);
	put("skull.front", "f8", skull.front, h), put("skull.back", "f8", skull.back, h);
	for (int i = 0; i < 2 * skull.knots; i++) rows[i] = skull.rows[i / skull.knots][i % skull.knots];
	put("skull.rows", "f8", rows, 2 * skull.knots);
	const double *points = input(extra, "in.points", &n);
	double (*places)[VIEWS][2] = malloc(sizeof *places * n / 3);
	for (int i = 0; i < n / 3; i++) skull_places(&skull, vec(points[3 * i], points[3 * i + 1], points[3 * i + 2]), places[i]);
	put("skull.places", "f8", places, 2 * n);
	free(places);
	skull_free(&skull);
	TRY(skull_shape(mesh, &rig, &sheet, &spec, error));
	put_mesh(mesh, &rig);
}
#elif defined(PART_EARS)
static void run(const store_t *extra, const store_t *before) {
	(void)extra;
	static bool rim[MESH_VERTICES];
	int n;
	const uint8_t *given = store_get(before, "in.rim", "u1", &n);
	const int32_t *wide = given ? NULL : store_get(before, "in.rim", "i4", &n);
	for (int i = 0; i < n; i++) rim[i] = given ? given[i] : wide[i];
	const json_t *behind = json_get(json_get(json_get(spec.json, "head"), "side"), "behindEar");
	if (!behind || !behind->string || strcmp(behind->string, "skin")) TRY(ears_cover(mesh, &rig, rim, error));
	put_mesh(mesh, &rig);
}
#elif defined(PART_SIMPLIFY)
static void run(const store_t *extra, const store_t *before) {
	(void)extra, (void)before;
	TRY(yoke_simplify(mesh, &rig, error));
	put_mesh(mesh, &rig);
}
#elif defined(PART_LOOPS)
static void run(const store_t *extra, const store_t *before) {
	(void)before;
	static grip_t grips[YOKE_GRIPS];
	static places_t places;
	int n, at[YOKE_GRIPS];
	enum { YOKE_SHARE_JOINTS = 3 };
	double levels[4], shares[YOKE_GRIPS][2 * YOKE_SHARE_JOINTS];
	yoke_levels(&trunk, &arm, &levels[0], &levels[1], &levels[2], &levels[3]);
	put("loops.levels", "f8", levels, 4);
	const double *collar = input(extra, "in.collar", &n);
	TRY(yoke_rings(&trunk, &arm, mesh, (const vec_t *)input(extra, "in.flat", NULL), (const vec_t *)collar, n / 3, *input(extra, "in.middle", NULL), &places, error));
	put_places("loops", &places);
	n = yoke_holds(mesh, &rig, (const vec_t *)input(extra, "in.holdPoints", NULL), drawn.spread_arms, grips, error);
	TRY(n > 0);
	for (int i = 0; i < n; i++) {
		at[i] = grips[i].vertex;
		for (int k = 0; k < YOKE_SHARE_JOINTS; k++) {
			shares[i][2 * k] = k < grips[i].count ? grips[i].share[k].joint : -1;
			shares[i][2 * k + 1] = k < grips[i].count ? grips[i].share[k].weight : 0;
		}
	}
	put("holds.at", "i4", at, n);
	put("holds.shares", "f8", shares, 2 * YOKE_SHARE_JOINTS * n);
}
#elif defined(PART_TORSO)
static void run(const store_t *extra, const store_t *before) {
	(void)before;
	static places_t rings, sleeve;
	const vec_t *points = (const vec_t *)input(extra, "in.points", NULL), *flat = (const vec_t *)input(extra, "in.flat", NULL);
	TRY(torso_rings(&trunk, &arm, mesh, points, flat, &rings, error));
	put_places("torso", &rings);
	TRY(torso_sleeve(&arm, mesh, points, flat, input(extra, "in.joints", NULL), &sleeve, error));
	put_places("sleeve", &sleeve);
}
#elif defined(PART_STANCE)
static void run(const store_t *extra, const store_t *before) {
	(void)before;
	int n;
	const double *frames = input(extra, "in.frames", &n), *stance = input(extra, "in.stance", NULL);
	const vec_t *tips = (const vec_t *)store_get(extra, "in.tips", "f8", &(int){0});
	n /= rig.joints * 16;
	bone_t (*pose)[RIG_JOINTS] = malloc(sizeof *pose * n);
	for (int f = 0; f < n; f++) rig_bones(pose[f], frames + f * rig.joints * 16, rig.joints);
	TRY(torso_stance(pose, n, &rig, &arm, stance[0], stance[1], stance[2], tips, error));
	put_bones("stance.frames", (const bone_t (*)[RIG_JOINTS])pose, n, rig.joints);
	free(pose);
}
#elif defined(PART_MEASURE)
static void run(const store_t *extra, const store_t *before) {
	(void)extra, (void)before;
	build_t build;
	TRY(fitting_measure(&build, mesh, &rig, &arm, error));
	put("build", "f8", &build, sizeof build / sizeof(double));
}
#elif defined(PART_APPLY)
static void run(const store_t *extra, const store_t *before) {
	(void)extra;
	build_t build;
	memcpy(&build, input(before, "build", NULL), sizeof build);
	TRY(fitting_apply(mesh, &rig, &build, error));
	put_mesh(mesh, &rig);
}
#elif defined(PART_FOLLOW)
static void run(const store_t *extra, const store_t *before) {
	(void)extra;
	TRY(follow_outline(mesh, &rig, &arm, *input(before, "in.hair", NULL), error));
	put_mesh(mesh, &rig);
}
#elif defined(PART_UNFOLD)
static void run(const store_t *extra, const store_t *before) {
	(void)extra, (void)before;
	TRY(yoke_unfold(mesh, &rig, error));
	put_mesh(mesh, &rig);
}
#elif defined(PART_RELAX)
static void run(const store_t *extra, const store_t *before) {
	(void)extra, (void)before;
	static double around[MESH_VERTICES];
	TRY(relax_body(mesh, &rig, around, error));
	put_mesh(mesh, &rig);
	put("around", "f8", around, mesh->vertices);
}
#elif defined(PART_CANVAS)
static plane_t plane_from(const double *values, int width, int height, int channels) {
	plane_t plane;
	TRY(plane_make(&plane, width, height, channels, error));
	for (int i = 0; i < width * height * channels; i++) plane.at[i] = (float)values[i];
	return plane;
}

static void put_plane(const char *name, const plane_t *plane) {
	put(name, "f4", plane->at, plane->width * plane->height * plane->channels);
}

static void run(const store_t *extra, const store_t *before) {
	(void)before;
	enum { FINE = 4, CHANNELS = 4, STEPS = 3 };
	const box_t box = box_times((box_t){3, 5, 43, 37}, FINE);
	const int w = box.right - box.left, h = box.bottom - box.top;
	int count, panels[2 * GROUPS][4];
	const int32_t *faces = store_get(extra, "in.faces", "i4", &count);
	const double *colours = input(extra, "in.colours", NULL), *facings = input(extra, "in.facings", NULL);
	plane_t found, colour[VIEWS], facing[VIEWS], out;
	uint8_t *mask;
	TRY(faces && canvas_raster((const double (*)[2])input(extra, "in.uv", NULL), input(extra, "in.values", NULL), CHANNELS, (const int (*)[3])faces, count / 3, box, &found, &mask, error));
	put_plane("canvas.raster", &found);
	put("canvas.mask", "u1", mask, w * h);
	TRY(plane_soften(&found, 2.4, error));
	put_plane("canvas.soft", &found);
	for (int v = 0; v < VIEWS; v++) colour[v] = plane_from(colours + 3 * v * w * h, w, h, 3), facing[v] = plane_from(facings + v * w * h, w, h, 1);
	plane_t gentle = plane_from(input(extra, "in.gentle", NULL), w, h, 1);
	const plane_t *const colour_at[] = {&colour[0], &colour[1], &colour[2]}, *const facing_at[] = {&facing[0], &facing[1], &facing[2]};
	TRY(plane_join(colour_at, facing_at, VIEWS, mask, FINE, &gentle, &out, error));
	put_plane("canvas.mild", &out);
	plane_free(&out);
	TRY(plane_join(colour_at, facing_at, VIEWS, mask, FINE, NULL, &out, error));
	put_plane("canvas.join", &out);
	TRY(plane_shrink(&out, &mask, FINE, error));
	put_plane("canvas.small", &out);
	put("canvas.cover", "u1", mask, out.width * out.height);
	TRY(plane_spread(&out, mask, STEPS, error));
	put_plane("canvas.wide", &out);
	put("canvas.reached", "u1", mask, out.width * out.height);
	for (int i = 0; i < 2 * GROUPS; i++) {
		const box_t p = canvas_panel((group_t)(i % GROUPS), i < GROUPS ? 256 : 512);
		memcpy(panels[i], &p, sizeof p);
	}
	put("canvas.panels", "i4", panels, 8 * GROUPS);
	for (int v = 0; v < VIEWS; v++) plane_free(&colour[v]), plane_free(&facing[v]);
	plane_free(&gentle), plane_free(&found), plane_free(&out);
	free(mask);
}
#elif defined(WITH_PAINT)
static void run(const store_t *extra, const store_t *before) {
	(void)extra, (void)before;
#ifdef PART_CLOTHES
	store_t base;
	TRY(store_read(&base, getenv("CHARACTER_BASE"), error));
	const double *around = input(before, "around", NULL);
#elif defined(PART_FACES)
	skull_t skull;
	TRY(skull_take(&skull, &sheet, &spec, 1, error));
#endif
	for (int width = 256; width <= 512; width *= 2) {
		atlas_t atlas = unpainted(width);
#ifdef PART_CLOTHES
		TRY(clothes_paint(&atlas, mesh, &rig, &arm, &picture, &base, around, error));
#elif defined(PART_FACES)
		TRY(faces_paint(&atlas, mesh, &rig, &skull, &drawn, &picture, error));
#else
		TRY(swatches_paint(&atlas, mesh, &rig, &spec, &picture, error));
#endif
		put_atlas(&atlas);
		picture_forget(&picture);
	}
#ifdef PART_CLOTHES
	store_free(&base);
#elif defined(PART_FACES)
	skull_free(&skull);
#endif
}
#elif defined(PART_HAIR)
static void run(const store_t *extra, const store_t *before) {
	(void)extra, (void)before;
	grow();
	put_mesh(mesh, &rig);
}
#elif defined(PART_WEAR)
static void run(const store_t *extra, const store_t *before) {
	(void)extra, (void)before;
	skull_t skull;
	wear_t *parts = calloc(WEAR_PARTS, sizeof *parts);
	TRY(parts && skull_take(&skull, &sheet, &spec, 1, error));
	int count = wear_parts(parts, mesh, &rig, &arm, &skull, error);
	TRY(count >= 0);
	put_wear(parts, count);
	free(parts);
	skull_free(&skull);
}
#endif

int main(int argc, char **argv) {
	char path[4096];
	store_t before, extra;
	problems_t problems;
	if (argc != 6) return 2;
	snprintf(path, sizeof path, "%s/%s.jpg", argv[1], argv[2]);
	TRY(spec_load(&spec, argv[1], argv[2], &problems, error));
	problems_free(&problems);
	TRY(sheet_read(&sheet, path, error));
	TRY(drawing_take(&drawn, &sheet, &spec, error));
	TRY(store_read(&before, argv[3], error));
	TRY(store_read(&extra, argv[4], error));
	TRY(out_file = fopen(argv[5], "wb"));
	fwrite(STORE_MAGIC, 1, sizeof STORE_MAGIC, out_file);
#ifdef CHARACTER_PICTURE_H
	TRY(picture_take(&picture, &sheet, &spec, error));
#endif
#ifdef WITH_SECTIONS
	TRY(trunk_take(&trunk, &drawn, error));
	TRY(arm_take(&arm, &trunk, &picture, error));
#endif
#if defined(PART_PICTURE) || defined(PART_SECTIONS)
	run(&extra);
#else
	if (!store_get(&before, "body.starts", "i4", &(int){0})) {
		const json_t *garment = json_get(spec.json, "garment");
		snprintf(fit, sizeof fit, "%s-%s", json_get(garment, "style")->string, json_get(garment, "hemFit")->string);
	}
	mesh = malloc(sizeof *mesh);
	TRY(mesh_take(mesh, &before, fit, error));
	int n;
	const int32_t *weld = store_get(&before, "mesh.weld", "i4", &n);
	for (int i = 0; weld && i < n; i++) mesh->vertex[i].weld = weld[i];
	TRY(rig_take(&rig, &before, error));
	run(&extra, &before);
	free(mesh);
	rig_free(&rig);
#endif
#ifdef WITH_SECTIONS
	arm_free(&arm);
	trunk_free(&trunk);
#endif
#ifdef CHARACTER_PICTURE_H
	picture_free(&picture);
#endif
	fclose(out_file);
	store_free(&before);
	store_free(&extra);
	drawing_free(&drawn);
	sheet_free(&sheet);
	spec_free(&spec);
	return 0;
}
#endif
