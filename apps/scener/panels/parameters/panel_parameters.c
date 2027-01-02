/* A command panel page for every model whose plugin has a schema. It edits the XML file that the model's `src` names: the parts of the
   figure, the elements of their lists, and a slider for each number that has limits. The draft is the parsed document itself. Changes
   show through the `xml` attribute, and only Save writes the file. */
#include <scener/panel.h>
#include <scener/schema.h>
#include <orion/commctl/commctl.h>
#include <libxml/parser.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GAP 4
#define MARGIN 8
#define ROW 20
#define ROWS 24
#define PATH_SIZE 2048
#define STEP .1f

typedef struct {
	window_t *label, *slider;
	const scener_field_t *field; /* NULL: not in use */
	xmlNodePtr node;
	float low, high;
} row_t;

typedef struct {
	const scener_panel_host_t *host;
	window_t *part, *item, *save, *revert, *status;
	row_t row[ROWS];
	const scener_schema_t *schema;
	xmlDocPtr doc;
	const void *document;      /* the scene and the model that the draft belongs to */
	int model;
	char path[PATH_SIZE];
	bool dirty;
} page_t;

static int chosen(window_t *box) { return (int)send_message(box, cbGetCurrentSelection, 0, NULL); }

static void show_text(window_t *win, const char *text) {
	snprintf(win->title, sizeof win->title, "%s", text);
	invalidate_window(win);
}

static const scener_field_t *nth_field(const scener_schema_t *s, scener_field_kind_t kind, int index) {
	for (const scener_field_t *f = s ? s->fields : NULL; f && !scener_field_ends(f); f++) if (f->kind == kind && !index--) return f;
	return NULL;
}

static xmlNodePtr nth_child(xmlNodePtr n, const char *name, int index) {
	for (n = n ? xmlFirstElementChild(n) : NULL; n && index >= 0; n = xmlNextElementSibling(n)) if (xmlStrEqual(n->name, BAD_CAST name) && !index--) return n;
	return NULL;
}

static float value_of(xmlNodePtr n, const char *key, float fallback) {
	char *text = n ? (char *)xmlGetProp(n, BAD_CAST key) : NULL;
	const float value = text ? strtof(text, NULL) : fallback;
	xmlFree(text);
	return value;
}

static float step_of(const scener_field_t *f) { return f->step > 0 ? f->step : STEP; }

static void show_value(const row_t *r) {
	char text[96];
	snprintf(text, sizeof text, "%s  %g", r->field->name, value_of(r->node, r->field->name, r->field->fallback));
	show_text(r->label, text);
}

/* One row for each number of an element. An ordered one stays between its neighbours in the list. */
static int show_numbers(page_t *p, int row, const scener_schema_t *schema, xmlNodePtr node, const scener_field_t *list, xmlNodePtr before, xmlNodePtr after) {
	const scener_field_t *f;
	for (int i = 0; node && row < ROWS && (f = nth_field(schema, SCENER_FIELD_NUMBER, i)); i++) {
		if (f->low == f->high) continue;
		row_t *r = &p->row[row++];
		const float step = step_of(f);
		*r = (row_t){r->label, r->slider, f, node, f->low, f->high};
		if (list && list->order && !strcmp(f->name, list->order + (list->order[0] == '-'))) {
			const bool falls = list->order[0] == '-';
			r->low = value_of(falls ? after : before, f->name, f->low - step) + step;
			r->high = value_of(falls ? before : after, f->name, f->high + step) - step;
		}
		const slider_range_t range = {(int)lroundf(r->low / step), (int)lroundf(r->high / step)};
		send_message(r->slider, slSetRange, 0, (void *)&range);
		send_message(r->slider, slSetPos, 0, (void *)(intptr_t)lroundf(value_of(node, f->name, f->fallback) / step));
		show_value(r);
	}
	return row;
}

static void show_rows(page_t *p) {
	xmlNodePtr root = p->doc ? xmlDocGetRootElement(p->doc) : NULL;
	const scener_field_t *part = nth_field(p->schema, SCENER_FIELD_CHILD, chosen(p->part)), *list = part ? nth_field(part->of, SCENER_FIELD_LIST, 0) : NULL;
	xmlNodePtr at = part ? nth_child(root, part->of->name, 0) : NULL;
	const int item = chosen(p->item);
	int rows = 0;
	if (list) rows = show_numbers(p, rows, list->of, nth_child(at, list->of->name, item), list, nth_child(at, list->of->name, item - 1), nth_child(at, list->of->name, item + 1));
	if (part) rows = show_numbers(p, rows, part->of, at, NULL, NULL, NULL);
	rows = show_numbers(p, rows, p->schema, root, NULL, NULL, NULL);
	for (int i = 0; i < ROWS; i++) {
		if (i >= rows) p->row[i].field = NULL;
		show_window(p->row[i].label, i < rows);
		show_window(p->row[i].slider, i < rows);
	}
	window_layout_sync(p->status->parent);
	invalidate_window(p->status->parent);
}

static void fill(window_t *box) { send_message(box, cbSetCurrentSelection, 0, NULL); invalidate_window(box); }

static void show_part(page_t *p) {
	const scener_field_t *part = nth_field(p->schema, SCENER_FIELD_CHILD, chosen(p->part)), *list = part ? nth_field(part->of, SCENER_FIELD_LIST, 0) : NULL;
	xmlNodePtr at = part && p->doc ? nth_child(xmlDocGetRootElement(p->doc), part->of->name, 0) : NULL, n;
	send_message(p->item, cbClear, 0, NULL);
	for (int i = 0; list && (n = nth_child(at, list->of->name, i)); i++) {
		char text[64], *id = (char *)xmlGetProp(n, BAD_CAST "id");
		if (id) snprintf(text, sizeof text, "%s", id); else snprintf(text, sizeof text, "%s %d", list->of->name, i + 1);
		xmlFree(id);
		send_message(p->item, cbAddString, 0, text);
	}
	fill(p->item);
	show_window(p->item, list != NULL);
	show_rows(p);
}

static const char *model_attribute(const page_t *p, int model, const char *key) {
	const char *value = model < 0 ? NULL : p->host->attribute(p->host->context, model, key);
	return value ? value : "";
}

static const scener_schema_t *model_schema(const page_t *p, int model) { return model < 0 ? NULL : p->host->model_schema(p->host->context, model); }

/* The selected model, or else the first one with a schema. */
static int find_model(const page_t *p) {
	const int selected = p->host->selected_model(p->host->context);
	if (model_schema(p, selected)) return selected;
	for (int i = 0, n = p->host->model_count(p->host->context); i < n; i++) if (model_schema(p, i)) return i;
	return -1;
}

static void model_path(const page_t *p, int model, char path[PATH_SIZE]) {
	const char *src = model_attribute(p, model, "src"), *folder = model < 0 ? NULL : p->host->model_folder(p->host->context, model);
	const bool whole = src[0] == '/' || !folder || !folder[0];
	snprintf(path, PATH_SIZE, "%s%s%s", whole ? "" : folder, whole ? "" : "/", src);
}

static bool still_there(const page_t *p) {
	char path[PATH_SIZE];
	if (p->model < 0 || p->document != p->host->document_token(p->host->context) || p->model >= p->host->model_count(p->host->context)) return false;
	model_path(p, p->model, path);
	return !strcmp(path, p->path) && model_schema(p, p->model) == p->schema;
}

static void end_preview(page_t *p) { p->host->preview_attributes(p->host->context, still_there(p) ? p->model : -1, NULL, NULL, 0); }

static const char *load_status(const page_t *p) {
	const char *slash = strrchr(p->path, '/');
	return p->doc ? slash ? slash + 1 : p->path : p->model < 0 ? "No model in this scene has parameters" : "The model's file cannot be read";
}

static void load(page_t *p) {
	const scener_field_t *f;
	xmlFreeDoc(p->doc);
	p->dirty = false;
	p->model = find_model(p);
	p->schema = model_schema(p, p->model);
	p->document = p->host->document_token(p->host->context);
	model_path(p, p->model, p->path);
	p->doc = p->path[0] ? xmlReadFile(p->path, NULL, XML_PARSE_NONET | XML_PARSE_NOERROR | XML_PARSE_NOWARNING) : NULL;
	show_text(p->status, load_status(p));
	send_message(p->part, cbClear, 0, NULL);
	for (int i = 0; (f = nth_field(p->schema, SCENER_FIELD_CHILD, i)); i++) send_message(p->part, cbAddString, 0, (void *)f->of->name);
	fill(p->part);
	show_part(p);
}

static void edit(page_t *p, const row_t *r) {
	char text[32];
	const float value = (float)send_message(r->slider, slGetPos, 0, NULL) * step_of(r->field);
	snprintf(text, sizeof text, "%.5g", value);
	xmlSetProp(r->node, BAD_CAST r->field->name, BAD_CAST text);
	p->dirty = true;
	show_value(r);
	if (!still_there(p)) return;
	xmlChar *xml = NULL;
	int size = 0;
	xmlDocDumpMemory(p->doc, &xml, &size);
	const char *key = "xml", *draft = (const char *)xml;
	const bool good = xml && p->host->preview_attributes(p->host->context, p->model, &key, &draft, 1);
	xmlFree(xml);
	show_text(p->status, good ? "Not saved" : "This shape cannot be built");
}

static void save(page_t *p) {
	char draft[PATH_SIZE + 8];
	if (!p->doc || !p->dirty) return;
	snprintf(draft, sizeof draft, "%s.new", p->path);
	if (xmlSaveFile(draft, p->doc) < 0 || rename(draft, p->path)) { remove(draft); show_text(p->status, "The file could not be written"); return; }
	end_preview(p);
	p->dirty = false;
	if (!still_there(p)) { load(p); return; }
	p->host->reload_model(p->host->context, p->model);
	show_text(p->status, "Saved");
}

static void command(page_t *p, const window_t *control, int code) {
	if (code == cbSelectionChange) { if (control == p->part) show_part(p); else if (control == p->item) show_rows(p); }
	else if (code == sliderValueChanged) { for (int i = 0; i < ROWS; i++) if (control == p->row[i].slider && p->row[i].field) edit(p, &p->row[i]); }
	else if (code == btnClicked && control == p->save) save(p);
	else if (code == btnClicked && control == p->revert) { end_preview(p); load(p); }
}

static window_t *add(window_t *win, const char *kind, const char *text) {
	return create_window(text, WINDOW_NOTITLE, MAKERECT(0, 0, 1, ROW), win, kind, 0, NULL);
}

static result_t page_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
	page_t *p = win->userdata;
	switch (msg) {
		case evCreate:
			p = allocate_window_data(win, sizeof *p);
			if (!p) return false;
			p->host = lparam;
			window_set_layout(win, WINDOW_STACK_VERTICAL, GAP, R(MARGIN, MARGIN, MARGIN, MARGIN));
			p->part = add(win, "ComboBox", "");
			p->item = add(win, "ComboBox", "");
			for (int i = 0; i < ROWS; i++) { p->row[i].label = add(win, "Label", ""); p->row[i].slider = add(win, "Slider", ""); }
			p->save = add(win, "Button", "Save");
			p->revert = add(win, "Button", "Revert");
			p->status = add(win, "Label", "");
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
	return create_window("Parameters", WINDOW_NOTITLE | WINDOW_FLEXSPACE | WINDOW_AUTO_LAYOUT, MAKERECT(0, 0, 1, 1), tabs, page_proc, 0, (void *)host);
}

static void page_changed(window_t *page, scener_panel_event_t event) {
	page_t *p = page->userdata;
	if (event != SCENER_PANEL_SCENE || (still_there(p) && (p->dirty || find_model(p) == p->model))) return;
	if (!p->dirty) { load(p); return; }
	end_preview(p);
	show_text(p->status, "Save or revert the other model first");
}

SCENER_PANEL_API const scener_panel_t *scener_get_panel(void) {
	static scener_panel_t panel = {SCENER_PANEL_ABI, SCENER_PANEL_UI, "parameters", "Parameters", "scener-user", page_create, page_changed};
	return &panel;
}
