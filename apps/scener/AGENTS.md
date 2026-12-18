# AGENTS.md

## Build, run and deployment

The active app builds from `~/Developer/mapview/ui`, two levels above this
folder. Read [CLI.md](CLI.md) for CLI flags, screenshot quality, scene up-axis,
validation and self-contained macOS deployment. Older standalone `simplegl`
commands in historical documents do not describe the current build.

```sh
make -C ../.. build/bin/scener build/bin/test_scener_input_test
cd ../..
DYLD_LIBRARY_PATH="$PWD/build/lib" ./build/bin/test_scener_input_test
python3 apps/scener/deploy.py --prefix "$HOME/.local"
python3 apps/scener/tests/test_cli.py "$HOME/.local/bin/scener"
python3 apps/scener/tests/test_shadow_backend.py "$HOME/.local/bin/scener"
```

Scener is built from the Orion repository root and uses Orion's platform,
windowing, controls, and rendering libraries. C11 standard, `-Wall -Wextra`.

## Run-time

```sh
./build/bin/scener apps/scener/scenes/sample_room.blks
./build/bin/scener --render apps/scener/scenes/sample_room.blks --camera Cam2 --output-dir render
```
Use the deployed `scener --help` and `scener --version` to verify the active
installation. Build and deploy again after renderer changes; exercise the
deployed command from the consuming project's working directory.

## Project files

| File | Purpose |
|------|---------|
| `main.c` | Orion application entry point, CLI batch/capture, camera selection and GPU-backend checks |
| `simplegl.h` | Shared declarations for all modules |
| `math.c` | `vec3`, `mat4`, linear algebra |
| `mesh.c` | `Mesh` (verts, tris, edges), primitive generators, **modifiers** (taper, twist, bend, stretch, skew) |
| `motion.c` | Quaternions for pose blending and the CATMotion-style gait curves |
| `mocap.c` | BVH motion capture loading and forward kinematics |
| `mocap/`, `tools/fetch_cmu_mocap.py`, `tools/render_mocap_videos.py` | CMU clips (fetched), batch mocap videos |
| `mocap_fbx.c`, `tools/mixamo_fbx_to_bvh.py`, `scenes/mixamo_study.blks` | Native Mixamo FBX playback, BVH export and batch conversion |
| `reel.h`, `reel.c`, `reel_expr.c`, `reel_draw.c`, `reel_video.c` | Reels: XML motion graphics, expression compiler/VM, GL 2D renderer with SDF text, H.264 MP4 writer |
| `docs/reels.md`, `docs/infographic-studio.md`, `scenes/infographics/` | Reel reference, infographic direction, IK/FK example reel |
| `scene_motion.h`, `scene_capture.h` | Private timeline/gait and capture-profile/contact implementation included by scene.c |
| `scene_expr.h`, `scene_inspect.h` | Private `<let>`/`{expr}` resolution and `--check`/`--query` geometry diagnostics and JSON, included by scene.c |
| `scene.c` | Tiny XML parser, scene loading, named cameras, modifier dispatch, **prefab loading** |
| `render.c` | OpenGL core-profile renderer: front end (cull, batch, build), back end (instanced draws, stencil shadows) |
| `vertex_cache.c`, `vertex_cache.h` | GPU storage: models and shadow indices as ranges of a few large buffers |
| `shadow.c` | Stencil shadow volume construction (silhouette detection, index lists) |
| `scene_define.h` | `<define>`/`<include>` utilities expanded at load |
| `tests/scener_input_test.c` | Focused document, tool command and scene-axis tests |
| `tests/test_cli.py`, `tests/test_shadow_backend.py` | Deployed CLI, backend rejection and GPU pixel regressions |
| `shader.c` | PBR mesh shader and material/light uniforms |
| `CLI.md`, `deploy.py` | Current batch/capture interface and bundled macOS deployment |
| `win_viewport.c` | Editor viewport, navigation, rendering and picking |
| `skills/populate-simplegl-scenes/` | Scene population workflow and format reference |
| `skills/populate-scener-characters/` | Ellipsoid character, pose and animation authoring workflow |
| `prefabs/characters/presets/` | Quadruped scaffold; the old biped path is only a compatibility alias to the Ecstatica II slender villager |
| `scenes/` | Runnable and diagnostic scene files (`*.blks`) |
| `prefabs/` | Reusable object files (`chair.blk`, `sofa.blk`, etc.) |

## Renderer rules (Doom 3 model)

The renderer is modelled on Doom 3 BFG; [ARCHITECTURE.md](ARCHITECTURE.md#the-renderer-follows-doom-3) maps
each part to the Doom 3 source (`~/Developer/idTech/DOOM-3-BFG-master/neo/renderer` on this machine). Before
changing lighting, shadows, culling or GPU storage, read the Doom 3 code it names and do it the same way unless
there is a measured reason not to. Rules that follow from it:

- **Never create a GL buffer per object, per mesh or per shadow volume.** Allocate ranges through
  `vertex_cache.c`. One buffer each cost over a gigabyte of driver memory on macOS.
- **No uploads in the back end.** Everything a frame needs is prepared in the front end and sent by one
  `vcache_flush()` before the first draw; an upload between draws ends the driver's render pass.
- **A shared model is immutable.** Objects differ by `SceneObj.model`; move an object by changing its matrix
  (`scene_obj_set_matrix` in `scene.c`). For world-space triangles call `scene_obj_world_mesh()` and free the copy.
- **Draw in batches.** Per-object values go into the instance buffer (`shader_fill_instance`), not into
  uniforms set per object.
- **Lights need a range to be culled.** `<light>` gets one from `LIGHT_CUTOFF`; do not hand out fixed ranges in
  generators.
- **Measure before and after**: time with `sample <pid>`, memory with `footprint -p <pid>` (peak, and which
  category), and compare images pixel by pixel. Record dead ends in ARCHITECTURE.md so they are not retried.

## Reels and 3D infographics

Motion graphics and infographics are `.reel` XML documents rendered entirely
by Scener (`scener --reel`); read [docs/reels.md](docs/reels.md). Do not add
external overlay compositors, Swift/Python renderers or per-example image
pipelines: extend the reel elements, expression functions or renderer in C
instead, document the addition in docs/reels.md and cover it in
`tests/scener_reel_test.c`. For reel engine changes, validate motion with `<check>` rules and
`scener --reel FILE --check`. Keep the per-frame path allocation-light: a
reel should render a 1080p frame in tens of milliseconds.

## Scene XML authoring

[`skills/populate-simplegl-scenes/references/scene-format.md`](skills/populate-simplegl-scenes/references/scene-format.md)
is the canonical reference for `.blks` scene roots, `.blk` prefab roots, every
supported element and attribute, defaults, units, and CLI validation. Read it
before editing scene XML. Follow
[`skills/populate-simplegl-scenes/SKILL.md`](skills/populate-simplegl-scenes/SKILL.md)
for placement, composition, lighting, camera, and rendered-review requirements.
For character geometry or posing, also follow
[`skills/populate-scener-characters/SKILL.md`](skills/populate-scener-characters/SKILL.md).
For a human character, pick the closest calibrated **Ecstatica II actor**
by build and silhouette before touching the face or wardrobe. There is no
generic production human body; do not treat the compatibility alias as a template. Keep the chosen actor's torso, shoulder
attachment and limb proportions. If the head is too big, resize the complete
head assembly about its neck joint; don't broaden the shoulders to compensate.

For scene-only work (including prefabs, character assets, reels and content
generators), use the existing Scener binary and review only the affected
camera or animation frames. Do not run tests, build, deploy, run validation
sweeps or encode full videos unless the user asks. Regenerate only the
affected content. If no binary exists, build just Scener for the preview.
The build and test workflow above applies to engine changes.

## Code conventions

- **No comments** unless absolutely necessary. When a design choice is non-obvious (e.g. why a timer is created on demand, why a specific constant value was chosen, why a particular algorithm was used), document it with a short inline comment. Do not comment the *what* — comment the *why*.
- Compact K&R brace style, tabs for indentation.
- `DA_PUSH` macro (from `simplegl.h`) for all dynamic arrays.
- `vec3` and `mat4` are value types, passed and returned by value.
- All scene parsing uses dispatch tables: static arrays of `{ tag, parser_function }` to avoid `if/else` chains.
- Forward declarations are used sparingly, only when call order requires them.
- **No magic numbers.** Extract all numeric constants to `#define` at the top of the file. Use descriptive names (e.g. `ORBIT_BASE_SENSITIVITY`, `EXTRUDE_DISTANCE`, `WELD_THRESHOLD`). The only exceptions are `0`, `1`, `-1`, and `2` in trivial contexts (loop bounds, signs, identity values).

## Scene file dispatch

Use `skills/populate-simplegl-scenes/SKILL.md` for any task that creates,
populates, edits, or validates scene or prefab files. Follow its scene-only preview rule.

Scene loading is in `scene.c`. Three dispatch tables:

1. **`scene_tags[]`** — top-level scene config tags (`camera`, `material`, `sun`). Each has a `parse_*_tag(Scene*, XmlNode*)` function. `ambient` and `background` are `<scene>` attributes (`<scene ambient="..." background="...">`).
2. **`shape_parsers[]`** — transformable scene content: primitive shapes (`box`, `sphere`, `cylinder`, `prism`, `cone`, `pyramid`, `torus`), procedural `window`, point `light`, `group`, `prefab`, and `wall`. This lets point lights inherit group and prefab transforms.
3. **`modifier_parsers[]`** — mesh modifiers (`taper`, `twist`, `bend`, `stretch`, `skew`) applied as child elements of shape nodes. Each has a `parse_mod_*(Mesh*, XmlNode*)` function.

`<bone>` builds characters from constraints. At load, `rig_expand_segments()`
splits `segments="N"` bones into generated links and `rig_expand_mirrors()`
adds reflected `mirror="1"` subtrees. Generated nodes and `_`-prefixed runtime
attributes are never saved; `xml_write_kids()` writes authored children back
under their chain. `node_position()` derives bone and `on=` feature positions,
and `rig_is_joint()` accepts named groups and bones everywhere the rig looks
for joints. CAT parts (`hub`, `spine`, `tail`, `limb`, `collarbone`, `palm`,
`ankle`, `digit`) are bones to `xml_is_bone()`; `rig_limb_end()` and
`rig_limb_type()` give IK and gaits their roles.

Scene time (`Scene.time`, `scene_set_time()`) rebuilds the view. For each
prefab instance with `<gait>` or `<layer>` children, `rig_timeline_pose()`
blends the base pose, layers, clips and gait into a generated `<pose>` whose
joints carry a `_quat` rotation; `parse_prefab()` uses it as the active pose
and frees it after the instance is built. The gait's travel moves the
instance. `<layer mocap>` goes through `mocap_retarget()`: clips load once into
`Scene.mocap`, joints map to rig roles by name, and the walk over the rig
(`mocap_walk()`) preserves calibrated limb rotations and available finger tracks; cached support intervals and source knee planes feed IK.

Every authored-input problem goes through `scene_issue()`, which logs it once to
stderr with `file:line` (the XML parser records each element's line) and keeps
it in `Scene.issues` for `scener --check`. After loading, `load_scene()`
reports attributes no parser read
(`warn_unused_attributes()`: typos, and values overridden such as `color` beside
`material`), shadow-casting lights sealed inside shadow-casting meshes, and
scenes with no lights (`warn_unlit_scene()`). `parse_nodes()` pushes a
`SceneRecord` for each scene-document node and each prefab instance; every
`SceneObj` keeps its innermost record and source node, so diagnostics and
`--query` bounds name what the author wrote. `check_geometry()` in
`scene_inspect.h` adds floating, intersection and coplanar warnings.

`scene_resolve_expressions()` (`scene_expr.h`) runs right after parsing each
scene and prefab file: `<let>` values and `{expr}` substrings are evaluated
with the reel expression compiler in scene scope and stored in
`XmlAttr.resolved`. `xml_attr()` returns the resolved text; saving writes the
authored `value`, and `xml_set_attr()` drops the resolution. Parsers read attributes through
`xml_attr()`, which records use; read an optional attribute unconditionally when
a later branch may ignore it, and list attributes only consumed later (pose data,
book metadata) in `deferred_attributes[]`.

`bool-negative-box` is handled by a prepass rather than `shape_parsers[]`. The
prepass expands groups and prefabs before wall construction; each aligned box
that fully crosses a wall becomes a rectangular opening in that wall. It is
wall-opening metadata, not general mesh CSG.

For window authoring, use the [window schema](skills/populate-simplegl-scenes/references/scene-format.md#window)
and [worked recipes](skills/populate-simplegl-scenes/references/procedural-windows.md).
`<window preset="round-arch|cottage|gothic">` (choose one literal preset) owns
its exact outer-profile wall cutter; do not pair it with a duplicate negative
shape. Its `frameWidth` and `depth` control the built-in extrusion, and it
rejects modifier children. Repeat window-containing prefabs explicitly rather
than with `<array>`, because the cutter prepass does not expand prefab arrays.

To add a new primitive:
1. Add a `static void parse_newprim(...)` function in `scene.c`.
2. Add `{ "newprim", parse_newprim }` to the `shape_parsers[]` array.
3. Generate the mesh (returning a `Mesh`), call `apply_modifiers(&mesh, n)` for primitives supporting modifiers, then `scene_add_obj()`. Composite primitives such as `<window>` validate their own supported parameters and do not accept generic modifiers.

To add a new modifier:
1. Add a `mesh_apply_*(Mesh*, ...)` declaration in `simplegl.h` and its implementation in `mesh.c`.
2. Add a `parse_mod_*(Mesh*, XmlNode*)` wrapper in `scene.c`.
3. Add `{ "tag", parse_mod_* }` to the `modifier_parsers[]` array.

Common attributes (`pos`, `rot`, `scale`, `color`, `shininess`, `material`, `castShadow`, `renderable`, `unlit`) are extracted before dispatch, so individual shape parsers only need to read shape-specific attributes.

Procedural doors use `<door preset="rectangular|round-arch|gothic">` (choose one).
Read the [door schema](skills/populate-simplegl-scenes/references/scene-format.md#door).
`openAngle` swings the fitted leaf and optional pet-opening trim around the
selected hinge while the frame and its exact wall cut remain fixed. The Create
menu offers all three door presets; XML supplies detailed dimensions and angle.
