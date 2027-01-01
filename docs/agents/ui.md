## Design skill

For UI design and review, use the [`orion-ui-design`](../../.agents/skills/orion-ui-design/SKILL.md) skill (adapted from Apple HIG principles for Orion's retro style).
The app shell, status badges, buttons, tables and tokens every app shares are
defined in [docs/design-language.md](../design-language.md).

## One control per screen function

Never repeat a navigation or view control that is already on screen in
another surface. The activity bar switches pages, so the ribbon and toolbars
never get Overview, Changes, History or similar page buttons. Before adding
such a control, check the activity bar, the open ribbon tab and the page
itself, and put it in the one place it belongs.

Commands are different. The Quick Access Toolbar exists to repeat everyday
ribbon commands, and the ribbon keeps a command (Commit, Stash) even when a
page also has a button for it beside the data it acts on.

## Model: Mozilla XUL — a control knows its behaviour, the style sheet knows its look

Orion follows XUL: a control is a box of named parts (`TabView::tab`, `Menu::item`, `Scrollbar::track`)
whose appearance is entirely the style sheet's, the way XBL anonymous content is skinned.

- A control's code owns **state and behaviour** and exposes state as pseudo-classes (`:hover`, `:checked`,
  `:disabled`). It never asks whether the theme is classic, flat, capsule or overlay, and never branches on a
  theme property (`ui_flag`, `ui_keyword_is`). If two themes need different results, the difference is a
  property value in the sheet (`--face-pad`, `text-shadow`, a colour), not an `if` in C.
- Sizes, padding, gaps, radii, colours, shadows and rules come from the sheet. Code may read a metric
  (`ui_px`) to lay out its own parts, but a visual switch belongs in the sheet, and a computed value that
  several controls need (a scrollbar's gutter, an engraved text's inset) is one framework function.
- Layout is boxes (flex), like XUL's `hbox`/`vbox`: containers arrange children; a control does not
  hand-compute its children's rectangles from style metrics.
- No literal colours in a control; use theme roles (`get_sys_color`) and `color_with_alpha()`.

## Shapes come from the theme, not from stacked rectangles

A visual that has a shape (card, badge, pill, tab, ring) is drawn by **one framework call** whose geometry
comes from the active theme (`card_corner_radius`, `card_edge_width`, ...). Apps and controls never
approximate it by layering fills, insetting overlapping rounded rects, or clipping one shape with
another; those tricks leak past the silhouette (sub-pixel slivers at the corners) and ignore the theme.

- **Composite views are sub-windows, laid out by auto-layout.** A card, tile or row is a container
  (`Card`, `StackView`, `FlowView`, `TileGrid`) whose children are ordinary controls (`Label`, `Badge`,
  buttons). Never build one as a single control that paints its content and hit-tests it with hand-computed
  coordinates; measure/arrange, truncation, wrapping and reflow belong to the layout system. Containers
  created in code are configured with `window_set_layout()`.
- An accent edge is a **plain rectangle**. Hand it to the card-drawing function
  (`draw_card(r, state, edge_color)`); the theme rounds or squares the card and its edge together,
  in a single pass that shares one silhouette.
- Colours are theme roles (`brTextError`, `brTextWarning`, `brTextInfo`, `brTextSuccess`, ...). Never
  write literal RGB values in a control. Derive softer variants with `color_with_alpha()`.
- Truncated text goes through `draw_text_ellipsized()`; tinted labels through `draw_badge()`.
- If the primitive you need does not exist, add it to `user/` (and a metric to `theme_t` if its shape
  varies by theme), document it in `docs/drawing.md`, then use it. Do not build it in the app.

## Build applications from Orion components

For app UI work, compose framework controls and layouts before writing app-specific
window procedures. Inspect the existing controls, `.orion` parser/code generator,
and reference apps (especially `socialfeed` for database-bound forms and
`formeditor` for declarative component registration) before choosing an approach.
If a reusable capability is missing, add it to Orion and make the app consume it;
do not recreate control behavior or a small UI framework inside the app.

- Treat the app's `.orion` file as the source of truth for static UI: forms,
  menus, toolbars, accelerators, datasource schemas, bindings, and repeated-item
  templates belong there whenever the engine supports them. Keep C for runtime
  behavior, data access, and genuinely dynamic state; avoid a parallel C-built
  version of a declarative view.
- Lay out related labeled form fields in one `GridView`, with a shared
  `<Column width="auto">` for labels and a stretching input column. All text
  inputs and dropdowns in that group must share their left and right edges.
  Direct Label cells center vertically by default. Set v-align="top" for a
  top-aligned caption or v-align="stretch" to fill the row.
  Put trailing actions such as Browse in a separate grid column when needed.
  Use `StackView` for action rows and independent groups; separate horizontal
  stacks for each field measure labels independently and misalign inputs.
  Follow `imageeditor.orion`'s `image_resize` form as the reference.
- Model data shown by engine-rendered views with datasources. Use datasource
  bindings for library/document records and other data-driven collections; use
  declarative toolbar/menu definitions for static commands, and add a toolbar
  datasource when toolbar contents are genuinely data-driven and the engine can
  render that source. Extend the engine generically if the needed binding is
  missing.
- Keep the record lifecycle in the data layer, the way NeXTSTEP DBKit and
  EOF did: defaults (`default=`) and delete rules (`on-delete=`) in the
  schema, row editing through a TableView `form=` and `target`/`action`
  buttons, and business rules (numbering, recalculation) in a datasource
  class that subclasses `db_schema_xml`. Dialogs over schema databases are
  editing contexts; do not insert, delete or recompute records by hand in
  window procs. See [docs/database-forms.md](../database-forms.md#record-lifecycle-dbkit-and-eof).
- Separate the concepts: a **form** defines a screen or document view; a
  **FlowView** or other layout control arranges its children; a repeated-item
  template defines each record's presentation; a **datasource** supplies those
  records. For example, a library can be a form containing a FlowView bound to
  a library datasource, with a card template for each block.
- Give each custom window/control a named window class and a focused window
  procedure. Register every class used by declarative forms both at runtime and
  with FormEditor/component metadata so forms can be opened and edited there.
  Keep database adaptation, command routing, and view behavior in separate
  modules with narrow responsibilities.
- When the engine cannot yet instantiate a declared form or repeat a template,
  implement the missing generic framework support first where practical. If a
  temporary app-specific bridge is unavoidable, keep it small, name the gap,
  and avoid duplicating static layout or control behavior in that bridge.

For a substantial app UI change, follow the project skill
[`orion-app-composition`](../../.agents/skills/orion-app-composition/SKILL.md).

# Icon design

Use only [Phosphor](https://phosphoricons.com/) for app and UI icons.

- Store app icons in `apps/<name>/share/icons/` as SVG files displayed at 24×24 px.
- Use upstream authored assets. Preserve their path geometry and viewBox; do not redraw icons or impose a different stroke weight or coordinate grid.
- Use Phosphor's regular weight for unselected icons and the matching fill weight for selected icons. Supply the filled asset through `checked-icon` where supported.
- Keep icons theme-aware with `currentColor`, preserving the upstream outline or filled artwork.
- Record the upstream revision and asset names, and include Phosphor's license with the assets.
