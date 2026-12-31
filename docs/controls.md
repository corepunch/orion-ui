---
layout: default
title: Controls
nav_order: 8
---

# Controls

All controls are window procedures registered with `commctl.h`.  Create them
as child windows of a parent; notifications are sent to the **root window**
via `evCommand`.

## Controls In Applications

The framework controls are intended to compose into dense, practical tools.
These application captures show their normal states and proportions.

| Application | Controls shown |
|---|---|
| ![Git Client controls](screenshots/gitclient_orion.jpg) | Menu bar, icon toolbar, tab view, report view, checkbox cells, text edits, buttons, split view, scrollbars, and status bar |
| ![Image Editor controls](screenshots/imageeditor_orion.jpg) | Menu bar, icon toolbar, MDI document, tool palette, swatches, layer list, option panel, timeline, and scrollbars |
| ![Task Manager controls](screenshots/taskmanager_backlog.jpg) | Menu bar, toolbar, table view, status bar, sortable columns, and document window |

An application's command surface can be a [ribbon](ribbon.md) in place of a
menu bar and a toolbar band.

For focused API details and message contracts, use the sections below. For
guidance on capturing and presenting a complete application, see the
[Application Presentation Guide](app-presentation).

## Styling one control

Every control's `name` is its CSS `#id`, and `class=` gives it classes, for the
app's sheet ([styling.md](styling.md#application-sheets)):

```xml
<Label name="hint" class="muted" text="No launch targets" />
```

## SplitView

`SplitView` arranges two panes with a draggable divider. In `.orion`,
`split-ratio` sets the initial fraction of available space for the left pane
(or top pane with `orientation="vertical"`). It defaults to `0.5` and accepts
values from `0` to `1`; resizing keeps the current ratio and minimum pane size.

```xml
<SplitView name="tags_worktrees" split-ratio="0.35">
    <TableView name="tags" source="db.tags" />
    <TableView name="worktrees" source="db.worktrees" />
</SplitView>
```

## Scrollbar

See [Scrollbars](scrollbars) for the complete scrollbar documentation covering both **built-in window scrollbars** (`WINDOW_HSCROLL` / `WINDOW_VSCROLL` + `set_scroll_info()`) and the **standalone `win_scrollbar` control**.

```c
// Standalone scrollbar – orientation set via lparam: 0=horizontal, 1=vertical
window_t *vsb = create_window("", WINDOW_NOTITLE | WINDOW_NOFILL,
    MAKERECT(w - 8, 0, 8, h - 8),
    parent, win_scrollbar, 0, (void *)1 /* SB_VERT */);

scrollbar_info_t info = { .min_val = 0, .max_val = 200, .page = 50, .pos = 0 };
send_message(vsb, sbSetInfo, 0, &info);

// Receive position-change notification in the parent proc:
case evCommand:
    if (HIWORD(wparam) == sbChanged) {
        int new_pos = (int)(intptr_t)lparam;
    }
```

**Important:** Do **not** set `WINDOW_HSCROLL` or `WINDOW_VSCROLL` on a
`win_scrollbar` window.  Pass `(void *)0` (horizontal) or `(void *)1`
(vertical) as `lparam` to `create_window`.  The flags `WINDOW_HSCROLL` /
`WINDOW_VSCROLL` are reserved for parent windows that want the framework's
built-in scrollbars.

## Button

```c
window_t *btn = create_window("Click Me", 0,
    MAKERECT(10, 10, 80, BUTTON_HEIGHT),
    parent, win_button, 0, NULL);

// Receive click in parent's proc:
case evCommand:
    if (HIWORD(wparam) == btnClicked)
        handle_click((window_t *)lparam);
```

In a `.orion` form compiled by `orionc`, `command="doc.post"` makes the
button that command: it takes the command's ID from the menu tree, so a
click reaches the app as `evCommand` with that ID and `btnClicked`, exactly
like the menu item and its accelerator. A page's command bar is a
horizontal `StackView` of such buttons, with `<Separator />` between groups
(a separator in a row is vertical and as tall as the row):

```xml
<StackView name="command_bar" orientation="horizontal" spacing="6" padding="10 8">
  <Button command="doc.new" text="Create" icon="ledger-new" flags="BUTTON_DEFAULT" tooltip="New document (Ctrl+N)" />
  <Button command="doc.post" text="Post" icon="ledger-post" tooltip="Post (F9)" />
  <Separator name="rule" />
  <Button command="doc.print" text="Print" icon="ledger-print" tooltip="Print forms (Ctrl+P)" />
</StackView>
```

`BUTTON_COMMANDLINK` (≈ WinAPI `BS_COMMANDLINK`) draws a flat choice row: a
theme bullet and left-aligned, ellipsized text, underlined on hover, with no
bevel. It is the balloon label of the Office 97 assistant. `color=` sets the
text role, for example `info-text` on a `SpeechBubble`. With
`LABEL_COLLAPSE_EMPTY`, an empty command link takes no layout space, so a form
can declare a fixed set of choice slots and fill only some of them.

```xml
<Button name="choice1" action="choose" color="info-text"
        flags="BUTTON_COMMANDLINK,LABEL_COLLAPSE_EMPTY" />
```

## Checkbox

```c
window_t *chk = create_window("Enable fog", 0,
    MAKERECT(10, 30, 120, BUTTON_HEIGHT),
    parent, win_checkbox, 0, NULL);

// Query / set checked state
send_message(chk, btnSetCheck, btnStateChecked, NULL);
int state = send_message(chk, btnGetCheck, 0, NULL);
// state == btnStateChecked or btnStateUnchecked
```

## Text Edit

```c
window_t *ed = create_window("", WINDOW_NOTITLE,
    MAKERECT(10, 50, 200, CONTROL_HEIGHT),
    parent, win_textedit, 0, NULL);

// Read current text
const char *text = ed->title;

// Notification when text changes
case evCommand:
    if (HIWORD(wparam) == edUpdate)
        on_text_changed(((window_t *)lparam)->title);
```

## Form validation (button gating pattern)

A `TextBox` with `list="name"` drives that list, as a command palette's field
does (`edSetList`, wparam = the list's id; `edGetList` reads it back). Up and
Down move the list's selection while the focus stays in the field. Enter opens
the selected row while the text is unchanged since it was last submitted;
after typing, Enter submits the text (`edUpdate`). The list keeps its strong
selection while its driving field has the focus. Typing into a field always
starts editing, however the field got the focus.

`TextEdit` and `MultiEdit` accept `placeholder="..."` in declarative forms, or
`edSetPlaceholder` with a string in `lparam`. Empty fields display this cue in
the secondary text colour. A `MultiEdit` with an explicit `height` keeps that
viewport height and scrolls longer content. `TextEdit` sends `ednChange` to the
root window as its text changes, allowing immediate button validation.
Both editors share horizontal text padding and vertical padding derived from
their intrinsic control size. `MultiEdit` shows its vertical scrollbar only
when the wrapped text exceeds the available height.

When a dialog button should be disabled until the user fills a field with valid
input, gate the button on every `edUpdate`:

```c
// 1. Helper: check business rules (e.g. name must be non-empty and available)
static bool branch_name_available(const char *name) {
  if (!name || !name[0]) return false;
  git_branch_t branches[256];
  int n = git_get_branches(repo, branches, ARRAY_LEN(branches));
  for (int i = 0; i < n; i++)
    if (strcmp(branches[i].name, name) == 0) return false;
  return true;
}

// 2. Helper: set button state from current field value
static void update_ok_button(window_t *win, const char *name) {
  window_t *ok = get_window_item(win, ID_DIALOG_OK);
  if (!ok) return;
  enable_window(ok, name && name[0] && branch_name_available(name));
}

// 3. In the window proc:
case evCreate:
  dialog_push(win, st, bindings, ARRAY_LEN(bindings));
  update_ok_button(win, st->name);  // initial state
  return true;

case evCommand:
  if (HIWORD(wparam) == edUpdate && LOWORD(wparam) == ID_DIALOG_NAME) {
    dialog_pull(win, st, bindings, ARRAY_LEN(bindings));
    update_ok_button(win, st->name);  // re-validate every keystroke
    return true;
  }
```

Key points:
- `dialog_push` on `evCreate` populates controls; `dialog_pull` on `edUpdate` reads back.
- `enable_window(control, bool)` enables/disables any window, not just buttons.
- Validation must be cheap (in-memory lookup) because it runs on every keystroke.
- The OK button's own `btnClicked` handler should still validate — the button might
  be enabled via keyboard accelerator or keyboard-only interaction.

## Card, Badge and TileGrid

Composite tiles are built from controls and laid out by the auto-layout system, the way an
`NSCollectionViewItem` or `UICollectionViewCell` is built from views. Nothing is painted or positioned by hand.

- **Card**: a vertical stack whose box (face, hover, `border-left` accent edge, selection ring) is the
  sheet's `Card` rule; `cdSetEdgeColor` sets the window's `--tone` accent, and selection state is `:checked`.
  Only an item of a collection is selectable: a card that receives `cdSetState` (every TileGrid tile) shows
  `:hover`. A card placed in a form is a still panel; the rows and links inside it give the feedback. Children can be Labels, Badges, nested StackViews or FlowViews.
  Clicks on the face, labels, badges and nested layouts are reported to the parent as `cdnClicked` / `cdnActivated`.
  Interactive children, such as buttons, receive their own input. Its padding comes from the theme
  (`theme_t.card.padding_x/y`) unless the form declares `padding=`; its face is `theme_t.card.face`
  (Porcelain: the wells' white) with a hairline `card.outline` along the same silhouette. A `<Card>` in a
  form is a panel of a start page or dashboard: a caption Label, then a TableView, Labels or a StackView.
- **Badge**: a self-measuring tinted label, the sheet's `Badge` box; `bdSetColor` takes a theme colour role and
  sets the window's `--tone` to it.
- **Label** gains single-line truncation: `lbSetStyle` with `label_create_params_t.truncate` cuts with "..." instead
  of wrapping. Give a truncating label `WINDOW_FLEXSPACE` in a horizontal stack so it takes the leftover width.
- **TileGrid**: an adaptive grid. It fits as many columns as the minimum tile width allows (`tgSetMinTileWidth`),
  stretches the tiles to fill the row, measures each tile at that width, and makes a row as tall as its tallest tile.
  It scrolls vertically, owns selection and arrow-key navigation, and notifies its root with `tgnSelChange`
  (selection moved) and `tgnActivate` (Enter or double-click; `LOWORD` = tile index). A single click selects
  the tile and focuses the grid. `tgClear` destroys the tiles; add new ones with `create_window(..., grid, win_card, ...)`.

```c
window_t *card = create_window(tooltip, 0, &f, grid, win_card, hinst, NULL);
send_message(card, cdSetEdgeColor, 0, (void *)(uintptr_t)color_with_alpha(get_sys_color(brTextWarning), 0x78));
window_t *row = create_window("", 0, &f, card, win_stack, hinst, NULL);
window_set_layout(row, WINDOW_STACK_HORIZONTAL, 6, (irect16_t){0, 0, 0, 0});   // containers built in code
// ... add Labels / Badges, then window_layout_sync(grid);
```

## Label

```c
create_window("Name:", WINDOW_NOTITLE,
    MAKERECT(10, 10, 60, CONTROL_HEIGHT),
    parent, win_label, 0, NULL);
```

## Tooltips

Framework tooltips use rounded bubbles with a tail pointing to the hovered
element. They appear above the element, flip below near the screen edge, and
remain within the screen. Disabled controls can still display tooltips.
Set tooltip text with `btnSetTooltip`, or answer `evGetTooltipText` in a control.
Controls containing several hit targets can answer `evGetTooltipRect` with the
target's content-space bounds in `lparam`; `wparam` carries the queried point.
The default anchor is the whole control. Toolbar items and segmented controls
provide their own target bounds. Bubble geometry comes from the active theme.

## Combobox

```c
window_t *cb = create_window("", 0,
    MAKERECT(10, 70, 150, BUTTON_HEIGHT),
    parent, win_combobox, 0, NULL);

send_message(cb, cbAddString, 0, (void *)"Option A");
send_message(cb, cbAddString, 0, (void *)"Option B");

int sel = send_message(cb, cbGetCurrentSelection, 0, NULL);

// Selection-change notification:
case evCommand:
    if (HIWORD(wparam) == cbSelectionChange) { … }
```

## ColumnView

A family of item-list controls with shared `RVM_*` messages and `RVN_*`
notifications:

* `win_iconview` for the small-icon list
* `win_reportview` for the multi-column report view
* `win_icongrid` for the thumbnail grid, using bitmap strip tile indices.
  `RVM_VIEW_LARGE_ICON` puts a label under each fixed-width cell;
  `RVM_VIEW_THUMBNAIL` is a photo grid (UICollectionView grid layout, SwiftUI
  `LazyVGrid` with an adaptive item): unlabeled square tiles, as many columns as
  fit the `RVM_SETICONSIZE` minimum, stretched to fill the width with the
  theme's `thumbnail.gap` between them. The selected tile gets an accent ring
  of `thumbnail.ring_width`.

Used by the file manager, file-picker dialog, and several editor palettes.

```c
#include "commctl/columnview.h"

window_t *cv = create_window("", WINDOW_NOTITLE | WINDOW_VSCROLL,
    MAKERECT(0, 0, 300, 200),
    parent, win_reportview, 0, NULL);

// Add items
reportview_item_t item = {
    .text  = "Documents",
    .icon  = icon8_editor_helmet,
    .color = COLOR_TEXT_NORMAL,
};
send_message(cv, RVM_ADDITEM, 0, &item);

// Clear all items
send_message(cv, RVM_CLEAR, 0, NULL);

// Selection notification in root proc:
case evCommand:
    if (HIWORD(wparam) == RVN_SELCHANGE || HIWORD(wparam) == RVN_DBLCLK) {
        reportview_item_t *it = (reportview_item_t *)lparam;
        printf("Selected: %s\n", it->text);
    }
```

### ColumnView Messages

| Message | wparam | lparam | Returns |
|---|---|---|---|
| `RVM_ADDITEM` | – | `reportview_item_t *` | index |
| `RVM_DELETEITEM` | index | – | bool |
| `RVM_CLEAR` | – | – | bool |
| `RVM_GETITEMCOUNT` | – | – | count |
| `RVM_GETSELECTION` | – | – | index |
| `RVM_SETSELECTION` | index | – | bool |
| `RVM_SETCOLUMNWIDTH` | px | – | bool |
| `RVM_GETITEMDATA` | index | `reportview_item_t *` | bool |
| `RVM_SETITEMDATA` | index | `reportview_item_t *` | bool |

## Menu Bar

```c
#include "commctl/menubar.h"

static const menu_item_t kFileItems[] = {
    {"New",    ID_NEW},
    {"Open…",  ID_OPEN},
    {NULL,     0},          // separator
    {"Quit",   ID_QUIT},
};
static const menu_def_t kMenus[] = {
    {"File", kFileItems, 4},
};

// Create menu bar (ALWAYSONTOP, full screen width)
window_t *mb = create_window("",
    WINDOW_NOTITLE | WINDOW_ALWAYSONTOP | WINDOW_NORESIZE | WINDOW_NOTRAYBUTTON,
    MAKERECT(0, 0, screen_w, MENUBAR_HEIGHT),
    NULL, my_menubar_proc, 0, NULL);
send_message(mb, kMenuBarMessageSetMenus, 1, (void *)kMenus);
show_window(mb, true);

// In my_menubar_proc – chain to win_menubar then handle selection:
static result_t my_menubar_proc(window_t *win, uint32_t msg,
                                 uint32_t wparam, void *lparam) {
    if (msg == evCommand &&
        HIWORD(wparam) == kMenuBarNotificationItemClick) {
        switch (LOWORD(wparam)) {
            case ID_NEW:  new_file();    break;
            case ID_OPEN: open_file();   break;
            case ID_QUIT: ui_request_quit(); break;
        }
        return true;
    }
    return win_menubar(win, msg, wparam, lparam);
}
```

### Declarative context menus

Define reusable context menus in `.orion` and attach them to controls. A
`command` reference reuses the same generated ID as a menubar or toolbar
command, so every invocation flows through the normal `evCommand` dispatcher.
An item with a `name` instead creates a command in the context menu's scope.

```xml
<contextMenus>
    <contextMenu name="files">
        <item name="stage" label="Stage" />
        <item name="unstage" label="Unstage" />
        <separator />
        <item command="commit.discard" label="Discard" />
    </contextMenu>
</contextMenus>

<TableView name="files" source="db.files" context-menu="files">
    <Column field="path" title="File" width="0" />
</TableView>
```

The generated form stores the immutable menu descriptor on the control. The
control opens it at the pointer position; application code handles command IDs
and does not populate the menu programmatically.

The menu tree is the application capability map: every user-invokable operation
should first be declared as a menu item. Context menus and toolbars use fully
qualified references such as `command="files.stage"`; they are alternate
surfaces for the same action, not independent action registries. Menu items can
declare a default `shortcut="Ctrl+S"`, which the generator exposes through the
same command ID.

### Data-bound TableView checkboxes

Set `column-titles="false"` on a declarative `TableView` to hide its column
header row while retaining the columns and checkbox bindings.

`TableView` supports WinAPI-style list-view state images with a DBKit-style
boolean binding. Declare `check-field` on the view; the field need not also be
a visible column:

```xml
<TableView name="files" source="db.files" check-field="staged">
    <Column field="status" title="St" width="24" />
    <Column field="path" title="File" width="0" />
</TableView>
```

The generated `tableview_params_t` binds each row's unchecked/checked state to
the `staged` field. Clicking the state image or pressing Space emits
`RVN_ITEMCHECK`; `LOWORD(wparam)` is the row and `lparam` is the source view.
Use `tvGetRecord` to retrieve the bound record, apply the domain action, then
refresh the view. This keeps the database/model authoritative instead of
silently mutating a cache inside the control.

The underlying ReportView follows the WinAPI state-image convention:

```c
send_message(view, RVM_SETEXTENDEDSTYLE, RVS_EX_CHECKBOXES,
             (void *)(uintptr_t)RVS_EX_CHECKBOXES);
ReportView_SetCheckState(view, row, true);
bool checked = ReportView_GetCheckState(view, row);
```

State-image indices are one-based and stored under `RVIS_STATEIMAGEMASK`,
matching `LVS_EX_CHECKBOXES`/`LVIS_STATEIMAGEMASK` semantics.

For forms with multiple views of a related table, set `master` explicitly so
the generator does not infer the wrong master from another page. Use a control
name to bind it, or `none` for an unfiltered working-set view:

```xml
<TableView name="changes" source="db.files" master="none" />
<TableView name="commit_files" source="db.files" master="commits" />
```

A table with several relations follows its first by default. Name the relation
with `master-field` when another one is meant, such as a bank account that belongs
to a counterparty as well as to an organization:

```xml
<TableView name="bank_accounts" source="ib.bank_accounts" master="counterparties" master-field="counterparty_id" />
```

A static filter shows one slice of a table. Two views can share the same
source and differ only by filter, like the sales and purchase VAT books:

```xml
<TableView name="sales_book"    source="ib.vat_book" filter-field="book" filter-value="1" />
<TableView name="purchase_book" source="ib.vat_book" filter-field="book" filter-value="2" />
```

A TableView with `form=` edits its rows through that database form:
double-click edits a row, and `tvInsertRecord`, `tvEditRecord` and
`tvDeleteRecord` (from code or from `<Button target="..." action="insert|edit|delete">`)
insert, edit and delete. A new row takes the view's filter — its master's
key — as its foreign key. Deleting asks for confirmation and respects the
schema's delete rules. After a change the view sends `tvnChanged` to its
window.

```xml
<TableView name="rates" source="ib.rates" form="rate" />
<Button name="new_rate" text="New Rate..." target="rates" action="insert" />
```

TableView presents values the way a ledger does: numeric columns align
right (their type comes from the schema, through join paths too), boolean
fields read "Yes" or nothing instead of 1 and 0, and text that does not fit
ends in an ellipsis. `zeros="blank"` leaves numeric zeros empty, as
accounting reports print them:

```xml
<TableView name="balances" source="ib.balances" zeros="blank">
```

`<RowIcon>` rules draw a status icon before each row's first column; the first
rule that matches a record wins. `field=` matches a set field (non-empty,
non-zero), `field=` with `value=` an exact value, and a rule without `field`
any row. `color=` is a theme role: `success`, `error`, `warning`, `info`,
`secondary`, `disabled` or `accent` (the text colour otherwise). Give each
state its own shape, not only its own colour. A click on the icon selects the
row and then emits `RVN_ICONCLICK` (`LOWORD(wparam)` is the row), so an icon can
act on its own state, as Git Client's play/stop icons on launch targets do:

```xml
<TableView name="documents" source="ib.documents">
  <RowIcon field="posted" icon="ledger-doc-posted" color="success" />
  <RowIcon icon="ledger-doc-draft" color="secondary" />
  ...
</TableView>
```

`total="sum"` on numeric columns adds a totals row pinned under the rows,
formatted like the column; the first column without a total carries
`totals-label` (default "Totals"). Rows whose `totals-skip` field is set stay
out of the sums, for a report that lists subaccounts beneath the accounts
that already include them:

```xml
<TableView name="balances" source="ib.balances" zeros="blank" totals-skip="subaccount">
  <Column field="account.code" title="Account" width="48" />
  <Column field="debit_turnover" title="Turnover Dr" width="86" total="sum" />
</TableView>
```

ReportView takes the row as `RVM_SETFOOTER` (wparam = text count, lparam =
`const char *const *` per column, NULL to remove it); a row's icon is
`reportview_item_t.icon_name`, tinted by `icon_color`.

A TableView shows up to `MAX_REPORTVIEW_COLUMNS` (16) columns; more are
reported on stderr. `tvSetColumnTitle` (wparam = column, lparam = the title,
copied) renames a column whose title follows the data, such as the dates of a
room calendar; a script page sets it with `titles = {name = {...}}`.

### Framed, grouped and popover lists

- `frame="true"` draws a rounded border (`theme_t.table.corner_radius`) and
  clips the header and rows to it (`RVS_EX_FRAME`). Use it for a table inside
  a form, not for one that fills a pane.
- `group-field="section"` starts a group whenever that field's text changes
  from the previous row. The text is drawn as a caption row above the group,
  in secondary text, and the column dividers are dropped. The caption is
  `reportview_item_t.section`: it takes no row index, so selection, keyboard
  navigation and `tvGetSelectedRecord` still count records only. A click on a
  caption selects nothing.
- `placeholder="..."` is the text an empty list shows in its body, in
  secondary text, wrapped (`edSetPlaceholder`, as `EM_SETCUEBANNER` cues an
  empty field). Say why the list is empty and what fills it.
- `fit-rows="true"` makes the list measure to all its rows and captions
  (`RVS_EX_FITROWS`), for lists in balloons, popovers and cards that size to
  their content. Such a list takes no leftover height, and when a refresh
  changes its row count it lays out the form around it again.
- `action="choose"` on a TableView in an add-on page runs that action when a
  row is opened (Enter or a double-click), with the row as the list's value.

### Stacked rows and link lists

- `cell-style="stacked"` draws the first column over the second, in smaller
  secondary text, with the pair centred in a taller row; the other columns
  keep their widths and alignment beside it (`REPORTVIEW_CELL_STACKED`). It
  suits summaries such as "Касса организации" over "50.01", with the balance
  on the right. Stacked lists read as rows and draw no column dividers, and
  neither does a list with `column-titles="false"`.
  (`two-line` instead joins every other column into the subtitle.)
- `color="info"` on a `<Column>` draws that column's text in a theme role
  (the RowIcon roles), for an action caption ("Post", "Close Month") or
  secondary detail. The selected row keeps the selection's text colour.
- `style="badge"` on a `<Column>` draws each cell as a status badge (the pill
  `draw_status_badge` paints), toned by the colour of the row's matching
  `<RowIcon>` rule, secondary without one. A state column then reads like the
  row icon beside it: "3 modified" in a warning pill on a warning row.
- `activate="click"` makes the rows links (`RVS_EX_ONECLICK`): releasing the
  button on the row it went down on activates it (`RVN_DBLCLK`), nothing is
  selected after a refresh, and the selection shows only while the list has
  the keyboard focus, where the arrows and Enter work as usual.

```xml
<TableView name="attention" source="ib.home_rows" filter-field="card" filter-value="1"
           cell-style="stacked" column-titles="false" activate="click" flags="notitle,nofill,flexspace">
  <RowIcon field="kind" value="draft" icon="ledger-doc-draft" color="warning" />
  <Column field="title" title="Task" width="0" />
  <Column field="detail" title="Detail" />
  <Column field="action" title="Action" width="124" color="info" />
</TableView>
```

Row and header heights come from the theme: `theme_t.report.row_height` and
`header_height` set a minimum (Porcelain: 21 and 24 px, as the redesign
draws them; 0 keeps the font-derived height), and `row_dividers` rules each
row with a hairline.

```xml
<TextBox name="command" list="palette" />
<TableView name="palette" source="assistant.palette" group-field="section" fit-rows="true"
           frame="true" column-titles="false" action="choose" flags="notitle,nofill">
  <RowIcon field="kind" value="command" icon="ledger-open" color="info" />
  <Column field="name" title="Name" width="0" />
</TableView>
```

## ComboBox

A ComboBox with `source=`, `display=` and `value=` lists a table and binds the
selected record's id. `filter-field` / `filter-value` keep only matching rows.
`cbSetSource` (wparam = table id, lparam = database or NULL) lists another
table at run time and drops the filter. Database dialogs use it for fields
with a polymorphic relation; code can too:

```c
send_message(combo, cbSetSource, (uint32_t)schema->table_id, ib);
send_message(combo, cbSetCurrentValue, (uint32_t)record->debit_subconto_id, NULL);
```

`edSetText` selects the item whose text matches, like `CB_SELECTSTRING`, and returns false (logging
the request) when no item has that text; `edGetText` copies the selected item's text. A `DDX_TEXT`
binding on a ComboBox therefore pre-selects the bound value and reads the choice back.

## TabView

`TabView` is a Win32-style tab container. Its direct children are pages, each
child's `text` is its tab caption, and only the selected page is visible:

```xml
<TabView name="views" flags="flexspace">
    <StackView name="changes" text="Changes">...</StackView>
    <StackView name="history" text="History">...</StackView>
</TabView>
```

Use `tcGetSelection` and `tcSetSelection` to query or change the zero-based
page index. User selection sends `evCommand` with `tcnSelChange` and the
`TabView` in `lparam`.

The sidebar style (`tcSetStyle` with `TAB_STYLE_SIDEBAR`) marks the selected
row with `THEME_PART_MENU_ITEM`, the same capsule the menus draw.

`tab-style="sidebar"` lists the tabs down the left edge, for views with more
pages than fit across, such as a set of reports:

```xml
<TabView name="report_tabs" tab-style="sidebar" flags="flexspace">
```

## SegmentedControl

`SegmentedControl` is a row of mutually exclusive segments: a radio group in
one control (compare `NSSegmentedControl`, or a row of `BUTTON_AUTORADIO`
buttons). Exactly one segment is selected. Labels come from the window title,
separated by `|`:

```c
window_t *seg = create_window("All|Dance|Hip Hop", WINDOW_NOTITLE,
    MAKERECT(10, 10, 220, CONTROL_HEIGHT_REGULAR), parent, win_segmented, 0, NULL);

// Receive the change in the parent's proc:
case evCommand:
    if (HIWORD(wparam) == sgnSelChange)
        apply_filter((int)send_message((window_t *)lparam, sgGetSelection, 0, NULL));
```

| Message | Meaning |
|---|---|
| `sgSetSegments` | `lparam` = `"One|Two|Three"`; replaces every segment, keeps the selection if it still exists |
| `sgAddSegment` | `lparam` = label; returns the new index, or -1 when the control holds `SEGMENTED_MAX_SEGMENTS` |
| `sgGetCount` | number of segments |
| `sgGetSelection` / `sgSetSelection` | selected index; setting does not notify, `wparam` -1 clears |
| `sgGetSegmentRect` | `wparam` = index, `lparam` = `irect16_t *` in control coordinates |
| `sgSetImageStrip` | `lparam` = `bitmap_strip_t *` (copied; the texture stays the caller's), shared by every segment |
| `sgSetSegmentIcon` | `wparam` = index, `lparam` = `(void *)(intptr_t)` icon index in the strip, -1 clears |
| `sgSetStyle` | `wparam` = `SEGMENTED_STYLE_*` flags |
| `sgSetSegmentColor` | `wparam` = index, `lparam` = `(void *)(uintptr_t)` colour; draws a dot before the label, 0 clears |
| `sgnSelChange` | notification to the parent through `evCommand` when the user picks another segment |

A click selects on release, and only when the release is on the pressed
segment. Clicking the selected segment does nothing. With keyboard focus,
Left and Right move the selection. Segments keep the proportions of their
labels and share any spare width.

The track is `THEME_PART_SEGMENTED_TRACK` and each segment is
`THEME_PART_SEGMENT` with `CTRL_SELECTED`, `CTRL_HOVER` or `CTRL_PRESSED`.
Modern themes draw a capsule inside a field-shaped track; Classic draws a row
of push-like buttons with the chosen one sunken.

Icons work as on `TabView` (`tcSetImageStrip` / `tcSetTabIcon`): an icon is
drawn before its label. With `SEGMENTED_STYLE_ICONS_ONLY` a segment that has an
icon shows the icon alone, hugging it (never narrower than tall), and answers
`evGetTooltipText` with its label. Segments without an icon keep their label,
so an "All" segment can lead a row of icons. `sgSetSegments` clears the icons.

A named icon (`sgSetSegmentGlyph`, a `segment_glyph_t` of icon and optional
`checked_icon`) is drawn in the segment's own colour, so it follows the theme
and the selection; the selected segment shows `checked_icon`. When every
segment has one and the control is tall enough for `--large-icon-size` over a
line of text, each segment stands its large icon over its label. `evMeasure`
answers with that height when it is offered, and one row otherwise.

A colour dot (`sgSetSegmentColor`) marks a segment the way a status bullet
does, so a row of category filters can be told apart without reading. The
selected segment draws its dot in the label colour: the content it filters
already shows the category colour. `sgSetSegments` clears the dots.

Filter rows that sit beside the content they filter are usually created with
`WINDOW_NOFOCUS`, so a tap selects a segment without drawing the focus ring or
taking keyboard focus from the content (see
[window-system.md](window-system.md#keyboard-focus)).

In a toolbar use `TOOLBAR_ITEM_SEGMENTED` (see [toolbars.md](toolbars.md)).

## SwatchGrid

A palette as a grid of colour swatches, one of them selected. It fills its
height with rows (up to `--max-rows` when nonzero) and takes the columns its colours need, up to `--max-columns`;
the rest are on further pages, reached from the pager at its trailing edge or
with the wheel. It answers `evMeasure` for a given height, and for a given
width narrows and pages.

```c
window_t *grid = create_window("", WINDOW_NOTITLE | WINDOW_NOFILL, &frame, parent, "SwatchGrid", hinstance, NULL);
send_message(grid, swSetColors, count, colors);          // uint32_t colours, copied
send_message(grid, swSetSel, index, NULL);               // -1 for none; shows the page that holds it
// the parent, on a click:
case evCommand: if (HIWORD(wparam) == swnSelChange) index = (int)send_message(lparam, swGetSel, 0, NULL);
```

| Selector | |
|---|---|
| `SwatchGrid` | `gap` between swatches, `--max-columns`, `--max-rows` (0 = height determines rows) |
| `SwatchGrid::swatch` | `width`, `height`, `border-radius`; the frame over the colour (`:hover`, `:checked`, `:disabled`); `--checked-inset` between the chosen swatch's colour and its ring |
| `SwatchGrid::pager` | `width`; the two page buttons (`:hover`, `:disabled`) |

A swatch's tooltip is its colour as `#RRGGBB`. A disabled grid fades its
colours and selects nothing. Pencil Test hosts one in its ribbon: the standard
touch ribbon uses 20px square swatches in two rows and pages only when needed.

## Console

```c
// Global console overlay (toggle with F1 or backtick)
init_console();
conprintf("Hello from console\n");
draw_console();        // call each frame to draw when visible
toggle_console();
shutdown_console();
```

## Terminal (VGA Console)

A VGA-accelerated terminal with scrollback, ANSI escape parsing, and
optional Lua scripting. Built-in commands: `echo`, `help`, `clear`,
`dir`/`ls`, `pwd`, `cd`, `cat`, `date`, `whoami`, `lua <script.lua>`.

Run as standalone: `terminal [script.lua]`

## Vertical toolbars

Use `WINDOW_TOOLBAR` with `tbSetOrientation, TOOLBAR_VERTICAL` for tool selectors.
See [Toolbars](toolbars.md) for layout and custom item drawing.
