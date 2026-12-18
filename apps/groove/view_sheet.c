// VIEW: the sheet — track headers on the left, bar ruler on top, one lane per
// track. Blocks snap to quarter bars. It is the drop target for tiles dragged
// from the bin (shDragOver / shDrop). A finger swipe scrolls, including over
// a clip; holding the clip, then moving, picks it up. A mouse drag still
// picks a clip up as soon as it moves. A tap plays the sample; picking one up
// stops that audition. Holding the last two fractions of a clip, then moving,
// resizes it on the same beat grid as positioning instead of moving it. A mouse
// drag from that end resizes immediately. A longer span loops the source, and
// a shorter one plays the prefix. Each clip is a child window.
// Dragging one lifts that window with window_set_drag_visual, and dropping
// it outside the grid removes the clip.
//
// Coordinates: mouse messages arrive in content space (client + scroll), so
// `mx - hpos` is the client x. Clip windows receive their own client space.
// Painting is in client space.

#include "groove.h"

#define RULER_H    sheet_ruler_h(win)
#define BAR_W      (((sheet_t *)win->userdata)->bar_width)
#define SHEET_SLOP 4
#define RESIZE_FRACTIONS 2

typedef struct {
  int press_clip, bar_width, ruler_height;
  int cursor_track, cursor_position, cursor_ticks;
  bool cursor_valid, highlight_clip;
  ipoint16_t press;
  bool own_drag;
  bool resize;      // the press landed on the clip's trailing fractions
  int resize_ticks; // stored duration at the press
  groove_drop_anchor_t drop_anchor;
  uint32_t branding;
  ipoint16_t branding_size;
} sheet_t;

static int  hpos(window_t *win)    { return get_scroll_pos(win, SB_HORZ); }
int sheet_ruler_h(window_t *win) {
  sheet_t *st = win ? win->userdata : NULL;
  return st ? MAX(GR_RULER_H, st->ruler_height) : GR_RULER_H;
}
int sheet_row_h(window_t *win) {
  int available = (get_client_rect(win).h - RULER_H) / GR_TRACKS;
  return g_app && g_app->television ? MAX(0, available) : CLAMP(available, GR_MIN_ROW, GR_MAX_ROW);
}
static int  row_h(window_t *win)   { return sheet_row_h(win); }
static int  floordiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }
static int  bar_x(window_t *win, int bar)  { return bar * BAR_W - hpos(win); }
static int  position_x(window_t *win, int position) { return position * BAR_W / GR_TICKS_BAR - hpos(win); }
static int  position_at(window_t *win, int x) { return floordiv((x + 1) * GR_TICKS_BAR - 1, BAR_W); }
static int  seek_ticks(window_t *win, int content_x) {
  return floordiv((content_x + 1) * GR_TICKS_BAR / GR_SNAP_TICKS - 1, BAR_W) * GR_SNAP_TICKS;
}
int sheet_track_y(window_t *win, int track) {
  int ruler = RULER_H;
  int height = g_app && g_app->television ? MAX(0, get_client_rect(win).h - ruler) : row_h(win) * GR_TRACKS;
  return ruler + track * height / GR_TRACKS;
}
static int track_height(window_t *win, int track) {
  return sheet_track_y(win, track + 1) - sheet_track_y(win, track);
}
static int track_at_y(window_t *win, int y) {
  for (int t = 0; t < GR_TRACKS; t++) if (y < sheet_track_y(win, t + 1)) return t;
  return GR_TRACKS;
}
static irect16_t grid_rect(window_t *win)  { irect16_t cr = get_client_rect(win); return R(0, RULER_H, cr.w, sheet_track_y(win, GR_TRACKS) - RULER_H); }

static void sheet_load_branding(window_t *win) {
  if (!g_ui_runtime.running) return;
  sheet_t *st = win->userdata;
  char path[1024];
  int n = snprintf(path, sizeof(path), "%s/../share/groove/branding/groove.png", ui_get_exe_dir());
  if (n < 0 || (size_t)n >= sizeof(path)) {
    fprintf(stderr, "[sh] branding path too long win=%u length=%d capacity=%zu\n", win->id, n, sizeof(path));
    fflush(stderr);
    return;
  }
  int w = 0, h = 0;
  uint8_t *pixels = load_image(path, &w, &h);
  if (!pixels) {
    fprintf(stderr, "[sh] branding load failed win=%u path=%s\n", win->id, path);
    fflush(stderr);
    return;
  }
  st->branding = R_CreateTextureSRGBA8(w, h, pixels, R_FILTER_LINEAR, R_WRAP_CLAMP);
  st->branding_size = (ipoint16_t){ w, h };
  image_free(pixels);
  if (!st->branding) {
    fprintf(stderr, "[sh] branding texture allocation failed win=%u size=%dx%d\n", win->id, w, h);
    fflush(stderr);
  }
}

static void sheet_paint_branding(window_t *win, irect16_t grid) {
  const sheet_t *st = win->userdata;
  if (!st->branding) return;
  irect16_t bounds = rect_inset_xy(grid, 24, 16);
  if (bounds.w <= 0 || bounds.h <= 0) return;
  int width = MIN(700, MIN(bounds.w * 5 / 6, bounds.h * st->branding_size.x / st->branding_size.y));
  int height = width * st->branding_size.y / st->branding_size.x;
  draw_rect_ex(st->branding, rect_center(grid, width, height), 0, 0.045f);
}

// The header accent follows the track's earliest clip.
uint32_t track_color(int t) {
  const song_t *s = &g_app->song;
  int best = -1;
  for (int i = 0; i < s->nclips; i++)
    if (s->clips[i].track == t && (best < 0 || s->clips[i].position < s->clips[best].position)) best = i;
  const block_t *b = best >= 0 ? block_get(s->clips[best].block) : NULL;
  return b ? category_color(b->cat) : get_sys_color(brTextDisabled);
}

static void sync_scroll(window_t *win) {
  scroll_info_t si = { .fMask = SIF_RANGE | SIF_PAGE | SIF_POS, .nMin = 0, .nMax = GR_BARS * BAR_W,
                       .nPage = get_client_rect(win).w, .nPos = hpos(win) };
  set_scroll_info(win, SB_HORZ, &si, false);
}

ipoint16_t clip_cell_size(window_t *win, const block_t *b) {
  return (ipoint16_t){ b->bars * BAR_W, row_h(win) };
}

static irect16_t clip_rect(window_t *win, int track, int position, int ticks) {
  return R(position_x(win, position), sheet_track_y(win, track), ticks * BAR_W / GR_TICKS_BAR, track_height(win, track));
}

void sheet_cursor(window_t *win, int track, int position, int ticks, bool valid, bool follow_end, bool highlight_clip) {
  sheet_t *st = win->userdata;
  int width = get_client_rect(win).w;
  int bar_width = ui_px(ui_selector(win, "GrooveArrangement"), "--bar-width");
  int ruler_height = text_line_height(ui_selector(win, "Text")) + 8;
  if (st->ruler_height != ruler_height) {
    st->ruler_height = ruler_height;
    tracks_sync();
  }
  if (bar_width > 0 && st->bar_width != bar_width) {
    st->bar_width = bar_width;
    sync_scroll(win);
  }
  st->cursor_track = track;
  st->cursor_position = position;
  st->cursor_ticks = ticks;
  st->cursor_valid = valid;
  st->highlight_clip = highlight_clip;
  irect16_t cell = clip_rect(win, track, position, ticks);
  int delta = 0;
  if (cell.w > width) delta = follow_end ? cell.x + cell.w - width : cell.x;
  else if (cell.x < 0) delta = cell.x;
  else if (cell.x + cell.w > width) delta = cell.x + cell.w - width;
  if (delta) set_scroll_info(win, SB_HORZ, &(scroll_info_t){ .fMask = SIF_POS, .nPos = hpos(win) + delta }, false);
  invalidate_window(win);
}

static int drag_span(const drag_t *d) {
  if (d->from_clip >= 0 && d->from_clip < g_app->song.nclips) return song_clip_ticks(&g_app->song, d->from_clip);
  const block_t *b = block_get(d->block);
  return (b ? b->bars : 1) * GR_TICKS_BAR;
}

static int child_count(window_t *win) {
  int n = 0;
  for (window_t *c = win->children; c; c = c->next) n++;
  return n;
}

static window_t *child_at(window_t *win, int index) {
  for (window_t *c = win->children; c; c = c->next)
    if (index-- == 0) return c;
  return NULL;
}

void card_place(window_t *card, irect16_t cell) {
  if (!card) return;
  int ox = card->frame.x, oy = card->frame.y;
  bool moved = ox != cell.x || oy != cell.y;
  if (moved) move_window(card, cell.x, cell.y);
  if (card->frame.w != cell.w || card->frame.h != cell.h)
    resize_window(card, cell.w, cell.h);
  if (moved && window_is_lifted(card))
    window_set_drag_visual(card, window_lift_delta(card).x + ox - cell.x, window_lift_delta(card).y + oy - cell.y);
}

// One child per clip, in song order. The tail is dropped when a clip is
// removed; a window under visual drag is left alive until the drag ends.
static void sync_clips(window_t *win) {
  int n = g_app->song.nclips;
  while (child_count(win) > n) {
    window_t *tail = child_at(win, child_count(win) - 1);
    if (!tail || window_is_lifted(tail)) break;
    destroy_window(tail);
  }
  while (child_count(win) < n) {
    if (!create_window("", GR_CARD_FLAGS, MAKERECT(0, 0, 1, 1), win, win_block_card, 0, NULL)) {
      fprintf(stderr, "[sh] clip allocation failed index=%d\n", child_count(win));
      fflush(stderr);
      break;
    }
  }
  int i = 0;
  for (window_t *c = win->children; c && i < n; c = c->next, i++) {
    const clip_t *cl = &g_app->song.clips[i];
    send_message(c, grCardSetBlock, cl->block, NULL);
    send_message(c, grCardSetState, i == g_app->selected_clip ? CTRL_SELECTED : CTRL_NORMAL, NULL);
    int end = window_is_lifted(c) ? cl->position + song_clip_ticks(&g_app->song, i) : song_clip_end(&g_app->song, i);
    int start = position_x(win, cl->position), width = position_x(win, end) - start;
    if (window_has_state(c, WINDOW_STATE_VISIBLE) != (width > 0)) show_window(c, width > 0);
    card_place(c, R(start, sheet_track_y(win, cl->track), MAX(1, width), track_height(win, cl->track)));
  }
}

void sheet_set_library_width(window_t *win, int width) {
  if (!win || !win->userdata || width < 44) return;
  sheet_t *st = win->userdata;
  int columns = MAX(1, (width + 44) / 88);
  int bar_width = MAX(4, width / columns);
  if (st->bar_width == bar_width) return;
  int pos = hpos(win) * bar_width / st->bar_width;
  st->bar_width = bar_width;
  sync_scroll(win);
  set_scroll_info(win, SB_HORZ, &(scroll_info_t){ .fMask = SIF_POS, .nPos = pos }, false);
  sync_clips(win);
  invalidate_window(win);
}

// The pointer must enter the target; the chosen anchor determines placement.
static void drag_target(window_t *win, int cx, int cy) {
  drag_t *d = &g_app->drag;
  const sheet_t *st = win->userdata;
  int ticks = drag_span(d);
  d->track = -1;
  d->valid = false;
  if (!rect_contains_point(grid_rect(win), (ipoint16_t){ (int16_t)cx, (int16_t)cy })) return;
  cx += hpos(win);
  cy -= RULER_H;
  if (st->drop_anchor == GR_DROP_ANCHOR_SAMPLE) {
    irect16_t sample = R(cx - d->grab.x, cy - d->grab.y, ticks * BAR_W / GR_TICKS_BAR, row_h(win));
    irect16_t center = rect_center(sample, 0, 0);
    // Candidate centers account for the full width of multi-bar samples.
    cx = center.x - (sample.w - BAR_W * GR_SNAP_TICKS / GR_TICKS_BAR) / 2;
    cy = center.y;
  }
  d->track = CLAMP(track_at_y(win, cy + RULER_H), 0, GR_TRACKS - 1);
  d->position = CLAMP(seek_ticks(win, cx), 0, GR_BARS * GR_TICKS_BAR - ticks);
  d->valid = track_accepts_block(d->track, d->block, d->from_clip) &&
             song_can_place(&g_app->song, d->track, d->position, ticks, d->from_clip);
}

static void drag_clear(window_t *win) {
  window_t *card = child_at(win, g_app->drag.from_clip);
  if (card) window_clear_drag_visual(card);
  g_app->drag = (drag_t){ .track = -1, .from_clip = -1 };
  invalidate_window(win);
}

// The true end has to be visible. The last two fractions are the resize handle.
static bool on_resize_handle(window_t *win, int idx, int content_x) {
  const song_t *s = &g_app->song;
  if (idx < 0 || idx >= s->nclips) return false;
  int origin = s->clips[idx].position, stored = origin + song_clip_ticks(s, idx);
  if (song_clip_end(s, idx) != stored) return false;
  int at = position_at(win, content_x), tail = RESIZE_FRACTIONS * GR_FRACTION_TICKS;
  return at >= MAX(origin, stored - tail) && at < stored;
}

static int resize_limit(int idx) {
  const song_t *s = &g_app->song;
  const clip_t *c = &s->clips[idx];
  int end = GR_BARS * GR_TICKS_BAR;
  for (int i = 0; i < s->nclips; i++) {
    const clip_t *next = &s->clips[i];
    if (i != idx && next->track == c->track && next->position > c->position) end = MIN(end, next->position);
  }
  return (end - c->position) / GR_FRACTION_TICKS * GR_FRACTION_TICKS;
}

static void resize_clip(window_t *win, int mx) {
  sheet_t *st = win->userdata;
  int idx = st->press_clip;
  if (idx < 0 || idx >= g_app->song.nclips) return;
  int step = GR_SNAP_TICKS;
  int steps = floordiv((mx - st->press.x) * GR_TICKS_BAR / GR_SNAP_TICKS + BAR_W / 2, BAR_W);
  int ticks = st->resize_ticks + steps * step, limit = resize_limit(idx);
  if (limit < step) return;
  ticks = CLAMP(ticks, step, limit);
  if (ticks == song_clip_ticks(&g_app->song, idx) || !app_resize_clip(idx, ticks)) return;
  sync_clips(win);
}

static void paint_ruler(window_t *win, int cur_bar, uint32_t playhead) {
  irect16_t ruler = rect_split_top(get_client_rect(win), RULER_H);
  uint32_t ink = g_app->television ? groove_color(win, "--tv-readout", brTextNormal) : get_sys_color(brTextNormal);
  uint32_t tick = g_app->television ? groove_color(win, "--tv-channel", brTextSecondary) : get_sys_color(brTextSecondary);
  fill_rect(groove_color(win, "--groove-ruler", brWorkspaceBg), ruler);
  for (int b = hpos(win) / BAR_W; b < GR_BARS && bar_x(win, b) < ruler.w; b++) {
    char num[8];
    snprintf(num, sizeof(num), g_app->television ? "%03d" : "%d", b + 1);
    int x = bar_x(win, b);
    if (b == cur_bar) fill_rect(color_with_alpha(playhead, 0x50), R(x, 0, BAR_W, RULER_H));
    fill_rect(color_with_alpha(tick, b % 4 ? 0x60 : 0x90), R(x, b % 4 ? RULER_H - 6 : 2, 1, b % 4 ? 6 : RULER_H - 2));
    if (!g_app->television || b % 4 == 0) draw_text(ui_selector(win, "Text"), num, x + 5, 3, ink);
    for (int step = GR_SNAP_TICKS; step < GR_TICKS_BAR; step += GR_SNAP_TICKS)
      fill_rect(color_with_alpha(tick, 0x40), R(position_x(win, b * GR_TICKS_BAR + step), RULER_H - 4, 1, 4));
  }
  fill_rect(groove_color(win, "--groove-rule", brDarkEdge), rect_split_bottom(ruler, 1));
  set_clip_rect(win, R(0, 0, win->frame.w, win->frame.h));
}

static void paint_sheet(window_t *win) {
  irect16_t cr = get_client_rect(win), grid = grid_rect(win);
  const song_t *s = &g_app->song;
  const drag_t *d = &g_app->drag;
  int bar = bar_frames_for_bpm(s->bpm);
  sync_clips(win);
  uint32_t lane_bg = groove_color(win, "--groove-lane", brWindowDarkBg);
  uint32_t alternate_bg = groove_color(win, "--groove-lane-alternate", brWindowDarkBg);
  uint32_t rule = groove_color(win, "--groove-rule", brDarkEdge);
  uint32_t grid_ink = groove_color(win, "--groove-grid", brLightEdge);
  uint32_t playhead = groove_color(win, "--groove-playhead", brAccent);
  fill_rect(lane_bg, cr);
  set_clip_rect(win, grid);
  for (int t = 0; t < GR_TRACKS; t++) {
    irect16_t lane = R(grid.x, sheet_track_y(win, t), grid.w, track_height(win, t));
    fill_rect(t % 2 ? alternate_bg : lane_bg, lane);
    if (t == g_app->selected_track) fill_rect(color_with_alpha(playhead, 0x18), lane);
    fill_rect(rule, rect_split_bottom(lane, 1));
  }
  sheet_paint_branding(win, grid);
  int first = hpos(win) / BAR_W, last = MIN(GR_BARS, (hpos(win) + grid.w) / BAR_W + 1);
  for (int position = first * GR_TICKS_BAR; position <= last * GR_TICKS_BAR; position += GR_SNAP_TICKS) {
    int alpha = position % GR_TICKS_BAR ? 0x0a : position % (4 * GR_TICKS_BAR) ? 0x14 : 0x38;
    if (g_app->television) alpha = position % GR_TICKS_BAR ? 0x20 : position % (4 * GR_TICKS_BAR) ? 0x94 : 0xe0;
    fill_rect(color_with_alpha(grid_ink, alpha), R(position_x(win, position), grid.y, 1, grid.h));
  }
  float saved[16];
  memcpy(saved, get_sprite_matrix(), sizeof saved);
  for (window_t *c = win->children; c; c = c->next) {
    if (!window_has_state(c, WINDOW_STATE_VISIBLE) || window_is_lifted(c)) continue;
    send_message(c, evPaint, 0, NULL);
  }
  end_draw_transform(saved);
  set_clip_rect(win, grid);
  if (d->active && d->track >= 0) {
    const block_t *b = block_get(d->block);
    stroke_rounded_rect(d->valid ? category_color(b->cat) : get_sys_color(brTextError),
                        clip_rect(win, d->track, d->position, drag_span(d)), ui_radius("Card"), 2);
  }
  int px = (int)((double)s->pos / bar * BAR_W) - hpos(win);
  fill_rect(playhead, R(px - 1, RULER_H, 2, grid.h));
  const sheet_t *st = win->userdata;
  const char *style = ui_selector(win, "GrooveArrangement");
  uint32_t accent = 0;
  if (st->cursor_ticks) {
    irect16_t cursor = clip_rect(win, st->cursor_track, st->cursor_position, st->cursor_ticks);
    int idx = g_app->selected_clip;
    if (st->highlight_clip && idx >= 0 && idx < s->nclips) {
      int start = s->clips[idx].position;
      cursor = clip_rect(win, st->cursor_track, start, song_clip_end(s, idx) - start);
    }
    accent = groove_color(win, st->cursor_valid ? "--tv-cursor" : "--tv-invalid", brAccent);
    draw_grid_cursor(cursor, style, accent);
  }
  set_clip_rect(win, R(0, 0, win->frame.w, win->frame.h));
  paint_ruler(win, (int)(s->pos / bar), playhead);
  if (st->cursor_ticks) {
    irect16_t marker = clip_rect(win, st->cursor_track, st->cursor_position, MIN(st->cursor_ticks, GR_SNAP_TICKS));
    int line = ui_px(style, "--cursor-width");
    fill_rect(accent, R(marker.x, RULER_H - line, marker.w, line));
  }
  fill_rect(playhead, R(px - 1, 0, 2, RULER_H));
  set_clip_rect(win, R(0, 0, win->frame.w, win->frame.h));
}

result_t win_sheet(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  sheet_t *st = win->userdata;
  if (!g_app && msg != evDestroy) return false;
  switch (msg) {
    case evCreate:
      if (!(st = allocate_window_data(win, sizeof(*st)))) {
        fprintf(stderr, "[sh] allocation failed win=%u\n", (unsigned)win->id);
        fflush(stderr);
        return false;
      }
      g_app->sheet = win;
      st->press_clip = -1;
      st->bar_width = 88;
      if (g_app->television) {
        show_scroll_bar(win, SB_HORZ, false);
        enable_scroll_bar(win, SB_HORZ, true);
      }
      if (!g_app->television) sheet_load_branding(win);
      sync_scroll(win);
      return true;
    case evResize: sync_scroll(win); sync_clips(win); tracks_sync(); invalidate_window(win); return false;
    case evHScroll: sync_clips(win); invalidate_window(win); return true;
    case evPaint: paint_sheet(win); return true;
    case evHitTest: return true; // clips paint, the sheet keeps the pointer
    case evQueryDrag: { // hold picks up a clip; a swipe scrolls the sheet. The trailing fractions resize.
      int mx = (int16_t)LOWORD(wparam), my = (int16_t)HIWORD(wparam);
      if (my < RULER_H) return false;
      return song_clip_at(&g_app->song, track_at_y(win, my), position_at(win, mx)) >= 0 ? DRAG_AFTER_HOLD : DRAG_NONE;
    }
    case evLeftButtonDown: {
      int mx = (int16_t)LOWORD(wparam), my = (int16_t)HIWORD(wparam);
      st->resize = false;
      if (my < RULER_H) { app_seek_position(seek_ticks(win, mx)); return true; }
      int track = track_at_y(win, my), position = position_at(win, mx);
      if (track >= 0 && track < GR_TRACKS) app_select_track(track);
      st->press_clip = track >= 0 && track < GR_TRACKS ? song_clip_at(&g_app->song, track, position) : -1;
      st->press = (ipoint16_t){ (int16_t)mx, (int16_t)my };
      app_select_clip(st->press_clip);
      if (st->press_clip < 0) { app_seek_position(seek_ticks(win, mx)); return true; }
      st->resize = on_resize_handle(win, st->press_clip, mx);
      st->resize_ticks = song_clip_ticks(&g_app->song, st->press_clip);
      const clip_t *c = &g_app->song.clips[st->press_clip];
      ipoint16_t grab = { mx - c->position * BAR_W / GR_TICKS_BAR, my - sheet_track_y(win, c->track) };
      g_app->drag = (drag_t){ .block = c->block, .from_clip = st->press_clip, .grab = grab,
                              .track = c->track, .position = c->position, .valid = true };
      set_capture(win);
      return true;
    }
    case evMouseMove:
      if (!st || st->press_clip < 0) return false;
      {
        int mx = (int16_t)LOWORD(wparam), my = (int16_t)HIWORD(wparam);
        if (st->resize) {
          if (!st->own_drag && abs(mx - st->press.x) + abs(my - st->press.y) > SHEET_SLOP) {
            st->own_drag = true;
            app_preview_stop();
          }
          if (st->own_drag) resize_clip(win, mx);
          return true;
        }
        if (!st->own_drag && abs(mx - st->press.x) + abs(my - st->press.y) > SHEET_SLOP) {
          st->own_drag = true;
          g_app->drag.active = true;
          app_preview_stop();
          window_t *card = child_at(win, st->press_clip);
          if (card) {
            window_set_drag_visual(card, mx - st->press.x, my - st->press.y);
            sync_clips(win);
          }
        }
        if (st->own_drag) {
          window_t *card = child_at(win, st->press_clip);
          if (card) window_set_drag_visual(card, mx - st->press.x, my - st->press.y);
          drag_target(win, mx - hpos(win), my);
          invalidate_window(win);
        }
      }
      return true;
    case evLeftButtonUp:
      if (!st || st->press_clip < 0) return false;
      if (!st->own_drag) app_preview(g_app->drag.block);
      if (st->own_drag && !st->resize) drag_target(win, (int16_t)LOWORD(wparam) - hpos(win), (int16_t)HIWORD(wparam));
      if (st->own_drag && !st->resize && g_app->drag.track >= 0 && g_app->drag.valid) app_drop(&g_app->drag);
      bool removed = st->own_drag && !st->resize && g_app->drag.track < 0;
      st->press_clip = -1;
      st->own_drag = false;
      st->resize = false;
      set_capture(NULL);
      drag_clear(win);
      if (removed) app_command(ID_DELETE); // dragged off the grid; the pressed clip is selected
      return true;
    case evRightButtonDown: {
      int mx = (int16_t)LOWORD(wparam), my = (int16_t)HIWORD(wparam);
      if (my < RULER_H) return false;
      int idx = song_clip_at(&g_app->song, track_at_y(win, my), position_at(win, mx));
      if (idx < 0) return false;
      app_select_clip(idx);
      app_command(ID_DELETE);
      return true;
    }

    case evGetTutorialAnchor: { // "selected-block": the selected clip; "block": it, else the first one shown
      tutorial_anchor_t *anchor = lparam;
      if (!anchor || !anchor->part) return false;
      bool any = !strcmp(anchor->part, "block");
      if (!any && strcmp(anchor->part, "selected-block")) return false;
      window_t *card = g_app->selected_clip >= 0 ? child_at(win, g_app->selected_clip) : NULL;
      for (window_t *c = win->children; any && !(card && window_is_visible(card)) && c; c = c->next) card = c;
      if (!card || !window_is_visible(card)) return false;
      anchor->window = card;
      return true;
    }
    case shSetDropAnchor:
      if (wparam != GR_DROP_ANCHOR_SAMPLE && wparam != GR_DROP_ANCHOR_POINTER) {
        fprintf(stderr, "[sh] invalid drop anchor win=%u anchor=%u\n", win->id, wparam);
        fflush(stderr);
        return false;
      }
      st->drop_anchor = (groove_drop_anchor_t)wparam;
      invalidate_window(win);
      return true;
    case shDragOver:
    case shDrop: {
      int cx = (int)LOWORD(wparam) - window_screen_x(win), cy = (int)HIWORD(wparam) - window_screen_y(win);
      drag_target(win, cx, cy);
      if (msg == shDrop && g_app->drag.track >= 0 && g_app->drag.valid) app_drop(&g_app->drag);
      if (msg == shDrop) drag_clear(win); else invalidate_window(win);
      return true;
    }
    case shDragEnd: drag_clear(win); return true;
    case evPointerCancel:
      if (st && st->press_clip >= 0) {
        int idx = st->press_clip, ticks = st->resize_ticks;
        bool restore = st->resize && st->own_drag;
        st->press_clip = -1;
        st->own_drag = false;
        st->resize = false;
        set_capture(NULL);
        if (restore) app_resize_clip(idx, ticks);
        drag_clear(win);
        if (restore) sync_clips(win);
      }
      return true;
    case evDestroy:
      if (g_app && g_app->sheet == win) g_app->sheet = NULL;
      if (st && st->press_clip >= 0) set_capture(NULL);
      if (st && st->branding) R_DeleteTexture(st->branding);
      free(st);
      win->userdata = NULL;
      return true;
    default: return false;
  }
}
