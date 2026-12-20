# Window input architecture

Before changing mouse hit-testing, scrolling, scrollbars, toolbars, or nested
window dispatch, read [Input and coordinate spaces](../../ARCHITECTURE.md#input-and-coordinate-spaces).
The central parent-to-child mouse router is `handle_mouse()` in `user/event.c`;
coordinate conversion belongs in the window system, not in individual views.

## Coordinate delivery to child windows

`handle_mouse()` receives coordinates in the **parent's viewport space**. When
dispatching to a child, coordinates must be converted to the **child's content
space** by adding the child's scroll offset:

```c
int lx = x - c->frame.x + (int)c->hscroll.pos;
int ly = y - c->frame.y + (int)c->vscroll.pos;
```

This ensures nested child windows receive content-space coordinates including
their scroll offsets, regardless of how many layout containers they are nested
inside. Missing `+ vscroll.pos` causes click-to-select after scrolling to hit
the wrong row (off by `vscroll.pos / ENTRY_HEIGHT`). This is a system-level
responsibility — no view or control should compensate for it.

## Message handling

Every window proc must handle at minimum `evCreate`, `evPaint`, and `evDestroy`.
Notifications always travel as `evCommand` to the parent.

- Return `true` if you handled a message, `false` if you did not (like returning 0 vs. calling `DefWindowProc`).
- Control IDs go in `LOWORD(wparam)`, notification codes in `HIWORD(wparam)`.

```c
// Correct — HIWORD = notification, LOWORD = control ID
send_message(parent, evCommand, MAKEDWORD(id, btnClicked), (void *)win);
```

## Accelerator tables over raw key handling

Never handle `evKeyDown` directly for keyboard shortcuts. Use accelerator tables:

```c
// BAD — polling keys bypasses the framework
case evKeyDown:
  if (wparam == AX_KEY_S) save_file();
  break;

// GOOD — use load_accelerators / translate_accelerator
accel_t table[] = {
  {MOD_CTRL, AX_KEY_S, ID_FILE_SAVE},
};
accel_table_t *accel = load_accelerators(table, ARRAY_LEN(table));
```

Accelerators fire as `evCommand` with `kAcceleratorNotification` in `HIWORD(wparam)`.
