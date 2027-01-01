#include <orion/user/gl_compat.h>
#include <orion/user/image.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "model.h"
#include "../../vendor/cgltf/cgltf.h"

#define MODEL_MAX_VERTICES 1048576
#define MODEL_MAX_TRIANGLES 2097152
#define MODEL_SHININESS_SCALE 18.0f    /* the shader's: roughness = exp(-shininess / 18) */
#define MODEL_MIN_ROUGHNESS 0.005f
#define MODEL_DIELECTRIC_SPECULAR 0.5f /* scener's level for glTF's F0 of 4% */
#define MODEL_GREY_TOLERANCE 0.002f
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
	static int serial;
	const cgltf_sampler *sampler = texture->sampler;
	out->serial = ++serial;
	out->minFilter = sampler && sampler->min_filter ? (int)sampler->min_filter : GL_LINEAR_MIPMAP_LINEAR;
	out->magFilter = sampler && sampler->mag_filter ? (int)sampler->mag_filter : GL_LINEAR;
	out->wrapS = sampler && sampler->wrap_s ? (int)sampler->wrap_s : GL_REPEAT;
	out->wrapT = sampler && sampler->wrap_t ? (int)sampler->wrap_t : GL_REPEAT;
	return 1;
}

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
	part->shininess = -MODEL_SHININESS_SCALE * logf(fminf(fmaxf(roughness, MODEL_MIN_ROUGHNESS), 1.0f));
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

/* Joint matrices of the file's own node transforms: glTF places a skinned mesh by its joints, not by its node. */
static mat4 *model_joints(model_file_t *f, const cgltf_skin *skin) {
	const cgltf_accessor *inverse = skin->inverse_bind_matrices;
	if (!skin->joints_count || (inverse && (inverse->count < skin->joints_count || inverse->type != cgltf_type_mat4))) {
		model_fail(f, "skin has no joints or too few bind matrices");
		return NULL;
	}
	mat4 *out = malloc(skin->joints_count * sizeof(mat4));
	for (cgltf_size i = 0; out && i < skin->joints_count; i++) {
		mat4 world, bind = mat4_identity();
		cgltf_node_transform_world(skin->joints[i], world.m);
		if (inverse) cgltf_accessor_read_float(inverse, i, bind.m, 16);
		out[i] = mat4_mul(world, bind);
	}
	if (!out) model_fail(f, "out of memory");
	return out;
}

static int model_blend(const model_attributes_t *a, cgltf_size vertex, const mat4 *joints, cgltf_size njoints, mat4 *out) {
	cgltf_uint j[4] = {0};
	float w[4] = {0}, total = 0;
	if (!cgltf_accessor_read_uint(a->joints, vertex, j, 4) || !cgltf_accessor_read_float(a->weights, vertex, w, 4)) return 0;
	memset(out, 0, sizeof(*out));
	for (int k = 0; k < 4; k++) {
		if (!(w[k] > 0)) continue;
		if (j[k] >= njoints) return 0;
		total += w[k];
		for (int c = 0; c < 16; c++) out->m[c] += joints[j[k]].m[c] * w[k];
	}
	if (total < MODEL_MIN_WEIGHT) return 0;
	for (int c = 0; c < 16; c++) out->m[c] /= total;
	return 1;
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

static int model_add_primitive(model_file_t *f, const cgltf_data *data, const cgltf_node *node, const cgltf_primitive *p, const mat4 *joints) {
	const cgltf_material *material = p->material;
	model_attributes_t a = model_attributes(p, material ? material->pbr_metallic_roughness.base_color_texture.texcoord : 0);
	if (p->type == cgltf_primitive_type_points || p->type == cgltf_primitive_type_lines) { model_warn(f, "points and lines are left out"); return 1; }
	if (p->type != cgltf_primitive_type_triangles) return model_fail(f, "triangle strips and fans are not supported");
	if (p->has_draco_mesh_compression) return model_fail(f, "compressed geometry is not supported");
	if (p->targets_count) model_warn(f, "morph targets are left out");
	if (!a.position || a.position->type != cgltf_type_vec3) return model_fail(f, "a mesh has no positions");
	cgltf_size corners = p->indices ? p->indices->count : a.position->count;
	if (a.position->count > MODEL_MAX_VERTICES || corners / 3 > MODEL_MAX_TRIANGLES) return model_fail(f, "a mesh is too large");
	if (joints && (!a.joints || !a.weights)) return model_fail(f, "a skinned mesh has no joint weights");

	model_part_t part = {0};
	Mesh *m = &part.mesh;
	mat4 place;
	float grey = 1;
	int nverts = (int)a.position->count, ok = 1;
	model_material(f, data, material, &part);
	if (part.image >= 0 && !a.uv) { model_warn(f, "a textured mesh has no texture coordinates"); part.image = -1; }
	cgltf_node_transform_world(node, place.m);
	for (int i = 0; i < nverts && ok; i++) {
		float pos[3] = {0}, nrm[3] = {0, 1, 0}, uv[2] = {0}, color[4] = {1, 1, 1, 1};
		ok = cgltf_accessor_read_float(a.position, (cgltf_size)i, pos, 3);
		if (a.normal) ok = ok && cgltf_accessor_read_float(a.normal, (cgltf_size)i, nrm, 3);
		if (a.uv) ok = ok && cgltf_accessor_read_float(a.uv, (cgltf_size)i, uv, 2);
		if (a.color) ok = ok && cgltf_accessor_read_float(a.color, (cgltf_size)i, color, 4);
		if (joints) ok = ok && model_blend(&a, (cgltf_size)i, joints, node->skin->joints_count, &place);
		if (!ok) break;
		mat4 inverse = mat4_affine_inverse(place);
		const float *n = inverse.m;
		vec3 at = mat4_xform_point(place, v3(pos[0], pos[1], pos[2]));
		vec3 normal = v3(n[0] * nrm[0] + n[1] * nrm[1] + n[2] * nrm[2], n[4] * nrm[0] + n[5] * nrm[1] + n[6] * nrm[2],
		                 n[8] * nrm[0] + n[9] * nrm[1] + n[10] * nrm[2]); /* the inverse transpose */
		float length = vlen(normal);
		ok = isfinite(at.x) && isfinite(at.y) && isfinite(at.z) && isfinite(length) && isfinite(uv[0]) && isfinite(uv[1]) && isfinite(color[0]);
		if (!ok) break;
		int k = mesh_add_vert(m, at, length > 0 ? vscale(normal, 1 / length) : v3(0, 1, 0));
		m->verts[k].u = uv[0]; m->verts[k].v = uv[1]; m->verts[k].g = color[0];
		grey = fminf(grey, color[0]);
		if (fabsf(color[0] - color[1]) > MODEL_GREY_TOLERANCE || fabsf(color[0] - color[2]) > MODEL_GREY_TOLERANCE) model_warn(f, "coloured vertices are shown grey");
	}
	if (!ok) { mesh_free(m); return model_fail(f, "a mesh has invalid vertices"); }
	part.shaded = grey < 1;
	const float *q = place.m;
	int mirrored = !joints && q[0] * (q[5] * q[10] - q[9] * q[6]) - q[4] * (q[1] * q[10] - q[9] * q[2]) + q[8] * (q[1] * q[6] - q[5] * q[2]) < 0;
	for (cgltf_size i = 0; i + 2 < corners; i += 3) {
		int t[3];
		for (int k = 0; k < 3; k++) t[k] = (int)(p->indices ? cgltf_accessor_read_index(p->indices, i + (cgltf_size)k) : i + (cgltf_size)k);
		if (t[0] >= nverts || t[1] >= nverts || t[2] >= nverts) { mesh_free(m); return model_fail(f, "a triangle has no such vertex"); }
		if (t[0] == t[1] || t[1] == t[2] || t[2] == t[0]) continue;
		if (mirrored) { int swap = t[1]; t[1] = t[2]; t[2] = swap; }
		if (!a.normal) { /* glTF asks for flat shading, so every face takes vertices of its own */
			vec3 o = m->verts[t[0]].pos, face = vcross(vsub(m->verts[t[1]].pos, o), vsub(m->verts[t[2]].pos, o));
			for (int k = 0; k < 3; k++) {
				Vertex v = m->verts[t[k]];
				t[k] = mesh_add_vert(m, v.pos, vnorm(face));
				m->verts[t[k]].u = v.u; m->verts[t[k]].v = v.v; m->verts[t[k]].g = v.g;
			}
		}
		mesh_add_tri(m, t[0], t[1], t[2]);
	}
	if (!m->ntris) { mesh_free(m); return 1; }
	part.openEdges = model_open_edges(m);
	if (part.openEdges && material && material->double_sided) { model_add_backs(m); part.openEdges = model_open_edges(m); }
	DA_PUSH(f->parts, f->nparts, f->cparts, part);
	return 1;
}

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
	for (cgltf_size i = 0; i < data->nodes_count; i++) {
		const cgltf_node *node = &data->nodes[i];
		if (!node->mesh || !model_in_scene(data, node)) continue;
		mat4 *joints = node->skin ? model_joints(f, node->skin) : NULL;
		int ok = !node->skin || joints;
		for (cgltf_size k = 0; ok && k < node->mesh->primitives_count; k++) ok = model_add_primitive(f, data, node, &node->mesh->primitives[k], joints);
		free(joints);
		if (!ok) return 0;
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
	for (int i = 0; i < f->nparts; i++) mesh_free(&f->parts[i].mesh);
	for (int i = 0; i < f->nimages; i++) image_free(f->images[i].pixels);
	free(f->parts); free(f->images);
	f->parts = NULL; f->images = NULL; f->nparts = f->cparts = f->nimages = 0;
}

const model_file_t *model_file(Scene *s, const char *path) {
	for (int i = 0; i < s->nmodelFiles; i++) if (!strcmp(s->modelFiles[i]->path, path)) return s->modelFiles[i];
	model_file_t *f = calloc(1, sizeof(*f));
	if (!f) return NULL;
	snprintf(f->path, sizeof(f->path), "%s", path);
	cgltf_options options = {0};
	cgltf_data *data = NULL;
	cgltf_result result = cgltf_parse_file(&options, path, &data);
	if (result == cgltf_result_success) result = cgltf_load_buffers(&options, data, path);
	if (result == cgltf_result_success) result = cgltf_validate(data);
	if (result != cgltf_result_success) model_fail(f, "%s", model_result(result));
	else model_read(f, data);
	cgltf_free(data);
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

void model_files_free_textures(Scene *s) {
	for (int i = 0; i < s->nmodelFiles; i++) for (int k = 0; k < s->modelFiles[i]->nimages; k++) {
		model_image_t *image = &s->modelFiles[i]->images[k];
		if (image->texture) glDeleteTextures(1, &image->texture);
		image->texture = 0;
	}
}

void model_files_free(Scene *s) {
	for (int i = 0; i < s->nmodelFiles; i++) { model_file_clear(s->modelFiles[i]); free(s->modelFiles[i]); }
	free(s->modelFiles);
	s->modelFiles = NULL; s->nmodelFiles = s->cmodelFiles = 0;
}
