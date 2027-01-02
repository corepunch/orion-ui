#include "scener.h"
#include "model.h"
#include "plugin_registry.h"

/* The command panel pages of plugins. A page sees the scene only through panel_host. */

#define PANEL_PAGES_MAX 16

static struct { const scener_panel_t *plugin; window_t *page; } panel_pages[PANEL_PAGES_MAX];
static int npanel_pages;
static scene_doc_t *panel_scene_doc;

static bool document_open(const scene_doc_t *wanted) {
	for(scene_doc_t *doc=g_app?g_app->docs:NULL;doc;doc=doc->next)if(doc==wanted)return true;
	return false;
}

static Scene *panel_scene(void) { return g_app && g_app->active_doc ? &g_app->active_doc->scene : NULL; }
static void *panel_model(int model) { Scene *s = panel_scene(); return s ? scene_model_node(s, model) : NULL; }
static const model_file_t *panel_content(int model) { void *node = panel_model(model); return node ? scene_model_content(panel_scene(), node) : NULL; }

static void panel_redraw(void) { if (g_app->active_doc->viewport_win) invalidate_window(g_app->active_doc->viewport_win); }

static int panel_model_count(void *context) { (void)context; int n = 0; while (panel_model(n)) n++; return n; }

static int panel_selected_model(void *context) {
	(void)context;
	Scene *s = panel_scene();
	void *node;
	for (int i = 0; s && s->selectedNode && (node = scene_model_node(s, i)); i++) if (node == s->selectedNode) return i;
	return -1;
}

static bool panel_select_model(void *context, int model) {
	(void)context;
	void *node = panel_model(model);
	if (!node) return false;
	scene_select_node(panel_scene(), node);
	scener_sync_tool_ui(); property_browser_refresh(); panel_redraw();
	return true;
}

static const char *panel_attribute(void *context, int model, const char *key) { (void)context; return scene_node_attr(panel_model(model), key); }

static void panel_edited(void) {
	g_app->active_doc->modified = true;
	doc_update_title(g_app->active_doc); property_browser_refresh(); panel_redraw();
}

static bool panel_set_attribute(void *context, int model, const char *key, const char *value) {
	(void)context;
	void *node = panel_model(model);
	if (!node || !scene_set_node_attr(panel_scene(), node, key, value)) return false;
	panel_edited();
	return true;
}

static bool panel_reload_model(void *context, int model) {
	(void)context;
	void *node = panel_model(model);
	if (!node) return false;
	bool ok = scene_reload_model(panel_scene(), node);
	property_browser_refresh(); panel_redraw();
	return ok;
}

static int panel_clip_count(void *context, int model) { (void)context; const model_file_t *f = panel_content(model); return f ? f->nclips : 0; }

static const char *panel_clip_name(void *context, int model, int clip) {
	(void)context;
	const model_file_t *f = panel_content(model);
	return f && clip >= 0 && clip < f->nclips ? f->clips[clip].name : NULL;
}

static float panel_clip_length(void *context, int model, int clip) {
	(void)context;
	const model_file_t *f = panel_content(model);
	return f && clip >= 0 && clip < f->nclips ? f->clips[clip].duration : 0;
}

static float panel_time(void *context) { (void)context; Scene *s = panel_scene(); return s ? s->time : 0; }

static void panel_set_time(void *context, float seconds) {
	(void)context;
	Scene *s = panel_scene();
	if (!s || !isfinite(seconds)) return;
	scene_set_time(s, seconds);
	scener_panels_changed(true); panel_redraw();
}

static void panel_log(void *context, const char *message) { (void)context; fprintf(stderr, "panel: %s\n", message ? message : ""); }

static const char *panel_model_folder(void *context, int model) {
	(void)context; return scene_model_folder(panel_scene(), panel_model(model));
}

static const struct scener_schema *panel_model_schema(void *context, int model) {
	(void)context;
	const char *id = scene_node_attr(panel_model(model), "plugin");
	const scener_model_plugin_t *plugin = id ? plugin_find(SCENER_MODEL, id) : NULL;
	return plugin ? plugin->schema : NULL;
}

static const void *panel_document_token(void *context) {
	(void)context; return g_app ? g_app->active_doc : NULL;
}

static bool panel_preview_attributes(void *context, int model, const char *const *keys, const char *const *values, int count) {
	(void)context; void *node=panel_model(model); Scene *s=panel_scene();
	if(!s) return false;
	if(model<0&&count==0) return true;
	if(!node) return false;
	bool ok=scene_model_preview_attributes(s,node,keys,values,count)!=0;
	/* Preview changes the displayed rig without changing the document. */
	scener_rig_panel_refresh(); panel_redraw();
	return ok;
}

static const scener_panel_host_t panel_host = {
	NULL, panel_model_count, panel_selected_model, panel_select_model, panel_attribute, panel_set_attribute, panel_reload_model,
	panel_clip_count, panel_clip_name, panel_clip_length, panel_time, panel_set_time, panel_log, panel_model_folder, panel_preview_attributes,
	panel_document_token, panel_model_schema,
};

static bool panel_holds(const window_t *page, const window_t *control) {
	for (const window_t *c = page->children; c; c = c->next) if (c == control || panel_holds(c, control)) return true;
	return false;
}

static void panels_notify(scener_panel_event_t event) {
	scene_doc_t *current=g_app?g_app->active_doc:NULL;
	if(panel_scene_doc!=current){
		if(document_open(panel_scene_doc))scene_model_clear_previews(&panel_scene_doc->scene);
		panel_scene_doc=current;
	}
	for (int i = 0; i < npanel_pages; i++) if (panel_pages[i].plugin->changed) panel_pages[i].plugin->changed(panel_pages[i].page, event);
}

void scener_panels_create(window_t *tabs) {
	npanel_pages = 0;
	panel_scene_doc=g_app?g_app->active_doc:NULL;
	const scener_panel_t *plugin;
	for (int i = 0; npanel_pages < PANEL_PAGES_MAX && (plugin = plugin_at(SCENER_PANEL, i, NULL)); i++) {
		int before = (int)send_message(tabs, tcGetCount, 0, NULL);
		window_t *page = plugin->create(tabs, &panel_host);
		if (!page || page->parent != tabs) {
			fprintf(stderr, "panel: %s made no page\n", plugin->id);
			while ((int)send_message(tabs, tcGetCount, 0, NULL) > before) send_message(tabs, tcDeletePage, (uint32_t)before, NULL);
			continue;
		}
		snprintf(page->title, sizeof(page->title), "%s", plugin->title);
		segment_glyph_t glyph = {plugin->icon ? plugin->icon : "scener-wrench", plugin->icon ? plugin->icon : "scener-wrench"};
		send_message(tabs, tcSetPageGlyph, (uint32_t)before, &glyph);
		panel_pages[npanel_pages].plugin = plugin;
		panel_pages[npanel_pages++].page = page;
	}
	panels_notify(SCENER_PANEL_SCENE);
}

void scener_panels_changed(bool time_only) {
	if (g_app && g_app->command_panel_win) panels_notify(time_only ? SCENER_PANEL_TIME : SCENER_PANEL_SCENE);
}

bool scener_panels_command(uint32_t wparam, void *control) {
	for (int i = 0; control && i < npanel_pages; i++)
		if (panel_holds(panel_pages[i].page, control)) { send_message(panel_pages[i].page, evCommand, wparam, control); return true; }
	return false;
}

bool scener_panels_select(const char *id) {
	for (int i = 0; i < npanel_pages; i++) if (!strcmp(panel_pages[i].plugin->id, id)) { scener_select_panel_tab(SCENER_TAB_UTILITIES + 1 + i); return true; }
	return false;
}
