# Orion UI Framework

![Orion Form Editor showing the SocialFeed project](docs/screenshots/formeditor_socialfeed.jpg)

Orion is a standalone C11 UI framework for desktop applications and tools. It
uses WinAPI-style windows, messages, commands, and controls with snake_case
APIs, native [Platform](https://github.com/corepunch/platform) backends, and
hardware-accelerated rendering.

The framework includes:

- Windows, nested input routing, message queues, accelerators, and dialogs
- Reusable controls, auto-layout containers, menus, toolbars, and scrollbars
- Declarative `.orion` resources compiled into typed C definitions
- Database-bound forms and table views
- Standalone applications and loadable GEM modules from the same source
- Native macOS, Linux, and Windows support
- JPEG screenshot capture for documentation and automated presentation

## Ledger, built with Orion

[Lodge](apps/lodge/README.md) is a hotel reception app with rooms, guests,
reservations and check-in/out. It shares small, portable
[Lua plugins](docs/plugins.md) with Ledger: manifests declare versioned,
cycle-checked dependencies, while forms and native controls stay in Orion.

[Ledger](apps/ledger/README.md) is a native double-entry bookkeeping application.
Its current catalog has six country profiles, with independent March 2026 Russian
and German teaching books. Choose a local file or a private Appwrite book.
Import from 1C is available in the Russian profile. Coverage varies by country;
see the [readiness matrix](apps/ledger/docs/compliance-readiness.md). The common
posting engine reads country data and Lua rules rather than duplicating business
logic for each storage provider.

![A Lua add-on over Ledger's document journal: penalties on overdue receivables, calculated and ready to post](docs/screenshots/ledger_addon_penalties.jpg)

<table>
  <tr>
    <td width="50%"><img src="docs/ledger/img/ru/document.png" alt="Document journal for the March 2026 Russian example"></td>
    <td width="50%"><img src="docs/ledger/img/ru/reports.png" alt="The trial balance among Ledger's reports"></td>
  </tr>
  <tr>
    <td>Synthetic sales, purchases and settlements in the document journal</td>
    <td>Reports: trial balance, account card, analysis, VAT books</td>
  </tr>
  <tr>
    <td width="50%"><img src="docs/ledger/img/de/book-picker.png" alt="German private-book picker (existing, new, or teaching example)"></td>
    <td width="50%"><img src="docs/ledger/img/ru/entries.png" alt="Posting journal in the current Russian teaching book"></td>
  </tr>
  <tr>
    <td>Open an existing private book or create a separate example</td>
    <td>Review debits and credits in the actual posting journal</td>
  </tr>
</table>

## Quick Start

Native builds require Lua and libxml2 development files, alongside the platform's
graphics dependencies. On Debian/Ubuntu, install the same dependencies as CI:

```bash
sudo apt-get install liblua5.4-dev libxml2-dev libcurl4-openssl-dev libssl-dev libcglm-dev libgl1-mesa-dev libx11-dev libegl-dev libpng-dev
```

On macOS:

```bash
brew install pkgconf cglm lua@5.4 libxml2 libpng
```

The Makefile detects Homebrew's keg-only `lua@5.4` automatically. For a custom
Lua installation, add its `lib/pkgconfig` directory to `PKG_CONFIG_PATH`, or pass
`LUA_CFLAGS` and `LUA_LIBS` to `make`.

```bash
git clone https://github.com/corepunch/orion-ui.git
cd orion-ui
git submodule update --init --recursive
make apps
make test
```

Build individual programs or loadable modules:

```bash
make build/bin/helloworld
make build/bin/shell
make build/gem/helloworld.gem

build/bin/helloworld
build/bin/shell
```

Build the framework libraries with `make library`, or install the complete
suite under `/opt/orion` with `make install`.

## Downloads

Every release carries a ready-to-run download of each application for Windows
(x64), macOS (Apple silicon) and Linux (x86-64). The names do not change between
releases, so these links always fetch the newest build:

```text
https://github.com/corepunch/orion-ui/releases/latest/download/<app>-windows-x86_64.zip
https://github.com/corepunch/orion-ui/releases/latest/download/<app>-macos-arm64.zip
https://github.com/corepunch/orion-ui/releases/latest/download/<app>-linux-x86_64.tar.gz
```

`make bundles` produces the same archives for the current platform in
`build/bundles`; see [packaging/README.md](packaging/README.md#downloadable-app-builds).

## First Application

Applications expose a `gem_init` entry point and use the standard launcher to
produce both a standalone executable and a loadable GEM:

```c
#include <orion/ui.h>
#include <orion/gem.h>

static window_t *g_main_win;

static result_t main_proc(window_t *win, uint32_t msg,
                          uint32_t wparam, void *lparam) {
  switch (msg) {
    case evCreate: return true;
    case evPaint:
      draw_text_small("Hello from Orion", 16, 16, get_sys_color(brTextNormal));
      return true;
    case evDestroy:
      if (win == g_main_win) ui_request_quit();
      return true;
    default: return false;
  }
}

static bool gem_init(int argc, char **argv, hinstance_t hinstance) {
  (void)argc;
  (void)argv;
  g_main_win = create_window("Hello", 0, MAKERECT(40, 40, 320, 180),
                             NULL, main_proc, hinstance, NULL);
  return g_main_win != NULL;
}

static void gem_shutdown(void) {
  if (g_main_win) destroy_window(g_main_win);
  g_main_win = NULL;
}

GEM_DEFINE("Hello", "1.0", gem_init, gem_shutdown, NULL)
GEM_STANDALONE_MAIN("Hello", UI_INIT_DESKTOP, 640, 480, NULL, NULL)
```

See [Getting Started](docs/getting-started.md) for the complete source and build
setup, including declarative forms and SDK compiler flags.

## Architecture

```text
apps/          Applications, resources, components, and app-specific tests
orion/user/    Windows, messages, input, drawing, forms, and resources
orion/kernel/  Runtime services, graphics lifecycle, and rendering
orion/commctl/ Reusable controls and layout containers
orion/commdlg/ Modal dialogs and common pickers
platform/      Native windows, events, filesystems, processes, and networking
share/         Framework fonts, icons, shaders, and deployable assets
tests/         Framework behavior and integration tests
tools/         Resource compilers, generators, and release utilities
```

Platform events become Orion messages. Window procedures handle lifecycle and
input, controls notify their root with `evCommand`, controllers mutate
application state, and invalidated windows draw during `evPaint`.

Read [Architecture](ARCHITECTURE.md) for layer ownership, coordinate spaces,
message flow, resource compilation, application boundaries, and debugging.

## Declarative Resources

`.orion` XML is the canonical source for forms, menus, toolbars, accelerators,
and database metadata. `orionc` compiles it into typed C headers during the
build. Database forms identify resources with full paths such as
`field="db.authors.name"`; after registering `db`, the form resolves and saves
records without receiving a database pointer from its caller.

```c
show_db_dialog(&myapp_edit_author_form, "Edit Author", parent, author_id);
```

See [Database Forms](docs/database-forms.md) and
[Dialogs & DDX](docs/dialogs.md).

## Applications

The bundled apps are usable programs and architectural references:

- **Ledger**: bookkeeping with configurations, posting rules, reports, print forms, and Lua add-ons
- **Form Editor**: declarative UI authoring, plugins, inspectors, and live views
- **Image Editor**: MDI, canvas rendering, tools, layers, palettes, and animation
- **Git Client**: tabs, report views, staging, history, GitHub data, and diffs
- **Social Feed**: database-bound forms, tables, and MVC boundaries
- **Task Manager**: project data, commands, table views, and dialogs
- **Vibe Office**: desktop-style custom controls and process-backed state
- **Scener**: scene editing plus headless and CLI rendering

Browse screenshots and learning notes in the
[Application Gallery](docs/examples.md). App contributors should also read
[apps/README.md](apps/README.md).

## Screenshots

Press F12 for an interactive JPEG capture. Standalone apps using
`GEM_STANDALONE_MAIN` can capture the first fully painted frame and exit:

```bash
build/bin/imageeditor images/logo.png \
  --screenshot docs/screenshots/imageeditor_orion.jpg
```

See [Presenting an Application](docs/app-presentation.md) for screenshot and app
documentation standards.

## Documentation

- [Getting Started](docs/getting-started.md)
- [Architecture](ARCHITECTURE.md)
- [Window System](docs/window-system.md)
- [Controls](docs/controls.md)
- [Dialogs & DDX](docs/dialogs.md)
- [Tutorials](docs/tutorials.md)
- [Messages & Events](docs/messages.md)
- [Drawing & Rendering](docs/drawing.md)
- [GEM Plugin System](docs/gems.md)
- [Package Manager](packaging/README.md)

The documentation site is published with GitHub Pages from `docs/`.

Orion uses the FreeType font engine. This software is based in part on the
work of the FreeType Project (https://freetype.org).
This software is based in part on the work of the Independent JPEG Group.
PNG, JPEG, BMP and ZIP decoding use the libpng, IJG libjpeg, libnsbmp and zlib
submodules. Indexed BMP reading and writing use the bmplib submodule. Their
license notices are included in `share/licenses/`.

## External developers

See the [developer SDK](docs/developer-sdk.md) for application/plugin
scaffolding, dependency checks and source packaging, and the
[platform readiness plan](docs/business-platform-readiness.md) for
production acceptance criteria shared by Ledger and Lodge.
The [shared business service](docs/business-service.md) documents authenticated
commands, revisions and retries; [server operations](docs/server-operations.md)
covers verified backups and recovery.
