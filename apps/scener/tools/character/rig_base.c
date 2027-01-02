/* Write the Scener rig arrays directly from Harbor District's native pose plist. */
#include <CoreFoundation/CoreFoundation.h>
#include <libkern/OSByteOrder.h>
#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <dirent.h>
#include <limits.h>
#include <unistd.h>
#include "origin_map.h"
#include "../../plugins/models/character/hand_relief.h"
#include "../../plugins/models/character/make.h"

typedef struct {
	uint8_t *data;
	size_t size, capacity;
} buffer_t;

static const char *clips[] = {"idle", "walk", "run", "jump", "jump-running"};
static const uint8_t magic[16] = "scener body 1";

static void fail(const char *message) {
	fprintf(stderr, "character-rig: %s\n", message);
	exit(1);
}

static bool reserve(buffer_t *buffer, size_t add) {
	if (add > SIZE_MAX - buffer->size) return false;
	size_t needed = buffer->size + add;
	if (needed <= buffer->capacity) return true;
	size_t capacity = buffer->capacity ? buffer->capacity : 4096;
	while (capacity < needed) {
		if (capacity > SIZE_MAX / 2) { capacity = needed; break; }
		capacity *= 2;
	}
	uint8_t *data = realloc(buffer->data, capacity);
	if (!data) return false;
	buffer->data = data;
	buffer->capacity = capacity;
	return true;
}

static bool append(buffer_t *buffer, const void *data, size_t size) {
	if (!size) return true;
	if (!data || !reserve(buffer, size)) return false;
	memcpy(buffer->data + buffer->size, data, size);
	buffer->size += size;
	return true;
}

static bool append_zero(buffer_t *buffer, size_t size) {
	static const uint8_t zeros[8] = {0};
	while (size) {
		size_t chunk = size < sizeof zeros ? size : sizeof zeros;
		if (!append(buffer, zeros, chunk)) return false;
		size -= chunk;
	}
	return true;
}

static CFTypeRef field(CFDictionaryRef dictionary, const char *name) {
	CFStringRef key = CFStringCreateWithCString(kCFAllocatorDefault, name, kCFStringEncodingUTF8);
	if (!key) fail("cannot allocate a property-list key");
	CFTypeRef result = CFDictionaryGetValue(dictionary, key);
	CFRelease(key);
	return result;
}

static CFDictionaryRef dictionary(CFTypeRef value, const char *name) {
	if (!value || CFGetTypeID(value) != CFDictionaryGetTypeID()) {
		fprintf(stderr, "character-rig: missing dictionary %s\n", name);
		exit(1);
	}
	return (CFDictionaryRef)value;
}

static CFArrayRef array(CFTypeRef value, const char *name) {
	if (!value || CFGetTypeID(value) != CFArrayGetTypeID()) {
		fprintf(stderr, "character-rig: missing array %s\n", name);
		exit(1);
	}
	return (CFArrayRef)value;
}

static CFDataRef data_value(CFTypeRef value, const char *name) {
	if (!value || CFGetTypeID(value) != CFDataGetTypeID()) {
		fprintf(stderr, "character-rig: missing data %s\n", name);
		exit(1);
	}
	return (CFDataRef)value;
}

static double number(CFTypeRef value, const char *name) {
	double result;
	if (!value || CFGetTypeID(value) != CFNumberGetTypeID() ||
	    !CFNumberGetValue((CFNumberRef)value, kCFNumberDoubleType, &result) || !isfinite(result)) {
		fprintf(stderr, "character-rig: invalid number %s\n", name);
		exit(1);
	}
	return result;
}

static int integer(CFTypeRef value, const char *name) {
	int32_t result;
	if (!value || CFGetTypeID(value) != CFNumberGetTypeID() ||
	    !CFNumberGetValue((CFNumberRef)value, kCFNumberSInt32Type, &result)) {
		fprintf(stderr, "character-rig: invalid integer %s\n", name);
		exit(1);
	}
	return result;
}

static bool cf_boolean(CFTypeRef value, const char *name) {
	if (!value || CFGetTypeID(value) != CFBooleanGetTypeID()) {
		fprintf(stderr, "character-rig: invalid boolean %s\n", name);
		exit(1);
	}
	return CFBooleanGetValue((CFBooleanRef)value);
}

static bool put_array(buffer_t *out, const char *name, const char *kind, uint32_t count, const void *values, size_t size) {
	uint8_t head[48] = {0};
	size_t name_size = strlen(name), kind_size = strlen(kind);
	if (name_size >= 40 || kind_size >= 4 || (size && !values)) return false;
	memcpy(head, name, name_size);
	memcpy(head + 40, kind, kind_size);
	count = OSSwapHostToLittleInt32(count);
	memcpy(head + 44, &count, sizeof count);
	return append(out, head, sizeof head) && append(out, values, size) && append_zero(out, (8 - size % 8) % 8);
}

static bool append_matrices(buffer_t *out, CFDataRef source, int joints, const char *label) {
	size_t frame_size = (size_t)joints * 16 * sizeof(double);
	size_t size = (size_t)CFDataGetLength(source);
	const uint8_t *data = CFDataGetBytePtr(source);
	if (!size || size % frame_size) {
		fprintf(stderr, "character-rig: incomplete joint matrices in %s\n", label);
		return false;
	}
	if (!reserve(out, size)) return false;
	for (size_t frame = 0; frame < size / frame_size; frame++)
		for (int joint = 0; joint < joints; joint++)
			for (int row = 0; row < 4; row++)
				for (int column = 0; column < 4; column++) {
					size_t at = frame * frame_size + ((size_t)joint * 16 + (size_t)column * 4 + row) * sizeof(double);
					if (!append(out, data + at, sizeof(double))) return false;
				}
	return true;
}

static bool write_file(const char *path, const buffer_t *buffer) {
	char temporary[4096];
	int n = snprintf(temporary, sizeof temporary, "%s.tmp.XXXXXX", path);
	if (n < 1 || n >= (int)sizeof temporary) { errno = ENAMETOOLONG; return false; }
	int fd = mkstemp(temporary);
	if (fd < 0) return false;
	FILE *file = fdopen(fd, "wb");
	if (!file) { close(fd); remove(temporary); return false; }
	bool good = fwrite(buffer->data, 1, buffer->size, file) == buffer->size;
	if (fclose(file)) good = false;
	if (good && rename(temporary, path)) good = false;
	if (!good) remove(temporary);
	return good;
}

static CFDataRef read_plist(const char *path) {
	FILE *file = fopen(path, "rb");
	if (!file) return NULL;
	bool good = !fseek(file, 0, SEEK_END);
	long length = good ? ftell(file) : -1;
	good = length > 0 && length <= 64L * 1024L * 1024L && !fseek(file, 0, SEEK_SET);
	uint8_t *bytes = good ? malloc((size_t)length) : NULL;
	good = good && bytes && fread(bytes, 1, (size_t)length, file) == (size_t)length;
	fclose(file);
	CFDataRef data = good ? CFDataCreate(kCFAllocatorDefault, bytes, (CFIndex)length) : NULL;
	free(bytes);
	return data;
}

static CFDictionaryRef load_plist(const char *path) {
	CFDataRef data = read_plist(path);
	if (!data) {
		fprintf(stderr, "character-rig: cannot read %s\n", path);
		exit(1);
	}
	CFPropertyListRef value = CFPropertyListCreateWithData(kCFAllocatorDefault, data, kCFPropertyListImmutable, NULL, NULL);
	CFRelease(data);
	return dictionary(value, path);
}

static bool append_fit(buffer_t *out, const char *directory, const char *style, const char *hem,
		       const int32_t *origin, int vertices, int head_joint) {
	char path[4096], name[128];
	int n = snprintf(path, sizeof path, "%s/%s/%s/model.plist", directory, style, hem);
	if (n < 1 || n >= (int)sizeof path) return false;
	CFDictionaryRef model = load_plist(path);
	CFDataRef starts_data = data_value(field(model, "starts"), "source starts");
	CFDataRef records_data = data_value(field(model, "records"), "source records");
	CFDataRef uv_data = data_value(field(model, "uv"), "source UV");
	int source_vertices = integer(field(model, "vertexCount"), "source vertexCount");
	const uint8_t *starts = CFDataGetBytePtr(starts_data), *records = CFDataGetBytePtr(records_data), *uv = CFDataGetBytePtr(uv_data);
	size_t starts_size = (size_t)CFDataGetLength(starts_data), records_size = (size_t)CFDataGetLength(records_data), uv_size = (size_t)CFDataGetLength(uv_data);
	if (source_vertices < 1 || source_vertices > MESH_VERTICES || starts_size != ((size_t)source_vertices + 1) * 4 ||
	    records_size % 32 || records_size / 32 > (size_t)source_vertices * 3 || uv_size != (size_t)source_vertices * 8) {
		CFRelease(model);
		return false;
	}
	buffer_t begin = {0}, joint = {0}, weight = {0}, point = {0}, normal = {0}, chart = {0};
	uint32_t row_count = 0;
	for (int i = 0; i < vertices; i++) {
		int32_t le_start = OSSwapHostToLittleInt32(row_count);
		if (!append(&begin, &le_start, sizeof le_start)) goto fail;
		int source = origin[i];
		if (source < -1 || source >= source_vertices) goto fail;
		if (source == -1) {
			uint8_t fallback[32] = {0};
			int32_t id = OSSwapHostToLittleInt32(head_joint);
			float one = 1.f, up = 1.f;
			memcpy(fallback, &id, 4); memcpy(fallback + 4, &one, 4); memcpy(fallback + 24, &up, 4);
			if (!append(&joint, fallback, 4) || !append(&weight, fallback + 4, 4) ||
			    !append(&point, fallback + 8, 12) || !append(&normal, fallback + 20, 12)) goto fail;
			row_count++;
		} else {
			uint32_t a, b;
			memcpy(&a, starts + 4 * (size_t)source, 4);
			memcpy(&b, starts + 4 * (size_t)(source + 1), 4);
			a = OSSwapLittleToHostInt32(a); b = OSSwapLittleToHostInt32(b);
			if (a >= b || b > records_size / 32 || b - a > MESH_HOLDS || row_count > UINT32_MAX - (b - a)) goto fail;
			for (uint32_t r = a; r < b; r++) {
				const uint8_t *row = records + 32 * (size_t)r;
				if (!append(&joint, row, 4) || !append(&weight, row + 4, 4) ||
				    !append(&point, row + 8, 12) || !append(&normal, row + 20, 12)) goto fail;
			}
			row_count += b - a;
		}
		for (int axis = 0; axis < 2; axis++) {
			uint32_t bits;
			float f;
			double d;
			uint64_t dbits;
			if (source < 0) f = 0;
			else {
				memcpy(&bits, uv + (size_t)source * 8 + axis * 4, 4);
				bits = OSSwapLittleToHostInt32(bits);
				memcpy(&f, &bits, 4);
			}
			d = (double)f;
			memcpy(&dbits, &d, 8);
			dbits = OSSwapHostToLittleInt64(dbits);
			if (!append(&chart, &dbits, 8)) goto fail;
		}
	}
	{
		int32_t le_end = OSSwapHostToLittleInt32(row_count);
		if (!append(&begin, &le_end, sizeof le_end)) goto fail;
	}
	snprintf(name, sizeof name, "%s-%s.starts", style, hem);
	if (!put_array(out, name, "i4", (uint32_t)(vertices + 1), begin.data, begin.size)) goto fail;
	snprintf(name, sizeof name, "%s-%s.joint", style, hem);
	if (!put_array(out, name, "i4", row_count, joint.data, joint.size)) goto fail;
	snprintf(name, sizeof name, "%s-%s.weight", style, hem);
	if (!put_array(out, name, "f4", row_count, weight.data, weight.size)) goto fail;
	snprintf(name, sizeof name, "%s-%s.point", style, hem);
	if (!put_array(out, name, "f4", row_count * 3, point.data, point.size)) goto fail;
	snprintf(name, sizeof name, "%s-%s.normal", style, hem);
	if (!put_array(out, name, "f4", row_count * 3, normal.data, normal.size)) goto fail;
	snprintf(name, sizeof name, "%s-%s.uv", style, hem);
	if (!put_array(out, name, "f8", (uint32_t)(vertices * 2), chart.data, chart.size)) goto fail;
	free(begin.data); free(joint.data); free(weight.data); free(point.data); free(normal.data); free(chart.data);
	CFRelease(model);
	return true;
fail:
	free(begin.data); free(joint.data); free(weight.data); free(point.data); free(normal.data); free(chart.data);
	CFRelease(model);
	return false;
}

static bool append_fits(buffer_t *out, const char *directory, const int32_t *map, int vertices, CFArrayRef names) {
	int head = -1;
	for (CFIndex j = 0; j < CFArrayGetCount(names); j++) {
		CFStringRef name = CFArrayGetValueAtIndex(names, j);
		if (CFStringCompare(name, CFSTR("Head"), 0) == kCFCompareEqualTo) head = (int)j;
	}
	static const char *styles[] = {"jacket", "suit", "coverall", "bomber"};
	static const char *hems[] = {"regular", "relaxed", "oversize"};
	bool good = head >= 0;
	for (size_t s = 0; good && s < sizeof styles / sizeof styles[0]; s++)
		for (size_t h = 0; good && h < sizeof hems / sizeof hems[0]; h++)
			good = append_fit(out, directory, styles[s], hems[h], map, vertices, head);
	return good;
}

static bool append_mapped_indices(buffer_t *out, const char *name, const int32_t *values, int count) {
	if (count < 0 || (uint64_t)count > UINT32_MAX) return false;
	int32_t *little = malloc((size_t)count * sizeof *little);
	if (count && !little) return false;
	for (int i = 0; i < count; i++) little[i] = (int32_t)OSSwapHostToLittleInt32((uint32_t)values[i]);
	bool good = put_array(out, name, "i4", (uint32_t)count, little, (size_t)count * sizeof *little);
	free(little);
	return good;
}

static int origin_double_compare(const void *a, const void *b) {
	double x = *(const double *)a, y = *(const double *)b;
	return x < y ? -1 : x > y ? 1 : 0;
}

static int origin_int_compare(const void *a, const void *b) {
	int x = *(const int *)a, y = *(const int *)b;
	return x < y ? -1 : x > y ? 1 : 0;
}

static int cfstring_ptr_compare(const void *a, const void *b) {
	CFStringRef x = *(CFStringRef const *)a, y = *(CFStringRef const *)b;
	return (int)CFStringCompare(x, y, 0);
}

static int string_ptr_compare(const void *a, const void *b) {
	return strcmp(*(char *const *)a, *(char *const *)b);
}

static bool origin_map_from_profile(buffer_t *out, const char *portrait_path, const char *layout_path, const spec_t *spec,
				    int32_t **result, int *result_count) {
	CFDictionaryRef portrait = load_plist(portrait_path), layout = load_plist(layout_path);
	CFDataRef zones_data = data_value(field(portrait, "zonesRest"), "zonesRest"), zones_faces_data = data_value(field(portrait, "zonesFaces"), "zonesFaces");
	CFDataRef source_weld_data = data_value(field(portrait, "sourceWeld"), "sourceWeld"), faces_data = data_value(field(portrait, "headFaces"), "headFaces");
	CFDataRef ids_data = data_value(field(portrait, "ids"), "ids"), source_front_data = data_value(field(portrait, "front"), "front");
	CFDataRef chart_data = data_value(field(layout, "chart"), "chart");
	CFDictionaryRef pins = dictionary(field(portrait, "zonesPins"), "zonesPins"), groups = dictionary(field(layout, "groups"), "groups");
	CFIndex chart_bytes = CFDataGetLength(chart_data), zones_bytes = CFDataGetLength(zones_data);
	CFIndex head_face_bytes = CFDataGetLength(faces_data), source_weld_bytes = CFDataGetLength(source_weld_data);
	CFIndex id_bytes = CFDataGetLength(ids_data), front_bytes = CFDataGetLength(source_front_data);
	bool shape_ok = chart_bytes > 0 && chart_bytes % 16 == 0 && chart_bytes / 16 <= MESH_VERTICES &&
	                zones_bytes > 0 && zones_bytes % 24 == 0 && zones_bytes / 24 <= MESH_VERTICES &&
	                head_face_bytes > 0 && head_face_bytes % 12 == 0 && head_face_bytes / 12 <= MESH_GROUP_FACES &&
	                source_weld_bytes == chart_bytes / 4 && id_bytes <= chart_bytes / 4 &&
	                front_bytes <= MESH_VERTICES && id_bytes == front_bytes * 4 && CFDataGetLength(zones_faces_data) % 12 == 0 &&
	                CFDataGetLength(zones_faces_data) / 12 <= MESH_GROUP_FACES;
	int n = shape_ok ? (int)(chart_bytes / 16) : 0, head_points = shape_ok ? (int)(zones_bytes / 24) : 0;
	int face_count = shape_ok ? (int)(head_face_bytes / 12) : 0;
	int capacity = 2 * n + 4;
	bool good = shape_ok;
	int *source = NULL, *weld = NULL, *winding = NULL, *remap = NULL;
	bool *front = NULL, *source_front = NULL, *corner = NULL, *used = NULL, *brow = NULL, *lid = NULL;
	double *x = NULL, *y = NULL, *u = NULL, *projected_chart = NULL;
	character_origin_face_t *head = NULL;
	int32_t *source_weld = (int32_t *)CFDataGetBytePtr(source_weld_data), *faces = (int32_t *)CFDataGetBytePtr(faces_data);
	double *chart = (double *)CFDataGetBytePtr(chart_data);
	portrait_t fitted = {0};
	int32_t front_buffer[MESH_VERTICES], jawline_points[4], *turns = NULL, *front_vertex = NULL, *left = NULL, *head_vertices = NULL;
	bool *face_vertex = NULL;
	CFDataRef zones_pin;
	char surface_error[CHARACTER_ERROR] = {0};
	double projected_centre = 0;
	if (good) {
		source = malloc((size_t)capacity * sizeof *source); weld = malloc((size_t)capacity * sizeof *weld);
		winding = malloc((size_t)face_count * sizeof *winding); remap = malloc((size_t)capacity * sizeof *remap);
		front = calloc((size_t)capacity, sizeof *front); source_front = calloc((size_t)n, sizeof *source_front); corner = calloc((size_t)capacity, sizeof *corner);
		used = calloc((size_t)capacity, sizeof *used); brow = calloc((size_t)capacity, sizeof *brow); lid = calloc((size_t)capacity, sizeof *lid);
		x = calloc((size_t)capacity, sizeof *x); y = calloc((size_t)capacity, sizeof *y); u = malloc((size_t)capacity * sizeof *u);
		projected_chart = calloc((size_t)capacity * 2, sizeof *projected_chart);
		turns = calloc((size_t)face_count, sizeof *turns); front_vertex = calloc((size_t)capacity, sizeof *front_vertex);
		left = calloc((size_t)capacity, sizeof *left); face_vertex = calloc((size_t)capacity, sizeof *face_vertex);
		head_vertices = malloc((size_t)capacity * sizeof *head_vertices);
		head = malloc((size_t)(face_count + 4) * sizeof *head);
		good = source && weld && winding && remap && front && source_front && corner && used && brow && lid && x && y && u && projected_chart && turns && front_vertex && left && face_vertex && head_vertices && head;
	}
	if (good) {
		const int32_t *ids = (const int32_t *)CFDataGetBytePtr(ids_data);
		const uint8_t *mask = CFDataGetBytePtr(source_front_data);
		for (CFIndex i = 0; i < CFDataGetLength(source_front_data); i++) {
			if (ids[i] < 0 || ids[i] >= n) { good = false; break; }
			source_front[ids[i]] = mask[i] != 0;
		}
	}
	for (int i = 0; good && i < n; i++) { source[i] = i; weld[i] = -1; u[i] = chart[2 * i]; }
	CFDataRef zones_front_data = (CFDataRef)field(portrait, "zonesFront"), zones_seam_data = (CFDataRef)field(portrait, "zonesSeam");
	CFDataRef socket_data = data_value(field(portrait, "socket"), "socket");
	if (good && (CFGetTypeID(zones_front_data) != CFDataGetTypeID() || CFGetTypeID(zones_seam_data) != CFDataGetTypeID() ||
	             CFDataGetLength(zones_front_data) % 4 || CFDataGetLength(zones_seam_data) % 4 || CFDataGetLength(socket_data) != 16 ||
	             head_points > MESH_VERTICES || CFDataGetLength(zones_faces_data) / 12 > MESH_GROUP_FACES)) good = false;
	if (good) {
		fitted.points = head_points;
		fitted.triangles = (int)CFDataGetLength(zones_faces_data) / 12;
		memcpy(fitted.rest, CFDataGetBytePtr(zones_data), (size_t)head_points * 24);
		fitted.faces = (const int32_t *)CFDataGetBytePtr(zones_faces_data);
		fitted.front.at = (const int32_t *)CFDataGetBytePtr(zones_front_data);
		fitted.front.count = (int)CFDataGetLength(zones_front_data) / 4;
		fitted.seam.at = (const int32_t *)CFDataGetBytePtr(zones_seam_data);
		fitted.seam.count = (int)CFDataGetLength(zones_seam_data) / 4;
		fitted.chin = integer(field(portrait, "zonesChin"), "zonesChin");
		fitted.forehead = integer(field(portrait, "zonesForehead"), "zonesForehead");
		fitted.ear = integer(field(portrait, "zonesEar"), "zonesEar");
		const double *socket = (const double *)CFDataGetBytePtr(socket_data);
		fitted.socket_corner = socket[0]; fitted.socket_lid = socket[1];
		for (int k = 0; k < PIN_COUNT; k++) {
			CFStringRef key = CFStringCreateWithCString(kCFAllocatorDefault, PIN_NAMES[k], kCFStringEncodingUTF8);
			zones_pin = key ? (CFDataRef)CFDictionaryGetValue(pins, key) : NULL;
			if (key) CFRelease(key);
			if (k >= PIN_JAWLINE_FIRST && !zones_pin) { fitted.pin[k] = (pin_list_t){0}; continue; }
			if (!zones_pin || CFGetTypeID(zones_pin) != CFDataGetTypeID() || CFDataGetLength(zones_pin) % 4) { good = false; break; }
			fitted.pin[k].at = (const int32_t *)CFDataGetBytePtr(zones_pin);
			fitted.pin[k].count = (int)CFDataGetLength(zones_pin) / 4;
		}
		if (good && !portrait_projected_points(&fitted, spec, front_buffer, jawline_points, surface_error)) { fprintf(stderr, "character-base: %s\n", surface_error); good = false; }
		if (good) {
			const int32_t *ids = (const int32_t *)CFDataGetBytePtr(ids_data);
			for (CFIndex i = 0; i < CFDataGetLength(ids_data) / 4; i++) {
				int point = source_weld[ids[i]];
				for (int j = 0; j < fitted.front.count; j++) if (fitted.front.at[j] == point) { source_front[ids[i]] = true; break; }
			}
		}
	}
	for (int f = 0; good && f < face_count; f++) {
		for (int k = 0; k < 3; k++) {
			int v = faces[3 * f + k];
			if (v < 0 || v >= n) { good = false; break; }
			head[f].v[k] = v;
		}
		if (!good) break;
		double area = (chart[2 * head[f].v[1]] - chart[2 * head[f].v[0]]) * (chart[2 * head[f].v[2] + 1] - chart[2 * head[f].v[0] + 1]) -
		              (chart[2 * head[f].v[1] + 1] - chart[2 * head[f].v[0] + 1]) * (chart[2 * head[f].v[2]] - chart[2 * head[f].v[0]]);
		winding[f] = character_origin_sign(area);
		for (int k = 0; k < 3; k++) face_vertex[head[f].v[k]] = true;
	}
	if (good) {
		int head_vertex_count = 0;
		double *middle = malloc((size_t)n * sizeof *middle);
		if (!middle) good = false;
		for (int v = 0; good && v < n; v++) {
			int point = source_weld[v];
			weld[v] = point; u[v] = chart[2 * v];
			if (point < 0) continue;
			if (point >= head_points) { good = false; break; }
			x[v] = fitted.target[point][0]; y[v] = fitted.target[point][1];
			front[v] = source_front[v]; front_vertex[v] = source_front[v] ? 1 : 0;
			if (face_vertex[v]) head_vertices[head_vertex_count++] = v;
			fitted.attached[point] = true;
		}
		double centre = 0;
		int middle_count = 0;
		for (int v = 0; good && v < n; v++) if (face_vertex[v] && front[v] && fabs(x[v]) < 1.e-7) middle[middle_count++] = chart[2 * v];
		if (good && !middle_count) good = false;
		if (good) {
			qsort(middle, (size_t)middle_count, sizeof *middle, origin_double_compare);
			centre = middle[middle_count / 2];
			for (int v = 0; v < n; v++) { left[v] = chart[2 * v] < centre - 1.e-6; if (source_weld[v] >= 0) fitted.posed[v] = vec(x[v] / 1000, y[v] / 1000, fitted.target[source_weld[v]][2] / 1000); }
			fitted.count = n; fitted.weld = source_weld; fitted.front_vertex = front_vertex; fitted.left = left;
			fitted.turns = turns; fitted.turned = face_count; fitted.winding = winding; fitted.panel = chart;
			for (int f = 0; f < face_count; f++) turns[f] = front[head[f].v[0]] && front[head[f].v[1]] && front[head[f].v[2]] ? winding[f] : 0;
			mesh_t projected = {0};
			projected.vertices = n; projected.faces[GROUP_HEAD] = face_count;
			for (int f = 0; f < face_count; f++) memcpy(projected.face[GROUP_HEAD][f], head[f].v, sizeof head[f].v);
			if (good && !portrait_chart(&projected, &fitted, head_vertices, head_vertex_count, surface_error)) { fprintf(stderr, "character-base: %s\n", surface_error); good = false; }
			if (good) for (int v = 0; v < n; v++) {
				projected_chart[2 * v] = projected.vertex[v].chart[0];
				projected_chart[2 * v + 1] = projected.vertex[v].chart[1];
				u[v] = projected.vertex[v].chart[0];
			}
			if (good) {
				double middle_u[MESH_VERTICES]; int middle_count = 0;
				for (int v = 0; v < n; v++) if (face_vertex[v] && front[v] && fabs(x[v]) < 1.e-7) middle_u[middle_count++] = projected_chart[2 * v];
				if (!middle_count) good = false;
				else {
					qsort(middle_u, (size_t)middle_count, sizeof *middle_u, origin_double_compare);
					projected_centre = middle_u[middle_count / 2];
				}
			}
		}
		free(middle);
	}
	int split_vertices = n;
	if (good) good = character_origin_split(n, face_count, front, x, y, winding, head, source, capacity, &split_vertices);
	for (int i = n; good && i < split_vertices; i++) {
		int v = source[i]; x[i] = x[v]; y[i] = y[v]; weld[i] = weld[v]; front[i] = front[v];
		projected_chart[2 * i] = 2 * projected_centre - projected_chart[2 * v];
		projected_chart[2 * i + 1] = projected_chart[2 * v + 1];
		u[i] = 2 * projected_centre - u[v];
		front_vertex[i] = front_vertex[v]; left[i] = left[v]; face_vertex[i] = face_vertex[v];
	}
	for (int i = 0; good && i < fitted.pin[PIN_CORNER].count; i++) {
		int target = fitted.pin[PIN_CORNER].at[i];
		for (int v = 0; v < split_vertices; v++) if (weld[v] == target) corner[v] = true;
	}
	if (good) good = character_origin_close_lips(split_vertices, face_count, corner, weld, x, y, u, head);
	if (good) {
		CFIndex group_count = CFDictionaryGetCount(groups);
		const void **keys = calloc((size_t)group_count, sizeof *keys), **values = calloc((size_t)group_count, sizeof *values);
		if (!keys || !values) good = false;
		if (!group_count || !keys || !values) good = false;
		if (good) CFDictionaryGetKeysAndValues(groups, keys, values);
		for (CFIndex g = 0; good && g < group_count; g++) {
			CFDataRef data = (CFDataRef)values[g];
			if (!data || CFGetTypeID(data) != CFDataGetTypeID() || CFDataGetLength(data) % 4 ||
			    CFDataGetLength(data) / 4 > MESH_GROUP_FACES * 3) { good = false; break; }
			int count = (int)CFDataGetLength(data) / 4;
			const int32_t *tri = (const int32_t *)CFDataGetBytePtr(data);
			bool is_head = CFStringCompare(keys[g], CFSTR("head"), 0) == kCFCompareEqualTo;
			if (is_head) { for (int i = 0; i < face_count * 3; i++) used[head[i / 3].v[i % 3]] = true; }
			else for (int i = 0; i < count; i++) { if (tri[i] < 0 || tri[i] >= split_vertices) { good = false; break; } used[tri[i]] = true; }
		}
		free(keys); free(values);
	}
	int compact = 0;
	for (int v = 0; good && v < split_vertices; v++) { remap[v] = used[v] ? compact++ : -1; }
	if (good) {
		for (int f = 0; f < face_count; f++) for (int k = 0; k < 3; k++) head[f].v[k] = remap[head[f].v[k]];
		int32_t *compact_source = malloc((size_t)(compact + 2) * sizeof *compact_source);
		int32_t *compact_vertex = malloc((size_t)(compact + 2) * sizeof *compact_vertex);
		if (!compact_source || !compact_vertex) good = false;
		else {
			for (int v = 0, at = 0; v < split_vertices; v++) if (remap[v] >= 0) { compact_source[at] = source[v]; compact_vertex[at++] = v; }
			CFDataRef brow_data = (CFDataRef)CFDictionaryGetValue(pins, CFSTR("browPeak"));
			CFDataRef lid_data = (CFDataRef)CFDictionaryGetValue(pins, CFSTR("upperLid"));
			if (!brow_data || !lid_data) good = false;
			bool *outer = calloc((size_t)compact + 2, sizeof *outer), *tail = calloc((size_t)compact + 2, sizeof *tail);
			if (!outer || !tail) good = false;
			for (int v = 0; good && v < compact; v++) {
				int point = source_weld[compact_source[v]];
				for (int i = 0; i < fitted.pin[PIN_BROW_PEAK].count; i++) if (fitted.pin[PIN_BROW_PEAK].at[i] == point) brow[v] = true;
				for (int i = 0; i < fitted.pin[PIN_UPPER_LID].count; i++) if (fitted.pin[PIN_UPPER_LID].at[i] == point) lid[v] = true;
				for (int i = 0; i < fitted.pin[PIN_OUTER_EYE].count; i++) if (fitted.pin[PIN_OUTER_EYE].at[i] == point) outer[v] = true;
				for (int i = 0; i < fitted.pin[PIN_BROW_END].count; i++) if (fitted.pin[PIN_BROW_END].at[i] == point) tail[v] = true;
			}
			int crease_vertices = 0, crease_faces = face_count;
			good = good && character_origin_crease(compact, &crease_faces, face_count + 4, brow, lid, head, compact_source, compact + 2, &crease_vertices);
			if (good) good = character_origin_fold(compact, crease_faces, brow, outer, tail, head);
			for (int g = 0; good && g < GROUPS; g++) {
				CFStringRef key = CFStringCreateWithCString(kCFAllocatorDefault, GROUP_NAMES[g], kCFStringEncodingUTF8);
				CFDataRef data = key ? (CFDataRef)CFDictionaryGetValue(groups, key) : NULL;
				if (key) CFRelease(key);
				int count = g == GROUP_HEAD ? crease_faces * 3 : (int)CFDataGetLength(data) / 4;
				int32_t *mapped = malloc((size_t)count * sizeof *mapped);
				if (!data || !mapped) { free(mapped); good = false; break; }
				if (g == GROUP_HEAD) for (int i = 0; i < count; i++) mapped[i] = head[i / 3].v[i % 3];
				else {
					const int32_t *ids = (const int32_t *)CFDataGetBytePtr(data);
					for (int i = 0; i < count; i++) {
						if (ids[i] < 0 || ids[i] >= split_vertices || remap[ids[i]] < 0) { good = false; break; }
						mapped[i] = remap[ids[i]];
					}
				}
				char array_name[96];
				snprintf(array_name, sizeof array_name, "faces.%s", GROUP_NAMES[g]);
				if (good) good = append_mapped_indices(out, array_name, mapped, count);
				free(mapped);
			}
		CFDictionaryRef sections = dictionary(field(layout, "sections"), "sections");
		CFIndex section_count = CFDictionaryGetCount(sections);
		const void **section_keys = calloc((size_t)section_count, sizeof *section_keys), **section_values = calloc((size_t)section_count, sizeof *section_values);
		if (!section_keys || !section_values) good = false;
		if (good) CFDictionaryGetKeysAndValues(sections, section_keys, section_values);
		if (good) qsort(section_keys, (size_t)section_count, sizeof *section_keys, cfstring_ptr_compare);
		for (CFIndex s = 0; good && s < section_count; s++) {
			CFDataRef data = (CFDataRef)CFDictionaryGetValue(sections, section_keys[s]);
			if (!data || CFGetTypeID(data) != CFDataGetTypeID() || CFDataGetLength(data) % 4) { good = false; break; }
			int count = (int)CFDataGetLength(data) / 4;
			const int32_t *ids = (const int32_t *)CFDataGetBytePtr(data);
			int32_t *mapped = malloc((size_t)count * sizeof *mapped);
			char key[64], name[96];
			if (!mapped || !CFStringGetCString(section_keys[s], key, sizeof key, kCFStringEncodingUTF8)) { free(mapped); good = false; break; }
			for (int i = 0; i < count; i++) {
				if (ids[i] < 0 || ids[i] >= split_vertices || remap[ids[i]] < 0) { good = false; break; }
				mapped[i] = remap[ids[i]];
			}
			snprintf(name, sizeof name, "section.%s", key);
			if (good) good = append_mapped_indices(out, name, mapped, count);
			free(mapped);
		}
		free(section_keys); free(section_values);
		CFDataRef crowned_data = data_value(field(portrait, "sourceCrowned"), "sourceCrowned");
		CFDataRef shade_data = data_value(field(layout, "shade"), "shade");
		const float *crowned_source = (const float *)CFDataGetBytePtr(crowned_data), *shade_source = (const float *)CFDataGetBytePtr(shade_data);
		if (good && (CFDataGetLength(crowned_data) != n * 12 || CFDataGetLength(shade_data) != n * 4)) good = false;
		float *shade_out = calloc((size_t)crease_vertices, sizeof *shade_out), *crowned_out = calloc((size_t)crease_vertices * 3, sizeof *crowned_out);
		double *chart_out = calloc((size_t)crease_vertices * 2, sizeof *chart_out);
		int32_t *head_weld = malloc((size_t)crease_vertices * sizeof *head_weld), *front_out = calloc((size_t)crease_vertices, sizeof *front_out);
		int32_t *left_out = calloc((size_t)crease_vertices, sizeof *left_out), *crease_array = malloc(6 * sizeof *crease_array);
		bool *head_member = calloc((size_t)crease_vertices, sizeof *head_member);
		if (!shade_out || !crowned_out || !chart_out || !head_weld || !front_out || !left_out || !crease_array || !head_member) good = false;
		for (int f = 0; good && f < crease_faces; f++) for (int k = 0; k < 3; k++) head_member[head[f].v[k]] = true;
		double middle_u[MESH_VERTICES]; int middle_u_count = 0;
		if (good) for (int v = 0; v < compact; v++) {
			int origin = compact_source[v];
			if (origin < 0) { head_weld[v] = -1; continue; }
			int point = source_weld[origin];
			head_weld[v] = point;
			shade_out[v] = origin >= 0 ? shade_source[origin] : 0;
			if (origin >= 0) memcpy(crowned_out + 3 * v, crowned_source + 3 * origin, 3 * sizeof(float));
			chart_out[2 * v] = face_vertex[origin] ? projected_chart[2 * compact_vertex[v]] : chart[2 * origin] * PORTRAIT_ATLAS;
			chart_out[2 * v + 1] = face_vertex[origin] ? projected_chart[2 * compact_vertex[v] + 1] : chart[2 * origin + 1] * PORTRAIT_ATLAS;
			front_out[v] = origin >= 0 ? front_vertex[origin] : 0;
			if (head_member[v] && front_vertex[origin] && fabs(x[origin]) < 1.e-7) middle_u[middle_u_count++] = chart_out[2 * v];
		}
		for (int slot = 0; good && slot < 2; slot++) {
			int crease = compact + slot, brow_end = -1, lid_end = -1;
			head_weld[crease] = -1;
			for (int f = 0; f < crease_faces; f++) {
				bool has = false;
				for (int k = 0; k < 3; k++) has = has || head[f].v[k] == crease;
				if (!has) continue;
				for (int k = 0; k < 3; k++) {
					int v = head[f].v[k];
					if (v < 0 || v >= compact) continue;
					int point = source_weld[compact_source[v]];
					for (int j = 0; j < fitted.pin[PIN_BROW_PEAK].count; j++) if (fitted.pin[PIN_BROW_PEAK].at[j] == point) brow_end = v;
					for (int j = 0; j < fitted.pin[PIN_UPPER_LID].count; j++) if (fitted.pin[PIN_UPPER_LID].at[j] == point) lid_end = v;
				}
			}
			if (brow_end < 0 || lid_end < 0) { good = false; break; }
			crease_array[3 * slot] = crease; crease_array[3 * slot + 1] = brow_end; crease_array[3 * slot + 2] = lid_end;
			shade_out[crease] = (shade_out[brow_end] + shade_out[lid_end]) * .5f;
			for (int axis = 0; axis < 2; axis++) {
				chart_out[2 * crease + axis] = (chart_out[2 * brow_end + axis] + chart_out[2 * lid_end + axis]) * .5;
			}
		}
		if (good && middle_u_count) {
			qsort(middle_u, (size_t)middle_u_count, sizeof *middle_u, origin_double_compare);
			double centre = middle_u[middle_u_count / 2];
			for (int v = 0; v < crease_vertices; v++) left_out[v] = head_member[v] && chart_out[2 * v] < centre - 1.e-6;
		}
		if (good) good = put_array(out, "mesh.chart", "f8", (uint32_t)(crease_vertices * 2), chart_out, (size_t)crease_vertices * 2 * sizeof *chart_out) &&
		              put_array(out, "mesh.shade", "f4", (uint32_t)crease_vertices, shade_out, (size_t)crease_vertices * sizeof *shade_out) &&
		              append_mapped_indices(out, "mesh.crease", crease_array, 6) &&
		              put_array(out, "head.rest", "f8", (uint32_t)CFDataGetLength(zones_data) / 8, CFDataGetBytePtr(zones_data), (size_t)CFDataGetLength(zones_data)) &&
		              append_mapped_indices(out, "head.faces", (const int32_t *)CFDataGetBytePtr(zones_faces_data), (int)CFDataGetLength(zones_faces_data) / 4) &&
		              append_mapped_indices(out, "head.seam", fitted.seam.at, fitted.seam.count) &&
		              append_mapped_indices(out, "head.chin", &fitted.chin, 1) && append_mapped_indices(out, "head.forehead", &fitted.forehead, 1) &&
		              append_mapped_indices(out, "head.ear", &fitted.ear, 1) &&
		              put_array(out, "head.socket", "f8", 2, CFDataGetBytePtr(socket_data), 16) &&
		              append_mapped_indices(out, "head.turns", turns, face_count) &&
		              append_mapped_indices(out, "head.weld", head_weld, crease_vertices) &&
		              append_mapped_indices(out, "head.front.vertices", front_out, crease_vertices) &&
		              append_mapped_indices(out, "head.left", left_out, crease_vertices) &&
		              put_array(out, "head.crowned", "f4", (uint32_t)(crease_vertices * 3), crowned_out, (size_t)crease_vertices * 3 * sizeof *crowned_out);
		for (int f = 0; good && f < crease_faces; f++) {
			int32_t face[3];
			for (int k = 0; k < 3; k++) face[k] = head[f].v[k];
			double a = chart_out[2 * face[0]], ay = chart_out[2 * face[0] + 1];
			double b = chart_out[2 * face[1]], by = chart_out[2 * face[1] + 1];
			double c = chart_out[2 * face[2]], cy = chart_out[2 * face[2] + 1];
			winding[f] = character_origin_sign((b-a)*(cy-ay)-(by-ay)*(c-a));
		}
		if (good) good = append_mapped_indices(out, "head.winding", winding, crease_faces);
		if (good) {
			int32_t front_zones[MESH_VERTICES]; int front_count = 0;
			for (int v = 0; v < crease_vertices; v++) if (front_out[v] && compact_source[v] >= 0)
				front_zones[front_count++] = source_weld[compact_source[v]];
			qsort(front_zones, (size_t)front_count, sizeof *front_zones, origin_int_compare);
			int unique_count = 0;
			for (int i = 0; i < front_count; i++) if (!unique_count || front_zones[i] != front_zones[unique_count - 1]) front_zones[unique_count++] = front_zones[i];
			good = append_mapped_indices(out, "head.front", front_zones, unique_count);
		}
		for (int k = 0; good && k < PIN_COUNT; k++) {
			char name[96]; int32_t anchors[MESH_VERTICES], count = 0;
			for (int v = 0; v < compact; v++) {
				int point = source_weld[compact_source[v]];
				for (int j = 0; j < fitted.pin[k].count; j++) if (fitted.pin[k].at[j] == point) { anchors[count++] = v; break; }
			}
			snprintf(name, sizeof name, "head.pin.%s", PIN_NAMES[k]);
			good = append_mapped_indices(out, name, fitted.pin[k].at, fitted.pin[k].count);
			if (good && strncmp(PIN_NAMES[k], "jawline[", 8)) { snprintf(name, sizeof name, "anchor.%s", PIN_NAMES[k]); good = append_mapped_indices(out, name, anchors, count); }
		}
		if (good) { int32_t crease_anchors[2] = {crease_array[0], crease_array[3]}; good = append_mapped_indices(out, "anchor.crease", crease_anchors, 2); }
		free(shade_out); free(crowned_out); free(chart_out); free(head_weld); free(front_out); free(left_out); free(crease_array); free(head_member);
			if (good) { *result = compact_source; *result_count = crease_vertices; }
			else free(compact_source);
			free(compact_vertex);
			free(outer); free(tail);
		}
	}
	free(source); free(weld); free(winding); free(remap); free(front); free(source_front); free(corner); free(used); free(brow); free(lid); free(x); free(y); free(u); free(projected_chart); free(turns); free(front_vertex); free(left); free(face_vertex); free(head_vertices); free(head);
	CFRelease(portrait); CFRelease(layout);
	return good;
}

static bool append_hand_relief(buffer_t *out, const char *layout_path, const int32_t *origin, int origin_count) {
	CFDictionaryRef layout = load_plist(layout_path);
	CFDataRef source_data = data_value(field(layout, "handSource"), "handSource");
	CFDataRef uv_data = data_value(field(layout, "handUV"), "handUV");
	CFDataRef chart_data = data_value(field(layout, "chart"), "chart");
	CFArrayRef panel_data = array(field(layout, "handPanel"), "handPanel");
	CFDataRef ordered_faces = (CFDataRef)field(layout, "faces");
	CFStringRef profile = (CFStringRef)field(layout, "profile");
	char profile_name[128] = {0}, key[160];
	bool good = CFStringGetCString(profile, profile_name, sizeof profile_name, kCFStringEncodingUTF8) && CFArrayGetCount(panel_data) == 5;
	const char *leaf = strrchr(profile_name, '/');
	leaf = leaf ? leaf + 1 : profile_name;
	CFIndex chart_bytes = CFDataGetLength(chart_data), uv_bytes = CFDataGetLength(uv_data);
	bool vertex_shape = chart_bytes > 0 && chart_bytes % 16 == 0 && chart_bytes / 16 <= MESH_VERTICES;
	int vertices = vertex_shape ? (int)(chart_bytes / 16) : 0, face_count = 0;
	good = good && vertex_shape && uv_bytes == chart_bytes &&
	       CFDataGetLength(source_data) == CHARACTER_HAND_SOURCE_WIDTH * CHARACTER_HAND_SOURCE_HEIGHT * 4 &&
	       origin_count > 0 && origin_count <= MESH_VERTICES + 2;
	if (good) {
		double *panel_values = calloc((size_t)origin_count * 2, sizeof *panel_values);
		if (!panel_values) good = false;
		for (int i = 0; good && i < origin_count; i++) {
			if (origin[i] < 0 || origin[i] >= vertices) { if (i < origin_count - 2) good = false; continue; }
			memcpy(panel_values + 2 * i, CFDataGetBytePtr(chart_data) + (size_t)origin[i] * 16, 16);
		}
		if (good) {
			snprintf(key, sizeof key, "head.panel.%s", leaf);
			good = put_array(out, key, "f8", (uint32_t)(origin_count * 2), panel_values, (size_t)origin_count * 16);
		}
		free(panel_values);
	}
	if (!ordered_faces || CFGetTypeID(ordered_faces) != CFDataGetTypeID() || CFDataGetLength(ordered_faces) % 12) good = false;
	else if (CFDataGetLength(ordered_faces) / 12 > INT32_MAX / 3) good = false;
	else face_count = (int)(CFDataGetLength(ordered_faces) / 12);
	int32_t *faces = good ? malloc((size_t)face_count * 3 * sizeof *faces) : NULL;
	if (good && !faces) good = false;
	if (good) memcpy(faces, CFDataGetBytePtr(ordered_faces), (size_t)face_count * 12);
	double panel[5];
	for (int i = 0; good && i < 5; i++) panel[i] = number(CFArrayGetValueAtIndex(panel_data, i), "hand panel");
	for (int size = 256; good && size <= 512; size *= 2) {
		float *relief = NULL;
		int count = 0;
		good = character_hand_relief_build((const float *)CFDataGetBytePtr(source_data), panel,
			(const double (*)[2])CFDataGetBytePtr(uv_data), (const double (*)[2])CFDataGetBytePtr(chart_data),
			vertices, (const int32_t (*)[3])faces, face_count, size, &relief, &count);
		if (good) {
			snprintf(key, sizeof key, "hand.%s.%d", leaf, size);
			const int expected = (size / 128 * 24) * (size / 128 * 36);
			good = count == expected && put_array(out, key, "f4", (uint32_t)count, relief, (size_t)count * sizeof *relief);
		}
		free(relief);
	}
	free(faces);
	CFRelease(layout);
	return good;
}

static bool append_profile_layouts(buffer_t *out, const char *layout_path, const int32_t *origin, int origin_count) {
	char directory[PATH_MAX];
	if (strlen(layout_path) >= sizeof directory) return false;
	strcpy(directory, layout_path);
	char *slash = strrchr(directory, '/');
	if (!slash) return append_hand_relief(out, layout_path, origin, origin_count);
	*slash = 0;
	slash = strrchr(directory, '/');
	if (!slash) return append_hand_relief(out, layout_path, origin, origin_count);
	*slash = 0;
	DIR *profiles = opendir(directory);
	if (!profiles) return false;
	bool found_current = false, good = true;
	char **paths = NULL; size_t path_count = 0;
	struct dirent *entry;
	while (good && (entry = readdir(profiles))) {
		if (entry->d_name[0] == '.') continue;
		char candidate[PATH_MAX];
		int written = snprintf(candidate, sizeof candidate, "%s/%s/layout.plist", directory, entry->d_name);
		if (written < 0 || (size_t)written >= sizeof candidate || access(candidate, R_OK)) continue;
		if (path_count == 64) { good = false; break; }
		char **next = realloc(paths, (path_count + 1) * sizeof *paths);
		if (!next) { good = false; break; }
		paths = next;
		paths[path_count] = strdup(candidate);
		if (!paths[path_count]) { good = false; break; }
		path_count++;
	}
	closedir(profiles);
	if (good) qsort(paths, path_count, sizeof *paths, string_ptr_compare);
	for (size_t i = 0; good && i < path_count; i++) {
		good = append_hand_relief(out, paths[i], origin, origin_count);
		if (!strcmp(paths[i], layout_path)) found_current = true;
	}
	for (size_t i = 0; i < path_count; i++) free(paths[i]);
	free(paths);
	return good && found_current;
}

int main(int argc, char **argv) {
	const char *poses_path = NULL, *fits = NULL, *portrait_path = NULL, *layout_path = NULL, *characters = NULL, *character = NULL, *out_path = NULL;
	for (int i = 1; i < argc; i += 2) {
		if (i + 1 >= argc) break;
		if (!strcmp(argv[i], "--poses")) poses_path = argv[i + 1];
		else if (!strcmp(argv[i], "--fits")) fits = argv[i + 1];
		else if (!strcmp(argv[i], "--portrait")) portrait_path = argv[i + 1];
		else if (!strcmp(argv[i], "--layout")) layout_path = argv[i + 1];
		else if (!strcmp(argv[i], "--characters")) characters = argv[i + 1];
		else if (!strcmp(argv[i], "--character")) character = argv[i + 1];
		else if (!strcmp(argv[i], "--out")) out_path = argv[i + 1];
		else break;
	}
	if (!poses_path || !out_path || (!!fits != !!portrait_path) || (!!portrait_path != !!layout_path) || (!!fits != !!characters) || (!!characters != !!character)) {
		fprintf(stderr, "usage: %s --poses male/poses.plist [--fits character-fit-inputs --portrait portrait.plist --layout layout.plist --characters DIR --character NAME] --out build/characters/base.bin\n", argv[0]);
		return 2;
	}
	CFDictionaryRef root = load_plist(poses_path);
	CFArrayRef names = array(field(root, "names"), "names");
	CFArrayRef parents = array(field(root, "parents"), "parents");
	CFDataRef bind = data_value(field(root, "bindWorld"), "bindWorld");
	CFDictionaryRef takes = dictionary(field(root, "clips"), "clips");
	CFIndex joints = CFArrayGetCount(names);
	if (joints < 1 || joints > 256 || CFArrayGetCount(parents) != joints || CFDictionaryGetCount(takes) != 5)
		fail("expected matching joint arrays and five clips");

	buffer_t out = {0}, name_bytes = {0}, parent_bytes = {0};
	if (!append(&out, magic, sizeof magic)) fail("out of memory");
	for (CFIndex j = 0; j < joints; j++) {
		CFTypeRef item = CFArrayGetValueAtIndex(names, j);
		if (!item || CFGetTypeID(item) != CFStringGetTypeID()) fail("joint name is not text");
		if (j && !append(&name_bytes, "\n", 1)) fail("out of memory");
		char text[256];
		if (!CFStringGetCString((CFStringRef)item, text, sizeof text, kCFStringEncodingUTF8) || !append(&name_bytes, text, strlen(text)))
			fail("joint name is invalid or too long");
		int parent = integer(CFArrayGetValueAtIndex(parents, j), "parent");
		if (parent < -1 || parent >= j) fail("joint parent is invalid or forward");
		int32_t le = OSSwapHostToLittleInt32((uint32_t)parent);
		if (!append(&parent_bytes, &le, sizeof le)) fail("out of memory");
	}
	if (name_bytes.size > UINT32_MAX || !put_array(&out, "rig.names", "u1", (uint32_t)name_bytes.size, name_bytes.data, name_bytes.size) ||
	    !put_array(&out, "rig.parents", "i4", (uint32_t)joints, parent_bytes.data, parent_bytes.size)) fail("cannot write joint arrays");
	buffer_t matrices = {0};
	if (!append_matrices(&matrices, bind, (int)joints, "bindWorld") || matrices.size / 8 > UINT32_MAX ||
	    !put_array(&out, "rig.bind", "f8", (uint32_t)(matrices.size / 8), matrices.data, matrices.size)) fail("cannot write bind pose");
	free(matrices.data);

	for (size_t c = 0; c < sizeof clips / sizeof clips[0]; c++) {
		CFDictionaryRef clip = dictionary(field(takes, clips[c]), clips[c]);
		CFArrayRef frames = array(field(clip, "frames"), "frames");
		double fps = number(field(clip, "fps"), "fps");
		bool loop = cf_boolean(field(clip, "loop"), "loop");
		CFTypeRef end_value = field(clip, "includesLoopEnd");
		bool includes_end = end_value ? cf_boolean(end_value, "includesLoopEnd") : false;
		if (fps <= 0 || !CFArrayGetCount(frames)) fail("invalid clip timing or empty take");
		buffer_t take = {0};
		for (CFIndex f = 0; f < CFArrayGetCount(frames); f++) {
			char label[128];
			snprintf(label, sizeof label, "%s frame %ld", clips[c], (long)f);
			if (!append_matrices(&take, data_value(CFArrayGetValueAtIndex(frames, f), label), (int)joints, label)) fail("incomplete clip frame");
		}
		if (take.size / 8 > UINT32_MAX) fail("clip is too large");
		char key[128];
		snprintf(key, sizeof key, "rig.take.%s", clips[c]);
		if (!put_array(&out, key, "f8", (uint32_t)(take.size / 8), take.data, take.size)) fail("cannot write take");
		free(take.data);
		uint64_t fps_bits;
		memcpy(&fps_bits, &fps, sizeof fps_bits);
		fps_bits = OSSwapHostToLittleInt64(fps_bits);
		snprintf(key, sizeof key, "rig.fps.%s", clips[c]);
		int32_t flag = OSSwapHostToLittleInt32(loop ? 1 : 0);
		if (!put_array(&out, key, "f8", 1, &fps_bits, sizeof fps_bits)) fail("cannot write clip rate");
		snprintf(key, sizeof key, "rig.loop.%s", clips[c]);
		if (!put_array(&out, key, "i4", 1, &flag, sizeof flag)) fail("cannot write loop flag");
		snprintf(key, sizeof key, "rig.includesLoopEnd.%s", clips[c]);
		flag = OSSwapHostToLittleInt32(includes_end ? 1 : 0);
		if (!put_array(&out, key, "i4", 1, &flag, sizeof flag)) fail("cannot write loop endpoint flag");
		printf("%s: %ld frames at %.6g fps\n", clips[c], (long)CFArrayGetCount(frames), fps);
	}
	if (fits) {
		int32_t *origin = NULL;
		int count = 0;
		spec_t spec = {0};
		problems_t problems = {0};
		char spec_error[CHARACTER_ERROR] = {0};
		if (!spec_load(&spec, characters, character, &problems, spec_error)) {
			fprintf(stderr, "character-base: %s\n", problems.count ? problems.items[0] : spec_error);
			problems_free(&problems);
			fail("cannot load specimen specification");
		}
		problems_free(&problems);
		if (!origin_map_from_profile(&out, portrait_path, layout_path, &spec, &origin, &count)) fail("cannot build the specimen-fitted portrait origin map from generic profile inputs");
		spec_free(&spec);
		if (!append_fits(&out, fits, origin, count, names)) fail("cannot map generic fit sources through the fitted portrait topology");
		if (!append_profile_layouts(&out, layout_path, origin, count)) fail("cannot build profile panel and hand relief arrays from generic profile inputs");
		free(origin);
	}
	if (!write_file(out_path, &out)) { perror(out_path); return 1; }
	free(name_bytes.data); free(parent_bytes.data); free(out.data);
	CFRelease(root);
	return 0;
}
