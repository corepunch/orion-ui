/* A command panel page that edits the cross-sections of a humanoid's XML file. The draft is the parsed document itself: every change is
   shown through the plugin's `xml` attribute, and only Save writes the file. */
#include "../../panel.h"
#include <orion/commctl/commctl.h>
#include <libxml/parser.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GAP 4
#define MARGIN 8
#define ROW 20
#define PATH_SIZE 2048

enum { PLACE, WIDTH, DEPTH, FORWARD, ROUND, HEIGHT, HEAD, FIELDS };
/* `steps` are slider steps to one unit of the file. Height and head belong to the whole figure, the rest to the chosen section. */
static const struct { const char *label, *key; int steps; float low, high, fallback; } fields[FIELDS] = {
	{"Position", NULL, 100, 0, 0, 0}, {"Width", "width", 10, 1, 80, 1}, {"Depth", "depth", 10, 1, 80, 1}, {"Forward", "z", 10, -20, 20, 0},
	{"Roundness", "round", 100, 0, 1, 1}, {"Height", "height", 10, 60, 250, 175}, {"Head size", "scale", 100, .4f, 2, 1},
};
static const struct { const char *label, *tag, *place; float high; } parts[] = {
	{"Torso", "torso", "y", 250}, {"Arm", "arm", "at", 2}, {"Hand", "hand", "at", 1}, {"Leg", "leg", "at", 2}, {"Foot", "foot", "y", 20},
};
#define PARTS ((int)(sizeof parts / sizeof *parts))

typedef struct {
	const scener_panel_host_t *host;
	window_t *part, *section, *label[FIELDS], *slider[FIELDS], *save, *revert, *status;
	xmlDocPtr doc;
	const void *document;      /* the scene and the model that the draft belongs to */
	int model;
	char path[PATH_SIZE];
	bool dirty;
} humanoid_page_t;

static xmlNodePtr find(xmlNodePtr n, const char *tag, int index) {
	for (n = n ? xmlFirstElementChild(n) : NULL; n; n = xmlNextElementSibling(n)) if (xmlStrEqual(n->name, BAD_CAST tag) && !index--) return n;
	return NULL;
}

static int chosen(window_t *box) { return (int)send_message(box, cbGetCurrentSelection, 0, NULL); }
static int part_of(const humanoid_page_t *p) { int i = chosen(p->part); return i >= 0 && i < PARTS ? i : 0; }

static xmlNodePtr section_at(const humanoid_page_t *p, int index) {
	return index < 0 || !p->doc ? NULL : find(find(xmlDocGetRootElement(p->doc), parts[part_of(p)].tag, 0), "section", index);
}

static xmlNodePtr field_node(const humanoid_page_t *p, int field) {
	xmlNodePtr root = p->doc ? xmlDocGetRootElement(p->doc) : NULL;
	return field == HEIGHT ? root : field == HEAD ? find(root, "head", 0) : section_at(p, chosen(p->section));
}

static const char *field_key(const humanoid_page_t *p, int field) { return field == PLACE ? parts[part_of(p)].place : fields[field].key; }

static float value_of(xmlNodePtr n, const char *key, float fallback) {
	char *text = n ? (char *)xmlGetProp(n, BAD_CAST key) : NULL;
	float value = text ? strtof(text, NULL) : fallback;
	xmlFree(text);
	return value;
}

static void show_text(window_t *win, const char *text) {
	snprintf(win->title, sizeof win->title, "%s", text);
	invalidate_window(win);
}

/* A section stays between its neighbours. A foot is written downwards. */
static slider_range_t field_range(const humanoid_page_t *p, int field) {
	const float steps = (float)fields[field].steps;
	float low = fields[field].low, high = fields[field].high;
	if (field == PLACE) {
		const char *key = parts[part_of(p)].place;
		const int i = chosen(p->section), up = strcmp(parts[part_of(p)].tag, "foot") ? 1 : -1;
		low = value_of(section_at(p, i - up), key, low - 1 / steps) + 1 / steps;
		high = value_of(section_at(p, i + up), key, parts[part_of(p)].high + 1 / steps) - 1 / steps;
	}
	return (slider_range_t){(int)lroundf(low * steps), (int)lroundf(high * steps)};
}

static void show_field(humanoid_page_t *p, int field) {
	const xmlNodePtr n = field_node(p, field);
	const float value = value_of(n, field_key(p, field), fields[field].fallback);
	char text[64];
	snprintf(text, sizeof text, n ? "%s  %g" : "%s", fields[field].label, value);
	show_text(p->label[field], text);
	slider_range_t range = field_range(p, field);
	send_message(p->slider[field], slSetRange, 0, &range);
	send_message(p->slider[field], slSetPos, 0, (void *)(intptr_t)lroundf(value * (float)fields[field].steps));
	invalidate_window(p->slider[field]);
}

static void show_fields(humanoid_page_t *p) { for (int i = 0; i < FIELDS; i++) show_field(p, i); }

static void show_sections(humanoid_page_t *p) {
	send_message(p->section, cbClear, 0, NULL);
	xmlNodePtr n;
	for (int i = 0; (n = section_at(p, i)); i++) {
		char text[64], *id = (char *)xmlGetProp(n, BAD_CAST "id");
		if (id) snprintf(text, sizeof text, "%s", id); else snprintf(text, sizeof text, "Section %d", i + 1);
		xmlFree(id);
		send_message(p->section, cbAddString, 0, text);
	}
	send_message(p->section, cbSetCurrentSelection, 0, NULL);
	invalidate_window(p->section);
	show_fields(p);
}

static const char *model_attribute(const humanoid_page_t *p, int model, const char *key) {
	const char *value = model < 0 ? NULL : p->host->attribute(p->host->context, model, key);
	return value ? value : "";
}

/* The selected humanoid, or else the first one. */
static int find_model(const humanoid_page_t *p) {
	const int selected = p->host->selected_model(p->host->context);
	if (!strcmp(model_attribute(p, selected, "plugin"), "humanoid")) return selected;
	for (int i = 0, n = p->host->model_count(p->host->context); i < n; i++) if (!strcmp(model_attribute(p, i, "plugin"), "humanoid")) return i;
	return -1;
}

static void model_path(const humanoid_page_t *p, int model, char path[PATH_SIZE]) {
	const char *src = model_attribute(p, model, "src"), *folder = model < 0 ? NULL : p->host->model_folder(p->host->context, model);
	const bool whole = src[0] == '/' || !folder || !folder[0];
	snprintf(path, PATH_SIZE, "%s%s%s", whole ? "" : folder, whole ? "" : "/", src);
}

static bool still_there(const humanoid_page_t *p) {
	char path[PATH_SIZE];
	if (p->model < 0 || p->document != p->host->document_token(p->host->context) || p->model >= p->host->model_count(p->host->context)) return false;
	model_path(p, p->model, path);
	return !strcmp(path, p->path) && !strcmp(model_attribute(p, p->model, "plugin"), "humanoid");
}

static void end_preview(humanoid_page_t *p) { p->host->preview_attributes(p->host->context, still_there(p) ? p->model : -1, NULL, NULL, 0); }

static void load(humanoid_page_t *p) {
	xmlFreeDoc(p->doc);
	p->dirty = false;
	p->model = find_model(p);
	p->document = p->host->document_token(p->host->context);
	model_path(p, p->model, p->path);
	p->doc = p->path[0] ? xmlReadFile(p->path, NULL, XML_PARSE_NONET | XML_PARSE_NOERROR | XML_PARSE_NOWARNING) : NULL;
	show_text(p->status, p->doc ? strrchr(p->path, '/') ? strrchr(p->path, '/') + 1 : p->path : p->model < 0 ? "The scene has no humanoid" : "The character file cannot be read");
	show_sections(p);
}

static void edit(humanoid_page_t *p, int field) {
	xmlNodePtr n = field_node(p, field);
	if (!n) return;
	char text[32];
	snprintf(text, sizeof text, "%g", (double)send_message(p->slider[field], slGetPos, 0, NULL) / fields[field].steps);
	xmlSetProp(n, BAD_CAST field_key(p, field), BAD_CAST text);
	p->dirty = true;
	snprintf(text, sizeof text, "%s  %g", fields[field].label, value_of(n, field_key(p, field), 0));
	show_text(p->label[field], text);
	if (!still_there(p)) return;
	xmlChar *xml = NULL;
	int size = 0;
	xmlDocDumpMemory(p->doc, &xml, &size);
	const char *key = "xml", *value = (const char *)xml;
	const bool good = xml && p->host->preview_attributes(p->host->context, p->model, &key, &value, 1);
	xmlFree(xml);
	show_text(p->status, good ? "Not saved" : "This shape cannot be built");
}

static void save(humanoid_page_t *p) {
	char draft[PATH_SIZE + 8];
	if (!p->doc || !p->dirty) return;
	snprintf(draft, sizeof draft, "%s.new", p->path);
	if (xmlSaveFile(draft, p->doc) < 0 || rename(draft, p->path)) { remove(draft); show_text(p->status, "The file could not be written"); return; }
	end_preview(p);
	if (still_there(p)) p->host->reload_model(p->host->context, p->model);
	p->dirty = false;
	show_text(p->status, "Saved");
	if (!still_there(p)) load(p);
}

static void command(humanoid_page_t *p, const window_t *control, int code) {
	if (code == cbSelectionChange) { if (control == p->part) show_sections(p); else if (control == p->section) show_fields(p); }
	else if (code == sliderValueChanged) { for (int i = 0; i < FIELDS; i++) if (control == p->slider[i]) edit(p, i); }
	else if (code == btnClicked && control == p->save) save(p);
	else if (code == btnClicked && control == p->revert) { end_preview(p); load(p); }
}

static window_t *add(window_t *win, const char *kind, const char *text) {
	return create_window(text, WINDOW_NOTITLE, MAKERECT(0, 0, 1, ROW), win, kind, 0, NULL);
}

static result_t page_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
	humanoid_page_t *p = win->userdata;
	switch (msg) {
		case evCreate:
			p = allocate_window_data(win, sizeof *p);
			if (!p) return false;
			p->host = lparam;
			window_set_layout(win, WINDOW_STACK_VERTICAL, GAP, R(MARGIN, MARGIN, MARGIN, MARGIN));
			for (int i = HEIGHT; i <= HEAD; i++) { p->label[i] = add(win, "Label", ""); p->slider[i] = add(win, "Slider", ""); }
			p->part = add(win, "ComboBox", "");
			p->section = add(win, "ComboBox", "");
			for (int i = PLACE; i < HEIGHT; i++) { p->label[i] = add(win, "Label", ""); p->slider[i] = add(win, "Slider", ""); }
			p->save = add(win, "Button", "Save");
			p->revert = add(win, "Button", "Revert");
			p->status = add(win, "Label", "");
			for (int i = 0; i < PARTS; i++) send_message(p->part, cbAddString, 0, (void *)parts[i].label);
			send_message(p->part, cbSetCurrentSelection, 0, NULL);
			load(p);
			return true;
		case evResize: case evArrange:
			if (msg == evArrange && lparam) win->frame = ((layout_arrange_t *)lparam)->rect;
			window_layout_sync(win);
			return true;
		case evPaint:
			fill_rect(get_sys_color(brControlBg), get_client_rect(win));
			return false;
		case evCommand:
			if (p) command(p, lparam, HIWORD(wparam));
			return true;
		case evDestroy:
			if (p) { end_preview(p); xmlFreeDoc(p->doc); }
			return true;
		default: return false;
	}
}

static window_t *page_create(window_t *tabs, const scener_panel_host_t *host) {
	return create_window("Humanoid", WINDOW_NOTITLE | WINDOW_FLEXSPACE | WINDOW_AUTO_LAYOUT, MAKERECT(0, 0, 1, 1), tabs, page_proc, 0, (void *)host);
}

static void page_changed(window_t *page, scener_panel_event_t event) {
	humanoid_page_t *p = page->userdata;
	if (event != SCENER_PANEL_SCENE || (still_there(p) && (p->dirty || find_model(p) == p->model))) return;
	if (!p->dirty) { load(p); return; }
	end_preview(p);
	show_text(p->status, "Save or revert the other character first");
}

SCENER_PANEL_API const scener_panel_t *scener_get_panel(void) {
	static scener_panel_t panel = {SCENER_PANEL_ABI, SCENER_PANEL_UI, "humanoid", "Humanoid", "scener-user", page_create, page_changed};
	return &panel;
}
