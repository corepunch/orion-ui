/* Character draft inspection and acceptance. All writes stay in --characters and use replace-after-check. */
#include "../../plugins/models/character/make.h"
#include "../../plugins/models/character/json_write.h"
#include "../../plugins/models/character/spec_xml_write.h"
#include "../../plugins/models/character/image_rgba.h"
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <orion/user/image.h>
#include <sys/stat.h>
#include <unistd.h>

static bool draft_buffer_printf(character_json_buffer_t *buffer, const char *format, ...);

static bool draft_name(const char *name) {
	if (!name || !*name)
		return false;
	if (!(isalpha((unsigned char)name[0]) || name[0] == '_'))
		return false;
	for (const unsigned char *p = (const unsigned char *)name + 1; *p; p++)
		if (!(isalnum(*p) || *p == '_'))
			return false;
	return true;
}

static bool draft_set(json_t *object, const char *key, const char *value_text, char error[CHARACTER_ERROR]) {
	json_t *value = json_parse(value_text, strlen(value_text), error);
	if (!value)
		return false;
	for (json_t *child = object->first; child; child = child->next) {
		if (!strcmp(child->key, key)) {
			json_replace(child, value);
			return true;
		}
	}
	value->key = strdup(key);
	if (!value->key) {
		json_free(value);
		return character_fail(error, "out of memory");
	}
	json_t **tail = &object->first;
	while (*tail)
		tail = &(*tail)->next;
	*tail = value;
	object->count++;
	return true;
}

static void draft_remove(json_t *object, const char *key) {
	if (!object || object->kind != JSON_OBJECT)
		return;
	json_t **at = &object->first;
	while (*at) {
		if ((*at)->key && !strcmp((*at)->key, key)) {
			json_t *removed = *at;
			*at = removed->next;
			removed->next = NULL;
			object->count--;
			json_free(removed);
			return;
		}
		at = &(*at)->next;
	}
}

static void draft_whole(json_t *value) {
	if (!value)
		return;
	if (value->kind == JSON_NUMBER)
		value->number = nearbyint(value->number), value->integer = true;
	for (json_t *child = value->first; child; child = child->next)
		draft_whole(child);
}

static json_t *draft_clone(const json_t *value, char error[CHARACTER_ERROR]) {
	size_t size = 0;
	char *text = character_json_write(value, &size);
	json_t *copy = text ? json_parse(text, size, error) : NULL;
	free(text);
	return copy;
}

static bool draft_attach(json_t *object, json_t *child, const char *key) {
	if (!object || !child)
		return false;
	if (object->kind == JSON_OBJECT) {
		child->key = strdup(key);
		if (!child->key)
			return false;
	}
	json_t **tail = &object->first;
	while (*tail)
		tail = &(*tail)->next;
	*tail = child;
	object->count++;
	return true;
}

static bool draft_set_node(json_t *object, const char *key, json_t *value) {
	if (!object || object->kind != JSON_OBJECT || !value)
		return false;
	for (json_t *child = object->first; child; child = child->next)
		if (child->key && !strcmp(child->key, key)) {
			json_replace(child, value);
			return true;
		}
	return draft_attach(object, value, key);
}

static int draft_value_cmp(const void *a, const void *b) {
	double x = *(const double *)a, y = *(const double *)b;
	return (x > y) - (x < y);
}

static json_t *draft_median(json_t *const *values, int count, char error[CHARACTER_ERROR]) {
	if (!count || !values[0])
		return NULL;
	const json_t *first = values[0];
	if (first->kind == JSON_NUMBER) {
		double *numbers = malloc(sizeof *numbers * count);
		if (!numbers)
			return NULL;
		int n = 0;
		for (int i = 0; i < count; i++)
			if (values[i] && values[i]->kind == JSON_NUMBER)
				numbers[n++] = values[i]->number;
		qsort(numbers, n, sizeof *numbers, draft_value_cmp);
		double median = n & 1 ? numbers[n / 2] : (numbers[n / 2 - 1] + numbers[n / 2]) / 2;
		free(numbers);
		char text[64];
		snprintf(text, sizeof text, "%.3f", nearbyint(median * 1000) / 1000);
		return json_parse(text, strlen(text), error);
	}
	if (first->kind == JSON_ARRAY || first->kind == JSON_OBJECT) {
		json_t *out = json_parse(first->kind == JSON_ARRAY ? "[]" : "{}", 2, error);
		if (!out)
			return NULL;
		int item_index = 0;
		for (const json_t *item = first->first; item; item = item->next, item_index++) {
			json_t **matches = malloc(sizeof *matches * (size_t)count);
			if (!matches) {
				json_free(out);
				return NULL;
			}
			int found = 0;
			for (int i = 0; i < count; i++) {
				if (first->kind == JSON_ARRAY && (!values[i] || values[i]->kind != JSON_ARRAY || values[i]->count != first->count))
					continue;
				const json_t *candidate = first->kind == JSON_ARRAY ? json_at(values[i], item_index) : json_get(values[i], item->key);
				if (candidate && (first->kind != JSON_ARRAY || candidate->kind == item->kind))
					matches[found++] = (json_t *)candidate;
			}
			if (!found) {
				free(matches);
				continue;
			}
			json_t *middle = draft_median(matches, found, error);
			free(matches);
			if (!middle || !draft_attach(out, middle, item->key)) {
				json_free(middle);
				json_free(out);
				return NULL;
			}
		}
		return out;
	}
	int best = 0, best_count = 0;
	for (int i = 0; i < count; i++) {
		int same = 0;
		for (int j = 0; j < count; j++) {
			const json_t *a = values[i], *b = values[j];
			if (!a || !b || a->kind != b->kind)
				continue;
			if (a->kind == JSON_STRING)
				same += !strcmp(a->string, b->string);
			else if (a->kind == JSON_BOOL || a->kind == JSON_NULL)
				same += a->number == b->number;
		}
		if (same > best_count)
			best = i, best_count = same;
	}
	return draft_clone(values[best], error);
}

static int draft_count(const char *folder) {
	DIR *dir = opendir(folder);
	if (!dir)
		return -1;
	int count = 0;
	struct dirent *entry;
	while ((entry = readdir(dir))) {
		size_t length = strlen(entry->d_name);
		if (length <= 4 || strcmp(entry->d_name + length - 4, ".xml"))
			continue;
		char path[4096], error[CHARACTER_ERROR] = {0};
		uint8_t *bytes = NULL;
		size_t size = 0;
		if (snprintf(path, sizeof path, "%s/%s", folder, entry->d_name) >= (int)sizeof path || !read_file(path, &bytes, &size))
			continue;
		json_t *root = spec_xml_parse((const char *)bytes, size, error);
		free(bytes);
		const json_t *order = json_get(root, "order");
		if (order && order->kind != JSON_NULL)
			count++;
		json_free(root);
	}
	closedir(dir);
	return count;
}

static bool draft_first_name(const char *folder, char *name, size_t capacity) {
	DIR *dir = opendir(folder);
	if (!dir)
		return false;
	int first_order = INT_MAX;
	bool found = false;
	struct dirent *entry;
	while ((entry = readdir(dir))) {
		size_t length = strlen(entry->d_name);
		if (length <= 4 || strcmp(entry->d_name + length - 4, ".xml") || length - 4 >= capacity)
			continue;
		char path[4096], error[CHARACTER_ERROR] = {0};
		uint8_t *bytes = NULL;
		size_t size = 0;
		if (snprintf(path, sizeof path, "%s/%s", folder, entry->d_name) >= (int)sizeof path || !read_file(path, &bytes, &size))
			continue;
		json_t *root = spec_xml_parse((const char *)bytes, size, error);
		free(bytes);
		const json_t *order = json_get(root, "order");
		if (order && order->kind == JSON_NUMBER && (int)order->number < first_order) {
			first_order = (int)order->number;
			memcpy(name, entry->d_name, length - 4);
			name[length - 4] = 0;
			found = true;
		}
		json_free(root);
	}
	closedir(dir);
	return found;
}

static bool draft_write(const char *path, const uint8_t *bytes, size_t size, mode_t mode) {
	char temporary[4096];
	if (snprintf(temporary, sizeof temporary, "%s.draft.XXXXXX", path) >= (int)sizeof temporary)
		return false;
	int fd = mkstemp(temporary);
	if (fd < 0)
		return false;
	bool good = fchmod(fd, mode & 0777) == 0;
	size_t at = 0;
	while (good && at < size) {
		ssize_t wrote = write(fd, bytes + at, size - at);
		if (wrote < 0 && errno == EINTR)
			continue;
		if (wrote <= 0) {
			good = false;
			break;
		}
		at += (size_t)wrote;
	}
	if (good && fsync(fd))
		good = false;
	if (close(fd))
		good = false;
	if (good && rename(temporary, path))
		good = false;
	if (!good)
		unlink(temporary);
	return good;
}

typedef struct {
	int order;
	json_t *head, *body;
} draft_source_t;
static int draft_source_compare(const void *a, const void *b) {
	const draft_source_t *x = a, *y = b;
	return (x->order > y->order) - (x->order < y->order);
}

static double draft_map_x(box_t from, box_t to, double value) {
	double scale = (double)(to.bottom - to.top) / (from.bottom - from.top);
	return (to.left + to.right) * .5 + (value - (from.left + from.right) * .5) * scale;
}
static double draft_map_y(box_t from, box_t to, double value) {
	double scale = (double)(to.bottom - to.top) / (from.bottom - from.top);
	return to.top + (value - from.top) * scale;
}
static double draft_box_scale(box_t from, box_t to) {
	return (double)(to.bottom - to.top) / (from.bottom - from.top);
}
static void draft_set_number(json_t *value, double number) {
	if (value && value->kind == JSON_NUMBER)
		value->number = number;
}
static void draft_fit_pair(json_t *pair, box_t from, box_t to, bool half_x) {
	json_t *x = (json_t *)json_at(pair, 0), *y = (json_t *)json_at(pair, 1);
	if (x && x->kind == JSON_NUMBER)
		x->number = half_x ? x->number * draft_box_scale(from, to) : draft_map_x(from, to, x->number);
	if (y && y->kind == JSON_NUMBER)
		y->number = draft_map_y(from, to, y->number);
}

static void draft_fit_spec(json_t *root, const sheet_t *source, const sheet_t *target) {
	json_t *head = (json_t *)json_get(root, "head"), *body = (json_t *)json_get(root, "body");
	json_t *front = (json_t *)json_get(head, "front"), *side = (json_t *)json_get(head, "side"), *back = (json_t *)json_get(head, "back");
	box_t sf = source->heads[VIEW_FRONT], tf = target->heads[VIEW_FRONT], ss = source->heads[VIEW_SIDE], ts = target->heads[VIEW_SIDE],
	      sb = source->heads[VIEW_BACK], tb = target->heads[VIEW_BACK];
	draft_set_number((json_t *)json_get(front, "axis"), draft_map_x(sf, tf, json_get(front, "axis")->number));
	draft_set_number((json_t *)json_get(front, "eyeY"), draft_map_y(sf, tf, json_get(front, "eyeY")->number));
	draft_set_number((json_t *)json_get(front, "jawHalf"), json_get(front, "jawHalf")->number * draft_box_scale(sf, tf));
	json_t *landmarks = (json_t *)json_get(head, "landmarks"), *seams = (json_t *)json_get(head, "jawSeam");
	for (json_t *p = landmarks ? landmarks->first : NULL; p; p = p->next) {
		json_t *x = (json_t *)json_at(p, 0), *y = (json_t *)json_at(p, 1);
		if (x && x->kind == JSON_NUMBER)
			x->number *= draft_box_scale(sf, tf);
		if (y && y->kind == JSON_NUMBER)
			y->number = draft_map_y(sf, tf, y->number);
	}
	for (json_t *p = seams ? seams->first : NULL; p; p = p->next)
		draft_fit_pair(p, sf, tf, true);
	draft_fit_pair((json_t *)json_get(side, "ear"), ss, ts, false);
	draft_set_number((json_t *)json_get(side, "chinY"), draft_map_y(ss, ts, json_get(side, "chinY")->number));
	draft_set_number((json_t *)json_get(back, "axis"), draft_map_x(sb, tb, json_get(back, "axis")->number));
	draft_set_number((json_t *)json_get(back, "earY"), draft_map_y(sb, tb, json_get(back, "earY")->number));
	draft_set_number((json_t *)json_get(back, "hairlineY"), draft_map_y(sb, tb, json_get(back, "hairlineY")->number));
	json_t *profile = (json_t *)json_get(head, "profileX");
	for (json_t *p = profile ? profile->first : NULL; p; p = p->next)
		if (p->kind == JSON_NUMBER)
			p->number = draft_map_x(ss, ts, p->number);
	json_t *eyes = (json_t *)json_get(head, "eyeProfile");
	for (json_t *p = eyes ? eyes->first : NULL; p; p = p->next)
		draft_fit_pair(p, ss, ts, false);
	json_t *axes = (json_t *)json_get(body, "axes"), *levels = (json_t *)json_get(body, "levels"), *widths = (json_t *)json_get(body, "halfWidth");
	for (int v = 0; v < VIEWS; v++) {
		box_t from = source->body[v], to = target->body[v];
		json_t *axis = (json_t *)json_get(axes, VIEW_NAMES[v]);
		draft_set_number(axis, draft_map_x(from, to, axis->number));
		if (v == VIEW_FRONT) {
			for (json_t *p = levels ? levels->first : NULL; p; p = p->next)
				if (p->kind == JSON_NUMBER)
					p->number = draft_map_y(from, to, p->number);
			for (json_t *p = widths ? widths->first : NULL; p; p = p->next)
				if (p->kind == JSON_NUMBER)
					p->number *= draft_box_scale(from, to);
			json_t *arm = (json_t *)json_get(body, "arm");
			for (json_t *p = arm ? arm->first : NULL; p; p = p->next)
				draft_fit_pair(p, from, to, false),
				    draft_set_number((json_t *)json_at(p, 2), json_at(p, 2)->number * draft_box_scale(from, to));
		} else if (v == VIEW_SIDE) {
			json_t *arm = (json_t *)json_get(body, "sideArm");
			for (json_t *p = arm ? arm->first : NULL; p; p = p->next)
				draft_fit_pair(p, from, to, false),
				    draft_set_number((json_t *)json_at(p, 2), json_at(p, 2)->number * draft_box_scale(from, to));
			draft_fit_pair((json_t *)json_get(body, "sideHand"), from, to, false);
			draft_set_number((json_t *)json_at((json_t *)json_get(body, "sideHand"), 2),
					 json_at(json_get(body, "sideHand"), 2)->number * draft_box_scale(from, to));
		}
	}
}

static json_t *draft_sources_median(const char *folder, const sheet_t *target, char error[CHARACTER_ERROR]) {
	draft_source_t *sources = NULL;
	int count = 0;
	DIR *dir = opendir(folder);
	if (!dir) {
		snprintf(error, CHARACTER_ERROR, "cannot open characters folder");
		return NULL;
	}
	struct dirent *entry;
	while ((entry = readdir(dir))) {
		size_t n = strlen(entry->d_name);
		if (n <= 4 || strcmp(entry->d_name + n - 4, ".xml"))
			continue;
		char name[256];
		if (n - 4 >= sizeof name)
			continue;
		memcpy(name, entry->d_name, n - 4);
		name[n - 4] = 0;
		spec_t spec = {0};
		problems_t problems = {0};
		sheet_t sheet = {0};
		if (!spec_read(&spec, folder, name, error)) {
			closedir(dir);
			for (int i = 0; i < count; i++)
				json_free(sources[i].head), json_free(sources[i].body);
			free(sources);
			return NULL;
		}
		const json_t *order = json_get(spec.json, "order");
		if (!order || order->kind != JSON_NUMBER) {
			spec_free(&spec);
			continue;
		}
		int order_number = (int)order->number;
		spec_free(&spec);
		if (!spec_load(&spec, folder, name, &problems, error)) {
			problems_free(&problems);
			spec_free(&spec);
			closedir(dir);
			for (int i = 0; i < count; i++)
				json_free(sources[i].head), json_free(sources[i].body);
			free(sources);
			return NULL;
		}
		problems_free(&problems);
		char path[4096];
		snprintf(path, sizeof path, "%s/%s.jpg", folder, name);
		if (!sheet_read(&sheet, path, error)) {
			spec_free(&spec);
			closedir(dir);
			for (int i = 0; i < count; i++)
				json_free(sources[i].head), json_free(sources[i].body);
			free(sources);
			return NULL;
		}
		json_t *head = draft_clone(json_get(spec.json, "head"), error), *body = draft_clone(json_get(spec.json, "body"), error);
		if (!head || !body) {
			json_free(head);
			json_free(body);
			sheet_free(&sheet);
			spec_free(&spec);
			continue;
		}
		/* Transform only the cloned sections used by the median; the loaded spec remains available for cleanup. */
		json_t transform = {.kind = JSON_OBJECT};
		if (!draft_attach(&transform, head, "head") || !draft_attach(&transform, body, "body")) {
			json_free(head);
			json_free(body);
			sheet_free(&sheet);
			spec_free(&spec);
			closedir(dir);
			for (int i = 0; i < count; i++)
				json_free(sources[i].head), json_free(sources[i].body);
			free(sources);
			return NULL;
		}
		draft_fit_spec(&transform, &sheet, target);
		json_t *heads = draft_clone(json_get(&transform, "head"), error), *bodies = draft_clone(json_get(&transform, "body"), error);
		json_free(head);
		json_free(body);
		sheet_free(&sheet);
		spec_free(&spec);
		if (!heads || !bodies) {
			json_free(heads);
			json_free(bodies);
			continue;
		}
		draft_source_t *more = realloc(sources, sizeof *sources * (size_t)(count + 1));
		if (!more) {
			json_free(heads);
			json_free(bodies);
			continue;
		}
		sources = more;
		sources[count++] = (draft_source_t){order_number, heads, bodies};
	}
	closedir(dir);
	if (!count) {
		free(sources);
		snprintf(error, CHARACTER_ERROR, "no accepted character specifications are available");
		return NULL;
	}
	qsort(sources, count, sizeof *sources, draft_source_compare);
	json_t **heads = malloc(sizeof *heads * (size_t)count), **bodies = malloc(sizeof *bodies * (size_t)count);
	if (!heads || !bodies) {
		free(heads);
		free(bodies);
		for (int i = 0; i < count; i++)
			json_free(sources[i].head), json_free(sources[i].body);
		free(sources);
		return NULL;
	}
	for (int i = 0; i < count; i++)
		heads[i] = sources[i].head, bodies[i] = sources[i].body;
	json_t *head = draft_median(heads, count, error), *body = draft_median(bodies, count, error);
	json_t *result = json_parse("{}", 2, error);
	if (!result || !head || !body) {
		json_free(result);
		json_free(head);
		json_free(body);
		result = NULL;
	} else if (!draft_attach(result, head, "head")) {
		json_free(head);
		json_free(body);
		json_free(result);
		result = NULL;
	} else if (!draft_attach(result, body, "body")) {
		json_free(body);
		json_free(result);
		result = NULL;
	}
	for (int i = 0; i < count; i++)
		json_free(sources[i].head), json_free(sources[i].body);
	free(heads);
	free(bodies);
	free(sources);
	return result;
}

static int draft_accept(const char *folder, const char *name) {
	char error[CHARACTER_ERROR] = {0};
	char *spec_path = join_path(folder, name, ".xml"), *drawing_path = join_path(folder, name, ".jpg");
	struct stat info;
	uint8_t *drawing = NULL;
	size_t drawing_size = 0;
	spec_t spec = {0};
	problems_t problems = {0};
	if (!spec_path || !drawing_path || !draft_name(name) || !spec_read(&spec, folder, name, error) ||
	    !(problems = spec_problems(&spec), problems.count == 0) || stat(spec_path, &info) || !read_file(drawing_path, &drawing, &drawing_size)) {
		fprintf(stderr, "%s: %s\n", name, error[0] ? error : problems.count ? problems.items[0] : "cannot read draft and drawing");
		problems_free(&problems);
		spec_free(&spec);
		free(drawing);
		free(spec_path);
		free(drawing_path);
		return 2;
	}
	char digest[SHA_DIGEST_HEX + 1];
	sha256_hex(drawing, drawing_size, digest);
	int order = draft_count(folder);
	if (order < 0) {
		fprintf(stderr, "%s: cannot list characters folder\n", name);
		goto fail;
	}
	char encoded[SHA_DIGEST_HEX + 5];
	snprintf(encoded, sizeof encoded, "\"%s\"", digest);
	char order_text[32];
	snprintf(order_text, sizeof order_text, "%d", order);
	const json_t *old_order = json_get(spec.json, "order");
	if (!draft_set(spec.json, "drawingSHA256", encoded, error) ||
	    ((!old_order || old_order->kind == JSON_NULL) && !draft_set(spec.json, "order", order_text, error))) {
		fprintf(stderr, "%s: %s\n", name, error);
		goto fail;
	}
	size_t written = 0;
	char *serialized = spec_xml_write(spec.json, &written);
	if (!serialized || !draft_write(spec_path, (const uint8_t *)serialized, written, info.st_mode)) {
		fprintf(stderr, "%s: cannot safely replace %s\n", name, spec_path);
		free(serialized);
		goto fail;
	}
	printf("%s: accepted drawing %s\n", name, digest);
	free(serialized);
	problems_free(&problems);
	spec_free(&spec);
	free(drawing);
	free(spec_path);
	free(drawing_path);
	return 0;
fail:
	problems_free(&problems);
	spec_free(&spec);
	free(drawing);
	free(spec_path);
	free(drawing_path);
	return 2;
}

enum { DRAFT_PROOF_POINTS = 128, DRAFT_PROOF_LABEL = 64 };
typedef struct {
	char label[DRAFT_PROOF_LABEL];
	double x, y;
	int axis;
} draft_proof_point_t;
typedef struct {
	draft_proof_point_t point[DRAFT_PROOF_POINTS];
	int count;
} draft_proof_points_t;
typedef struct {
	int width, height;
	uint8_t *rgba;
} draft_image_t;

static bool draft_image_take(draft_image_t *image, int width, int height) {
	if (!character_rgba_take(&image->rgba, width, height))
		return false;
	image->width = width;
	image->height = height;
	return true;
}
static void draft_image_free(draft_image_t *image) {
	character_rgba_free(&image->rgba);
	memset(image, 0, sizeof *image);
}

static void draft_proof_pair(draft_proof_points_t *out, const char *label, const json_t *value, double x_offset, double x_scale) {
	const json_t *x = json_at(value, 0), *y = json_at(value, 1);
	if (!x || !y || x->kind != JSON_NUMBER || y->kind != JSON_NUMBER || out->count == DRAFT_PROOF_POINTS)
		return;
	draft_proof_point_t *point = &out->point[out->count++];
	snprintf(point->label, sizeof point->label, "%s", label);
	point->x = x_offset + x_scale * x->number;
	point->y = y->number;
}

static void draft_proof_axis(draft_proof_points_t *out, const char *label, const json_t *value, bool vertical, double offset, double scale) {
	if (!value || value->kind != JSON_NUMBER || out->count == DRAFT_PROOF_POINTS)
		return;
	draft_proof_point_t *point = &out->point[out->count++];
	snprintf(point->label, sizeof point->label, "%s", label);
	point->axis = vertical ? 1 : 2;
	point->x = vertical ? offset + scale * value->number : 0;
	point->y = vertical ? 0 : value->number;
}

static uint8_t *draft_proof_rgba(const sheet_t *sheet) {
	size_t pixels = (size_t)sheet->width * sheet->height;
	uint8_t *rgba = malloc(4 * pixels);
	if (!rgba)
		return NULL;
	for (size_t i = 0; i < pixels; i++)
		memcpy(rgba + 4 * i, sheet->rgb + 3 * i, 3), rgba[4 * i + 3] = 255;
	return rgba;
}

static void draft_proof_pixel(draft_image_t *image, int x, int y, const uint8_t color[4]) {
	if (x < 0 || y < 0 || x >= image->width || y >= image->height)
		return;
	memcpy(image->rgba + 4 * ((size_t)y * image->width + x), color, 4);
}

static void draft_proof_line(draft_image_t *image, int x0, int y0, int x1, int y1, const uint8_t color[4]) {
	int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1, err = dx + dy;
	for (;;) {
		draft_proof_pixel(image, x0, y0, color);
		if (x0 == x1 && y0 == y1)
			break;
		int twice = 2 * err;
		if (twice >= dy)
			err += dy, x0 += sx;
		if (twice <= dx)
			err += dx, y0 += sy;
	}
}

static void draft_proof_digit(draft_image_t *image, int value, int x, int y) {
	static const uint8_t digits[10][5] = {{7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7}, {7, 1, 7, 1, 7}, {5, 5, 7, 1, 1},
					      {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 1, 1, 1}, {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7}};
	const uint8_t white[4] = {255, 255, 255, 255};
	int hundreds = value / 100, tens = value / 10 % 10, ones = value % 10;
	int count = value >= 100 ? 3 : value >= 10 ? 2 : 1;
	for (int i = 0; i < count; i++) {
		int digit = count == 3 ? (i == 0 ? hundreds : i == 1 ? tens : ones) : count == 2 ? (i == 0 ? tens : ones) : ones;
		for (int row = 0; row < 5; row++)
			for (int col = 0; col < 3; col++)
				if (digits[digit][row] & (1 << (2 - col)))
					draft_proof_pixel(image, x + i * 4 + col, y + row, white);
	}
}

static void draft_proof_path(draft_image_t *image, box_t box, int zoom, const json_t *path, const uint8_t color[4], bool close) {
	if (!path || path->kind != JSON_ARRAY || path->count < 2)
		return;
	const json_t *first = path->first, *prev = first;
	for (const json_t *point = first ? first->next : NULL; point; prev = point, point = point->next) {
		const json_t *ax = json_at(prev, 0), *ay = json_at(prev, 1), *bx = json_at(point, 0), *by = json_at(point, 1);
		if (!ax || !ay || !bx || !by || ax->kind != JSON_NUMBER || ay->kind != JSON_NUMBER || bx->kind != JSON_NUMBER || by->kind != JSON_NUMBER)
			continue;
		draft_proof_line(image, (int)lrint((ax->number - box.left) * zoom), (int)lrint((ay->number - box.top) * zoom),
				 (int)lrint((bx->number - box.left) * zoom), (int)lrint((by->number - box.top) * zoom), color);
	}
	if (close && first && prev != first) {
		const json_t *ax = json_at(prev, 0), *ay = json_at(prev, 1), *bx = json_at(first, 0), *by = json_at(first, 1);
		if (ax && ay && bx && by)
			draft_proof_line(image, (int)lrint((ax->number - box.left) * zoom), (int)lrint((ay->number - box.top) * zoom),
					 (int)lrint((bx->number - box.left) * zoom), (int)lrint((by->number - box.top) * zoom), color);
	}
}

static void draft_proof_paint(draft_image_t *image, box_t box, int zoom, const json_t *root, view_t view) {
	const uint8_t orange[4] = {240, 120, 0, 255};
	const json_t *paint = json_get(root, "paint"), *body = json_get(root, "body");
	const json_t *covers = json_get(paint, "covers");
	for (const json_t *cover = covers ? covers->first : NULL; cover; cover = cover->next)
		draft_proof_path(image, box, zoom, json_get(cover, "area"), orange, true);
	const json_t *edges = json_get(paint, "edges");
	for (const json_t *edge = edges ? edges->first : NULL; edge; edge = edge->next) {
		const json_t *edge_view = json_get(edge, "view");
		if (edge_view && edge_view->kind == JSON_STRING && !strcmp(edge_view->string, VIEW_NAMES[view]))
			draft_proof_path(image, box, zoom, json_get(edge, "path"), orange, false);
	}
	if (view == VIEW_SIDE) {
		const json_t *stripe = json_get(paint, "stripe"), *path = json_get(stripe, "path"), *half = json_get(stripe, "half");
		if (path && half && half->kind == JSON_NUMBER && path->kind == JSON_ARRAY)
			for (int side = -1; side <= 1; side += 2) {
				character_json_buffer_t line = {0};
				for (const json_t *point = path->first; point; point = point->next) {
					const json_t *x = json_at(point, 0), *y = json_at(point, 1);
					if (x && y)
						draft_buffer_printf(&line, "%s[%.1f,%.1f]", line.size ? "," : "[", x->number + side * half->number, y->number);
				}
				if (line.size) {
					character_json_append(&line, "]", 1);
					char error[CHARACTER_ERROR] = {0};
					json_t *poly = json_parse(line.data, line.size, error);
					draft_proof_path(image, box, zoom, poly, orange, false);
					json_free(poly);
				}
				free(line.data);
			}
	}
	const json_t *bands = json_get(paint, "bands"), *axes = json_get(body, "axes"), *widths = json_get(body, "halfWidth");
	for (const json_t *band = bands ? bands->first : NULL; band; band = band->next) {
		const json_t *trunk = json_get(band, "trunk");
		if (view == VIEW_FRONT || view == VIEW_BACK) {
			const json_t *rows = json_get(trunk, VIEW_NAMES[view]), *axis = json_get(axes, VIEW_NAMES[view]), *chest = json_get(widths, "chest");
			if (rows && axis && chest && rows->kind == JSON_ARRAY && rows->count > 1)
				for (int way = -1; way <= 1; way += 2) {
					character_json_buffer_t line = {0};
					int i = 0;
					for (const json_t *y = rows->first; y; y = y->next, i++)
						draft_buffer_printf(&line, "%s[%.1f,%.1f]", i ? "," : "[",
								    axis->number + way * chest->number * i / (rows->count - 1), y->number);
					draft_buffer_printf(&line, "]");
					char error[CHARACTER_ERROR] = {0};
					json_t *poly = json_parse(line.data, line.size, error);
					draft_proof_path(image, box, zoom, poly, orange, false);
					json_free(poly);
					free(line.data);
				}
		} else if (view == VIEW_SIDE) {
			const json_t *rows = json_get(band, "side"), *arm = json_get(body, "sideArm");
			const json_t *shoulder = json_get(arm, "shoulder"), *sleeve = json_get(arm, "sleeve");
			if (rows && shoulder && sleeve) {
				double x[3], y[3];
				for (int k = 0; k < 3; k++) {
					x[k] = (json_at(shoulder, 0)->number + json_at(sleeve, 0)->number) * .5 +
					       (-1 + k) * (json_at(shoulder, 2)->number + json_at(sleeve, 2)->number) * .5;
					y[k] = json_at(rows, k)->number;
				}
				for (int k = 1; k < 3; k++)
					draft_proof_line(image, (int)lrint((x[k - 1] - box.left) * zoom), (int)lrint((y[k - 1] - box.top) * zoom),
							 (int)lrint((x[k] - box.left) * zoom), (int)lrint((y[k] - box.top) * zoom), orange);
			}
		}
	}
}

static bool draft_proof_page(const char *path, const sheet_t *sheet, const uint8_t *rgba, box_t box, int zoom, int step, const draft_proof_points_t *points,
			     const bar_t *bars, int bar_count, const json_t *root, FILE *legend, const char *part, view_t view) {
	box.left = box.left > 16 ? box.left - 16 : 0;
	box.top = box.top > 16 ? box.top - 16 : 0;
	box.right = box.right + 16 < sheet->width ? box.right + 16 : sheet->width;
	box.bottom = box.bottom + 16 < sheet->height ? box.bottom + 16 : sheet->height;
	draft_image_t image = {0};
	if (!draft_image_take(&image, (box.right - box.left) * zoom, (box.bottom - box.top) * zoom))
		return false;
	for (int y = 0; y < image.height; y++)
		for (int x = 0; x < image.width; x++) {
			int sx = box.left + x / zoom, sy = box.top + y / zoom;
			memcpy(image.rgba + 4 * ((size_t)y * image.width + x), rgba + 4 * ((size_t)sy * sheet->width + sx), 4);
		}
	const uint8_t grid[4] = {150, 190, 220, 255}, magenta[4] = {220, 0, 140, 255}, cyan[4] = {0, 230, 230, 255}, black[4] = {0, 0, 0, 255};
	const uint8_t green[4] = {0, 130, 60, 255};
	int first_x = box.left - box.left % step + step, first_y = box.top - box.top % step + step;
	for (int x = first_x; x < box.right; x += step)
		for (int y = 0; y < image.height; y++)
			draft_proof_pixel(&image, (x - box.left) * zoom, y, grid);
	for (int y = first_y; y < box.bottom; y += step)
		for (int x = 0; x < image.width; x++)
			draft_proof_pixel(&image, x, (y - box.top) * zoom, grid);
	for (int i = 0; i < points->count; i++) {
		const draft_proof_point_t *point = &points->point[i];
		if (point->axis) {
			if (point->axis == 1)
				draft_proof_line(&image, (int)lrint((point->x - box.left) * zoom), 0, (int)lrint((point->x - box.left) * zoom),
						 image.height - 1, magenta);
			else
				draft_proof_line(&image, 0, (int)lrint((point->y - box.top) * zoom), image.width - 1, (int)lrint((point->y - box.top) * zoom),
						 magenta);
		} else {
			int x = (int)lrint((point->x - box.left) * zoom), y = (int)lrint((point->y - box.top) * zoom);
			for (int yy = -4; yy <= 4; yy++)
				for (int xx = -4; xx <= 4; xx++)
					if (xx * xx + yy * yy <= 16)
						draft_proof_pixel(&image, x + xx, y + yy, cyan);
			for (int xx = -4; xx <= 4; xx++)
				draft_proof_pixel(&image, x + xx, y, black);
		}
		int label_x = point->axis == 1	 ? (int)((point->x - box.left) * zoom) + 4
			      : point->axis == 2 ? image.width - 14
						 : (int)((point->x - box.left) * zoom) + 6;
		int label_y = point->axis == 2 ? (int)((point->y - box.top) * zoom) + 2 : point->axis == 1 ? 2 : (int)((point->y - box.top) * zoom) - 8;
		draft_proof_digit(&image, i + 1, label_x, label_y);
		fprintf(legend, "point\t%s\t%s\t%d\t%s\t%.1f\t%.1f\n", part, VIEW_NAMES[view], i + 1, point->label, point->x, point->y);
	}
	for (int i = 0; i < bar_count; i++)
		if (bars[i].view == view) {
			int x0 = (int)lrint((bars[i].start[0] - box.left) * zoom), y0 = (int)lrint((bars[i].start[1] - box.top) * zoom);
			int x1 = (int)lrint((bars[i].end[0] - box.left) * zoom), y1 = (int)lrint((bars[i].end[1] - box.top) * zoom);
			for (int offset = -2; offset <= 2; offset++)
				draft_proof_line(&image, x0 + offset, y0, x1 + offset, y1, green);
			int id = points->count + i + 1;
			draft_proof_digit(&image, id, x0 + 4, y0 - 7);
			fprintf(legend, "bar\t%s\t%s\t%d\t%s\t%.1f\t%.1f\n", part, VIEW_NAMES[view], id, MEASURE_NAMES[bars[i].measure], bars[i].start[0],
				bars[i].start[1]);
		}
	if (!strcmp(part, "body"))
		draft_proof_paint(&image, box, zoom, root, view);
	bool good = save_image_png(path, image.rgba, image.width, image.height);
	draft_image_free(&image);
	return good;
}

static int draft_proof(const char *folder, const char *name, const char *out_dir) {
	char error[CHARACTER_ERROR] = {0};
	spec_t spec = {0};
	sheet_t sheet = {0};
	drawing_t drawn = {0};
	char *drawing_path = join_path(folder, name, ".jpg");
	if (!drawing_path || !spec_read(&spec, folder, name, error) || !sheet_read(&sheet, drawing_path, error) ||
	    !drawing_take(&drawn, &sheet, &spec, error)) {
		fprintf(stderr, "%s: %s\n", name, error[0] ? error : "could not read drawing");
		free(drawing_path);
		drawing_free(&drawn);
		spec_free(&spec);
		sheet_free(&sheet);
		return 2;
	}
	if (mkdir(out_dir, 0777) && errno != EEXIST) {
		fprintf(stderr, "cannot create %s\n", out_dir);
		goto fail;
	}
	char legend_path[4096];
	if (snprintf(legend_path, sizeof legend_path, "%s/Points.tsv", out_dir) >= (int)sizeof legend_path)
		goto fail;
	FILE *legend = fopen(legend_path, "wb");
	if (!legend) {
		fprintf(stderr, "cannot write %s\n", legend_path);
		goto fail;
	}
	fputs("kind\tpart\tview\tid\tlabel\tx\ty\n", legend);
	bar_t bars[DRAWING_BARS];
	int bar_count = drawing_bars(&drawn, bars);
	uint8_t *rgba = draft_proof_rgba(&sheet);
	if (!rgba) {
		fclose(legend);
		goto fail;
	}
	const char *const views[VIEWS] = {"front", "side", "back"};
	bool good = true;
	for (int v = 0; v < VIEWS && good; v++) {
		for (int part = 0; part < 2 && good; part++) {
			draft_proof_points_t points = {0};
			const char *part_name = part ? "body" : "heads";
			const json_t *root = spec.json, *head = json_get(root, "head"), *body = json_get(root, "body");
			if (part == 0 && v == VIEW_FRONT) {
				const json_t *front = json_get(head, "front"), *landmarks = json_get(head, "landmarks"), *seams = json_get(head, "jawSeam");
				double axis = json_get(front, "axis")->number;
				const json_t *half = json_get(front, "half");
				double sign = half && !strcmp(half->string, "left") ? -1 : 1;
				for (const json_t *p = landmarks ? landmarks->first : NULL; p; p = p->next)
					draft_proof_pair(&points, p->key, p, axis, sign);
				int i = 0;
				for (const json_t *p = seams ? seams->first : NULL; p; p = p->next) {
					char label[32];
					snprintf(label, sizeof label, "jawSeam%d", ++i);
					draft_proof_pair(&points, label, p, axis, sign);
				}
				draft_proof_axis(&points, "axis", json_get(front, "axis"), true, 0, 1);
				draft_proof_axis(&points, "jawHalf", json_get(front, "jawHalf"), true, axis, sign);
			} else if (part == 0 && v == VIEW_SIDE) {
				const json_t *side = json_get(head, "side"), *profile = json_get(head, "profileX"), *eyes = json_get(head, "eyeProfile");
				draft_proof_pair(&points, "ear", json_get(side, "ear"), 0, 1);
				draft_proof_axis(&points, "chinY", json_get(side, "chinY"), false, 0, 1);
				draft_proof_axis(&points, "tip", json_get(profile, "tip"), true, 0, 1);
				for (const json_t *p = eyes ? eyes->first : NULL; p; p = p->next) {
					char label[64];
					snprintf(label, sizeof label, "eye:%s", p->key);
					draft_proof_pair(&points, label, p, 0, 1);
				}
			} else if (part == 0 && v == VIEW_BACK) {
				const json_t *back = json_get(head, "back");
				draft_proof_axis(&points, "axis", json_get(back, "axis"), true, 0, 1);
				draft_proof_axis(&points, "earY", json_get(back, "earY"), false, 0, 1);
				draft_proof_axis(&points, "hairlineY", json_get(back, "hairlineY"), false, 0, 1);
			} else if (part == 1) {
				const json_t *axes = json_get(body, "axes"), *levels = json_get(body, "levels"), *widths = json_get(body, "halfWidth"),
					     *all = json_get(body, "points");
				draft_proof_axis(&points, "axis", json_get(axes, views[v]), true, 0, 1);
				if (v == VIEW_FRONT) {
					for (const json_t *p = levels ? levels->first : NULL; p; p = p->next)
						draft_proof_axis(&points, p->key, p, false, 0, 1);
					for (const json_t *p = widths ? widths->first : NULL; p; p = p->next) {
						char label[64];
						snprintf(label, sizeof label, "halfWidth %s", p->key);
						draft_proof_axis(&points, label, p, true, json_get(axes, views[v])->number, 1);
					}
				}
				const json_t *view_points = json_get(all, views[v]);
				for (const json_t *p = view_points ? view_points->first : NULL; p; p = p->next)
					draft_proof_pair(&points, p->key, p, 0, 1);
				if (v == VIEW_FRONT || v == VIEW_SIDE) {
					const char *key = v == VIEW_FRONT ? "arm" : "sideArm";
					const json_t *stations = json_get(body, key);
					for (const json_t *p = stations ? stations->first : NULL; p; p = p->next) {
						char label[64];
						snprintf(label, sizeof label, "%s", p->key);
						draft_proof_pair(&points, label, p, 0, 1);
					}
					if (v == VIEW_SIDE)
						draft_proof_pair(&points, "hand", json_get(body, "sideHand"), 0, 1);
				}
			}
			box_t box = part ? sheet.body[v] : sheet.heads[v];
			char path[4096];
			if (snprintf(path, sizeof path, "%s/%s-%s.png", out_dir, part_name, views[v]) >= (int)sizeof path) {
				good = false;
				break;
			}
			good = draft_proof_page(path, &sheet, rgba, box, part ? 3 : 4, part ? 40 : 20, &points, bars, bar_count, spec.json, legend, part_name,
						(view_t)v);
		}
	}
	free(rgba);
	drawing_free(&drawn);
	if (fclose(legend))
		good = false;
	if (!good) {
		fprintf(stderr, "%s: could not write proof pages under %s\n", name, out_dir);
		goto fail;
	}
	printf("%s: wrote six annotated proof PNGs and Points.tsv under %s\n", name, out_dir);
	free(drawing_path);
	spec_free(&spec);
	sheet_free(&sheet);
	return 0;
fail:
	free(drawing_path);
	drawing_free(&drawn);
	spec_free(&spec);
	sheet_free(&sheet);
	return 2;
}

static bool draft_point(json_t *view, const char *key, double x, double y, char error[CHARACTER_ERROR]) {
	char value[96];
	snprintf(value, sizeof value, "[%.1f,%.1f]", drawing_round1(x), drawing_round1(y));
	return draft_set(view, key, value, error);
}

typedef struct {
	const char *view;
	double path[3][2];
	double held;
	double cloth[2][3];
} draft_edge_t;
static double draft_rgb_gap(const double a[3], const double b[3]) {
	return sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}
static void draft_rgb_median(double (*values)[3], int count, double out[3]) {
	for (int c = 0; c < 3; c++) {
		double *one = malloc(sizeof *one * (size_t)count);
		for (int i = 0; i < count; i++)
			one[i] = values[i][c];
		qsort(one, count, sizeof *one, draft_value_cmp);
		out[c] = (count & 1) ? one[count / 2] : (one[count / 2 - 1] + one[count / 2]) * .5;
		free(one);
	}
}
static void draft_rgb_three(const double values[3][3], double out[3]) {
	for (int c = 0; c < 3; c++) {
		double one[3] = {values[0][c], values[1][c], values[2][c]};
		qsort(one, 3, sizeof *one, draft_value_cmp);
		out[c] = one[1];
	}
}
static void draft_even_rgb(const sheet_t *sheet, int x, int y, double out[3]) {
	for (int c = 0; c < 3; c++) {
		int sum = 0;
		for (int k = -2; k <= 2; k++) {
			int row = (y + k + sheet->height) % sheet->height;
			sum += sheet->rgb[3 * ((size_t)row * sheet->width + x) + c];
		}
		out[c] = sum / 5.;
	}
}
static bool draft_solve3(double a[3][4], double out[3]) {
	for (int c = 0; c < 3; c++) {
		int best = c;
		for (int r = c + 1; r < 3; r++)
			if (fabs(a[r][c]) > fabs(a[best][c]))
				best = r;
		if (fabs(a[best][c]) < 1e-10)
			return false;
		if (best != c)
			for (int j = c; j < 4; j++) {
				double q = a[c][j];
				a[c][j] = a[best][j];
				a[best][j] = q;
			}
		double divisor = a[c][c];
		for (int j = c; j < 4; j++)
			a[c][j] /= divisor;
		for (int r = 0; r < 3; r++)
			if (r != c) {
				double factor = a[r][c];
				for (int j = c; j < 4; j++)
					a[r][j] -= factor * a[c][j];
			}
	}
	for (int i = 0; i < 3; i++)
		out[i] = a[i][3];
	return true;
}

static void draft_basis(double row, const double knots[3], double basis[3]) {
	if (row <= knots[0])
		basis[0] = 1, basis[1] = basis[2] = 0;
	else if (row <= knots[1]) {
		double t = (row - knots[0]) / (knots[1] - knots[0]);
		basis[0] = 1 - t, basis[1] = t, basis[2] = 0;
	} else if (row < knots[2]) {
		double t = (row - knots[1]) / (knots[2] - knots[1]);
		basis[0] = 0, basis[1] = 1 - t, basis[2] = t;
	} else
		basis[0] = basis[1] = 0, basis[2] = 1;
}

static bool draft_edge_side(const drawing_t *drawn, view_t view, int way, int *rows, const double *half, int count, draft_edge_t *out) {
	double half_max = 0;
	for (int i = 0; i < count; i++)
		if (half[i] > half_max)
			half_max = half[i];
	int cols = (int)nearbyint(half_max) - 20;
	if (cols <= 1)
		return false;
	double *gain = malloc(sizeof *gain * (size_t)count * cols);
	int *line = malloc(sizeof *line * (size_t)count);
	double (*picked_outer)[3] = malloc(sizeof *picked_outer * (size_t)count), (*picked_inner)[3] = malloc(sizeof *picked_inner * (size_t)count);
	if (!gain || !line || !picked_outer || !picked_inner) {
		free(gain);
		free(line);
		free(picked_outer);
		free(picked_inner);
		return false;
	}
	double axis = drawn->spec->axes[view];
	for (int i = 0; i < count; i++)
		for (int c = 0; c < cols; c++) {
			int away = 20 + c, at = (int)nearbyint(axis + way * away);
			double samples_outer[3][3], samples_inner[3][3], o[3], in[3];
			int sample = 0;
			for (int k = 3; k <= 7; k += 2) {
				double a[3], b[3];
				draft_even_rgb(drawn->sheet, at + way * k, rows[i], a);
				draft_even_rgb(drawn->sheet, at - way * k, rows[i], b);
				memcpy(samples_outer[sample], a, sizeof a);
				memcpy(samples_inner[sample], b, sizeof b);
				sample++;
			}
			draft_rgb_three(samples_outer, o);
			draft_rgb_three(samples_inner, in);
			bool seen = away > .60 * half[i] && away < half[i] + 2;
			gain[(size_t)i * cols + c] = seen ? fmin(draft_rgb_gap(o, in), 120) / 120. : -1;
		}
	char error[CHARACTER_ERROR] = {0};
	if (!sections_strongest(gain, count, cols, line, error))
		goto fail;
	/* Sample the chosen columns from the original row-by-distance buffers. */
	for (int i = 0; i < count; i++) {
		int c = line[i];
		int away = 20 + c, at = (int)nearbyint(axis + way * away);
		double samples_outer[3][3], samples_inner[3][3], o[3], in[3];
		int sample = 0;
		for (int k = 3; k <= 7; k += 2) {
			double a[3], b[3];
			draft_even_rgb(drawn->sheet, at + way * k, rows[i], a);
			draft_even_rgb(drawn->sheet, at - way * k, rows[i], b);
			memcpy(samples_outer[sample], a, sizeof a);
			memcpy(samples_inner[sample], b, sizeof b);
			sample++;
		}
		draft_rgb_three(samples_outer, o);
		draft_rgb_three(samples_inner, in);
		memcpy(picked_outer[i], o, sizeof o);
		memcpy(picked_inner[i], in, sizeof in);
	}
	draft_rgb_median(picked_outer, count, out->cloth[0]);
	draft_rgb_median(picked_inner, count, out->cloth[1]);
	double apart = draft_rgb_gap(out->cloth[0], out->cloth[1]);
	bool *held = calloc((size_t)count, sizeof *held);
	int nheld = 0, first = -1;
	if (!held)
		goto fail;
	for (int i = 0; i < count; i++) {
		held[i] = draft_rgb_gap(picked_outer[i], out->cloth[0]) < apart / 2 && draft_rgb_gap(picked_inner[i], out->cloth[1]) < apart / 2;
		if (held[i]) {
			nheld++;
			if (first < 0)
				first = i;
		}
	}
	out->held = (double)nheld / count;
	bool good = apart >= 90 && out->held >= .65 && first >= 0;
	if (good) {
		double knots[3] = {rows[first], (rows[first] + rows[count - 1]) * .5, rows[count - 1]}, normal[3][4] = {{0}};
		for (int i = 0; i < count; i++)
			if (held[i]) {
				double b[3];
				draft_basis(rows[i], knots, b);
				for (int a = 0; a < 3; a++) {
					for (int c = 0; c < 3; c++)
						normal[a][c] += b[a] * b[c];
					normal[a][3] += b[a] * (20 + line[i]);
				}
			}
		double places[3];
		if (!draft_solve3(normal, places))
			good = false;
		double residual = 0;
		double *under = malloc(sizeof *under * (size_t)nheld);
		int under_count = 0;
		if (!under)
			good = false;
		if (good)
			for (int i = 0; i < count; i++)
				if (held[i]) {
					double b[3];
					draft_basis(rows[i], knots, b);
					double predict = b[0] * places[0] + b[1] * places[1] + b[2] * places[2];
					residual += fabs(predict - (20 + line[i]));
					under[under_count++] = half[i] - predict;
				}
		if (good && residual / nheld > 3)
			good = false;
		if (good && drawn->spread_arms) {
			qsort(under, (size_t)under_count, sizeof *under, draft_value_cmp);
			double median = under_count & 1 ? under[under_count / 2] : (under[under_count / 2 - 1] + under[under_count / 2]) * .5;
			if (median < 4)
				good = false;
		}
		free(under);
		if (good) {
			out->view = VIEW_NAMES[view];
			for (int i = 0; i < 3; i++)
				out->path[i][0] = axis + way * places[i], out->path[i][1] = knots[i];
		}
	}
	free(held);
	free(gain);
	free(line);
	free(picked_outer);
	free(picked_inner);
	return good;
fail:
	free(gain);
	free(line);
	free(picked_outer);
	free(picked_inner);
	return false;
}

static int draft_suggest_edges(const drawing_t *drawn, const trunk_t *trunk, draft_edge_t edges[4]) {
	const view_t views[2] = {VIEW_FRONT, VIEW_BACK};
	int found = 0;
	for (int v = 0; v < 2; v++) {
		view_t view = views[v];
		int shift = (int)nearbyint(drawn->floor[view] - drawn->floor[VIEW_FRONT]);
		int top = (int)nearbyint(drawn->spec->levels[LEVEL_COLLAR] + shift) + 24;
		int bottom = (int)nearbyint(drawn->spec->levels[LEVEL_HEM] + shift) - 6;
		if (top < 0)
			top = 0;
		if (bottom > drawn->sheet->height)
			bottom = drawn->sheet->height;
		int count = bottom - top;
		if (count < 1)
			continue;
		int *rows = malloc(sizeof *rows * (size_t)count);
		double *half = malloc(sizeof *half * (size_t)count);
		if (!rows || !half) {
			free(rows);
			free(half);
			continue;
		}
		for (int i = 0; i < count; i++) {
			rows[i] = top + i;
			half[i] = trunk_half(trunk, (drawn->floor[view] - rows[i]) * drawn->scale[view]) / drawn->scale[view];
		}
		draft_edge_t pair[2];
		int sides = 0;
		for (int way = -1; way <= 1; way += 2) {
			draft_edge_t edge = {0};
			if (draft_edge_side(drawn, view, way, rows, half, count, &edge))
				pair[sides++] = edge;
		}
		if (sides == 2 && (pair[0].held + pair[1].held) / 2 >= .75) {
			double apart = fmax(draft_rgb_gap(pair[0].cloth[0], pair[1].cloth[0]), draft_rgb_gap(pair[0].cloth[1], pair[1].cloth[1]));
			if (apart < 40) {
				edges[found++] = pair[0];
				edges[found++] = pair[1];
			}
		}
		free(rows);
		free(half);
	}
	return found;
}

static double draft_rgb_mean_gap(const double a[3], const double b[3]) {
	return draft_rgb_gap(a, b);
}

static void draft_stripe_clear(const double *strip, int width, int rows, const int *middle, int half, double *gain) {
	for (int i = 0; i < rows; i++) {
		double left[3] = {0}, right[3] = {0}, inside_left[3] = {0}, inside_right[3] = {0};
		for (int k = 3; k <= 5; k++)
			for (int c = 0; c < 3; c++) {
				left[c] += strip[((size_t)i * width + middle[i] - (half + k)) * 3 + c] / 3.;
				right[c] += strip[((size_t)i * width + middle[i] + (half + k)) * 3 + c] / 3.;
			}
		for (int k = 2; k <= 3; k++)
			for (int c = 0; c < 3; c++) {
				inside_left[c] += strip[((size_t)i * width + middle[i] - (half - k)) * 3 + c] / 2.;
				inside_right[c] += strip[((size_t)i * width + middle[i] + (half - k)) * 3 + c] / 2.;
			}
		*gain++ = fmin(draft_rgb_mean_gap(inside_left, left), draft_rgb_mean_gap(inside_right, right)) - draft_rgb_mean_gap(left, right);
	}
}

static bool draft_stripe_inset(const drawing_t *drawn, const trunk_t *trunk, const sheet_t *sheet, view_t view, const int *rows, int row_count, int *result) {
	int way = view == VIEW_FRONT ? -1 : 1;
	double axis = drawn->spec->axes[view];
	int start = row_count / 4;
	double *widths = malloc(sizeof *widths * (size_t)(row_count - start));
	if (!widths)
		return false;
	int count = 0;
	for (int i = start; i < row_count; i++) {
		double height = (drawn->floor[VIEW_SIDE] - rows[i]) * drawn->scale[VIEW_SIDE];
		int y = (int)nearbyint(drawn->floor[view] - height / drawn->scale[view]);
		if (y < 0)
			y = 0;
		if (y >= sheet->height)
			y = sheet->height - 1;
		double outer = trunk_outer(trunk, height) / drawn->scale[view], inner = trunk_inner(trunk, height) / drawn->scale[view];
		int limit = (int)ceil(fmax(outer - inner, 12));
		int length = limit - 2;
		if (length < 1)
			continue;
		double (*line)[3] = malloc(sizeof *line * (size_t)length);
		if (!line) {
			free(widths);
			return false;
		}
		for (int k = 2; k < limit; k++) {
			int x = (int)nearbyint(axis + way * (outer - k));
			if (x < 0)
				x = 0;
			if (x >= sheet->width)
				x = sheet->width - 1;
			draft_even_rgb(sheet, x, y, line[k - 2]);
		}
		double cloth[3];
		draft_rgb_median(line + length / 2, length - length / 2, cloth);
		int last = -1;
		for (int k = 0; k < length; k++)
			if (draft_rgb_gap(line[k], cloth) > 60)
				last = k;
		widths[count++] = last >= 0 ? last + 2 : 0;
		free(line);
	}
	if (!count) {
		free(widths);
		return false;
	}
	qsort(widths, (size_t)count, sizeof *widths, draft_value_cmp);
	double median = count & 1 ? widths[count / 2] : (widths[count / 2 - 1] + widths[count / 2]) * .5;
	*result = (int)fmin(24, nearbyint(median) + 4);
	free(widths);
	return true;
}

static double draft_point_height(const drawing_t *drawn, view_t view, int point, double usual);

static json_t *draft_suggest_stripe(const drawing_t *drawn, const trunk_t *trunk, char error[CHARACTER_ERROR]) {
	const json_t *sleeve = json_get(json_get(json_get(drawn->spec->json, "garment"), "sleeve"), "kind");
	if (drawn->spread_arms || (sleeve && sleeve->kind == JSON_STRING && !strcmp(sleeve->string, "bare")))
		return json_parse("null", 4, error);
	const int wide = 26, width = 2 * wide + 1;
	const double (*stations)[3] = (const double (*)[3])drawn->spec->side_arm;
	double *xs = malloc(sizeof *xs * ARM_STATIONS), *ys = malloc(sizeof *ys * ARM_STATIONS);
	if (!xs || !ys) {
		free(xs);
		free(ys);
		return NULL;
	}
	for (int i = 0; i < ARM_STATIONS; i++)
		xs[i] = stations[i][1], ys[i] = stations[i][0];
	int y0 = (int)nearbyint(stations[ARM_SHOULDER][1]) - 6, y1 = (int)nearbyint(stations[ARM_SLEEVE][1]) - 6, rows = y1 - y0;
	if (rows <= 0) {
		free(xs);
		free(ys);
		return json_parse("null", 4, error);
	}
	double (*strip)[3] = malloc(sizeof *strip * (size_t)rows * width);
	if (!strip) {
		free(xs);
		free(ys);
		return NULL;
	}
	for (int i = 0; i < rows; i++) {
		double row = y0 + i, centre = drawing_interp(row, xs, ys, ARM_STATIONS);
		for (int j = 0; j < width; j++) {
			int x = (int)nearbyint(centre + j - wide);
			if (x < 0)
				x = 0;
			if (x >= drawn->sheet->width)
				x = drawn->sheet->width - 1;
			draft_even_rgb(drawn->sheet, x, (int)row, strip[(size_t)i * width + j]);
		}
	}
	free(xs);
	free(ys);
	double best = 0, best_half = 0, best_first = 0, best_slope = 0;
	double rows_mean = (y0 + y1 - 1) * .5;
	int *middle = malloc(sizeof *middle * (size_t)rows), *found_rows = malloc(sizeof *found_rows * (size_t)rows);
	double *gain = malloc(sizeof *gain * (size_t)rows);
	if (!middle || !found_rows || !gain) {
		free(strip);
		free(middle);
		free(found_rows);
		free(gain);
		return NULL;
	}
	for (int i = 0; i < rows; i++)
		found_rows[i] = y0 + i;
	for (int half = 5; half < 15; half++)
		for (int lean_i = 0; lean_i < 7; lean_i++)
			for (int start = -12; start <= 12; start++) {
				double lean = -.15 + .05 * lean_i;
				bool valid = true;
				for (int i = 0; i < rows; i++) {
					middle[i] = (int)nearbyint(wide + start + lean * ((y0 + i) - rows_mean));
					if (middle[i] < half + 5 || middle[i] > 2 * wide - half - 5)
						valid = false;
				}
				if (!valid)
					continue;
				draft_stripe_clear((const double *)strip, width, rows, middle, half, gain);
				int above = 0;
				for (int i = 0; i < rows; i++)
					above += gain[i] > 30;
				if ((double)above / rows <= .6)
					continue;
				double *sorted = malloc(sizeof *sorted * (size_t)rows);
				memcpy(sorted, gain, sizeof *sorted * (size_t)rows);
				qsort(sorted, (size_t)rows, sizeof *sorted, draft_value_cmp);
				double median = rows & 1 ? sorted[rows / 2] : (sorted[rows / 2 - 1] + sorted[rows / 2]) * .5;
				free(sorted);
				if (median > fmax(60, best)) {
					/* Fit the same sleeve centreline through the selected strip positions. */
					double sx = 0, sy = 0, sxx = 0, sxy = 0;
					/* centre values were sampled from the sideArm stations; recover them directly. */
					double stations_y[ARM_STATIONS], stations_x[ARM_STATIONS];
					for (int k = 0; k < ARM_STATIONS; k++)
						stations_y[k] = drawn->spec->side_arm[k][1], stations_x[k] = drawn->spec->side_arm[k][0];
					for (int i = 0; i < rows; i++) {
						double y = y0 + i, x = drawing_interp(y, stations_y, stations_x, ARM_STATIONS) + middle[i] - wide;
						sx += y;
						sy += x;
						sxx += y * y;
						sxy += y * x;
					}
					double slope = (rows * sxy - sx * sy) / (rows * sxx - sx * sx), first = (sy - slope * sx) / rows;
					best = median;
					best_half = half;
					best_first = first;
					best_slope = slope;
				}
			}
	free(middle);
	free(gain);
	if (best <= 0) {
		free(strip);
		return json_parse("null", 4, error);
	}
	/* Extend the fitted stripe to where its contrast disappears near the collar and cuff. */
	int all_start = (int)nearbyint(drawn->spec->side_arm[ARM_SHOULDER][1]) - 30, all_end = (int)nearbyint(drawn->spec->side_arm[ARM_SLEEVE][1]) + 12,
	    all_count = all_end - all_start;
	int *all_rows = malloc(sizeof *all_rows * (size_t)all_count), *all_middle = malloc(sizeof *all_middle * (size_t)all_count);
	double *all_gain = malloc(sizeof *all_gain * (size_t)all_count);
	double (*whole)[3] = malloc(sizeof *whole * (size_t)all_count * width);
	if (!all_rows || !all_middle || !all_gain || !whole) {
		free(strip);
		free(all_rows);
		free(all_middle);
		free(all_gain);
		free(whole);
		return NULL;
	}
	for (int i = 0; i < all_count; i++) {
		all_rows[i] = all_start + i;
		double centre = best_first + best_slope * all_rows[i];
		all_middle[i] = wide;
		for (int j = 0; j < width; j++) {
			int x = (int)nearbyint(centre + j - wide);
			if (x < 0)
				x = 0;
			if (x >= drawn->sheet->width)
				x = drawn->sheet->width - 1;
			draft_even_rgb(drawn->sheet, x, all_rows[i], whole[(size_t)i * width + j]);
		}
	}
	int *mid = malloc(sizeof *mid * (size_t)all_count);
	for (int i = 0; i < all_count; i++)
		mid[i] = wide;
	draft_stripe_clear((const double *)whole, width, all_count, mid, (int)best_half, all_gain);
	free(mid);
	free(whole);
	free(strip);
	for (int i = 0; i < all_count; i++)
		all_gain[i] = all_gain[i] > 30 ? 1 : 0;
	int centre = (int)nearbyint(rows_mean) - all_start;
	int low = centre, high = centre;
	while (low > 0 && (all_gain[low - 3 < 0 ? 0 : low - 3] || all_gain[low - 2 < 0 ? 0 : low - 2] || all_gain[low - 1]))
		low--;
	while (high < all_count - 1 && (all_gain[high + 1] || ((high + 2 < all_count) && all_gain[high + 2]) || ((high + 3 < all_count) && all_gain[high + 3])))
		high++;
	if (low < 0)
		low = 0;
	if (high >= all_count)
		high = all_count - 1;
	int inset_front = 0, inset_back = 0;
	if (!draft_stripe_inset(drawn, trunk, drawn->sheet, VIEW_FRONT, found_rows, rows, &inset_front) ||
	    !draft_stripe_inset(drawn, trunk, drawn->sheet, VIEW_BACK, found_rows, rows, &inset_back)) {
		free(found_rows);
		free(all_rows);
		free(all_middle);
		free(all_gain);
		return NULL;
	}
	free(found_rows);
	character_json_buffer_t out = {0};
	bool good = draft_buffer_printf(&out, "{\"path\":[[%.1f,%d],[%.1f,%d]],\"half\":%.1f,\"inset\":[%d,%d]}",
					drawing_round1(best_first + best_slope * all_rows[low]), all_rows[low],
					drawing_round1(best_first + best_slope * all_rows[high]), all_rows[high], best_half + .5, inset_front, inset_back);
	free(all_rows);
	free(all_middle);
	free(all_gain);
	if (!good) {
		free(out.data);
		return NULL;
	}
	json_t *result = json_parse(out.data, out.size, error);
	free(out.data);
	return result;
}

static int draft_suggest_rows(const drawing_t *drawn, view_t view, int above, int below, int **out) {
	int shift = (int)nearbyint(drawn->floor[view] - drawn->floor[VIEW_FRONT]);
	int start = (int)nearbyint(drawn->spec->levels[LEVEL_COLLAR] + shift) + above;
	int end = (int)nearbyint(drawn->spec->levels[LEVEL_HEM] + shift) - below;
	if (end <= start)
		return 0;
	int *rows = malloc(sizeof *rows * (size_t)(end - start));
	if (!rows)
		return 0;
	for (int i = 0; i < end - start; i++)
		rows[i] = start + i;
	*out = rows;
	return end - start;
}

static void draft_across(const sheet_t *sheet, double x, const int *rows, int count, double *clear, double *middle) {
	if (count <= 0 || !rows) {
		*clear = 0;
		*middle = 0;
		return;
	}
	double (*line)[3] = malloc(sizeof *line * (size_t)count);
	if (!line) {
		*clear = 0;
		*middle = 0;
		return;
	}
	int centre = (int)nearbyint(x);
	for (int i = 0; i < count; i++)
		for (int c = 0; c < 3; c++) {
			double sum = 0;
			for (int k = -3; k <= 3; k++) {
				int col = centre + k;
				if (col < 0)
					col = 0;
				if (col >= sheet->width)
					col = sheet->width - 1;
				sum += sheet->rgb[3 * ((size_t)rows[i] * sheet->width + col) + c];
			}
			line[i][c] = sum / 7;
		}
	*clear = 0;
	*middle = 0;
	for (int half = 4; half < 16; half++)
		for (int y = half + 7; y < count - half - 7; y++) {
			double above[3] = {0}, below[3] = {0}, inside[3] = {0}, variance[3] = {0};
			int ninside = 2 * half - 3;
			for (int k = y - half - 6; k < y - half - 2; k++)
				for (int c = 0; c < 3; c++)
					above[c] += line[k][c] / 4;
			for (int k = y + half + 2; k < y + half + 6; k++)
				for (int c = 0; c < 3; c++)
					below[c] += line[k][c] / 4;
			for (int k = y - half + 2; k < y + half - 1; k++)
				for (int c = 0; c < 3; c++)
					inside[c] += line[k][c] / ninside;
			for (int k = y - half + 2; k < y + half - 1; k++)
				for (int c = 0; c < 3; c++) {
					double d = line[k][c] - inside[c];
					variance[c] += d * d / ninside;
				}
			double std = (sqrt(variance[0]) + sqrt(variance[1]) + sqrt(variance[2])) / 3;
			double gain = fmin(draft_rgb_gap(inside, above), draft_rgb_gap(inside, below)) - draft_rgb_gap(above, below) - 2 * std;
			if (gain > *clear)
				*clear = gain, *middle = rows[y];
		}
	free(line);
}

static json_t *draft_suggest_bands(const drawing_t *drawn, const trunk_t *trunk, char error[CHARACTER_ERROR]) {
	const double usual = .70 * drawn->stature;
	double height = draft_point_height(drawn, VIEW_FRONT, FRONT_CHEST, usual);
	double chest = trunk_half(trunk, height);
	const view_t views[2] = {VIEW_FRONT, VIEW_BACK};
	double trunk_rows[2][4], edges[2];
	for (int v = 0; v < 2; v++) {
		view_t view = views[v];
		int *rows = NULL, count = draft_suggest_rows(drawn, view, 15, 5, &rows);
		if (count <= 0)
			return json_parse("[]", 2, error);
		double clear[3][2], middle[3][2];
		const double shares[3] = {1. / 3, 2. / 3, .9};
		for (int s = 0; s < 3; s++)
			for (int way = -1; way <= 1; way += 2)
				draft_across(drawn->sheet, drawn->spec->axes[view] + way * shares[s] * chest / drawn->scale[view], rows, count,
					     &clear[s][way == 1], &middle[s][way == 1]);
		double min_clear = fmin(fmin(clear[1][0], clear[1][1]), fmin(clear[2][0], clear[2][1]));
		double low = fmin(fmin(middle[1][0], middle[1][1]), fmin(middle[2][0], middle[2][1]));
		double high = fmax(fmax(middle[1][0], middle[1][1]), fmax(middle[2][0], middle[2][1]));
		if (min_clear < 100 || high - low > 14) {
			free(rows);
			return json_parse("[]", 2, error);
		}
		for (int s = 0; s < 3; s++) {
			double sum = 0;
			int samples = 0;
			for (int w = 0; w < 2; w++)
				if (clear[s][w] > 100)
					sum += middle[s][w], samples++;
			trunk_rows[v][s + 1] = samples ? sum / samples : NAN;
		}
		double first_sum = 0;
		int first_count = 0;
		for (int w = 0; w < 2; w++)
			if (clear[0][w] > 100)
				first_sum += middle[0][w], first_count++;
		trunk_rows[v][0] = first_count ? first_sum / first_count : NAN;
		if (!isfinite(trunk_rows[v][0]) || fabs(trunk_rows[v][0] - trunk_rows[v][1]) > 14)
			trunk_rows[v][0] = trunk_rows[v][1];
		free(rows);
	}
	for (int v = 0; v < 2; v++) {
		view_t view = views[v];
		int way = view == VIEW_FRONT ? -1 : 1;
		double band_height = (drawn->floor[view] - trunk_rows[v][3]) * drawn->scale[view] - .03;
		double middle = (trunk_outer(trunk, band_height) + trunk_inner(trunk, band_height)) * .5 / drawn->scale[view];
		int *rows = NULL, count = draft_suggest_rows(drawn, view, 15, 5, &rows);
		double clear = 0, row = 0;
		if (count <= 0)
			return json_parse("[]", 2, error);
		draft_across(drawn->sheet, drawn->spec->axes[view] + way * middle, rows, count, &clear, &row);
		free(rows);
		if (clear < 100)
			return json_parse("[]", 2, error);
		edges[v] = row;
	}
	int *rows = NULL, row_count = draft_suggest_rows(drawn, VIEW_FRONT, 15, 5, &rows);
	if (row_count <= 0)
		return json_parse("[]", 2, error);
	double ys[ARM_STATIONS], xs[ARM_STATIONS], widths[ARM_STATIONS];
	for (int i = 0; i < ARM_STATIONS; i++)
		ys[i] = drawn->spec->side_arm[i][1], xs[i] = drawn->spec->side_arm[i][0], widths[i] = drawn->spec->side_arm[i][2];
	double mean_front = (trunk_rows[0][0] + trunk_rows[0][1] + trunk_rows[0][2] + trunk_rows[0][3]) * .25;
	double profile_row = drawn->floor[VIEW_SIDE] - (drawn->floor[VIEW_FRONT] - mean_front) * drawn->scale[VIEW_FRONT] / drawn->scale[VIEW_SIDE];
	double centre = drawing_interp(profile_row, ys, xs, ARM_STATIONS), wide = drawing_interp(profile_row, ys, widths, ARM_STATIONS);
	double side_y[3];
	for (int k = 0; k < 3; k++) {
		double clear = 0, middle = 0;
		draft_across(drawn->sheet, centre + (-.7 + k * .7) * wide, rows, row_count, &clear, &middle);
		if (clear < 100) {
			free(rows);
			return json_parse("[]", 2, error);
		}
		side_y[k] = middle;
	}
	free(rows);
	character_json_buffer_t out = {0};
	bool good = draft_buffer_printf(
	    &out, "[{\"trunk\":{\"front\":[%.1f,%.1f,%.1f,%.1f],\"back\":[%.1f,%.1f,%.1f,%.1f]},\"front\":%.1f,\"side\":[%.1f,%.1f,%.1f],\"back\":%.1f}]",
	    drawing_round1(trunk_rows[0][0]), drawing_round1(trunk_rows[0][1]), drawing_round1(trunk_rows[0][2]), drawing_round1(trunk_rows[0][3]),
	    drawing_round1(trunk_rows[1][0]), drawing_round1(trunk_rows[1][1]), drawing_round1(trunk_rows[1][2]), drawing_round1(trunk_rows[1][3]),
	    drawing_round1(edges[0]), drawing_round1(side_y[0]), drawing_round1(side_y[1]), drawing_round1(side_y[2]), drawing_round1(edges[1]));
	if (!good) {
		free(out.data);
		return NULL;
	}
	json_t *result = json_parse(out.data, out.size, error);
	free(out.data);
	return result;
}

static double draft_point_height(const drawing_t *drawn, view_t view, int point, double usual) {
	const double *held = view == VIEW_FRONT ? drawn->spec->front[point] : NULL;
	return held && isfinite(held[1]) ? drawing_height(drawn, held[1]) : usual;
}

static bool draft_buffer_printf(character_json_buffer_t *buffer, const char *format, ...) {
	va_list args;
	va_start(args, format);
	va_list copy;
	va_copy(copy, args);
	int size = vsnprintf(NULL, 0, format, copy);
	va_end(copy);
	if (size < 0) {
		va_end(args);
		return false;
	}
	char *text = malloc((size_t)size + 1);
	if (!text) {
		va_end(args);
		return false;
	}
	vsnprintf(text, (size_t)size + 1, format, args);
	va_end(args);
	bool good = character_json_append(buffer, text, (size_t)size);
	free(text);
	return good;
}

static bool draft_edges_json(const drawing_t *drawn, const trunk_t *trunk, char error[CHARACTER_ERROR], char **json, size_t *size) {
	draft_edge_t edges[4];
	int count = draft_suggest_edges(drawn, trunk, edges);
	character_json_buffer_t buffer = {0};
	if (!character_json_append(&buffer, "[", 1))
		return false;
	for (int i = 0; i < count; i++) {
		if (i && !character_json_append(&buffer, ",", 1)) {
			free(buffer.data);
			return false;
		}
		if (!draft_buffer_printf(&buffer, "{\"view\":\"%s\",\"path\":[", edges[i].view)) {
			free(buffer.data);
			return false;
		}
		for (int p = 0; p < 3; p++)
			if (!draft_buffer_printf(&buffer, "%s[%.1f,%.1f]", p ? "," : "", drawing_round1(edges[i].path[p][0]),
						 drawing_round1(edges[i].path[p][1]))) {
				free(buffer.data);
				return false;
			}
		if (!character_json_append(&buffer, "]}", 2)) {
			free(buffer.data);
			return false;
		}
	}
	if (!character_json_append(&buffer, "]", 1)) {
		free(buffer.data);
		return false;
	}
	(void)error;
	*json = buffer.data;
	*size = buffer.size;
	return true;
}

static int draft_fill(const char *folder, const char *name) {
	char error[CHARACTER_ERROR] = {0};
	spec_t spec = {0};
	sheet_t sheet = {0};
	drawing_t drawn = {0};
	trunk_t trunk = {0};
	picture_t picture = {0};
	arm_t arm = {0};
	char *spec_path = join_path(folder, name, ".xml"), *drawing_path = join_path(folder, name, ".jpg");
	struct stat info;
	if (!spec_path || !drawing_path || stat(spec_path, &info) || !spec_read(&spec, folder, name, error) || !sheet_read(&sheet, drawing_path, error) ||
	    !drawing_take(&drawn, &sheet, &spec, error) || !trunk_take(&trunk, &drawn, error) || !picture_take(&picture, &sheet, &spec, error) ||
	    !arm_take(&arm, &trunk, &picture, error)) {
		fprintf(stderr, "%s: %s\n", name, error[0] ? error : "could not read draft drawing");
		arm_free(&arm);
		picture_free(&picture);
		trunk_free(&trunk);
		drawing_free(&drawn);
		sheet_free(&sheet);
		spec_free(&spec);
		free(spec_path);
		free(drawing_path);
		return 2;
	}
	json_t *body = (json_t *)json_get(spec.json, "body");
	if (!is_object(body)) {
		fprintf(stderr, "%s: body is not an object\n", name);
		goto fail;
	}
	json_t *points = (json_t *)json_get(body, "points");
	if (!points) {
		if (!draft_set(body, "points", "{}", error))
			goto failed;
		points = (json_t *)json_get(body, "points");
	}
	json_t *front = (json_t *)json_get(points, "front"), *side = (json_t *)json_get(points, "side");
	if (!front) {
		if (!draft_set(points, "front", "{}", error))
			goto failed;
		front = (json_t *)json_get(points, "front");
	}
	if (!side) {
		if (!draft_set(points, "side", "{}", error))
			goto failed;
		side = (json_t *)json_get(points, "side");
	}
	if (!is_object(front) || !is_object(side)) {
		snprintf(error, sizeof error, "body.points views must be objects");
		goto failed;
	}
	double levels[FRONT_POINTS];
	levels[FRONT_NECK] = drawing_height(&drawn, drawn.neck_row);
	levels[FRONT_CHEST] = draft_point_height(&drawn, VIEW_FRONT, FRONT_CHEST, .70 * drawn.stature);
	levels[FRONT_WAIST] = draft_point_height(&drawn, VIEW_FRONT, FRONT_WAIST, .60 * drawn.stature);
	levels[FRONT_HIPS] = draft_point_height(&drawn, VIEW_FRONT, FRONT_HIPS, .50 * drawn.stature);
	double middle, crease, outside, pit;
	yoke_levels(&trunk, &arm, &middle, &crease, &outside, &pit);
	levels[FRONT_ARMPIT] = draft_point_height(&drawn, VIEW_FRONT, FRONT_ARMPIT, pit);
	for (int p = 0; p < FRONT_POINTS; p++) {
		if (json_get(front, FRONT_NAMES[p]))
			continue;
		double across = p == FRONT_NECK ? drawing_metres(&drawn, MEASURE_NECK) / 2 : trunk_half(&trunk, levels[p]);
		if (!draft_point(front, FRONT_NAMES[p], spec.axes[VIEW_FRONT] - across / drawn.scale[VIEW_FRONT], drawing_row(&drawn, VIEW_FRONT, levels[p]),
				 error))
			goto failed;
	}
	for (int p = 0; p < SIDE_POINTS; p++) {
		if (json_get(side, SIDE_NAMES[p]))
			continue;
		int girth = p / 2;
		static const double shares[GIRTHS] = {.70, .60, .50};
		double usual = shares[girth] * drawn.stature;
		const double *held = spec.side[p];
		double height = isfinite(held[1]) ? drawing_height(&drawn, held[1]) : usual;
		double back, forward;
		drawing_profile(&drawn, height, &back, &forward);
		double across = p % 2 ? back : forward;
		double x = spec.axes[VIEW_SIDE] + (drawing_ahead(&drawn, spec.axes[VIEW_SIDE]) - across) / drawn.scale[VIEW_SIDE];
		if (!draft_point(side, SIDE_NAMES[p], x, drawing_row(&drawn, VIEW_SIDE, height), error))
			goto failed;
	}
	/* Python reloads the completed point draft before it runs suggest.paint. Rebuild the native drawing and
	 * sections from those newly filled points too. */
	drawing_free(&drawn);
	trunk_free(&trunk);
	spec_fill(&spec, spec.json);
	if (!drawing_take(&drawn, &sheet, &spec, error) || !trunk_take(&trunk, &drawn, error))
		goto failed;
	json_t *paint = (json_t *)json_get(spec.json, "paint");
	if (is_object(paint)) {
		if (!json_get(paint, "edges")) {
			char *suggested = NULL;
			size_t suggested_size = 0;
			if (!draft_edges_json(&drawn, &trunk, error, &suggested, &suggested_size))
				goto failed;
			json_t *edges = json_parse(suggested, suggested_size, error);
			free(suggested);
			if (!edges)
				goto failed;
			if (!draft_set_node(paint, "edges", edges)) {
				json_free(edges);
				goto failed;
			}
		}
		if (!json_get(paint, "stripe")) {
			json_t *stripe = draft_suggest_stripe(&drawn, &trunk, error);
			if (!stripe || !draft_set_node(paint, "stripe", stripe)) {
				json_free(stripe);
				goto failed;
			}
		}
		if (!json_get(paint, "bands")) {
			json_t *bands = draft_suggest_bands(&drawn, &trunk, error);
			if (!bands || !draft_set_node(paint, "bands", bands)) {
				json_free(bands);
				goto failed;
			}
		}
		if (!json_get(paint, "covers") && !draft_set(paint, "covers", "[]", error))
			goto failed;
		if (!json_get(paint, "accents") && !draft_set(paint, "accents", "null", error))
			goto failed;
	}
	size_t written = 0;
	char *serialized = spec_xml_write(spec.json, &written);
	if (!serialized || !draft_write(spec_path, (const uint8_t *)serialized, written, info.st_mode)) {
		fprintf(stderr, "%s: cannot safely replace %s\n", name, spec_path);
		free(serialized);
		goto fail;
	}
	printf("%s: filled missing front and side body points\n", name);
	free(serialized);
	arm_free(&arm);
	picture_free(&picture);
	trunk_free(&trunk);
	drawing_free(&drawn);
	sheet_free(&sheet);
	spec_free(&spec);
	free(spec_path);
	free(drawing_path);
	return 0;
failed:
	fprintf(stderr, "%s: %s\n", name, error[0] ? error : "could not fill points");
fail:
	arm_free(&arm);
	picture_free(&picture);
	trunk_free(&trunk);
	drawing_free(&drawn);
	sheet_free(&sheet);
	spec_free(&spec);
	free(spec_path);
	free(drawing_path);
	return 2;
}

static bool draft_store_drawing(const char *source, const char *destination, int width, int height) {
	size_t size = 0;
	uint8_t *bytes = NULL;
	if (read_file(source, &bytes, &size) && size >= 2 && bytes[0] == 0xff && bytes[1] == 0xd8) {
		bool good = draft_write(destination, bytes, size, 0644);
		free(bytes);
		return good;
	}
	free(bytes);
	int w = 0, h = 0;
	uint8_t *pixels = load_image(source, &w, &h);
	if (!pixels)
		return false;
	bool good = w == width && h == height && save_image_jpg(destination, pixels, w, h, 90);
	image_free(pixels);
	return good;
}

static int draft_new(const char *folder, const char *name, const char *drawing, double height, const char *like_name) {
	char error[CHARACTER_ERROR] = {0};
	if (!draft_name(name) || !draft_name(like_name) || !isfinite(height) || !(height > 0)) {
		fprintf(stderr, "new needs a valid name, finite positive height and --like NAME\n");
		return 1;
	}
	char *spec_path = join_path(folder, name, ".xml"), *drawing_path = join_path(folder, name, ".jpg"), *like_path = join_path(folder, like_name, ".xml");
	struct stat info;
	if (!spec_path || !drawing_path || !like_path || !lstat(spec_path, &info) || !lstat(drawing_path, &info)) {
		fprintf(stderr, "%s already exists or its path is too long\n", name);
		free(spec_path);
		free(drawing_path);
		free(like_path);
		return 2;
	}
	spec_t like = {0};
	if (!spec_read(&like, folder, like_name, error)) {
		fprintf(stderr, "%s: %s\n", like_name, error);
		goto fail;
	}
	char *like_drawing = join_path(folder, like_name, ".jpg");
	sheet_t like_sheet = {0}, target = {0};
	if (!like_drawing || !sheet_read(&like_sheet, like_drawing, error)) {
		fprintf(stderr, "%s: %s\n", like_name, error);
		free(like_drawing);
		goto fail;
	}
	free(like_drawing);
	if (!draft_store_drawing(drawing, drawing_path, like_sheet.width, like_sheet.height)) {
		fprintf(stderr, "%s: drawing must match the existing turnaround size and be readable\n", name);
		sheet_free(&like_sheet);
		goto fail;
	}
	if (!sheet_read(&target, drawing_path, error)) {
		fprintf(stderr, "%s: %s\n", name, error);
		unlink(drawing_path);
		sheet_free(&like_sheet);
		goto fail;
	}
	json_t *median = draft_sources_median(folder, &target, error);
	if (!median) {
		fprintf(stderr, "%s: %s\n", name, error[0] ? error : "no character medians available");
		unlink(drawing_path);
		sheet_free(&target);
		sheet_free(&like_sheet);
		goto fail;
	}
	json_t *root = draft_clone(like.json, error);
	json_t *new_head = draft_clone(json_get(median, "head"), error), *new_body = draft_clone(json_get(median, "body"), error);
	json_free(median);
	if (!root || !new_head || !new_body) {
		fprintf(stderr, "%s: %s\n", name, error[0] ? error : "could not create draft specification");
		json_free(root);
		json_free(new_head);
		json_free(new_body);
		unlink(drawing_path);
		sheet_free(&target);
		sheet_free(&like_sheet);
		goto fail;
	}
	draft_whole(new_head);
	draft_whole(new_body);
	json_replace((json_t *)json_get(root, "head"), new_head);
	json_replace((json_t *)json_get(root, "body"), new_body);
	draft_remove((json_t *)json_get(root, "head"), "crownY");
	draft_remove((json_t *)json_get(root, "head"), "hair");
	draft_remove((json_t *)json_get(root, "head"), "hatBrim");
	draft_remove((json_t *)json_get(json_get(root, "head"), "front"), "earHalf");
	json_t *landmarks = (json_t *)json_get(json_get(root, "head"), "landmarks");
	for (json_t *p = landmarks ? landmarks->first : NULL, *next = NULL; p; p = next) {
		next = p->next;
		bool known = false;
		for (int k = 0; k < SPEC_COUNT(LANDMARKS); k++)
			if (p->key && !strcmp(p->key, LANDMARKS[k]))
				known = true;
		if (!known)
			draft_remove(landmarks, p->key);
	}
	draft_remove((json_t *)json_get(root, "body"), "knot");
	draft_remove((json_t *)json_get(root, "body"), "tie");
	draft_remove((json_t *)json_get(root, "body"), "points");
	char encoded_name[300];
	snprintf(encoded_name, sizeof encoded_name, "\"%s\"", name);
	char height_text[64];
	snprintf(height_text, sizeof height_text, "%.17g", height);
	if (!draft_set(root, "name", encoded_name, error) || !draft_set(root, "order", "null", error) || !draft_set(root, "drawingSHA256", "null", error) ||
	    !draft_set(root, "measurements", "{}", error) || !draft_set((json_t *)json_get(root, "measurements"), "height", height_text, error) ||
	    !draft_set(root, "props", "[]", error) || !draft_set(root, "paint", "{}", error)) {
		fprintf(stderr, "%s: %s\n", name, error);
		json_free(root);
		unlink(drawing_path);
		sheet_free(&target);
		sheet_free(&like_sheet);
		goto fail;
	}
	size_t serialized_size = 0;
	char *serialized = spec_xml_write(root, &serialized_size);
	if (!serialized || !draft_write(spec_path, (const uint8_t *)serialized, serialized_size, 0644)) {
		fprintf(stderr, "%s: cannot safely write draft specification\n", name);
		free(serialized);
		json_free(root);
		unlink(drawing_path);
		sheet_free(&target);
		sheet_free(&like_sheet);
		goto fail;
	}
	free(serialized);
	json_free(root);
	sheet_free(&target);
	sheet_free(&like_sheet);
	spec_free(&like);
	if (draft_fill(folder, name))
		fprintf(stderr, "%s: draft created with unreadable points; inspect and correct it before accept\n", name);
	else
		printf("%s: created unchecked draft in %s\n", name, folder);
	char proof_parent[4096], proof_folder[4096];
	if (snprintf(proof_parent, sizeof proof_parent, "%s/proofs", folder) >= (int)sizeof proof_parent ||
	    snprintf(proof_folder, sizeof proof_folder, "%s/%s", proof_parent, name) >= (int)sizeof proof_folder) {
		free(spec_path);
		free(drawing_path);
		free(like_path);
		return 2;
	}
	if (mkdir(proof_parent, 0777) && errno != EEXIST) {
		fprintf(stderr, "cannot create %s\n", proof_parent);
		free(spec_path);
		free(drawing_path);
		free(like_path);
		return 2;
	}
	if (draft_proof(folder, name, proof_folder)) {
		free(spec_path);
		free(drawing_path);
		free(like_path);
		return 2;
	}
	printf("Proof: %s\n", proof_folder);
	free(spec_path);
	free(drawing_path);
	free(like_path);
	return 0;
fail:
	spec_free(&like);
	free(spec_path);
	free(drawing_path);
	free(like_path);
	return 2;
}

int main(int argc, char **argv) {
	const char *folder = NULL;
	int at = 1;
	if (argc < 5 || strcmp(argv[at], "--characters")) {
		fprintf(stderr, "usage: %s --characters DIR {new NAME DRAWING [--height H] [--like NAME]|proof NAME [--out DIR]|fill NAME|accept NAME}\n",
			argv[0]);
		return 1;
	}
	folder = argv[at + 1];
	at += 2;
	if (at + 1 >= argc || !draft_name(argv[at + 1])) {
		fprintf(stderr, "expected command and a valid character name\n");
		return 1;
	}
	const char *command = argv[at], *name = argv[at + 1];
	if (!strcmp(command, "new")) {
		if (at + 2 >= argc)
			return 1;
		double height = 1.8;
		bool height_set = false, like_set = false;
		char like[256];
		int option = at + 3;
		while (option < argc) {
			if (!strcmp(argv[option], "--height") && !height_set && option + 1 < argc) {
				char *end = NULL;
				height = strtod(argv[option + 1], &end);
				if (!end || *end || !isfinite(height) || height <= 0)
					return 1;
				height_set = true;
				option += 2;
			} else if (!strcmp(argv[option], "--like") && !like_set && option + 1 < argc) {
				if (!draft_name(argv[option + 1]) || strlen(argv[option + 1]) >= sizeof like)
					return 1;
				snprintf(like, sizeof like, "%s", argv[option + 1]);
				like_set = true;
				option += 2;
			} else {
				fprintf(stderr, "unknown or repeated new option: %s\n", argv[option]);
				return 1;
			}
		}
		if (!like_set && !draft_first_name(folder, like, sizeof like)) {
			fprintf(stderr, "no published character is available for --like\n");
			return 2;
		}
		return draft_new(folder, name, argv[at + 2], height, like);
	}
	if (!strcmp(command, "accept"))
		return at + 2 == argc ? draft_accept(folder, name) : 1;
	if (!strcmp(command, "fill"))
		return at + 2 == argc ? draft_fill(folder, name) : 1;
	if (!strcmp(command, "proof")) {
		const char *out = NULL;
		if (at + 2 < argc) {
			if (at + 3 >= argc || strcmp(argv[at + 2], "--out") || at + 4 != argc)
				return 1;
			out = argv[at + 3];
		}
		char parent[4096], path[4096];
		if (!out) {
			if (snprintf(parent, sizeof parent, "%s/proofs", folder) >= (int)sizeof parent ||
			    snprintf(path, sizeof path, "%s/%s", parent, name) >= (int)sizeof path)
				return 1;
			if (mkdir(parent, 0777) && errno != EEXIST)
				return 2;
			out = path;
		}
		return draft_proof(folder, name, out);
	}
	fprintf(stderr, "unknown command: %s\n", command);
	return 1;
}
