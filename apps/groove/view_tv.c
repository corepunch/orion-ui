// The remote edits a musical cursor. A pending edit never changes the mixer.
#include "groove.h"
#include "tv_storage.h"

typedef enum {
  TV_GRID, TV_COMMANDS, TV_SOUNDS, TV_EDIT, TV_PLACE, TV_MOVE, TV_COPY, TV_RESIZE,
  TV_TEMPO, TV_STEP, TV_TRACK, TV_SONGS, TV_SAVE, TV_OPEN, TV_DEMOS, TV_CONFIRM
} tv_mode_t;

typedef struct {
  tv_mode_t mode, pending, shown_menu;
  int choice, pending_choice, command;
  int position, origin, origin_track, length, bpm, step, duration;
  int sounds[GR_MAX_BLOCKS], count, index[FAMILY_SAMPLES], shown_family, first_sound;
  const char *notice;
} tv_editor_t;

static const accel_t tv_keys[] = {
  {FVIRTKEY, AX_KEY_LEFTARROW, AX_KEY_LEFTARROW}, {FVIRTKEY, AX_KEY_RIGHTARROW, AX_KEY_RIGHTARROW},
  {FVIRTKEY, AX_KEY_UPARROW, AX_KEY_UPARROW},     {FVIRTKEY, AX_KEY_DOWNARROW, AX_KEY_DOWNARROW},
  {FVIRTKEY, AX_KEY_ENTER, AX_KEY_ENTER},         {FVIRTKEY, AX_KEY_ESCAPE, AX_KEY_ESCAPE},
  {FVIRTKEY, AX_KEY_SPACE, AX_KEY_SPACE},
};

static const char *tv_menu(tv_mode_t mode, tv_mode_t pending) {
  switch (mode) {
    case TV_COMMANDS: return ui_tr("Rewind|Play here|Loop|Tempo|Step|Track|Songs");
    case TV_STEP:     return ui_tr("Bar|Beat|Quarter beat");
    case TV_EDIT:     return ui_tr("Move|Resize|Copy|Delete Block");
    case TV_TRACK:    return ui_tr("Mute|Solo|Add Track");
    case TV_SONGS:    return ui_tr("Save Song|Open Song|New Song|Demos");
    case TV_DEMOS:    return "Neon Skyline|Afterglow Avenue|Victory Lights";
    case TV_CONFIRM:
      if (pending == TV_EDIT) return ui_tr("Cancel|Delete Block");
      return pending == TV_SAVE ? ui_tr("Cancel|Replace") : ui_tr("Cancel|Discard changes");
    default: return NULL;
  }
}

#define TV_GLYPH(name) {"phosphor-" name, "phosphor-" name "-fill"}
static void tv_icons(window_t *choices, tv_mode_t mode) {
  static const segment_glyph_t commands[] = {
    TV_GLYPH("rewind"), TV_GLYPH("play"), TV_GLYPH("repeat"), TV_GLYPH("metronome"),
    TV_GLYPH("steps"), TV_GLYPH("waveform"), TV_GLYPH("music-note")
  };
  static const segment_glyph_t edit[] = {
    TV_GLYPH("arrows-out-cardinal"), TV_GLYPH("arrows-horizontal"), TV_GLYPH("copy"), TV_GLYPH("trash")
  };
  static const segment_glyph_t track[] = {
    TV_GLYPH("speaker-slash"), TV_GLYPH("headphones"), TV_GLYPH("plus")
  };
  static const segment_glyph_t songs[] = {
    TV_GLYPH("floppy-disk"), TV_GLYPH("folder-open"), TV_GLYPH("file-plus"), TV_GLYPH("sparkle")
  };
  const segment_glyph_t *icons = NULL;
  int count = 0;
  switch (mode) {
    case TV_COMMANDS: icons = commands; count = ARRAY_LEN(commands); break;
    case TV_EDIT:     icons = edit;     count = ARRAY_LEN(edit);     break;
    case TV_TRACK:    icons = track;    count = ARRAY_LEN(track);    break;
    case TV_SONGS:    icons = songs;    count = ARRAY_LEN(songs);    break;
    default: return;
  }
  for (int i = 0; i < count; i++)
    send_message(choices, sgSetSegmentGlyph, i, (void *)&icons[i]);
}
#undef TV_GLYPH

static void tv_mode(tv_editor_t *st, tv_mode_t mode, int choice) {
  st->mode = mode;
  st->choice = choice;
}

static void tv_number(char *out, int value) { ui_format_number(value, 0, out, 24); }

static void tv_sound_name(int id, char *out, size_t capacity) {
  const block_t *b = block_get(id);
  if (!b) { out[0] = 0; return; }
  if (b->variant) {
    char variant[24];
    tv_number(variant, b->variant);
    snprintf(out, capacity, "%s  %s", b->display_name, variant);
  } else snprintf(out, capacity, "%s", b->display_name);
}

static int tv_choices(window_t *choices, tv_editor_t *st, tv_mode_t menu, int selected) {
  int family = g_app->family;
  int first = st->first_sound;
  if (menu == TV_SOUNDS) {
    first = CLAMP(st->index[family] - 1, 0, MAX(0, st->count - 3));
    selected = st->index[family] - first;
  }
  if (menu == st->shown_menu && (menu != TV_SOUNDS || (family == st->shown_family && first == st->first_sound)))
    return selected;

  st->shown_menu = menu;
  st->shown_family = family;
  st->first_sound = first;
  send_message(choices, sgSetSegments, 0, (void *)tv_menu(menu, st->pending));
  if (menu == TV_SOUNDS) {
    for (int i = first; i < MIN(first + 3, st->count); i++) {
      char name[128];
      tv_sound_name(st->sounds[i], name, sizeof(name));
      send_message(choices, sgAddSegment, 0, name);
    }
  } else if (menu == TV_SAVE || menu == TV_OPEN) {
    for (int i = 0; i < TV_SONG_SLOTS; i++) {
      char number[24], name[128];
      tv_number(number, i + 1);
      snprintf(name, sizeof(name), ui_tr("Song %s"), number);
      send_message(choices, sgAddSegment, 0, name);
    }
  }
  tv_icons(choices, menu);
  return selected;
}

static int tv_sound(const tv_editor_t *st) {
  return st->sounds[st->index[g_app->family]];
}

static bool tv_browse(tv_editor_t *st, int family) {
  result_node_t *rows = (result_node_t *)send_db_message(g_app->library_db, dbFetch,
      MAKEDWORD(TABLE_BLOCKS, 2), (void *)(intptr_t)family);
  if (!rows) return false;
  st->count = 0;
  for (result_node_t *row = rows; row && st->count < GR_MAX_BLOCKS; row = row->next)
    st->sounds[st->count++] = (*(library_block_t **)row->data)->id;
  free_result_list(rows);
  app_set_family(family);
  st->index[family] = MIN(st->index[family], st->count - 1);
  tv_mode(st, TV_SOUNDS, 0);
  app_preview(tv_sound(st));
  return true;
}

static bool tv_placing(tv_mode_t mode) {
  return mode == TV_PLACE || mode == TV_MOVE || mode == TV_COPY || mode == TV_RESIZE;
}

// A remote drop must not bury an existing block underneath another one.
static bool tv_fits(const tv_editor_t *st) {
  song_t *s = &g_app->song;
  int ignore = st->mode == TV_MOVE || st->mode == TV_RESIZE ? g_app->selected_clip : -1;
  int track = g_app->selected_track;
  if (!song_can_place(s, track, st->position, st->length, ignore)) return false;
  for (int i = 0; i < s->nclips; i++) {
    clip_t *c = &s->clips[i];
    if (i != ignore && c->track == track && c->position < st->position + st->length &&
        song_clip_end(s, i) > st->position) return false;
  }
  return true;
}

enum { TV_METER_STEPS = 12 };

result_t win_groove_meter(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  switch (msg) {
    case evCreate: case evDestroy: return true;
    case evPaint: {
      const char *style = ui_selector(win, "GrooveMeter");
      int gap = ui_px(style, "--meter-gap");
      irect16_t r = get_client_rect(win);
      fill_rect(ui_color(style, "background"), r);
      r = rect_inset(r, ui_px(style, "padding-left"));
      int width = (r.w - gap) / 2;
      if (width <= 0 || r.h < TV_METER_STEPS * (gap + 1)) return true;
      uint32_t off = ui_color(style, "--meter-off"), on = ui_color(style, "--meter-on");
      uint32_t hot = ui_color(style, "--meter-hot"), peak = ui_color(style, "--meter-max");
      for (int c = 0; c < 2; c++) {
        int level = c ? HIWORD(win->value) : LOWORD(win->value);
        irect16_t lane = c ? rect_split_right(r, width) : rect_split_left(r, width);
        for (int i = 0; i < TV_METER_STEPS; i++) {
          int y = (i + 1) * (lane.h + gap) / TV_METER_STEPS;
          int prev = i * (lane.h + gap) / TV_METER_STEPS;
          uint32_t ink = i >= level ? off : i == TV_METER_STEPS - 1 ? peak : i >= TV_METER_STEPS - 3 ? hot : on;
          fill_rect(ink, R(lane.x, lane.y + lane.h + gap - y, lane.w, y - prev - gap));
        }
      }
      return true;
    }
    default: return false;
  }
}

static void tv_update_meter(window_t *win) {
  window_t *meter = get_window_item(win, ID_TELEVISION_METER);
  int peaks[2];
  app_take_output_peaks(peaks);
  // Four dB per segment, with one segment of falloff per timer tick.
  for (int i = 0; i < 2; i++) {
    int previous = i ? HIWORD(meter->value) : LOWORD(meter->value);
    int level = peaks[i] ? TV_METER_STEPS + (int)floorf(5 * log10f(peaks[i] / 32768.0f)) : 0;
    peaks[i] = MAX(previous - 1, MAX(0, level));
  }
  uint32_t value = MAKEDWORD(peaks[0], peaks[1]);
  if (meter->value != value) {
    meter->value = value;
    invalidate_window(meter);
  }
}

static void tv_readout(window_t *win, uint32_t id, const char *value) {
  window_t *label = get_window_item(win, id);
  if (strcmp(label->title, value)) set_window_item_text(win, id, "%s", value);
}

static void tv_clock(window_t *win, tv_editor_t *st) {
  const song_t *s = &g_app->song;
  app_lock();
  int64_t pos = s->pos;
  bool playing = s->playing;
  app_unlock();
  int frames = bar_frames_for_bpm(s->bpm);
  int bar = playing ? (int)(pos / frames) : st->position / GR_TICKS_BAR;
  int beat = playing ? (int)(pos % frames * GR_BEATS_BAR / frames) : st->position % GR_TICKS_BAR / GR_SNAP_TICKS;
  char value[64];
  snprintf(value, sizeof(value), "%03d", MIN(bar + 1, GR_BARS));
  tv_readout(win, ID_TELEVISION_BAR, value);
  int seconds = (int)(pos / GR_SAMPLE_RATE);
  snprintf(value, sizeof(value), "%02d:%02d / %02d:%02d", seconds / 60, seconds % 60,
           st->duration / 60, st->duration % 60);
  tv_readout(win, ID_TELEVISION_TIME, value);
  tv_readout(win, ID_TELEVISION_NOW, ui_tr(playing ? "Playing" : "Paused"));
  g_app->shown_playing = playing;
  int i = 0;
  for (window_t *lamp = get_window_item(win, ID_TELEVISION_LAMPS)->children; lamp; lamp = lamp->next, i++)
    window_set_style(lamp, NULL, i == beat ? "tv-lamp tv-lit" : "tv-lamp");
}

static void tv_header(window_t *win, tv_editor_t *st) {
  const song_t *s = &g_app->song;
  char bpm[24];
  tv_number(bpm, st->mode == TV_TEMPO ? st->bpm : s->bpm);
  tv_readout(win, ID_TELEVISION_BPM, bpm);
  tv_readout(win, ID_TELEVISION_LOOP, ui_tr(s->loop ? "Loop on" : "Loop off"));
  st->duration = (int)(position_frames_for_bpm(song_length_ticks(s), s->bpm) / GR_SAMPLE_RATE);
  tv_clock(win, st);
}

static void tv_refresh(window_t *win, tv_editor_t *st) {
  window_t *choices = get_window_item(win, ID_TELEVISION_CHOICES);
  int track = g_app->selected_track;
  int clip = song_clip_at(&g_app->song, track, st->position);
  bool placing = tv_placing(st->mode), fits = !placing || tv_fits(st);
  bool grid = st->mode == TV_GRID;
  if (grid) app_select_clip(clip);

  tv_mode_t menu = st->mode;
  int selected = st->choice;
  if (grid) { menu = TV_COMMANDS; selected = -1; }
  if (st->mode == TV_TEMPO) { menu = TV_COMMANDS; selected = 3; }
  if (st->mode == TV_PLACE) menu = TV_SOUNDS;
  else if (placing) {
    menu = TV_EDIT;
    selected = st->mode == TV_MOVE ? 0 : st->mode == TV_RESIZE ? 1 : 2;
  }
  selected = tv_choices(choices, st, menu, selected);
  send_message(choices, sgSetSelection, (uint32_t)(placing ? -1 : selected), NULL);
  char caption[SEGMENTED_LABEL_MAX] = "", detail[384], name[128], lane[24], bar[24], beat[24];
  tv_number(lane, track + 1);
  tv_number(bar, st->position / GR_TICKS_BAR + 1);
  ui_format_number(1 + (double)(st->position % GR_TICKS_BAR) / GR_SNAP_TICKS,
                   st->position % GR_SNAP_TICKS ? 2 : 0, beat, sizeof(beat));
  if (clip >= 0) tv_sound_name(g_app->song.clips[clip].block, name, sizeof(name));
  else snprintf(name, sizeof(name), "%s", ui_tr(kFamilyName[track_family(track)]));
  snprintf(detail, sizeof(detail), ui_tr("Track %s   ·   Bar %s   ·   Beat %s   ·   %s"), lane, bar, beat, name);

  if (selected >= 0) send_message(choices, sgGetSegmentText, selected, caption);

  const char *guide = caption;
  const char *context = detail;
  if (grid) {
    guide = ui_tr(clip < 0 ? "Add sound" : "Edit block");
  } else if (st->mode == TV_COMMANDS) {
    context = ui_tr("Use Down to return to the timeline. Back leaves Jamsheet.");
  } else if (st->mode == TV_SOUNDS) {
    char current[24], count[24];
    tv_number(current, st->index[g_app->family] + 1);
    tv_number(count, st->count);
    snprintf(detail, sizeof(detail), "%s    %s / %s", ui_tr(kFamilyName[g_app->family]), current, count);
    guide = detail;
    context = ui_tr("Left and right browse sounds. Up and down change instruments. Select to place.");
  } else if (placing) {
    char value[24];
    int id = st->mode == TV_PLACE ? tv_sound(st) : g_app->song.clips[g_app->selected_clip].block;
    tv_sound_name(id, name, sizeof(name));
    ui_format_number((double)st->length / GR_SNAP_TICKS, st->length % GR_SNAP_TICKS ? 2 : 0, value, sizeof(value));
    const char *action = st->mode == TV_COPY ? ui_tr("Paste riff") : st->mode == TV_PLACE ? ui_tr("Place") : caption;
    snprintf(detail, sizeof(detail), ui_tr("%s   ·   %s   ·   %s beats"), action, name, value);
    guide = detail;
    context = !fits ? ui_tr("Choose another position. This block does not fit here.") :
              st->mode == TV_RESIZE ? ui_tr("Use left and right to change the value. Select to confirm.") :
              ui_tr("Use the arrows to move. Select to confirm. Back to cancel.");
  } else if (st->mode == TV_TEMPO) {
    char value[24];
    tv_number(value, st->bpm);
    snprintf(detail, sizeof(detail), ui_tr("%s   ·   %s BPM"), caption, value);
    guide = detail;
    context = ui_tr("Use left and right to change the value. Select to confirm.");
  } else if (menu == TV_SAVE || menu == TV_OPEN) {
    snprintf(detail, sizeof(detail), "%s   ·   %s", ui_tr(menu == TV_SAVE ? "Save Song" : "Open Song"),
             tv_has_slot(selected) ? ui_tr("Saved") : ui_tr("Empty"));
    guide = detail;
    context = ui_tr(menu == TV_SAVE ? "Select to save. Back to cancel." : "Select to open. Back to cancel.");
  } else if (menu == TV_CONFIRM) {
    guide = ui_tr(st->pending == TV_EDIT ? "Delete this block?" :
            st->pending == TV_SAVE ? "Replace the saved song?" : "Discard unsaved changes?");
    context = ui_tr("Select to confirm. Back to cancel.");
  } else if (menu == TV_SONGS || menu == TV_DEMOS || menu == TV_STEP) {
    context = ui_tr("Left and right choose an action. Select to apply.");
  }
  tv_readout(win, ID_TELEVISION_GUIDE, st->notice ? st->notice : guide);
  tv_readout(win, ID_TELEVISION_DETAIL, context);
  window_layout_sync(get_window_item(win, ID_TELEVISION_MESSAGE));
  bool editing = st->mode == TV_EDIT || (st->mode == TV_CONFIRM && st->pending == TV_EDIT);
  int span = placing ? st->length : grid || editing || st->mode == TV_SOUNDS ? st->step : 0;
  sheet_cursor(g_app->sheet, track, st->position, span, fits, st->mode == TV_RESIZE, editing);
  set_focus(grid || placing ? g_app->sheet : choices);
  tv_header(win, st);
#ifdef AX_PLATFORM_TVOS
  axTVSetBackEnabled(st->mode == TV_COMMANDS);
#endif
}

static void tv_back(tv_editor_t *st) {
  switch (st->mode) {
    case TV_GRID:     tv_mode(st, TV_COMMANDS, st->command); break;
    case TV_CONFIRM:  tv_mode(st, st->pending, st->pending_choice); break;
    case TV_OPEN:     tv_mode(st, TV_SONGS, 1); break;
    case TV_SAVE:     tv_mode(st, TV_SONGS, 0); break;
    case TV_DEMOS:    tv_mode(st, TV_SONGS, 3); break;
    case TV_SONGS: case TV_TRACK: case TV_TEMPO: case TV_STEP:
      tv_mode(st, TV_COMMANDS, st->command);
      break;
    case TV_MOVE: case TV_RESIZE: case TV_COPY: case TV_PLACE:
      st->position = st->origin;
      app_select_track(st->origin_track);
      if (st->mode == TV_PLACE) tv_mode(st, TV_SOUNDS, 0);
      else tv_mode(st, TV_EDIT, st->mode == TV_MOVE ? 0 : st->mode == TV_RESIZE ? 1 : 2);
      break;
    default: tv_mode(st, TV_GRID, 0); break;
  }
  app_preview_stop();
}

static void tv_confirm(tv_editor_t *st) {
  st->pending = st->mode;
  st->pending_choice = st->choice;
  tv_mode(st, TV_CONFIRM, 0);
}

static void tv_replace(tv_editor_t *st, bool confirmed) {
  if (!confirmed && (st->mode == TV_SAVE ? tv_has_slot(st->choice) : g_app->song_dirty)) {
    tv_confirm(st);
    return;
  }
  bool ok = false;
  switch (st->mode) {
    case TV_SONGS: app_new_song(); ok = true; break;
    case TV_DEMOS: ok = app_load_demo_song(st->choice); break;
    case TV_SAVE: ok = tv_save_slot(st->choice); break;
    case TV_OPEN: ok = tv_load_slot(st->choice); break;
    default: break;
  }
  if (!ok) {
    st->notice = ui_tr(st->mode == TV_SAVE ? "Could not save this song." : "Could not open this song.");
    return;
  }
  if (st->mode == TV_SAVE) st->notice = ui_tr("Saved");
  else { st->position = 0; app_select_track(0); }
  tv_mode(st, TV_GRID, 0);
}

static void tv_apply(tv_editor_t *st) {
  if (!tv_fits(st)) return;
  int clip = g_app->selected_clip;
  bool ok;
  if (st->mode == TV_RESIZE) ok = app_resize_clip(clip, st->length);
  else if (st->mode == TV_COPY) ok = app_copy_clip(clip, g_app->selected_track, st->position);
  else {
    int id = st->mode == TV_PLACE ? tv_sound(st) : g_app->song.clips[clip].block;
    drag_t target = { .block = id, .from_clip = st->mode == TV_MOVE ? clip : -1,
                      .track = g_app->selected_track, .position = st->position };
    ok = app_drop(&target);
  }
  if (ok) tv_mode(st, TV_GRID, 0);
  else st->notice = ui_tr("Could not add this block.");
}

static void tv_select(tv_editor_t *st) {
  int choice = st->choice, track = g_app->selected_track, clip = g_app->selected_clip;
  song_t *s = &g_app->song;
  app_preview_stop();
  switch (st->mode) {
    case TV_GRID:
      st->origin = st->position;
      st->origin_track = track;
      if (clip >= 0) tv_mode(st, TV_EDIT, 0);
      else if (!tv_browse(st, MIN(track_family(track), FAMILY_SAMPLES - 1))) st->notice = ui_tr("Could not preview this sound.");
      break;
    case TV_SOUNDS:
      st->length = block_get(tv_sound(st))->bars * GR_TICKS_BAR;
      tv_mode(st, TV_PLACE, 0);
      break;
    case TV_EDIT:
      if (choice == 3) { tv_confirm(st); break; }
      st->length = song_clip_ticks(s, clip);
      st->position = s->clips[clip].position;
      if (choice == 2 && st->position + 2 * st->length <= GR_BARS * GR_TICKS_BAR) st->position += st->length;
      tv_mode(st, choice == 0 ? TV_MOVE : choice == 1 ? TV_RESIZE : TV_COPY, 0);
      break;
    case TV_MOVE: case TV_PLACE: case TV_RESIZE: case TV_COPY: tv_apply(st); break;
    case TV_COMMANDS:
      switch (choice) {
        case 0: app_command(ID_REWIND); st->position = 0; tv_mode(st, TV_GRID, 0); break;
        case 1: app_seek_position(st->position); app_set_playing(true); tv_mode(st, TV_GRID, 0); break;
        case 2: app_command(ID_LOOP); break;
        case 3: st->bpm = s->bpm; tv_mode(st, TV_TEMPO, 0); break;
        case 4: tv_mode(st, TV_STEP, st->step == GR_TICKS_BAR ? 0 : st->step == GR_SNAP_TICKS ? 1 : 2); break;
        case 5: tv_mode(st, TV_TRACK, 0); break;
        case 6: tv_mode(st, TV_SONGS, 0); break;
      }
      break;
    case TV_STEP:
      st->step = choice == 0 ? GR_TICKS_BAR : choice == 1 ? GR_SNAP_TICKS : GR_FRACTION_TICKS;
      st->position -= st->position % st->step;
      tv_mode(st, TV_GRID, 0);
      break;
    case TV_TEMPO: app_set_bpm(st->bpm); tv_mode(st, TV_GRID, 0); break;
    case TV_TRACK:
      if (choice < 2) app_command(choice ? ID_SOLO(track) : ID_MUTE(track));
      else if (app_duplicate_track(track)) tv_mode(st, TV_GRID, 0);
      else st->notice = ui_tr("All 8 tracks are in use");
      break;
    case TV_SONGS:
      if (choice == 2) tv_replace(st, false);
      else tv_mode(st, choice == 0 ? TV_SAVE : choice == 1 ? TV_OPEN : TV_DEMOS, 0);
      break;
    case TV_OPEN:
      if (!tv_has_slot(choice)) { st->notice = ui_tr("Select a different slot."); break; }
      tv_replace(st, false);
      break;
    case TV_SAVE: case TV_DEMOS: tv_replace(st, false); break;
    case TV_CONFIRM:
      tv_back(st);
      if (!choice) break;
      if (st->mode == TV_EDIT) { app_command(ID_DELETE); tv_mode(st, TV_GRID, 0); }
      else tv_replace(st, true);
      break;
  }
}

static void tv_input(window_t *win, tv_editor_t *st, int key) {
  st->notice = NULL;
  int dx = (key == AX_KEY_RIGHTARROW) - (key == AX_KEY_LEFTARROW);
  int dy = (key == AX_KEY_DOWNARROW) - (key == AX_KEY_UPARROW);
  if (key == AX_KEY_SPACE) { app_preview_stop(); app_command(ID_PLAY); }
  else if (key == AX_KEY_ESCAPE) tv_back(st);
  else if (key == AX_KEY_ENTER) tv_select(st);
  else if (st->mode == TV_SOUNDS) {
    if (dy) {
      int family = CLAMP((int)g_app->family + dy, 0, FAMILY_SAMPLES - 1);
      if (family != (int)g_app->family && !tv_browse(st, family)) st->notice = ui_tr("Could not preview this sound.");
    } else {
      int *index = &st->index[g_app->family];
      int next = CLAMP(*index + dx, 0, st->count - 1);
      if (next != *index) {
        *index = next;
        app_preview(tv_sound(st));
      }
    }
  } else if (st->mode == TV_TEMPO) {
    st->bpm = CLAMP(st->bpm + dx - dy * 10, GR_BPM_MIN, GR_BPM_MAX);
  } else if (st->mode == TV_RESIZE) {
    st->length = CLAMP(st->length + dx * st->step, MIN(st->step, st->length), GR_BARS * GR_TICKS_BAR - st->position);
  } else if (st->mode == TV_GRID || tv_placing(st->mode)) {
    int track = g_app->selected_track + dy;
    if (st->mode == TV_GRID && track < 0) tv_mode(st, TV_COMMANDS, st->command);
    else if (dy) app_select_track(CLAMP(track, 0, GR_TRACKS - 1));
    else st->position = CLAMP(st->position + dx * st->step, 0, GR_BARS * GR_TICKS_BAR - st->step);
  } else if (dy > 0 && st->mode == TV_COMMANDS) tv_mode(st, TV_GRID, 0);
  else if (dx) {
    int count = (int)send_message(get_window_item(win, ID_TELEVISION_CHOICES), sgGetCount, 0, NULL);
    if (count) st->choice = CLAMP(st->choice + dx, 0, count - 1);
    if (st->mode == TV_COMMANDS) st->command = st->choice;
  }
  tv_refresh(win, st);
}

result_t tv_win_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam) {
  tv_editor_t *st = win->userdata;
  if (!g_app) return false;
  switch (msg) {
    case evCreate:
      st = allocate_window_data(win, sizeof(*st));
      if (!st || !g_app->sheet) return false;
      st->step = GR_SNAP_TICKS;
      app_enable_output_peaks(true);
      send_message(get_window_item(win, ID_TELEVISION_CHOICES), sgSetStyle,
                   SEGMENTED_STYLE_ICONS_ONLY | SEGMENTED_STYLE_SINGLE_ROW, NULL);
      label_create_params_t line = {.truncate = true};
      send_message(get_window_item(win, ID_TELEVISION_GUIDE), lbSetStyle, 0, &line);
      send_message(get_window_item(win, ID_TELEVISION_DETAIL), lbSetStyle, 0, &line);
      g_app->win = win;
      g_app->accel = load_accelerators(tv_keys, ARRAY_LEN(tv_keys));
      g_app->timer = axSetTimer(win, 33, NULL, true);
      tv_refresh(win, st);
      return true;
    case evPaint: return false;
#ifndef AX_PLATFORM_IOS
    case evClose: if (app_confirm_replace_song(win)) ui_request_quit(); return true;
#endif
    case evResize: if (st && g_app->sheet) tv_refresh(win, st); return false;
    case evSetFocus:
      if (st && g_ui_runtime.focused == win) tv_refresh(win, st);
      return false;
    case evCommand:
      if (HIWORD(wparam) != kAcceleratorNotification || lparam) return false;
      tv_input(win, st, LOWORD(wparam));
      return true;
    case evTimer:
      tv_update_meter(win);
      if (g_app->song.playing || g_app->shown_playing) {
        tv_clock(win, st);
        invalidate_window(g_app->sheet);
      }
      g_app->peak_credit = GR_PEAKS_PER_TICK;
      if (g_app->peaks_pending) {
        g_app->peaks_pending = false;
        invalidate_window(g_app->sheet);
      }
      return true;
    case evActivate:
      if (st && !wparam) { app_preview_stop(); app_set_playing(false); tv_header(win, st); }
      return false;
    case evDestroy:
      app_enable_output_peaks(false);
      free_accelerators(g_app->accel);
      g_app->accel = NULL;
      free(st);
      win->userdata = NULL;
      return true;
    default: return false;
  }
}
