# Orion UI

Keep changes in the owning layer. Reuse Orion controls and extend shared behavior
at its source. Use one canonical implementation without compatibility shims.

## Work by scope

- Use the relevant paths and existing results. Batch searches and return concise findings.
- For documentation, check links and the scoped diff. Skip builds and tests.
- For code, cover the affected behavior. Run `make test` once for framework changes.
  It includes `launch-check` and `lua-docs-check`. When app targets change, update
  [launch.xml](apps/gitclient/README.md#launch-targets-launchxml) with the Makefile.
- For [Scener content](apps/scener/AGENTS.md#scene-xml-authoring), reuse the existing
  binary and preview only the changed shot or pose. Follow the scene-only checks there.

## On-demand guides

Use only the relevant topics.

- [Framework conventions, geometry, repainting and cleanup](docs/agents/code.md)
- [Window input, messages and accelerators](docs/agents/input.md)
- [UI design, composition, controls, themes and icons](docs/agents/ui.md)
- [App structure and sample code](docs/agents/app-layout.md)
- [Logging and debug macros](docs/agents/diagnostics.md)
- [Localization](docs/agents/localization.md), [comic art](docs/agents/comic-art.md) or [Ledger imports](docs/agents/ledger.md)

## Disk-heavy work

Estimate added space before large jobs or downloads. Above 500 MB, use the cloud
when possible. Keep caches there and preserve masters in persistent storage.
Record locations and reproduction steps. Download only required deliverables.
If local hardware is required or cloud execution is unavailable, explain why
before creating more than 500 MB locally.
