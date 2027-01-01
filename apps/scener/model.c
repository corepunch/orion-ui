#include <orion/user/gl_compat.h>
#include <orion/user/image.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "model.h"
#include "walker_proxy.h"
#include "../../vendor/cgltf/cgltf.h"

#define MODEL_MAX_VERTICES 1048576
#define MODEL_MAX_TRIANGLES 2097152
#define MODEL_SHININESS_SCALE 18.0f    /* the shader's: roughness = exp(-shininess / 18) */
#define MODEL_MIN_ROUGHNESS 0.005f
#define MODEL_DIELECTRIC_SPECULAR 0.5f /* scener's level for glTF's F0 of 4% */
#define MODEL_GREY_TOLERANCE 0.002f
#define MODEL_MAX_JOINTS 65535
#define MODEL_MAX_IMAGE 16384
#define MODEL_MAX_KEYS 1048576
#define MODEL_MIN_WEIGHT 0.000001f

/* Extensions a file may require: the ones read here. */
static const char *model_extensions[] = { "KHR_materials_specular", "KHR_materials_unlit", "KHR_mesh_quantization" };

static void model_warn(model_file_t *f, const char *text) {
	if (strstr(f->warning, text)) return;
	size_t used = strlen(f->warning);
	snprintf(f->warning + used, sizeof(f->warning) - used, "%s%s", used ? "; " : "", text);
}

static int model_fail(model_file_t *f, const char *format, ...) {
	va_list args;
	va_start(args, format); vsnprintf(f->error, sizeof(f->error), format, args); va_end(args);
	return 0;
}

static const char *model_result(cgltf_result result) {
	switch (result) {
		case cgltf_result_file_not_found:  return "file not found";
		case cgltf_result_io_error:        return "file cannot be read";
		case cgltf_result_unknown_format:  return "not a glTF file";
		case cgltf_result_legacy_gltf:     return "glTF 1.0 is not supported";
		case cgltf_result_out_of_memory:   return "out of memory";
		case cgltf_result_data_too_short:  return "file is cut short";
		default:                           return "invalid glTF";
	}
}

static int model_image_serial(void) { static int serial; return ++serial; }

static int model_load_image(model_file_t *f, const cgltf_texture *texture, model_image_t *out) {
	const cgltf_image *source = texture->image;
	if (!source) return model_fail(f, "a texture uses an unsupported image format");
	if (source->buffer_view) {
		const uint8_t *bytes = cgltf_buffer_view_data(source->buffer_view);
		if (bytes) out->pixels = load_image_memory(bytes, source->buffer_view->size, &out->width, &out->height);
	} else if (source->uri && strncmp(source->uri, "data:", 5)) {
		char path[1024], uri[512];
		const char *slash = strrchr(f->path, '/');
		if (snprintf(uri, sizeof(uri), "%s", source->uri) >= (int)sizeof(uri)) return model_fail(f, "image path is too long");
		cgltf_decode_uri(uri);
		if (snprintf(path, sizeof(path), "%.*s%s", slash ? (int)(slash - f->path + 1) : 0, f->path, uri) >= (int)sizeof(path))
			return model_fail(f, "image path is too long");
		out->pixels = load_image(path, &out->width, &out->height);
	}
	if (!out->pixels) return model_fail(f, "cannot read image '%.60s'", source->name ? source->name : source->uri ? source->uri : "");
	const cgltf_sampler *sampler = texture->sampler;
	out->serial = model_image_serial();
	out->minFilter = sampler && sampler->min_filter ? (int)sampler->min_filter : GL_LINEAR_MIPMAP_LINEAR;
	out->magFilter = sampler && sampler->mag_filter ? (int)sampler->mag_filter : GL_LINEAR;
	out->wrapS = sampler && sampler->wrap_s ? (int)sampler->wrap_s : GL_REPEAT;
	out->wrapT = sampler && sampler->wrap_t ? (int)sampler->wrap_t : GL_REPEAT;
	return 1;
}

static float model_shininess(float roughness) { return -MODEL_SHININESS_SCALE * logf(fminf(fmaxf(roughness, MODEL_MIN_ROUGHNESS), 1.0f)); }

/* The finish scener can show. Textures other than the base colour are left out. */
static void model_material(model_file_t *f, const cgltf_data *data, const cgltf_material *m, model_part_t *part) {
	part->color = v3(1, 1, 1); part->specular = MODEL_DIELECTRIC_SPECULAR; part->image = -1;
	if (!m) return;
	const cgltf_pbr_metallic_roughness *pbr = &m->pbr_metallic_roughness;
	float roughness = pbr->roughness_factor;
	part->unlit = m->unlit != 0;
	if (m->has_pbr_specular_glossiness && !m->has_pbr_metallic_roughness) model_warn(f, "specular-glossiness materials are not supported");
	part->color = v3(pbr->base_color_factor[0], pbr->base_color_factor[1], pbr->base_color_factor[2]);
	part->metallic = pbr->metallic_factor;
	if (pbr->metallic_roughness_texture.texture) { part->metallic = 0; roughness = 1; } /* its factors mean nothing without the map */
	part->shininess = model_shininess(roughness);
	if (m->has_specular) part->specular *= m->specular.specular_factor;
	if (pbr->base_color_texture.texture) part->image = (int)cgltf_texture_index(data, pbr->base_color_texture.texture);
	if (m->alpha_mode != cgltf_alpha_mode_opaque) model_warn(f, "transparency is drawn opaque");
	if (pbr->metallic_roughness_texture.texture || m->normal_texture.texture || m->emissive_texture.texture)
		model_warn(f, "only base colour textures are shown");
}

typedef struct { const cgltf_accessor *position, *normal, *uv, *color, *joints, *weights; } model_attributes_t;

static model_attributes_t model_attributes(const cgltf_primitive *p, int uvSet) {
	model_attributes_t a = {0};
	for (cgltf_size i = 0; i < p->attributes_count; i++) {
		const cgltf_attribute *at = &p->attributes[i];
		switch (at->type) {
			case cgltf_attribute_type_position: a.position = at->data; break;
			case cgltf_attribute_type_normal:   a.normal = at->data; break;
			case cgltf_attribute_type_texcoord: if (at->index == uvSet) a.uv = at->data; break;
			case cgltf_attribute_type_color:    if (!at->index) a.color = at->data; break;
			case cgltf_attribute_type_joints:   if (!at->index) a.joints = at->data; break;
			case cgltf_attribute_type_weights:  if (!at->index) a.weights = at->data; break;
			default: break;
		}
	}
	return a;
}

static int model_open_edges(Mesh *m) {
	int open = 0;
	mesh_build_edges(m);
	for (int i = 0; i < m->nedges; i++) open += m->edges[i].t1 < 0;
	free(m->edges); m->edges = NULL; m->nedges = m->cedges = 0;
	return open;
}

/* An open two-sided sheet gets its back faces on vertices of their own, as <mesh twoSided> does, which also seals it
   for the stencil shadows. A closed mesh never shows its back. */
static void model_add_backs(Mesh *m) {
	int nv = m->nverts, nt = m->ntris;
	for (int i = 0; i < nv; i++) {
		Vertex v = m->verts[i];
		int k = mesh_add_vert(m, v.pos, vscale(v.nrm, -1));
		m->verts[k].u = v.u; m->verts[k].v = v.v; m->verts[k].g = v.g;
	}
	for (int i = 0; i < nt; i++) { Tri t = m->tris[i]; mesh_add_tri(m, nv + t.a, nv + t.c, nv + t.b); }
	m->twoSided = 1;
}

/* Places a part whose triangles and source vertices are complete, and closes it for shadows where it can be. */
static int model_finish_part(model_file_t *f, model_part_t *part, int doubleSided) {
	Mesh *m = &part->mesh;
	model_deform(f, part, m);
	for (int i = 0; i < m->nverts; i++) if (!isfinite(vlen(m->verts[i].pos)) || !isfinite(vlen(m->verts[i].nrm))) return model_fail(f, "a mesh has invalid vertices");
	part->openEdges = model_open_edges(m);
	if (part->openEdges && doubleSided) {
		int front = m->nverts;
		model_add_backs(m);
		part->source = realloc(part->source, (size_t)m->nverts * sizeof(model_vertex_t));
		for (int i = 0; i < front; i++) { part->source[front + i] = part->source[i]; part->source[front + i].nrm = vscale(part->source[i].nrm, -1); }
		part->openEdges = model_open_edges(m);
	}
	if (!part->openEdges && !m->twoSided && mesh_signed_volume(m) < 0) mesh_flip_winding(m); /* as scene_add_obj does */
	return 1;
}

static int model_source(const model_attributes_t *a, cgltf_size i, int joints, model_vertex_t *v) {
	float pos[3] = {0}, nrm[3] = {0, 1, 0}, total = 0;
	if (!cgltf_accessor_read_float(a->position, i, pos, 3) || (a->normal && !cgltf_accessor_read_float(a->normal, i, nrm, 3))) return 0;
	v->pos = v3(pos[0], pos[1], pos[2]); v->nrm = v3(nrm[0], nrm[1], nrm[2]);
	if (!joints) return 1;
	cgltf_uint j[4] = {0};
	if (!cgltf_accessor_read_uint(a->joints, i, j, 4) || !cgltf_accessor_read_float(a->weights, i, v->weight, 4)) return 0;
	for (int k = 0; k < 4; k++) {
		if (!(v->weight[k] > 0)) { v->weight[k] = 0; continue; }
		if (j[k] >= (cgltf_uint)joints) return 0;
		v->joint[k] = (unsigned short)j[k]; total += v->weight[k];
	}
	if (!(total >= MODEL_MIN_WEIGHT) || !isfinite(total)) return 0;
	for (int k = 0; k < 4; k++) v->weight[k] /= total;
	return 1;
}

static int model_add_part(model_file_t *f, const cgltf_data *data, const cgltf_node *node, const cgltf_primitive *p, model_part_t *part) {
	const cgltf_material *material = p->material;
	model_attributes_t a = model_attributes(p, material ? material->pbr_metallic_roughness.base_color_texture.texcoord : 0);
	if (p->type != cgltf_primitive_type_triangles) return model_fail(f, "triangle strips and fans are not supported");
	if (p->has_draco_mesh_compression) return model_fail(f, "compressed geometry is not supported");
	if (p->targets_count) model_warn(f, "morph targets are left out");
	if (!a.position || a.position->type != cgltf_type_vec3) return model_fail(f, "a mesh has no positions");
	cgltf_size corners = p->indices ? p->indices->count : a.position->count;
	if (a.position->count > MODEL_MAX_VERTICES || corners / 3 > MODEL_MAX_TRIANGLES) return model_fail(f, "a mesh is too large");
	part->node = (int)cgltf_node_index(data, node);
	part->skin = node->skin ? (int)cgltf_skin_index(data, node->skin) : -1;
	if (part->skin >= 0 && (!a.joints || !a.weights)) return model_fail(f, "a skinned mesh has no joint weights");

	Mesh *m = &part->mesh;
	float grey = 1;
	int nverts = (int)a.position->count, csource = nverts, nsource = 0;
	part->source = calloc((size_t)nverts, sizeof(model_vertex_t));
	if (!part->source) return model_fail(f, "out of memory");
	model_material(f, data, material, part);
	if (part->image >= 0 && !a.uv) { model_warn(f, "a textured mesh has no texture coordinates"); part->image = -1; }
	for (int i = 0; i < nverts; i++) {
		float uv[2] = {0}, color[4] = {1, 1, 1, 1};
		if (!model_source(&a, (cgltf_size)i, part->skin >= 0 ? f->skins[part->skin].count : 0, &part->source[nsource++]) ||
			(a.uv && !cgltf_accessor_read_float(a.uv, (cgltf_size)i, uv, 2)) || (a.color && !cgltf_accessor_read_float(a.color, (cgltf_size)i, color, 4)) ||
			!isfinite(uv[0]) || !isfinite(uv[1]) || !isfinite(color[0])) return model_fail(f, "a mesh has invalid vertices");
		int k = mesh_add_vert(m, v3(0, 0, 0), v3(0, 1, 0));
		m->verts[k].u = uv[0]; m->verts[k].v = uv[1]; m->verts[k].g = color[0];
		grey = fminf(grey, color[0]);
		if (fabsf(color[0] - color[1]) > MODEL_GREY_TOLERANCE || fabsf(color[0] - color[2]) > MODEL_GREY_TOLERANCE) model_warn(f, "coloured vertices are shown grey");
	}
	part->shaded = grey < 1;
	const float *q = f->world[part->node].m;
	int mirrored = part->skin < 0 && q[0] * (q[5] * q[10] - q[9] * q[6]) - q[4] * (q[1] * q[10] - q[9] * q[2]) + q[8] * (q[1] * q[6] - q[5] * q[2]) < 0;
	for (cgltf_size i = 0; i + 2 < corners; i += 3) {
		int t[3];
		for (int k = 0; k < 3; k++) t[k] = (int)(p->indices ? cgltf_accessor_read_index(p->indices, i + (cgltf_size)k) : i + (cgltf_size)k);
		if (t[0] >= nverts || t[1] >= nverts || t[2] >= nverts) return model_fail(f, "a triangle has no such vertex");
		if (t[0] == t[1] || t[1] == t[2] || t[2] == t[0]) continue;
		if (!a.normal) { /* glTF asks for flat shading, so every face takes vertices of its own */
			vec3 o = part->source[t[0]].pos, face = vnorm(vcross(vsub(part->source[t[1]].pos, o), vsub(part->source[t[2]].pos, o)));
			for (int k = 0; k < 3; k++) {
				Vertex v = m->verts[t[k]];
				model_vertex_t from = part->source[t[k]];
				from.nrm = face;
				t[k] = mesh_add_vert(m, v.pos, v.nrm);
				m->verts[t[k]].u = v.u; m->verts[t[k]].v = v.v; m->verts[t[k]].g = v.g;
				DA_PUSH(part->source, nsource, csource, from);
			}
		}
		if (mirrored) { int swap = t[1]; t[1] = t[2]; t[2] = swap; }
		mesh_add_tri(m, t[0], t[1], t[2]);
	}
	if (!m->ntris) return 1;
	return model_finish_part(f, part, material && material->double_sided);
}

static void model_part_clear(model_part_t *part) {
	for (int i = 0; i < part->nposed; i++) { mesh_free(part->posed[i]); free(part->posed[i]); }
	free(part->posed); free(part->source);
	mesh_free(&part->mesh);
}

static int model_add_primitive(model_file_t *f, const cgltf_data *data, const cgltf_node *node, const cgltf_primitive *p) {
	if (p->type == cgltf_primitive_type_points || p->type == cgltf_primitive_type_lines) { model_warn(f, "points and lines are left out"); return 1; }
	model_part_t part = {0};
	int ok = model_add_part(f, data, node, p, &part);
	if (ok && part.mesh.ntris) DA_PUSH(f->parts, f->nparts, f->cparts, part);
	else model_part_clear(&part);
	return ok;
}

static int model_read_nodes(model_file_t *f, const cgltf_data *data) {
	int n = (int)data->nodes_count, placed = 0;
	f->nodes = calloc((size_t)n + 1, sizeof(model_node_t)); f->world = calloc((size_t)n + 1, sizeof(mat4)); f->order = calloc((size_t)n + 1, sizeof(int));
	char *done = calloc((size_t)n + 1, 1);
	if (!f->nodes || !f->world || !f->order || !done) { free(done); return model_fail(f, "out of memory"); }
	f->nnodes = n;
	for (int i = 0; i < n; i++) {
		const cgltf_node *from = &data->nodes[i];
		model_node_t *to = &f->nodes[i];
		to->parent = from->parent ? (int)cgltf_node_index(data, from->parent) : -1;
		to->fixed = from->has_matrix != 0;
		cgltf_node_transform_local(from, to->matrix.m);
		to->pos = v3(from->translation[0], from->translation[1], from->translation[2]);
		to->rot = (quat){from->rotation[3], from->rotation[0], from->rotation[1], from->rotation[2]};
		to->scale = v3(from->scale[0], from->scale[1], from->scale[2]);
	}
	for (int before = -1; placed < n && before != placed;) {
		before = placed;
		for (int i = 0; i < n; i++) if (!done[i] && (f->nodes[i].parent < 0 || done[f->nodes[i].parent])) { f->order[placed++] = i; done[i] = 1; }
	}
	free(done);
	return placed == n ? 1 : model_fail(f, "nodes form a loop");
}

static int model_read_skins(model_file_t *f, const cgltf_data *data) {
	f->skins = calloc(data->skins_count + 1, sizeof(model_skin_t));
	if (!f->skins) return model_fail(f, "out of memory");
	f->nskins = (int)data->skins_count;
	for (int i = 0; i < f->nskins; i++) {
		const cgltf_skin *from = &data->skins[i];
		const cgltf_accessor *inverse = from->inverse_bind_matrices;
		model_skin_t *to = &f->skins[i];
		size_t n = from->joints_count;
		if (!n || n > MODEL_MAX_JOINTS || (inverse && (inverse->count < n || inverse->type != cgltf_type_mat4)))
			return model_fail(f, "a skin has no joints, too many, or too few bind matrices");
		to->nodes = malloc(n * sizeof(int)); to->bind = malloc(n * sizeof(mat4)); to->place = malloc(n * sizeof(mat4)); to->turn = malloc(n * sizeof(mat4));
		if (!to->nodes || !to->bind || !to->place || !to->turn) return model_fail(f, "out of memory");
		to->count = (int)n;
		for (size_t k = 0; k < n; k++) {
			to->nodes[k] = (int)cgltf_node_index(data, from->joints[k]);
			to->bind[k] = mat4_identity();
			if (inverse && !cgltf_accessor_read_float(inverse, k, to->bind[k].m, 16)) return model_fail(f, "a bind matrix cannot be read");
		}
	}
	return 1;
}

/* The numbers of one accessor, read once however many channels share it. A track that never changes keeps one key. */
static const model_track_t *model_track(model_file_t *f, const cgltf_data *data, const cgltf_accessor *a, int width, int perKey) {
	model_track_t *t = &f->tracks[cgltf_accessor_index(data, a)];
	if (t->values) return t;
	size_t n = a->count * (size_t)width, row = (size_t)width * (size_t)perKey;
	float *v = a->count && (int)cgltf_num_components(a->type) == width ? malloc(n * sizeof(float)) : NULL;
	if (!v) return NULL;
	if (cgltf_accessor_unpack_floats(a, v, n) != n) { free(v); return NULL; }
	for (size_t i = 0; i < n; i++) if (!isfinite(v[i])) { free(v); return NULL; }
	t->keys = (int)(a->count / (size_t)perKey);
	if (perKey == 1 && width > 1) {
		size_t k = 1;
		while (k < a->count && !memcmp(v, v + k * row, row * sizeof(float))) k++;
		if (k == a->count) { float *one = realloc(v, row * sizeof(float)); if (one) v = one; t->keys = 1; }
	}
	t->values = v;
	return t;
}

static int model_read_clips(model_file_t *f, const cgltf_data *data) {
	f->clips = calloc(data->animations_count + 1, sizeof(model_clip_t));
	f->tracks = calloc(data->accessors_count + 1, sizeof(model_track_t));
	if (!f->clips || !f->tracks) return model_fail(f, "out of memory");
	f->nclips = (int)data->animations_count; f->ntracks = (int)data->accessors_count;
	for (int i = 0; i < f->nclips; i++) {
		const cgltf_animation *from = &data->animations[i];
		model_clip_t *clip = &f->clips[i];
		if (from->name) snprintf(clip->name, sizeof(clip->name), "%s", from->name);
		else snprintf(clip->name, sizeof(clip->name), "%d", i);
		clip->channels = calloc(from->channels_count + 1, sizeof(model_channel_t));
		if (!clip->channels) return model_fail(f, "out of memory");
		for (cgltf_size k = 0; k < from->channels_count; k++) {
			const cgltf_animation_channel *c = &from->channels[k];
			const cgltf_animation_sampler *sampler = c->sampler;
			if (!c->target_node) continue;
			if (c->target_path == cgltf_animation_path_type_weights) { model_warn(f, "morph targets are left out"); continue; }
			model_channel_t to = {.node = (int)cgltf_node_index(data, c->target_node)};
			to.path = c->target_path == cgltf_animation_path_type_rotation ? MODEL_TURN : c->target_path == cgltf_animation_path_type_scale ? MODEL_SCALE : MODEL_MOVE;
			to.ease = sampler->interpolation == cgltf_interpolation_type_step ? MODEL_STEP : sampler->interpolation == cgltf_interpolation_type_cubic_spline ? MODEL_CUBIC : MODEL_LINEAR;
			int cubic = to.ease == MODEL_CUBIC ? 3 : 1;
			if (f->nodes[to.node].fixed) return model_fail(f, "clip '%.40s' moves a node placed by a matrix", clip->name);
			if (sampler->output->count != sampler->input->count * (cgltf_size)cubic) return model_fail(f, "clip '%.40s' has a wrong number of keys", clip->name);
			const model_track_t *times = model_track(f, data, sampler->input, 1, 1), *values = model_track(f, data, sampler->output, to.path == MODEL_TURN ? 4 : 3, cubic);
			if (!times || !values) return model_fail(f, "clip '%.40s' has unreadable keys", clip->name);
			for (int t = 1; t < times->keys; t++) if (times->values[t] < times->values[t - 1]) return model_fail(f, "clip '%.40s' has keys out of order", clip->name);
			clip->duration = fmaxf(clip->duration, times->values[times->keys - 1]);
			to.times = times->values; to.values = values->values; to.keys = values->keys;
			clip->channels[clip->nchannels++] = to;
		}
	}
	return 1;
}

/* ---- Posing: from here on nothing knows glTF. ---- */

int model_clip(const model_file_t *f, const char *name) {
	for (int i = 0; i < f->nclips; i++) if (!strcmp(f->clips[i].name, name)) return i;
	return -1;
}

float model_play_time(const model_play_t *play, float sceneTime) {
	float t = sceneTime * play->speed + play->offset, length = play->file->clips[play->clip].duration;
	if (!(length > 0)) return 0;
	if (!play->loop) return fminf(fmaxf(t, 0), length);
	t = fmodf(t, length);
	return t < 0 ? t + length : t;
}

static void model_sample(const model_channel_t *c, float time, float *out) {
	int width = c->path == MODEL_TURN ? 4 : 3, last = c->keys - 1, cubic = c->ease == MODEL_CUBIC, row = width * (cubic ? 3 : 1);
	const float *v = c->values + (cubic ? width : 0);
	int a = 0, b = last;
	if (last <= 0 || time <= c->times[0]) { memcpy(out, v, (size_t)width * sizeof(float)); return; }
	if (time >= c->times[last]) { memcpy(out, v + last * row, (size_t)width * sizeof(float)); return; }
	while (b - a > 1) { int mid = (a + b) / 2; if (c->times[mid] <= time) a = mid; else b = mid; }
	float span = c->times[b] - c->times[a], u = span > 0 ? (time - c->times[a]) / span : 0;
	const float *p = v + a * row, *q = v + b * row;
	if (c->ease == MODEL_STEP) memcpy(out, p, (size_t)width * sizeof(float));
	else if (cubic) {
		float u2 = u * u, u3 = u2 * u;
		for (int i = 0; i < width; i++) out[i] = (2 * u3 - 3 * u2 + 1) * p[i] + (u3 - 2 * u2 + u) * span * p[i + width] + (3 * u2 - 2 * u3) * q[i] + (u3 - u2) * span * q[i - width];
	} else if (c->path == MODEL_TURN) {
		quat r = quat_slerp((quat){p[3], p[0], p[1], p[2]}, (quat){q[3], q[0], q[1], q[2]}, u);
		out[0] = r.x; out[1] = r.y; out[2] = r.z; out[3] = r.w;
	} else for (int i = 0; i < width; i++) out[i] = p[i] + (q[i] - p[i]) * u;
}

static mat4 model_turn(mat4 m) { /* the inverse transpose, for normals */
	mat4 inverse = mat4_affine_inverse(m), out = mat4_identity();
	for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) out.m[c * 4 + r] = inverse.m[r * 4 + c];
	return out;
}

static mat4 model_node_matrix(const model_node_t *n) {
	if (n->fixed) return n->matrix;
	mat4 m = mat4_from_quat(n->rot);
	for (int r = 0; r < 3; r++) { m.m[r] *= n->scale.x; m.m[4 + r] *= n->scale.y; m.m[8 + r] *= n->scale.z; }
	m.m[12] = n->pos.x; m.m[13] = n->pos.y; m.m[14] = n->pos.z;
	return m;
}

void model_pose(model_file_t *f, int clip, float seconds) {
	model_node_t *local = malloc((size_t)(f->nnodes + 1) * sizeof(*local));
	if (!local) return;
	memcpy(local, f->nodes, (size_t)f->nnodes * sizeof(*local));
	for (int i = 0; clip >= 0 && i < f->clips[clip].nchannels; i++) {
		const model_channel_t *c = &f->clips[clip].channels[i];
		float v[4];
		model_sample(c, seconds, v);
		if (c->path == MODEL_TURN) local[c->node].rot = (quat){v[3], v[0], v[1], v[2]};
		else if (c->path == MODEL_SCALE) local[c->node].scale = v3(v[0], v[1], v[2]);
		else local[c->node].pos = v3(v[0], v[1], v[2]);
	}
	for (int k = 0; k < f->nnodes; k++) {
		const model_node_t *n = &local[f->order[k]];
		mat4 m = model_node_matrix(n);
		f->world[f->order[k]] = n->parent < 0 ? m : mat4_mul(f->world[n->parent], m);
	}
	free(local);
	for (int i = 0; i < f->nskins; i++) for (int k = 0; k < f->skins[i].count; k++) {
		f->skins[i].place[k] = mat4_mul(f->world[f->skins[i].nodes[k]], f->skins[i].bind[k]);
		f->skins[i].turn[k] = model_turn(f->skins[i].place[k]);
	}
}

void model_deform(const model_file_t *f, const model_part_t *part, Mesh *m) {
	const model_skin_t *skin = part->skin >= 0 ? &f->skins[part->skin] : NULL;
	mat4 place = f->world[part->node], turn = model_turn(place);
	for (int i = 0; i < m->nverts; i++) {
		const model_vertex_t *v = &part->source[i];
		vec3 pos = v3(0, 0, 0), nrm = v3(0, 0, 0);
		if (!skin) { pos = mat4_xform_point(place, v->pos); nrm = mat4_xform_dir(turn, v->nrm); }
		else for (int k = 0; k < 4; k++) if (v->weight[k] > 0) {
			pos = vadd(pos, vscale(mat4_xform_point(skin->place[v->joint[k]], v->pos), v->weight[k]));
			nrm = vadd(nrm, vscale(mat4_xform_dir(skin->turn[v->joint[k]], v->nrm), v->weight[k]));
		}
		float length = vlen(nrm);
		m->verts[i].pos = pos;
		m->verts[i].nrm = length > 0 ? vscale(nrm, 1 / length) : v3(0, 1, 0);
	}
	m->rev++;
}

Mesh *model_part_lend(model_part_t *part) {
	for (int i = 0; i < part->nposed; i++) if (part->posed[i]->refs == 1) { part->posed[i]->refs++; return part->posed[i]; }
	Mesh *m = malloc(sizeof(*m));
	if (!m) return NULL;
	*m = model_part_mesh(part);
	mesh_build_edges(m);
	m->moving = 1; m->serial = mesh_next_serial();
	m->refs = 2; /* the file's and the borrower's */
	DA_PUSH(part->posed, part->nposed, part->cposed, m);
	return m;
}

#include "model_build.h"

/* ---- Files ---- */

static int model_in_scene(const cgltf_data *data, const cgltf_node *node) {
	const cgltf_scene *scene = data->scene ? data->scene : data->scenes_count ? data->scenes : NULL;
	if (!scene) return 1;
	while (node->parent) node = node->parent;
	for (cgltf_size i = 0; i < scene->nodes_count; i++) if (scene->nodes[i] == node) return 1;
	return 0;
}

static int model_read(model_file_t *f, cgltf_data *data) {
	for (cgltf_size i = 0; i < data->extensions_required_count; i++) {
		int known = 0;
		for (size_t k = 0; k < sizeof(model_extensions) / sizeof(model_extensions[0]); k++) known |= !strcmp(data->extensions_required[i], model_extensions[k]);
		if (!known) return model_fail(f, "required extension %s is not supported", data->extensions_required[i]);
	}
	if (!model_read_nodes(f, data) || !model_read_skins(f, data)) return 0;
	for (int skin = 0; skin < f->nskins; skin++) {
		int joints[WALKER_PROXY_JOINTS];
		for (int i = 0; i < WALKER_PROXY_JOINTS; i++) joints[i] = -1;
		for (int k = 0; k < f->skins[skin].count; k++) {
			int node = f->skins[skin].nodes[k];
			if (node < 0 || node >= f->nnodes) continue;
			int slot = walker_proxy_joint_slot(data->nodes[node].name);
			if (slot >= 0) joints[slot] = joints[slot] == -1 ? node : -2;
		}
		int complete = 1;
		for (int i = 0; i < WALKER_PROXY_JOINTS; i++) if (joints[i] < 0) complete = 0;
		if (!complete) continue;
		if (f->walkerProxySupported) { f->walkerProxySupported = 0; break; }
		memcpy(f->walkerProxyJoint, joints, sizeof(joints));
		f->walkerProxySupported = 1;
	}
	if (!model_read_clips(f, data)) return 0;
	model_pose(f, -1, 0);
	for (cgltf_size i = 0; i < data->nodes_count; i++) {
		const cgltf_node *node = &data->nodes[i];
		if (!node->mesh || !model_in_scene(data, node)) continue;
		for (cgltf_size k = 0; k < node->mesh->primitives_count; k++) if (!model_add_primitive(f, data, node, &node->mesh->primitives[k])) return 0;
	}
	if (!f->nparts) return model_fail(f, "file has no triangles");
	f->images = calloc(data->textures_count ? data->textures_count : 1, sizeof(*f->images));
	if (!f->images) return model_fail(f, "out of memory");
	f->nimages = (int)data->textures_count;
	for (int i = 0; i < f->nparts; i++) {
		int image = f->parts[i].image;
		if (image >= 0 && !f->images[image].pixels && !model_load_image(f, &data->textures[image], &f->images[image])) return 0;
	}
	return 1;
}

static void model_file_clear(model_file_t *f) {
	for (int i = 0; i < f->nparts; i++) model_part_clear(&f->parts[i]);
	for (int i = 0; i < f->nimages; i++) image_free(f->images[i].pixels);
	for (int i = 0; i < f->nskins; i++) { free(f->skins[i].nodes); free(f->skins[i].bind); free(f->skins[i].place); free(f->skins[i].turn); }
	for (int i = 0; i < f->nclips; i++) free(f->clips[i].channels);
	for (int i = 0; i < f->ntracks; i++) free(f->tracks[i].values);
	free(f->parts); free(f->images); free(f->nodes); free(f->order); free(f->world); free(f->skins); free(f->clips); free(f->tracks);
	f->parts = NULL; f->images = NULL; f->nodes = NULL; f->order = NULL; f->world = NULL; f->skins = NULL; f->clips = NULL; f->tracks = NULL;
	f->nparts = f->cparts = f->nimages = f->nnodes = f->nskins = f->nclips = f->ntracks = f->ctracks = 0;
}

static void model_file_free(model_file_t *f) {
	model_file_clear(f);
	for (int i = 0; i < f->nreads; i++) { free(f->reads[i].key); free(f->reads[i].value); }
	free(f->reads); free(f);
}

static void model_load(model_file_t *f, const char *path) {
	cgltf_options options = {0};
	cgltf_data *data = NULL;
	cgltf_result result = cgltf_parse_file(&options, path, &data);
	if (result == cgltf_result_success) result = cgltf_load_buffers(&options, data, path);
	if (result == cgltf_result_success) result = cgltf_validate(data);
	if (result != cgltf_result_success) model_fail(f, "%s", model_result(result));
	else model_read(f, data);
	cgltf_free(data);
}

model_file_t *model_file(Scene *s, const model_source_t *from) {
	for (int i = 0; i < s->nmodelFiles; i++) {
		model_file_t *f = s->modelFiles[i];
		if (!f->stale && (from->plugin ? model_built_alike(f, from) : !f->plugin[0] && !strcmp(f->path, from->path))) return f;
	}
	model_file_t *f = calloc(1, sizeof(*f));
	if (!f) return NULL;
	snprintf(f->path, sizeof(f->path), "%s", from->plugin ? from->folder : from->path);
	if (from->plugin) { snprintf(f->plugin, sizeof(f->plugin), "%s", from->plugin); model_build(f, from); }
	else model_load(f, from->path);
	if (f->error[0]) model_file_clear(f);
	DA_PUSH(s->modelFiles, s->nmodelFiles, s->cmodelFiles, f);
	return f;
}

Mesh model_part_mesh(const model_part_t *part) {
	const Mesh *from = &part->mesh;
	Mesh m = {0};
	m.verts = malloc((size_t)from->nverts * sizeof(Vertex));
	m.tris = malloc((size_t)from->ntris * sizeof(Tri));
	if (!m.verts || !m.tris) { free(m.verts); free(m.tris); return (Mesh){0}; }
	memcpy(m.verts, from->verts, (size_t)from->nverts * sizeof(Vertex));
	memcpy(m.tris, from->tris, (size_t)from->ntris * sizeof(Tri));
	m.nverts = m.cverts = from->nverts; m.ntris = m.ctris = from->ntris; m.twoSided = from->twoSided;
	return m;
}

unsigned model_image_texture(model_image_t *image) {
	if (image->texture || !image->pixels) return image->texture;
	glGenTextures(1, &image->texture);
	glBindTexture(GL_TEXTURE_2D, image->texture);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, image->wrapS);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, image->wrapT);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, image->minFilter);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, image->magFilter);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, image->width, image->height, 0, GL_RGBA, GL_UNSIGNED_BYTE, image->pixels);
	if (image->minFilter != GL_NEAREST && image->minFilter != GL_LINEAR) glGenerateMipmap(GL_TEXTURE_2D);
	glBindTexture(GL_TEXTURE_2D, 0);
	return image->texture;
}

static void model_file_free_textures(model_file_t *f) {
	for (int k = 0; k < f->nimages; k++) {
		if (f->images[k].texture) glDeleteTextures(1, &f->images[k].texture);
		f->images[k].texture = 0;
	}
}

void model_files_free_textures(Scene *s) { for (int i = 0; i < s->nmodelFiles; i++) model_file_free_textures(s->modelFiles[i]); }

void model_files_free_stale(Scene *s) {
	int kept = 0;
	for (int i = 0; i < s->nmodelFiles; i++) {
		model_file_t *f = s->modelFiles[i];
		if (!f->stale) { s->modelFiles[kept++] = f; continue; }
		model_file_free_textures(f);
		model_file_free(f);
	}
	s->nmodelFiles = kept;
}

void model_files_free(Scene *s) {
	for (int i = 0; i < s->nmodelFiles; i++) model_file_free(s->modelFiles[i]);
	free(s->modelFiles);
	s->modelFiles = NULL; s->nmodelFiles = s->cmodelFiles = 0;
}
