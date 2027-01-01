/* Fills a model_file_t from a plugin's callbacks (model_plugin.h). Included by model.c. */
#include "plugin_registry.h"

typedef struct { model_file_t *file; const model_source_t *from; int cnodes, cclips, cimages; } model_build_t;

static const char *model_build_attribute(void *context, const char *key, const char *fallback) {
	model_build_t *b = context;
	model_file_t *f = b->file;
	if (!key) return fallback;
	const char *value = b->from->attribute(b->from->attribute_context, b->from->node, key);
	for (int i = 0; i < f->nreads; i++) if (!strcmp(f->reads[i].key, key)) return value ? value : fallback;
	model_read_t read = {strdup(key), value ? strdup(value) : NULL};
	DA_PUSH(f->reads, f->nreads, f->creads, read);
	return value ? value : fallback;
}

static void model_build_warn(void *context, const char *message) { if (message) model_warn(((model_build_t *)context)->file, message); }

static int model_all_finite(const float *v, size_t n) {
	for (size_t i = 0; i < n; i++) if (!isfinite(v[i])) return 0;
	return 1;
}

static int model_build_fail(model_file_t *f, const char *text) { if (!f->error[0]) model_fail(f, "%s", text); return -1; }

static int model_build_joint(void *context, const scener_model_joint_t *j) {
	model_build_t *b = context;
	model_file_t *f = b->file;
	int k = f->nnodes;
	if (f->error[0]) return -1;
	if (f->nparts) return model_build_fail(f, "the plugin adds joints after parts");
	if (k >= MODEL_MAX_JOINTS) return model_build_fail(f, "the plugin adds too many joints");
	if (!j || j->parent < -1 || j->parent >= k || !model_all_finite(j->move, 3) || !model_all_finite(j->turn, 4) || !model_all_finite(j->scale, 3) ||
		(j->inverse_bind && !model_all_finite(j->inverse_bind, 16))) return model_build_fail(f, "the plugin adds an invalid joint");
	model_node_t node = {.parent = j->parent, .pos = v3(j->move[0], j->move[1], j->move[2]), .scale = v3(j->scale[0], j->scale[1], j->scale[2]),
		.rot = {j->turn[3], j->turn[0], j->turn[1], j->turn[2]}, .matrix = mat4_identity()};
	DA_PUSH(f->nodes, f->nnodes, b->cnodes, node);
	model_skin_t *skin = f->skins;
	int *order = realloc(f->order, (size_t)f->nnodes * sizeof(int)), *nodes = order ? realloc(skin->nodes, (size_t)f->nnodes * sizeof(int)) : NULL;
	if (order) f->order = order;
	if (nodes) skin->nodes = nodes;
	mat4 **grown[] = {&f->world, &skin->bind, &skin->place, &skin->turn};
	int ok = order && nodes;
	for (int i = 0; ok && i < 4; i++) {
		mat4 *m = realloc(*grown[i], (size_t)f->nnodes * sizeof(mat4));
		if (m) *grown[i] = m; else ok = 0;
	}
	if (!ok) return model_build_fail(f, "out of memory");
	f->order[k] = skin->nodes[k] = k;
	skin->count = f->nnodes;
	f->world[k] = j->parent < 0 ? model_node_matrix(&node) : mat4_mul(f->world[j->parent], model_node_matrix(&node));
	if (j->inverse_bind) memcpy(skin->bind[k].m, j->inverse_bind, sizeof(skin->bind[k].m));
	else {
		const float *m = f->world[k].m;
		float volume = vdot(vcross(v3(m[0], m[1], m[2]), v3(m[4], m[5], m[6])), v3(m[8], m[9], m[10]));
		skin->bind[k] = mat4_affine_inverse(f->world[k]);
		if (volume == 0 || !model_all_finite(skin->bind[k].m, 16)) return model_build_fail(f, "the plugin adds a joint with no size and no inverse_bind");
	}
	return k;
}

static int model_build_image(void *context, const scener_model_image_t *from) {
	model_build_t *b = context;
	model_file_t *f = b->file;
	if (f->error[0]) return -1;
	if (!from || !from->pixels || from->width < 1 || from->height < 1 || from->width > MODEL_MAX_IMAGE || from->height > MODEL_MAX_IMAGE)
		return model_build_fail(f, "the plugin adds an invalid image");
	size_t bytes = (size_t)from->width * (size_t)from->height * 4;
	model_image_t image = {.pixels = malloc(bytes), .width = from->width, .height = from->height, .serial = model_image_serial(),
		.minFilter = from->smooth ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST, .magFilter = from->smooth ? GL_LINEAR : GL_NEAREST};
	image.wrapS = image.wrapT = from->repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE;
	if (!image.pixels) return model_build_fail(f, "out of memory");
	memcpy(image.pixels, from->pixels, bytes);
	DA_PUSH(f->images, f->nimages, b->cimages, image);
	return f->nimages - 1;
}

static int model_build_vertex(model_part_t *part, const scener_model_vertex_t *from, int i, int joints) {
	model_vertex_t *v = &part->source[i];
	float total = 0;
	if (!model_all_finite(from->position, 3) || !model_all_finite(from->normal, 3) || !model_all_finite(from->uv, 2) || !isfinite(from->shade)) return 0;
	v->pos = v3(from->position[0], from->position[1], from->position[2]);
	v->nrm = v3(from->normal[0], from->normal[1], from->normal[2]);
	for (int k = 0; k < 4; k++) {
		if (!(from->weight[k] > 0)) continue;
		if (from->joint[k] >= joints) return 0;
		v->joint[k] = from->joint[k]; v->weight[k] = from->weight[k]; total += from->weight[k];
	}
	if (!(total >= MODEL_MIN_WEIGHT) || !isfinite(total)) return 0;
	for (int k = 0; k < 4; k++) v->weight[k] /= total;
	int at = mesh_add_vert(&part->mesh, v3(0, 0, 0), v3(0, 1, 0));
	part->mesh.verts[at].u = from->uv[0]; part->mesh.verts[at].v = from->uv[1]; part->mesh.verts[at].g = from->shade;
	if (from->shade < 1) part->shaded = 1;
	return 1;
}

static int model_build_part(void *context, const scener_model_part_t *from) {
	model_file_t *f = ((model_build_t *)context)->file;
	if (f->error[0]) return -1;
	if (!from || !from->vertices || !from->triangles || from->nvertices < 3 || from->ntriangles < 1 || from->nvertices > MODEL_MAX_VERTICES ||
		from->ntriangles > MODEL_MAX_TRIANGLES || from->image < -1 || from->image >= f->nimages || !model_all_finite(from->color, 3) ||
		!isfinite(from->roughness) || !isfinite(from->metallic)) return model_build_fail(f, "the plugin adds an invalid part");
	if (!f->nparts) model_pose(f, -1, 0);
	model_part_t part = {.source = calloc((size_t)from->nvertices, sizeof(model_vertex_t)), .image = from->image, .unlit = from->unlit,
		.color = v3(from->color[0], from->color[1], from->color[2]), .specular = MODEL_DIELECTRIC_SPECULAR, .metallic = from->metallic,
		.shininess = model_shininess(from->roughness)};
	int ok = part.source != NULL;
	for (int i = 0; ok && i < from->nvertices; i++) ok = model_build_vertex(&part, &from->vertices[i], i, f->nnodes);
	for (int i = 0; ok && i < from->ntriangles; i++) {
		const uint32_t *t = from->triangles + 3 * i;
		ok = t[0] < (uint32_t)from->nvertices && t[1] < (uint32_t)from->nvertices && t[2] < (uint32_t)from->nvertices;
		if (ok && t[0] != t[1] && t[1] != t[2] && t[2] != t[0]) mesh_add_tri(&part.mesh, (int)t[0], (int)t[1], (int)t[2]);
	}
	if (!ok) model_build_fail(f, "the plugin adds a part with an invalid vertex, joint, weight or triangle");
	if (!ok || !part.mesh.ntris || !model_finish_part(f, &part, from->two_sided)) {
		model_part_clear(&part);
		return model_build_fail(f, "the plugin adds a part with no triangles");
	}
	DA_PUSH(f->parts, f->nparts, f->cparts, part);
	return f->nparts - 1;
}

static int model_build_clip(void *context, const char *name) {
	model_build_t *b = context;
	model_file_t *f = b->file;
	if (f->error[0]) return -1;
	model_clip_t clip = {0};
	if (!name || !*name || strlen(name) >= sizeof(clip.name) || model_clip(f, name) >= 0) return model_build_fail(f, "the plugin adds a clip with no name, or one that is taken or too long");
	strcpy(clip.name, name);
	DA_PUSH(f->clips, f->nclips, b->cclips, clip);
	return f->nclips - 1;
}

static int model_build_track(void *context, const scener_model_track_t *from) {
	model_build_t *b = context;
	model_file_t *f = b->file;
	if (f->error[0]) return -1;
	int width = from && from->path == SCENER_MODEL_TURN ? 4 : 3, rising = from && from->times && from->values && from->keys > 0 && from->keys <= MODEL_MAX_KEYS;
	if (!rising || from->clip < 0 || from->clip >= f->nclips || from->joint < 0 || from->joint >= f->nnodes || (unsigned)from->path > SCENER_MODEL_SCALE ||
		!model_all_finite(from->times, (size_t)from->keys) || !model_all_finite(from->values, (size_t)from->keys * (size_t)width)) return model_build_fail(f, "the plugin adds an invalid track");
	for (int i = 1; i < from->keys; i++) rising &= from->times[i] >= from->times[i - 1];
	if (!rising || from->times[0] < 0) return model_build_fail(f, "the plugin adds a track with keys out of order");
	/* Times and values share one block, which the file's tracks own. */
	size_t n = (size_t)from->keys * (size_t)(width + 1);
	model_track_t track = {malloc(n * sizeof(float)), from->keys};
	model_clip_t *clip = &f->clips[from->clip];
	model_channel_t *channels = realloc(clip->channels, (size_t)(clip->nchannels + 1) * sizeof(*channels));
	if (channels) clip->channels = channels;
	if (!track.values || !channels) { free(track.values); return model_build_fail(f, "out of memory"); }
	memcpy(track.values, from->times, (size_t)from->keys * sizeof(float));
	memcpy(track.values + from->keys, from->values, (size_t)from->keys * (size_t)width * sizeof(float));
	DA_PUSH(f->tracks, f->ntracks, f->ctracks, track);
	channels[clip->nchannels++] = (model_channel_t){.node = from->joint, .keys = from->keys, .path = (model_path_t)from->path, .ease = MODEL_LINEAR,
		.times = track.values, .values = track.values + from->keys};
	clip->duration = fmaxf(clip->duration, from->times[from->keys - 1]);
	return clip->nchannels - 1;
}

static void model_build(model_file_t *f, const model_source_t *from) {
	const scener_model_plugin_t *plugin = model_plugin_find(from->plugin);
	if (!plugin) { model_fail(f, "no model plugin '%.60s' is installed", from->plugin); return; }
	f->skins = calloc(1, sizeof(model_skin_t));
	if (!f->skins) { model_fail(f, "out of memory"); return; }
	f->nskins = 1;
	model_build_t b = {.file = f, .from = from};
	scener_model_builder_t api = {&b, from->folder, model_build_attribute, model_build_joint, model_build_image, model_build_part,
		model_build_clip, model_build_track, model_build_warn};
	const char *why = plugin->build(&api);
	if (why) model_fail(f, "%s", why);
	else if (!f->error[0] && !f->nparts) model_fail(f, "the plugin adds no parts");
}

/* Whether f was built from attributes that this element has too. */
static int model_built_alike(const model_file_t *f, const model_source_t *from) {
	if (strncmp(f->plugin, from->plugin, sizeof(f->plugin) - 1) || strcmp(f->path, from->folder)) return 0;
	for (int i = 0; i < f->nreads; i++) {
		const char *value = from->attribute(from->attribute_context, from->node, f->reads[i].key);
		if (!value != !f->reads[i].value || (value && strcmp(value, f->reads[i].value))) return 0;
	}
	return 1;
}
