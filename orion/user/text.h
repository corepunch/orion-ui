#ifndef __UI_TEXT_H__
#define __UI_TEXT_H__

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

// ── Fonts ─────────────────────────────────────────────────────────────────────
// A font is a CSS selector: text drawn with "TableView::row" takes the `font`
// the style sheet gives that element and part, or :root's when it sets none.
// Controls name their own element; free text uses the elements base.css
// defines for it: "Text", "Caption", "Heading", "Title" and "Display"
// (as HTML has p, small, h3, h2 and h1). NULL is "Text".
typedef const char *ui_font_t;

// Forward declaration
typedef struct irect16_s irect16_t;

// Initialize the text rendering system
void init_text_rendering(void);

// Clean up text rendering resources
void shutdown_text_rendering(void);


#define TEXT_PADDING_LEFT  (1u << 0)   // add WIN_PADDING (4px) to the left
#define TEXT_ALIGN_RIGHT   (1u << 1)   // right-align to viewport's right edge
#define TEXT_ALIGN_CENTER   (1u << 2)   // center-align within the viewport (ignores TEXT_PADDING_LEFT)

// ── Drawing and measuring ─────────────────────────────────────────────────────
void draw_text(ui_font_t font, const char *text, int x, int y, uint32_t col);
void draw_text_clipped(ui_font_t font, const char *text,
                       irect16_t const *viewport, uint32_t col, uint32_t flags);
int  text_char_height(ui_font_t font);   // a line of the face at line-height: normal (ascent + descent + gap, as CSS rounds them)
int  text_line_height(ui_font_t font);   // the element's line box: its line-height, or text_char_height; glyphs sit in its middle
int  text_strwidth(ui_font_t font, const char *text);  // pixel width of string
int  text_strnwidth(ui_font_t font, const char *text, int len); // pixel width of first len chars
// Copies text into out (capacity n), cutting on a UTF-8 boundary and appending "..." so the
// result is at most max_w pixels wide. Returns the pixel width of out.
int  text_ellipsize(ui_font_t font, const char *text, int max_w, char *out, size_t n);
void draw_text_ellipsized(ui_font_t font, const char *text, int x, int y, int max_w, uint32_t col);

// ── Character grids ───────────────────────────────────────────────────────────
// Terminals and diffs: a row of cells in a monospace font, each with its own
// colours (0xAABBGGRR). Cells sit at x + i * text_cell_width(font), so columns
// line up whatever the glyphs; any code point the font has is drawn.
typedef struct {
  uint32_t codepoint;
  uint32_t fg, bg;      // bg alpha 0 leaves the background unpainted
} text_cell_t;

int  text_cell_width(ui_font_t font);   // one column, in logical pixels
void draw_text_cells(ui_font_t font, const text_cell_t *cells, int count, int x, int y);
// Converts a line with ANSI SGR colour codes (ESC[...m) into cells, starting
// from the default colours; returns how many cells it wrote (at most max).
int  text_cells_from_ansi(const char *line, text_cell_t *out, int max, uint32_t fg, uint32_t bg);
// The same with the 16 basic colours (0xAABBGGRR, black..bright white) taken
// from palette, as ui_ansi_palette() reads them from a style sheet; NULL keeps
// the built-in palette.
int  text_cells_from_ansi_palette(const char *line, text_cell_t *out, int max, uint32_t fg, uint32_t bg,
                                  const uint32_t *palette);

// ── Advanced text rendering ───────────────────────────────────────────────────
typedef struct {
  int  width;
  int  height;
  bool wrapped;
} text_wrap_result_t;

text_wrap_result_t text_wrap_layout_font(ui_font_t font, const char* text,
                                         irect16_t const *viewport,
                                         uint32_t col, bool draw);
// Caret offsets are UTF-8 byte positions. Coordinates are local to the text.
void text_wrap_caret(ui_font_t font, const char *text, int width, int offset, int *x, int *y);
int text_wrap_hit(ui_font_t font, const char *text, int width, int x, int y);
int calc_text_height_font(ui_font_t font, const char* text, int width);
void draw_text_wrapped_font(ui_font_t font, const char* text,
                            irect16_t const *viewport, uint32_t col);

#endif // __UI_TEXT_H__
