---
layout: default
title: Drawing & Rendering
nav_order: 6
---

# Drawing & Rendering

All drawing is hardware-accelerated via **OpenGL 3.2+**.  Drawing calls are
only valid inside a `evPaint` handler; the framework sets the
correct viewport and projection before calling your proc.

## Coordinate System

Inside `evPaint` the coordinate origin **(0, 0)** is the
**top-left corner of the window's content area**.  Positive Y goes
**downward**.  Units are logical pixels (screen pixels ÷ `UI_WINDOW_SCALE`).

Page panes redirect subtree painting to a reusable child surface. The drawing
system keeps coordinates and clipping relative to the root while translating the
viewport into that surface. The window system composites it once with
`theme.tab.corner_radius`; controls do not paint corner covers. Internal
`set_draw_surface()` / `get_draw_surface()` select and restore the paint target.

## Colour Format

Colours are `uint32_t` values in **0xAABBGGRR** byte order on little-endian
systems (matching `GL_RGBA, GL_UNSIGNED_BYTE`):

```c
// Helper macro: build a colour from components
#define RGBA(r,g,b,a) \
  ((uint32_t)(a)<<24 | (uint32_t)(b)<<16 | (uint32_t)(g)<<8 | (uint32_t)(r))

// Named constants defined in messages.h
COLOR_PANEL_BG          // 0xff3c3c3c – dark grey panel
COLOR_TEXT_NORMAL       // 0xffc0c0c0 – light grey text
COLOR_FOCUSED           // 0xff5EC4F3 – blue focus highlight
```

## Primitives

### `fill_rect`

Fill a solid-colour rectangle.

```c
void fill_rect(uint32_t color, int x, int y, int w, int h);

// Example: dark background
fill_rect(COLOR_PANEL_BG, 0, 0, win->frame.w, win->frame.h);

// Example: red square
fill_rect(RGBA(255,0,0,255), 10, 10, 50, 50);
```

### Shapes and edges

Shapes antialias as a browser does: an edge covers one pixel, centred on the
true edge (`edgeCoverage` in `sprite_rounded_rect.frag.glsl`).
`draw_rect_shadow(r, radius, blur, offset, color)` takes a CSS blur radius
(σ = blur / 2; 0 is a crisp offset silhouette). `fill_border_sides(r,
widths[4], colors[4])` draws a border whose sides (top, right, bottom, left)
differ, mitred at the corners; the diagonal pixels mix the two colours and
none of what lies beneath.
`fill_rect_cutout(color, r, hole, radius)` fills `r` except a rounded `hole`
(same coordinates) in one pass, as a spotlight's scrim around a tutorial step.

A window whose painting reaches past its frame (a shadow) sets
`win->ink_overflow` (left, top, right, bottom); the window system widens that
window's own clip by it, while its ancestors still clip it.

### Rounded clipping

`set_clip_rounded_rect(win, r, radius)` adds a rounded clip on top of
`set_clip_rect`: every UI sprite program (`share/shaders/clip.frag.glsl`, put
in front of each fragment shader) multiplies its output by the coverage of the
rounded rectangle, computed from `gl_FragCoord` with one pixel of
antialiasing. The rectangle is in `win`'s client coordinates. A radius of 0
clears it, and `set_clip_rect` leaves it alone, so a control can still clip
its columns rectangularly inside the rounded frame. ReportView's
`RVS_EX_FRAME` style (`frame="true"` on a TableView) uses it: the list's
header and rows are cut by the same silhouette that `stroke_rounded_rect`
then outlines.

```c
set_clip_rounded_rect(win, cr, get_theme()->table.corner_radius);
/* draw the header and rows as usual */
set_clip_rounded_rect(win, cr, 0);
stroke_rounded_rect(get_sys_color(brLightEdge), cr, get_theme()->table.corner_radius, 1);
```

### Cards, badges and theme colours

`fill_gradient_rounded_rect(top, bottom, r, radius)` paints a vertical gradient
in one SDF pass. The endpoints are packed sRGB colours, interpolated in sRGB as
CSS interpolates them, with alpha interpolated independently. Radius 0 fills the
complete rectangle, while a positive radius masks the same fill with one
antialiased silhouette. Coordinates and radius are logical pixels, including
Retina scaling. No gradient texture or per-row geometry is allocated.

`fill_gradient_rounded_top_rect(top, bottom, r, radius)` uses the same single-pass
gradient with rounded top corners and square bottom corners. Modern, Light and
Navy inactive tabs fade from their current face colour to `brTabBarBg` at the
bottom, giving a recessed shadow. Selected tabs use equal `brControlBg` endpoints
to merge with the pane.

`fill_gradient_stops_rect(&stops, r, radius, top_only)` paints a vertical gradient
of 2 to `GRADIENT_MAX_STOPS` (8) colours, the stops of a CSS `linear-gradient()`
after fix-up (`gradient_stops_t`: ascending positions 0..1; two stops at one
position are a hard edge, as Aqua's gloss has). The stops are baked once into a
small premultiplied ramp texture, cached by value, and the rounded-rect shader
samples it down the box in the same single pass and silhouette as the two-colour
gradient; `top_only` rounds only the top corners. The box painter uses it for any
`background: linear-gradient()` with more than two stops or with positions.

`THEME_PART_PAGE` paints the Page background with `brPanelDarker`, including pane
margins and splitter gaps. The tab strip uses `brTabBarBg`, lighter than the Page
background and darker than inactive tab faces (`brPanelDark`).

Modern and Navy share blue surfaces and cyan selection. Selected/pressed
toolbar items, list/sidebar rows, and active menu items use `brSelectionTop`
and `brSelectionBottom` from the active palette. `set_sys_colors()` can override
either endpoint. Light keeps equal endpoints for a solid selection; Classic
keeps its original palette and drawing.

Amber is a light business palette for data-entry applications: white wells
(`brColumnViewBg`) for lists and fields, warm grey chrome, a graphite caption
(`brActiveTitlebar`), and pale amber selection. Text and icons drawn on an
accent fill (selected rows, the default button, the hovered menu item) use
`brAccentText`, which is dark here and white in the other palettes. Buttons and
fields take their corner radii from `button.corner_radius` and
`field.corner_radius` (`CORNER_RADIUS_CIRCULAR` for capsules; Amber uses small
rounded rectangles). A field's text inset, `field.padding_x`, follows its
roundness: a capsule keeps `TEXTEDIT_PADDING_CAPSULE` clear of its round ends,
a squarer field takes `FIELD_PADDING_X(radius)`. Build an app with it via `make THEME_<app>=amber`.

Porcelain shares Amber's metrics with cool white surfaces, white wells and a
solid indigo selection carrying white text; Porcelain Dark is the same design
on graphite. In both, a merged title row (`THEME_PART_TITLE_TOOLBAR`) shares
the window face over a hairline, and a sidebar (`THEME_PART_SIDEBAR`,
`brPanelDark`) is the tinted column, as in Finder. Other themes paint the title
row like any toolbar band. `brDesktopBg` colours the desktop behind root windows.

ReportView and TableView column boundaries use `THEME_PART_COLUMN_DIVIDER` and
the theme's `report.divider_width`, in logical pixels (points on macOS). All
themes draw a single 1pt `brDarkEdge` line, changing to `brAccent` while hovered
for resizing. This drawing metric does not change the column resize hit area.

### Light and dark appearance

Each `theme_t` records whether it is dark and names its counterpart in the
other appearance (`appearance.dark`, `appearance.counterpart`): Light ↔ Modern
and Porcelain ↔ Porcelain Dark. Classic, Navy and Amber have none.
`set_appearance(APPEARANCE_SYSTEM)`, the default, follows the OS: a visible UI
switches to the matching counterpart at start-up and on `kEventAppearanceChanged`,
which the macOS and Windows platforms post when the user changes the system
appearance (Linux and WebGL report the appearance at start-up only).
`APPEARANCE_LIGHT` and `APPEARANCE_DARK` pin a variant. `set_theme()` still
chooses the theme; the next OS change or `set_appearance()` may switch it to its
counterpart. Headless (`UI_INIT_HIDDEN`) contexts never follow the OS, so tests
do not depend on the machine. A standalone app takes `--appearance light|dark|system`.

```c
// A card is a CSS box: its background, hover, border-left accent and selection ring come from the
// sheet, and the accent colour is the window's --tone (see styling.md, "Cards and badges").
theme_draw_in(card_win, THEME_PART_CARD, r, CTRL_HOVER | CTRL_SELECTED);

// Chip with independent foreground and background; its corners are Badge.chip's radius.
draw_badge_ex("Caption", "1", R(x, y, 16, 16), get_sys_color(brActiveTitlebarText),
              color_with_alpha(get_sys_color(brModalOverlay), 0xB8));

// Status badge ("Posted"): the Badge box toned by --tone, an optional leading icon and the text.
// The Badge control draws exactly this; a table cell passes its own variables.
ui_style_vars_t tone = {0};
ui_style_vars_set(&tone, "--tone", "var(--text-success)");
irect16_t pill = R(x, y, measure_status_badge("Posted", "ledger-doc-posted"), BADGE_HEIGHT);
draw_status_badge(win, pill, "Posted", "ledger-doc-posted", &tone);

uint32_t soft = color_with_alpha(color, 0x40);   // same colour, different alpha
uint32_t ink  = color_mix(color, get_sys_color(brTextNormal), 0x50);  // towards body text
```

Badge metrics live in `theme_t.badge`: `padding`, `corner_radius`, `tint_alpha`
(the face), `ink_mix` (how far the text moves from the role towards
`brTextNormal`, so small type stays readable on the tint), `icon_size` and
`icon_gap`. `badge_ink(color)` returns the text colour a badge tinted with
`color` uses.

The accent edge is a plain `card.edge_width` rectangle clipped by the card's silhouette in the shader, so
there is nothing to align or mask by hand. Geometry lives in `theme_t` (`card.corner_radius`,
`card.edge_width`, `card.ring_width`). Pass an edge colour with zero alpha for no edge.
The hovered card face is the 50% midpoint of `brControlBg` and `brButtonHover`; only collection items (cards that receive `cdSetState`) hover.

`fill_rounded_rect_bands(color, rect, radius, band_width, offset)` overlays every
other vertical band inside one rounded silhouette. Band zero is transparent;
`offset` anchors the bands to a source wider than the visible content, so padding
and cropping preserve their positions. Width, offset and radius use logical pixels.

Status colours come from the theme: `brTextError`, `brTextWarning`, `brTextInfo`, `brTextSuccess`, `brTextDisabled`.

A rounded outline is one stroke, not two stacked fills. `thickness` is the inside band in logical pixels; `radius` 0 is a square stroke.

Modern text fields and comboboxes use capsule ends: their radius follows half the
field height, including desktop and iPad toolbar sizes. Classic keeps its bevelled geometry.

```c
stroke_rounded_rect(get_sys_color(brAccent), r, get_theme()->card.corner_radius, 2);
```

`draw_grid_cursor(cell, selector, accent)` outlines a selected range with a clear
centre. Set `--cursor-width` and `--cursor-reach` in logical pixels, plus
`--cursor-light` for the bright stroke and `--cursor-contrast` for its inner edge.
The glow and extended corners use the accent colour. Clip to the grid when
painting cells along the viewport boundary.

### `draw_rect`

Render a textured quad (OpenGL texture).

```c
void draw_rect(GLuint texture, int x, int y, int w, int h);

// Example: canvas texture displayed at 2x scale
draw_rect(my_tex, 0, 0, CANVAS_W * 2, CANVAS_H * 2);
```

### `draw_bevel`

Draw a 3-D bevelled border around a rect.

```c
void draw_bevel(irect16_t const *r);
```

### Icons

```c
// 8x8 icon from the built-in icon sheet
void draw_icon8(int icon_id, int x, int y, uint32_t color);

// 16x16 icon
void draw_icon16(int icon_id, int x, int y, uint32_t color);
```

Icon IDs are defined in the `icon8_t` / `icon16_t` enums in `messages.h`.

## Text Rendering

### Tooltip bubbles

`SpeechBubble` is a reusable vertical layout container for interactive bubble
content. It reserves room for the tail and shadow around its children. The tail
starts at the bottom. Send `bbSetTailSide` with `TOOLTIP_TAIL_TOP` to place it at
the top, and `bbSetTailOffset` to point at an anchor. `theme_t.speechbubble` owns its corner
radius, tail width/length and shadow independently of ordinary tooltips. Its informational surface uses `brInfoBackground` and `brInfoText`: pale
yellow in light palettes and a muted warm surface in dark palettes.
An instance stylesheet can set `background`, `border-color` and geometry on
`SpeechBubble` or one of its classes. The control uses
`draw_speech_bubble_in()` and `speech_bubble_body_rect_in()` so its paint and
hit testing both use that window's style.
`draw_speech_bubble()` draws the fill, one-pixel outline and tail from one signed
distance silhouette. The default tail is 10 pixels wide and 16 pixels long, with
one upright edge and one diagonal edge, mirrored toward the anchor. These
proportions follow the four 10×16 tail sprites in
[clippy.js](https://github.com/clippyjs/clippy.js/blob/master/build/clippy.css), an
open reconstruction of the assistant. The outline follows only the compound
shape's exterior; the tail's base never becomes an internal stroke.
`speech_bubble_body_rect()` supplies the matching layout/hit-test body. The
control is registered with the runtime and FormEditor like `Card`.

`draw_tooltip_bubble(rect, tail_offset, side)` draws a rounded face and attached
tail in one fill pass. Its shadow reuses `draw_rect_shadow()` on the rectangular
body, with a downward offset; the tail does not change shadow rendering.
The face and text use `brTooltipBackground` and `brTooltipText`. Porcelain and
Porcelain Dark use a charcoal face with white text for contrast over the workspace.
The tint comes from `theme_t.tooltip.shadow.color`, independently of border colors.
`rect` includes the theme's shadow margin, and `tail_offset` is relative to that
rectangle along the arrow's edge. `side` is `TOOLTIP_TAIL_TOP`, `BOTTOM`, `LEFT`,
or `RIGHT`. `tooltip_bubble_body_rect(rect, side)` returns the body without the
shadow margin or arrow, for laying out text. The theme supplies the geometry
and spacing. Toolbar tooltips appear toward the workspace: right of a left
toolbar, left of a right toolbar, below a top toolbar, and above a bottom toolbar.
They flip to the opposite side when needed to stay on-screen. Other controls
prefer a tooltip above the element. All tooltips appear immediately.
An element or ancestor may handle `evGetTooltipPlacement` and return a
`tooltip_placement_t` to choose another preferred side; placement still flips
at screen edges and remains anchored to the control that supplies the text.
Hover lookup starts with the deepest child and continues through its parents
until one supplies tooltip text. That source also supplies the anchor, so moving
across a card's labels keeps its tooltip stable. A child's own tooltip takes
precedence over its parent's.

`draw_command_link(rect, text, state, ink)` paints a `BUTTON_COMMANDLINK` row:
a filled `brAccent` bullet, `CommandLink`-font text in `ink` ellipsized to the row,
a one-pixel underline on hover and the focus rectangle when focused. Disabled
rows use `brTextDisabled`. `theme_t.command_link` sets the bullet size, the gap
before the text and the vertical padding of the row.

### Small Bitmap Font (6x8 pixels)

```c
// Draw a string; color = -1 uses default text colour
void draw_text_small(const char *text, int x, int y, uint32_t color);

// Measure a string in pixels
int strwidth(const char *text);

// Example
int w = strwidth("Hello");
draw_text_small("Hello", (win->frame.w - w) / 2, 10, COLOR_TEXT_NORMAL);
```

### Fitting text

```c
// Cut on a UTF-8 boundary and append "..." so the result is at most max_w pixels wide
draw_text_ellipsized("Text", title, x, y, max_w, color);
int w = text_ellipsize("Text", title, max_w, buf, sizeof(buf));   // when you need the string
```

### Initialisation

```c
// Call once at startup (before any draw_text_small calls)
void init_text_rendering(void);
void shutdown_text_rendering(void);
```

`ui_init_graphics` calls `init_text_rendering` automatically; you only need
to call it manually when building without the kernel layer.

## OpenGL Textures (Canvas Pattern)

Create a texture once, update it with `glTexSubImage2D` only when the pixel
buffer is dirty:

```c
GLuint tex = 0;
bool dirty = true;

// In evPaint:
if (!tex) {
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, W, H, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, pixels);
} else if (dirty) {
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, W, H,
                    GL_RGBA, GL_UNSIGNED_BYTE, pixels);
}
dirty = false;
draw_rect(tex, 0, 0, W * SCALE, H * SCALE);
```

## Resampling pictures (`user/image.h`)

`image_resample_srgba8(src, w, h, rect, dst_w, dst_h)` scales the `rect` area of
straight-alpha sRGB RGBA8 pixels in linear light on premultiplied alpha:
downscaling averages every covered source pixel and upscaling interpolates
linearly. `image_cover_rect(src_w, src_h, dst_w, dst_h, rect)` returns the
centered crop a "cover" fit keeps, e.g. a square thumbnail of a 16:9 plate.
`encode_image_png` produces an in-memory PNG for embedding pictures in files.

## Status Bar Text

```c
// Update the status bar string (triggers a repaint)
send_message(win, evStatusBar, 0, (void *)"File saved");
```

## Signed-distance fonts

`orion/user/font_sdf.h` builds a signed-distance-field glyph atlas from a TTF
for text that must stay sharp at any size, scale or rotation (motion graphics,
zoomable views). It is CPU only: glyphs are generated lazily into an R8 atlas,
and `font_sdf_take_dirty()` reports the region to upload with your renderer.
Metrics and `font_sdf_kern()` are in pixels at the atlas base size. The edge
value is 128 and each texel of distance changes it by `128 / padding`, so a
shader recovers screen-space coverage from the sample and its derivatives.
FreeType supports padding values from 2 through 32 pixels.
Scener's reel renderer (`apps/scener/reel_draw.c`) is the reference user.

### Procedural card surfaces

`theme_draw_ex(THEME_PART_CARD, rect, state | CTRL_PLASTIC, &opts)` paints a tinted
card as the sheet's `Card::plastic` box (`THEME_PART_CARD_PLASTIC`). Set `opts.color`
to the tint in packed `0xAABBGGRR`; the sheet receives it as the instance variable
`--surface`. The look, flat or glossy, and every state is the sheet's:

```css
Card::plastic {                       /* base.css: the glossy material */
  margin: 1px;                        /* room for the shadow, kept inside the bounds */
  border: 1px solid transparent;      /* room for the selection ring */
  border-radius: var(--card-radius);
  --gloss: 1; --rim: 0.55; --lift: 0.10; --bevel: 1px;
  background: plastic(var(--surface, transparent) var(--gloss) var(--rim) var(--lift) var(--bevel) #000000E0);
}
Card::plastic:hover { background: color-mix(...); }   /* metro.css: flat, mixed per state */
Card::plastic:checked { border-color: var(--accent-text); }
```

`background: plastic(colour gloss rim lift bevel shadow-colour)` is a surface painter
of the box renderer (`theme_box.c`), next to colours and `linear-gradient()`. It
paints the whole bounds in one shader pass (`render_plastic_surface`) with the
border-radius as its corner, the first margin value as the shadow reserved inside
the bounds, and the box's `:hover`, `:active`, `:checked` and `:disabled` state as
the shader's response. Themes that want a flat card use a plain `background` with
per-state `color-mix()` and a `:checked` border colour instead; no C code asks which
look the theme has. A fully transparent uniform border is not painted and does not
hide the background beneath it, as in CSS. `theme_content_rect()` returns the margin
and border of the part. (Without `CTRL_PLASTIC` the card is the sheet's `Card` box.)
Waveforms, artwork and labels draw separately over the surface.

## Bitmaps and block transfers (`user/gdi.h`)

`bitmap_t` is the HBITMAP analogue: straight-alpha sRGB RGBA8 pixels, created with
`bitmap_create`, `bitmap_load` or `bitmap_load_memory` (PNG, JPEG, BMP including
RLE8). The GPU texture is created on the first blit and shared by every window.
`bitmap_set_color_key(bm, rgb)` makes one colour transparent, `bitmap_pixel`
reads a pixel.

Inside `evPaint`, `bit_blt(dst, bm, src_origin)` copies at 1:1, `stretch_blt(dst, bm, src)`
scales a bitmap rect to `dst`, and `tile_blt(dst, bm, src)` repeats it. Scaling is
nearest-neighbour. Source areas outside the bitmap are clipped and `dst` shrinks
by the same fraction, so a short sprite sheet leaves the rest untouched.

`user/zip.h` reads `.zip` / `.wsz` archives from memory, matching entries by file
name. `SpriteButton` and `SpriteSlider` (`commctl/sprite.c`) are the controls built
on these calls: sprites are bitmap rects stretched to the control's frame, so a
skin scales with the window. SpriteSlider answers the Slider messages
(`slSetRange`, `slSetPos`, `slGetPos`, `sliderValueChanged`) and adds `spsnReleased`.

`SpriteButton` accepts `SPRITE_BUTTON_DOUBLECLICK` to notify its parent with
`evCommand`, `HIWORD(wparam) = btnDoubleClicked`, `LOWORD(wparam) = control id`,
and `lparam = control`. It consumes the second release so it cannot also fire
`btnClicked`. Without this flag, ordinary click behavior is unchanged.

### Skinned sprites

A script page can supply `{path="assets/pip.mdl", clip="WAVE", revision=1}` as
a `SpriteButton` sprite. Orion keeps the current model, samples the selected
clip at its authored rate and invalidates the control when the pose changes.
A new revision restarts the action. The timer stops after the last frame unless
the script requests `loop=true`.

Use `skinned_sprite_load`, `skinned_sprite_clip` and `skinned_sprite_frame`
from `orion/user/skinned_sprite.h` to prepare a pose. `spbSetModel` takes a
borrowed model pointer. `spbGetModelBounds` returns the posed bounds in the
control's client space. The control calls `skinned_sprite_draw` during
`evPaint`. Detach with `spbSetModel` and a null pointer before calling
`skinned_sprite_free`. A SpriteButton with a context menu opens it on right-click.

A model owns its geometry and pose on the CPU. Sampling a frame transforms
vertices by the joints and normals by their inverse transposes. Each view owns
a separate GPU cache. Direct callers of `skinned_sprite_draw` initialize a
`skinned_sprite_cache_t *` to null, pass its address during paint and call
`skinned_sprite_release_cache` before changing the bound model or destroying
the view. The standard control manages this lifetime automatically.

Painting and hit-testing fit the authored canvas into the client rectangle
with a shared aspect ratio and centered origin. Props can enlarge the posed
bounds without moving the camera. The renderer reuses an unchanged pose at
the same pixel size. It uses the display scale with a minimum of two samples
per logical axis and caps the long edge at 2048 pixels.

The renderer uploads each visible mesh once per rendered pose. A depth pass
provides contact shading across meshes. The material pass has its own depth
attachment for hardware visibility testing while sampling the first pass.
The resulting transparent GPU surface goes through `draw_sprite_region`
with ordinary premultiplied alpha, layer order, transforms and clipping.
The application never reads pixels back or loads bitmap frames for a model.

The writer in `tools/ledger_assistant/model.py` uses the Among the Heavens
`MODL` version 200 layout. Each chunk has a four-byte tag and a signed
little-endian 32-bit payload size. A negative size denotes a container.
The root starts with `VERS`. Up to 32 vertex-coloured meshes share a skeleton
and depth buffer. Each mesh has its own vertex, weight and triangle indices.

| Chunk | Record layout |
| --- | --- |
| `VIEW` | Orion extension. Two unsigned 16-bit logical dimensions followed by four floats for the pivot on screen, yaw and pitch in radians. X points right, Z up and the model faces −Y. |
| `BONE` | 32-byte name, 32-bit index and parent (−1 for a root), bind transform. Parents precede children. |
| `FRAM` | Per frame, one local transform per bone. Ten floats encode translation, XYZW quaternion and nonnegative scale. A uniform zero scale collapses a part or a whole character for a transparent frame. |
| `ANIM` | 32-byte name, four unsigned 32-bit fields for first frame, exclusive end, mesh visibility mask and frames per second. Frame ranges are disjoint. Bit 0 selects the first `MESH` in file order. Each clip must select at least one existing mesh. |
| `MESH/VRTX` | Two UV floats and two unsigned 32-bit fields for the first weight and count (1–4). |
| `MESH/WGHT` | Bone-local position and normal as six floats, unsigned 32-bit bone index and float influence. Weights sum to one per vertex. |
| `MESH/VCOL`, `MESH/FACE` | RGB bytes per vertex and triangles of three unsigned 16-bit indices. Each triangle has one flat base colour. |

The writer includes a white texture for other readers. Orion shades the vertex
colours using depth and transformed normals. It accepts dimensions up to 512
per side, 128 bones, 65,536 vertices per mesh, 60 frames per second and 8 MiB per file.

Theme settings are grouped in inline structs by component: `scrollbar`, `caption`,
`menubar`, `toolbar`, `control`, `button`, `window`, `card`, `thumbnail`, `plastic`, `drag`,
`tab`, `menu`, `badge`, `field`, `slider`, and `tooltip`. Shadows live under `window.shadow`,
`drag.shadow`, and `tooltip.shadow`.

`slider` shapes `SLIDER_TROUGH` sliders in both orientations: `trough_inset` and
`thumb_inset` separate the control edge, trough and thumb on every side,
`thumb_length` is the thumb's extent along the axis, and `trough_radius` /
`thumb_radius` round them (`CORNER_RADIUS_CIRCULAR` makes a capsule;
`THEME_CORNER_RADIUS()` resolves a metric for given bounds). Themes paint
`THEME_PART_SLIDER_TROUGH` and `THEME_PART_SLIDER_KNOB`; the Slider derives
painting, hit-testing and value mapping from the same rects. A press anywhere
in the trough moves the nearest thumb under the pointer; a press on a thumb
drags it without a jump.

TabView header geometry uses `theme_t.tab.header.height`, `tab.header.start`,
`tab.min_width`, and `tab.padding`. Bundled themes use `TITLEBAR_HEIGHT` for the
horizontal header, a zero leading inset, an 80-pixel minimum tab width, and
16-pixel horizontal label padding. TabView clips labels to
the space before its header toolbar; the normal window paint pass draws its
selected content and toolbar children.

### Asymmetric content insets

`rect_inset_edges(rect, insets)` interprets the inset fields as left, top, right,
and bottom, and clamps exhausted width or height to zero. Layout containers and
window-managed scroll content share this utility for their padded content area.

## Custom scene GPU pipelines

The `R_Gpu*` operations in `orion/kernel/renderer.h` support custom shader,
buffer, texture, and picking pipelines that cannot use the standard 2D drawing
functions or `R_Mesh` helpers. They operate on the framework's current graphics
context. Backend calls stay in `renderer_impl.c`; each operation reports GPU
errors to stderr. These calls use the same GPU types and constants as the
existing mesh API. Resource creation and destruction require a current context;
drawing is restricted to `evPaint`. Use `R_GpuBeginScene` / `R_GpuEndScene`
around custom scene painting to bind texture unit zero and preserve the UI
program, vertex and buffer bindings, texture unit zero, active texture unit,
read and draw framebuffers, renderbuffer, viewport, scissor, write masks,
blend factors, depth range and function, face winding and culling. The pair
also preserves stencil-test and polygon-offset enablement. Restore any
additional state the scene changes before returning to UI painting.

Window targets normally store only color. For a 3D viewport keep a zero-initialized
`R_SceneDepth` per view. Immediately after `R_GpuBeginScene(&scene)`, call
`R_AttachSceneDepth(&depth, &scene)` on the bound window target. On success
enable depth writes and testing, clear depth, draw, and call
`R_DetachSceneDepth()` before switching framebuffers. The renderbuffer is
reused across frames and resized with the viewport. An existing attachment
is left intact and causes the attach call to fail. Always call
`R_GpuEndScene(&scene)`. Release storage with `R_DestroySceneDepth(&depth)`
when leaving 3D or destroying the view.
