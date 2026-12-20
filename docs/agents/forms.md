## Common Tasks

### Adding a New Control
1. Create implementation file in `commctl/` directory (e.g., `newcontrol.c`)
2. Add window procedure function following pattern `win_newcontrol()`
3. Declare the window procedure in `commctl/commctl.h`
4. Handle at minimum: WM_CREATE, WM_PAINT, WM_DESTROY, and any control-specific messages
5. Add usage example to README.md if it's a major control

### Creating a Dialog or Panel with Multiple Controls (use forms)

**Always use `form_def_t` + `show_dialog_from_form()` for any dialog or panel
that contains two or more standard controls.**  Never build children imperatively
inside `evCreate` when a static form definition can express the
same layout.

**Prefer `.orion` XML files over in-code form definitions** — the orionc compiler generates clean C headers from declarative XML, making dialogs easier to maintain and preview.

#### Option 1: Declarative .orion Files (Recommended)

Create an `.orion` XML file in your example directory:

```xml
<?xml version="1.0" encoding="UTF-8"?>
<orion version="1" name="myapp" title="My App Dialogs">
  <forms>
    <form name="my_dialog"
          title="My Dialog"
          frame="0 0 200 100"
          flags="WINDOW_DIALOG | WINDOW_NOTRAYBUTTON"
          auto_layout="1"
          spacing="8"
          padding="8">
      <grid name="fields" spacing="4">
        <column name="labels" width="48">
          <label name="lbl_name" text="Name:" />
        </column>
        <column name="inputs" flags="WINDOW_FLEXSPACE">
          <textedit name="edit_name" value="1" text="" />
        </column>
      </grid>
      <separator name="sep" />
      <stack name="actions" orientation="horizontal" spacing="6">
        <space name="flex" />
        <button name="ok" value="2" text="OK" flags="BUTTON_DEFAULT" />
        <button name="cancel" value="3" text="Cancel" />
      </stack>
    </form>
  </forms>
</orion>
```

Compile with orionc:
```bash
build/bin/orionc --input examples/myapp/myapp.orion \
                 --output build/generated/examples/myapp/myapp.h \
                 --prefix myapp
```

Use in code:
```c
#include "build/generated/examples/myapp/myapp.h"

// Children already exist and are laid out automatically
show_dialog_from_form(&myapp_form_my_dialog, "My Dialog", parent, my_dlg_proc, &st);
```

#### Option 2: In-Code Form Definitions (Legacy)

```c
// ── 1. Declare children (static, compile-time) ────────────────────
static const form_ctrl_def_t kMyDlgChildren[] = {
  { FORM_CTRL_TEXTEDIT, 1, {60, 8, 80, 13}, 0,              "",       "name"   },
  { FORM_CTRL_BUTTON,   2, {50,30, 40, 13}, BUTTON_DEFAULT, "OK",     "ok"     },
  { FORM_CTRL_BUTTON,   3, {94,30, 50, 13}, 0,              "Cancel", "cancel" },
};
static const form_def_t kMyDlg = {
  .name="My Dialog", .w=160, .h=52,
  .children=kMyDlgChildren, .child_count=3,
};

// ── 2. Window procedure — children already exist at evCreate ──
static result_t my_dlg_proc(window_t *win, uint32_t msg,
                             uint32_t wparam, void *lparam) {
  switch (msg) {
    case evCreate:
      win->userdata = lparam;
      set_window_item_text(win, 1, "default value"); // populate at runtime
      return true;
    case evPaint:
      draw_text_small("Name:", 4, 11, get_sys_color(brTextDisabled));
      return false;
    case evCommand:
      if (HIWORD(wparam) == btnClicked) {
        window_t *src = (window_t *)lparam;
        if (src->id == 2) { end_dialog(win, 1); return true; }
        if (src->id == 3) { end_dialog(win, 0); return true; }
      }
      return false;
    default: return false;
  }
}

// ── 3a. Show as modal dialog ────────────────────────────────────────
// show_dialog_from_form() auto-centers, adds WINDOW_DIALOG flags, runs loop.
show_dialog_from_form(&kMyDlg, "My Dialog", parent, my_dlg_proc, &st);

// ── 3b. Instantiate as modeless / embedded window ──────────────────
create_window_from_form(&kMyDlg, x, y, parent, my_dlg_proc, NULL);
```

**Key rules:**
- `form_ctrl_def_t` supports: `FORM_CTRL_BUTTON`, `FORM_CTRL_CHECKBOX`,
  `FORM_CTRL_LABEL`, `FORM_CTRL_TEXTEDIT`, `FORM_CTRL_LIST`, `FORM_CTRL_COMBOBOX`.
- `show_dialog_from_form()` handles centering and dialog flags — no
  `MAKERECT((sw-W)/2, ...)` boilerplate needed.
- Runtime values (initial edit text, checkbox states) are set inside
  `evCreate` via `set_window_item_text()` / `get_window_item()` —
  the children are already present when that message fires.
- For modeless top-level windows or custom form instantiation, use
  `center_window_rect()` after `adjust_window_rect()` instead of duplicating
  screen/owner centering logic locally.
- The form editor (see `examples/formeditor/`) can generate the struct literals
  directly in its saved `.h` output.

### Auto-Layout System

Orion provides a **WPF-inspired auto-layout system** for dynamic window sizing and positioning. Enable it on a form or container by including `WINDOW_AUTO_LAYOUT` in the window flags; children are then arranged automatically using stack or grid layouts.

#### Layout Properties

**Container type** is determined by `class_name` (or the element tag in `.orion` XML):
- `"stack"` — arranges children in a row or column
- `"grid"` — arranges children using explicit `<column>` elements (star sizing)
- `"column"` — single column of a grid container

**Orientation and flags on a stack control:**
- `WINDOW_STACK_HORIZONTAL` in `flags` — horizontal (left-to-right) layout
- Without `WINDOW_STACK_HORIZONTAL` — vertical (top-to-bottom) layout (default)
- `WINDOW_FLEXSPACE` — child expands to fill remaining space along the stack axis

**Per-window layout state** (`win->layout.*`):
- `win->layout.layout_spacing` — gap between direct children (pixels)
- `win->layout.layout_padding` — inner padding `irect16_t {l, t, r, b}`
- `win->layout.layout_margin` — outer margin when inside a layout container
- `win->layout.layout_fixed_w` / `win->layout.layout_fixed_h` — declarative size hints

**Child alignment** (`win->layout.h_align` / `win->layout.v_align`): `LAYOUT_ALIGN_STRETCH` (default), `LAYOUT_ALIGN_START`, `LAYOUT_ALIGN_CENTER`, `LAYOUT_ALIGN_END`

#### Stack Layout

Arranges children in a single row (horizontal) or column (vertical). Use `WINDOW_FLEXSPACE` on children that should expand to fill remaining space.

```xml
<stack name="toolbar" orientation="horizontal" spacing="4" padding="4">
  <button name="new" text="New" width="60" />
  <button name="open" text="Open" width="60" />
  <space name="flex" />  <!-- Expands to push buttons right -->
  <button name="quit" text="Quit" width="60" />
</stack>
```

**Stack semantics:**
- Children are measured first to determine their minimum size
- Fixed-size children keep their specified dimensions
- `WINDOW_FLEXSPACE` children divide remaining space equally
- Spacing is added between children (not before first or after last)

#### Grid Layout (WPF Grid Semantics)

Arranges children in rows and columns using explicit `<column>` elements. Each column contains child elements stacked vertically. **Columns automatically share available width equally** unless given explicit width — no flags needed.

```xml
<!-- Column-based grid with auto-width columns -->
<grid name="main" spacing="24">
  <column name="preview_col" spacing="6">
    <filter_preview name="preview" flags="WINDOW_NOTITLE | WINDOW_NOFILL" />
    <label name="filter_name" text="No filters loaded" />
  </column>
  <column name="filters_col" spacing="6">
    <reportview name="filters" flags="WINDOW_NOTITLE | WINDOW_NORESIZE" />
  </column>
</grid>
```

**Grid star sizing (Width="*" equivalent):**
- Columns **without** `layout_fixed_w` divide available horizontal space equally
- Example: Two auto-width columns → each gets 50% of container width (minus spacing)
- Fixed-width columns are allocated first, then remaining space is distributed to auto-width columns
- This matches WPF `<ColumnDefinition Width="*" />` behavior

**Common grid patterns:**
```xml
<!-- Two equal columns -->
<grid spacing="12">
  <column spacing="4">...</column>
  <column spacing="4">...</column>
</grid>

<!-- Fixed sidebar + flexible content -->
<grid spacing="8">
  <column spacing="4" width="200">...</column>  <!-- Fixed 200px -->
  <column spacing="4">...</column>              <!-- Gets remaining space -->
</grid>
```

**Grid mistakes to avoid:**
- ❌ Adding `WINDOW_FLEXSPACE` to grid columns (that's for stacks)
- ❌ Mixing `frame=` attributes on auto-layout children (conflicts with layout system)
- ❌ Using `columns="N"` attribute (removed - grids must use explicit `<column>` elements)
- ✅ Let grid handle column widths automatically
- ✅ Use `spacing` for consistent gaps between cells
- ✅ Use explicit `<column>` elements for all grid layouts

#### Critical Layout Rules (Lessons Learned)

**Grid Column Layout (REQUIRED):**
- Grid columns **must** be specified using explicit `<column>` child elements
- The `columns="N"` attribute is **removed** - attempting to use it will fail compilation
- Each `<column>` element contains children stacked vertically
- Columns without `width` attribute share available space equally (WPF star sizing)
- Columns with explicit `width` get fixed allocation, remaining space divided among auto-width columns
- Example: Label+Input forms should use `<column width="48">` for labels, `<column>` for inputs

**WINDOW_FLEXSPACE Usage:**
- Use `WINDOW_FLEXSPACE` on **direct children of stacks** that should expand along the stack axis
- Use `WINDOW_FLEXSPACE` on the **grid itself** when the grid should expand within its parent stack
- Do **not** use `WINDOW_FLEXSPACE` on individual controls inside grid columns
- Do **not** use `WINDOW_FLEXSPACE` on `<column>` elements (star sizing is automatic)
- For controls that need scrolling (reportview, multiedit), use `WINDOW_VSCROLL` on the control itself

**<space> vs <separator> (CRITICAL):**
- `<space />` **expands to fill all available space** along the stack axis — use only when you want flex expansion
- `<separator />` draws a visual divider line **without expansion** — use for visual separation between sections
- **In fixed-height dialogs**, always use `<separator>` before action buttons, never `<space>` (which pushes buttons off-screen)
- **In dynamic-height layouts**, use `<space>` in stacks with `WINDOW_FLEXSPACE` content to push elements apart

```xml
<!-- WRONG: <space> in fixed-height dialog pushes buttons too far down -->
<form frame="0 0 200 100" auto_layout="1">
  <grid>...</grid>
  <space name="spacer" />  <!-- Expands infinitely, buttons cut off! -->
  <stack name="actions">...</stack>
</form>

<!-- CORRECT: <separator> provides visual break without expansion -->
<form frame="0 0 200 100" auto_layout="1">
  <grid>...</grid>
  <separator name="sep" />  <!-- Just a line, buttons visible -->
  <stack name="actions">...</stack>
</form>

<!-- CORRECT: <space> in horizontal stack pushes buttons to edges -->
<stack name="actions" orientation="horizontal">
  <button text="Help" />
  <space />  <!-- Expands horizontally, pushes OK/Cancel right -->
  <button text="OK" />
</stack>
```

**Common Dialog Patterns:**

*Label-Input Dialog (2 columns):*
```xml
<form name="my_dialog" auto_layout="1" spacing="8" padding="8">
  <grid name="fields" spacing="4">
    <column name="labels" width="48">
      <label name="lbl_name" text="Name:" />
      <label name="lbl_email" text="Email:" />
    </column>
    <column name="inputs" flags="WINDOW_FLEXSPACE">
      <textedit name="name" />
      <textedit name="email" />
    </column>
  </grid>
  <separator name="sep" />
  <stack name="actions" orientation="horizontal" spacing="6">
    <space name="flex" />
    <button name="ok" text="OK" flags="BUTTON_DEFAULT" />
    <button name="cancel" text="Cancel" />
  </stack>
</form>
```

*Scrolling List Dialog:*
```xml
<form name="list_dialog" auto_layout="1" padding="8">
  <reportview name="list" flags="WINDOW_VSCROLL | WINDOW_FLEXSPACE" />
  <separator name="sep" />
  <stack name="actions" orientation="horizontal" spacing="6">
    <space />
    <button name="ok" text="OK" flags="BUTTON_DEFAULT" />
  </stack>
</form>
```

**Why These Rules Matter:**
- Fixed label column widths prevent "10px wide column" layout bugs
- Column-based grids provide explicit, predictable control over layout
- `WINDOW_FLEXSPACE` on grids allows them to fill parent containers properly
- Separating flex concerns (grid expansion vs. cell content) eliminates confusion
- These patterns match macOS HIG and WinAPI dialog conventions

#### Form Sizing Guidelines

**Standard Control Heights:**
- `button`: 19px (standard button height)
- `textedit`: 13px (single-line edit box)
- `label`: 13px (standard text label)
- `checkbox`: 13px (checkbox with label)
- `combobox`: 13px (dropdown control)
- `separator`: 1px (visual divider line)
- `slider`: 12-16px (depends on style)
- `reportview`, `multiedit`: Variable (use `WINDOW_FLEXSPACE` for expansion)

**Standard Spacing:**
- Dialog padding: 8-10px (outer margin around all content)
- Grid spacing: 4px (gap between label and input columns)
- Stack spacing (form sections): 6-8px (gap between control groups)
- Action button spacing: 6px (gap between OK/Cancel buttons)

**Calculating Fixed-Height Dialog Dimensions:**

For dialogs with no scrolling or expandable content, calculate height manually:

```xml
<!-- Example: "New Image" dialog height calculation -->
<form frame="0 0 180 84" auto_layout="1" spacing="8" padding="8">
  <!-- Top padding:        8px -->
  <grid spacing="4">     <!-- 2 rows: 13px + 4px + 13px = 30px -->
    <column width="48">
      <label />          <!-- 13px -->
      <label />          <!-- 13px -->
    </column>
    <column>
      <textedit />       <!-- 13px -->
      <textedit />       <!-- 13px -->
    </column>
  </grid>
  <!-- Spacing:            8px -->
  <separator />          <!-- 1px -->
  <!-- Spacing:            8px -->
  <stack>                <!-- 19px -->
    <button />           <!-- 19px -->
  </stack>
  <!-- Bottom padding:     8px -->
</form>
<!-- Total: 8 + 30 + 8 + 1 + 8 + 19 + 8 = 82px (rounds to 84px) -->
```

**When to Use Fixed vs. Flexible Sizing:**

| Dialog Type | Width | Height | Flags |
|---|---|---|---|
| Simple forms (2-5 inputs) | Fixed (180-220px) | Fixed (calculated) | None |
| Label+input grids | Fixed or flexible | Fixed (calculated) | None on columns (auto star sizing) |
| Scrolling lists | Fixed or flexible | Flexible | `WINDOW_VSCROLL` + `WINDOW_FLEXSPACE` on list |
| Multi-edit/console | Flexible | Flexible | `WINDOW_VSCROLL` + `WINDOW_FLEXSPACE` on control |
| Preview + controls | Flexible | Flexible | `WINDOW_FLEXSPACE` on preview/content area |

**Future Enhancement - Automatic Height Calculation:**
The framework could automatically detect when a form contains only fixed-height controls (no `WINDOW_FLEXSPACE` flags anywhere in the child tree) and auto-calculate the form height.

**Key insight**: The form definition (`form_def_t`) contains all child control definitions (`form_ctrl_def_t[]`) as a **static structure** before any windows are created. Each `form_ctrl_def_t` has a `flags` field, so we can scan for `WINDOW_FLEXSPACE` before positioning/creating the window:

```c
// In show_dialog_from_form_ex, before centering the window:
form_def_t dlg_def = *def;  // Local copy

// Auto-calculate height if no flexible content exists
if ((dlg_def.flags & WINDOW_AUTO_LAYOUT) && !form_has_flexspace(&dlg_def)) {
    dlg_def.height = calculate_form_height(&dlg_def);
}

// Now center/create with correct height
irect16_t dlg_rect = center_window_rect(..., dlg_def.height);
```

Helper function scans the static definition recursively:

```c
bool form_has_flexspace(const form_def_t *def) {
    return form_children_have_flexspace(def->children, def->child_count);
}

bool form_children_have_flexspace(const form_ctrl_def_t *children, int count) {
    for (int i = 0; i < count; i++) {
        if (children[i].flags & WINDOW_FLEXSPACE)
            return true;
        // Check nested children recursively
        if (children[i].children &&
            form_children_have_flexspace(children[i].children, children[i].child_count))
            return true;
    }
    return false;
}
```

This would mean:
- ✅ No explicit `auto_height="1"` flag needed
- ✅ Framework scans **static form definition** before creating windows
- ✅ Height calculation happens before positioning/centering
- ✅ Manual height calculation errors eliminated automatically
- ✅ Forms with `WINDOW_FLEXSPACE` still use specified height
- ✅ Simple forms just work: `frame="0 0 180 0"` with height auto-calculated

Currently, height must be specified manually even for fixed-content forms.

#### .orion XML Reference

**Form attributes:**
- `name`: Form identifier (becomes `<prefix>_form_<name>` in generated code)
- `title`: Window title
- `frame`: Initial client rect as "x y w h" (window size before chrome)
- `flags`: Window flags (e.g., `WINDOW_DIALOG | WINDOW_NOTRAYBUTTON`)
- `spacing`: Default gap between children in pixels
- `padding`: Inner padding as "left top right bottom" or single value

> **Note:** Auto-layout is always enabled for forms. The layout container type is set by
> the child element tag (`<stack>`, `<grid>`, `<column>`), not by a form-level `layout=` attribute.

**Control elements:**
```xml
<button name="id" value="123" text="Label" width="60" height="19" flags="BUTTON_DEFAULT" />
<label name="id" text="Label" color="text-disabled" font="system" />
<textedit name="id" value="123" text="initial" flags="WINDOW_FLEXSPACE" />
<checkbox name="id" value="123" text="Label" />
<combobox name="id" value="123" flags="WINDOW_FLEXSPACE" />
<reportview name="id" value="123" flags="WINDOW_NOTITLE | WINDOW_NORESIZE" />
<space name="id" />  <!-- Spacer that expands in stacks -->
```

**Layout containers:**
```xml
<stack name="id" orientation="horizontal|vertical" spacing="6" padding="4">
  <!-- Children arranged in a line -->
</stack>

<grid name="id" spacing="12">
  <column name="col1" spacing="4" width="200">
    <!-- Column children stacked vertically -->
  </column>
  <column name="col2" spacing="4">
    <!-- Auto-width column -->
  </column>
</grid>
```

**Compilation:**
The `orionc` compiler processes `.orion` files in your Makefile:
```make
build/generated/examples/myapp/myapp.h: examples/myapp/myapp.orion
	build/bin/orionc --input $< --output $@ --prefix myapp
```

Generated code creates `form_def_t` structures you reference directly:
```c
show_dialog_from_form(&myapp_form_my_dialog, "Title", parent, proc, state);
```
