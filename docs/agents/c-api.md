### Naming Conventions
- Use snake_case for function names (e.g., `create_window`, `draw_text_small`)
- Use snake_case with _t suffix for type names (e.g., `window_t`, `irect16_t`, `winproc_t`)
- Use SCREAMING_SNAKE_CASE for constants and macros (e.g., `WM_CREATE`, `SCREEN_WIDTH`)

### TurboVision-Inspired Enum Style (Preferred)
- Prefer short event/message enums with `ev` prefix (e.g., `evCreate`, `evPaint`, `evLeftButtonDown`, `evCommand`) instead of introducing new `WM_*` names.
- Prefer brush/theme color enums with `br` prefix ("brush"), e.g., `brWindowBg`, `brTextDisabled`, when adding or renaming public color identifiers.
- Keep control command enums short and verb-oriented (e.g., `btnSetImage`, `cbAddString`, `tbSetItems`) rather than long WinAPI-style all-caps names.
- For control notifications, keep existing notification enums consistent with the local subsystem style (e.g., `btnClicked`, `edUpdate`).
- Do not mix naming families inside a single touched module: if a file is already in `ev*` / `br*` style, continue that style.
- If compatibility aliases are needed for legacy or external code, add thin aliases/wrappers instead of changing runtime behavior.

### Code Style
- Use K&R-style bracing with opening brace on same line
- Use 2-space indentation
- Functions should have minimal comments unless explaining complex logic
- Header files use include guards with pattern `#ifndef __UI_SUBSYSTEM_H__`
- Prefer standard C types (int, bool, etc.) with stdint.h types when size matters (uint32_t, uint16_t)
- Use forward declarations to minimize header dependencies

### Struct Design

**Organizing Large Structs with Inline Anonymous Structs**

When a struct accumulates many related fields (20+), organize them into logical groups using inline anonymous structs. This dramatically improves readability and makes field relationships explicit.

❌ **Bad: Flat 40+ field struct**
```c
typedef struct {
  uint8_t *pixels;
  int canvas_w, canvas_h;
  layer_t **layers;
  int layer_count;
  int active_layer;
  bool editing_mask, mask_only_view;
  uint8_t *composite_buf;
  uint8_t *undo_states[UNDO_MAX];
  int undo_count;
  uint8_t *redo_states[UNDO_MAX];
  int redo_count;
  bool sel_active;
  int sel_start_x, sel_start_y;
  int sel_end_x, sel_end_y;
  uint8_t *sel_mask;
  GLuint sel_mask_tex;
  bool sel_mask_dirty;
  int sel_mask_offset_x, sel_mask_offset_y;
  bool sel_moving;
  bool sel_mask_moving;
  int sel_move_origin_x, sel_move_origin_y;
  int sel_floating_x, sel_floating_y;
  int sel_floating_w, sel_floating_h;
  uint8_t *sel_floating_pixels;
  // ... 20 more fields
} canvas_doc_t;
```

✅ **Good: Organized with inline structs and geometry types**
```c
typedef struct {
  // Minimal reusable undo/redo struct
  uint8_t *states[UNDO_MAX];
  int      count;
} undo_t;

typedef struct canvas_doc_s {
  // Core document fields
  uint8_t *pixels;
  int canvas_w, canvas_h;

  // Layer management (inline struct groups related fields)
  struct {
    layer_t **stack;
    int count, active;
    bool editing_mask, mask_only_view;
    uint8_t *composite_buf;
  } layer;

  // Separate undo/redo instances
  undo_t undo;
  undo_t redo;

  // Selection with nested substructs (3 levels deep is fine)
  struct {
    bool active;
    ipoint16_t start, end;    // Use geometry types, not separate x/y
    bool add_mode;

    struct {
      uint8_t *data;          // The mask bitmap
      GLuint tex;
      bool dirty;
      ipoint16_t offset;      // Mask position relative to canvas
    } mask;

    struct {
      bool active;            // Currently dragging selection
      bool mask_moving;       // Moving mask vs. pixels
      ipoint16_t origin;      // Drag start point
    } move;

    struct {
      ipoint16_t pos;         // Top-left position
      isize16_t size;         // Width and height
      uint8_t *pixels;        // RGBA data
      uint8_t *mask;          // Edit mask
      GLuint tex;
    } floating;
  } sel;

  // Shape and polygon tools
  struct { uint8_t *snapshot; ipoint16_t start; } shape;
  struct { ipoint16_t pts[256]; int count; bool active; } poly;
} canvas_doc_t;
```

**Field Access Updates**
When refactoring, update all field accesses systematically:
- `doc->layers` → `doc->layer.stack`
- `doc->layer_count` → `doc->layer.count`
- `doc->undo_states` → `doc->undo.states`
- `doc->sel_mask` → `doc->sel.mask.data`
- `doc->sel_floating_x` → `doc->sel.floating.pos.x`
- `doc->sel_floating_w` → `doc->sel.floating.size.w`

**Benefits of This Pattern**
- Instantly see conceptual groupings (layer state, selection state, etc.)
- Nested substructs make ownership clear (`sel.mask` belongs to selection)
- Geometry types eliminate parallel `_x/_y` and `_w/_h` fields
- Extractable components (undo_t can be reused in other documents)
- Much easier to reason about state changes and memory management

**Geometry Types for Coordinate Pairs**

- Prefer geometry structs wherever possible instead of loose coordinate fields: use `ipoint16_t { x, y }` for positions/deltas, `isize16_t { w, h }` for sizes, and `irect16_t { x, y, w, h }` for rectangles.
- `ipoint16_t`, `isize16_t`, and `irect16_t` are defined in `user/user.h` and available everywhere via `ui.h`.
- Do not scatter parallel `_x` / `_y`, `_w` / `_h`, or `_start` / `_end` fields across a struct when a point, size, or rect member would be cleaner.
- Prefer existing rectangle/geometry helper functions from `user/rect.h` (`rect_offset`, `rect_inset`, `rect_center`, `rect_split_*`, `rect_trim_*`, etc.) over open-coded coordinate math.
- If a needed geometry helper is missing, add a small reusable helper to the framework (usually `user/rect.h`) instead of duplicating ad hoc math in application code.

### State, Geometry, and Coordinate-Space Discipline
- Prefer tagged state over flat "all fields are live" structs.  If behavior has modes (`none`, `move`, `resize`, `place`, etc.), store a mode plus a union whose members contain only the fields valid for that mode.  Avoid parallel fields like `drag_mode`, `drag_handle`, `drag_start`, `snap_rect`, `rb`, and `placing_type` all living side-by-side.
- Make invalid states hard to represent.  Reset mode state with one aggregate assignment such as `state->drag = (drag_state_t){.mode = DRAG_NONE};` instead of clearing unrelated fields one by one.
- Use typed points for distinct coordinate spaces when a module mixes them.  For example, a design surface may define `canvas_pt_t` and `form_pt_t` even if both are `{x, y}`.  Convert through a small pair of helpers (`form_to_canvas_pt`, `canvas_to_form_pt`) and derive rect conversion from those helpers.
- Keep drawing and hit-testing in explicit coordinate spaces.  If child paints alter viewport/projection state, restore the parent/window draw space before drawing parent-owned adornments such as selection outlines, handles, grids, or rubber bands.
- Prefer rect-valued APIs over long coordinate parameter lists.  A helper like `canvas_update_preview(state, type, form_rc, text, flags)` is preferred over `canvas_update_preview(state, type, x, y, w, h, text, flags)`.
- Prefer a single conversion for a shape.  Compute one `irect16_t canvas_rc = form_to_canvas_rect(state, form_rc)` and pass it through drawing helpers; do not pass `fx, fy, fw, fh` as separate values unless the callee truly needs independent scalars.
- For resize handles or edge-affecting logic, use a small table describing which edges move (`left`, `top`, `right`, `bottom`) rather than repeating boolean chains and duplicated snap/clamp logic.
- Shared text/name generation should live in one helper.  For example, use `ctrl_make_caption(type, index, buf, len)` for both stored captions and previews instead of separate "preview label" functions with subtly duplicated rules.
- When finalizing mouse drags, derive the final rectangle from the actual mouse-up point.  Do not compute `lx`/`ly` and then suppress them with `(void)lx; (void)ly`; that is usually a sign the state machine is too implicit.

### Message-Based Architecture
- All UI interaction uses a Windows-style message system
- Window procedures follow the signature: `result_t (*winproc_t)(window_t *, uint32_t msg, uint32_t wparam, void *lparam)`
- Common messages include WM_CREATE, WM_DESTROY, WM_PAINT, WM_LBUTTONDOWN, WM_LBUTTONUP, WM_KEYDOWN, WM_KEYUP, WM_COMMAND
- Return true from window proc if message was handled, false otherwise

### Message Parameter Passing (Zero Wrapper Structs)

**Design Principle:** Pass values directly via wparam/lparam without wrapper structs. This matches WinAPI conventions and maximizes API simplicity.

**Rules:**
- **No parameter structs** — Pass simple values directly as wparam (uint32_t) or lparam (void*/intptr_t)
- **Pack multiple IDs** — Use `MAKEDWORD(lo, hi)` to pack two 16-bit values into wparam; unpack with `LOWORD(wparam)` / `HIWORD(wparam)`
- **Cast appropriately** — For integers: `(void *)(intptr_t)value` or `(int)(intptr_t)lparam`; for strings: `(const char *)lparam`
- **Return results directly** — Use `lresult_t` (pointer-sized like WinAPI `LRESULT`) to return pointers, booleans, or integers
- **Linked lists over arrays** — For variable-length results, return linked list head instead of array+count_out struct

**Example (Database API):**
```c
// ✅ Insert: wparam carries table_id, lparam carries record data directly
author_t *inserted = (author_t *)send_db_message(db, dbInsert, TABLE_AUTHORS, &author);

// ✅ Find: MAKEDWORD packs table_id + search_field, lparam is value or string
author_t *found = (author_t *)send_db_message(db, dbFind,
  MAKEDWORD(TABLE_AUTHORS, 0), (void *)(intptr_t)author_id);

// ✅ Fetch: Returns linked list, lparam is filter value directly
result_node_t *results = (result_node_t *)send_db_message(db, dbFetch,
  MAKEDWORD(TABLE_COMMENTS, 2), (void *)(intptr_t)post_id);
int count = count_result_list(results);
free_result_list(results);

// ❌ Wrong: Unnecessary wrapper struct
typedef struct { int table_id; void *record_data; } insert_params_t;
insert_params_t params = { TABLE_AUTHORS, &author };
send_db_message(db, dbInsert, 0, &params);  // Don't do this!
```

**Benefits:**
- Zero boilerplate struct definitions and initializations
- Direct value passing matches WinAPI message conventions
- MAKEDWORD/LOWORD/HIWORD standard for packing related values
- Linked lists eliminate count_out output parameters
- Code is shorter, clearer, and faster

**When to deviate:** Only use a parameter struct if the message genuinely requires more than 3 values that cannot be decomposed into separate messages or packed into wparam. This should be extremely rare.

### Confirmation Dialogs
- Match the button set to the question being asked. A two-choice question such
  as "Close without saving?", "Discard changes?", or "Delete selected item?"
  must use `MB_YESNO`, where `IDYES` performs the destructive/continuing action
  and `IDNO` leaves state unchanged.
- Use `MB_YESNOCANCEL` only for a genuine three-way decision, such as
  "Save changes before closing?" where `IDYES` saves, `IDNO` discards, and
  `IDCANCEL` aborts the close.
- For window `evClose` handlers, return true to cancel/consume the close when
  the user chooses `IDNO` or `IDCANCEL`; only proceed with closing after the
  explicit affirmative action for the dialog wording.

### Drawing and Rendering
- Use OpenGL for all rendering (hardware accelerated)
- Text rendering uses small bitmap font (6x8 pixels)
- Drawing functions include: `draw_text_small()`, `draw_rect()`, `fill_rect()`, `draw_icon8()`, `draw_icon16()`
- Always call `init_text_rendering()` at startup and `shutdown_text_rendering()` at cleanup
- Colors are specified as RGBA uint32_t values
- Use `ui_begin_frame()` and `ui_end_frame()` to manage rendering context

### Memory Management
- Use malloc/free for dynamic allocations
- Window structures are managed by Orion - don't manually free them
- Always pair init functions with corresponding shutdown functions
