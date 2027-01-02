# Scener SDK

Everything a plugin may use, and nothing of Scener's own source. The layout follows 3ds Max's `maxsdk`.

| Folder | Holds | In maxsdk |
|---|---|---|
| `include/scener/` | the public headers: `#include <scener/mesh.h>` | `include/` |
| `lib/` | the library that plugins link, `libscenersdk.a` | `lib/` |
| `help/` | the [reference](help/reference.md) and the [humanoid file format](help/humanoid-format.md), both generated | `help/` |
| `../plugins/<category>/<name>/` | the bundled plugins by category; each doubles as an example | `samples/<category>/` |

| Header | For | Like |
|---|---|---|
| `plugin.h` | what a library exports: its plugins, one or several of any kind | `LibClassDesc`, `LibNumberClasses` |
| `model.h` | skinned models for `<model plugin="...">` | `GeomObject` |
| `mesh.h` | rings, lofts, bridges, caps, skin and mirroring | `Mesh`, `MeshDelta` |
| `schema.h` | the XML file of a plugin, described once | `ParamBlockDesc2` with `P_AUTO_UI` |
| `generator.h`, `exporter.h`, `panel.h` | the other kinds of plugin | `SceneExport`, `UtilityObj` |

## A model with its own file

1. Describe the file with a `scener_schema_t`.
2. In `build`, call `scener_model_read`, then describe the shape with `mesh.h`.
3. Put the schema in the `scener_model_plugin_t` and end the file with `SCENER_LIBRARY({SCENER_MODEL, &plugin})`. The Parameters page of the command panel then edits the file. No
   interface code is needed.

[`plugins/models/humanoid`](../plugins/models/humanoid/model_humanoid.c) is the example. `make scener-plugins`
builds every `plugins/CATEGORY/NAME/FILE.c` with the SDK.

After changing a header or a schema, run `make scener-docs`. `make test` fails while the references are out of date.
Change an interface's `..._ABI` number whenever its structs change.
