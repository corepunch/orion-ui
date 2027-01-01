#ifndef CHARACTER_JSON_H
#define CHARACTER_JSON_H
/* A strict JSON reader for specifications. Objects keep the order of the file. A repeated key keeps the place of its
 * first occurrence and the value of its last, as a Python dict does. */
#include "character.h"

enum {
	JSON_MAX_DEPTH = 64, JSON_HEX_DIGITS = 4, JSON_ESCAPE_BYTES = 6, JSON_PAIR_BYTES = 12, JSON_CONTROL_LIMIT = 0x20,
	UTF16_HIGH_FIRST = 0xD800, UTF16_HIGH_LAST = 0xDBFF, UTF16_LOW_FIRST = 0xDC00, UTF16_LOW_LAST = 0xDFFF,
	UTF16_SUPPLEMENT = 0x10000, UTF16_SHIFT = 10
};

typedef struct {
	const char *start, *at, *end;
	int depth;
	bool failed;
	char *error;
} json_reader_t;

/* Sets the first failure only, so the message names the place where the text went wrong. */
static void *json_error(json_reader_t *r, const char *what) {
	if (!r->failed) snprintf(r->error, CHARACTER_ERROR, "invalid JSON at byte %ld: %s", (long)(r->at - r->start), what);
	r->failed = true;
	return NULL;
}

static json_t *json_new(json_reader_t *r, json_kind_t kind) {
	json_t *value = calloc(1, sizeof *value);
	if (!value) return json_error(r, "out of memory");
	value->kind = kind;
	return value;
}

static bool json_space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
static bool json_digit(char c) { return c >= '0' && c <= '9'; }

static void json_skip(json_reader_t *r) {
	while (r->at < r->end && json_space(*r->at)) r->at++;
}

static bool json_digits(json_reader_t *r, const char **p) {
	const char *start = *p;
	while (*p < r->end && json_digit(**p)) (*p)++;
	return *p > start;
}

static json_t *json_number(json_reader_t *r) {
	const char *p = r->at;
	bool integer = true;
	if (p < r->end && *p == '-') p++;
	if (p < r->end && *p == '0') p++;
	else if (!json_digits(r, &p)) return json_error(r, "digit expected in a number");
	if (p < r->end && *p == '.') {
		integer = false;
		p++;
		if (!json_digits(r, &p)) return json_error(r, "digit expected after the point");
	}
	if (p < r->end && (*p == 'e' || *p == 'E')) {
		integer = false;
		p++;
		if (p < r->end && (*p == '+' || *p == '-')) p++;
		if (!json_digits(r, &p)) return json_error(r, "digit expected in the exponent");
	}
	size_t length = (size_t)(p - r->at);
	char *text = malloc(length + 1);
	if (!text) return json_error(r, "out of memory");
	memcpy(text, r->at, length);
	text[length] = 0;
	json_t *value = json_new(r, JSON_NUMBER);
	if (value) {
		value->number = strtod(text, NULL);
		value->integer = integer;
		r->at = p;
	}
	free(text);
	return value;
}

static json_t *json_literal(json_reader_t *r, const char *word, json_kind_t kind, double number) {
	size_t length = strlen(word);
	if ((size_t)(r->end - r->at) < length || memcmp(r->at, word, length)) return json_error(r, "bad literal");
	json_t *value = json_new(r, kind);
	if (value) {
		value->number = number;
		r->at += length;
	}
	return value;
}

/* Four hex digits at `p`, which the caller has checked lie inside the string. */
static bool json_hex4(const char *p, unsigned *out) {
	unsigned value = 0;
	for (int i = 0; i < JSON_HEX_DIGITS; i++) {
		char c = p[i];
		unsigned digit;
		if (c >= '0' && c <= '9') digit = (unsigned)(c - '0');
		else if (c >= 'a' && c <= 'f') digit = (unsigned)(c - 'a' + 10);
		else if (c >= 'A' && c <= 'F') digit = (unsigned)(c - 'A' + 10);
		else return false;
		value = value * 16 + digit;
	}
	*out = value;
	return true;
}

/* The UTF-8 of one code point. A lone surrogate gets its three bytes, as Python's json keeps it. */
static char *json_utf8(char *w, unsigned cp) {
	if (cp < 0x80) {
		*w++ = (char)cp;
	} else if (cp < 0x800) {
		*w++ = (char)(0xC0 | cp >> 6);
		*w++ = (char)(0x80 | (cp & 0x3F));
	} else if (cp < UTF16_SUPPLEMENT) {
		*w++ = (char)(0xE0 | cp >> 12);
		*w++ = (char)(0x80 | (cp >> 6 & 0x3F));
		*w++ = (char)(0x80 | (cp & 0x3F));
	} else {
		*w++ = (char)(0xF0 | cp >> 18);
		*w++ = (char)(0x80 | (cp >> 12 & 0x3F));
		*w++ = (char)(0x80 | (cp >> 6 & 0x3F));
		*w++ = (char)(0x80 | (cp & 0x3F));
	}
	return w;
}

/* A string starting at the quote under the reader. The closing quote is found first, so the buffer is no longer
 * than the text it holds. */
static char *json_string(json_reader_t *r) {
	const char *p = r->at + 1, *q = p;
	while (q < r->end && *q != '"') {
		if ((unsigned char)*q < JSON_CONTROL_LIMIT) return json_error(r, "control character in a string");
		q += *q == '\\' ? 2 : 1;
	}
	if (q >= r->end) return json_error(r, "unterminated string");
	char *out = malloc((size_t)(q - p) + 1);
	if (!out) return json_error(r, "out of memory");
	char *w = out;
	for (const char *s = p; s < q;) {
		if (*s != '\\') {
			*w++ = *s++;
			continue;
		}
		switch (s[1]) {
		case '"': case '\\': case '/': *w++ = s[1]; s += 2; break;
		case 'b': *w++ = '\b'; s += 2; break;
		case 'f': *w++ = '\f'; s += 2; break;
		case 'n': *w++ = '\n'; s += 2; break;
		case 'r': *w++ = '\r'; s += 2; break;
		case 't': *w++ = '\t'; s += 2; break;
		case 'u': {
			unsigned cp, low;
			if (q - s < JSON_ESCAPE_BYTES || !json_hex4(s + 2, &cp)) {
				free(out);
				return json_error(r, "bad \\u escape");
			}
			size_t used = JSON_ESCAPE_BYTES;
			if (cp >= UTF16_HIGH_FIRST && cp <= UTF16_HIGH_LAST && q - s >= JSON_PAIR_BYTES && s[6] == '\\' && s[7] == 'u' &&
			    json_hex4(s + 8, &low) && low >= UTF16_LOW_FIRST && low <= UTF16_LOW_LAST) {
				cp = UTF16_SUPPLEMENT + ((cp - UTF16_HIGH_FIRST) << UTF16_SHIFT) + (low - UTF16_LOW_FIRST);
				used = JSON_PAIR_BYTES;
			}
			w = json_utf8(w, cp);
			s += used;
			break;
		}
		default:
			free(out);
			return json_error(r, "bad escape in a string");
		}
	}
	*w = 0;
	r->at = q + 1;
	return out;
}

/* A key and its colon. */
static char *json_key(json_reader_t *r) {
	json_skip(r);
	if (r->at == r->end || *r->at != '"') return json_error(r, "key expected");
	char *key = json_string(r);
	if (!key) return NULL;
	json_skip(r);
	if (r->at == r->end || *r->at != ':') {
		free(key);
		return json_error(r, "':' expected");
	}
	r->at++;
	return key;
}

static json_t *json_container(json_reader_t *r, json_kind_t kind);
static void json_replace(json_t *old, json_t *child);

static json_t *json_value(json_reader_t *r) {
	json_skip(r);
	if (r->at == r->end) return json_error(r, "value expected");
	char c = *r->at;
	switch (c) {
	case '{': return json_container(r, JSON_OBJECT);
	case '[': return json_container(r, JSON_ARRAY);
	case '"': {
		json_t *value = json_new(r, JSON_STRING);
		if (!value) return NULL;
		value->string = json_string(r);
		if (!value->string) {
			free(value);
			return NULL;
		}
		return value;
	}
	case 't': return json_literal(r, "true", JSON_BOOL, 1);
	case 'f': return json_literal(r, "false", JSON_BOOL, 0);
	case 'n': return json_literal(r, "null", JSON_NULL, 0);
	default:
		if (c == '-' || json_digit(c)) return json_number(r);
		return json_error(r, "unexpected character");
	}
}

/* Parses an array or an object. A repeated key replaces the value in place. */
static json_t *json_container(json_reader_t *r, json_kind_t kind) {
	const char close = kind == JSON_OBJECT ? '}' : ']';
	json_t *value, *last = NULL;
	if (r->depth == JSON_MAX_DEPTH) return json_error(r, "nested too deeply");
	value = json_new(r, kind);
	if (!value) return NULL;
	r->depth++;
	r->at++;
	json_skip(r);
	if (r->at < r->end && *r->at == close) {
		r->at++;
		r->depth--;
		return value;
	}
	for (;;) {
		char *key = kind == JSON_OBJECT ? json_key(r) : NULL;
		json_t *child, *old = NULL;
		if (kind == JSON_OBJECT && !key) goto fail;
		child = json_value(r);
		if (!child) {
			free(key);
			goto fail;
		}
		if (kind == JSON_OBJECT)
			for (json_t *c = value->first; c && !old; c = c->next)
				if (!strcmp(c->key, key)) old = c;
		if (old) {
			json_replace(old, child);
			free(key);
		} else {
			child->key = key;
			if (last) last->next = child;
			else value->first = child;
			last = child;
			value->count++;
		}
		json_skip(r);
		if (r->at == r->end) {
			json_error(r, "container not closed");
			goto fail;
		}
		if (*r->at == close) {
			r->at++;
			break;
		}
		if (*r->at != ',') {
			json_error(r, "',' or closing bracket expected");
			goto fail;
		}
		r->at++;
	}
	r->depth--;
	return value;
fail:
	json_free(value);
	return NULL;
}

static json_t *json_parse(const char *text, size_t length, char error[CHARACTER_ERROR]) {
	json_reader_t r = {.start = text, .at = text, .end = text + length, .depth = 0, .failed = false, .error = error};
	json_t *root;
	error[0] = 0;
	root = json_value(&r);
	if (root) {
		json_skip(&r);
		if (r.at != r.end) {
			json_error(&r, "text after the value");
			json_free(root);
			root = NULL;
		}
	}
	return root;
}

/* Frees the children and the string of `value`, and leaves the node itself in place. */
static void json_clear(json_t *value) {
	json_t *child = value->first;
	while (child) {
		json_t *next = child->next;
		json_free(child);
		child = next;
	}
	free(value->string);
	value->first = NULL;
	value->string = NULL;
	value->count = 0;
}

static void json_free(json_t *value) {
	if (!value) return;
	json_clear(value);
	free(value->key);
	free(value);
}

/* Puts the value of `child` into `old`, which keeps its key and its place in the object. */
static void json_replace(json_t *old, json_t *child) {
	char *key = old->key;
	json_t *next = old->next;
	json_clear(old);
	*old = *child;
	old->key = key;
	old->next = next;
	free(child);
}

static const json_t *json_get(const json_t *object, const char *key) {
	if (!object || object->kind != JSON_OBJECT) return NULL;
	for (const json_t *c = object->first; c; c = c->next)
		if (!strcmp(c->key, key)) return c;
	return NULL;
}

static const json_t *json_at(const json_t *array, int index) {
	if (!array || array->kind != JSON_ARRAY || index < 0) return NULL;
	const json_t *c = array->first;
	for (int i = 0; c && i < index; i++) c = c->next;
	return c;
}

#endif
