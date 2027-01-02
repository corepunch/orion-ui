#include <scener/schema.h>
#include <libxml/parser.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define FIELDS 64
#define QUIET (XML_PARSE_NONET | XML_PARSE_NOERROR | XML_PARSE_NOWARNING)

typedef struct { char *error; size_t capacity; } reader_t;

static bool fail(const reader_t *r, const xmlNode *n, const char *format, ...) {
	va_list args;
	va_start(args, format);
	const int used = snprintf(r->error, r->capacity, "line %ld: <%s> ", xmlGetLineNo(n), (const char *)n->name);
	if (used >= 0 && (size_t)used < r->capacity) vsnprintf(r->error + used, r->capacity - (size_t)used, format, args);
	va_end(args);
	return false;
}

static const char *name_of(const scener_field_t *f) { return f->of ? f->of->name : f->name; }

static const scener_field_t *find(const scener_schema_t *s, const xmlChar *name, bool element) {
	for (const scener_field_t *f = s->fields; !scener_field_ends(f); f++) if (!f->of == !element && xmlStrEqual(name, BAD_CAST name_of(f))) return f;
	return NULL;
}

static bool parse_numbers(const char *text, float *out, int count) {
	char *end;
	for (int i = 0; i < count; i++, text = end) { out[i] = strtof(text, &end); if (end == text || !isfinite(out[i])) return false; }
	return !text[strspn(text, " \t\r\n")];
}

static bool parse_color(const char *text, float *out) {
	char *end;
	if (strlen(text) != 7 || text[0] != '#' || strspn(text + 1, "0123456789abcdefABCDEF") != 6) return false;
	const unsigned long rgb = strtoul(text + 1, &end, 16);
	for (int i = 0; i < 3; i++) out[i] = powf((float)(rgb >> (16 - 8 * i) & 255) / 255, 2.2f);
	return true;
}

static bool read_value(const reader_t *r, const xmlNode *n, const scener_field_t *f, const char *text, void *at) {
	switch (f->kind) {
		case SCENER_FIELD_NUMBER: {
			float *value = at;
			if (!parse_numbers(text, value, 1)) return fail(r, n, "needs a number for %s", f->name);
			return f->low == f->high || (*value >= f->low && *value <= f->high) || fail(r, n, "takes a %s from %g to %g", f->name, f->low, f->high);
		}
		case SCENER_FIELD_POINT: return parse_numbers(text, at, 3) || fail(r, n, "needs three numbers for %s", f->name);
		case SCENER_FIELD_COLOR: return parse_color(text, at) || fail(r, n, "needs #rrggbb for %s", f->name);
		case SCENER_FIELD_TEXT: return (size_t)snprintf(at, f->size, "%s", text) < f->size || fail(r, n, "takes a %s of up to %zu bytes", f->name, f->size - 1);
		default: return false;
	}
}

static bool read_attributes(const reader_t *r, xmlNodePtr n, const scener_schema_t *s, char *out) {
	for (const xmlAttr *a = n->properties; a; a = a->next) if (!find(s, a->name, false)) return fail(r, n, "has no attribute %s", (const char *)a->name);
	for (const scener_field_t *f = s->fields; !scener_field_ends(f); f++) if (!f->of) {
		char *text = (char *)xmlGetProp(n, BAD_CAST f->name);
		if (!text && !f->optional) return fail(r, n, "needs %s", f->name);
		if (!text && f->kind == SCENER_FIELD_NUMBER) *(float *)(out + f->offset) = f->fallback;
		const bool good = !text || read_value(r, n, f, text, out + f->offset);
		xmlFree(text);
		if (!good) return false;
	}
	return true;
}

static bool in_order(const scener_field_t *f, const char *last, const char *next) {
	const bool falls = f->order[0] == '-';
	const scener_field_t *key = find(f->of, BAD_CAST (f->order + falls), false);
	if (!key) return false;
	const float a = *(const float *)(last + key->offset), b = *(const float *)(next + key->offset);
	return falls ? b < a : b > a;
}

static bool read_element(const reader_t *r, xmlNodePtr n, const scener_schema_t *s, char *out) {
	int seen[FIELDS] = {0};
	if (!read_attributes(r, n, s, out)) return false;
	for (xmlNodePtr c = xmlFirstElementChild(n); c; c = xmlNextElementSibling(c)) {
		const scener_field_t *f = find(s, c->name, true);
		if (!f) return fail(r, c, "does not belong in <%s>", s->name);
		int *count = &seen[f - s->fields];
		if (f->kind == SCENER_FIELD_CHILD) {
			if ((*count)++) return fail(r, c, "is there twice");
			if (!read_element(r, c, f->of, out + f->offset)) return false;
			continue;
		}
		if (((size_t)*count + 1) * f->of->size > f->size) return fail(r, c, "is one too many: <%s> takes %zu", s->name, f->size / f->of->size);
		char *item = out + f->offset + (size_t)*count * f->of->size;
		if (!read_element(r, c, f->of, item)) return false;
		if (*count && f->order && !in_order(f, item - f->of->size, item)) return fail(r, c, "is out of order: %s %s from one to the next", f->order + (f->order[0] == '-'), f->order[0] == '-' ? "falls" : "rises");
		*(int *)(out + f->count) = ++*count;
	}
	for (const scener_field_t *f = s->fields; !scener_field_ends(f); f++) {
		const int count = seen[f - s->fields];
		if (f->kind == SCENER_FIELD_CHILD && !f->optional && !count) return fail(r, n, "needs <%s>", f->of->name);
		if (f->kind == SCENER_FIELD_LIST && count < f->least) return fail(r, n, "needs %d <%s> or more", f->least, f->of->name);
	}
	return true;
}

static bool read_document(const scener_schema_t *schema, xmlDocPtr doc, const char *what, void *out, char *error, size_t capacity) {
	const reader_t r = {error, capacity};
	xmlNodePtr root = doc ? xmlDocGetRootElement(doc) : NULL;
	bool good = false;
	memset(out, 0, schema->size);
	if (!root) snprintf(error, capacity, "cannot read %s as XML", what);
	else if (!xmlStrEqual(root->name, BAD_CAST schema->name)) fail(&r, root, "should be <%s>", schema->name);
	else good = read_element(&r, root, schema, out);
	xmlFreeDoc(doc);
	return good;
}

bool scener_schema_read(const scener_schema_t *schema, const char *path, void *out, char *error, size_t capacity) {
	return read_document(schema, xmlReadFile(path, NULL, QUIET), path, out, error, capacity);
}

bool scener_schema_read_text(const scener_schema_t *schema, const char *xml, void *out, char *error, size_t capacity) {
	return read_document(schema, xmlReadMemory(xml, (int)strlen(xml), NULL, NULL, QUIET), "the draft", out, error, capacity);
}

static void describe_value(const scener_field_t *f, FILE *out) {
	static const char *const kinds[] = {"number", "three numbers", "`#rrggbb`", "text"};
	fprintf(out, "| `%s` | %s", f->name, kinds[f->kind]);
	if (f->low != f->high) fprintf(out, ", %g to %g", f->low, f->high);
	if (!f->optional) fprintf(out, " | required");
	else if (f->kind == SCENER_FIELD_NUMBER) fprintf(out, " | %g", f->fallback);
	else fprintf(out, " | none");
	fprintf(out, " | %s |\n", f->help);
}

static void describe(const scener_schema_t *s, const char *path, FILE *out) {
	char here[256];
	bool table = false;
	snprintf(here, sizeof here, "%s%s%s", path, *path ? " / " : "", s->name);
	fprintf(out, "\n## %s\n\n%s\n", here, s->help);
	for (const scener_field_t *f = s->fields; !scener_field_ends(f); f++) if (!f->of) {
		if (!table) fprintf(out, "\n| Attribute | Value | Default | |\n|---|---|---|---|\n");
		table = true;
		describe_value(f, out);
	}
	for (const scener_field_t *f = s->fields; !scener_field_ends(f); f++) if (f->kind == SCENER_FIELD_LIST)
		fprintf(out, "\nHolds %d to %zu `<%s>`. %s.\n", f->least, f->size / f->of->size, f->of->name, f->help);
	for (const scener_field_t *f = s->fields; !scener_field_ends(f); f++) if (f->of) describe(f->of, here, out);
}

void scener_schema_describe(const scener_schema_t *schema, FILE *out) { describe(schema, "", out); }
