# Historical design notes

These proposals and examples describe earlier versions. Check current APIs before relying on them.

### Window Class Enhancements (Planned)

**Goal**: Move control defaults (dimensions, flags, behavior) from scattered macros/code into the window class registry, enabling cleaner .orion files and eliminating redundant attributes.

**Architecture**:
Extend `window_class_t` (already exists in `user/window.c`) with default properties:
```c
typedef struct window_class_s {
  const char *name;           // "button", "textedit", "reportview", etc.
  winproc_t proc;             // window procedure

  // NEW: Default properties
  int16_t default_width;      // -1 = stretch, 0 = measure content, >0 = fixed
  int16_t default_height;     // natural height for this control type
  flags_t default_flags;      // WINDOW_FLEXSPACE, WINDOW_VSCROLL, etc.
  uint8_t default_h_align;    // LAYOUT_ALIGN_STRETCH, etc.
  uint8_t default_v_align;
} window_class_t;
```

**Benefits**:
1. **Single source of truth**: Button height (19px) defined once in button class, not scattered across macros, paint code, and .orion files
2. **Cleaner .orion files**: Flags like `WINDOW_VSCROLL` come from `reportview` class automatically
3. **HTML/CSS-like declarative UI**: Forms specify width, height flows from content; controls use class defaults unless overridden
4. **Type safety**: Can't accidentally create a button with wrong dimensions

**Form Height Rules**:
- **Fixed-content forms**: specify `width="X"` only, omit `height=` — it auto-calculates from children
  - Forms with only fixed-size controls (labels, buttons, textedit, checkboxes, separators, sliders)
  - Forms where `<space>` elements only expand **horizontally** (in horizontal stacks to push buttons)
  - Example: `<form name="new_image" width="180">` (no height needed)

- **Flex-content forms**: specify both `width="X" height="Y"` when they contain **vertically expanding** flex controls
  - `<multiedit flags="WINDOW_FLEXSPACE">` — text editor that expands/shrinks vertically
  - `<reportview flags="WINDOW_FLEXSPACE">` — scrolling list that expands/shrinks vertically
  - `<grid flags="WINDOW_FLEXSPACE">` — grid container that expands/shrinks vertically
  - Example: `<form name="new_post" width="272" height="250">` (multiedit needs space to expand)

- **Key distinction**: horizontal `<space>` elements (used to push buttons left/right) don't count as "flex content" for height calculation — they expand horizontally, not vertically, so form height is still auto-calculable

**Example Transformation**:
```xml
<!-- BEFORE: Explicit everything -->
<form name="new_image" frame="0 0 180 84">
  <grid spacing="4">
    <column width="48" flags="0">
      <label text="Width:" flags="0" />
      <label text="Height:" flags="0" />
    </column>
    <column flags="WINDOW_FLEXSPACE">
      <textedit name="width" flags="0" />
      <textedit name="height" flags="0" />
    </column>
  </grid>
  <separator flags="0" />
  <stack orientation="horizontal">
    <space flags="WINDOW_FLEXSPACE" />
    <button text="OK" flags="BUTTON_DEFAULT" />
    <button text="Cancel" flags="0" />
  </stack>
</form>

<!-- AFTER: Class defaults + auto-height -->
<form name="new_image" width="180">  <!-- height auto-calculated -->
  <grid spacing="4">
    <column width="48">
      <label text="Width:" />   <!-- height=13 from label class -->
      <label text="Height:" />
    </column>
    <column>  <!-- auto-expands, no flag needed -->
      <textedit name="width" />  <!-- height=13 from textedit class -->
      <textedit name="height" />
    </column>
  </grid>
  <separator />  <!-- height=1 from separator class -->
  <stack orientation="horizontal">
    <space />  <!-- WINDOW_FLEXSPACE from space class -->
    <button text="OK" flags="BUTTON_DEFAULT" />  <!-- height=19 from button class -->
    <button text="Cancel" />
  </stack>
</form>
```

**Implementation Phases**:
1. ✅ **Phase 0** (complete): Auto-height measurement for fixed-content forms
2. **Phase 1**: Extend `window_class_t` with default property fields
3. **Phase 2**: Register built-in control classes with their defaults (button=19px, textedit=13px, separator=1px, etc.)
4. **Phase 3**: Update `evMeasure` handlers to use class defaults when instance doesn't override
5. **Phase 4**: Update `orionc` compiler to omit redundant attributes matching class defaults
6. **Phase 5**: Gradually migrate .orion files using tool-assisted refactoring

**Control Class Defaults** (to be registered):
```c
// commctl/button.c
window_class_t button_class = {
  .name = "button",
  .proc = win_button,
  .default_height = 19,
  .default_flags = 0,
};

// commctl/edit.c
window_class_t textedit_class = {
  .name = "textedit",
  .proc = win_edit,
  .default_height = 13,
  .default_flags = 0,
};

// commctl/columnview.c
window_class_t reportview_class = {
  .name = "reportview",
  .proc = win_report_view,
  .default_height = 100,  // ~6 rows
  .default_flags = WINDOW_VSCROLL | WINDOW_NOTITLE | WINDOW_NORESIZE,
};

// commctl/separator.c
window_class_t separator_class = {
  .name = "separator",
  .proc = win_separator,
  .default_height = 1,
  .default_flags = 0,
};

// Special: space element
window_class_t space_class = {
  .name = "space",
  .proc = win_spacer,  // minimal proc, just handles evMeasure
  .default_width = 0,
  .default_height = 0,
  .default_flags = WINDOW_FLEXSPACE,  // Always flexible
};
```

**Override Precedence**:
```
Class defaults < Form/parent hints < Instance attributes (.orion)
```

**Migration Strategy**:
- Keep backward compatibility: explicit `frame=` and `flags=` continue to work
- New forms can use cleaner syntax immediately
- Tool-assisted migration: script to remove redundant attributes from existing .orion files
- Deprecate (but don't remove) verbose syntax over time

**Status**: Design phase complete. Ready for implementation when prioritized.

### Recent Bug Fixes and Lessons

**Grid layout star sizing (May 2026)**
- **Issue**: Grid columns only expanded when marked with `WINDOW_FLEXSPACE`, leaving other columns at 1px minimum width
- **Root cause**: Implementation checked `WINDOW_FLEXSPACE` flag instead of absence of explicit width
- **Fix**: Changed `commctl/layout.c` to distribute space among all columns without `layout_fixed_w > 0`, ignoring flex flags for grids
- **Semantics**: Now matches WPF Grid where `<ColumnDefinition Width="*" />` columns automatically divide available space evenly
- **Lesson**: Grid and stack are different layout models — don't conflate their space-allocation flags

**Reportview scrolling in auto-layout containers (May 2026)**
- **Issue**: Mouse wheel didn't scroll; clicking after scrolling selected wrong items
- **Root cause**: Used `win->frame.h` directly instead of `get_client_rect()`, which gave wrong dimensions when reportview was inside grid/stack containers
- **Fix**: Updated `commctl/columnview.c` to consistently use `get_client_rect(win)` for all scroll calculations, paint dimensions, and content sizing
- **Affected functions**: `rv_content_width()`, `rv_sync_scroll()`, `rv_paint_report_view()`, `evVScroll` handler
- **Lesson**: Always use `get_client_rect()` for client-space dimensions; `win->frame` includes title bars, scrollbars, and other chrome that varies by context

**Toolbar internals moved to toolbar host userdata (May 2026)**
- **Issue**: `window_s` carried toolbar internals (`toolbar_children`, strip state, button size), coupling unrelated window logic to toolbar implementation details.
- **Fix**: Added a dedicated toolbar host window (`win_toolbar`) and moved toolbar runtime state to `toolbar_state_t` stored in `win->toolbar->userdata`.
- **How to access**: Use `window_toolbar_state(win)` and read toolbar children from `tb->children`; do not add fields back onto `window_s`.
- **Lesson**: Keep control/container internals in control-owned userdata, not in generic window core structs.

**Sidebar width ownership moved to sidebar child (May 2026)**
- **Issue**: Parent windows stored separate sidebar width state (`sidebar_width`) that drifted from child layout/frame state.
- **Fix**: Sidebar width now lives on the sidebar child (`win->sidebar`): desired width in `win->sidebar->layout.layout_fixed_w`, effective fallback from `win->sidebar->frame.w`.
- **Lesson**: Prefer child-owned layout state over duplicating parallel width fields on the parent.

**Child ID counter removed from window_s (May 2026)**
- **Issue**: `window_s.child_id` was mutable parent state used only as an incrementing allocator.
- **Fix**: Replaced with computed allocation (`next_child_id(parent)`) scanning existing `children` and toolbar children.
- **Lesson**: Avoid storing redundant counters when IDs can be derived from the live tree safely.
