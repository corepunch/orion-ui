#ifndef CHARACTER_JSON_WRITE_H
#define CHARACTER_JSON_WRITE_H

#include "json.h"

typedef struct {
	char *data;
	size_t size, capacity;
} character_json_buffer_t;

static bool character_json_append(character_json_buffer_t *buffer, const char *text, size_t size) {
	if (size > SIZE_MAX - buffer->size - 1) return false;
	size_t need = buffer->size + size + 1;
	if (need > buffer->capacity) {
		size_t capacity = buffer->capacity ? buffer->capacity : 1024;
		while (capacity < need) {
			if (capacity > SIZE_MAX / 2) { capacity = need; break; }
			capacity *= 2;
		}
		char *data = realloc(buffer->data, capacity);
		if (!data) return false;
		buffer->data = data;
		buffer->capacity = capacity;
	}
	memcpy(buffer->data + buffer->size, text, size);
	buffer->size += size;
	buffer->data[buffer->size] = 0;
	return true;
}

static bool character_json_write_value(const json_t *value, character_json_buffer_t *buffer) {
	char text[64];
	if (!value) return character_json_append(buffer, "null", 4);
	switch (value->kind) {
	case JSON_NULL: return character_json_append(buffer, "null", 4);
	case JSON_BOOL: return character_json_append(buffer, value->number ? "true" : "false", value->number ? 4 : 5);
	case JSON_NUMBER: {
		int size = snprintf(text, sizeof text, "%.17g", value->number);
		return size > 0 && character_json_append(buffer, text, (size_t)size);
	}
	case JSON_STRING:
		if (!character_json_append(buffer, "\"", 1)) return false;
		for (const unsigned char *at = (const unsigned char *)value->string; *at; at++) {
			if (*at == '"' || *at == '\\') {
				char escaped[2] = {'\\', (char)*at};
				if (!character_json_append(buffer, escaped, sizeof escaped)) return false;
			} else if (*at < 0x20) {
				int size = snprintf(text, sizeof text, "\\u%04x", *at);
				if (size < 0 || !character_json_append(buffer, text, (size_t)size)) return false;
			} else if (!character_json_append(buffer, (const char *)at, 1)) return false;
		}
		return character_json_append(buffer, "\"", 1);
	case JSON_ARRAY:
	case JSON_OBJECT: {
		bool object = value->kind == JSON_OBJECT;
		char open = object ? '{' : '[', close = object ? '}' : ']';
		if (!character_json_append(buffer, &open, 1)) return false;
		int index = 0;
		for (const json_t *child = value->first; child; child = child->next, index++) {
			if (index && !character_json_append(buffer, ",", 1)) return false;
			if (object) {
				json_t key = {.kind = JSON_STRING, .string = child->key};
				if (!character_json_write_value(&key, buffer) || !character_json_append(buffer, ":", 1)) return false;
			}
			if (!character_json_write_value(child, buffer)) return false;
		}
		return character_json_append(buffer, &close, 1);
	}
	}
	return false;
}

static char *character_json_write(const json_t *value, size_t *size) {
	character_json_buffer_t buffer = {0};
	if (!character_json_write_value(value, &buffer)) { free(buffer.data); return NULL; }
	if (size) *size = buffer.size;
	return buffer.data ? buffer.data : strdup("");
}

#endif
