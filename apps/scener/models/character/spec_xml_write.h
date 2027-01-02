#ifndef CHARACTER_SPEC_XML_WRITE_H
#define CHARACTER_SPEC_XML_WRITE_H
#include "spec_xml.h"

static bool spec_xml_put(xmlNodePtr node, const json_t *value) {
	if (value->kind == JSON_OBJECT) {
		for (const json_t *c = value->first; c; c = c->next) {
			if (!c->key || xmlValidateNCName(BAD_CAST c->key, 0)) return false;
			xmlNodePtr child = xmlNewChild(node, NULL, BAD_CAST c->key, NULL);
			if (!child || !spec_xml_put(child, c)) return false;
		}
		return true;
	}
	bool vector = value->kind == JSON_ARRAY && value->first;
	for (const json_t *c = value->first; vector && c; c = c->next) vector = c->kind == JSON_NUMBER;
	static const char *const types[] = {"null", "bool", "number", "string", "array"};
	if (!xmlNewProp(node, BAD_CAST "type", BAD_CAST (vector ? "vector" : types[value->kind]))) return false;
	if (value->kind == JSON_ARRAY && !vector) {
		for (const json_t *c = value->first; c; c = c->next) {
			xmlNodePtr child = xmlNewChild(node, NULL, BAD_CAST "item", NULL);
			if (!child || !spec_xml_put(child, c)) return false;
		}
	} else if (vector || value->kind == JSON_NUMBER) {
		for (const json_t *c = vector ? value->first : value; c; c = vector ? c->next : NULL) {
			char buf[64];
			if (!isfinite(c->number)) return false;
			snprintf(buf, sizeof buf, "%.17g", c->number);
			if (!c->integer && !strpbrk(buf, ".eE")) strcat(buf, ".0");
			if (vector && c != value->first) xmlNodeAddContent(node, BAD_CAST " ");
			xmlNodeAddContent(node, BAD_CAST buf);
		}
	} else if (value->kind == JSON_STRING) xmlNodeAddContent(node, BAD_CAST value->string);
	else if (value->kind == JSON_BOOL) xmlNodeAddContent(node, BAD_CAST (value->number ? "true" : "false"));
	return true;
}

static char *spec_xml_write(const json_t *root, size_t *size) {
	xmlDocPtr doc = xmlNewDoc(BAD_CAST "1.0");
	if (!doc) return NULL;
	xmlNodePtr node = xmlNewNode(NULL, BAD_CAST "character");
	xmlChar *bytes = NULL;
	int length = 0;
	if (node) {
		xmlDocSetRootElement(doc, node);
		if (root && root->kind == JSON_OBJECT && spec_xml_put(node, root))
			xmlDocDumpFormatMemoryEnc(doc, &bytes, &length, "UTF-8", 1);
	}
	char *out = bytes ? spec_xml_copy(bytes) : NULL;
	xmlFree(bytes);
	xmlFreeDoc(doc);
	*size = out ? (size_t)length : 0;
	return out;
}
#endif
