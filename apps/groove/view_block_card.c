#include "groove.h"

#define CARD_SLOP 5
#define CARD_LABEL_PADDING 4
#define CARD_LABEL_FONT "Caption"

#define CLIP_ICON(name) { "phosphor-" name, "phosphor-" name "-fill" }
static const char *const kClipIcons[CAT_COUNT][2] = {
  [CAT_DRUMS]     = CLIP_ICON("waveform"),
  [CAT_KICK]      = CLIP_ICON("speaker-high"),
  [CAT_SNARE]     = CLIP_ICON("crosshair"),
  [CAT_HAT]       = CLIP_ICON("music-notes-simple"),
  [CAT_CLAP]      = CLIP_ICON("hands-clapping"),
  [CAT_CYMBAL]    = CLIP_ICON("bell-ringing"),
  [CAT_PERC]      = CLIP_ICON("timer"),
  [CAT_FILL]      = CLIP_ICON("wave-sawtooth"),
  [CAT_BASS]      = CLIP_ICON("speaker-hifi"),
  [CAT_KEYS]      = CLIP_ICON("piano-keys"),
  [CAT_ORGAN]     = CLIP_ICON("sliders"),
  [CAT_GUITAR]    = CLIP_ICON("guitar"),
  [CAT_SYNTH]     = CLIP_ICON("wave-sine"),
  [CAT_PAD]       = CLIP_ICON("squares-four"),
  [CAT_STAB]      = CLIP_ICON("lightning"),
  [CAT_VOX]       = CLIP_ICON("microphone"),
  [CAT_SCRATCH]   = CLIP_ICON("vinyl-record"),
  [CAT_FX]        = CLIP_ICON("sparkle"),
  [CAT_RECORDING] = CLIP_ICON("record"),
};
#undef CLIP_ICON

typedef struct {
  int block;
  ctrl_state_t state;
  ipoint16_t press;
  bool down, hover;
} block_card_t;

static void card_screen(window_t *win, int mx, int my, int *sx, int *sy) {
  *sx = window_screen_x(win) + mx;
  *sy = window_screen_y(win) + my;
}

// Cards scrolled out of their parent do not ask for a waveform.
static bool card_on_screen(const window_t *win) {
  const window_t *viewport = win->parent;
  irect16_t frame = win->frame;
  if (g_app && g_app->bin && win->parent && win->parent->parent == g_app->bin) {
    frame = rect_offset(frame, win->parent->frame.x, win->parent->frame.y);
    viewport = g_app->bin;
  }
  irect16_t view = get_client_rect((window_t *)viewport);
  return frame.x < view.w && frame.x + frame.w > 0 && frame.y < view.h && frame.y + frame.h > 0;
}

static void paint_card_title(const block_t *b, irect16_t title, int visible_right, int radius, uint32_t ink, bool selected) {
  title.w = MIN(title.w, visible_right - title.x);
  irect16_t label = rect_inset_xy(title, MAX(radius, CARD_LABEL_PADDING), 0);
  int text_h = text_char_height(CARD_LABEL_FONT);
  int icon_size = MIN(title.h, text_h);
  if (label.w < icon_size || title.h < text_h) return;

  category_t category = b->cat >= 0 && b->cat < CAT_COUNT ? b->cat : CAT_DRUMS;
  irect16_t icon = rect_center(rect_split_left(label, icon_size), icon_size, icon_size);
  draw_sysicon(kClipIcons[category][selected], icon.x, icon.y, icon_size, ink);
  label = rect_trim_left(label, icon_size + CARD_LABEL_PADDING);
  if (b->variant) {
    char variant[8];
    snprintf(variant, sizeof(variant), "%u", b->variant);
    int tag_w = MAX(text_h, text_strwidth(CARD_LABEL_FONT, variant) + 2 * CARD_LABEL_PADDING);
    if (label.w >= tag_w + 3 * text_h) {
      irect16_t badge = rect_center(rect_split_right(label, tag_w), tag_w, text_h);
      draw_badge_ex(CARD_LABEL_FONT, variant, badge, ink, get_sys_color(brPanelDark));
      label = rect_trim_right(label, tag_w + CARD_LABEL_PADDING);
    }
  }
  label = rect_center(label, label.w, text_h);
  if (label.w > 0) draw_text_ellipsized(CARD_LABEL_FONT, b->display_name, label.x, label.y, label.w, ink);
}

static int sheet_card_index(window_t *win) {
  int i = 0;
  for (window_t *c = win->parent ? win->parent->children : NULL; c; c = c->next, i++)
    if (c == win) return i;
  return -1;
}

// period > 0 draws the source waveform at its own scale, repeating when the clip is longer.
static void paint_block_card(window_t *win, int block, const block_t *b, irect16_t r, int visible_width, uint32_t color, ctrl_state_t state, int period) {
  uint32_t panel = groove_color(win, "--groove-clip-base", brButtonInner);
  uint32_t body = color_mix(panel, color, 48);
  uint32_t header = color_mix(panel, color, 116);
  uint32_t label_ink = get_sys_color(state & CTRL_DISABLED ? brTextDisabled : brTextNormal);
  ui_style_vars_t surface = {0};
  ui_style_vars_set_color(&surface, "--surface", body);
  theme_draw_with(win, &surface, THEME_PART_CARD_PLASTIC, r, state);
  int source_width = period > 0 ? period : r.w, source_x = r.x;
  r = rect_inset_edges(r, theme_content_insets_in(win, THEME_PART_CARD_PLASTIC, state));
  if (r.w <= 0 || r.h <= 0) return;
  int radius = MAX(0, ui_radius("Card") - ui_px("Card", "--ring-width"));
  irect16_t title = rect_split_top(r, MIN(r.h, text_char_height(CARD_LABEL_FONT) + 5));
  fill_gradient_rounded_top_rect(header, header, title, radius);
  paint_card_title(b, title, source_x + visible_width, radius, label_ink, (state & CTRL_SELECTED) != 0);

  irect16_t wave = rect_inset_xy(rect_trim_top(r, title.h), 0, 1);
  uint32_t ink = color_mix(label_ink, color, 65);
  if (wave.w > 0 && wave.h > 0) {
    int offset = wave.x - source_x;
    if (period > 0) {
      draw_waveform(b, wave, source_width, offset, radius, ink);
      fill_rounded_rect_bands(color_with_alpha(get_sys_color(brPanelDark), 72), wave, radius, source_width, offset);
    } else {
      uint32_t texture = waveform_texture(g_app, block, (ipoint16_t){wave.w, wave.h}, radius, source_width, offset);
      if (texture) draw_sprite_region(texture, wave, NULL, ink, 0);
    }
  }
}

static void paint_tv_block_card(window_t *win, const block_t *b, irect16_t r, ctrl_state_t state) {
  static const char *const colors[CAT_COUNT] = {
    [CAT_DRUMS] = "--tv-loop", [CAT_KICK] = "--tv-drum", [CAT_SNARE] = "--tv-drum",
    [CAT_HAT] = "--tv-drum", [CAT_CLAP] = "--tv-drum", [CAT_CYMBAL] = "--tv-drum",
    [CAT_PERC] = "--tv-drum", [CAT_FILL] = "--tv-drum", [CAT_BASS] = "--tv-bass",
    [CAT_KEYS] = "--tv-synth", [CAT_ORGAN] = "--tv-pad", [CAT_GUITAR] = "--tv-guitar",
    [CAT_SYNTH] = "--tv-synth", [CAT_PAD] = "--tv-pad", [CAT_STAB] = "--tv-stab",
    [CAT_VOX] = "--tv-vox", [CAT_SCRATCH] = "--tv-scratch", [CAT_FX] = "--tv-fx",
    [CAT_RECORDING] = "--tv-samples"
  };
  category_t category = b->cat >= 0 && b->cat < CAT_COUNT ? b->cat : CAT_DRUMS;
  ui_style_vars_t surface = {0};
  ui_style_vars_set_color(&surface, "--surface", groove_color(win, colors[category], brAccent));
  theme_draw_with(win, &surface, THEME_PART_CARD_PLASTIC, r, state);
  int bar_width = clip_cell_size(g_app->sheet, &(block_t){.bars = 1}).x;
  int size = MIN(ui_px(ui_selector(win, "GroovePalette"), "--tv-glyph-size"), MIN(bar_width, r.h));
  if (bar_width <= 0 || size <= 0) return;
  uint32_t ink = groove_color(win, "--tv-ink", brTextNormal);
  for (int x = r.x; x < r.x + r.w; x += bar_width) {
    irect16_t cell = R(x, r.y, MIN(bar_width, r.x + r.w - x), r.h);
    int side = MIN(size, cell.w - 6);
    if (side < 8) continue;
    irect16_t icon = rect_center(cell, side, side);
    draw_sysicon(kClipIcons[category][1], icon.x, icon.y, side, ink);
  }
}

result_t win_block_card(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  if (win->title[0]) {
    switch (msg) {
      case evCreate: case evDestroy: return true;
      case evArrange: return false;
      case evQueryDrag: return DRAG_NONE;
      case evPointerCancel:
        window_set_state(win, WINDOW_STATE_PRESSED, false);
        invalidate_window(win);
        return true;
      case evMeasure: {
        layout_measure_t *m = lparam;
        if (!m) return false;
        if (g_app && g_app->sheet) {
          ipoint16_t size = clip_cell_size(g_app->sheet, &(block_t){.bars = 2});
          m->desired_w = size.x;
          m->desired_h = size.y;
        }
        return true;
      }
      case evPaint: {
        bool pressed = window_has_state(win, WINDOW_STATE_PRESSED);
        bool hover = window_has_state(win, WINDOW_STATE_HOVERED);
        irect16_t r = rect_inset(get_client_rect(win), ui_px("Card", "--shadow-size"));
        fill_rounded_rect(get_sys_color(pressed ? brButtonHover : hover ? brButtonInner : brPanelDark),
                          r, ui_radius("Card"));
        int icon_size = MIN(24, MIN(r.w, r.h) - 4), gap = 8;
        if (icon_size <= 0) return true;
        int text_w = MIN(text_strwidth("Text", win->title), MAX(0, r.w - icon_size - gap - 12));
        irect16_t content = rect_center(r, icon_size + gap + text_w, r.h);
        irect16_t icon = rect_center(rect_split_left(content, icon_size), icon_size, icon_size);
        irect16_t label = rect_center(rect_trim_left(content, icon_size + gap), text_w, text_char_height("Text"));
        uint32_t ink = get_sys_color(window_is_disabled(win) ? brTextDisabled : brTextNormal);
        draw_sysicon("phosphor-plus-bold", icon.x, icon.y, icon_size, ink);
        draw_text_ellipsized("Text", win->title, label.x, label.y, label.w, ink);
        return true;
      }
      default: return win_button(win, msg, wparam, lparam);
    }
  }
  block_card_t *st = win->userdata;
  if (!g_app && msg != evDestroy) return false;
  switch (msg) {
    case evCreate:
      if (!(st = allocate_window_data(win, sizeof(*st)))) {
        fprintf(stderr, "[gr] card allocation failed win=%u\n", (unsigned)win->id);
        fflush(stderr);
        return false;
      }
      st->block = (uintptr_t)lparam > 0x100000u ? -1 : (int)(intptr_t)lparam;
      if (g_app->television) window_set_style(win, NULL, "tv-riff");
      return true;
    case evPaint: {
      const block_t *b = block_get(st->block);
      if (!b) return true;
      bool lit = st->hover && !window_is_lifted(win);
      ctrl_state_t state = st->state | (st->down && !window_is_lifted(win) ? CTRL_PRESSED : lit ? CTRL_HOVER : CTRL_NORMAL);
      if (window_has_state(win, WINDOW_STATE_DISABLED)) state |= CTRL_DISABLED;
      irect16_t r = get_client_rect(win);
      int visible_width = r.w, period = 0;
      if (win->parent == g_app->sheet) {
        int natural_w = clip_cell_size(g_app->sheet, b).x, idx = sheet_card_index(win);
        int bars = MAX(1, b->bars);
        int stored_w = idx >= 0 && idx < g_app->song.nclips
          ? song_clip_ticks(&g_app->song, idx) * natural_w / (bars * GR_TICKS_BAR) : natural_w;
        if (stored_w != natural_w) {
          period = natural_w;
        } else r.w = natural_w; // an overlap crops the full card; the window clips the tail
      }
      if (g_app->television) {
        paint_tv_block_card(win, b, r, state);
        return true;
      }
      if (win->parent && card_on_screen(win)) app_block_peaks(st->block); // a stale overview stays up until the new one is ready
      paint_block_card(win, st->block, b, r, visible_width, category_color(b->cat), state, period);
      return true;
    }
    case grCardSetBlock:
      if (!block_get((int)wparam)) {
        fprintf(stderr, "[gr] card block rejected win=%u block=%u\n", (unsigned)win->id, (unsigned)wparam);
        fflush(stderr);
        return false;
      }
      if (st->block != (int)wparam) { st->block = (int)wparam; invalidate_window(win); }
      return true;
    case grCardSetState:
      if (st->state != (ctrl_state_t)wparam) { st->state = (ctrl_state_t)wparam; invalidate_window(win); }
      return true;
    case evMeasure: {
      layout_measure_t *m = lparam;
      const block_t *b = block_get(st->block);
      if (m && b) {
        ipoint16_t size = clip_cell_size(g_app->sheet, b);
        m->desired_w = size.x; m->desired_h = size.y;
      }
      return true;
    }
    case evMouseMove: {
      if (win->parent == g_app->sheet) return false;
      int mx = (int16_t)LOWORD(wparam), my = (int16_t)HIWORD(wparam);
      bool inside = rect_contains_point(get_client_rect(win), (ipoint16_t){ (int16_t)mx, (int16_t)my });
      if (inside != st->hover) { st->hover = inside; invalidate_window(win); }
      track_mouse(win);
      if (!st->down) return true;
      int sx, sy;
      card_screen(win, mx, my, &sx, &sy);
      if (!window_is_lifted(win) && abs(mx - st->press.x) + abs(my - st->press.y) > CARD_SLOP) {
        g_app->drag = (drag_t){ .active = true, .block = st->block, .from_clip = -1, .grab = st->press, .track = -1 };
        window_set_drag_copy(win, mx - st->press.x, my - st->press.y);
        app_preview_stop();
        groove_select_page(GR_PAGE_TIMELINE);
      }
      if (window_is_lifted(win)) {
        window_set_drag_copy(win, mx - st->press.x, my - st->press.y);
        send_message(g_app->sheet, shDragOver, MAKEDWORD(sx, sy), NULL);
      }
      return true;
    }
    case evMouseLeave:
      if (win->parent == g_app->sheet) return false;
      if (st->hover) { st->hover = false; invalidate_window(win); }
      return true;
    case evQueryDrag: return win->parent == g_app->sheet ? DRAG_NONE : DRAG_AFTER_HOLD;
    case evLeftButtonDown:
      if (win->parent == g_app->sheet) return false;
      st->down = true;
      st->press = (ipoint16_t){ (int16_t)LOWORD(wparam), (int16_t)HIWORD(wparam) };
      set_capture(win);
      invalidate_window(win);
      app_preview(st->block);
      return true;
    case evLeftButtonUp: {
      if (win->parent == g_app->sheet) return false;
      if (!st->down) return false;
      int mx = (int16_t)LOWORD(wparam), my = (int16_t)HIWORD(wparam), sx, sy;
      card_screen(win, mx, my, &sx, &sy);
      if (window_is_lifted(win)) send_message(g_app->sheet, shDrop, MAKEDWORD(sx, sy), NULL);
      window_clear_drag_visual(win);
      st->down = false;
      set_capture(NULL);
      invalidate_window(win);
      return true;
    }
    case evPointerCancel:
      if (win->parent == g_app->sheet) return false;
      if (!st->down) return false;
      if (window_is_lifted(win)) send_message(g_app->sheet, shDragEnd, 0, NULL);
      window_clear_drag_visual(win);
      st->down = false;
      set_capture(NULL);
      invalidate_window(win);
      return true;
    case evDestroy:
      if (st && st->down) set_capture(NULL);
      free(st);
      win->userdata = NULL;
      return true;
    default: return false;
  }
}
