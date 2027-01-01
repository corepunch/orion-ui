# Scener CLI and local deployment

Build from the Orion UI root (`~/Developer/mapview/ui`), two levels above this
app directory. The earlier standalone `simplegl`/`screenshot` Makefiles are not
the active build.

```sh
make scener build/bin/test_scener_input_test
DYLD_LIBRARY_PATH="$PWD/build/lib" ./build/bin/test_scener_input_test
python3 apps/scener/deploy.py --prefix "$HOME/.local"
python3 apps/scener/tests/test_cli.py "$HOME/.local/bin/scener"
python3 apps/scener/tests/test_shadow_backend.py "$HOME/.local/bin/scener"
```

The macOS deployment helper copies the executable, all non-system dylib
dependencies, and Orion/Scener resources into a versioned directory under
`PREFIX/lib/scener/`. `PREFIX/bin/scener` is a launcher that sets that bundle's
library search path; callers need no environment setup or special working
directory. Old bundles remain available. `BUILD.txt` records the source revision
and local changes. The upstream `make install PREFIX=...` target installs the complete Orion suite;
this helper provides a separate, versioned Scener bundle.

```sh
scener --help
scener --version
scener --list-cameras /absolute/path/room.blks
scener --render /absolute/path/room.blks --size 1536x1024 --format jpg --output-dir render/room
scener --render /absolute/path/room.blks --camera room-main --size 1536x1024 --format png --output-dir render/room --ssao
scener --layout /absolute/path/room.blks --scale 2 --format jpg --output-dir render/room
scener /absolute/path/room.blks --cam room-main --screenshot /tmp/preview.png
scener /absolute/path/room.blks --cam room-main --ui-shot /tmp/editor.png
scener --render /absolute/path/walk.blks --camera Track --frames 0:7.5:24 --output-dir render/walk
scener --render /absolute/path/walk.blks --camera Side --time 2.2 --output-dir render/still
scener --list-joints /absolute/path/walk.blks --camera Side --time 2.2
scener --check /absolute/path/room.blks [--json] [--strict]
scener --check /absolute/path/room.blks --all-cameras --strict
scener --check /absolute/path/room.blks --camera room-main --time 2.2
scener --query /absolute/path/room.blks [--camera room-main] [--time 2.2]
scener --prefab-info furniture/chair
scener --list-exporters
scener --export /absolute/path/room.obj /absolute/path/room.blks [--opt up=z] [--time 2.2]
scener --export /absolute/path/room.glb /absolute/path/room.blks --opt merge=1
```

`--export` loads the scene without a graphical session and hands its renderable
geometry (metres, Y up, posed at `--time`) to an exporter plugin chosen by the
output extension, or by `--exporter ID`. Exporters are shared libraries; see
[docs/exporters.md](docs/exporters.md) for the bundled OBJ and glB exporters,
their options, and how to write another. [Generator plugins](docs/generators.md)
create parameterized geometry before export or preview.

`--panel ID` opens the command panel at the page of a [panel plugin](docs/model-and-panel-plugins.md).
`--screenshot` writes the viewport alone. `--ui-shot FILE.png|FILE.jpg` captures the
editor's first painted frame, including the main toolbar and tabbed Command Panel, then
exits. It uses an offscreen surface when the platform supports one.

`--check`, `--query` and `--prefab-info` load the scene without a graphical
session. `--check` prints a summary line (or, with `--json`, every issue as
`severity`, `kind`, `file`, `line`, `message`) covering load errors (unsupported
elements, ignored attributes, missing prefabs and materials, broken
expressions, sealed lights, unlit scenes) and geometry warnings (floating
units, interpenetration, z-fighting coplanar faces). It exits 1 on any error,
and with `--strict` also on warnings. Geometry is checked in the first camera's
view unless `--camera NAME` selects another or `--all-cameras` checks each
camera's transforms and poses in turn, naming the camera on every issue it adds.
`--query` prints the built scene as JSON
in authored centimetres: cameras, lights, materials, loaded prefabs and every
scene node and prefab instance with its file, line, world origin, bounds and
attach points. `--prefab-info SOURCE` resolves `prefabs/SOURCE.blk` from the
working directory (or takes a `.blk` path) and prints the same for one prefab.
See the [scene format reference](skills/populate-simplegl-scenes/references/scene-format.md#checking-and-querying-without-a-render).

`--time SECONDS` evaluates character gaits, layers and clips at that moment.
`--frames START:END:FPS` with `--render` writes one image per frame from START
to END inclusive, named `CAMERA_0000.jpg`, `CAMERA_0001.jpg` …; combine it with
`--camera` to render a single shot. `--list-joints` prints every posed rig
joint as `instance joint x y z` in world centimetres, for the given camera and
time; it needs no graphical session.

Scener plays BVH and Mixamo FBX files directly through a prefab's
`<layer mocap="…"/>`. To save a standalone BVH without opening the editor,
use `scener --convert-mocap INPUT.fbx --output OUTPUT.bvh`. The output path
must be new. The source frame rate and 100 units per metre are the defaults.
Use `--fps RATE` to resample or `--scale UNITS_PER_METRE` to change units.
Use `profile="mixamo"` when playing the exported BVH.
See the [animation guide](docs/character-authoring.md#mixamo-clips).

`--render SCENE --camera NAME --frames START:END:FPS --output FILE.mp4` encodes
the frames straight to H.264 without writing images (VideoToolbox on macOS,
`ffmpeg` on PATH elsewhere). `tools/render_mocap_videos.py SCENER OUTPUT_DIR`
renders one MP4 per fetched CMU clip this way. In the editor, Animation → Play / Pause
(Space) plays the timeline, looping after `<scene duration>`, and Go to Start
(Shift+Space) rewinds.

Batch outputs use each camera name. `--layout` writes `layout.jpg` or
`layout.png`: a flat-color orthographic cutaway plan (without lighting or shadows) clipped at 85% of the scene's vertical
bounds, with image dimensions derived from `--scale` pixels per centimeter.
This is diagnostic art, not a runtime camera. Story render dimensions are exact.
The output directory is created as needed. Invalid flags, camera names, sizes,
formats and conflicting modes return a nonzero exit status.

Both output formats use real encoding. Perspective and layout renders default
to 2x supersampling on each axis, followed by linear-light downsampling.
`--supersample 1`, `2`, `3` or `4` controls this; intermediate dimensions are
limited to 8192 on either axis. Shadows are enabled by default. `-no-shadows`
disables them, `-wireframe` draws unlit white geometry, and `-d FLAGS` retains
the editor debug-bit interface. `--transparent` clears the background to alpha 0,
so a PNG keeps only what was drawn (supersampling averages colour by coverage, so
edges keep their colour). A camera with `size="W H"` renders at that size and one
with `ortho="HEIGHT_CM"` is orthographic, which together frame sprites on whole
pixels. A shape or group with `renderable="0"` (a group hides all it holds) still casts shadows: it is invisible to the
camera and always takes z-fail (Carmack's reverse), since z-pass relies on the
caster's own depth. Over a white catcher lit by one sun this gives a shadow-only
pass; nile-archive's `tools/scener_buildings.py` renders its city buildings and
their ground shadows this way. Helper overlays are hidden by default.

A logged-in graphical session and OpenGL context are needed for rendering;
help, version and camera listing need no graphical startup.

Scenes default to Y up. `<scene up="z">` changes camera views, interactive
navigation and plan orientation to Z up without changing primitive local axes
or authored transforms. Cylinders and walls keep local Y height; rotate
`rot="90 0 0"` to align that with world Z. Prefabs resolve relative to a scene's
own directory for arbitrary scene paths; the existing `scenes/` / `prefabs/`
asset-root convention remains supported.

Scenes authored for main’s 3ds Max coordinate conversion can declare
`<scene convention="3dsmax">`. This maps authored position/rotation `(x,y,z)`
to renderer `(x,z,-y)` and box sizes to `(x,z,y)`, retaining the upstream
conversion. It takes precedence over `up`; omit it for native Y/Z-up scenes.

## Screen-space ambient occlusion

SSAO darkens ambient diffuse light around visible contacts and creases, such as
the joint between a window sill and its frame. It uses the geometry visible
from the active camera, so the effect can change as the camera moves.

SSAO is off by default. In the editor, use **View → Toggle Ambient Occlusion**
or launch `scener SCENE --ssao` to start with it enabled. Pass `--ssao` to
`--screenshot`, `--render` (stills, frame sequences, or MP4), or `--reel`
to enable it for output. Both perspective and orthographic cameras support
SSAO in filled 3D views. The `-no-shadows` flag controls stencil shadows
independently. Flat layouts and wireframe views skip SSAO.

A scene tunes the effect on its root: `aoRadius` (cm, default 35) is the reach,
`aoStrength` scales the darkening, and `aoDirect` (0..1, default 0) lets the
occlusion dim point lights and suns as well as ambient light. The default only
darkens ambient light, which is correct but nearly invisible in a brightly lit
room; `<scene aoRadius="90" aoDirect="0.6">` gives the soft grounding a render
made for overpainting needs. See the
[scene format](skills/populate-simplegl-scenes/references/scene-format.md#aoradius-aostrength-aodirect-attributes-of-scene).

Run both commands from the Orion repository root to reproduce the comparison.
Each writes a `table-show-desk.png` in its own directory.
The previous rendered comparison is retained in the external Scener review archive.

```sh
scener --render apps/scener/scenes/attic_study.blks --camera table-show-desk \
  --size 1200x800 --supersample 2 --format png --output-dir render/ssao-off
scener --render apps/scener/scenes/attic_study.blks --camera table-show-desk \
  --size 1200x800 --supersample 2 --format png --output-dir render/ssao-on --ssao
```

## Reels and animated infographics

`--reel FILE.reel` renders a programmable motion-graphics document: 3D scene
layers plus type, shapes, joint-anchored callouts, trails and live
measurements, all drawn by Scener. See [docs/reels.md](docs/reels.md).

```sh
scener --reel apps/scener/scenes/infographics/ik_fk.reel --check
scener --reel apps/scener/scenes/infographics/ik_fk.reel \
  --output build/video/ik-fk/ik-vs-fk.mp4 --poster build/video/ik-fk/ik-vs-fk.png
scener --reel apps/scener/scenes/infographics/ik_fk.reel --output still.png --time 3
scener --reel apps/scener/scenes/infographics/ik_fk.reel --output-dir build/video/ik-fk/frames
scener --reel apps/scener/scenes/infographics/buergeramt.reel --sheet build/video/buergeramt/sheet.png
```

`--check` evaluates the reel's `<check>` rules on every frame of the timeline
and needs no graphical session. Rendering runs the same checks first and
writes nothing when one fails. `--output` takes `.mp4` (the full timeline,
`floor(duration × fps)` frames) or `.png`/`.jpg` (one frame at `--time`, default
the reel's `poster`); `--output-dir` writes `frame_NNNN.png`; `--poster FILE`
adds the poster frame to a video run. `--sheet FILE.png [--columns N]
[--sheet-times T,T,…]` writes a contact sheet with one thumbnail per `<shot>`
for reviewing a whole reel at once. `-no-shadows` applies to scene layers.
Warnings such as an unreachable IK target print once per joint, not once per
frame. Reels render about 3× faster from an optimised build:
`make clean && make scener OPT=-O2`. `unsupported option: --reel` means the
binary predates reels; rebuild it.

## GPU access and shadow validation

Every graphical run reports OpenGL vendor, renderer and version. Shadow exports
reject `Apple Software Renderer` with a nonzero exit status before creating
output images: that backend reproducibly rasterizes invalid stencil shadows.
On the tested Mac, restricted execution selects `Apple Software Renderer`
(`4.1 APPLE-23.1.1`), while execution with GPU access selects `Apple M1`
(`4.1 Metal - 90.5`) and renders correctly. Run shadow exports with GPU access;
for an agent tool, that means requesting its approved unsandboxed execution.
Normal desktop invocation uses the available hardware renderer.

`-no-shadows`, `-wireframe`, and flat diagnostic layouts remain available on the
software backend. They are not substitutes for final shadowed backgrounds.
The hardware stencil-shadow algorithm and shader position math are unchanged.
Shader compile/link failures are reported explicitly.

`test_shadow_backend.py` uses four boxes, two lights and nine camera variations.
On the GPU it checks lit/shadow pixel regions and a uniformly lit floor patch;
on Apple Software Renderer it verifies rejection before image creation and
successful diagnostic exports. Run it in both execution environments when
changing backend handling. `test_cli.py` also checks encodings, dimensions,
supersampled framebuffer coverage, mode errors and output naming.
