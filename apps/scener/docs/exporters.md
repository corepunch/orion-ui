# Exporter plugins

`scener --export OUT.ext SCENE` writes the built scene through an exporter
plugin, the way a 3ds Max `SceneExport` plugin writes a file: the plugin
declares its extensions, descriptions and options, and writes the file itself.

```sh
make scener-plugins                  # build/scener-plugins/export_*.dylib|.so|.dll
export SCENER_PLUGIN_PATH=$PWD/build/scener-plugins
scener --list-exporters
scener --export room.obj apps/scener/scenes/sample_room.blks
scener --export room.glb apps/scener/scenes/sample_room.blks --opt merge=1
```

`make scener` builds the exporters too, and `apps/scener/deploy.py` copies them
into the bundle and points the launcher at them.

## What is exported

Every renderable object of the built scene (booleans, modifiers and prefabs
applied, characters posed at `--time`). Shadow-only nodes (`renderable="0"`),
lights, lines and overlays are left out. Geometry is in metres, Y up
(`<scene up="z">` scenes are turned upright), triangles with counter-clockwise
front faces, per-vertex normals and UVs. Colours are the authored RGB values.

## Primitive UVs for baking

A box unfolds into a single net around its longest edge, including the scale
inherited at scene load. Cylinders, extruded profiles and Roman arches unwrap
along the perimeter with planar ends. Hollow sections have a separate inner
strip. Cones use a sector. Spheres and closed sweeps use angular or arc-length
coordinates with duplicated seam vertices. Curved surfaces can stretch,
especially at poles. Use primitive dimensions for metric UVs. Except for
ordinary boxes, later scaling and deformation keep the original parameterization.

UVs are local to each part and can extend outside 0–1. To bake a unique sheet,
keep objects separate, join triangles on edges with matching positions and
UVs (independent of normals), then pack the islands with padding. Screens retain
their normalized front projection, lathes their gradient coordinates and
explicit meshes their supplied UVs. There is no global unwrap of arbitrary
meshes or Boolean results.

## Bundled exporters

| id | extension | output | options |
|---|---|---|---|
| `obj` | `.obj` | Wavefront OBJ plus a `.mtl` beside it, one `o` group per authored node | `up=y,z` (default `y`), `merge=0\|1` one group for the scene |
| `glb` | `.glb` | glTF 2.0 binary, one node per object, PBR base colour (sRGB converted to linear), roughness derived from shininess, V flipped to glTF's origin | `merge=0\|1` all objects as primitives of one mesh |

`--opt KEY=VALUE` may be repeated. An undeclared option or a value outside the
declared choices is rejected with exit status 1.

## Discovery

At startup of `--export` and `--list-exporters` Scener scans, in order:

1. each directory in `SCENER_PLUGIN_PATH` (`:` separated, `;` on Windows),
2. `<library directory>/plugins`,
3. `<settings directory>/plugins`.

Every `.dylib`, `.so` or `.dll` found is opened and asked for
`scener_get_library`. A file that cannot be opened, lacks the symbol, was built
for another ABI version or repeats an id already registered is reported on
stderr and skipped; it never prevents the others from loading.

## Writing an exporter

Include [`scener/exporter.h`](../sdk/include/scener/exporter.h) only. It has no dependency on Scener or
Orion. Fill a `scener_exporter_t` and list it with `SCENER_LIBRARY`:

```c
#include <scener/exporter.h>

static const char *const extensions[] = { ".ply", NULL };
static const scener_option_t options[] = { { "binary", "Binary file", NULL, "1" } };

static bool export_scene(const char *path, const scener_export_scene_t *scene,
                         const scener_export_options_t *opts) {
  bool binary = !strcmp(scener_option(opts, "binary", "1"), "1");
  /* write path from scene->objects[i].positions / normals / uvs / indices */
  return true;                       /* false: Scener reports the failure, exit 1 */
}

static const scener_exporter_t exporter = {
  SCENER_EXPORTER_ABI, "ply", "Stanford PLY", "Triangles with normals",
  extensions, options, 1, export_scene,
};

SCENER_LIBRARY({SCENER_EXPORTER, &exporter})
```

Put it in `apps/scener/plugins/exporters/<id>/export_<id>.c`; the Makefile builds every
such file into `build/scener-plugins/export_<id>.<ext>`. The scene arrays are
read-only and valid only during `export_scene`; report problems through
`scene->log(message)`. A change to `scener_export_scene_t` or
`scener_exporter_t` that is not backward compatible raises
`SCENER_EXPORTER_ABI`.

Options are declarative (`choices` is a comma-separated list, or `NULL` for an
on/off flag), so an editor Export dialog can be generated from them.

## Tests

```sh
make scener
DYLD_LIBRARY_PATH="$PWD/build/lib" python3 apps/scener/tests/test_export.py build/bin/scener build/scener-plugins
```

The test exports the sample room through both plugins and checks index ranges,
bounds against `--query`, the `.mtl`, the glB container, option handling,
failure messages, and that a directory of broken libraries does not hide the
good exporters.
