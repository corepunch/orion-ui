/* A command panel page that chooses a model's clip, scrubs through it and sets its speed. */
#include <scener/panel.h>
#include <orion/commctl/commctl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SCRUB_STEPS 1000
#define SPEED_STEPS 10        /* per unit of speed */
#define SPEED_MAX 30
#define MARGIN 8
#define ROW 24
#define GAP 4
#define CHOICE_CAPACITY 128

typedef struct {
	const scener_panel_host_t *host;
	window_t *model_label, *model, *clip_label, *clip, *time_label, *time, *speed_label, *speed, *reload;
} clips_page_t;

static int page_model(const clips_page_t *p) {
	int i = (int)send_message(p->model, cbGetCurrentSelection, 0, NULL);
	return i >= 0 && i < p->host->model_count(p->host->context) ? i : -1;
}

/* The scene's own value, or what the scene takes when the attribute is missing. */
static float page_number(const clips_page_t *p, int model, const char *key, float fallback) {
	const char *text = model < 0 ? NULL : p->host->attribute(p->host->context, model, key);
	return text ? strtof(text, NULL) : fallback;
}

static int page_clip(const clips_page_t *p, int model) {
	const char *name = model < 0 ? NULL : p->host->attribute(p->host->context, model, "clip");
	for (int i = 0, n = model < 0 ? 0 : p->host->clip_count(p->host->context, model); name && i < n; i++)
		if (!strcmp(p->host->clip_name(p->host->context, model, i), name)) return i;
	return -1;
}

static void page_label(window_t *label, const char *text) {
	if (!strcmp(label->title, text)) return;
	snprintf(label->title, sizeof(label->title), "%s", text);
	invalidate_window(label);
}

static void page_slide(window_t *slider, int value) {
	if ((int)send_message(slider, slGetPos, 0, NULL) == value) return;
	send_message(slider, slSetPos, 0, (void *)(intptr_t)value);
	invalidate_window(slider);
}

static void page_show_time(clips_page_t *p) {
	int model = page_model(p), clip = page_clip(p, model);
	float length = clip < 0 ? 0 : p->host->clip_length(p->host->context, model, clip), at = 0;
	char text[CHOICE_CAPACITY] = "Time";
	if (length > 0) {
		at = p->host->time(p->host->context) * page_number(p, model, "speed", 1) + page_number(p, model, "offset", 0);
		if (page_number(p, model, "loop", 1) != 0) at -= floorf(at / length) * length;
		at = fminf(fmaxf(at, 0), length);
		snprintf(text, sizeof(text), "Time  %.2f of %.2f s", at, length);
	}
	page_label(p->time_label, text);
	page_slide(p->time, length > 0 ? (int)lroundf(at / length * SCRUB_STEPS) : 0);
}

static void page_show_scene(clips_page_t *p) {
	const scener_panel_host_t *h = p->host;
	int count = h->model_count(h->context), model = h->selected_model(h->context);
	if (model < 0) model = page_model(p);
	if (model < 0 && count) model = 0;
	char text[CHOICE_CAPACITY];
	send_message(p->model, cbClear, 0, NULL);
	for (int i = 0; i < count; i++) {
		const char *name = h->attribute(h->context, i, "name");
		if (name && *name) snprintf(text, sizeof(text), "%s", name); else snprintf(text, sizeof(text), "Model %d", i + 1);
		send_message(p->model, cbAddString, 0, text);
	}
	send_message(p->clip, cbClear, 0, NULL);
	if (model >= 0) {
		send_message(p->model, cbSetCurrentSelection, (uint32_t)model, NULL);
		send_message(p->clip, cbAddString, 0, "Rest pose");
		for (int i = 0, n = h->clip_count(h->context, model); i < n; i++) {
			snprintf(text, sizeof(text), "%s", h->clip_name(h->context, model, i));
			send_message(p->clip, cbAddString, 0, text);
		}
		send_message(p->clip, cbSetCurrentSelection, (uint32_t)(page_clip(p, model) + 1), NULL);
	}
	float speed = page_number(p, model, "speed", 1);
	snprintf(text, sizeof(text), "Speed  %.1f", speed);
	page_label(p->speed_label, text);
	page_slide(p->speed, (int)lroundf(fminf(fmaxf(speed * SPEED_STEPS, 0), SPEED_MAX)));
	invalidate_window(p->model); invalidate_window(p->clip);
	page_show_time(p);
}

/* Controls are told apart by pointer: Orion numbers them itself, and numbers chosen here could repeat those. */
static void page_command(clips_page_t *p, const window_t *control, int code) {
	const scener_panel_host_t *h = p->host;
	int model = page_model(p);
	if (model < 0) return;
	if (control == p->model && code == cbSelectionChange) h->select_model(h->context, model);
	else if (control == p->clip && code == cbSelectionChange) {
		char name[CHOICE_CAPACITY] = "";
		int clip = (int)send_message(p->clip, cbGetCurrentSelection, 0, NULL) - 1;
		if (clip >= 0) snprintf(name, sizeof(name), "%s", h->clip_name(h->context, model, clip));
		h->set_attribute(h->context, model, "clip", clip >= 0 ? name : NULL);
	} else if (control == p->speed && code == sliderValueChanged) {
		char value[32];
		snprintf(value, sizeof(value), "%.1f", (float)send_message(p->speed, slGetPos, 0, NULL) / SPEED_STEPS);
		if (page_clip(p, model) >= 0) h->set_attribute(h->context, model, "speed", value);
	} else if (control == p->time && code == sliderValueChanged) {
		int clip = page_clip(p, model);
		float speed = page_number(p, model, "speed", 1);
		if (clip < 0 || speed == 0) return;
		/* The scene's clock moves, so that every model stays in step; the nearest time at which the clip is there. */
		float length = h->clip_length(h->context, model, clip), at = (float)send_message(p->time, slGetPos, 0, NULL) / SCRUB_STEPS * length;
		float seconds = (at - page_number(p, model, "offset", 0)) / speed, turn = length / fabsf(speed);
		if (seconds < 0 && turn > 0) seconds += ceilf(-seconds / turn) * turn;
		h->set_time(h->context, seconds);
	} else if (control == p->reload && code == btnClicked && !h->reload_model(h->context, model)) h->log(h->context, "the model could not be loaded again");
}

static void page_arrange(window_t *win, clips_page_t *p) {
	int w = get_client_rect(win).w - 2 * MARGIN, y = MARGIN;
	window_t *rows[] = {p->model_label, p->model, p->clip_label, p->clip, p->time_label, p->time, p->speed_label, p->speed, p->reload};
	for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); i++) {
		if (rows[i] == p->reload) y += GAP;
		move_window(rows[i], MARGIN, y); resize_window(rows[i], w > 1 ? w : 1, ROW - GAP);
		y += ROW;
	}
}

static window_t *page_control(window_t *win, const char *kind, const char *text) {
	return create_window(text, WINDOW_NOTITLE, MAKERECT(0, 0, 1, 1), win, kind, 0, NULL);
}

static result_t page_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
	clips_page_t *p = win->userdata;
	switch (msg) {
		case evCreate: {
			p = allocate_window_data(win, sizeof(*p));
			if (!p) return false;
			p->host = lparam;
			p->model_label = page_control(win, "Label", "Model"); p->model = page_control(win, "ComboBox", "");
			p->clip_label = page_control(win, "Label", "Clip"); p->clip = page_control(win, "ComboBox", "");
			p->time_label = page_control(win, "Label", "Time"); p->time = page_control(win, "Slider", "");
			p->speed_label = page_control(win, "Label", "Speed"); p->speed = page_control(win, "Slider", "");
			p->reload = page_control(win, "Button", "Reload Model");
			if (!p->model_label || !p->model || !p->clip_label || !p->clip || !p->time_label || !p->time || !p->speed_label || !p->speed || !p->reload) return false;
			send_message(p->time, slSetRange, 0, &(slider_range_t){0, SCRUB_STEPS});
			send_message(p->speed, slSetRange, 0, &(slider_range_t){0, SPEED_MAX});
			return true;
		}
		case evResize: case evArrange:
			if (msg == evArrange && lparam) win->frame = ((layout_arrange_t *)lparam)->rect;
			if (p && p->reload) page_arrange(win, p);
			return true;
		case evPaint:
			fill_rect(get_sys_color(brControlBg), get_client_rect(win));
			return false;
		case evCommand:
			if (p && p->reload) page_command(p, lparam, HIWORD(wparam));
			return true;
		default: return false;
	}
}

static window_t *page_create(window_t *tabs, const scener_panel_host_t *host) {
	return create_window("Clips", WINDOW_NOTITLE | WINDOW_FLEXSPACE, MAKERECT(0, 0, 1, 1), tabs, page_proc, 0, (void *)host);
}

static void page_changed(window_t *page, scener_panel_event_t event) {
	clips_page_t *p = page->userdata;
	if (event == SCENER_PANEL_TIME) page_show_time(p); else page_show_scene(p);
}

SCENER_PANEL_API const scener_panel_t *scener_get_panel(void) {
	static scener_panel_t panel = {SCENER_PANEL_ABI, SCENER_PANEL_UI, "clips", "Clips", "scener-play-pause", page_create, page_changed};
	return &panel;
}
