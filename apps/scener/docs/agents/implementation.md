## Code conventions

- **No comments** unless absolutely necessary. When a design choice is non-obvious (e.g. why a timer is created on demand, why a specific constant value was chosen, why a particular algorithm was used), document it with a short inline comment. Do not comment the *what* — comment the *why*.
- Compact K&R brace style, tabs for indentation.
- `DA_PUSH` macro (from `simplegl.h`) for all dynamic arrays.
- `vec3` and `mat4` are value types, passed and returned by value.
- All scene parsing uses dispatch tables: static arrays of `{ tag, parser_function }` to avoid `if/else` chains.
- Forward declarations are used sparingly, only when call order requires them.
- **No magic numbers.** Extract all numeric constants to `#define` at the top of the file. Use descriptive names (e.g. `ORBIT_BASE_SENSITIVITY`, `EXTRUDE_DISTANCE`, `WELD_THRESHOLD`). The only exceptions are `0`, `1`, `-1`, and `2` in trivial contexts (loop bounds, signs, identity values).

## Scene file dispatch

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

For window authoring, use the [window schema](../../skills/populate-simplegl-scenes/references/scene-format.md#window)
and [worked recipes](../../skills/populate-simplegl-scenes/references/procedural-windows.md).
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
Read the [door schema](../../skills/populate-simplegl-scenes/references/scene-format.md#door).
`openAngle` swings the fitted leaf and optional pet-opening trim around the
selected hinge while the frame and its exact wall cut remain fixed. The Create
menu offers all three door presets; XML supplies detailed dimensions and angle.
