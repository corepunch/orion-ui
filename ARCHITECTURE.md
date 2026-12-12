---
layout: default
title: Architecture
nav_order: 3
---

# Architecture

Orion is a standalone C UI framework with a WinAPI-style message model. The
stable architecture is organized around ownership and message boundaries, not
around individual source files.

## Layers

```text
apps/          Applications, declarative resources, app components, and tests
orion/user/    Windows, messages, input routing, drawing, forms, and resources
orion/kernel/  Graphics lifecycle, rendering, HTTP, and shared runtime services
orion/commctl/ Reusable controls and layout containers
orion/commdlg/ Modal dialogs and common pickers
orion/script/  Lua add-ons: runtime .orion forms driven by a sandboxed script
platform/      Native OS windows, events, filesystems, processes, and networking
share/         Framework fonts, icons, shaders, Lua modules, and deployable assets
tests/         Framework behavior and integration tests
tools/         Resource compilers, generators, and release utilities
```

Dependencies point inward:

```mermaid
flowchart TD
  App[Application] --> Dialogs[Common dialogs]
  App --> Controls[Common controls]
  App --> Script[Lua add-ons]
  Script --> Controls
  Dialogs --> User[Window and message system]
  Controls --> User
  User --> Kernel[Graphics and runtime services]
  Kernel --> Platform[Native Platform layer]
```

Applications should not bypass Orion to duplicate platform event routing,
window controls, timers, clipboard, or other framework-level behavior. When a
capability belongs to the UI framework, extend the owning Orion layer.

## Application Lifecycle

A substantial app normally has one source lifecycle for two deployment modes:

- **Standalone executable**: initializes graphics and owns the event loop.
- **GEM module**: creates its windows inside Orion Shell and shares Shell's
  event loop and framework state.

`GEM_DEFINE` exports the module interface. `GEM_STANDALONE_MAIN` supplies the
standard standalone initialization, accelerator-aware loop, cleanup, and
`--screenshot PATH` support. See [Getting Started](docs/getting-started.md) and
[GEM Plugin System](docs/gems.md).

## Windows And Messages

Every window has a procedure:

```c
typedef result_t (*winproc_t)(window_t *win, uint32_t msg,
                              uint32_t wparam, void *lparam);
```

Messages establish the main ownership boundary:

1. Platform receives a native event.
2. Orion translates it into an `ev*` message.
3. The window system finds the target and converts coordinates.
4. The target window procedure handles the message.
5. Child controls notify the root through `evCommand`.
6. State changes invalidate windows; drawing occurs during `evPaint`.

Use `send_message()` for synchronous behavior and `post_message()` for queued
work. Menus, toolbars, context menus, and accelerators should converge on the
same command IDs so one controller path owns each action.

A child can be shown under the pointer without leaving its layout slot.
`window_set_drag_visual` keeps the frame where it is, omits the in-place paint,
and composites that same window above the root at a screen offset. Clearing the
offset paints it on its frame again. The lifted paint includes the theme drag shadow (`drag.shadow.blur`,
`drag.shadow.offset`, `drag.shadow.color`) underneath the window when the blur
is non-zero. That drop shadow is separate from the resting window halo.

Window composition keeps texture ownership and drawing in the renderer, while
the active theme owns `window.corner_radius` in logical pixels (Modern: 8,
Classic: 0). Rounded UI fills and window textures share the rounded-box SDF
shader; theme code does not rasterize corner geometry. Modern toolbar, list,
and tab backgrounds share `item_background` roles for hover, selection,
selection with hover, and press. These are UI/workbench colors, separate from
document content or syntax colors.

Modern root windows, including popups, receive a procedural shadow immediately
before their surface is composited. `draw_rect_shadow(rect, radius, blur, offset,
color)` uses logical pixels and the existing quad/SDF shader with a Gaussian-tail
approximation; no blur texture or additional framebuffer is allocated. Theme
fields `window.shadow.blur`, `window.shadow.offset`, and `window.shadow.color`
control the default appearance. Zero blur disables the shadow.
Transparent roots (`WINDOW_TRANSPARENT`), such as the workspace-sized application
chrome host, have no compositor corner mask or shadow. Their children define
their visible shapes; the native OS owns the application's outer window shape.

Maximized window geometry is framework-owned. The application chrome publishes
the client rectangle remaining after its docked menus, toolbars, and utility panes, and
the window manager applies that rectangle to every maximized window in the same
application instance. Floating palettes do not reduce the maximize rectangle;
applications must not duplicate chrome measurements in `evGetWorkspaceRect`.
Standalone root menu bars publish the remaining screen rectangle through the
same workspace registry, keeping maximized documents below the menu strip.

The root `.orion` `<toolbar presentation="normal|compact">` declares the
application toolbar independently of forms. Application chrome consumes its
generated descriptor and owns the underlying toolbar window. Compact toolbars
share the menu row and reserve the restore-button slot; narrow layouts and
shell-owned menus use the normal toolbar band. A form's nested `<Toolbar>`
remains local to that window. Both declarations reuse the same toolbar items
and command IDs.

Workspace docking lives in `orion/user/dock.c`. It owns allowed edges, stable band
order, remaining document area, splitters, collapse, and internal floating state.
Floating panes retain their parent and controls. Menus and toolbars use the same
manager; controls provide orientation/measurement and apps provide content.
`WINDOW_TITLETOOLBAR` merges a window's caption into ordinary toolbar items, with
one paint/input path for app actions and window controls. See [Workspace Docking](docs/docking.md).

`PageHost` / `Page` navigation lives in `orion/user/page_host.c`. A host form binds its
activity bar to page forms in `.orion`. Page forms supply navigation icons and titles.
The bar docks left in landscape and bottom in portrait; the framework owns page creation,
visibility, selection, and focus restoration. Apps supply page procedures and
respond to `evPageChanged` for domain behavior. The host uses ordinary docking
and `set_host_page` toolbar projection. See [PageHost and Page](docs/page-host.md).

A Page owns docking in `orion/user/page.c`: SplitView branches and TabView leaves
are its direct content, without another host window. The window system handles
Page docking before app message handlers, preserving app-owned userdata. Common
controls are addressed through their registered classes and messages (`svGetPane`,
`tcMovePage`), keeping the user library independent of the common-controls library.
TabBar drags use Page capture and a themed overlay painted after its children.
Pane subtrees use reusable child surfaces, composited with the tab corner radius;
the drawing layer redirects their root-relative viewport and scissors. Splitters
reserve `theme.splitter.spacing` (Modern: 0, Classic: 2). Pane margins use normal
layout metadata and come from `theme.tab.pane_margin` (default 2). SplitView owns
the resize band covering both margins plus spacing and shows a centered two-pixel
tab-drop highlight. `evChildHitTest` gives that band priority over nested layout
branches through the window system's shared hit-test/dispatch path.
Reparenting preserves live content; Page collapses empty branches and cancels drags
on deactivation. See [Page docking](docs/page-docking.md).

Non-client hit-testing is one function: `window_nc_hit_test()` sends `evNcHitTest` (a proc may claim
the point) and otherwise answers `HT_CAPTION`, `HT_CLOSE`, `HT_MAXBUTTON`, `HT_GROWBOX` or `HT_CLIENT`;
the input router uses it to start drags and resizes and to resolve caption buttons on release. The
caption band has a single definition, `caption_extent(flags)`.

## Input And Coordinate Spaces

On iOS, `UI_INIT_SAFE_AREA` limits maximized windows to the native safe area.
The drawable still spans the screen. The platform posts a display resize when
its insets change so Orion updates the work area, painting, and hit-testing together.
Maximized toolbar windows with `WINDOW_EXTEND_SAFE_AREA` paint the toolbar behind
the top inset and extend their client down to the screen edge. Toolbar items and
input start below the top inset, and the window keeps the lateral safe bounds.

The window system owns parent-to-child routing and conversion. A window
procedure receives pointer coordinates in its own content space, including the
window's built-in scroll offset. Views must not compensate a second time.

| Space | Meaning |
|---|---|
| Platform screen | Native backend coordinates |
| Logical screen | Coordinates normalized to Orion's logical scale |
| Parent viewport | Visible area used to hit-test child frames |
| Window content | Local coordinates delivered to the target procedure |

Hit-test a child frame in parent viewport space, then convert to child content
space for delivery. Non-client areas such as title bars, built-in toolbars, and
scrollbars are intercepted by the window system before ordinary client input.
See [Window System](docs/window-system.md) and
[Messages & Events](docs/messages.md).

Two-finger transforms follow the same boundary: the iPad backend queues an
inline `ax_gesture_t` (centroid, previous centroid, incremental scale and
clockwise rotation). `event.c` routes `evGesture` through the child hierarchy,
converts both points into window-local coordinates before the content-view
transform, and retains the accepting window until end/cancel. Unhandled gestures
fall back to two-finger scrolling.
Windows with built-in scrollbars accept unhandled `evGesture` in the default
message handler. The scrollbar layer pans eligible axes by the centroid delta
in logical points, retaining fractional movement. Direct-touch samples carry
a timestamp so both finger routes use the scrollbar layer's coast and edge spring.
The router retains that window throughout the gesture, including when the
centroid leaves its viewport. Applications only maintain their scroll ranges
and respond to `evHScroll` / `evVScroll`; they do not translate touches or
apply wheel sensitivity. Canvas procedures may handle `evGesture` first to
apply their content view's zoom, rotation and pan.
`evPointerCancel` aborts the first finger's interaction before a gesture begins.
Apple Pencil strokes retain priority over finger gestures.

Middle-button dragging is framework navigation. The middle-pan router in
`event.c` chooses the nearest scrollable window or pannable content view under
the pointer, captures it, and sends `evGesture` begin/update/end notifications
with unit scale and zero rotation. Deltas use viewport points, so scrolling and
high zoom cannot distort movement. Built-in scrollbars clamp eligible axes and
publish ordinary `evHScroll` / `evVScroll` notifications; content views use their
existing transform. Release, Escape, pointer cancellation, focus loss, or an
unavailable target ends the drag. Applications need no middle-button handlers.

Ctrl+wheel is a one-shot `evMouseZoom` request routed under the pointer, with
an incremental scale and the local point before the content-view transform.
Content views zoom around that point by default through the same transform
arithmetic as pinch. Procedures can consume it to synchronize dependent UI or
block zoom during drawing. It does not participate in `evGesture` capture or
lifetime, and unhandled requests never fall back to scrolling.

One finger scrolls too. Finger samples carry `AX_POINTER_TOUCH` and a
timestamp; `touch_filter()` in `event.c` holds back a press over content whose
built-in scrollbars can move. A tap delivers the press and release together;
travelling past `TOUCH_SLOP` drives the same `evGesture` pan. Resting for
`TOUCH_HOLD_MS` delivers the press.
Before holding a press back, the router asks the window under the finger and its
ancestors `evQueryDrag`: `DRAG_NOW` (painting canvases, sliders)
takes the press at once, `DRAG_AFTER_HOLD` (library cards, sheet clips) is picked up after
`TOUCH_LONG_PRESS_MS`. A platform timer reports the hold while the finger rests;
sample timestamps decide when a busy main thread queues the timer late.

Windows can opt into a content view with `window_view_init()`. A single matrix
on the window owns content zoom, rotation, translation, and Retina scaling.
`orion/user/view.c` owns all transform arithmetic, including anchored gestures,
scroll positions, and visible content bounds. Gesture composition requires no
conversion through image coordinates.

The event router calls `send_pointer_message()` to deliver image/content
coordinates. Direct `send_message()` calls already use content coordinates.
Painting automatically applies that same matrix around the window procedure's
`evPaint` callback. Canvas code draws the image and selections directly in image
pixels, with no coordinate conversion or renderer-state manipulation.
Hand-tool dragging uses `window_view_begin_drag()` / `window_view_drag()`;
the router retains viewport pointer positions so high zoom cannot quantize panning.

For an enabled content view, a second `evPaint` callback has
`wparam = WINDOW_PAINT_OVERLAY` and uses ordinary viewport coordinates; this is
where fixed UI such as the magnifier is drawn. Child frames remain anchored in
the viewport, just as with scrolling. The window system owns clipping, and the
transform is restored before overlays and children are painted.

## Controls And Notifications

Controls are ordinary windows with registered classes and message contracts.
They own local interaction state and send notifications through `evCommand`:

```c
case evCommand:
  if (LOWORD(wparam) == ID_SAVE && HIWORD(wparam) == btnClicked) {
    app_save_document();
    return true;
  }
  return false;
```

The platform detects double-clicks and emits a button-down followed by the
double-click event for the second press. List controls select on button-down
and activate only on `evLeftButtonDoubleClick`; they must not detect a second
double-click with their own timer. Activation can synchronously replace the
rows or open a dialog, so duplicate notifications would act on different content.

This keeps application policy out of reusable controls. A control may expose
control-specific messages, but model mutation and workflow decisions stay in
the application controller. See [Controls](docs/controls.md).

## Declarative UI And Resources

`.orion` XML is the canonical representation for static forms, menus, toolbars,
accelerators, databases, and bindings. `orionc` compiles it into typed C
metadata. A `.orion` file that arrives at run time loads into the same
`form_def_t` through `form_library_load()` (`orion/commctl/form_loader.h`),
which follows orionc's rules and resolves bindings from the registered
databases' schemas.

Lua bindings are declarative too. A `.cgen` file (the schema of orca's code
generator) declares a module's functions with their argument and result types;
`cgen` generates the wrappers that check them, the `luaopen_` registration and
the module's reference in `docs/lua/`. No binding is written by hand; see
[Lua Add-ons](docs/scripting.md#bindings-are-generated).

Declarative resources are self-contained. A field such as
`field="db.posts.title"` names its database, table, and column; the form resolves
registered resources by name instead of requiring the caller to pass duplicate
context. This makes definitions serializable, previewable, and safe to reuse.

Use forms for dialogs or panels containing multiple standard controls. Use
registered window classes for custom visual behavior, and communicate with
those controls through messages and notifications.

## Layout

Layout behavior belongs to container classes:

- `StackView` arranges children along one axis; `WINDOW_FLEXSPACE` distributes
  remaining space among stack children.
- `GridView` owns explicit columns; columns without fixed width share available
  width.
- `Column` stacks its children vertically inside a grid.

Explicitly hidden children and empty `LABEL_COLLAPSE_EMPTY` labels do not participate in
layout measurement, arrangement, flex distribution, or spacing. `show_window()`
reflows ancestor layouts when visibility changes. An empty stack measures only
its padding (with the framework's one-pixel minimum), never its previous frame.
Hiding a parent preserves the intrinsic layout of its children, allowing forms
to measure and arrange before they are shown.

Measure computes desired sizes; arrange assigns final rectangles. Use
`get_client_rect()` for client-space work and the `rect_*` helpers for geometry.
Do not derive client layout from `win->frame`, which includes non-client chrome.

## Application Boundaries

For nontrivial apps, keep these responsibilities distinct:

| Layer | Owns | Must not own |
|---|---|---|
| Model | Persistent data, validation, CRUD, serialization | Windows, drawing, GL resources |
| Controller | App state, commands, active document, notifications | Pixel-level drawing or file parsing |
| View | Window procedures, painting, hit-testing, live controls | Project/database persistence policy |
| Layout | Measure, arrange, reflow, drop targets | App command dispatch |
| I/O | Archive, database, and file formats | Input routing or selection drawing |

UI-originated mutations must go through named commands. Commands update the
model, history, dirty state, layout/live views, and interested panels in one place.
Interactive commands capture their starting state before previews and commit once
on completion; cancellation restores that state without discarding redo. History
availability drives disabled menu and toolbar states, with commands also checking
availability when invoked through accelerators.

Image Editor and Pencil Test use document-owned transactions and opaque complete
checkpoints for pixel, selection, layer, palette, and frame edits. See their
[command and history architecture](apps/imageeditor/ARCHITECTURE.md) for ownership,
failure guarantees, extension rules, and regression coverage.

## Scrolling

`WINDOW_HSCROLL` and `WINDOW_VSCROLL` add framework-owned scrollbars to a
content window. The view publishes range, page, and position with
`set_scroll_info()` and handles `evHScroll` / `evVScroll` notifications.
Standalone `win_scrollbar` controls are reserved for layouts where the
scrollbar is an independent child.

Pixel controls publish unpadded dimensions and content/viewport insets through
`window_set_scroll_content()`. The window owns padded ranges, gutter resolution,
resize clamping and `window_ensure_rect_visible()`. Controls derive item bounds
from `window_scroll_content_rect()` and use the same rectangles for hit-testing,
reveal and painting through `window_scroll_rect_to_client()`. Managed root and
child windows both paint in client space; fixed report headers are viewport
insets. TileGrid uses the same conversions for its arranged child frames.

The framework owns scrollbar hit-testing, drag behavior, wheel routing, and
coordinate adjustment. The view owns content extent and painting at
`content_position - scroll_position`. See [Scrollbars](docs/scrollbars.md).

## Rendering

Platform creates and owns the native graphics surface. `ui_begin_frame()` makes
the context current and binds the platform framebuffer; `ui_end_frame()`
presents it. Applications use Orion drawing and renderer APIs inside
`evPaint`. Raw rendering state belongs in rendering/view modules, never in
persistent model objects.

Screenshots use the same framebuffer boundary. `ui_request_screenshot()` waits
for a fully painted frame, while `ui_save_screenshot()` captures the current
completed frame immediately. The path extension selects PNG or JPEG encoding.

### Compositing

Orion follows the Windows DWM model. Only root windows are redirected: each paints into a
compositor-owned surface (`window_surface()`, keyed by window; `window_has_surface()` is the only
question callers ask), children share their root's surface, and window procs never bind targets or
issue GL. A move, z-order change or activation recomposes without repainting; only
`invalidate_window()` repaints a surface. `composite_root_windows()` describes each visible surface
(frame, corner radius, shadow, border from `window_composition_attr()`, defaulting to theme and state;
override with `window_set_composition_attr()`) and `R_Composite()` in the renderer draws shadows, SDF
corners and the border, then presents. Surfaces are allocated at `ui_surface_px()` physical pixels, using
the same float scale (`ui_surface_scale()`) in paint and composite. `window_capture()` reads a root
surface (≈ `PrintWindow`); `ui_save_screenshot()` reads the composed frame. Raster state goes through
`R_BindWindowTarget`, `R_SetViewport` and `R_SetScissor`; `orion/user` contains no `gl*` calls.

### Window styles

`window_t.flags` is 64 bits. Bits 0-15 are class styles (`BUTTON_*`, `SLIDER_VERTICAL`), 16-31 generic
window styles, and bits 32+ extended styles and state (`WINDOW_TITLETOOLBAR`, `WINDOW_NOCOLLAPSE`,
`WINDOW_STATE_MAXIMIZED`, `WINDOW_MAXIMIZEBOX`). Keep masks 64-bit:
`~flag` on a 32-bit constant clears the high word.

### Color and Alpha

Public packed colors use sRGB-encoded RGB and linear alpha in `0xAABBGGRR`
order (R is the low byte). `WEB(0xRRGGBB)` accepts CSS-style hex and converts
to that packed layout. `ui_srgb_to_linear()` and `ui_linear_to_srgb()` implement
the piecewise sRGB transfer curve; use them at CPU boundaries rather than a
gamma-2.2 approximation.

Orion composites as CSS does: colours stay sRGB-encoded, are premultiplied in
that encoding and blend as they are, so `rgba(0,0,0,.5)` over white is `#808080`
and gradients interpolate between encoded endpoints, as in a browser
(`tests/css_conformance_test.c` holds Orion to headless Chrome).

`R_CreateTextureRGBA()` is a raw RGBA8 data texture for masks, indices, glyph
cells and legacy numerical data. `R_CreateTextureSRGBA8()` accepts straight
sRGB RGBA8 source pixels and stores them premultiplied in sRGB as plain
`GL_RGBA8`: sampling returns the bytes as they are. The renderer tracks this
role so ordinary sprite draws apply opacity to RGB and alpha together. Alpha is
coverage. A texture created outside the renderer as `GL_SRGB8_ALPHA8` (a 3D
view's linear-light target) is decoded by GL on sampling; the sprite programs
encode it again (`ui_texture()` in `share/shaders/clip.frag.glsl`), so it shows
its sRGB colour.

Root-window caches are `GL_RGBA8`, written with framebuffer sRGB conversion
off. Screen composition uses one reusable physical-pixel target. `AUTO` is the
default and uses `GL_RGBA16F` when the backend supports renderable, blendable
float targets, otherwise `GL_RGBA8`; both hold the same sRGB values. Select a
comparison mode with `R_SetScreenCompositionMode(R_SCREEN_COMPOSITION_SRGB8)`
or `R_SetScreenCompositionMode(R_SCREEN_COMPOSITION_FP16)`, or set
`ORION_SCREEN_COMPOSITION=srgb8|fp16|auto` before startup. The renderer logs
the chosen mode, dimensions, memory per pixel and any fallback.

The final pass copies the composition to the window as it is, decoding it only
for a backend that encodes sRGB attachments on write (OpenGL ES). macOS
windows, Wayland/X11 EGL surfaces and iOS drawable layers declare sRGB where
the platform API supports it. PNG screenshots and still/APNG exports carry an
`sRGB` declaration and store straight-alpha sRGB8 bytes.
`R_ReadTextureSRGBA8()` reads a colour texture back unpremultiplied, while raw
data bytes are preserved unchanged. PNG/JPEG/BMP import uses sRGB for untagged
files. PNGs with unsupported ICC/cICP/gamma-only metadata, JPEGs with ICC
profiles, and PNGs above 8 bits are rejected with a diagnostic because the
document model remains 8-bit RGBA and this build has no ICC transform library.
BMP color metadata is not transformed; decoded BMP colors are treated as sRGB.

Glyphs blend their coverage with a contrast curve that depends on the text's
luminance, as Skia's does: light text on a dark ground gains weight, dark text
a little (`sprite_copy.frag.glsl`, fitted to Chrome's ink for IBM Plex Sans).

CPU layer compositing (`ui_composite_srgba8`), layer blend modes, merges and
background compositing use the same sRGB source-over as the GPU renderer.
Image-editor effect shaders unpremultiply their samples and premultiply their
output in sRGB. Picture resampling (`user/image.h`) still filters in linear
light.

The [shared shader module](docs/shaders.md) owns generated GLSL interfaces,
program compilation and typed uniform submission for built-in renderer programs.

## Theme System

The theme system provides a runtime-switchable drawing vtable (`theme_t`) that
separates visual policy from control logic.

### Vtable Drawing Dispatch

Controls never paint themselves conditionally per theme.  Instead each control
calls the active theme through `theme_draw()`:

```c
theme_draw(THEME_PART_BUTTON, r, state);
theme_draw(THEME_PART_CHECKBOX, box_r, state | (checked ? CTRL_SELECTED : 0));
theme_draw(THEME_PART_FIELD, field_r, state);
```

Part identifiers combine class and part in a single enum (for example,
`THEME_PART_TOOLBAR_SPLIT_ARROW`), avoiding invalid class/part pairs. Bevels are
private Classic helpers. The dispatch wrapper removes hover/pressed flags from
disabled states and rejects invalid part identifiers with a diagnostic.

Themes paint fields, tabs, headers, menu surfaces, toolbars, panels and scrollbar
parts. Window chrome and statusbar callbacks also own caption/text/glyph drawing.
The window system keeps viewport setup, scrollbar geometry, visibility and input;
controls keep content layout and application icons/text. No theme callback
receives a window pointer. Shell code only selects the theme through `set_theme()`.

The vtable callbacks receive logical bounds and a `ctrl_state_t` bitmask of
orthogonal flags (`CTRL_HOVER`, `CTRL_PRESSED`, `CTRL_SELECTED`,
`CTRL_DISABLED`, `CTRL_FOCUSED`, `CTRL_DEFAULT`).  Themes may not dispatch
messages, query control internals, or mutate state — they call `fill_rect()`
and other low-level primitives only.

### Switching Themes

`set_theme(style)` performs the full switch atomically:

1. Validates the style, required callbacks and metrics; invalid requests leave the active theme unchanged.
2. Calls `apply_palette()` — writes `g_sys_colors` with the new palette.
3. Broadcasts `evThemeChanged` depth-first to every window.
4. Invalidates all visible roots; posts `evResize` if scrollbar gutter width changed.

`evThemeChanged` handlers see the new palette immediately via `get_sys_color()`.
Calls made during a switch are rejected. Notifications are queued; handlers must
not trigger another theme switch in response to `evThemeChanged`.

### Palette Ownership

Each theme owns its palette; `apply_palette()` is the sole writer during a
switch.  `set_sys_colors()` applies runtime overrides on top of the active
theme and is unrelated to `set_theme()`.  See `orion/user/theme.h` for the
full contract including metric fields (`scrollbar.width`, `scrollbar.overlay`,
`control.press_icon_offset`, `button.corner_radius`, `control.padding`).

## Debugging The Message Pipeline

For an interaction bug, follow ownership in order:

1. Confirm the platform event reaches Orion.
2. Confirm the correct top-level and child target.
3. Confirm delivered coordinates and scroll position.
4. Confirm the child notification and packed command ID.
5. Confirm the controller mutation.
6. Confirm invalidation and repaint.

Keep routine interaction logging behind debug flags, disabled by default.
Framework diagnostics should include the module prefix, window ID, and rejected
values. Avoid per-frame logging.

## Design Rules

- Prefer existing controls, messages, flags, and layout metadata.
- Add a new primitive only when existing abstractions cannot express behavior.
- Keep one canonical representation per concept.
- Use class/procedure-driven behavior instead of global mode switches.
- Keep drawing and hit-testing in the same explicit coordinate space.
- Keep persistent models free of live `window_t *` and renderer resources.
- Use accelerators for shortcuts and route them through normal commands.
- Use declarative forms for static multi-control dialogs and panels.
