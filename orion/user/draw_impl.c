// Drawing primitives implementation
// Extracted from mapview/window.c

#include <platform/platform.h>
#include "gl_compat.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

#include "user.h"
#include "messages.h"
#include "draw.h"
#include "scrollbar.h"
#include "theme.h"
#include "svg_icon_loader.h"
#include "toolbar.h"

// External references
extern window_t *get_root_window(window_t *window);


// Root-relative drawing coordinates are translated into the current surface.
static window_t *g_fbo_root = NULL;
static window_t *g_draw_surface = NULL;

window_t *set_draw_surface(window_t *win) {
  window_t *previous = g_draw_surface;
  g_draw_surface = win;
  return previous;
}

window_t *get_draw_surface(window_t *root) {
  return g_draw_surface && get_root_window(g_draw_surface) == root ? g_draw_surface : root;
}

static ipoint16_t draw_surface_origin(window_t const *root) {
  window_t *target = get_draw_surface((window_t *)root);
  if (target == root) return (ipoint16_t){0, 0};
  int dx, dy;
  window_lift_offset(target, &dx, &dy);
  return (ipoint16_t){window_screen_x(target) - root->frame.x + dx,
                     window_screen_y(target) - root->frame.y + dy};
}

// OpenGL's framebuffer origin is bottom-left. Keep that backend detail here;
// every public drawing/scissor API uses logical top-left coordinates.
float ui_surface_scale(void) { return MAX(1.0f, axGetScaling()); }

int ui_surface_px(int logical) { return (int)ceilf((float)logical * ui_surface_scale()); }

static irect16_t fbo_rect(window_t const *root, irect16_t r) {
  float scale = ui_surface_scale();
  ipoint16_t origin = draw_surface_origin(root);
  r = rect_offset(r, -origin.x, -origin.y);
  int x0 = (int)roundf(r.x * scale), x1 = (int)roundf((r.x + r.w) * scale);
  int y0 = (int)roundf(r.y * scale), y1 = (int)roundf((r.y + r.h) * scale);
  window_surface_t *surf = window_surface(get_draw_surface((window_t *)root));
  return R(x0, (surf ? surf->h : 0) - y1, x1 - x0, y1 - y0);
}

static void set_scissor_cached(irect16_t const *r) {
  if (r) R_SetScissor(r->x, r->y, r->w, r->h);
}

// Returns true if win is the root window that currently "owns" keyboard focus
// (either win itself is focused, or one of its descendants is focused).
bool window_has_focus(const window_t *win) {
  return g_ui_runtime.focused && get_root_window(g_ui_runtime.focused) == (window_t *)win;
}

// Forward declarations
extern intptr_t send_message(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
extern void set_projection(int x, int y, int w, int h);

void set_fullscreen(void) {
  if (g_fbo_root) {
    set_viewport_for_fbo(g_fbo_root);
    return;
  }
  int w = ui_get_system_metrics(kSystemMetricScreenWidth);
  int h = ui_get_system_metrics(kSystemMetricScreenHeight);
  set_viewport((irect16_t){0, 0, w, h});
  set_projection(0, 0, w, h);
}

irect16_t get_opengl_rect(irect16_t r) {
  uint32_t ws = axGetSize(NULL);
  float scale_x = (float)LOWORD(ws) * axGetScaling() / (float)MAX(1,ui_get_system_metrics(kSystemMetricScreenWidth));
  float scale_y = (float)HIWORD(ws) * axGetScaling() / (float)MAX(1,ui_get_system_metrics(kSystemMetricScreenHeight));
  
  return (irect16_t){
    (int)(r.x * scale_x),
    (int)((ui_get_system_metrics(kSystemMetricScreenHeight) - r.y - r.h) * scale_y), // flip Y
    (int)(r.w * scale_x),
    (int)(r.h * scale_y)
  };
}

// Get titlebar height
int window_caption_height(window_t const *win) {
  return (win && (win->flags & WINDOW_TOOLWINDOW)) ? (FONT_SIZE + 5) : ui_px("Window::titlebar", "height");
}

bool caption_merged_into_toolbar(flags_t flags) {
  return (flags & (WINDOW_TOOLBAR | WINDOW_TITLETOOLBAR)) == (WINDOW_TOOLBAR | WINDOW_TITLETOOLBAR);
}

int caption_extent(flags_t flags) {
  if ((flags & WINDOW_NOTITLE) || caption_merged_into_toolbar(flags)) return 0;
  return (flags & WINDOW_TOOLWINDOW) ? (FONT_SIZE + 5) : ui_px("Window::titlebar", "height");
}

caption_layout_t caption_layout(irect16_t caption, bool closable, bool maximizable) {
  caption_layout_t at = {{0}};
  bool leading = ui_keyword_is("Window::titlebar", "flex-direction", "row-reverse");
  irect16_t rest = caption;
  int span = 0;
  if (closable) {
    at.close = leading ? rect_split_left(rest, rest.h) : rect_split_right(rest, rest.h);
    rest = leading ? rect_trim_left(rest, at.close.w) : rect_trim_right(rest, at.close.w);
    span += at.close.w;
  }
  if (maximizable) {
    at.maximize = leading ? rect_split_left(rest, rest.h) : rect_split_right(rest, rest.h);
    rest = leading ? rect_trim_left(rest, at.maximize.w) : rect_trim_right(rest, at.maximize.w);
    span += at.maximize.w;
  }
  int pad_left = ui_px("Window::caption", "padding-left"), pad_right = ui_px("Window::caption", "padding-right");
  at.title = leading ? rect_trim_right(rect_trim_left(rest, pad_left), MAX(span, pad_right))
                     : rect_trim_left(rect_trim_right(rest, pad_right), pad_left);
  return at;
}

int titlebar_height(window_t const *win) {
  int t = caption_extent(win->flags);
  if (win->flags & WINDOW_TOOLBAR) {
    t = toolbar_content_offset(win) + toolbar_effective_item_height(win) + 2 * toolbar_effective_padding(win);
  }
  return t;
}

static ipoint16_t window_origin_in_root(window_t const *win) {
  ipoint16_t p = {0, 0};
  for (window_t const *w = win; w && w->parent; w = w->parent) {
    p.x += w->frame.x;
    p.y += w->frame.y + titlebar_height(w->parent);
  }
  return p;
}

// Get statusbar height
int statusbar_height(window_t const *win) {
  int s = 0;
  if (win->flags&WINDOW_STATUSBAR) {
    s += STATUSBAR_HEIGHT;
  }
  return s;
}

void draw_wire_rect(irect16_t r, int expand, uint32_t col) {
  fill_rect(col, R(r.x-expand, r.y-expand, r.w+2*expand, 1));
  fill_rect(col, R(r.x-expand, r.y-expand, 1, r.h+2*expand));
  fill_rect(col, R(r.x + r.w - 1 + expand, r.y-expand, 1, r.h+2*expand));
  fill_rect(col, R(r.x-expand, r.y + r.h - 1 + expand, r.w+2*expand, 1));
}

// Draw focused border
void draw_focused(irect16_t r) {
  draw_wire_rect(r, 1, get_sys_color(brAccent));
}

// Draw button background — routed through the active theme.
// dx/dy were unused press-offset params; kept for ABI compatibility.
void draw_button(irect16_t r, int dx, int dy, bool pressed) {
  (void)dx; (void)dy;
  ctrl_state_t state = pressed ? CTRL_PRESSED : CTRL_NORMAL;
  theme_draw(THEME_PART_BUTTON, r, state);
}

// Draw window panel — border/grip via theme, fill guarded by WINDOW_NOFILL.
void draw_panel(window_t const *win) {
  irect16_t r = R(0, 0, win->frame.w, win->frame.h);
  if (window_is_maximized(win)) {
    if (!(win->flags & WINDOW_NOFILL)) fill_rect(get_sys_color(brControlBg), r);
    return;
  }
  theme_draw((win->flags & WINDOW_NOFILL) ? THEME_PART_PANEL_BORDER : THEME_PART_PANEL,
             r, CTRL_NORMAL);
  if (!(win->flags & WINDOW_NORESIZE)) theme_draw(THEME_PART_RESIZE_GRIP, r, CTRL_NORMAL);
}

// Draw a theme icon centred inside rect r.
void draw_theme_icon_in_rect(int id, irect16_t r, uint32_t col) {
  int size = (id == THEME_ICON_CLOSE || id == THEME_ICON_MAXIMIZE || id == THEME_ICON_RESTORE)
    ? MIN(ui_px("Toolbar.compact", "--icon-size"), MIN(r.w, r.h)) : THEME_ICON_SIZE;
  irect16_t icon = rect_center(r, size, size);
  draw_theme_icon(id, icon.x, icon.y, size, col);
}

// Draw window controls (titlebar + close button).
void draw_window_controls(window_t *win) {
  irect16_t r = R(0, 0, win->frame.w, win->frame.h);
  int caption_h = window_caption_height(win);
  theme_paint_window_chrome(rect_split_top(r, caption_h),
                                  rect_split_top(r, caption_h), win->title,
                                  (window_has_focus(win) ? CTRL_FOCUSED : CTRL_NORMAL) |
                                  ((win->flags & WINDOW_NOCLOSE) ? CTRL_NO_CLOSE : 0),
                                  ((win->flags & WINDOW_MAXIMIZEBOX) != 0) && !win->parent && !(win->flags & (WINDOW_NORESIZE | WINDOW_DIALOG | WINDOW_ALWAYSINBACK | WINDOW_ALWAYSONTOP)));
}

// Draw status bar
// When WINDOW_HSCROLL is also set and the horizontal bar is visible, the row
// is shared: status text occupies the left 20 % and the scrollbar the rest.
void draw_statusbar(window_t *win, const char *text) {
  if (!(win->flags&WINDOW_STATUSBAR)) return;

  irect16_t r = R(0, 0, win->frame.w, win->frame.h);
  int s = statusbar_height(win);
  irect16_t row = rect_split_bottom(r, s);  // the statusbar row at the bottom of the frame

  bool has_h = (win->flags & WINDOW_HSCROLL) && win->hscroll.visible;
  int split_x = has_h ? SB_STATUS_SPLIT_X(r.w) : r.w;

  set_scissor_fbo(get_root_window(win), row);
  theme_draw(THEME_PART_STATUSBAR, row, CTRL_NORMAL);
  irect16_t text_area = rect_split_left(row, split_x);
  set_scissor_fbo(get_root_window(win), text_area);
  theme_draw_statusbar_text(text_area, text);
  set_scissor_fbo(get_root_window(win), r);

  if (has_h) {
    scrollbar_draw_statusbar_merged_hscroll(win, row, split_x);
  }
}

// Set OpenGL viewport for window
void set_viewport(irect16_t frame) {
  if (!g_ui_runtime.running) return;
  if (g_fbo_root) {
    // FBO callers use root-local, top-left coordinates.
    irect16_t r = fbo_rect(g_fbo_root, frame);
    R_SetViewport(r.x, r.y, r.w, r.h);
    R_SetScissor(r.x, r.y, r.w, r.h);
    return;
  }
  irect16_t ogl_rect = get_opengl_rect(frame);
  
  R_SetViewport(ogl_rect.x, ogl_rect.y, ogl_rect.w, ogl_rect.h);
  set_scissor_cached(&ogl_rect);
}

// r in win's client coordinates as framebuffer pixels (GL origin at the bottom left).
static irect16_t clip_gl_rect(window_t const *win, irect16_t r) {
  if (g_fbo_root) {
    ipoint16_t origin = win ? window_origin_in_root(win) : (ipoint16_t){0, 0};
    return fbo_rect(g_fbo_root, rect_offset(r, origin.x, origin.y));
  }
  return get_opengl_rect(win ? rect_offset(r, window_screen_x(win), window_screen_y(win)) : r);
}

// A rounded clip on top of the rectangular one: every UI draw is cut to the
// rounded rectangle r (win's client coordinates) until it is cleared with a
// radius of 0. Content that scrolls under the corners is clipped by the same
// silhouette the frame draws, so nothing leaks past it.
void set_clip_rounded_rect(window_t const *win, irect16_t r, int radius) {
  if (!g_ui_runtime.running) return;
  if (radius <= 0 || r.w <= 0 || r.h <= 0) { R_SetClipRoundedRect(0, 0, 0, 0, 0); return; }
  irect16_t gl = clip_gl_rect(win, r);
  R_SetClipRoundedRect(gl.x, gl.y, gl.w, gl.h, radius * ui_surface_scale());
}

void set_clip_rect(window_t const *win, irect16_t r) {
  if (!g_ui_runtime.running) return;
  if (g_fbo_root) {
    ipoint16_t origin = win ? window_origin_in_root(win) : (ipoint16_t){0, 0};
    irect16_t local = rect_offset(r, origin.x, origin.y);
    irect16_t clip = fbo_rect(g_fbo_root, local);
    R_SetScissor(clip.x, clip.y, clip.w, clip.h);
    return;
  }
  irect16_t absolute = win
                     ? rect_offset(r, window_screen_x(win), window_screen_y(win))
                     : r;
  irect16_t ogl_rect = get_opengl_rect(absolute);
  set_scissor_cached(&ogl_rect);
}

// Set viewport and projection for rendering into a root window's FBO.
// The FBO is sized in physical pixels (logical × scale), but drawing
// coordinates are logical.  The projection maps logical coords → physical
// FBO pixels, with Y flipped so logical y=0 (top) maps to FBO y=0 (top).
void set_viewport_for_fbo(window_t *root) {
  if (!g_ui_runtime.running || !root) return;
  g_fbo_root = root;
  window_surface_t *surf = window_surface(get_draw_surface(root));
  if (!surf) return;
  int w = surf->w;
  int h = surf->h;
  if (w <= 0 || h <= 0) return;
  ipoint16_t origin = draw_surface_origin(root);
  float scale = ui_surface_scale();
  R_SetViewport(-(int)roundf(origin.x * scale), h - ui_surface_px(root->frame.h) + (int)roundf(origin.y * scale),
                ui_surface_px(root->frame.w), ui_surface_px(root->frame.h));
  R_DisableScissor();
  set_projection(0, 0, root->frame.w, root->frame.h);
}

// Set an FBO scissor using root-local, top-left logical coordinates.
void set_scissor_fbo(window_t const *root, irect16_t r) {
  if (!g_ui_runtime.running || !root) return;
  irect16_t clip = fbo_rect(root, r);
  R_SetScissor(clip.x, clip.y, clip.w, clip.h);
}

// ── Stencil no-ops (kept for API compat, superseded by FBO compositing) ───
void ui_set_stencil_for_window(uint32_t id) { (void)id; }
void ui_set_stencil_for_root_window(uint32_t id) { (void)id; }

// Fill a rectangle with a solid color
void fill_rect(uint32_t color, irect16_t r) {
  extern uint32_t ui_white_texture;
  if (!g_ui_runtime.running) return;
  // Pass color via tint+alpha uniforms — the white texture stays constant white,
  // no glTexSubImage2D needed.  draw_sprite_region unpacks RGBA from color and
  // sets the tint and alpha uniforms so the shader outputs the desired color.
  draw_sprite_region((int)ui_white_texture, r, NULL, color, 0);
}

void fill_rounded_rect(uint32_t color, irect16_t r, int radius) {
  extern uint32_t ui_white_texture;
  if (!g_ui_runtime.running || r.w <= 0 || r.h <= 0) return;
  if (radius <= 0) { fill_rect(color, r); return; }
  float scale = MAX(1.0f, axGetScaling());
  render_rounded_rect(ui_white_texture, r, (int)(r.w * scale + 0.5f),
                      (int)(r.h * scale + 0.5f), radius * scale, 1.0f, color);
}

void fill_rounded_rect_bands(uint32_t color, irect16_t r, int radius, int band_width, int offset) {
  if (band_width <= 0) {
    fprintf(stderr, "[draw] rounded bands rejected width=%d offset=%d rect=%d,%d,%d,%d\n",
            band_width, offset, r.x, r.y, r.w, r.h);
    fflush(stderr);
    return;
  }
  if (!g_ui_runtime.running || r.w <= 0 || r.h <= 0) return;
  float scale = ui_surface_scale();
  isize16_t size = {(int)(r.w * scale + 0.5f), (int)(r.h * scale + 0.5f)};
  render_rounded_rect_bands(r, size, radius * scale, color, band_width * scale, offset * scale);
}

void fill_border_sides(irect16_t r, const int widths[4], const uint32_t colors[4]) {
  if (!g_ui_runtime.running || r.w <= 0 || r.h <= 0 || !widths || !colors) return;
  float scale = ui_surface_scale();
  isize16_t size = {(int)(r.w * scale + 0.5f), (int)(r.h * scale + 0.5f)};
  float w[4];
  for (int i = 0; i < 4; i++) w[i] = MAX(0, widths[i]) * scale;
  render_border_sides(r, size, w, colors);
}

static irect16_t bubble_body_rect(irect16_t r, tooltip_tail_side_t side, const char *selector, bool speech) {
  r = rect_inset(r, ui_px(selector, "--shadow-size"));
  int length = ui_px(selector, speech ? "--tail-length" : "--tail-size");
  switch (side) {
    case TOOLTIP_TAIL_TOP:    return rect_trim_top(r, length);
    case TOOLTIP_TAIL_BOTTOM: return rect_trim_bottom(r, length);
    case TOOLTIP_TAIL_LEFT:   return rect_trim_left(r, length);
    case TOOLTIP_TAIL_RIGHT:  return rect_trim_right(r, length);
  }
  fprintf(stderr, "[draw] invalid bubble tail side=%d\n", side);
  fflush(stderr);
  return r;
}

irect16_t tooltip_bubble_body_rect(irect16_t r, tooltip_tail_side_t side) {
  return bubble_body_rect(r, side, "Tooltip", false);
}

irect16_t speech_bubble_body_rect(irect16_t r, tooltip_tail_side_t side) {
  return speech_bubble_body_rect_in(NULL, r, side);
}

irect16_t speech_bubble_body_rect_in(const window_t *win, irect16_t r, tooltip_tail_side_t side) {
  return bubble_body_rect(r, side, ui_selector(win, "SpeechBubble"), true);
}

static void draw_bubble(irect16_t r, int tail_offset, tooltip_tail_side_t side, const char *selector, bool speech) {
  int pad = ui_px(selector, "--shadow-size");
  int radius = ui_radius(selector);
  int length = ui_px(selector, speech ? "--tail-length" : "--tail-size");
  float scale = ui_surface_scale();
  isize16_t size = { (int)((r.w - 2 * pad) * scale), (int)((r.h - 2 * pad) * scale) };
  if (size.w <= 0 || size.h <= 0) return;
  irect16_t body = bubble_body_rect(r, side, selector, speech);
  if (body.w <= 0 || body.h <= 0) return;
  ui_shadow_t shadow = ui_shadow(selector, "box-shadow");
  draw_rect_shadow(body, radius, shadow.blur, shadow.offset, shadow.color);
  render_bubble(r, size, radius * scale, length * scale,
                (tail_offset - pad) * scale, pad * scale, side,
                speech ? ui_color(selector, "background") : get_sys_color(brTooltipBackground),
                speech ? ui_color(selector, "border-color") : 0, speech ? scale : 0,
                speech ? ui_px(selector, "--tail-width") * scale : 0);
}

void draw_tooltip_bubble(irect16_t r, int tail_offset, tooltip_tail_side_t side) {
  draw_bubble(r, tail_offset, side, "Tooltip", false);
}

void draw_speech_bubble(irect16_t r, int tail_offset, tooltip_tail_side_t side) {
  draw_speech_bubble_in(NULL, r, tail_offset, side);
}

void draw_speech_bubble_in(const window_t *win, irect16_t r, int tail_offset, tooltip_tail_side_t side) {
  draw_bubble(r, tail_offset, side, ui_selector(win, "SpeechBubble"), true);
}

void draw_command_link(irect16_t r, const char *text, ctrl_state_t state, uint32_t ink) {
  if (!g_ui_runtime.running || r.w <= 0 || r.h <= 0) return;
  int size = ui_px("CommandLink", "--bullet-size"), gap = ui_px("CommandLink", "gap");
  int press = (state & CTRL_PRESSED) && !(state & CTRL_DISABLED) ? ui_px("Button", "--press-offset") : 0;
  irect16_t row = rect_offset(rect_inset_xy(r, 0, ui_px("CommandLink", "padding-top")), press, press);
  irect16_t bullet = rect_center(rect_split_left(row, size), size, size);
  irect16_t label = rect_trim_left(row, size + gap);
  uint32_t dot = get_sys_color(state & CTRL_DISABLED ? brTextDisabled : brAccent);
  if (state & CTRL_DISABLED) ink = get_sys_color(brTextDisabled);
  fill_rounded_rect(dot, bullet, size / 2);
  int line = text_char_height("CommandLink"), y = label.y + (label.h - line) / 2;
  draw_text_ellipsized("CommandLink", text, label.x, y, label.w, ink);
  if ((state & CTRL_HOVER) && !(state & CTRL_DISABLED))
    fill_rect(ink, R(label.x, y + line, MIN(text_strwidth("CommandLink", text), label.w), 1));
  if (state & CTRL_FOCUSED) draw_sel_rect(r);
}

void fill_gradient_rounded_rect(uint32_t top, uint32_t bottom, irect16_t r, int radius) {
  extern uint32_t ui_white_texture;
  if (!g_ui_runtime.running || r.w <= 0 || r.h <= 0) return;
  float scale = MAX(1.0f, axGetScaling());
  render_rounded_rect_gradient(ui_white_texture, r, (int)(r.w * scale + 0.5f),
                               (int)(r.h * scale + 0.5f), MAX(0, radius) * scale, top, bottom);
}

void fill_gradient_rounded_top_rect(uint32_t top, uint32_t bottom, irect16_t r, int radius) {
  extern uint32_t ui_white_texture;
  if (!g_ui_runtime.running || r.w <= 0 || r.h <= 0) return;
  float scale = MAX(1.0f, axGetScaling());
  render_rounded_top_rect_gradient(ui_white_texture, r, (int)(r.w * scale + 0.5f),
                                   (int)(r.h * scale + 0.5f), MAX(0, radius) * scale, top, bottom);
}

// Ramps for multi-stop gradients, baked once per distinct set of stops.
#define RAMP_WIDTH 256
#define RAMP_CACHE 32
static struct { gradient_stops_t stops; uint32_t tex; } g_ramps[RAMP_CACHE];
static unsigned g_ramp_next;

static uint32_t lerp_color(uint32_t a, uint32_t b, float t) {
  uint32_t out = 0;
  for (int shift = 0; shift < 32; shift += 8) {
    float ca = (float)((a >> shift) & 255), cb = (float)((b >> shift) & 255);
    out |= (uint32_t)(ca + (cb - ca) * t + 0.5f) << shift;
  }
  return out;
}

static uint32_t gradient_ramp(const gradient_stops_t *g) {
  for (int i = 0; i < RAMP_CACHE; i++)
    if (g_ramps[i].tex && !memcmp(&g_ramps[i].stops, g, sizeof(*g))) return g_ramps[i].tex;
  uint32_t px[RAMP_WIDTH];   // 0xAABBGGRR: R, G, B, A bytes in memory, straight alpha
  for (int x = 0; x < RAMP_WIDTH; x++) {
    float t = (float)x / (RAMP_WIDTH - 1);
    uint32_t c = g->color[g->count - 1];
    if (t <= g->pos[0]) c = g->color[0];
    else for (int i = 0; i + 1 < g->count; i++) {
      if (t > g->pos[i + 1]) continue;
      float span = g->pos[i + 1] - g->pos[i];
      c = lerp_color(g->color[i], g->color[i + 1], span > 0 ? (t - g->pos[i]) / span : 1.0f);
      break;
    }
    px[x] = c;
  }
  unsigned slot = g_ramp_next++ % RAMP_CACHE;
  if (g_ramps[slot].tex) R_DeleteTexture(g_ramps[slot].tex);
  g_ramps[slot].stops = *g;
  g_ramps[slot].tex = R_CreateTextureSRGBA8(RAMP_WIDTH, 1, px, R_FILTER_LINEAR, R_WRAP_CLAMP);
  if (!g_ramps[slot].tex) {
    fprintf(stderr, "[draw] gradient ramp allocation failed stops=%d\n", g->count);
    fflush(stderr);
  }
  return g_ramps[slot].tex;
}

void shutdown_gradient_ramps(void) {
  for (int i = 0; i < RAMP_CACHE; i++) SAFE_DELETE(g_ramps[i].tex, R_DeleteTexture);
}

void fill_gradient_stops_rect(const gradient_stops_t *g, irect16_t r, int radius, bool top_only) {
  if (!g_ui_runtime.running || r.w <= 0 || r.h <= 0) return;
  if (!g || g->count < 2 || g->count > GRADIENT_MAX_STOPS) {
    fprintf(stderr, "[draw] gradient rejected stops=%d (want 2..%d)\n", g ? g->count : 0, GRADIENT_MAX_STOPS);
    fflush(stderr);
    return;
  }
  uint32_t ramp = gradient_ramp(g);
  if (!ramp) return;
  float scale = MAX(1.0f, axGetScaling());
  render_rounded_rect_ramp((int)ramp, RAMP_WIDTH, r, (int)(r.w * scale + 0.5f), (int)(r.h * scale + 0.5f),
                           MAX(0, radius) * scale, top_only);
}

void stroke_rounded_rect(uint32_t color, irect16_t r, int radius, int thickness) {
  extern uint32_t ui_white_texture;
  if (!g_ui_runtime.running || r.w <= 0 || r.h <= 0 || thickness <= 0) return;
  float scale = MAX(1.0f, axGetScaling());
  render_rounded_rect_stroke(ui_white_texture, r, (int)(r.w * scale + 0.5f),
                             (int)(r.h * scale + 0.5f), MAX(0, radius) * scale, 1.0f, color,
                             thickness * scale);
}

void fill_rounded_rect_edged(uint32_t color, irect16_t r, int radius, uint32_t edge_color, int edge_width) {
  extern uint32_t ui_white_texture;
  if (!g_ui_runtime.running || r.w <= 0 || r.h <= 0 || edge_width <= 0) return;
  float scale = MAX(1.0f, axGetScaling());
  render_rounded_rect_edged(ui_white_texture, r, (int)(r.w * scale + 0.5f), (int)(r.h * scale + 0.5f),
                            MAX(0, radius) * scale, 1.0f, color, edge_color, edge_width * scale);
}

static int status_badge_icon_width(const char *icon) {
  return icon && icon[0] ? ui_px("Badge::icon", "width") + ui_px("Badge::icon", "margin-right") : 0;
}

int measure_status_badge(const char *text, const char *icon) {
  return text_strwidth("Badge", text) + 2 * ui_px("Badge", "padding-left") + status_badge_icon_width(icon);
}

// The pill is the Badge box, the icon the Badge::icon part's fill and the text its colour: the sheet
// derives all three from the instance's --tone.
void draw_status_badge(const window_t *win, irect16_t r, const char *text, const char *icon, const ui_style_vars_t *vars) {
  draw_status_badge_in(win, r, text, icon, vars, CTRL_NORMAL);
}

// CTRL_SELECTED is Badge:checked: a pill on a selected row re-tones itself for the selection's face.
void draw_status_badge_in(const window_t *win, irect16_t r, const char *text, const char *icon, const ui_style_vars_t *vars, ctrl_state_t state) {
  if (r.w <= 0 || r.h <= 0) return;
  if (!vars) vars = window_style_vars(win);
  theme_draw_with(win, vars, THEME_PART_BADGE, r, state);
  int icon_w = status_badge_icon_width(icon);
  irect16_t content = rect_inset_xy(r, ui_px("Badge", "padding-left"), 0);
  sysicon_resolved_t glyph;
  if (icon_w && sysicon_resolve_size(icon, ui_px("Badge::icon", "width"), &glyph)) {
    irect16_t at = rect_center(rect_split_left(content, ui_px("Badge::icon", "width")), glyph.w, glyph.h);
    draw_sprite_region((int)glyph.tex, at, UV_RECT(glyph.u0, glyph.v0, glyph.u1, glyph.v1),
                       theme_fill_with(win, vars, THEME_PART_BADGE_ICON, state), 0);
  }
  irect16_t label = rect_trim_left(content, icon_w);
  draw_text_clipped("Badge", text, &label, theme_foreground_with(win, vars, THEME_PART_BADGE, state), TEXT_ALIGN_CENTER);
}

void draw_badge_ex(ui_font_t font, const char *text, irect16_t r, uint32_t text_color, uint32_t background_color) {
  if (r.w <= 0 || r.h <= 0) return;
  fill_rounded_rect(background_color, r, MIN(ui_radius("Badge.chip"), MIN(r.w, r.h) / 2));
  draw_text_clipped(font, text, &r, text_color, TEXT_ALIGN_CENTER);
}

static void color_to_params(uint32_t color, ui_render_effect_params_t *params, int base) {
  if (!params) return;
  params->f[base + 0] = (float)((color      ) & 0xFF) / 255.0f;
  params->f[base + 1] = (float)((color >>  8) & 0xFF) / 255.0f;
  params->f[base + 2] = (float)((color >> 16) & 0xFF) / 255.0f;
  params->f[base + 3] = (float)((color >> 24) & 0xFF) / 255.0f;
}

void draw_gradient_rect(irect16_t r, uint32_t left_color, uint32_t right_color) {
  extern uint32_t ui_white_texture;
  if (!g_ui_runtime.running || r.w < 1 || r.h < 1) return;

  ui_render_effect_params_t params = {{0}};
  color_to_params(left_color, &params, 0);
  color_to_params(right_color, &params, 4);
  draw_rect_gradient(ui_white_texture, r.x, r.y, r.w, r.h, &params);
}

void draw_grid_cursor(irect16_t cell, const char *selector, uint32_t accent) {
  if (!g_ui_runtime.running || cell.w <= 0 || cell.h <= 0) return;
  int width = MIN(ui_px(selector, "--cursor-width"), MIN(cell.w, cell.h) / 3);
  int reach = MIN(ui_px(selector, "--cursor-reach"), cell.h / 2);
  if (width <= 0 || reach <= 0) return;
  uint32_t glow = color_with_alpha(accent, 0x94), clear = color_with_alpha(accent, 0);
  uint32_t tip = color_with_alpha(accent, 0x46);
  irect16_t bounds = rect_inset(cell, -reach);
  irect16_t left = rect_split_left(rect_inset_xy(cell, -reach, 0), reach);
  irect16_t top = rect_split_top(rect_inset_xy(cell, 0, -reach), reach);
  draw_gradient_rect(left, clear, glow);
  draw_gradient_rect(rect_offset(left, cell.w + reach, 0), glow, clear);
  fill_gradient_rounded_rect(clear, glow, top, 0);
  fill_gradient_rounded_rect(glow, clear, rect_offset(top, 0, cell.h + reach), 0);
  for (int i = 0; i < 2; i++) {
    irect16_t h = R(bounds.x, cell.y + i * (cell.h - width), bounds.w, width);
    irect16_t v = R(cell.x + i * (cell.w - width), bounds.y, width, bounds.h);
    draw_gradient_rect(rect_split_left(h, reach), tip, accent);
    draw_gradient_rect(rect_split_right(h, reach), accent, tip);
    fill_gradient_rounded_rect(tip, accent, rect_split_top(v, reach), 0);
    fill_gradient_rounded_rect(accent, tip, rect_split_bottom(v, reach), 0);
  }
  // Keep the frame legible on a filled cell of the same colour as the glow.
  stroke_rounded_rect(ui_color(selector, "--cursor-contrast"), rect_inset(cell, width), 0, 1);
  stroke_rounded_rect(color_mix(accent, ui_color(selector, "--cursor-light"), 0xb0), cell, 0, width);
}

// Draw a dashed selection-outline rectangle using 4 tiled draw calls instead of
// one fill_rect per dash segment.  The 4x4 checker texture is sampled with tiled
// UVs so that the first row/column produces a B,B,W,W repeating dash regardless
// of the selection size, keeping the GL call count constant (O(1)).
void draw_sel_rect(irect16_t r) {
  extern uint32_t ui_checker_texture;

  if (!g_ui_runtime.running || r.w < 1 || r.h < 1) return;
  int x = r.x;
  int y = r.y;
  int w = r.w;
  int h = r.h;

  // Top edge: tile along U, sample only the first texture row (v 0..0.25)
  draw_sprite_region(ui_checker_texture, R(x, y, w, 1),
                     UV_RECT(0.0f, 0.0f, (float)w / 4.0f, 0.25f),
                     0xFFFFFFFF, 0);
  // Bottom edge
  draw_sprite_region(ui_checker_texture, R(x, y + h - 1, w, 1),
                     UV_RECT(0.0f, 0.0f, (float)w / 4.0f, 0.25f),
                     0xFFFFFFFF, 0);
  if (h > 2) {
    // Left edge (skip corners already drawn above): tile along V, sample col 0 (u 0..0.25)
    draw_sprite_region(ui_checker_texture, R(x, y + 1, 1, h - 2),
                       UV_RECT(0.0f, 0.0f, 0.25f, (float)(h - 2) / 4.0f),
                       0xFFFFFFFF, 0);
    // Right edge
    draw_sprite_region(ui_checker_texture, R(x + w - 1, y + 1, 1, h - 2),
                       UV_RECT(0.0f, 0.0f, 0.25f, (float)(h - 2) / 4.0f),
                       0xFFFFFFFF, 0);
  }
}

void draw_theme_icon(int id, int x, int y, int size, uint32_t col) {
  static const char *names[THEME_ICON_COUNT] = {
    "lucide-x", "lucide-chevron-up", "lucide-chevron-down", "lucide-chevrons-up-down",
    "lucide-check", "lucide-chevron-up", "lucide-chevron-right", "lucide-chevron-down",
    "lucide-chevron-left", "lucide-grip", "lucide-arrow-up", "lucide-copy"
  };
  if (id < 0 || id >= THEME_ICON_COUNT || size <= 0) {
    fprintf(stderr, "[draw] invalid theme icon id=%d size=%d\n", id, size);
    fflush(stderr);
    return;
  }
  sysicon_resolved_t icon;
  if (!sysicon_resolve(names[id], &icon)) return;
  draw_sprite_region((int)icon.tex, R(x, y, size, size),
                     UV_RECT(icon.u0, icon.v0, icon.u1, icon.v1), col, 0);
}

void draw_icon8(int icon, int x, int y, uint32_t col) {
  draw_theme_icon(icon, x, y, THEME_ICON_SIZE, col);
}

void draw_icon8_clipped(int icon, irect16_t rect, uint32_t col) {
  draw_theme_icon(icon,
                  rect.x + (rect.w - THEME_ICON_SIZE) / 2,
                  rect.y + (rect.h - THEME_ICON_SIZE) / 2,
                  THEME_ICON_SIZE, col);
}

void draw_sysicon(const char *name, int x, int y, int size, uint32_t col) {
  if (!name || !name[0] || size <= 0) return;
  sysicon_resolved_t r;
  if (!sysicon_resolve(name, &r)) return;
  draw_sprite_region((int)r.tex, R(x, y, size, size),
                     UV_RECT(r.u0, r.v0, r.u1, r.v1), col, 0);
}

void draw_checkerboard(irect16_t r, int square_px) {
  extern uint32_t ui_transparency_checker_texture;
  if (!g_ui_runtime.running || r.w < 1 || r.h < 1 || square_px < 1) return;
  if (ui_transparency_checker_texture == 0) return;
  float uv_x = (float)r.w / (float)(square_px * 2);
  float uv_y = (float)r.h / (float)(square_px * 2);
  draw_sprite_region(ui_transparency_checker_texture, r,
                     UV_RECT(0.0f, 0.0f, uv_x, uv_y),
                     0xFFFFFFFF, 0);
}

static void composite_border(const R_CompositeLayer *layer) {
  window_t *w = layer->user;
  theme_draw(THEME_PART_WINDOW_BORDER, layer->frame, window_has_focus(w) ? CTRL_FOCUSED : CTRL_NORMAL);
}

// Describe every visible root window's surface to the compositor. Appearance (corners, shadow,
// border) comes from the window's composition attributes, never from per-case tests here.
void composite_root_windows(void) {
  if (!g_ui_runtime.running) return;
  g_fbo_root = NULL;
  static R_CompositeLayer *layers;
  static int capacity;
  int count = 0;
  for (window_t *w = g_ui_runtime.windows; w; w = w->next) {
    if (!window_has_state(w, WINDOW_STATE_VISIBLE)) continue;
    window_surface_t *surf = window_surface(w);
    if (!surf || !surf->tex) continue;
    if (count == capacity) {
      int grown = capacity ? capacity * 2 : 16;
      R_CompositeLayer *p = realloc(layers, (size_t)grown * sizeof(*p));
      if (!p) {
        fprintf(stderr, "[draw] composite layer allocation failed count=%d\n", grown);
        fflush(stderr);
        break;
      }
      layers = p;
      capacity = grown;
    }
    layers[count++] = (R_CompositeLayer){
      .tex = surf->tex, .w = surf->w, .h = surf->h, .frame = w->frame,
      .clipped = w->mdi_client != NULL,
      .clip = w->mdi_client ? mdi_client_screen_rect(w->mdi_client) : R(0, 0, 0, 0),
      .corner_radius = (float)window_composition_attr(w, WCA_CORNERS) * axGetScaling(),
      .shadow = window_composition_attr(w, WCA_SHADOW) != 0,
      .shadow_radius = (float)ui_radius("Window"), .shadow_blur = (float)ui_shadow("Window", "box-shadow").blur,
      .shadow_offset = ui_shadow("Window", "box-shadow").offset, .shadow_color = ui_shadow("Window", "box-shadow").color,
      .overlay_color = window_is_modal_blocked(w) ? get_sys_color(brModalOverlay) : 0,
      .border = window_composition_attr(w, WCA_BORDER) != 0, .user = w,
    };
  }
  R_Composite(layers, count, get_sys_color(brPanelDarker),
              ui_get_system_metrics(kSystemMetricScreenWidth), ui_get_system_metrics(kSystemMetricScreenHeight),
              composite_border);
}
