/* Native build stamp and GLB read-back for BaseMesh's Scener character workflow.
 * Usage: character_workflow stamp|review --characters DIR --body BASE --out DIR NAME
 * Returns 0 on success; 1 for usage/name errors; 2 for missing, changed or invalid data. */
#include <sys/stat.h>
#include <dirent.h>
#include <limits.h>
#include "../../plugins/models/character/spec.h"
#include "../../../../vendor/cgltf/cgltf.h"


typedef struct { int order; char name[256]; } workflow_name_t;
static int workflow_name_compare(const void *a, const void *b) {
	const workflow_name_t *x = a, *y = b;
	if (x->order != y->order) return (x->order > y->order) - (x->order < y->order);
	return strcmp(x->name, y->name);
}
static int workflow_list(const char *folder) {
	DIR *dir = opendir(folder);
	if (!dir) { fprintf(stderr, "cannot open character directory: %s\n", folder); return 2; }
	workflow_name_t rows[256]; int count = 0; struct dirent *entry;
	while ((entry = readdir(dir))) {
		size_t length = strlen(entry->d_name);
		if (length < 5 || strcmp(entry->d_name + length - 4, ".xml")) continue;
		if (count == (int)(sizeof rows / sizeof *rows) || length - 4 >= sizeof rows[count].name) { closedir(dir); return 2; }
		memcpy(rows[count].name, entry->d_name, length - 4); rows[count].name[length - 4] = 0;
		for (size_t j = 0; j < length - 4; j++) {
			char c = rows[count].name[j];
			if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) { closedir(dir); fprintf(stderr, "%s: invalid character filename\n", entry->d_name); return 2; }
		}
		char path[4096], error[CHARACTER_ERROR] = {0}; uint8_t *bytes = NULL; size_t size = 0;
		if (snprintf(path, sizeof path, "%s/%s", folder, entry->d_name) >= (int)sizeof path || !read_file(path, &bytes, &size)) { closedir(dir); return 2; }
		json_t *doc = spec_xml_parse((char *)bytes, size, error); free(bytes);
		if (!doc) { closedir(dir); fprintf(stderr, "%s: invalid character specification\n", entry->d_name); return 2; }
		const json_t *order = json_get(doc, "order");
		if (order && order->kind != JSON_NULL) {
			if (order->kind != JSON_NUMBER || !order->integer || order->number < 0 || order->number > INT_MAX) { json_free(doc); closedir(dir); fprintf(stderr, "%s: invalid published order\n", entry->d_name); return 2; }
			rows[count].order = (int)order->number; count++;
		}
		json_free(doc);
	}
	closedir(dir);
	qsort(rows, (size_t)count, sizeof *rows, workflow_name_compare);
	for (int i = 0; i < count; i++) printf("%s%s", i ? " " : "", rows[i].name);
	putchar('\n');
	return count ? 0 : 2;
}

static bool workflow_digest(const char *path, char hex[65]) {
	uint8_t *data = NULL;
	size_t size = 0;
	if (!read_file(path, &data, &size)) return false;
	sha256_hex(data, size, hex);
	free(data);
	return true;
}

static bool workflow_paths(const char *out, const char *characters, const char *body,
			   const char *name, char path[5][4096]) {
	int n[5] = {
		snprintf(path[0], 4096, "%s/%s.xml", characters, name),
		snprintf(path[1], 4096, "%s/%s.jpg", characters, name),
		snprintf(path[2], 4096, "%s", body),
		snprintf(path[3], 4096, "%s/%s/%s.glb", out, name, name),
		snprintf(path[4], 4096, "%s/%s/Review.json", out, name)
	};
	for (int i = 0; i < 5; i++) if (n[i] < 0 || n[i] >= 4096) return false;
	return true;
}

static bool workflow_report(const char *path, const char *name) {
	uint8_t *data = NULL;
	size_t size = 0;
	if (!read_file(path, &data, &size)) return false;
	uint8_t *terminated = realloc(data, size + 1);
	if (!terminated) { free(data); return false; }
	data = terminated;
	data[size] = 0;
	char expected[256];
	snprintf(expected, sizeof expected, "\"name\":\"%s\"", name);
	bool good = strstr((char *)data, expected) && strstr((char *)data, "\"coverageComplete\":true") &&
		strstr((char *)data, "\"passed\":true");
	free(data);
	return good;
}

static bool workflow_skin(const cgltf_primitive *prim, cgltf_size joint_count) {
	const cgltf_accessor *weights = NULL, *joints = NULL;
	for (cgltf_size i = 0; i < prim->attributes_count; i++) {
		const cgltf_attribute *a = &prim->attributes[i];
		if (a->type != cgltf_attribute_type_weights && a->type != cgltf_attribute_type_joints) continue;
		bool weight = a->type == cgltf_attribute_type_weights;
		const cgltf_accessor **slot = weight ? &weights : &joints;
		if (a->index || *slot || !a->data || a->data->type != cgltf_type_vec4 ||
		    a->data->component_type != cgltf_component_type_r_8u || !!a->data->normalized != weight) return false;
		*slot = a->data;
	}
	if (!weights || !joints || !weights->count || weights->count != joints->count) return false;
	for (cgltf_size i = 0; i < weights->count; i++) {
		cgltf_uint w[4], j[4];
		if (!cgltf_accessor_read_uint(weights, i, w, 4) || !cgltf_accessor_read_uint(joints, i, j, 4) ||
		    w[0] + w[1] + w[2] + w[3] != UINT8_MAX) return false;
		for (int k = 0; k < 4; k++) {
			if (j[k] >= joint_count) return false;
			for (int l = 0; l < k; l++) if (w[k] && w[l] && j[k] == j[l]) return false;
		}
	}
	return true;
}

static bool workflow_glb(const char *path) {
	cgltf_options options = {0};
	cgltf_data *data = NULL;
	cgltf_result result = cgltf_parse_file(&options, path, &data);
	if (result != cgltf_result_success || !data) { if (data) cgltf_free(data); return false; }
	result = cgltf_load_buffers(&options, data, path);
	if (result == cgltf_result_success) result = cgltf_validate(data);
	bool valid = result == cgltf_result_success;
	for (cgltf_size m = 0; valid && m < data->meshes_count; m++) {
		const cgltf_mesh *mesh = &data->meshes[m];
		for (cgltf_size i = 0; valid && i < mesh->primitives_count; i++)
			valid = data->skins_count == 1 && workflow_skin(&mesh->primitives[i], data->skins[0].joints_count);
	}
	cgltf_free(data);
	return valid;
}

static bool workflow_files(FILE *out, char path[5][4096]) {
	static const char *const keys[] = {"spec", "drawing", "body", "model", "report"};
	for (int i = 0; i < 5; i++) {
		char digest[65];
		if (!workflow_digest(path[i], digest)) return false;
		if (out && fprintf(out, "%s\t%s\t%s\n", keys[i], digest, path[i]) < 0) return false;
	}
	return true;
}

static bool workflow_stamp(const char *out, char path[5][4096], const char *name) {
	char stamp[4096];
	if (snprintf(stamp, sizeof stamp, "%s/%s/Build.sha256", out, name) >= (int)sizeof stamp || !workflow_report(path[4], name)) return false;
	FILE *file = fopen(stamp, "wb");
	if (!file) return false;
	bool good = fprintf(file, "scener-character-build-v1\nname\t%s\n", name) >= 0 && workflow_files(file, path);
	if (fclose(file)) good = false;
	return good;
}

static bool workflow_review(const char *out, char path[5][4096], const char *name) {
	char stamp[4096];
	if (snprintf(stamp, sizeof stamp, "%s/%s/Build.sha256", out, name) >= (int)sizeof stamp || !workflow_report(path[4], name)) return false;
	FILE *file = fopen(stamp, "rb");
	if (!file) return false;
	char line[8192];
	bool good = fgets(line, sizeof line, file) && !strcmp(line, "scener-character-build-v1\n") &&
		fgets(line, sizeof line, file);
	char expected_name[512];
	snprintf(expected_name, sizeof expected_name, "name\t%s\n", name);
	good = good && !strcmp(line, expected_name);
	static const char *const keys[] = {"spec", "drawing", "body", "model", "report"};
	for (int i = 0; good && i < 5; i++) {
		char actual[65], expected[8192];
		if (!workflow_digest(path[i], actual) || !fgets(line, sizeof line, file)) { good = false; break; }
		int n = snprintf(expected, sizeof expected, "%s\t%s\t%s\n", keys[i], actual, path[i]);
		good = n > 0 && n < (int)sizeof expected && !strcmp(line, expected);
	}
	if (fgets(line, sizeof line, file)) good = false;
	if (fclose(file)) good = false;
	if (good) good = workflow_glb(path[3]);
	return good;
}

int main(int argc, char **argv) {
	if (argc == 4 && !strcmp(argv[1], "list") && !strcmp(argv[2], "--characters")) return workflow_list(argv[3]);
	if (argc != 9 || (strcmp(argv[1], "stamp") && strcmp(argv[1], "review")) ||
	    strcmp(argv[2], "--characters") || strcmp(argv[4], "--body") || strcmp(argv[6], "--out")) {
		fprintf(stderr, "usage: %s list --characters DIR | stamp|review --characters DIR --body BASE --out DIR NAME\n", argv[0]);
		return 1;
	}
	const char *mode = argv[1], *characters = argv[3], *body = argv[5], *out = argv[7], *name = argv[8];
	if (!*name || strpbrk(name, "/\\\t\n")) { fprintf(stderr, "%s: invalid character name\n", name); return 1; }
	char path[5][4096];
	if (!workflow_paths(out, characters, body, name, path)) { fprintf(stderr, "%s: path too long\n", name); return 2; }
	bool good = !strcmp(mode, "stamp") ? workflow_stamp(out, path, name) : workflow_review(out, path, name);
	if (!good) { fprintf(stderr, "%s: native report, source digest or GLB read-back failed\n", name); return 2; }
	printf("%s: %s passed; source and GLB digests match; cgltf read-back passed\n", name, mode);
	return 0;
}
