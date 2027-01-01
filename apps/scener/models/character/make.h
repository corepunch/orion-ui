#ifndef CHARACTER_MAKE_H
#define CHARACTER_MAKE_H
#pragma GCC diagnostic ignored "-Wunused-function" /* some helpers are there for the tests */
/* The whole way from a specification and its drawing to a body: `make` of export.py. */
#include "json.h"
#include "spec.h"
#include "jpeg.h"
#include "sheet.h"
#include "drawing.h"
#include "mesh.h"
#include "picture.h"
#include "sections.h"
#include "cuts.h"
#include "portrait.h"
#include "skull.h"
#include "ears.h"
#include "yoke.h"
#include "torso.h"
#include "fitting.h"
#include "follow.h"
#include "wear.h"
#include "hair.h"
#include "limbs.h"
#include "crown.h"
#include "relax.h"
#include "canvas.h"
#include "stand.h"
#include "clothes.h"
#include "faces.h"
#include "swatches.h"

#define MAKE_REACH 5 /* metres */

typedef struct {
	mesh_t mesh;
	rig_t rig;
	int worn;                  /* rigid parts */
	wear_t wear[WEAR_PARTS];
	double around[MESH_VERTICES]; /* see relax_body */
} body_t;

/* Everything that is read before the body and given back after it. */
typedef struct {
	const char *name;
	store_t base;
	spec_t spec;
	sheet_t sheet;
	drawing_t drawn;
	picture_t picture;
	trunk_t trunk;
	arm_t arm;
	skull_t skull;
} sources_t;

static void sources_free(sources_t *s) {
	skull_free(&s->skull);
	arm_free(&s->arm);
	trunk_free(&s->trunk);
	picture_free(&s->picture);
	drawing_free(&s->drawn);
	sheet_free(&s->sheet);
	spec_free(&s->spec);
	store_free(&s->base);
}

static bool sources_take(sources_t *s, const char *folder, const char *name, const char *base, char error[CHARACTER_ERROR]) {
	s->name = name;
	char path[4096];
	problems_t problems = {0};
	bool good = spec_load(&s->spec, folder, name, &problems, error);
	if (!good && problems.count) snprintf(error, CHARACTER_ERROR, "%s: %s", name, problems.items[0]);
	problems_free(&problems);
	snprintf(path, sizeof path, "%s/%s.jpg", folder, name);
	return good && store_read(&s->base, base, error) && sheet_read(&s->sheet, path, error) && drawing_take(&s->drawn, &s->sheet, &s->spec, error) &&
		picture_take(&s->picture, &s->sheet, &s->spec, error) && trunk_take(&s->trunk, &s->drawn, error) && arm_take(&s->arm, &s->trunk, &s->picture, error) &&
		skull_take(&s->skull, &s->sheet, &s->spec, 1, error);
}

static const char *make_text(const json_t *value, const char *fallback) { return value && value->kind == JSON_STRING ? value->string : fallback; }

/* Everything but the paint and the curls. The curls are raised last and take the paint of the triangles they rise from. */
static bool make_shape(body_t *body, sources_t *s, char error[CHARACTER_ERROR]) {
	static const char SKIN[] = "skin"; /* behind the ears of a bald or closely cropped head */
	const json_t *garment = json_get(s->spec.json, "garment"), *side = json_get(json_get(s->spec.json, "head"), "side");
	mesh_t *mesh = &body->mesh;
	rig_t *rig = &body->rig;
	bool rim[MESH_VERTICES];
	double rows[MESH_VERTICES];
	build_t build;
	char fit[STORE_NAME];
	snprintf(fit, sizeof fit, "%.12s-%.12s", make_text(json_get(garment, "style"), ""), make_text(json_get(garment, "hemFit"), ""));
	if (!mesh_take(mesh, &s->base, fit, error) || !rig_take(rig, &s->base, error) || !cuts_cut(mesh, rig, &s->spec, arm_hem(&s->arm), rows, error) ||
		!limbs_lay(mesh, rig, &s->base, fit, rows, error) || !portrait_fit(mesh, rig, &s->base, &s->spec, error) || !crown_even(mesh, rig, error)) return false;
	ears_rims(mesh, rig, rim);
	if (!skull_shape(mesh, rig, &s->sheet, &s->spec, error)) return false;
	if (strcmp(make_text(json_get(side, "behindEar"), ""), SKIN) && !ears_cover(mesh, rig, rim, error)) return false;
	if (!yoke_simplify(mesh, rig, error) || !fitting_measure(&build, mesh, rig, &s->arm, error) || !fitting_apply(mesh, rig, &build, error) ||
		!follow_outline(mesh, rig, &s->arm, build.height - build.crown, error) || !yoke_unfold(mesh, rig, error) ||
		!relax_body(mesh, rig, body->around, error)) return false;
	body->worn = wear_parts(body->wear, mesh, rig, &s->arm, &s->skull, error);
	return body->worn >= 0;
}

/* Paints an atlas of `width`, 256 or 512, which the caller has made. */
static bool make_paint(const body_t *body, sources_t *s, atlas_t *atlas, char error[CHARACTER_ERROR]) {
	const bool good = clothes_paint(atlas, &body->mesh, &body->rig, &s->arm, &s->picture, &s->base, body->around, error) &&
		faces_paint(atlas, &body->mesh, &body->rig, &s->skull, &s->drawn, &s->picture, error) &&
		swatches_paint(atlas, &body->mesh, &body->rig, &s->spec, &s->picture, error);
	picture_forget(&s->picture); /* blurred for this width */
	return good;
}

/* Points far from a human figure come from marks that contradict each other. */
static bool make_sound(const body_t *body, const char *name, char error[CHARACTER_ERROR]) {
	bool good = true;
	for (int i = 0; i < body->mesh.vertices; i++) {
		const vertex_t *v = &body->mesh.vertex[i];
		for (int k = 0; k < v->holds; k++)
			for (int a = 0; a < 3; a++) good = good && fabsf(v->hold[k].point[a]) < MAKE_REACH && isfinite(v->hold[k].normal[a]);
	}
	for (int w = 0; w < body->worn; w++)
		for (int i = 0; i < body->wear[w].points; i++) {
			const vec_t *p = &body->wear[w].point[i], *n = &body->wear[w].normal[i];
			good = good && fmax(fabs(p->x), fmax(fabs(p->y), fabs(p->z))) < MAKE_REACH && isfinite(n->x + n->y + n->z);
		}
	if (!good) snprintf(error, CHARACTER_ERROR, "%s: the marks of the drawing contradict each other, so there is no body", name);
	return good;
}

static void body_free(body_t *body) {
	if (body) rig_free(&body->rig);
	free(body);
}

/* FOLDER/NAME.json and .jpg on the base body of the file `base`. NULL with a reason in `error`. `atlas` comes with its width, 256 or 512,
 * and receives pixels that the caller frees. It may be NULL. */
static body_t *body_make(const char *folder, const char *name, const char *base, atlas_t *atlas, char error[CHARACTER_ERROR]) {
	sources_t sources = {0};
	body_t *body = calloc(1, sizeof *body);
	if (atlas) atlas->rgb = NULL;
	if (!body) { character_fail(error, "Out of memory"); return NULL; }
	bool good = sources_take(&sources, folder, name, base, error) && make_shape(body, &sources, error) && make_sound(body, name, error);
	if (good && atlas) {
		atlas->rgb = calloc((size_t)atlas->width * atlas->width, 3);
		good = atlas->rgb ? make_paint(body, &sources, atlas, error) : character_fail(error, "Out of memory");
	}
	good = good && hair_grow(&body->mesh, &body->rig, &sources.skull, &sources.picture, error);
	int triangles = 0;
	for (int g = 0; g < GROUPS; g++) triangles += body->mesh.faces[g];
	for (int w = 0; w < body->worn; w++) triangles += body->wear[w].faces;
	if (good && triangles > BODY_TRIANGLES) {
		snprintf(error, CHARACTER_ERROR, "%s has %d triangles. A character may have %d", name, triangles, BODY_TRIANGLES);
		good = false;
	}
	good = good && make_sound(body, name, error);
	sources_free(&sources);
	if (good) return body;
	if (atlas) {
		free(atlas->rgb);
		atlas->rgb = NULL;
	}
	body_free(body);
	return NULL;
}
#endif
