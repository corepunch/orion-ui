## Debugging and Reproduction Logging

- When fixing interactive bugs, log **user actions and state transitions** so the exact repro path is visible from logs.
- Prefer platform logging (`axSetLogFile`, `axLog`, `axLogFlush`) over ad-hoc `printf`/`stderr` so logs are captured in a persistent file.
- Log at action boundaries (command dispatch, mouse down/up, tool change, dialog open/close), not every frame, to keep logs readable.
- Include enough context to replay the issue: active document/window id, command id/name, selected index/item, and key mode flags.
- Keep logging behind a debug toggle (`*_DEBUG`) so it can be enabled during investigation and disabled for normal runs.

## When Adding Features

- Maintain compatibility with the existing message-based architecture
- Follow Windows API patterns where applicable (familiar to many developers)
- Keep the layered architecture clean (user/kernel/commctl separation)
- **Required for menu actions**: when adding any File/Edit/View/Help command, also add an accelerator (`accel_t` + `load_accelerators` + `translate_accelerator`) that dispatches the same command id through `evCommand`.
- **Required for documentation**: when adding/changing menu actions or shortcuts in examples/apps, update the relevant README/docs section in the same change.
- **Extend the framework rather than making workarounds**: if something logically belongs in the framework (e.g., timers, clipboard, accelerators, drag-and-drop), add it to the appropriate layer (`user/`, `kernel/`, or `commctl/`) and expose a clean API
- **Reuse existing framework features.** If the owner is unclear, search the relevant subsystem once (e.g., "toolbar", "bitmap", "strip"). Orion already ships toolbars, toolbar buttons, bitmap strips, accelerators, dialogs, status bars, and form-based window creation. Reimplementing these as custom structs or flags is always wrong.
- **Use `form_def_t` + `show_dialog_from_form()` for all dialogs/panels**: any window with two or more standard child controls must be expressed as a static `form_ctrl_def_t[]` + `form_def_t` and instantiated with `create_window_from_form()` or `show_dialog_from_form()`. Never build children imperatively inside `evCreate` — children defined in a form already exist when that message fires.
- Add documentation to README.md for new public APIs
- Consider adding examples for non-trivial new functionality

### FormEditor Component Registration Policy

- FormEditor control exposure must be registry-driven, not switch-driven. Do not hardcode toolbox/component lists in `tool_to_ctrl_type`, `ctrl_type_name`, property-browser type tables, or save/load type switches.
- **No backward compatibility shims for the registry migration**: when moving a path to the component registry, remove legacy fallback code in the same change rather than keeping dual paths.
- Distinguish runtime windows from design-time toolbox components using explicit component metadata flags/role fields.
- A component is shown in the toolbox only when its metadata explicitly marks it as design-placeable (for example, `COMPONENT_PLACEABLE` / `show_in_toolbox=true`).
- Non-placeable windows (dialogs, palettes, color pickers, inspectors, transient popups) may still be registered for runtime/factory use, but must be hidden from the toolbox.

### Function-First, High-Level Code (Required)

Apply this to **all Orion code**, not only palettes/widgets.

1. **Extract intent into named functions early.**
  If logic does more than one thing (layout + draw, parse + validate, dispatch + mutate),
  split it into focused helpers.
2. **Prefer high-level composition over inline micromanagement.**
  Build behavior from existing abstractions (framework APIs, helpers, typed structs,
  message handlers) instead of long local blocks with ad-hoc step-by-step manipulation.
3. **Use domain helpers instead of manual low-level math.**
  For geometry use `rect_*` operations; for UI use existing control/message patterns;
  for resources use existing framework loading and ownership conventions.
4. **Keep state at the right granularity.**
  Store coarse, meaningful state (regions, modes, selections) and derive ephemeral
  details locally where they are used.
5. **Single-source behavior for each concern.**
  Paint, hit-test, and state transitions should share the same derived logic to avoid drift.
6. **Prefer configuration tables over if/else chains for field/action dispatch.**
  When mapping identifiers (field names, commands, actions) to behavior, use static arrays
  of structs plus shared dispatch helpers (DDX-style) so new mappings are data changes, not logic forks.
7. **Use Action-Message DDX for data object handlers.**
  Keep `msg` as the action verb (for example, get/set field data) and pass field identity + payload length in packed `wparam` (`MAKEDWORD(column_id, len)`). This keeps object handlers aligned with WinAPI-style message contracts and allows one proc to serve multiple models/tables.

Why this is now the standard:
- Improves readability by making control flow and intent obvious from function names.
- Improves structure by separating responsibilities and reducing cross-coupled code.
- Makes changes safer: edit one helper/constant instead of many duplicated pixel offsets.
- Reduces regressions caused by hidden side effects and repeated low-level logic.

UI-specific application of the same rule:
- For custom drawing/layout, define an outer `irect16_t` region per widget and derive internals
  with `rect_*` helpers inside dedicated draw/hit helpers rather than pixel-pushing inline.

### Anti-Patterns (learned from real mistakes)

1. **Don't store per-icon `{col, row}` in each button.** A sprite sheet is a strip of fixed-size tiles. Load it once, derive `cols = texture_w / icon_w`, and give each button only an integer index. WinAPI's `TBBUTTON.iBitmap` is the canonical model — follow it exactly.

2. **Don't add a new flag to an existing control class when a new control class is the right answer.** `win_button` is a text-label button. Icon-strip buttons are `win_toolbar_button`. These are distinct classes, just as `TBSTYLE_BUTTON` and `BS_PUSHBUTTON` are distinct WinAPI styles.

3. **Don't build a custom floating palette window from scratch when `WINDOW_TOOLBAR` already exists.** Any window gains a built-in toolbar strip via `WINDOW_TOOLBAR` + `tbAddButtons`. Only create a separate palette/floating window when the design genuinely requires it (e.g., Photoshop's detachable toolbox), and even then, use `win_toolbar_button` children rather than custom paint code.

4. **Don't hard-code texture dimensions.** When loading a PNG, always propagate the actual loaded `w`/`h` into the strip descriptor (`strip.sheet_w = loaded_w; strip.cols = loaded_w / icon_w`). Never assume a fixed size — the file found on a fallback path may differ.

5. **Don't put `WINDOW_HSCROLL` / `WINDOW_VSCROLL` on a `win_scrollbar` window.** Those flags mean "this window has built-in framework scrollbars" and are intercepted by `send_message()`. The orientation of a standalone `win_scrollbar` is set via `lparam` at create time: `(void *)0` = horizontal, `(void *)1` = vertical. See the [Scrollbars](#scrollbars----built-in-vs-standalone) section above.

6. **Don't create child controls imperatively in `evCreate` when a `form_def_t` can do it declaratively.** Dialogs and panels with standard controls (buttons, edit boxes, labels, checkboxes, lists, comboboxes) must use `form_ctrl_def_t[]` + `form_def_t`, passed to `create_window_from_form()` or `show_dialog_from_form()`. Writing `create_window(…, win_button, …)` inside a window proc is wrong. The form's children already exist when `evCreate` fires — use `get_window_item()` / `set_window_item_text()` to read or initialise them.

7. **Don't use `win->frame` dimensions for client-space paint/layout/hit-testing.** `win->frame` includes non-client chrome (title/borders), so using it for client math pushes rows and button strips into clipped areas. For widget geometry, always derive from `irect16_t cr = get_client_rect(win)` and use `cr.w` / `cr.h` (plus `rect_*` helpers) in both paint and hit paths. Use `win->frame` only for operations that explicitly need outer-frame metrics.

8. **Don't add `WINDOW_FLEXSPACE` to grid columns expecting them to expand.** Grid columns without explicit `layout_fixed_w` automatically share available width equally (WPF `Width="*"` semantics). `WINDOW_FLEXSPACE` is a **stack concept only** — it tells a stack child to expand along the stack axis. In grids, space distribution is automatic and uniform across auto-width columns.

9. **Don't add duplicate layout state when existing flags/classes already encode it.** For example, do not introduce separate `layout_orientation` fields if `WINDOW_STACK_HORIZONTAL` (plus class/proc identity) already defines orientation semantics.

10. **Don't centralize all layout kinds into one giant dispatcher function.** A large `layout.c` function with repeated `if (stack/grid/...)` branches is hard to extend and easy to break. Prefer small, type-specific measure/arrange helpers wired through each container's window procedure, with shared utilities only for common math.
