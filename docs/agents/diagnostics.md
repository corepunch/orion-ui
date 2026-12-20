# Debug macros

These macros control verbose debug logging. Set to `1` at build time to enable,
`0` to disable. Default is `0` (off).

| Macro | File | Description |
|---|---|---|
| `GITCLIENT_DEBUG` | `examples/gitclient/gitclient.h` | gitclient app logging |
| `TABLEVIEW_DEBUG` | `commctl/tableview.c` | tableview control logging |
| `SOCIALFEED_DEBUG` | `examples/socialfeed/socialfeed.h` | socialfeed app logging |
| `IMAGEEDITOR_DEBUG` | `examples/imageeditor/imageeditor.h` | imageeditor app logging |
| `TASKMANAGER_DEBUG` | `examples/taskmanager/taskmanager.h` | taskmanager app logging |

Example: `make CFLAGS="-DGITCLIENT_DEBUG=1 -DTABLEVIEW_DEBUG=1"`

# Logging

Do not add always-on logging for routine user actions or state changes. Keep
verbose diagnostics behind the app or module debug flag, disabled by default.

## Framework error logging

All incorrect or rejected framework behavior must be logged unconditionally to
`stderr`; never hide these diagnostics behind a debug macro. This includes
invalid message parameters, out-of-range indices, unavailable state, failed
resource allocation, and rejected state transitions. Include the framework
module prefix, window id when available, and the relevant values so the caller
can identify the bad request and its current state. Flush after diagnostics
that precede an early return.
