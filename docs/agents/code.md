# Code style

## Naming and formatting

- C99, no C++
- K&R bracing, 2-space indent
- `snake_case` for functions and variables; `snake_case_t` for types; `SCREAMING_SNAKE_CASE` for constants and macros
- Include guards: `#ifndef __MODULE_NAME_H__`
- Prefer `stdint.h` types (`uint32_t`, `uint16_t`) when size matters
- Prefer `ipoint16_t` / `irect16_t` over bare `int x, int y` pairs — matches WinAPI `POINT` / `RECT` convention
- **Prefer high-level rect/point utilities** over manual `x,y,w,h` arithmetic. Use `rect_split_*`, `rect_trim_*`, `rect_inset`, `rect_offset`, `rect_center`, `rect_contains_point` (all in `orion/user/rect.h`) to express layout and hit-test intent declaratively. Reserve bare field access for cases where no existing utility covers the operation.
- Minimal comments — only where logic is genuinely non-obvious

## Vertical space

Minimize vertical space. When a pattern repeats (switch cases, similar
assignments, etc.), format it as a compact aligned table — each entry on one
line, columns aligned — to read like a spreadsheet. Avoid wasted lines.

```c
// Good — compact, scannable, like a spreadsheet:
case AX_KEY_ENTER:     vgat_pty_write(st->pty_fd, "\r", 1);     return true;
case AX_KEY_BACKSPACE: vgat_pty_write(st->pty_fd, "\x7f", 1);   return true;
case AX_KEY_ESCAPE:    vgat_pty_write(st->pty_fd, "\x1b", 1);   return true;

// Bad — bloated:
case AX_KEY_ENTER:
  vgat_pty_write(st->pty_fd, "\r", 1);
  return true;
```

# WinAPI → Orion reference

Orion deliberately mirrors the WinAPI mental model. Think WinAPI first, then map:

| WinAPI concept | Orion equivalent |
|---|---|
| `HWND` | `window_t *` |
| `WNDPROC` | `winproc_t` — `result_t fn(window_t*, uint32_t msg, uint32_t wparam, void *lparam)` |
| `WM_*` messages | `kWindowMessage*` constants (e.g. `evCreate`, `evPaint`, `evDestroy`) |
| `CreateWindow` | `create_window(title, flags, rect, parent, proc, userdata)` |
| `DestroyWindow` | `destroy_window(win)` |
| `ShowWindow` | `show_window(win, visible)` |
| `InvalidateRect` | `invalidate_window(win)` |
| `GetMessage` / `DispatchMessage` | `get_message(&e)` / `dispatch_message(&e)` + `repost_messages(-1)` |
| `WM_COMMAND` routing | `evCommand`, `HIWORD(wparam)` = notification code, `LOWORD(wparam)` = control id |
| `TranslateAccelerator` | `translate_accelerator(win, table, &e)` before `dispatch_message` |
| `DialogBox` / `EndDialog` | `show_dialog(parent, proc, userdata)` / `end_dialog(win, result)` |
| `SetWindowLongPtr` / user data | `win->userdata` (allocated with `allocate_window_data(win, size)`) |
| `RECT` | `irect16_t { int x, y, w, h; }` via `MAKERECT(x,y,w,h)` |
| `POINT` | `ipoint16_t { int x, y; }` |
| `BN_CLICKED` | `btnClicked` |
| `CB_ADDSTRING` / `CBN_SELCHANGE` | `CB_ADDSTRING` / `CBN_SELCHANGE` |

## Clean architecture — no hacks

Keep Orion's architecture close to WinAPI/MFC: windows own their state and
lifetime, containers own layout, the window system owns input routing and
coordinate conversion, and themes own visual metrics and colors.

Absolutely no hacks or app-specific workarounds for framework gaps. Extend the
responsible framework component through a focused, reusable API instead. Do not
use fake spacing, compensating coordinates, unrelated flags, or duplicate state
to make a visual or interaction appear correct. Layout, painting, hit-testing,
and drag previews must derive from the same geometry and ownership contracts.

## Repainting

- Any state change that affects appearance must call `invalidate_window(win)`.
- Never call drawing functions outside `evPaint`. Trigger repaint via `invalidate_window`.
- Use `allocate_window_data(win, size)` for per-window state (like `SetWindowLongPtr`).

## Resource cleanup

Every `evCreate` that allocates resources (strings, buffers, textures) must have a matching
`evDestroy` that frees them. Leaks in window procs are a bug.

## Separation of concerns

- Application-level logic stays out of controls; framework-level logic stays out of apps.
- Framework features (timers, clipboard, drag-and-drop) belong in `kernel/` or `user/`, not in app code.
- No raw OpenGL calls outside `kernel/renderer.c` / `kernel/renderer_impl.c`.

## Extend, don't reinvent

When an app needs control behaviour that existing Orion controls don't yet support,
extend the framework control in `orion/commctl/` rather than implementing a
custom version in app code.  The command-panel tab row was built with custom
toolbar-button radio groups; when tabs needed icons, the right fix was to add
`tcSetImageStrip` / `tcSetTabIcon` to `win_tabview` and switch the app to use
it, not to keep the custom implementation.  Adding a message or option to a
framework control is always preferable to duplicating the control's event
routing, hit-testing, keyboard handling, and accessibility.
