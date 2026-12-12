#ifndef __UI_KERNEL_H__
#define __UI_KERNEL_H__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <platform/platform.h>
#include "renderer.h"

// ---------------------------------------------------------------------------
// fmat16.h
// ---------------------------------------------------------------------------

typedef struct {
  float v[16];
} fmat16_t;

static inline const float *fmat16_data(const fmat16_t *m) {
  return m->v;
}

static inline void fmat16_copy(const fmat16_t *src, fmat16_t *dst) {
  memcpy(dst->v, src->v, sizeof(dst->v));
}

static inline void fmat16_ortho(float l, float r, float b, float t,
                                float n, float f, fmat16_t *dst) {
  float rl = r - l;
  float tb = t - b;
  float fn = f - n;

  dst->v[0] = 2.0f / rl;
  dst->v[1] = 0.0f;
  dst->v[2] = 0.0f;
  dst->v[3] = 0.0f;

  dst->v[4] = 0.0f;
  dst->v[5] = 2.0f / tb;
  dst->v[6] = 0.0f;
  dst->v[7] = 0.0f;

  dst->v[8] = 0.0f;
  dst->v[9] = 0.0f;
  dst->v[10] = -2.0f / fn;
  dst->v[11] = 0.0f;

  dst->v[12] = -(r + l) / rl;
  dst->v[13] = -(t + b) / tb;
  dst->v[14] = -(f + n) / fn;
  dst->v[15] = 1.0f;
}

// ---------------------------------------------------------------------------
// audio_input.h
// ---------------------------------------------------------------------------

typedef struct ui_audio_input ui_audio_input_t;
typedef enum { UI_MIC_UNKNOWN, UI_MIC_PENDING, UI_MIC_ALLOWED, UI_MIC_DENIED, UI_MIC_UNAVAILABLE } ui_microphone_permission_t;
// Request access only in response to a user action. Poll again on the UI thread.
ui_microphone_permission_t ui_microphone_permission(bool request);
// Mono signed 16-bit PCM. The callback must not allocate, block, or call UI APIs.
ui_audio_input_t *ui_audio_input_open(int rate, void (*receive)(void *, const int16_t *, int), void *userdata);
// Stops synchronously: no callback can run after close returns.
void ui_audio_input_close(ui_audio_input_t *input);

typedef struct bitmap_strip_s bitmap_strip_t;

#define UI_INIT_DESKTOP 0x01000000u
#define UI_INIT_TRAY 0x02000000u
#define UI_INIT_HIDDEN  0x04000000u
#define UI_INIT_SAFE_AREA 0x08000000u  // keep maximized windows inside the platform display's safe area

#ifndef UI_WINDOW_SCALE
#define UI_WINDOW_SCALE 1
#endif

#ifndef ORION_ALLOW_HIGHDPI
#define ORION_ALLOW_HIGHDPI 1
#endif

// Logical font-pixel height used to derive chrome dimensions (titlebar,
// menubar, list row heights, etc.).  This is a compile-time constant tied to
// the scale factor rather than the runtime-loaded font's cell height.
//
// FONT_SIZE       — system chrome font height
// FONT_SIZE_SMALL — content font height
// FONT_PIXEL_SIZE — rendered system line height (for vertical centering)
#if defined(AX_PLATFORM_TOUCH)
#  define FONT_SIZE        15
#  define FONT_PIXEL_SIZE  20
#  define FONT_SIZE_SMALL  15
#elif UI_WINDOW_SCALE == 1
#  define FONT_SIZE        12
#  define FONT_PIXEL_SIZE  14
#  define FONT_SIZE_SMALL  12
#else
#  define FONT_SIZE        8
#  define FONT_PIXEL_SIZE  8
#  define FONT_SIZE_SMALL  8
#endif

// Event type abstraction — maps to the platform AXmessage struct
typedef struct AXmessage ui_event_t;

// Event message queue functions
int get_message(ui_event_t *evt);
void dispatch_message(ui_event_t *evt);
void repost_messages(void);

// Graphics context initialization (abstracted)
bool ui_init_graphics(int flags, const char *title, int width, int height);
void ui_shutdown_graphics(void);

// Joystick input management (abstracted)
bool ui_joystick_init(void);
void ui_joystick_shutdown(void);
bool ui_joystick_available(void);
const char* ui_joystick_get_name(void);

// Per-frame rendering hooks: call ui_begin_frame() before drawing and
// ui_end_frame() afterward to present through the active platform backend.
void ui_begin_frame(void);
void ui_end_frame(void);

// Timing functions
void ui_delay(unsigned int milliseconds);

// Returns the directory that contains the running executable (no trailing
// slash, static buffer).  Returns "" on error.  Useful for resolving
// paths to data files (e.g. "<exe_dir>/../share/<appname>/icon.png").
const char *ui_get_exe_dir(void);

// Modifier state accessor — returns current AX_MOD_* flags
uint32_t ui_get_mod_state(void);

// Keyboard state accessor — true while the AX_KEY_* key is held.
bool ui_is_key_down(uint32_t key);

// Latest pointer sample from the platform event currently being dispatched.
// Zeroed (no AX_POINTER_STYLUS) for mouse, finger, and tests that send window
// messages directly. ui_set_pointer is for tests.
ax_pointer_t ui_get_pointer(void);
void ui_set_pointer(ax_pointer_t pointer);

// Sprite stuff
int get_sprite_prog(void);
int get_sprite_vao(void);

typedef struct {
	float f[8];
} ui_render_effect_params_t;

typedef enum {
	UI_LAYER_BLEND_NORMAL = 0,
	UI_LAYER_BLEND_MULTIPLY = 1,
	UI_LAYER_BLEND_SCREEN = 2,
	UI_LAYER_BLEND_ADD = 3,
} ui_layer_blend_t;

void push_sprite_args(int tex, int x, int y, int w, int h, float alpha);
void push_text_args(int tex);
void draw_rect_blend(int tex, int x, int y, int w, int h, float alpha,
                     ui_layer_blend_t blend);
void draw_rect_program_blend(int tex, int x, int y, int w, int h, float alpha,
                             ui_layer_blend_t blend, uint32_t program,
                             float mix_amount);
void draw_rect_gradient(int tex, int x, int y, int w, int h,
                        const ui_render_effect_params_t *params);
void draw_rect_program_params_blend(int tex, int x, int y, int w, int h,
                                    float alpha, ui_layer_blend_t blend,
                                    uint32_t program, float mix_amount,
                                    const ui_render_effect_params_t *params);
void draw_rect_program_params(int tex, int x, int y, int w, int h,
                              uint32_t program, float mix_amount,
                              const ui_render_effect_params_t *params);
void draw_rect_program(int tex, int x, int y, int w, int h, uint32_t program,
                       float mix_amount);
bool bake_texture_program_params(int src_tex, int w, int h, uint32_t program,
                                 float mix_amount,
                                 const ui_render_effect_params_t *params,
                                 uint32_t *out_tex);
bool bake_texture_program(int src_tex, int w, int h, uint32_t program,
                          float mix_amount, uint32_t *out_tex);
// Read raw framebuffer component bytes. For color export, use
// R_ReadTextureSRGBA8() to convert tracked linear/premultiplied textures.
bool read_texture_rgba(int src_tex, int w, int h, uint8_t *out_rgba);
bool capture_framebuffer_rgba(int w, int h, uint8_t *out_rgba);
bool ui_save_screenshot(const char *path, int quality);
// Queue a screenshot for the next fully painted frame.  The event loop reads
// the back buffer after all queued paints and presents it before optionally
// quitting, so callers never capture a partially drawn window hierarchy.
bool ui_request_screenshot(const char *path, int quality, bool quit_after);
// Internal event-loop boundary used to consume a request only on painted frames.
bool ui_dequeue_screenshot_for_frame(bool frame_had_paint, char *path,
                                     size_t path_size, int *quality,
                                     bool *quit_after);
bool ui_load_program_from_source(const char *vs_src, const char *fs_src,
                                 const char *attrib0, const char *attrib1,
                                 const char *attrib2, uint32_t *out_program);
void ui_delete_program(uint32_t program);
void set_projection(int x, int y, int w, int h);
float *get_sprite_matrix(void);
// Uniform 2D scale/rotation plus translation: x'=a*x-b*y+tx, y'=b*x+a*y+ty.
typedef struct { float a, b, tx, ty; } view_matrix_t;
void begin_draw_transform(const view_matrix_t *view, float saved[16]);
void end_draw_transform(const float saved[16]);

// Application lifecycle — prefer these over direct access to 'running'.
// ui_is_running()   returns true while the event loop should keep going.
// ui_request_quit() signals the event loop to stop (analogous to PostQuitMessage).
// In BUILD_AS_GEM mode these are provided as macros by gem.h instead.
#ifndef BUILD_AS_GEM
bool ui_is_running(void);
void ui_request_quit(void);
#endif

// Shell-execute hook — analogous to Win32 ShellExecute().
//
// ui_register_open_file_handler() is called once at startup by whoever owns
// the process (e.g. orion-shell) to register a handler for ui_open_file().
//
// ui_open_file() can be called by any code (file manager, other gems, …) to
// ask the current "shell" to open a file.  The handler receives the full path
// and returns true if it handled the file.  If no handler is registered (e.g.
// running standalone without a shell) the call is silently ignored.
//
// Typical shell registration:
//   ui_register_open_file_handler(shell_handle_open_file);
//
// Typical gem usage (filemanager opening a .gem or .lua):
//   if (!ui_open_file(item->path)) { /* fallback */ }
typedef bool (*ui_open_file_handler_t)(const char *path);
void ui_register_open_file_handler(ui_open_file_handler_t handler);
bool ui_open_file(const char *path);

extern bool mode;
extern unsigned frame;

/* Async HTTP/HTTPS client (kernel/http.h). */
#include "http.h"

typedef enum {
	kSystemMetricScreenWidth,
	kSystemMetricScreenHeight,
} ui_system_metrics_t;

int ui_get_system_metrics(ui_system_metrics_t);
void ui_update_screen_size(int width, int height);

// Transparency checkerboard texture used by apps that need a visible alpha
// background.  This is a 2x2 RGBA texture intended for repeated tiling.
extern uint32_t ui_transparency_checker_texture;

// Theme icon strip (theme.png, 128x16 grayscale, 8x8 tiles).
// Legacy bitmap accessor; window/control glyphs now resolve Lucide SVGs.
// Returns NULL if the sheet was not found at startup.
bitmap_strip_t *ui_get_theme_strip(void);

#endif
