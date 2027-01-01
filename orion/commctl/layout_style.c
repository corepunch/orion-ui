// A container's spacing, padding and (for a StackView) direction from its style
// sheet: `gap`, `padding` and `flex-direction`, as a div would have them.
// What the form or code declares stands (layout_t.layout_sheet names what it
// leaves to the sheet), the way an inline style beats a rule.
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <orion/user/image.h>
#include <orion/kernel/renderer.h>
#include <orion/user/user.h>
#include <orion/user/messages.h>
#include <orion/user/ui_style.h>
#include "commctl_internal.h"

// A shared, immutable sRGB image in the application's share tree.
typedef struct layout_texture_s {
  struct layout_texture_s *next;
  uint32_t id, refs;
  char name[];
} layout_texture_t;
static layout_texture_t *layout_textures;

uint32_t layout_texture_acquire(const char *name) {
  if (!name || !*name || *name == '/' || strstr(name, "..") || strchr(name, '\\')) return 0;
  for (layout_texture_t *t = layout_textures; t; t = t->next)
    if (!strcmp(t->name, name)) { t->refs++; return t->id; }
  char path[4096];
  int w, h, n = snprintf(path, sizeof(path), "%s/../share/%s", ui_get_exe_dir(), name);
  if (n <= 0 || (size_t)n >= sizeof(path)) return 0;
  uint8_t *pixels = load_image(path, &w, &h);
  uint32_t id = pixels ? R_CreateTextureSRGBA8(w, h, pixels, R_FILTER_LINEAR, R_WRAP_CLAMP) : 0;
  image_free(pixels);
  if (!id) { fprintf(stderr, "[layout] cannot load texture %s\n", name); return 0; }
  layout_texture_t *t = malloc(sizeof(*t) + strlen(name) + 1);
  if (!t) { R_DeleteTexture(id); return 0; }
  t->next = layout_textures;
  t->id = id;
  t->refs = 1;
  strcpy(t->name, name);
  layout_textures = t;
  return id;
}

void layout_texture_release(uint32_t id) {
  for (layout_texture_t **link = &layout_textures; *link; link = &(*link)->next) {
    layout_texture_t *t = *link;
    if (t->id != id) continue;
    if (!--t->refs) {
      *link = t->next;
      R_DeleteTexture(t->id);
      free(t);
    }
    return;
  }
}

// Only decorated containers need storage. The normal CSS box paints over the image.
typedef struct layout_backdrop_s {
  struct layout_backdrop_s *next;
  window_t *win;
  uint32_t texture, tint, fallback;
  frect_t uv;
} layout_backdrop_t;
static layout_backdrop_t *backdrops;

void layout_backdrop_clear(window_t *win) {
  for (layout_backdrop_t **link = &backdrops; *link; link = &(*link)->next) {
    layout_backdrop_t *b = *link;
    if (b->win != win) continue;
    *link = b->next;
    layout_texture_release(b->texture);
    free(b);
    return;
  }
}

static void layout_backdrop_resolve(window_t *win, const char *sel) {
  char name[256], value[96];
  layout_backdrop_clear(win);
  if (!ui_string(sel, "--backdrop-image", name, sizeof(name)) || !strcmp(name, "none")) return;
  layout_backdrop_t *b = calloc(1, sizeof(*b));
  if (!b) return;
  b->win = win;
  b->uv = (frect_t){0, 0, 1, 1};
  if (ui_string(sel, "--backdrop-uv", value, sizeof(value))) {
    frect_t uv;
    if (sscanf(value, "%f %f %f %f", &uv.x, &uv.y, &uv.w, &uv.h) == 4 &&
        uv.x >= 0 && uv.x < uv.w && uv.w <= 1 && uv.y >= 0 && uv.y < uv.h && uv.h <= 1) b->uv = uv;
  }
  b->tint = ui_string(sel, "--backdrop-tint", value, sizeof(value)) ? ui_color(sel, "--backdrop-tint") : 0xffffffff;
  b->fallback = ui_string(sel, "--backdrop-color", value, sizeof(value)) ? ui_color(sel, "--backdrop-color") : 0;
  b->texture = layout_texture_acquire(name);
  b->next = backdrops;
  backdrops = b;
}

void layout_paint(window_t *win, theme_part_t part) {
  irect16_t r = get_client_rect(win);
  for (layout_backdrop_t *b = backdrops; b; b = b->next) {
    if (b->win != win) continue;
    if (b->texture) draw_sprite_region(b->texture, r, &b->uv, b->tint, 0);
    else if (b->fallback) fill_rect(b->fallback, r);
    break;
  }
  theme_draw_in(win, part, r, CTRL_NORMAL);
  layout_paint_children(win);
}

static int layout_style_gap(const char *sel, const char *property) {
  int gap = ui_px(sel, property);
  return gap < 0 ? 0 : gap > 255 ? 255 : gap;
}

bool layout_style_resolve(window_t *win, const char *element, layout_gap_axis_t gap_axis) {
  if (!win) return false;
  const char *sel = ui_selector(win, element);
  layout_backdrop_resolve(win, sel);
  if (!(win->layout.layout_sheet & LAYOUT_SHEET_ALL)) return false;
  layout_t was = win->layout;
  flags_t was_flags = win->flags;
  uint8_t sheet = win->layout.layout_sheet;
  if ((sheet & LAYOUT_SHEET_ORIENT) && gap_axis == LAYOUT_GAP_MAIN) {
    bool row = ui_keyword_is(sel, "flex-direction", "row");
    win->flags = row ? win->flags | WINDOW_STACK_HORIZONTAL : win->flags & ~WINDOW_STACK_HORIZONTAL;
  }
  if (sheet & LAYOUT_SHEET_SPACING) {
    const char *property = gap_axis == LAYOUT_GAP_MAIN ? (layout_is_horizontal(win) ? "column-gap" : "row-gap") : "row-gap";
    win->layout.layout_spacing = (uint8_t)layout_style_gap(sel, property);
  }
  if (sheet & LAYOUT_SHEET_PADDING)
    win->layout.layout_padding = (irect16_t){ ui_px(sel, "padding-left"), ui_px(sel, "padding-top"),
                                              ui_px(sel, "padding-right"), ui_px(sel, "padding-bottom") };
  return was.layout_spacing != win->layout.layout_spacing || was_flags != win->flags ||
         memcmp(&was.layout_padding, &win->layout.layout_padding, sizeof(was.layout_padding)) != 0;
}

// The sheet or the theme changed: take the new values and, if the container
// was already laid out, lay its window out again.
void layout_style_refresh(window_t *win, const char *element, layout_gap_axis_t gap_axis) {
  if (!layout_style_resolve(win, element, gap_axis) || win->frame.w <= 0) return;
  window_t *root = win;
  while (root->parent) root = root->parent;
  post_message(root, evResize, 0, NULL);
}
