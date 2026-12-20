# Localization

User-visible text is written in English and translated by XML string
catalogs; see [docs/localization.md](../localization.md).

- Texts declared in `.orion` (titles, labels, buttons, columns, menus,
  tooltips, placeholders) translate automatically. Do not translate them
  again in C.
- Pass every other user-visible string through `ui_tr()`, as a whole
  sentence. Never build a message from translated fragments; keep format
  conversions identical in translations.
- Never translate data (record values, file names, user input).
- Format numbers and dates with `ui_format_number` / `ui_format_date` (or
  bind `double`/`date` fields), never with hard-coded separators.
- After changing an app's `.orion` texts, regenerate its catalogs with
  `orionc --strings` and translate the new entries; check layouts with
  `--lang qps-ploc` where the app supports it.
