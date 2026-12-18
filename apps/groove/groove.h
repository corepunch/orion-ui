#ifndef __GROOVE_H__
#define __GROOVE_H__

#include <orion/kernel/media_export.h>
#include <stdio.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <math.h>

#include <orion/ui.h>
#include <orion/commctl/commctl.h>
#include <orion/user/accel.h>
#include <orion/user/rect.h>
#include "build/generated/apps/groove/groove.h"

#define SCREEN_W        1180
#define SCREEN_H        760

#define GR_SAMPLE_RATE  44100
#define GR_BEATS_BAR    4
#define GR_TICKS_BAR    256
#define GR_SNAP_TICKS   (GR_TICKS_BAR / 4)                       // one beat
#define GR_FRACTION_TICKS (GR_TICKS_BAR / (GR_BEATS_BAR * 4))    // a beat is four fractions
#define GR_TRACKS       8
#define GR_RULER_H      22
#define GR_MIN_ROW      26
#define GR_MAX_ROW      64
#define GR_TRACK_GUTTER  6  // colour stripe and track selection area beside the buttons
#define GR_TRACK_BUTTON_MARGIN 2
#define GR_SHEET_HEADER_W (GR_TRACK_GUTTER + GR_MAX_ROW / 2 + GR_TRACK_BUTTON_MARGIN)
#define GR_SHEET_MAX_H  (GR_RULER_H + GR_TRACKS * GR_MAX_ROW) // ruler plus every lane at full height; the library takes the rest
#define GR_SPLIT_MIN_H  (GR_RULER_H + GR_TRACKS * 40 + 176)
#define GR_WIDE_TOOLBAR_MIN_W 600
#define GR_NARROW_TOOLBAR_MIN_W 340
#define GR_TABBED_TOOLBAR_MIN_W 550
#define GR_BARS         128
#define GR_MAX_BLOCKS   1024
#define GR_MAX_CLIPS    256
#define GR_BPM_MIN      70
#define GR_BPM_MAX      180
#define GR_BPM_DEFAULT  140

static inline uint32_t groove_color(const window_t *win, const char *property, sys_color_idx_t fallback) {
  return ui_has_instance_stylesheet(win->hinstance) ? ui_color(ui_selector(win, "GroovePalette"), property)
                                                   : get_sys_color(fallback);
}

// ── Block library ────────────────────────────────────────────────────────
// A block has one instrument family and any number of genre tags; the
// library filters on both. Families follow the roles in apps/groove/docs/dance-ejay-pxd.md.
typedef enum {
  CAT_DRUMS, CAT_KICK, CAT_SNARE, CAT_HAT, CAT_CLAP, CAT_CYMBAL, CAT_PERC, CAT_FILL,
  CAT_BASS, CAT_KEYS, CAT_ORGAN, CAT_GUITAR, CAT_SYNTH, CAT_PAD, CAT_STAB,
  CAT_VOX, CAT_SCRATCH, CAT_FX, CAT_RECORDING,
  CAT_COUNT
} category_t;

// Library tabs group related sample types; cards retain their detailed category.
typedef enum {
  FAMILY_LOOP, FAMILY_DRUM, FAMILY_BASS, FAMILY_GUITAR, FAMILY_SYNTH,
  FAMILY_PAD, FAMILY_STAB, FAMILY_VOX, FAMILY_SCRATCH, FAMILY_FX,
  FAMILY_SAMPLES, FAMILY_COUNT
} family_t;

// Genre tags are bit flags: a dry four-on-the-floor kick serves Dance, Rave
// and Techno alike, so it carries all three.
enum {
  GENRE_DANCE  = 1 << 0,
  GENRE_HIPHOP = 1 << 1,
  GENRE_RAVE   = 1 << 2,
  GENRE_TECHNO = 1 << 3,
  GENRE_ANY    = GENRE_DANCE | GENRE_HIPHOP | GENRE_RAVE | GENRE_TECHNO,
};
#define GENRE_COUNT 4

#define GR_PEAKS_BAR 128
#define GR_PEAKS_MAX 512   // 4 bars

// Rendered audio plus its overview, installed as one unit.
typedef struct {
  float   *pcm;            // mono, GR_SAMPLE_RATE, exactly bars * bar_frames long; NULL when only the overview is kept
  int      frames;
  uint8_t  peaks[GR_PEAKS_MAX]; // waveform overview, GR_PEAKS_BAR columns per bar
  int      npeaks;
  int      balance_db;     // constant library trim, after source levelling
} block_pcm_t;

typedef struct {
  const char *name;
  const char *display_name;
  uint16_t    variant;    // 0 = unversioned; otherwise a visible 1-based sample variant
  category_t  cat;
  family_t    family;     // library tab; may differ from the category's default
  uint8_t     genres;     // GENRE_* tags
  int         bars;       // duration: 1, 2 or 4 bars
  block_pcm_t audio;
  int         audio_bpm;  // tempo `audio` was rendered for; 0 = never rendered
  uint64_t    audio_revision;
} block_t;

extern const char *const kCategoryName[CAT_COUNT];
extern const char *const kFamilyName[FAMILY_COUNT];
extern const char *const kGenreName[GENRE_COUNT]; // index = bit number of the GENRE_* flag
family_t block_family(category_t cat);
uint32_t category_color(category_t cat);
uint32_t family_color(family_t family);
uint32_t track_color(int track);              // hue of the track's earliest clip (view_sheet.c)
int      track_family(int track);             // first clip's family, or the empty track's chosen family
void     app_select_track(int track);
void     app_reset_tracks(void);
bool     track_accepts_block(int track, int block, int from_clip);
bool     app_can_duplicate_track(int track);
bool     app_duplicate_track(int track);
int      sheet_track_y(window_t *sheet, int track);
int      sheet_ruler_h(window_t *sheet);
int      sheet_row_h(window_t *sheet);         // height of one track lane, shared by the sheet and the header column
void     sheet_set_library_width(window_t *sheet, int width);
result_t win_tracks(window_t *win, uint32_t msg, uint32_t wparam, void *lparam); // view_tracks.c
void     tracks_sync(void);

int            blocks_count(void);
int            blocks_builtin_count(void);
const block_t *block_get(int id);
int            blocks_in_category(category_t cat, int *ids, int max);
int            blocks_in_family(family_t family, int *ids, int max);
// Blocks are synthesized on demand, one at a time (library.c, synth.c).
// block_render() is pure and leaves the result with the caller; the other
// three change what the audio callback reads, so call them under the audio lock.
bool           block_render(int id, int bpm, block_pcm_t *out);
bool           groove_mp3_load(const char *filename, int frames, float **pcm);
// Installs *io for `bpm` and hands the previous audio back in *io to free after unlocking.
void           block_install(int id, int bpm, block_pcm_t *io);
// Detaches the PCM and returns it for the caller to free; the overview stays.
float         *block_release(int id);
void           blocks_free(void);
int            bar_frames_for_bpm(int bpm);

typedef struct { char name[64]; int bpm, bars, frames; int16_t *pcm; } sample_t;
bool sample_read(FILE *f, sample_t *out);
bool sample_read_info(FILE *f, sample_t *out);
bool sample_write(FILE *f, const sample_t *sample);
bool sample_store(const char *dir, int id);
bool sample_is_deleted(int id);
bool sample_rename(int id, const char *name);
bool sample_delete(int id);
void samples_load(const char *dir);
int samples_count(void);
int sample_add(const sample_t *sample);
const sample_t *sample_get(int id);
const block_t *sample_block_get(int id);
bool sample_render(int id, int bpm, block_pcm_t *out);
void samples_truncate(int count);
void app_record_sample(window_t *owner);
void app_manage_samples(window_t *owner);
void recording_click_mix(float *stereo, int frames, int beat_frames, int *position);
void app_samples_refresh(void);

// ── Song + mixer ─────────────────────────────────────────────────────────
typedef struct { int block, track, position; uint64_t order; int length, gain_db; } clip_t; // ticks; gain_db is 0 for unity

typedef struct {
  clip_t   clips[GR_MAX_CLIPS];
  int      nclips;
  uint64_t clip_order;    // latest drop wins when starts coincide
  bool     mute[GR_TRACKS], solo[GR_TRACKS];
  family_t track_family[GR_TRACKS]; // chosen family for empty tracks
  int      bpm;
  int64_t  pos;           // playhead, in frames
  bool     playing, loop;
  int      preview_block; // -1 = none; one-shot audition from the bin
  int64_t  preview_pos;
} song_t;

void song_init(song_t *s);
int  song_length_ticks(const song_t *s);
int  song_clip_ticks(const song_t *s, int idx); // stored duration; a later clip can hide the tail
int  song_clip_end(const song_t *s, int idx);   // visible endpoint
int  song_clip_at(const song_t *s, int track, int position);    // clip index or -1
bool song_can_place(const song_t *s, int track, int position, int ticks, int ignore_clip);
int  song_add_clip(song_t *s, int block, int track, int position); // clip index or -1
bool song_resize_clip(song_t *s, int idx, int ticks); // beat fractions; the block's own length clears the override
bool song_set_clip_gain(song_t *s, int idx, int gain_db); // -60 to +6 dB, independent of the source block
bool song_move_clip(song_t *s, int idx, int track, int position);
int64_t position_frames_for_bpm(int position, int bpm);
void song_remove_clip(song_t *s, int idx);
// Mixes `frames` stereo float frames into lr[] (interleaved) and advances the transport.
void song_render(song_t *s, float *lr, int frames);

// ── App state ────────────────────────────────────────────────────────────
typedef struct {
  bool active;
  int  block;       // block being dragged
  int  from_clip;   // clip being moved, or -1 for a fresh block from the bin
  ipoint16_t grab;  // exact cursor offset within the dragged card
  int  track, position; // snapped target in ticks; track -1 = outside the sheet
  bool valid;       // target is within song bounds
} drag_t;

typedef enum { GR_DROP_ANCHOR_SAMPLE, GR_DROP_ANCHOR_POINTER } groove_drop_anchor_t;
typedef enum { GR_TOOLBAR_WIDE, GR_TOOLBAR_NARROW, GR_TOOLBAR_TABBED,
               GR_TOOLBAR_NARROW_MIN, GR_TOOLBAR_TABBED_MIN } groove_toolbar_mode_t;
typedef enum { GR_PAGE_TIMELINE, GR_PAGE_SAMPLES } groove_page_t;

typedef struct {
  uint32_t texture;
  ipoint16_t size;
  int radius;
  int period, offset; // source width and viewport offset in pixels, before card margins
  uint64_t audio_revision;
} waveform_cache_t;

typedef struct {
  window_t     *win, *toolbar, *sheet, *tracks, *library, *bin;
  groove_toolbar_mode_t toolbar_mode;
  database_t   *library_db, *songs_db;
  accel_table_t *accel;
  hinstance_t   hinstance;
  song_t        song;
  const int16_t *sample_preview;
  int           sample_preview_frames, sample_preview_pos;
  int           recording_beat_frames, recording_click_pos;
  int           audio_dev;
  bool          output_peaks_enabled;
  int           output_peaks[2];
  uint32_t      timer;
  int           selected_clip;
  int           selected_track;
  char          filename[512];
  bool          song_dirty;
  bool          television;
  char          songs_dir[512]; // iPad: Jamsheet's own song storage, never Files/iCloud; empty on desktop
  char          samples_dir[512]; // reusable WAV originals
  drag_t        drag;
  uint8_t       genre;      // library filter: 0 = every genre, else one GENRE_* flag
  family_t      family;     // library filter
  int           auditioned; // block whose PCM the last audition loaded, or -1
  int           peak_credit;   // waveform overviews the cards may still render this timer tick
  bool          peaks_pending; // a card went without its overview; repaint next tick
  bool          shown_playing; // song.playing as the transport shows it; the mixer stops at the end
  waveform_cache_t waveforms[GR_MAX_BLOCKS];
} groove_t;

extern groove_t *g_app;

enum { GR_DEMO_SKYLINE, GR_DEMO_AFTERGLOW, GR_DEMO_VICTORY, GR_DEMO_COUNT };

// Private messages.
enum {
  shDragOver = evUser + 5000, // wparam = MAKEDWORD(screen_x, screen_y)
  shDrop,                     // wparam = MAKEDWORD(screen_x, screen_y)
  shDragEnd,                  // clear drag preview
  shSeekPosition,             // wparam = position in ticks
  shSetDropAnchor,             // wparam = groove_drop_anchor_t; default = sample origin
  binPopulate,                // build the cards after form children are instantiated
  binFilter,                  // re-apply the family and genre filters to the bin
  binReload,                  // append recorded blocks
  grCardSetBlock,              // wparam = block id
  grCardSetState,              // wparam = ctrl_state_t
  grPreviewSetSong,            // lparam = path of a .groove file; NULL clears
};

#define ID_PLAY      ID_TRANSPORT_PLAY
#define ID_STOP      ID_TRANSPORT_STOP
#define ID_REWIND    ID_TRANSPORT_REWIND
#define ID_FORWARD   ID_TRANSPORT_FORWARD
#define ID_LOOP      ID_TRANSPORT_LOOP
#define ID_DELETE    ID_EDIT_DELETE
// Above every auto-assigned card id (1..GR_MAX_BLOCKS inside a bin), so
// get_window_item() cannot find a card first.
#define ID_GENRE     (ID_CONTROL_BASE + 3)
#define ID_MUTE(t)   (ID_CONTROL_BASE + 32 + (t))    // track header buttons
#define ID_SOLO(t)   (ID_CONTROL_BASE + 48 + (t))

#define GR_PEAKS_PER_TICK 4 // waveform overviews rendered per 33 ms tick while a bin fills in

// Bin tiles and sheet clips. NOACTIVATE so creating one does not take focus.
#define GR_CARD_FLAGS (WINDOW_NOFILL | WINDOW_TRANSPARENT | WINDOW_NODRAG | WINDOW_NOACTIVATE | WINDOW_NOTABSTOP)

// Controller (controller.c)
groove_t *app_init(void);
void      app_shutdown(groove_t *app);
void      app_load_demo(void);
bool      app_load_demo_song(int demo);
void      app_new_song(void);
bool      app_confirm_replace_song(window_t *owner);
bool      app_open_song(const char *path);
bool      app_save_song(const char *path);
bool      song_write_copy(const char *path);
// Playable reads register embedded samples. Preview reads use clip durations
// and leave embedded recordings outside the live sample library.
bool      song_read(const char *path, song_t *out);
bool      song_read_preview(const char *path, song_t *out);
bool      song_read_builtin_preview(const char *path, song_t *out);
// "name" -> <songs_dir>/name.groove; false for an empty name or one with path separators.
bool      song_path_for_name(const char *name, char *path, size_t cap);
void      song_name_from_path(const char *path, char *name, size_t cap);
bool      song_seed_demos(const char *songs_dir, const char *demos_dir);
// iPad song library (dialogs/): desktop keeps the ordinary file dialogs.
bool      app_save_song_as(window_t *owner);  // asks for a name, saves into songs_dir
bool      app_show_songs(window_t *owner);    // the My Songs screen; true when a song was opened
bool      app_show_startup_songs(window_t *owner);
void      app_lock(void);
void      app_unlock(void);
void      app_enable_output_peaks(bool enabled);
void      app_take_output_peaks(int peaks[2]);
void      app_command(uint16_t id);
void      app_set_playing(bool playing);
void      app_seek_position(int position);
void      app_set_bpm(int bpm);
void      app_preview(int block);
void      app_preview_stop(void);          // silence the audition; the buffer stays until the next one
void      app_select_clip(int idx);
bool      app_drop(const drag_t *d);          // commits a drag (add or move)
bool      app_copy_clip(int idx, int track, int position);
bool      app_resize_clip(int idx, int ticks); // stored duration in beat fractions
void      app_set_genre(uint8_t genre);        // 0 = every genre, else one GENRE_* flag
void      app_set_family(int family);
bool      block_visible(int id);               // passes the family and genre filters
lresult_t groove_library_db(database_t *db, uint32_t msg, uint32_t wparam, void *lparam);
lresult_t groove_songs_db(database_t *db, uint32_t msg, uint32_t wparam, void *lparam);
// Blocks load lazily. Audio stays loaded for blocks in the song and the one
// being auditioned; a card that only draws a waveform keeps the overview alone.
bool      app_block_audio(int id);
bool      app_block_peaks(int id);

// Views
extern result_t main_win_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
result_t win_groove_meter(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
result_t tv_win_proc(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
void sheet_cursor(window_t *win, int track, int position, int ticks, bool valid, bool follow_end, bool highlight_clip);
extern result_t win_sheet(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
extern result_t win_bin(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
extern result_t win_block_card(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
extern result_t win_transport(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
extern result_t win_song_preview(window_t *win, uint32_t msg, uint32_t wparam, void *lparam);
void transport_refresh(void);
void groove_select_page(groove_page_t page);
ipoint16_t clip_cell_size(window_t *sheet, const block_t *b);
// Shared logical-pixel alpha masks; audio revision and geometry determine reuse.
uint32_t waveform_texture(groove_t *app, int block, ipoint16_t size, int radius, int period, int offset);
void draw_waveform(const block_t *b, irect16_t wave, int period, int offset, int radius, uint32_t color);
void waveform_cache_free(groove_t *app);
// Moves a card window. A visual drag keeps the painted copy still: the frame
// delta is added back into the drag offset.
void card_place(window_t *card, irect16_t cell);

void song_render_with_audio(song_t *song, float *lr, int frames, const block_pcm_t *audio);
bool song_export_wav_with_audio(const song_t *song, const block_pcm_t *audio, const char *path, ui_media_progress_fn progress, void *userdata);
// Mixdown and timeline export (export.c / dialogs/dlg_export.c).
void groove_master_pcm(const float *in, int16_t *out, int samples);
bool song_export_wav(const song_t *song, const char *path, ui_media_progress_fn progress, void *userdata);
#ifdef GROOVE_USE_SHINE
bool groove_encode_mp3(const char *wav, const char *path, ui_media_progress_fn progress, void *userdata);
#endif
void song_draw_overview(const song_t *song, irect16_t r);
bool song_export_canvas(const song_t *song, int width, int height, const char *title, bool branding, ui_media_video_t *video);
// Encoder-worker step after the WAV mixdown: drives the spectrum from the rendered mix.
bool song_export_video_analyze(ui_media_video_t *video, const char *wav, ui_media_progress_fn progress, void *userdata);
void song_export_video_free(ui_media_video_t *video);
void app_export_media(window_t *owner, int kind);
void app_share_song(window_t *owner);

#endif
