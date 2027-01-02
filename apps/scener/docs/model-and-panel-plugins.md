# Model and panel plugins

Two kinds of plugin let a tool live inside Scener, the way a 3ds Max plugin does:

- a **model plugin** builds a skinned, textured and animated model for a `<model>` element;
- a **panel plugin** adds a page to the editor's command panel.

One library can hold both, or several of each. They meet in the
scene: the page changes the element's attributes, and Scener runs the model plugin again.

`make scener` builds them with the host; `make scener-plugins` builds only them. Every
`plugins/CATEGORY/NAME/FILE.c` becomes `build/scener-plugins/FILE`. Scener looks in `SCENER_PLUGIN_PATH` (`:` separated, `;` on
Windows), then in `plugins` beside its libraries and in the user's settings. Restart it after replacing a library. Install only plugins you trust: they run
as part of Scener, so a crash inside one is a crash of Scener.

A library that cannot be loaded, was built for another interface version or repeats an id is named on stderr and
skipped. Everything else still works, other plugins in the same library included. A library exports one function, which
`SCENER_LIBRARY` from [`scener/plugin.h`](../sdk/include/scener/plugin.h) defines. The C interfaces are [`scener/model.h`](../sdk/include/scener/model.h) (`SCENER_MODEL_ABI`) and [`scener/panel.h`](../sdk/include/scener/panel.h) (`SCENER_PANEL_ABI`, plus `SCENER_PANEL_UI` for Orion headers).

## Model plugins

```xml
<model name="sign" plugin="box" size="60 180 40" clip="bend"/>
```

Create `plugins/models/NAME/model_NAME.c`, include [`scener/model.h`](../sdk/include/scener/model.h), and end it with
`SCENER_LIBRARY({SCENER_MODEL, &plugin})`. [`models/box`](../plugins/models/box/model_box.c) is the smallest complete one: two joints, an
image, a part and two clips.
[`models/humanoid`](humanoid-plugin.md) builds a body from cross-sections in an XML file.

- It uses nothing of Scener but the [SDK](../sdk/README.md), which has meshes and schemas. Shadows, textures, posing and `--export` work as for a glTF file.
- Read settings with `attribute`. An attribute nobody reads is reported as a mistake in the scene.
- The model is built once for all elements whose attributes agree on everything the plugin read, and kept until it is
  reloaded. A file the plugin reads is therefore not watched: the page asks for a reload.
- Resolve file names against `folder`. `folder` is the directory containing the scene, so relative attributes remain stable when Scener is launched from another working directory.
- Add joints first, parents before children, then images and parts. A model that does not move needs one joint.
- Add named clips and per-joint movement, rotation or scale tracks. Track times use seconds and rise from zero.
- Every value is checked. The first mistake becomes the scene's error and later calls return -1, so there is no need to
  test each result.

## Panel plugins

A model plugin whose file has a [schema](../sdk/README.md) needs no page of its own: the bundled `parameters` page edits it.

Create `plugins/panels/NAME/panel_NAME.c`, include [`scener/panel.h`](../sdk/include/scener/panel.h), and end it with
`SCENER_LIBRARY({SCENER_PANEL, &panel})`. The `panel_` prefix makes the build link Orion.
[`panels/clips`](../plugins/panels/clips/panel_clips.c) chooses a model's clip, scrubs through it and sets its speed.
`scener SCENE --panel clips` opens the editor there, and `--ui-shot FILE.png` takes a picture of it.

- The page is an ordinary Orion window. Orion has no stable binary interface, so `SCENER_PANEL_UI` refuses a page
  built with other headers.
- Everything about the scene goes through `scener_panel_host_t`. `set_attribute` marks the document as modified.
  `preview_attributes` applies temporary inputs to one exact model and clears them with a zero-count call; it does not
  change the document. `document_token` distinguishes documents even when they have the same model index and attributes.
- Keep an editor draft in page memory until an explicit save or discard. Preserve it across selection/focus notifications;
  before changing documents or models, ask the user to save or discard. Clear transient previews when the source document
  or model changes and when the page is destroyed.
- Tell controls apart by the pointer in `lparam`, not by id: Orion numbers controls itself.
- `changed` is called after every edit, the page's own included, and on every frame while playing. Read the scene again
  for `SCENER_PANEL_SCENE`; for `SCENER_PANEL_TIME` only the time moved.
- Plugin pages follow the seven built-in tabs.

## Tests

```sh
DYLD_LIBRARY_PATH="$PWD/build/lib" python3 apps/scener/tests/test_plugins.py build/bin/scener build/scener-plugins
```

The native character workflow uses `character_draft`, `character_check`, `character_rig` and `character_export`; see [the character plugin guide](character-plugin.md) for commands and fixture-backed regression coverage. `character_export` writes native skinned GLBs, and its review/read-back step checks the GLB structure, skin budget and clip tracks.
