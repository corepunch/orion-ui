/*
 * Edit the calibrated points over the character's own turnaround drawing. Edits stay in memory while dragging; Preview
 * builds from a private temporary spec. Save validates first, then atomically replaces the specification.
 */
#include "../../panel.h"
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../../models/character/spec.h"
#include <orion/user/gdi.h>
#include <orion/commctl/commctl.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define PNAME_MAX 128
#define PATH_MAXIMUM 4096
#define MARGIN 8
#define TOP 72
#define EDIT_POINTS 96

typedef struct {
    char            label[48];
    json_t         *x, *y;
    double          px, py, x_offset, y_offset, x_scale, y_scale;
    bool            head;
} edit_point_t;

typedef struct {
    const           scener_panel_host_t *host;
    window_t       *model, *view, *scope, *save, *discard, *status, *canvas;
    int             model_index, side, scope_index, selected, dragging, drag_changed, dirty, preview_ok;
    const void     *doc_token;
    char            name[PNAME_MAX], folder[PATH_MAXIMUM], spec_path[PATH_MAXIMUM], drawing_path[PATH_MAXIMUM];
    char            temp_dir[PATH_MAXIMUM], temp_json[PATH_MAXIMUM], temp_drawing[PATH_MAXIMUM], preview_body[PATH_MAXIMUM];
    uint8_t        *original;
    size_t          original_size;
    json_t         *root;
    bitmap_t       *drawing;
    edit_point_t    points[3][EDIT_POINTS];
    int             count[3];
} character_page_t;

static void     set_title(window_t * w, const char *s){
    if (strcmp(w->title, s)) {
        snprintf(w->title, sizeof(w->title), "%s", s);
        invalidate_window(w);
    }
}
static void
add_point(character_page_t * p, int view, const char *label, json_t * pair)
{
    if (!pair || pair->kind != JSON_ARRAY || pair->count < 2 || p->count[view] >= EDIT_POINTS)
        return;
    json_t         *x = pair->first, *y = x ? x->next : NULL;
    if (!x || !y || x->kind != JSON_NUMBER || y->kind != JSON_NUMBER)
        return;
    edit_point_t   *point = &p->points[view][p->count[view]++];
    snprintf(point->label, sizeof(point->label), "%s", label);
    point->x = x;
    point->y = y;
    point->px = x->number;
    point->py = y->number;
    point->x_scale = point->y_scale = 1;
    point->head = !strncmp(label, "head", 4) || !strncmp(label, "jaw seam", 8) || !strncmp(label, "eye", 3) ||
        !strcmp(label, "ear") || !strcmp(label, "chin height") || !strcmp(label, "nose profile");
}
static void
add_pairs(character_page_t * p, int view, const char *prefix, json_t * object)
{
    for (json_t * c = object ? object->first : NULL; c; c = c->next) {
        char            label[48];
        snprintf(label, sizeof(label), "%s%s%s", prefix, prefix[0] ? " " : "", c->key ? c->key : "");
        add_point(p, view, label, c);
    }
}
static void
add_axis_point(character_page_t * p, int view, const char *label, json_t * value, bool x_axis, double offset, double scale)
{
    if (!value || value->kind != JSON_NUMBER || p->count[view] >= EDIT_POINTS || scale == 0)
        return;
    edit_point_t   *point = &p->points[view][p->count[view]++];
    snprintf(point->label, sizeof(point->label), "%s", label);
    point->x = x_axis ? value : NULL;
    point->y = x_axis ? NULL : value;
    point->x_scale = point->y_scale = 1;
    point->head = !strncmp(label, "head", 4) || !strcmp(label, "jaw half") || !strcmp(label, "back axis") ||
        !strcmp(label, "ear height") || !strcmp(label, "hairline") || !strcmp(label, "chin height") || !strcmp(label, "nose profile");
    if (x_axis) {
        point->x_offset = offset;
        point->x_scale = scale;
        point->px = offset + scale * value->number;
        point->py = 512;
    } else {
        point->y_offset = offset;
        point->y_scale = scale;
        point->px = 768;
        point->py = offset + scale * value->number;
    }
}

static bool
editor_append(char **out, size_t * used, size_t * cap, const char *s, size_t n)
{
    if (*used + n + 1 > *cap) {
        size_t          c = *cap ? *cap : 1024;
        while (c < *used + n + 1)
            c *= 2;
        char           *v = realloc(*out, c);
        if (!v)
            return false;
        *out = v;
        *cap = c;
    }
    memcpy(*out + *used, s, n);
    *used += n;
    (*out)[*used] = 0;
    return true;
}
static bool
json_write_value(const json_t * v, char **out, size_t * used, size_t * cap)
{
    char            b[64];
    if (!v)
        return editor_append(out, used, cap, "null", 4);
    switch (v->kind) {
    case JSON_NULL:
        return editor_append(out, used, cap, "null", 4);
    case JSON_BOOL:
        return editor_append(out, used, cap, v->number ? "true" : "false", v->number ? 4 : 5);
    case JSON_NUMBER:{
            int             n = snprintf(b, sizeof(b), "%.17g", v->number);
            return n > 0 && editor_append(out, used, cap, b, (size_t) n);
        }
    case JSON_STRING:
        if (!editor_append(out, used, cap, "\"", 1))
            return false;
        for (const unsigned char *s = (const unsigned char *)v->string; *s; s++) {
            if (*s == '"' || *s == '\\') {
                char            e[2] = {'\\', (char)*s};
                if (!editor_append(out, used, cap, e, 2))
                    return false;
            } else if (*s < 0x20) {
                int             n = snprintf(b, sizeof(b), "\\u%04x", *s);
                if (!editor_append(out, used, cap, b, (size_t) n))
                    return false;
            } else if (!editor_append(out, used, cap, (const char *)s, 1))
                return false;
        }
        return editor_append(out, used, cap, "\"", 1);
    case JSON_ARRAY:
    case JSON_OBJECT:{
            bool            obj = v->kind == JSON_OBJECT;
            char            open = obj ? '{' : '[', close = obj ? '}' : ']';
            if (!editor_append(out, used, cap, &open, 1))
                return false;
            int             i = 0;
            for (const json_t * c = v->first; c; c = c->next, i++) {
                if (i && !editor_append(out, used, cap, ",", 1))
                    return false;
                if (obj) {
                    json_t          key = {.kind = JSON_STRING,.string = c->key};
                    if (!json_write_value(&key, out, used, cap) || !editor_append(out, used, cap, ":", 1))
                        return false;
                }
                if (!json_write_value(c, out, used, cap))
                    return false;
            }
            return editor_append(out, used, cap, &close, 1);
        }
    }
    return false;
}

static bool
atomic_spec_write(const char *folder, const char *name, const uint8_t * bytes, size_t size, mode_t mode)
{
    char            path[PATH_MAXIMUM];
    if (snprintf(path, sizeof(path), "%s/.%s.editor.XXXXXX", folder, name) >= (int)sizeof(path))
        return false;
    int             fd = mkstemp(path);
    if (fd < 0)
        return false;
    bool            good = fchmod(fd, mode & 0777) == 0;
    size_t          at = 0;
    while (good && at < size) {
        ssize_t         n = write(fd, bytes + at, size - at);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0) {
            good = false;
            break;
        } at += (size_t) n;
    }
    if (good && fsync(fd))
        good = false;
    if (close(fd))
        good = false;
    char            full[PATH_MAXIMUM];
    if (snprintf(full, sizeof(full), "%s/%s.json", folder, name) >= (int)sizeof(full))
        good = false;
    if (good && rename(path, full))
        good = false;
    if (!good)
        unlink(path);
    return good;
}

static void     free_spec(character_page_t * p) {
    json_free(p->root);
    p->root = NULL;
    free(p->original);
    p->original = NULL;
    p->original_size = 0;
}
static void
free_preview(character_page_t * p)
{
    if (p->temp_dir[0]) {
        unlink(p->temp_json);
        unlink(p->temp_drawing);
        rmdir(p->temp_dir);
        p->temp_dir[0] = p->temp_json[0] = p->temp_drawing[0] = 0;
    }
}
static bool     page_model_matches(character_page_t * p);

static bool
preview(character_page_t * p)
{
    if (p->model_index < 0 || !p->root)
        return false;
    char           *json = NULL;
    size_t          used = 0, cap = 0;
    if (!json_write_value(p->root, &json, &used, &cap)) {
        free(json);
        return false;
    }
    FILE           *f = fopen(p->temp_json, "wb");
    if (!f) {
        free(json);
        return false;
    }
    bool            good = fwrite(json, 1, used, f) == used && fflush(f) == 0;
    if (fclose(f))
        good = false;
    free(json);
    if (!good)
        return false;
    const char     *attrs[] = {"characters", "character", "body"};
    const char     *vals[] = {p->temp_dir, p->name, p->preview_body};
    if (!p->host->preview_attributes(p->host->context, p->model_index, attrs, vals, 3))
        return false;
    p->preview_ok = 1;
    set_title(p->status, "Preview rebuilt from draft");
    return true;
}

static bool
setup_model(character_page_t * p, int model)
{
    if (p->model_index >= 0) {
        if (page_model_matches(p))
            (void)p->host->preview_attributes(p->host->context, p->model_index, NULL, NULL, 0);
        else
            (void)p->host->preview_attributes(p->host->context, -1, NULL, NULL, 0);
    }
    free_spec(p);
    if (p->drawing) {
        bitmap_free(p->drawing);
        p->drawing = NULL;
    } free_preview(p);
    p->model_index = model;
    p->doc_token = model >= 0 ? p->host->document_token(p->host->context) : NULL;
    p->dirty = 0;
    p->preview_ok = 0;
    p->selected = -1;
    p->dragging = 0;
    memset(p->count, 0, sizeof(p->count));
    if (model < 0)
        return false;
    const char     *plugin = p->host->attribute(p->host->context, model, "plugin");
    const char     *name = p->host->attribute(p->host->context, model, "character");
    const char     *base = p->host->model_folder(p->host->context, model);
    const char     *chars = p->host->attribute(p->host->context, model, "characters");
    if (!plugin || strcmp(plugin, "character") || !name || !*name || !base)
        return false;
    if (strchr(name, '/') || strchr(name, '\\') || strlen(name) >= sizeof(p->name))
        return false;
    snprintf(p->name, sizeof(p->name), "%s", name);
    if (chars && chars[0] == '/')
        snprintf(p->folder, sizeof(p->folder), "%s", chars);
    else if (snprintf(p->folder, sizeof(p->folder), "%s%s%s", base, chars ? chars : "characters", chars && *chars ? "" : "") >= (int)sizeof(p->folder))
        return false;
    char folder_resolved[PATH_MAXIMUM];
    if (realpath(p->folder, folder_resolved))
        snprintf(p->folder, sizeof(p->folder), "%s", folder_resolved);
    if (snprintf(p->spec_path, sizeof(p->spec_path), "%s/%s.json", p->folder, p->name) >= (int)sizeof(p->spec_path) ||
        snprintf(p->drawing_path, sizeof(p->drawing_path), "%s/%s.jpg", p->folder, p->name) >= (int)sizeof(p->drawing_path))
        return false;
    char            error[CHARACTER_ERROR];
    spec_t          spec = {0};
    if (!spec_read(&spec, p->folder, p->name, error)) {
        set_title(p->status, error);
        return false;
    }
    p->root = spec.json;
    spec.json = NULL;
    if (!read_file(p->spec_path, &p->original, &p->original_size)) {
        set_title(p->status, "Cannot snapshot specification for safe save");
        return false;
    }
    json_t         *body = (json_t *) json_get(p->root, "body"), *head = (json_t *) json_get(p->root, "head");
    add_pairs(p, 0, "head", (json_t *) json_get(head, "landmarks"));
    json_t         *jaw = (json_t *) json_get(head, "jawSeam");
    for (json_t * c = jaw ? jaw->first : NULL; c; c = c->next)
        add_point(p, 0, "jaw seam", c);
    add_pairs(p, 1, "eye", (json_t *) json_get(head, "eyeProfile"));
    add_point(p, 1, "ear", (json_t *) json_get(json_get(head, "side"), "ear"));
    json_t         *head_front = (json_t *) json_get(head, "front"), *head_side = (json_t *) json_get(head, "side"),
                   *head_back = (json_t *) json_get(head, "back");
    json_t         *head_axis = (json_t *) json_get(head_front, "axis");
    add_axis_point(p, 0, "head axis", head_axis, true, 0, 1);
    const           json_t *half = json_get(head_front, "half");
    double          sign = half && half->kind == JSON_STRING && !strcmp(half->string, "left") ? -1 : 1;
    for (int i = 0; i < p->count[0]; i++) {
        edit_point_t *point = &p->points[0][i];
        if (point->x && point->head) {
            point->x_offset = head_axis ? head_axis->number : 0;
            point->x_scale = sign;
            point->px = point->x_offset + sign * point->x->number;
        }
    }
    add_axis_point(p, 0, "jaw half", (json_t *) json_get(head_front, "jawHalf"), true, head_axis ? head_axis->number : 0, sign);
    add_axis_point(p, 1, "chin height", (json_t *) json_get(head_side, "chinY"), false, 0, 1);
    add_axis_point(p, 1, "nose profile", (json_t *) json_get(json_get(head, "profileX"), "tip"), true, 0, 1);
    add_axis_point(p, 2, "back axis", (json_t *) json_get(head_back, "axis"), true, 0, 1);
    add_axis_point(p, 2, "ear height", (json_t *) json_get(head_back, "earY"), false, 0, 1);
    add_axis_point(p, 2, "hairline", (json_t *) json_get(head_back, "hairlineY"), false, 0, 1);
    json_t         *axes = (json_t *) json_get(body, "axes");
    add_axis_point(p, 0, "body axis", (json_t *) json_get(axes, "front"), true, 0, 1);
    add_axis_point(p, 1, "body axis", (json_t *) json_get(axes, "side"), true, 0, 1);
    add_axis_point(p, 2, "body axis", (json_t *) json_get(axes, "back"), true, 0, 1);
    json_t         *levels = (json_t *) json_get(body, "levels");
    for (json_t * c = levels ? levels->first : NULL; c; c = c->next)
        add_axis_point(p, 0, c->key, c, false, 0, 1);
    json_t         *half_width = (json_t *) json_get(body, "halfWidth"), *front_axis = (json_t *) json_get(axes, "front");
    for (json_t * c = half_width ? half_width->first : NULL; c; c = c->next) {
        char            label[48];
        snprintf(label, sizeof(label), "half width %s", c->key);
        add_axis_point(p, 0, label, c, true, front_axis ? front_axis->number : 0, 1);
    }
    json_t         *points = (json_t *) json_get(body, "points");
    add_pairs(p, 0, "body", (json_t *) json_get(points, "front"));
    add_pairs(p, 1, "body", (json_t *) json_get(points, "side"));
    add_pairs(p, 0, "arm", (json_t *) json_get(body, "arm"));
    add_pairs(p, 1, "arm", (json_t *) json_get(body, "sideArm"));
    add_point(p, 1, "hand", (json_t *) json_get(body, "sideHand"));
    char            templ[] = "/tmp/scener-character-XXXXXX";
    char           *dir = mkdtemp(templ);
    if (!dir) {
        set_title(p->status, "Cannot create preview folder");
        return false;
    }
    snprintf(p->temp_dir, sizeof(p->temp_dir), "%s", dir);
    snprintf(p->temp_json, sizeof(p->temp_json), "%s/%s.json", dir, p->name);
    snprintf(p->temp_drawing, sizeof(p->temp_drawing), "%s/%s.jpg", dir, p->name);
    if (symlink(p->drawing_path, p->temp_drawing)) {
        free_preview(p);
        set_title(p->status, "Cannot link turnaround drawing");
        return false;
    }
    char            built[PATH_MAXIMUM];
    const char     *configured = p->host->attribute(p->host->context, model, "body");
    if (configured && *configured) {
        if (configured[0] == '/')
            snprintf(built, sizeof(built), "%s", configured);
        else
            snprintf(built, sizeof(built), "%s%s", base, configured);
    } else
        snprintf(built, sizeof(built), "%s/../build/characters/base.bin", p->folder);
    char            resolved[PATH_MAXIMUM];
    snprintf(p->preview_body, sizeof(p->preview_body), "%s", realpath(built, resolved) ? resolved : built);
    p->drawing = bitmap_load(p->drawing_path);
    if (!p->drawing) {
        set_title(p->status, "Cannot load turnaround drawing");
        return false;
    }
    set_title(p->status, "Drag a point; Save keeps it, Discard restores it");
    invalidate_window(p->canvas);
    return true;
}

static bool
page_model_matches(character_page_t * p)
{
    if (p->model_index < 0)
        return false;
    if (p->doc_token != p->host->document_token(p->host->context))
        return false;
    const char     *plugin = p->host->attribute(p->host->context, p->model_index, "plugin");
    const char     *name = p->host->attribute(p->host->context, p->model_index, "character");
    const char     *base = p->host->model_folder(p->host->context, p->model_index);
    const char     *characters = p->host->attribute(p->host->context, p->model_index, "characters");
    const char     *body = p->host->attribute(p->host->context, p->model_index, "body");
    if (!plugin || !name || strcmp(plugin, "character") || strcmp(name, p->name) || !base)
        return false;
    char folder[PATH_MAXIMUM], body_path[PATH_MAXIMUM], resolved[PATH_MAXIMUM];
    if (characters && characters[0] == '/')
        snprintf(folder, sizeof(folder), "%s", characters);
    else
        snprintf(folder, sizeof(folder), "%s%s", base, characters ? characters : "characters");
    if (realpath(folder, resolved))
        snprintf(folder, sizeof(folder), "%s", resolved);
    if (strcmp(folder, p->folder))
        return false;
    if (body && *body) {
        if (body[0] == '/')
            snprintf(body_path, sizeof(body_path), "%s", body);
        else
            snprintf(body_path, sizeof(body_path), "%s%s", base, body);
    } else {
        snprintf(body_path, sizeof(body_path), "%s/../build/characters/base.bin", folder);
    }
    if (realpath(body_path, resolved))
        snprintf(body_path, sizeof(body_path), "%s", resolved);
    return !strcmp(body_path, p->preview_body);
}

static void
load_scene(character_page_t * p)
{
    int             count = p->host->model_count(p->host->context), selected = p->host->selected_model(p->host->context);
    send_message(p->model, cbClear, 0, NULL);
    int             first = -1, index = 0;
    char            label[160];
    for (int i = 0; i < count; i++) {
        const char     *plugin = p->host->attribute(p->host->context, i, "plugin");
        if (!plugin || strcmp(plugin, "character"))
            continue;
        const char     *name = p->host->attribute(p->host->context, i, "name");
        snprintf(label, sizeof(label), "%s", name && *name ? name : "Character");
        if (first < 0)
            first = index;
        if (i == selected)
            first = index;
        send_message(p->model, cbAddString, 0, label);
        index++;
    }
    if (index == 0) {
        setup_model(p, -1);
        set_title(p->status, "Select a character model in the scene");
        return;
    }
    int             want = first < 0 ? 0 : first;
    send_message(p->model, cbSetCurrentSelection, (uint32_t) want, NULL);
    int             model = -1;
    for (int i = 0, n = 0; i < count; i++) {
        const char     *plugin = p->host->attribute(p->host->context, i, "plugin");
        if (plugin && !strcmp(plugin, "character")) {
            if (n++ == want) {
                model = i;
                break;
            }
        }
    }
    if (model != p->model_index)
        setup_model(p, model);
    invalidate_window(p->canvas);
}

static void
canvas_layout(window_t * win, character_page_t * p)
{
    irect16_t       r = get_client_rect(win);
    int             w = r.w - 2 * MARGIN;
    move_window(p->model, MARGIN, 8);
    resize_window(p->model, w / 3 - 4, 24);
    move_window(p->view, MARGIN + w / 3, 8);
    resize_window(p->view, w / 3 - 4, 24);
    move_window(p->scope, MARGIN + 2 * w / 3, 8);
    resize_window(p->scope, w / 3, 24);
    move_window(p->canvas, MARGIN, TOP);
    resize_window(p->canvas, w > 0 ? w : 1, r.h - TOP - 42 > 1 ? r.h - TOP - 42 : 1);
    move_window(p->status, MARGIN, r.h - 30);
    resize_window(p->status, w - 150, 24);
    move_window(p->save, r.w - 134, r.h - 30);
    resize_window(p->save, 62, 24);
    move_window(p->discard, r.w - 68, r.h - 30);
    resize_window(p->discard, 60, 24);
}

static irect16_t source_rect(character_page_t *p, isize16_t size) {
    if (p->scope_index == 1) {
        int left = size.w, top = size.h, right = 0, bottom = 0;
        int view = p->side;
        for (int i = 0; i < p->count[view]; i++) {
            edit_point_t *point = &p->points[view][i];
            if (!point->head || !point->x || !point->y) continue;
            left = (int)fmin(left, point->px);
            right = (int)fmax(right, point->px);
            top = (int)fmin(top, point->py);
            bottom = (int)fmax(bottom, point->py);
        }
        if (right > left && bottom > top) {
            left = left > 28 ? left - 28 : 0;
            top = top > 28 ? top - 28 : 0;
            right = right + 28 < size.w ? right + 28 : size.w;
            bottom = bottom + 28 < size.h ? bottom + 28 : size.h;
            return R(left, top, right - left, bottom - top);
        }
    }
    if (p->scope_index == 2) {
        int column = size.w / 3;
        int left = p->side * column;
        return R(left, 0, p->side == 2 ? size.w - left : column, size.h);
    }
    return R(0, 0, size.w, size.h);
}

static bool point_visible(const edit_point_t *point, int scope) {
    return scope == 0 || (scope == 1 && point->head) || (scope == 2 && !point->head);
}

static irect16_t drawing_rect(window_t * win, character_page_t *p) {
    irect16_t       r = get_client_rect(win);
    isize16_t       sz = bitmap_size(p->drawing);
    irect16_t       src = source_rect(p, sz);
    float           scale = fminf((float)r.w / src.w, (float)r.h / src.h);
    int             w = (int)lroundf(src.w * scale), h = (int)lroundf(src.h * scale);
    return R((r.w - w) / 2, (r.h - h) / 2, w, h);
}
static void
canvas_paint(window_t * win, character_page_t * p)
{
    fill_rect(get_sys_color(brControlBg), get_client_rect(win));
    if (!p->drawing)
        return;
    irect16_t       d = drawing_rect(win, p);
    isize16_t       sz = bitmap_size(p->drawing);
    irect16_t       src = source_rect(p, sz);
    stretch_blt(d, p->drawing, src);
    int             v = p->side;
    const           uint32_t color = get_sys_color(brTextInfo), hot = get_sys_color(brTextSuccess);
    for (int i = 0; i < p->count[v]; i++) {
        if (!point_visible(&p->points[v][i], p->scope_index)) continue;
        int             x = d.x + (int)lround((p->points[v][i].px - src.x) * d.w / src.w);
        int             y = d.y + (int)lround((p->points[v][i].py - src.y) * d.h / src.h);
        uint32_t        c = i == p->selected ? hot : color;
        fill_rect(c, R(x - 4, y - 4, 9, 9));
    }
}

static bool
save_spec(character_page_t * p)
{
    if (!p->root)
        return false;
    if (!p->dirty) {
        set_title(p->status, "No point changes to save");
        return true;
    }
    if (p->dirty && !p->preview_ok) {
        set_title(p->status, "Rebuild preview successfully before saving");
        return false;
    }
    uint8_t        *current = NULL;
    size_t          current_size = 0;
    if (!read_file(p->spec_path, &current, &current_size) || current_size != p->original_size || memcmp(current, p->original, current_size)) {
        free(current);
        set_title(p->status, "Specification changed on disk; reload before saving");
        return false;
    } free(current);
    spec_t          spec = {.json = p->root};
    problems_t      problems = spec_problems(&spec);
    if (problems.count) {
        set_title(p->status, problems.items[0]);
        problems_free(&problems);
        return false;
    }
    problems_free(&problems);
    char           *data = NULL;
    size_t          used = 0, cap = 0;
    if (!json_write_value(p->root, &data, &used, &cap)) {
        free(data);
        return false;
    }
    struct stat     st;
    if (stat(p->spec_path, &st)) {
        free(data);
        set_title(p->status, "Cannot inspect original specification");
        return false;
    }
    if (!atomic_spec_write(p->folder, p->name, (const uint8_t *)data, used, st.st_mode)) {
        free(data);
        set_title(p->status, "Atomic save failed; draft is still available");
        return false;
    }
    uint8_t        *old_original = p->original;
    size_t          old_size = p->original_size;
    if (page_model_matches(p)) {
        if (!p->host->preview_attributes(p->host->context, p->model_index, NULL, NULL, 0)) {
            bool            rolled_back = atomic_spec_write(p->folder, p->name, old_original, old_size, st.st_mode);
            if (rolled_back)
                (void)p->host->reload_model(p->host->context, p->model_index);
            free(data);
            set_title(p->status, rolled_back ? "Rebuild failed; original specification restored" : "Rebuild failed; automatic rollback failed");
            return false;
        }
    }
    free(old_original);
    p->original = (uint8_t *) data;
    p->original_size = used;
    p->dirty = 0;
    set_title(p->status, "Saved and rebuilt");
    return true;
}

static void
restore_spec(character_page_t * p)
{
    if (p->model_index < 0)
        return;
    if (page_model_matches(p))
        (void)p->host->preview_attributes(p->host->context, p->model_index, NULL, NULL, 0);
    else
        (void)p->host->preview_attributes(p->host->context, -1, NULL, NULL, 0);
    if (!page_model_matches(p)) {
        p->dirty = 0;
        load_scene(p);
        return;
    }
    int             model = p->model_index;
    setup_model(p, model);
    set_title(p->status, "Draft restored from disk");
    return;
}

static bool
point_hit(character_page_t * p, int x, int y, int *which)
{
    if (!p->drawing)
        return false;
    irect16_t       d = drawing_rect(p->canvas, p);
    isize16_t       sz = bitmap_size(p->drawing);
    irect16_t       src = source_rect(p, sz);
    int             v = p->side;
    int best = 65;
    for (int i = 0; i < p->count[v]; i++) {
        if (!point_visible(&p->points[v][i], p->scope_index)) continue;
        int px = d.x + (int)lround((p->points[v][i].px - src.x) * d.w / src.w);
        int py = d.y + (int)lround((p->points[v][i].py - src.y) * d.h / src.h);
        int dx = px - x, dy = py - y, distance = dx * dx + dy * dy;
        if (distance < best) { best = distance; *which = i; }
    }
    return best <= 64;
}
static void
drag_point(character_page_t * p, int x, int y)
{
    irect16_t       d = drawing_rect(p->canvas, p);
    isize16_t       sz = bitmap_size(p->drawing);
    irect16_t       src = source_rect(p, sz);
    int             v = p->side;
    double          px = src.x + (x - d.x) * (double)src.w / d.w;
    double          py = src.y + (y - d.y) * (double)src.h / d.h;
    edit_point_t   *point = &p->points[v][p->selected];
    double next_x = fmin(sz.w - 1, fmax(0, px));
    double next_y = fmin(sz.h - 1, fmax(0, py));
    bool changed = (point->x && fabs(next_x - point->px) > 0.1) || (point->y && fabs(next_y - point->py) > 0.1);
    if (!changed) return;
    if (point->x) {
        point->px = next_x;
        point->x->number = (point->px - point->x_offset) / point->x_scale;
        point->x->integer = false;
    }
    if (point->y) {
        point->py = next_y;
        point->y->number = (point->py - point->y_offset) / point->y_scale;
        point->y->integer = false;
    }
    p->dirty = 1;
    p->preview_ok = 0;
    p->drag_changed = 1;
    invalidate_window(p->canvas);
    char            status[160];
    snprintf(status, sizeof(status), "%s  %.1f, %.1f  (unsaved draft)", point->label, point->px, point->py);
    set_title(p->status, status);
}

static result_t canvas_proc(window_t * win, uint32_t msg, uint32_t wp, void *lp){
    character_page_t *p = win->userdata;
    (void)lp;
    if (msg == evPaint) {
        canvas_paint(win, p);
        return true;
    }
    if (msg == evLeftButtonDown) {
        int             which = -1;
        if (p->drawing && point_hit(p, (int16_t) LOWORD(wp), (int16_t) HIWORD(wp), &which)) {
            p->selected = which;
            p->dragging = 1;
            p->drag_changed = 0;
            set_capture(win);
            invalidate_window(win);
        } return true;
    }
    if (msg == evMouseMove && p->dragging) {
        drag_point(p, (int16_t) LOWORD(wp), (int16_t) HIWORD(wp));
        return true;
    }
    if (msg == evLeftButtonUp || msg == evPointerCancel) {
        bool            moved = p->drag_changed;
        p->dragging = 0;
        p->drag_changed = 0;
        set_capture(NULL);
        if (moved && msg == evLeftButtonUp && !preview(p))
            set_title(p->status, "Preview rebuild failed; draft remains unsaved");
        return true;
    }
    return false;
}

static result_t page_proc(window_t * win, uint32_t msg, uint32_t wp, void *lp){
    character_page_t *p = win->userdata;
    switch (msg) {
    case evCreate:
        p = allocate_window_data(win, sizeof(*p));
        if (!p)
            return false;
        p->host = lp;
        p->model_index = -1;
        p->model = create_window("", WINDOW_NOTITLE, MAKERECT(0, 0, 1, 1), win, "ComboBox", 0, NULL);
        p->view = create_window("", WINDOW_NOTITLE, MAKERECT(0, 0, 1, 1), win, "ComboBox", 0, NULL);
        p->scope = create_window("", WINDOW_NOTITLE, MAKERECT(0, 0, 1, 1), win, "ComboBox", 0, NULL);
        p->canvas = create_window("", WINDOW_NOTITLE, MAKERECT(0, 0, 1, 1), win, canvas_proc, 0, NULL);
        p->status = create_window("", WINDOW_NOTITLE, MAKERECT(0, 0, 1, 1), win, "Label", 0, NULL);
        p->save = create_window("Save", WINDOW_NOTITLE, MAKERECT(0, 0, 1, 1), win, "Button", 0, NULL);
        p->discard = create_window("Discard", WINDOW_NOTITLE, MAKERECT(0, 0, 1, 1), win, "Button", 0, NULL);
        if (!p->model || !p->view || !p->scope || !p->canvas || !p->status || !p->save || !p->discard)
            return false;
        send_message(p->view, cbAddString, 0, "Front");
        send_message(p->view, cbAddString, 0, "Side");
        send_message(p->view, cbAddString, 0, "Back");
        send_message(p->view, cbSetCurrentSelection, 0, NULL);
        send_message(p->scope, cbAddString, 0, "All points");
        send_message(p->scope, cbAddString, 0, "Head");
        send_message(p->scope, cbAddString, 0, "Body");
        send_message(p->scope, cbSetCurrentSelection, 0, NULL);
        load_scene(p);
        return true;
    case evResize:
    case evArrange:
        if (msg == evArrange && lp)
            win->frame = ((layout_arrange_t *) lp)->rect;
        if (p && p->canvas)
            canvas_layout(win, p);
        return true;
    case evPaint:
        fill_rect(get_sys_color(brControlBg), get_client_rect(win));
        return false;
    case evCommand:
        if (lp == p->model && HIWORD(wp) == cbSelectionChange) {
            int             row = (int)send_message(p->model, cbGetCurrentSelection, 0, NULL), target = -1;
            for (int i = 0, n = 0; i < p->host->model_count(p->host->context); i++) {
                const char     *pl = p->host->attribute(p->host->context, i, "plugin");
                if (pl && !strcmp(pl, "character")) {
                    if (n++ == row) {
                        target = i;
                        break;
                    }
                }
            } if (target >= 0) {
                if (p->dirty) {
                    set_title(p->status, "Save or Discard the current draft before switching");
                } else
                    setup_model(p, target);
            }
        } else if (lp == p->view && HIWORD(wp) == cbSelectionChange) {
            p->side = (int)send_message(p->view, cbGetCurrentSelection, 0, NULL);
            p->selected = -1;
            invalidate_window(p->canvas);
        } else if (lp == p->scope && HIWORD(wp) == cbSelectionChange) {
            p->scope_index = (int)send_message(p->scope, cbGetCurrentSelection, 0, NULL);
            p->selected = -1;
            invalidate_window(p->canvas);
        } else if (lp == p->save && HIWORD(wp) == btnClicked)
            save_spec(p);
        else if (lp == p->discard && HIWORD(wp) == btnClicked)
            restore_spec(p);
        return true;
    case evDestroy:
        if (p) {
            if (p->model_index >= 0) {
                if (page_model_matches(p))
                    (void)p->host->preview_attributes(p->host->context, p->model_index, NULL, NULL, 0);
                else
                    (void)p->host->preview_attributes(p->host->context, -1, NULL, NULL, 0);
            } free_spec(p);
            if (p->drawing)
                bitmap_free(p->drawing);
            free_preview(p);
        } return true;
    default:
        return false;
    }
}

static window_t * page_create(window_t * tabs, const scener_panel_host_t * host){
    return create_window("Character", WINDOW_NOTITLE | WINDOW_FLEXSPACE, MAKERECT(0, 0, 1, 1), tabs, page_proc, 0, (void *)host);
}
static void     page_changed(window_t * page, scener_panel_event_t event) {
    character_page_t *p = page->userdata;
    if (!p || event != SCENER_PANEL_SCENE)
        return;
    if (p->dirty) {
        if (p->model_index >= 0) {
            if (page_model_matches(p)) {
                (void)p->host->preview_attributes(p->host->context, p->model_index, NULL, NULL, 0);
                p->preview_ok = 0;
            } else
                (void)p->host->preview_attributes(p->host->context, -1, NULL, NULL, 0);
        } set_title(p->status, p->preview_ok ? "Draft kept; Save writes the original character safely" : "Draft kept; preview again before saving");
        return;
    } if (p->model_index >= 0) {
        if (page_model_matches(p))
            (void)p->host->preview_attributes(p->host->context, p->model_index, NULL, NULL, 0);
        else
            (void)p->host->preview_attributes(p->host->context, -1, NULL, NULL, 0);
    } load_scene(p);
}
SCENER_PANEL_API const scener_panel_t *
scener_get_panel(void)
{
    static scener_panel_t panel = {
        SCENER_PANEL_ABI, SCENER_PANEL_UI, "character", "Character", "scener-user", page_create, page_changed
    };
    return &panel;
}
