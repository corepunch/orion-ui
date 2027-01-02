#ifndef CHARACTER_SPEC_XML_H
#define CHARACTER_SPEC_XML_H
#include "json.h"
#include <libxml/parser.h>
#include <limits.h>

/* Reuse the ordered value tree used by the fitting and editing code. */
static char *spec_xml_copy(const xmlChar *text) {
	size_t size = strlen((const char *)text) + 1;
	char *copy = malloc(size);
	if (copy) memcpy(copy, text, size);
	return copy;
}

static json_t *spec_xml_value(xmlNodePtr node, int depth, char error[CHARACTER_ERROR]) {
	if (depth > JSON_MAX_DEPTH || node->ns || node->nsDef) return NULL;
	xmlAttrPtr attr = node->properties;
	if (attr && (attr->next || attr->ns || !xmlStrEqual(attr->name, BAD_CAST "type"))) return NULL;
	xmlChar *type = xmlGetProp(node, BAD_CAST "type"), *text = NULL;
	json_t *v = calloc(1, sizeof *v);
	if (!v) goto fail;
	json_t **tail = &v->first;
	if (!type || xmlStrEqual(type, BAD_CAST "array")) {
		v->kind = type ? JSON_ARRAY : JSON_OBJECT;
		for (xmlNodePtr child = node->children; child; child = child->next) {
			if (child->type == XML_COMMENT_NODE || xmlIsBlankNode(child)) continue;
			if (child->type != XML_ELEMENT_NODE) goto fail;
			if (type ? !xmlStrEqual(child->name, BAD_CAST "item") : json_get(v, (const char *)child->name) != NULL) goto fail;
			*tail = spec_xml_value(child, depth + 1, error);
			if (!*tail || (!type && !((*tail)->key = spec_xml_copy(child->name)))) goto fail;
			tail = &(*tail)->next;
			v->count++;
		}
	} else {
		for (xmlNodePtr child = node->children; child; child = child->next)
			if (child->type != XML_TEXT_NODE && child->type != XML_COMMENT_NODE && child->type != XML_CDATA_SECTION_NODE) goto fail;
		text = xmlNodeGetContent(node);
		if (!text) goto fail;
		if (xmlStrEqual(type, BAD_CAST "string")) {
			v->kind = JSON_STRING;
			if (!(v->string = spec_xml_copy(text))) goto fail;
		} else if (xmlStrEqual(type, BAD_CAST "vector")) {
			v->kind = JSON_ARRAY;
			const char *p = (const char *)text;
			while (*p) {
				p += strspn(p, " \n\t\r");
				size_t n = strcspn(p, " \n\t\r");
				if (!n) break;
				*tail = json_parse(p, n, error);
				if (!*tail || (*tail)->kind != JSON_NUMBER) goto fail;
				tail = &(*tail)->next;
				v->count++;
				p += n;
			}
			if (!v->count) goto fail;
		} else if (xmlStrEqual(type, BAD_CAST "null") && !*text) {
			v->kind = JSON_NULL;
		} else {
			json_free(v);
			v = json_parse((char *)text, xmlStrlen(text), error);
			if (!v || !((v->kind == JSON_NUMBER && xmlStrEqual(type, BAD_CAST "number")) ||
			            (v->kind == JSON_BOOL && xmlStrEqual(type, BAD_CAST "bool")))) goto fail;
		}
	}
	xmlFree(type);
	xmlFree(text);
	return v;
fail:
	xmlFree(type);
	xmlFree(text);
	json_free(v);
	return NULL;
}

static json_t *spec_xml_parse(const char *text, size_t size, char error[CHARACTER_ERROR]) {
	error[0] = 0;
	xmlDocPtr doc = size && size <= INT_MAX ? xmlReadMemory(text, (int)size, NULL, "UTF-8",
		XML_PARSE_NONET | XML_PARSE_NOERROR | XML_PARSE_NOWARNING) : NULL;
	xmlNodePtr root = doc ? xmlDocGetRootElement(doc) : NULL;
	json_t *value = NULL;
	if (root && !doc->intSubset && !doc->extSubset && !root->properties && xmlStrEqual(root->name, BAD_CAST "character"))
		value = spec_xml_value(root, 0, error);
	xmlFreeDoc(doc);
	if (!value) snprintf(error, CHARACTER_ERROR, "Invalid character XML. Check the root, field names and value types.");
	return value;
}
#endif
