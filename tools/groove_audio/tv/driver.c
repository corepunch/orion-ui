// Included after the Groove unity sources so the capture uses their real audio callback.
#include <orion/user/svg_icon_loader.h>
#include <sys/stat.h>

#define CAP_W 1920
#define CAP_H 1080
#define CAP_SAMPLES (GR_SAMPLE_RATE / 30)

static bool remote_key(int key) {
  ui_event_t event = { .message = kEventKeyDown, .keyCode = key };
  return translate_accelerator(g_app->win, &event, g_app->accel);
}

static bool press_sequence(const char *keys) {
  for (; *keys; keys++) {
    int key = *keys == 'l' ? AX_KEY_LEFTARROW : *keys == 'r' ? AX_KEY_RIGHTARROW :
              *keys == 'u' ? AX_KEY_UPARROW : *keys == 'd' ? AX_KEY_DOWNARROW :
              *keys == 'e' ? AX_KEY_ENTER : *keys == 'b' ? AX_KEY_ESCAPE : 0;
    if (!key || !remote_key(key)) return false;
  }
  return true;
}

static bool capture(FILE *out, bool ppm) {
  uint8_t *pixels = NULL;
  int w = 0, h = 0;
  repost_messages();
  if (!window_capture(g_app->win, &pixels, &w, &h)) return false;
  if (w != CAP_W || h != CAP_H) {
    fprintf(stderr, "[tv-capture] unexpected surface %dx%d (expected %dx%d)\n", w, h, CAP_W, CAP_H);
    free(pixels);
    return false;
  }
  bool ok = true;
  if (ppm) {
    ok = fprintf(out, "P6\n%d %d\n255\n", w, h) > 0;
    uint8_t *rgb = malloc((size_t)w * h * 3);
    if (!rgb) ok = false;
    for (int i = 0; ok && i < w * h; i++) memcpy(rgb + i * 3, pixels + i * 4, 3);
    if (ok) ok = fwrite(rgb, 3, (size_t)w * h, out) == (size_t)w * h;
    free(rgb);
  } else ok = fwrite(pixels, 4, (size_t)w * h, out) == (size_t)w * h;
  free(pixels);
  return ok;
}

static bool still(const char *dir, const char *name) {
  char path[1024];
  if (snprintf(path, sizeof(path), "%s/%s.ppm", dir, name) >= (int)sizeof(path)) return false;
  FILE *out = fopen(path, "wb");
  if (!out) return false;
  bool ok = capture(out, true);
  return fclose(out) == 0 && ok;
}

int main(int argc, char **argv) {
  const char *lang = "en", *dir = NULL, *audio_path = NULL;
  bool stills = false, ok = false;
  int frames = 540, initial_clips = 0;
  for (int i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--lang") && i + 1 < argc) lang = argv[++i];
    else if (!strcmp(argv[i], "--stills") && i + 1 < argc) { stills = true; dir = argv[++i]; }
    else if (!strcmp(argv[i], "--audio") && i + 1 < argc) audio_path = argv[++i];
    else if (!strcmp(argv[i], "--frames") && i + 1 < argc) frames = atoi(argv[++i]);
    else { fprintf(stderr, "usage: tv-capture [--lang locale] (--stills directory | --audio pcm-file)\n"); return 2; }
  }
  if ((!stills && !audio_path) || frames < 1 || frames > 540) return 2;
  if (!ui_init_graphics(UI_INIT_HIDDEN, "TV Capture", CAP_W, CAP_H)) return 1;
  set_theme(THEME_PORCELAIN);
  register_commctl_classes();
  static const fe_component_desc_t classes[] = {
    { .class_name = "GrooveMeter", .proc = win_groove_meter, .default_flags = WINDOW_NOTITLE | WINDOW_NOACTIVATE | WINDOW_NOTABSTOP },
    { .class_name = "GrooveTracks", .proc = win_tracks, .default_flags = WINDOW_NOTITLE | WINDOW_NOACTIVATE | WINDOW_NOTABSTOP },
    { .class_name = "GrooveArrangement", .proc = win_sheet, .default_flags = WINDOW_HSCROLL },
  };
  for (int i = 0; i < ARRAY_LEN(classes); i++) register_window_class(&classes[i]);
  svg_add_icons_dir(0, "apps/groove/share/icons");
  ui_set_language(lang);
  ui_add_string_catalog_dir("apps/groove/share/locale");
  g_app = calloc(1, sizeof(*g_app));
  if (!g_app) goto done;
  song_init(&g_app->song);
  g_app->selected_clip = -1; g_app->drag.track = -1; g_app->auditioned = -1;
  g_app->family = FAMILY_LOOP; g_app->peak_credit = GR_PEAKS_PER_TICK; g_app->television = true;
  app_reset_tracks();
  DB_CLASS(groove_library_db);
  g_app->library_db = create_database("library", "groove_library_db", NULL);
  if (!g_app->library_db || !app_load_demo_song(GR_DEMO_VICTORY)) goto done;
  ui_set_database(g_app->library_db);
  register_database("library", g_app->library_db);
  window_t *win = create_window_from_form(&groove_television_form, 0, 0, NULL, tv_win_proc, 0, NULL);
  if (!win) goto done;
  show_window(win, true);
  resize_window(win, CAP_W, CAP_H);
  if (g_app->timer) { axCancelTimer(g_app->timer); g_app->timer = 0; }
  if (!press_sequence("dddddbrrrrele")) goto done;
  for (int i = 0; i < 43; i++) if (!press_sequence("r")) goto done;
  if (!press_sequence("llllllbllle")) goto done;
  FILE *audio = NULL;
  if (!stills && !(audio = fopen(audio_path, "wb"))) goto done;
  initial_clips = g_app->song.nclips;
  for (int frame = 0; frame < (stills ? 3 : frames); frame++) {
    if (stills) {
      if (frame == 0 && !still(dir, "overview")) goto close_audio;
      if (frame == 1) { if (!press_sequence("uuue") || !still(dir, "edit")) goto close_audio; }
      if (frame == 2) {
        if (!press_sequence("rredddllll") || ((tv_editor_t *)win->userdata)->mode != TV_COPY || !tv_fits(win->userdata) ||
            !still(dir, "paste") || !press_sequence("e") || g_app->song.nclips != initial_clips + 1) goto close_audio;
        for (int i = 0; i < 45; i++) if (!press_sequence("r")) goto close_audio;
        if (!press_sequence("llllllbee")) goto close_audio;
        if (((tv_editor_t *)win->userdata)->mode != TV_SOUNDS || !still(dir, "browse")) goto close_audio;
      }
      continue;
    }
    if ((frame == 90 || frame == 102 || frame == 114) && !press_sequence("u")) goto close_audio;
    if (frame == 126 && (!press_sequence("e") || ((tv_editor_t *)win->userdata)->mode != TV_EDIT)) goto close_audio;
    if ((frame == 162 || frame == 174) && !press_sequence("r")) goto close_audio;
    if (frame == 198 && (!press_sequence("e") || ((tv_editor_t *)win->userdata)->mode != TV_COPY)) goto close_audio;
    if ((frame == 240 || frame == 252 || frame == 264) && !press_sequence("d")) goto close_audio;
    if ((frame == 288 || frame == 300 || frame == 312 || frame == 324) && !press_sequence("l")) goto close_audio;
    if (frame == 360 && (!tv_fits(win->userdata) || !press_sequence("e") || g_app->song.nclips != initial_clips + 1)) goto close_audio;
    int16_t pcm[CAP_SAMPLES * 2];
    audio_cb(g_app, (uint8_t *)pcm, sizeof(pcm));
    send_message(win, evTimer, 0, NULL);
    if (fwrite(pcm, sizeof(pcm), 1, audio) != 1 || !capture(stdout, false)) goto close_audio;
  }
  ok = true;
close_audio:
  if (audio && fclose(audio)) ok = false;
done:
  if (g_app) {
    if (g_app->win && is_window(g_app->win)) destroy_window(g_app->win);
    app_shutdown(g_app);
  }
  ui_shutdown_graphics();
  return ok ? 0 : 1;
}
