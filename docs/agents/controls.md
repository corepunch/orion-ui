## Code Architecture and Conventions

### Version 1.0 Refactor Policy (Required)

- Orion is treated as **1.0-first**: prioritize clean current design over preserving legacy behavior.
- Do not add backward-compatibility shims, aliases, fallback fields, dual-path APIs, or migration adapters unless explicitly requested.
- When introducing a new approach, update the existing codebase to that approach directly and remove superseded patterns in the same change.
- Prefer one canonical representation per concept (no duplicate old/new fields or lookup keys).

### Directory Structure
- `user/` contains window management, message queue, drawing primitives, and text rendering
- `kernel/` contains SDL event loop, initialization, and joystick/gamepad support
- `commctl/` contains reusable UI controls (buttons, checkboxes, edit boxes, labels, lists, comboboxes, console)
- `examples/` contains example programs demonstrating framework usage
- `ui.h` is the main header that includes all UI subsystems

### WinAPI Philosophy
- The codebase stays close to **WinAPI style** — but uses snake_case for function and type names instead of PascalCase
- When implementing new features, think "how would this be done in WinAPI?" and follow those patterns
- If a required feature is missing from the core framework (e.g., hotkeys/accelerators, timers, clipboard), **add it to the framework** — do not implement workarounds in application code (e.g., do not handle `WM_KEYDOWN` manually where `WM_COMMAND` from an accelerator is the correct mechanism)
- Common WinAPI patterns to follow: message loops, window procedures, control notifications via `WM_COMMAND`, `HIWORD`/`LOWORD` packing, resource tables (menus, accelerators), dialog modal loops
- For plugin-provided **UI controls/windows**, use WinAPI-style integration only: register classes, instantiate by class name (`create_window(..., "class_name", ...)`), pass creation state via `lparam`, and communicate through messages/notifications (`evCommand`, control-specific messages). Do **not** design C function-table APIs for window controls unless the feature is explicitly non-window service logic.
- **Reuse existing framework features.** Orion already has toolbars (`WINDOW_TOOLBAR`), toolbar buttons (`tbAddButtons`), bitmap strips (`bitmap_strip_t`), accelerators, dialogs, status bars, etc. When coverage is unclear, search the relevant subsystem once and reuse the result.

### Reuse-First Architecture Rule (Required)

- **Add new primitives only when reuse is truly impossible.** If existing windows, classes, messages, flags, or layout metadata can express the behavior, use them.
- **Do not create parallel configuration models.** If orientation/state already exists in flags or class semantics, do not add duplicate fields like separate `layout_orientation` state.
- **Do not add duplicate declarative knobs for existing behavior.** If layout type is already represented by class/proc (`stack`, `grid`, `column`), do not add another independent selector that encodes the same thing.
- **Prefer class/proc-driven behavior over global mode switches.** In WinAPI style, behavior belongs to window classes and message handlers, not to app-wide enum dispatchers.
- **For layout engines, split by responsibility.** Avoid one monolithic layout function with long `if (stack)`, `if (grid)`, `if (column)` chains. Keep shared math in helpers, but keep container-specific measure/arrange logic in focused functions tied to each container type.

### Declarative Forms Must Be Self-Contained (Critical)

**Principle:** When declarative forms use full path syntax (`field="db.table.field"`), they must be completely self-contained. Never require external context as function parameters when the form already knows that context.

**Wrong - leaky abstraction:**
```c
// Form already knows db_name="db" from field="db.posts.title"
// Why pass it again? This breaks the declarative model.
show_db_dialog(&form, "Edit Post", parent, db, post_id);
                                           ^^
                                           redundant!
```

**Correct - self-contained:**
```c
// Form looks up database by name internally - no external context needed
show_db_dialog(&form, "Edit Post", parent, post_id);
```

**Implementation pattern:**
- Use a **registry pattern** for declarative resources (databases, themes, locales, etc.)
- Forms with `field="db.table.field"` → store `db_name`, look up via `get_database_by_name()`
- Forms with `theme="dark"` → look up via `get_theme_by_name()`
- Forms with `locale="fr_FR"` → look up via `get_locale_by_name()`
- Never duplicate context that's already encoded in the declarative definition

**Application startup pattern:**
```c
// Register resources once at startup
database_t *db = create_database("db", "SimpleXMLDatabase", "data.xml");
register_database("db", db);

// Now all forms with field="db.table.field" are self-contained
// No need to pass database instances around
```

**Why this matters:**
- ✅ True declarative programming - forms are pure data, not code
- ✅ Impossible to pass wrong database instance (compile-time guarantee)
- ✅ Consistent with "field= knows everything" philosophy
- ✅ Reduces function parameters and API surface
- ✅ Forms can be serialized, transmitted, hot-reloaded without code changes
- ❌ Passing external context breaks the declarative model
- ❌ Creates opportunity for runtime mismatch bugs (wrong db passed)
- ❌ Makes forms dependent on caller context instead of self-describing

**When to deviate:** Only if the resource is genuinely dynamic and cannot be named at form definition time (extremely rare). If you can name it, register it.

### Scrollbars — Built-in vs. Standalone

**`WINDOW_HSCROLL` / `WINDOW_VSCROLL` — built-in scrollbars on a window**

Set these flags at creation time on the window whose **content** scrolls.  The
framework paints the bars automatically and intercepts mouse events in their
area before calling `win->proc`.  Call `set_scroll_info()` to describe the
content range; handle `evHScroll` / `evVScroll` for
position changes.

```c
// Correct: built-in scrollbars on the scrollable content window
window_t *view = create_window("View",
    WINDOW_HSCROLL | WINDOW_VSCROLL,
    MAKERECT(0, 0, w, h), parent, my_view_proc, NULL);

// In evCreate (or whenever content/zoom changes):
scroll_info_t si = {
    .fMask = SIF_RANGE | SIF_PAGE | SIF_POS,
    .nMin  = 0,
    .nMax  = content_w,   // total content size
    .nPage = view_w,      // visible viewport size
    .nPos  = pan_x,       // current offset
};
set_scroll_info(view, SB_HORZ, &si, false);

// Handle scroll notifications:
case evHScroll:
    state->pan_x = (int)wparam;
    sync_scrollbars(win, state);
    invalidate_window(win);
    return true;
case evVScroll:
    state->pan_y = (int)wparam;
    sync_scrollbars(win, state);
    invalidate_window(win);
    return true;
```

**`win_scrollbar` — standalone scrollbar control**

When a scrollbar needs to exist as an independent child window (custom
layouts), use `win_scrollbar`.  Orientation comes from `lparam`:
`(void *)0` = horizontal, `(void *)1` = vertical.  Do **not** set
`WINDOW_HSCROLL` or `WINDOW_VSCROLL` on the scrollbar window itself.

```c
window_t *vsb = create_window("", WINDOW_NOTITLE | WINDOW_NOFILL,
    MAKERECT(w - 8, 0, 8, h - 8),
    parent, win_scrollbar, (void *)1 /* SB_VERT */);

scrollbar_info_t info = { 0, content_h, view_h, pos };
send_message(vsb, sbSetInfo, 0, &info);
```

**Common scrollbar mistakes to avoid**

| ❌ Wrong | ✅ Correct |
|---|---|
| Setting `WINDOW_HSCROLL` on a `win_scrollbar` child to indicate orientation | Pass `(void *)0` or `(void *)1` as `lparam`; those flags are for the **parent** |
| Creating `win_scrollbar` children when you want built-in scrollbars | Add `WINDOW_HSCROLL`/`WINDOW_VSCROLL` to the scrollable window and call `set_scroll_info()` |
| Manually painting scrollbar children from the parent `evPaint` | The framework paints built-in bars automatically after calling `win->proc` |
| Forwarding mouse events to scrollbar children | Not needed; the framework intercepts clicks in the bar area before `win->proc` |
| Handling `sbChanged` for built-in scrollbars | Handle `evHScroll` / `evVScroll` |
| Forgetting scrollbar interdependence | If one bar appears it shrinks the viewport on the other axis — re-check both `need_h` / `need_v` after setting either |

### Toolbars and Bitmap-Strip Icon Buttons

**WINDOW_TOOLBAR — built-in toolbar strip above a window's client area**

Any window can have a toolbar strip by setting the `WINDOW_TOOLBAR` flag at creation time. The strip is painted automatically by the framework above the title bar. Buttons are added with `tbAddButtons`, each described by a `toolbar_button_t {icon, ident, active}` where `icon` is a `sysicon_*` value from `user/icons.h`.

**Built-in system icons (sysicon_\* / SYSICON_BASE)**

Orion ships a 20x20 grid PNG icon sheet.  In the source tree, the asset lives at `share/icon_sheet_16x16.png`; at runtime it is deployed and loaded from `share/orion/icon_sheet_16x16.png` automatically at startup.  All ~398 icons are listed in `user/icons.h` as `sysicon_<name>` enum values starting at `SYSICON_BASE` (0x10000).  When a toolbar button's `icon` field is `>= SYSICON_BASE` the engine draws it from the built-in sheet — **no `tbLoadStrip` call is needed**.

```c
#include "user/icons.h"

// Correct: use sysicon_* values directly — framework sources them from
//          the built-in PNG sheet automatically.
static const toolbar_button_t kDocToolbar[] = {
  { sysicon_add,    ID_FILE_NEW,  0 },
  { sysicon_folder, ID_FILE_OPEN, 0 },
  { sysicon_save,   ID_FILE_SAVE, 0 },
};
send_message(doc, tbAddButtons,
             sizeof(kDocToolbar)/sizeof(kDocToolbar[0]),
             (void *)kDocToolbar);
```

For `win_toolbar_button` windows, use `ui_get_sysicon_strip()` to obtain the pre-loaded strip and pass `sysicon_X - SYSICON_BASE` as the index:

```c
bitmap_strip_t *s = ui_get_sysicon_strip();
if (s)
    send_message(btn, btnSetImage,
                 (uint32_t)(sysicon_add - SYSICON_BASE), s);
```

**win_toolbar_button + bitmap_strip_t — sprite-sheet icon buttons (TB_ADDBITMAP style)**

When icons come from a *custom* PNG sprite sheet (not the built-in sheet), use `win_toolbar_button` and `bitmap_strip_t`. This is the Orion equivalent of WinAPI's `TB_ADDBITMAP` / `TBBUTTON.iBitmap`:
- Load the strip once; store a single `bitmap_strip_t {tex, icon_w, icon_h, cols, sheet_w, sheet_h}`.
- Each button stores only an integer **index** (iBitmap). The icon at index `n` occupies tile `(n % cols, n / cols)`.
- Send `btnSetImage(wparam=index, lparam=&strip)` — the button owns a private copy, the caller needs no lifetime guarantee.

```c
// Correct: one strip loaded once, each button gets only an index
bitmap_strip_t strip = { .tex=tex, .icon_w=16, .icon_h=16,
                         .cols=2, .sheet_w=32, .sheet_h=160 };
for (int i = 0; i < NUM_TOOLS; i++) {
    window_t *btn = create_window(tool_names[i], flags,
        MAKERECT(bx, by, bw, bh), parent, win_toolbar_button, NULL);
    send_message(btn, btnSetImage, (uint32_t)tool_icon_idx[i], &strip);
}
```

**Common mistakes to avoid**

| ❌ Wrong | ✅ Correct |
|---|---|
| Per-button `{col, row, sheet_w, sheet_h}` stored in a custom struct | Single `bitmap_strip_t` shared across all buttons; each button stores only an **index** |
| Adding a `BUTTON_BITMAP` flag to `win_button` | Use `win_toolbar_button` proc (separate class for bitmap buttons) |
| Handling icon clicks in a custom `WM_LBUTTONDOWN` in a palette window proc | Use `WINDOW_TOOLBAR` + `tbAddButtons`; clicks fire `tbButtonClick` |
| Inventing a bespoke floating-window class for a toolbar | Use `WINDOW_TOOLBAR` on the document window, or a separate toolbar window with `win_toolbar_button` children |
| Hard-coding texture dimensions (`TOOLS_TEX_W/H`) | Derive `cols` from the actually loaded PNG width: `cols = loaded_w / icon_w` |
| Calling `tbLoadStrip` just to use common icons | Use `sysicon_*` values directly — the engine loads the built-in sheet automatically |
