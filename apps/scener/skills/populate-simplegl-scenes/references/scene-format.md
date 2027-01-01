# SimpleGL XML scene format reference

SimpleGL reads scenes from XML files. The root node is `<scene>`, which accepts scene-wide attributes and contains a mix of config tags and shape objects.

This is the canonical schema reference for Scener XML. Build and inspect the
current command syntax from the Orion repository root:

```sh
make scener
./build/bin/scener --help
./build/bin/scener --version
```

## File types and element placement

| File | Root | Purpose | Allowed direct children |
|------|------|---------|-------------------------|
| `.blks` | `<scene>` | Complete scene/room | Config tags, reusable profiles, renderable content, groups, prefab instances, cutters, overlays |
| `.blk` | `<prefab>` | Reusable object or assembly | `<attach>`, `<shape v="-{${width}/2} -50 {${width}/2} -50">`, `<material>`, `<pose>`, `<clip>`, renderable content, nested groups/prefabs, cutters, overlays |

A `.blks` scene is the authority for cameras, ambient/background color,
materials, character definitions, and directional lights. A `.blk` prefab is
authored in a stable local coordinate frame and obtains materials from its
containing scene. A character prefab may also define its own `<material>`,
`<pose>` and `<clip>` entries; the scene's entries of the same name win. It can be opened directly in Scener for editing; Scener then
provides a default camera and preview lights.

The complete supported element inventory is:

| Placement | Elements |
|-----------|----------|
| `<scene>` attributes | `ambient`, `background`, `skyReflection`, `aoRadius`, `aoStrength`, `aoDirect`, `up`, `convention`, `duration` |
| Scene configuration | `<camera>`, `<pose>`, `<clip>`, `<material>`, `<sun>`, `<chardef>`, `<shape>` |
| Character rig parts | `<bone>`, `<hub>`, `<spine>`, `<tail>`, `<limb>`, `<collarbone>`, `<palm>`, `<ankle>`, `<digit>` |
| Transformable content | `<box>`, `<rect>`, `<rect>`, `<circle>`, `<ellipse>`, `<star>`, `<shape>`, `<screen>`, `<sphere>`, `<cylinder>`, `<capsule>`, `<arch>`, `<prism>`, `<cone>`, `<pyramid>`, `<torus>`, `<lathe>`, `<loft>`, `<surface>`, `<mesh>`, `<generator>`, `<model>`, `<wall>`, `<window>`, `<door>`, `<group>`, `<prefab>`, `<light>`, `<line>`, `<route>`, `<locator>`, `<dummy>` |
| Wall cutters | `<bool-negative-box>`, `<bool-negative-arch>`, `<bool-negative-cylinder>` |
| Mesh modifiers | `<taper>`, `<twist>`, `<bend>`, `<stretch>`, `<skew>`, `<array>`, `<extrude>`, `<bevel>`, `<mirror>`, `<noise>`, `<shell>` |
| Expressions | `<let>` in `<scene>`, `<prefab>`, `<group>` and bones; `{expr}` in any attribute value |
| Context-only children | `<gradient>` and `<map>` in any shape or `<material>`, `<shape><fillet>`, `<camera><key>`, `<camera><transform>`, `<camera><use-pose>`, `<pose><joint>`, `<pose><ik>`, `<clip><key>`, `<key><joint>`, `<key><ik>`, `<prefab><joint>`, `<prefab><ik>`, `<prefab><gait>`, `<prefab><layer>`, `<shape><v>`, `<prefab><attach>`, `<decal><variant>` |

Unknown elements produce an `unsupported XML element` error. Element names
and attribute names are case-sensitive.

## Build, edit, validate, and render

```sh
xmllint --noout apps/scener/scenes/sample_room.blks
make scener
./build/bin/scener --check apps/scener/scenes/sample_room.blks
./build/bin/scener --query apps/scener/scenes/sample_room.blks
./build/bin/scener --render apps/scener/scenes/sample_room.blks
./build/bin/scener --render apps/scener/scenes/sample_room.blks \
  --size 1600x900 --camera Main --output-dir render/sample-room
```

After changing a referenced `.blk`, re-run the same `.blks` render command;
prefabs are loaded from disk for each Scener process. Batch rendering defaults
to `1280x800`, all cameras, JPEG output, and the current directory. It
uses a hidden OpenGL context and returns nonzero on load, camera, context, or
write failure.

For scenes authored against the 3ds Max conversion on upstream main, use
`<scene convention="3dsmax">`: position/rotation `(x,y,z)` maps to `(x,z,-y)`
and box size maps to `(x,z,y)` in the Y-up renderer. This takes precedence
over `up`. Omit it to keep native axes and the explicit `up="z"` view mode.

## Checking and querying without a render

`scener --check SCENE` loads the scene without a graphics context and reports
every problem with `file:line`:

| Kind | Severity | Meaning |
|------|----------|---------|
| `element`, `attribute` | error | Unsupported element; attribute that no parser read (typo, or overridden as `color` beside `material`) |
| `prefab`, `material` | error | Missing prefab file; material that is neither defined nor a preset; invalid prefab `up`/`front` |
| `shape` | error | `<lathe>` or `<loft>` naming a `<shape>` that no scene or loaded prefab defines; an extruded `<shape>` line without `<shell>`, a misplaced `<shell>`, or modifiers that leave no valid solid |
| `expression` | error | `{expr}` or `<let>` that does not evaluate |
| `light` | error | No `<light>`/`<sun>`, or a shadow-casting light sealed in a closed shadow-casting mesh |
| `floating` | warning | A unit above the ground plane whose bounds touch no other unit (gap over 0.5 cm) |
| `intersection` | warning | A unit penetrating another closed mesh by more than 1 cm |
| `coplanar` | warning | Same-facing faces on one plane (within 0.01 cm) overlapping by over 1 cm: they z-fight |

A *unit* is the innermost prefab instance, else a `<group>` that holds only
primitives (an authored assembly such as a lamp or a potted plant), else the
shape itself. A prefab checked on its own is one unit (its nested instances
stay separate), takes its materials from whichever scene places it, and unlit
emitters such as bulbs and glints never count as floating. Parts of one unit may interlock; units may only touch. Walls and
`<floor>` are not compared with each other. `sanityIgnore="1"` exempts a
deliberate exception. Coplanar faces are also reported inside one prefab, with
the prefab's own file and lines.

`--check` exits 1 on errors (`--strict`: also on warnings) and prints a one-line
summary; `--json` prints `{"errors", "warnings", "issues": [{"severity", "kind",
"file", "line", "message"}]}` instead.

Geometry is judged in a built view, and each camera's `<transform>` and
`<use-pose>` children build a different one. By default the first camera's view
is checked. `--camera NAME` checks the view of one camera and `--all-cameras`
rebuilds and checks every camera in turn; an issue found that way carries the
camera's name (`"camera"` in JSON, `(camera NAME)` in the text log) and is
reported once, for the first camera whose view shows it. `--time SECONDS`
applies to every view checked. Checking a large scene for every camera costs one
geometry pass per camera.

`scener --query SCENE [--camera NAME] [--time SECONDS]` prints the built scene
as JSON in authored centimetres and axes, in the view of the first camera, or of
the named one: `cameras`, `lights`, scene `materials`, every loaded prefab (file,
leading comment, declared `up`/`front`, local `bounds`, local `attach` points)
and `nodes`. A node is each authored scene element and every prefab instance,
nested ones included, with `id`, `parent`, `tag`, `name`, `source`, `file`,
`line`, world `origin`, world `bounds` (`min`, `max`, `size`), and for prefab
instances world `attach` points and the world `front` vector. `--time SECONDS`
poses characters first. `scener --prefab-info furniture/chair` (resolved under
`./prefabs`) or `--prefab-info path/to/chair.blk` prints the same for one
prefab document.

Use the query instead of hand arithmetic: read the table's `attach.top` or
`bounds.max` to place a cup, the wall's `bounds` to set a shelf flush, and the
instance `front` to aim a chair.

## Expressions

`<let name="W" value="400"/>` defines a number. `{expr}` inside any attribute
value is replaced by the evaluated number, so `pos="0 {W/2} {H - T/2}"` is three
expressions in one vector. A let is visible to the siblings after it and to
their descendants; an inner let of the same name shadows an outer one. A
prefab's lets belong to the prefab file.

```xml
<scene up="z">
  <let name="W" value="400"/>   <!-- room width -->
  <let name="H" value="250"/>
  <let name="T" value="16"/>
  <group pos="0 {W/2} 0" rot="90 0 0">
    <let name="L" value="W - T"/>
    <wall length="{L}" height="{H}" thickness="{T}" material="wall"/>
  </group>
  <let name="seat" value="max(40, H / 6)"/>
  <box pos="0 0 {seat/2}" size="50 50 {seat}" material="wood"/>
</scene>
```

Expressions use the reel language (`+ - * / % ^`, comparisons, `a ? b : c`,
`pi`, `sin cos tan asin acos atan atan2 sqrt pow abs floor ceil round min max
clamp mix hypot rad deg`). Scene expressions are static: reel names such as
`t`, `width` and joint references are rejected. They are evaluated once at
load; the editor and saving keep the source text, and dragging an object
replaces its expression with the dragged value.

## Utilities: `<define>` and `<include>`

A utility is a named, documented composition of atoms, written in XML. The engine has no `box`-like
primitive for it; a `<define>` is expanded at load, before expressions are evaluated.

```xml
<define name="soft-box" doc="Box with rounded vertical edges">
  <param name="width"  doc="x size, cm"/>
  <param name="radius" default="6" doc="corner radius, cm"/>
  <shape closed="0">
    <shell amount="100"/><fillet radius="${radius}"/><extrude amount="80"/><bevel amount="2"/>
  </shape>
</define>
<soft-box width="200" pos="0 50 0" material="mud"/>
```

- `<param name default doc>` declares an argument; a param without `default` is required.
  `${name}` is replaced by the argument text in every attribute of the body (then `{expr}` is evaluated as usual).
- The body is exactly one element. Call attributes that are not params (`pos`, `rot`, `color`,
  `material`, ...) are set on that element; child elements of the call are appended to it.
- An argument written as `{expr}` and used inside another expression becomes `(expr)`; a default may use earlier params (`default="${r0}"`).
- A body may call other utilities. Definitions sit at the top level of a scene or of a `<library>`
  file, which `<include src="utilities.xml"/>` pulls in (path relative to the including file).
  A later definition of the same name replaces an earlier one (warning).
- `scenes/utilities.xml` provides `soft-box`, `slab`, `column`, `beam` and `tube` (the last two run between points a and b, `ax ay az` to `bx by bz`, and take `material` as a parameter); `scenes/handwritten_hut.blks` uses them.
- Saving a scene writes the expanded elements, not the calls.

## Quick example

```xml
<scene ambient="0.10 0.10 0.13" background="0.04 0.05 0.07">
  <camera name="Main" comment="Default forward view" pos="0 200 600" look="0 100 0" fov="60"/>

  <light pos="0 400 0" color="1.0 0.95 0.85" intensity="1.3" castShadows="1"/>

  <material id="red" color="0.8 0.2 0.2" shininess="20"/>

  <box pos="0 0 0" size="200 200 200" material="red"/>
  <sphere pos="300 100 0" radius="80" color="0.2 0.5 1.0"/>
</scene>
```

## Color space and numeric units

Scene files use author-facing sRGB values for every visible RGB color. Enter
the values shown by an ordinary sRGB color picker; do not convert them before
writing XML. The renderer stores those authored values unchanged while loading
the scene, converts them to linear values at the rendering boundary, performs
ambient and per-light calculations in linear space, then lets the sRGB
framebuffer encode the result for display.

| XML data | Authored meaning | Renderer treatment |
|----------|------------------|--------------------|
| `ambient`, `background`, `up`, `convention` | sRGB color | Converted once to linear |
| Material, shape, prefab, unlit, and dummy `color` | sRGB color | Converted once to linear |
| Light and sun `color` | sRGB color/chromaticity | Converted once to linear |
| Light and sun `intensity` | Linear scalar | Never color-converted |
| Position, direction, radius, shininess, transforms | Linear/non-color data | Never color-converted |

Keep color channels normally within `0..1` and use light `intensity` for values
brighter than white. Do not pre-linearize colors or gamma-correct intensity to
compensate for display appearance; either operation causes a double conversion
or mixes two different units. This is the same authoring model commonly used
by linear-space engines: colors are entered as sRGB while shaders receive
linear colors.

Colors remain normalized RGB triples rather than `#RRGGBB` strings. The triple
format is explicit for sRGB authoring, works naturally for lights and ambient
values, and keeps the existing parser/schema simple. Hex input could be added
later as optional syntax, but it should not replace the current representation.

An `unlit="1"` object still follows the color pipeline: its authored sRGB color
is converted to linear before drawing and encoded back to sRGB by the
framebuffer. “Unlit” skips illumination; it does not mean “already linear.”

All spatial values are authored in centimeters (cm). This includes positions,
look-at targets, sizes, radii, dimensions, wall measurements, pivot offsets,
attachment positions, array translations, shape vertices, and spatial geometry
modifier amounts. Rotations remain degrees, scales remain unitless, normalized
deformation amounts remain dimensionless, and colors remain normalized sRGB
triples. The renderer converts centimeter spatial values to its
internal scene units while loading. For example, `pos="0 150 400"` means
`(0 cm, 150 cm, 400 cm)`, and a 30 cm character uses `height="30"`.

## Scene root attributes

The `<scene>` element accepts `ambient` and `background` attributes. These are
not child elements. Never write `<ambient color="..."/>` or
`<background id="..."/>`; the parser ignores those nodes without reporting an
error and uses its defaults instead.

```xml
<!-- correct -->
<scene ambient="0.10 0.10 0.13" background="midnight">
```

```xml
<!-- wrong: both nodes are silently ignored -->
<scene>
  <ambient color="0.10 0.10 0.13"/>
  <background id="midnight"/>
</scene>
```

### `ambient` (attribute of `<scene>`)

Global ambient light color applied to all objects before per-light additive passes. A vec3 value.

| Attribute | Type | Default           | Description |
|-----------|------|-------------------|-------------|
| `ambient` | vec3 | 0.12 0.12 0.14    | Global ambient light, authored as sRGB color |

### `skyReflection` (attribute of `<scene>`)

Default 0 (off). A positive value mirrors the sky, the `ambient` colour times this scale, in glossy
surfaces: a Fresnel-weighted reflection that is stronger on smooth materials, fades with roughness and
shows sky above and darkness below. It stands in for the environment reflections a path tracer gives for
free; 3 to 5 reads as a satin sheen with `ambient` around 0.3.

### `aoRadius`, `aoStrength`, `aoDirect` (attributes of `<scene>`)

They shape screen-space ambient occlusion, which `--ssao` (or View → Toggle Ambient Occlusion) switches on;
without it they change nothing. Occlusion is read from the camera's depth map, so it costs one depth pass.

| Attribute | Type | Default | Description |
|-----------|------|---------|-------------|
| `aoRadius` | float, cm | 35 | How far a surface looks for occluders. 35 draws tight contact lines; 80 to 150 gives a room's corners and the foot of its furniture a soft gradient |
| `aoStrength` | float ≥ 0 | 1 | Scales the darkening; visibility never drops below 25% |
| `aoDirect` | 0..1 | 0 | Share of the occlusion that also dims `<light>` and `<sun>` light. 0 is the physical reading (occlusion only blocks ambient light) and stays invisible where lights dominate; 0.5 to 1 grounds objects in a brightly lit render made for painting over |

```xml
<scene up="z" ambient="0.30 0.26 0.24" aoRadius="90" aoStrength="1.2" aoDirect="0.6">
```

### `background` (attribute of `<scene>`)

Background clear color. Accepts either a preset ID (one-word string, no spaces) or a raw vec3 color.

| Attribute    | Type   | Default         | Description |
|--------------|--------|-----------------|-------------|
| `background` | string/vec3 | 0.08 0.10 0.14  | Preset ID or custom sRGB clear color |

Preset background IDs:

| Preset     | Color           | Notes |
|------------|-----------------|-------|
| `midnight` | 0.02 0.03 0.07 | Deep night blue |
| `twilight` | 0.06 0.05 0.10 | Purple-blue, post-sunset |
| `dusk`     | 0.08 0.10 0.14 | Dark blue-grey |
| `dawn`     | 0.16 0.10 0.14 | Warm dusky pink |
| `overcast` | 0.25 0.27 0.30 | Flat cloudy grey |
| `noon`     | 0.40 0.48 0.64 | Bright sky blue |
| `neutral`  | 0.18 0.20 0.24 | Mid-grey |
| `black`    | 0.00 0.00 0.00 | Pure black for compositing |

```xml
<scene ambient="0.06 0.07 0.10" background="midnight">
```
```xml
<scene ambient="0.10 0.10 0.13" background="0.04 0.05 0.07">
```

## Config tags (top-level children of `<scene>`)

### World up axis

`<scene up="y">` (the default) uses Y up; `<scene up="z">` uses Z up for
camera views, interactive navigation, ground placement and diagnostic layouts.
This never rearranges geometry coordinates, rotations or primitive local axes.
For Z-up scenes, cylinders and walls still have local Y height; rotate them
`rot="90 0 0"` when that local height must point along world Z. Box size always
remains local X/Y/Z. The scene's horizontal compass mapping is authored separately.

### `<camera>`

Defines a viewpoint. Multiple cameras are allowed; select one with
`--camera Name` or inspect them with `--list-cameras`.

| Attribute | Type   | Default  | Description |
|-----------|--------|----------|-------------|
| `name`    | string | Camera1  | Camera identifier |
| `comment` | string | (empty)  | Human-readable description shown by `--list-cameras` |
| `pos`     | vec3   | 0 160 500  | Eye position in cm |
| `look`    | vec3   | 0 120 0  | Look-at target in cm |
| `fov`     | float  | 60       | Vertical FOV in degrees |
| `ortho`   | float  | 0        | Orthographic when > 0: the view's height in cm (its width follows the image's aspect); `fov` is then unused. Shadows from an orthographic view are extruded a finite 2 km instead of to infinity |
| `size`    | `W H`  | (none)   | Pixel size of this camera's image in `--render`, in place of `--size`; one batch run can then frame every camera exactly (sprites on whole pixels) |
| `follow`  | string | (none)   | Prefab instance to track: `pos` and `look` become offsets from its root joint over the ground |

When no `<camera>` tag is present, a default "Camera1" is created with the defaults above.

For a moving camera, add `<key t="2" pos="50 -250 140" look="0 0 120" fov="36"/>`
inside the camera. Use increasing scene times in seconds starting at or above
zero. The starting values come from the camera. Omitted values hold through
that key. Each segment interpolates linearly unless its destination has
`ease="1"` for a smooth start and stop. A following camera applies these
offsets relative to the tracked character. Review the move with `--time`.

A camera may contain additive `<transform>` overrides for named shapes, groups,
or prefab instances. The target keeps its authored transform in every other
camera. An override edits the target the way its author would: `pos` moves it
along its parent's axes (the scene axes for a top-level node) whatever the
target's own rotation, `rot` turns it about its authored position plus
`pivotOffset` using the parent's axes, so a yaw stays a yaw on a tipped or
flying instance, and `scale` multiplies the authored local scale. Camera changes
restore the scene from XML before applying the selected shot's overrides, so a
pose cannot leak between shots. `scener --check --camera NAME` or
`--all-cameras` validates the geometry each camera builds.

| Attribute | Type | Default | Description |
|-----------|------|---------|-------------|
| `target` | string | (required) | `name` of the shape, group, or prefab to transform |
| `pos` | vec3 | 0 0 0 | Additive translation in the parent's frame, centimetres |
| `rot` | vec3 | 0 0 0 | Additive Euler rotation about the target's pivot, parent axes |
| `scale` | vec3 | 1 1 1 | Multiplicative local scale |

```xml
<camera name="ClockReveal" pos="0 100 400" look="0 200 0" fov="48">
  <transform target="secret_clock" rot="0 118 0"/>
</camera>
<prefab source="workshop/clock" name="secret_clock"
        pos="0 200 0" pivotOffset="70 0 0"/>
```

### Character rigs and still poses

Build new characters from [`<bone>` skeletons](#bone): they derive every joint
position from direction, length and girth, mirror limbs, split spines and tails
into links, and ground themselves. The `<group>` rig below remains supported
for existing characters and hand-built mechanisms.

Named `<group>` elements inside a prefab form a joint hierarchy. Put each group origin at its articulation center; parent and child groups define a bone. A group's `pair` attribute explicitly names its mirrored partner. The editor's Hierarchy tab lists these joints for the selected prefab instance. Rotation and offset controls create `<joint>` overrides on that instance; Pivot and Parent change the shared prefab rig. The viewport move and rotate gizmos act on the selected joint. Moving a tip with an active IK target moves its world target.

A `<pose name="...">` stores reusable joint offsets and IK constraints. Poses live in the scene or in the character's prefab (its pose library); a scene pose of the same name wins. `<pose name="B" mirror="A"/>` generates A reflected across the body's left-right plane: `left_`/`right_` names swap, aim and bend azimuths, offset, `pos`, `target` and `pole` X values change sign, and `rot` becomes `(x, −y, −z)`; the generated entries are not saved. A prefab instance can set `pose="Name"` as its default. A camera selects a different pose for one named instance with `<use-pose instance="Actor" name="Reach"/>`. An instance's own `<joint>` or `<ik>` entry overrides the same joint or chain in the selected pose. Legacy camera `<transform>` targets remain global by name; use poses for independent character instances.

```xml
<pose name="Reach">
  <joint target="head" rot="12 0 0"/>
  <ik root="right_shoulder" mid="right_elbow" tip="right_hand"
      target="29 -58 143" pole="0 -1 0" keepOrientation="1"/>
</pose>
<camera name="Closeup"><use-pose instance="Actor" name="Reach"/></camera>
<prefab source="characters/ellipsoid_actor" name="Actor"/>
```

`<joint>` uses `target` for a named group or bone, `pos` for local centimetre offset, and `rot` for local Euler degrees. On a bone, `aim="azimuth elevation"` re-points it in its parent's frame before `rot`; prefer it to Euler angles. `<ik>` names a direct parent → child → grandchild joint chain; with only `tip`, the tip's parent and grandparent form the chain. `plant="1"` without `target` pins the tip at its unposed world position, so a foot stays put while the body bends. Its `target` is a **world-space** position in centimetres; `pole` is a world-space direction indicating the preferred bend. `keepOrientation="1"` preserves the tip's original world orientation, useful for feet. The two-bone solver clamps unreachable targets without stretching bones. `limb="left_arm"` replaces `tip`/`mid`/`root` with a CAT limb: the chain is the limb's last two bones above its palm or ankle, `keepOrientation` defaults to 1, and without `target` the goal is the tip's rest position moved by `offset` (body-frame cm), so the pose works for every instance. `offset` also works with `tip`. `bend="azimuth elevation"` gives the bend direction in the body frame instead of the world `pole`; limb IK defaults to the limb's `bend`, else forward for legs and backward for arms. `weight` (0–1, default 1) blends the goal with the unsolved tip position. The Properties panel reports reachability and distance beyond reach; stderr also records unreachable targets. A fixed world target keeps a foot planted when the root or hips move. A saved pose contains the current pose's constraints and the instance's edits, and can be assigned to another camera.

Named groups accept positive, finite local scale factors on a joint, for example
`<joint target="left_eye" scale="1.42 1 .13"/>`. Scaling acts about the group
origin before rotation. Missing scale defaults to `1 1 1`. Absolute layers
interpolate factors and additive layers multiply by the weighted factors.
Keep facial features in their own groups so the bones retain their lengths.

Mirroring uses the explicit `pair` and reflects local rotations across the character's X plane (`S R S`, with `S = diag(-1,1,1)`). Paired joints should have reflected rest orientations. Mesh `<mirror>` only changes geometry; it does not mirror a grouped rig or pose.

### `<material>`

Named material referenced by shapes via the `material` attribute. Scene-defined materials override built-in presets of the same name.

| Attribute    | Type   | Default        | Description |
|--------------|--------|----------------|-------------|
| `id`         | string | (required)     | Unique material name |
| `color`      | vec3   | 0.8 0.8 0.8    | Diffuse sRGB colour |
| `shininess`  | float  | 8.0            | Sets the highlight's roughness: `roughness = exp(-shininess / 18)`; Blender's roughness r is `-18 * ln(r)` |
| `specular`   | float  | 0.5            | Blender's specular level: reflectance at normal incidence is `0.08 * specular` (0.5 is the usual 4%) |
| `metallic`   | float  | 0              | 0..1; tints the reflection with `color` and removes the diffuse part, as Blender's Metallic does |
| `ramp`       | 16 × vec3 | (none)      | Palette ramp: 48 numbers, sixteen sRGB shades from dark to light |
| `gradientFrom`, `gradientTo`, `gradientAxis` | vec3, vec3, x/y/z | (none), y | A [gradient](#common-attributes) every shape using the material gets, unless the shape sets its own |

A material with a `ramp` is lit like an Ecstatica palette run: for each light,
the surface brightness (N·L, attenuation and light intensity) picks one of the
sixteen shades, with a half-step dither between neighbours, and the light's hue
only tints it. There is no diffuse or specular term; `color` still drives the
ambient fill and flat rendering, so set it to the shade a lit surface should
show. A ramp with the wrong count of numbers is an error (`material`) and the
material falls back to `color`. The Ecstatica importer writes one
`palette_N` ramp material per source colour ID (see
[`tools/ecstatica/IMPORT.md`](../../../../../tools/ecstatica/IMPORT.md)).

Built-in presets (always available, no `<material>` tag needed):

| Preset    | Color           | Shininess | Notes |
|-----------|-----------------|-----------|-------|
| `wall`    | 0.80 0.78 0.72 | 6         | Warm off-white interior |
| `floor`   | 0.35 0.28 0.22 | 12        | Dark wood floor |
| `wood`    | 0.50 0.32 0.18 | 20        | Mid-brown furniture wood |
| `metal`   | 0.70 0.70 0.75 | 60        | Grey metallic |
| `glass`   | 0.65 0.80 0.85 | 90        | Blue-tinted shiny |
| `stone`   | 0.38 0.36 0.33 | 8         | Grey stone block |
| `concrete`| 0.52 0.50 0.46 | 4         | Matte grey |
| `plaster` | 0.90 0.88 0.80 | 3         | Warm flat white |
| `bronze`  | 0.48 0.30 0.14 | 40        | Dark brown metallic |
| `iron`    | 0.28 0.28 0.30 | 55        | Dark grey metallic |

To override a preset, define a `<material>` with the same `id` in the scene. Unlisted materials (e.g. `brass`, `slate`, `fabric`) must be defined explicitly.

### `<chardef>`

Defines reusable character-gizmo proportions for `<dummy type="character"
ref="...">`. Declare it as a top-level scene child.

| Attribute | Type | Default | Description |
|-----------|------|---------|-------------|
| `name` | string | (required) | Definition name referenced by a character dummy |
| `height` | float | 100 | Baseline-to-head height in cm |
| `radius` | float | 10 | Head and landmark radius basis in cm |
| `top` | float | 1.0 | Head-center height as a fraction of `height` |
| `neck` | float | 0.75 | Shoulder/neck height fraction |
| `pelvis` | float | 0.25 | Pelvis height fraction |
| `feet` | float | 0.0 | Foot landmark height fraction |

### `<shape v="0 0 40 0 40 30 25 160 12 270 8 300 0 300">`

A `<shell>` before `<extrude>` thickens an open line into a flat outline, so
line, `<shell>`, `<fillet>`, `<extrude>`, `<bevel>` builds a rounded slab.

A line or outline in the XY plane, given as a sequence of `(x, y)` vertices.
With an `id` it is a reusable profile for `<lathe>` and `<loft>`. With an
`<extrude>` child it also renders where it stands, through its
[modifier stack](#shape-modifier-stack), and takes the
[common attributes](#common-attributes) (`pos`, `rot`, `material`, …) like any
shape. Shapes may appear at the top level of a scene or prefab file and inside
groups.

| Attribute | Type | Default | Description |
|-----------|------|---------|-------------|
| `id`      | string | (none) | Unique name, referenced by lathe/loft; required for a shape used only as a definition |
| `closed`  | int | 0 | 1 if the profile closes back to its first point (for loft cross-sections) |
| `v`       | floats | (none) | The points in order, `x y x y ...` in cm: x is the distance from the axis in the profile plane, y the position along the profile. `{expr}` works inside, as in any attribute |

The points are one array, the way a `<mesh>` writes its vertices. `<v x y/>` children
are still read, after the array, for old files. The lathe sweeper reads the points
top-to-bottom; the loft sweeper projects the profile into world space along the chosen axis.

**Lathe profiles must be open** (`closed="0"`); the first vertex defines the
bottom cap radius and the last vertex defines the top cap radius. The profile
starts at the minimum Y and ends at the maximum Y of the shape; intermediate
vertices define the contour in between. Vertices at `x="0"` produce a closed
tip (the lathe creates a single center point for the cap at that Y).

**Loft cross-section profiles should be closed** (`closed="1"`) when they
represent a closed tube cross-section (e.g. a circle for a pipe or torus). Open
cross-sections (ribbons) are supported but less common.

**Loft path profiles** map the shape's XY to the world XZ plane (Y=0) to form
a 3D sweep path. The path can be open or closed.

Example — a bottle profile for lathe (open, from bottom at y=0 to neck at y=3):

```xml
<shape id="bottle" closed="0">
</shape>
```

Example — a circle for loft cross-section (closed, radius 0.15, 8 segments):

```xml
<shape id="circle_small" closed="1" v="15 0 10.6 10.6 0 15 -10.6 10.6 -15 0 -10.6 -10.6 0 -15 10.6 -10.6"/>
```

Example — a rectangular loft path in XZ (the shape's Y becomes world Z):

```xml
<shape id="rect_path" closed="1" v="-100 -50 100 -50 100 50 -100 50"/>
```

#### Shape modifier stack

After its points, a shape takes modifiers that turn it, step by step and
in document order, into a solid:

| Modifier | Turns | Attributes |
|----------|-------|------------|
| `<fillet>` | the current outline into one with rounded corners. On a line it rounds only the inner bends; on a perimeter or a shelled slab, every corner. A corner on a short edge gets a smaller radius so arcs never overlap | `radius` (cm), `segments` per arc (1–16, default 6) |
| `<extrude>` | a line into a face, or a perimeter into a solid, along local Z, centred | `amount` (cm) |
| `<shell>` | an extruded line's face into a solid of that thickness. It grows to the left of the line's direction; a negative amount grows to the right. Only for lines | `amount` (cm) |
| `<bevel>` | the solid's two extruded rims into rounded ones; must stay below half the extrusion depth and the corner radius | `amount` (cm), `bevelSegments` (1–8) |

`<extrude>` is required, `<shell>` is required for a line (`closed="0"`), and
`<fillet>` may appear before or after either. Any modifier after `<bevel>`
(`<taper>`, `<bend>`, `<array>`, …) deforms the finished mesh. Walls and roofs
of any silhouette come out of one line this way. A roof is its gable line, the
underside drawn left to right, extruded across the building, shelled to its
thickness, with every edge rounded:

```xml
<shape closed="0" pos="0 108 0" material="roof_blue" v="-130 0 0 80 130 0">
  <extrude amount="210"/>
  <shell amount="22"/>
  <fillet radius="10"/>
  <bevel amount="8" bevelSegments="4"/>
</shape>
```

A `<fillet>` before `<shell>` instead rounds only the ridge, keeping the eave
edges sharp.

### `<light>`

Point light source with distance attenuation.

| Attribute    | Type | Default | Description |
|--------------|------|---------|-------------|
| `pos`        | vec3 | 0 300 0   | Light position in cm |
| `color`      | vec3 | 1 1 1   | Light colour authored as sRGB |
| `intensity`  | float| 1.0     | Linear brightness multiplier; never sRGB-converted |
| `radius`     | float| 0       | Attenuation radius in cm (0 = no falloff). Light reaches 25% at this distance |
| `range`      | float| from intensity | Cut-off distance in cm. Beyond it the light neither lights nor shadows: objects farther away are skipped for both, and the light fades smoothly to zero towards it. Left out, it is where the light's contribution, `intensity / (1 + d / radius)^2`, has fallen to 0.05 (at least one `radius`), so strong lights reach farther than weak ones; a light with `radius` 0 has no range. `range="0"` switches the cut-off off |
| `castShadows`| int  | 1       | Whether this light casts stencil shadows |

When `radius` is 0 (default), the light has no distance attenuation — it illuminates at full intensity regardless of distance. When `radius` > 0, smooth quadratic attenuation is applied: the light is 25% of nominal strength at the given radius and reaches roughly 10% around `2.16 × radius`.

A good rule of thumb: set `radius` to about double the distance from the light to the farthest object it should noticeably illuminate.

`<light>` is transformable scene content as well as a valid top-level node. A
top-level position is in world space. Inside a `<group>` or prefab, its position
is local and inherits the complete parent translation, rotation, and scale.
Instance scale changes the light's positional offset but not its intensity.

Keep reusable practical lights inside their fixture prefab:

```xml
<!-- origin is the ceiling suspension point -->
<prefab>
  <cone pos="0 -53 0" radius="28" radiusTop="8" height="20" material="brass"/>
  <sphere pos="0 -61 0" radius="7" color="1 0.96 0.82"
          unlit="1" castShadow="0"/>
  <light pos="0 -64 0" color="1 0.70 0.36"
         intensity="0.85" castShadows="1"/>
</prefab>
```

The light above is inside the bulb and slightly below the opaque shade lip.
The shade may cast shadows; the emitter must not.

### `<sun>`

Directional light (infinite distance). Light rays travel parallel in the given `dir`. Useful for sunlight, moonlight, or any distant light source.

Aim sun or moon light **45–60 degrees below horizontal** so cast shadows have
readable depth and shape. Offset the horizontal angle **15–45 degrees from the
wall axis** so shadows fall diagonally across the room rather than parallel to
walls. Never set one horizontal component to zero — axial shadows read as flat
and uninteresting. The Y component magnitude should be roughly 0.7–1.7 times
the horizontal component magnitude.

| Attribute    | Type | Default | Description |
|--------------|------|---------|-------------|
| `dir`        | vec3 | 1 -1 0  | Direction light travels (normalized automatically) |
| `color`      | vec3 | 1 1 1   | Light colour authored as sRGB |
| `intensity`  | float| 1.0     | Linear brightness multiplier; never sRGB-converted |
| `castShadows`| int  | 1       | Whether this light casts stencil shadows |

Example: moon through a back-wall window at 45° down and 30° horizontal offset:

```xml
<sun dir="-0.6 -1 1" color="0.34 0.48 0.82" intensity="0.82" castShadows="1"/>
```

## Shape objects

All shapes share common attributes plus shape-specific ones. Shapes may contain modifier child elements. The supported shapes include `box`, `rect`, `circle`, `ellipse`, `star`, `shape`, `screen`, `sphere`, `cylinder`, `arch`, `prism`, `cone`/`pyramid`, `torus`, `lathe`, `loft`, and `wall`.

### Common attributes

| Attribute    | Type   | Default          | Description |
|--------------|--------|------------------|-------------|
| `pos`        | vec3   | 0 0 0            | World position |
| `rot`        | vec3   | 0 0 0            | Euler rotation `rx ry rz` in degrees, applied X→Y→Z |
| `scale`      | vec3   | 1 1 1            | Non-uniform scale |
| `material`   | string | (none)           | Reference to a `<material id="...">` |
| `color`      | vec3   | 0.8 0.8 0.8      | Diffuse sRGB colour (used if no material ref) |
| `shininess`  | float  | 8.0              | Highlight roughness, `exp(-shininess / 18)` (used if no material ref) |
| `specular`, `metallic` | float | 0.5, 0       | As on a material: reflectance `0.08 * specular`; metallic tints the reflection with the colour (a material ref supplies them if unset) |
| `castShadow` | int    | 1                | Whether this object casts shadows |
| `renderable` | int    | 1                | Whether this object is drawn; non-renderable objects may still cast shadows |
| `unlit`      | int    | 0                | Render the authored diffuse color without ambient or additive light contribution |
| `pivotOffset`| vec3   | 0 0 0            | Offsets the rotation center. Translate by offset, rotate, translate back |
| `attach`     | string | (none)           | Snap to a named instance's attach point: `instanceName:slotName` |
| `tint`       | int    | 0                | On prefab children, allow instance `color` to replace this part's diffuse color |
| `gradientFrom`, `gradientTo` | vec3 | (none) | Colour multipliers at the minimum and maximum of the shape's bounding box along `gradientAxis`; a gradient is on when either is given, the missing one is `1 1 1` |
| `gradientAxis` | x, y, z | y | The shape's own axis, before `pos`, `rot` and `scale` (a tube extruded along Z takes `z`) |

If a `material` attribute is given, `shininess`, any `ramp`, its gradient and its maps come from the referenced material definition, and so does `color` unless the shape gives its own: a stone material can carry its mottle and bump while every block keeps its colour.

**Gradients** shade a shape without painting vertices. Like a UV gizmo, the bounding box of the shape's
own mesh (after its modifiers, before its transform) maps to 0..1 along `gradientAxis`, and the colour is
`color` multiplied by the blend of `gradientFrom` and `gradientTo` at that position. They are sRGB
multipliers, so `0.6 0.6 0.6` to `1.2 1.2 1.2` darkens the foot of a bush and brightens its crown, and
`0.4 0.4 0.5` to `1 1 1` gives a wall ambient occlusion. Lit, ambient and `unlit` shapes all use it.

Scener has no per-vertex colour: a colour that varies over a shape is a gradient whose **gizmo** says where
it runs, the way a 3ds Max map is placed by its UVW gizmo. The attributes above are the bounding-box gizmo; a
`<gradient>` child (of a shape or a `<material>`) states the whole gizmo and wins over them:

| Attribute | Type | Default | Description |
|-----------|------|---------|-------------|
| `from`, `to` | vec3 | `1 1 1` | sRGB colour multipliers at coordinate 0 and 1 (with `color="1 1 1"` they are the colours) |
| `type` | box, line, radial, uv | box | The gizmo; see below |
| `axis` | x, y, z | y | `box`: the bounding box along this local axis maps to 0..1 |
| `start`, `end` | vec3 (cm) | (required for line, radial) | `line`: the coordinate is the projection on start→end (0 at start, 1 at end); `radial`: the distance from `start` over the distance to `end`, taken per pixel |
| `tile` | `tu tv` | `0 1` | `uv`: coordinate = u·tu + v·tv + offset over a `<surface>`'s parameters (both 0..1) |
| `offset` | float | 0 | Added to the coordinate |
| `repeat` | 0/1 | 0 | The coordinate wraps (stripes, rings) instead of clamping to 0..1 |
| `mirror` | 0/1 | 0 | Ping-pong, as 3ds Max's mirror tiling: the coordinate folds about 0.5 (after `repeat`), 0 at both ends and 1 in the middle, so one gradient gives a centre stripe or a leaf brighter along its midrib |
| `edge` | 0..1 | 0 | A hard step from `from` to `to` at this value (filtered over a pixel); 0 blends smoothly |
| `power` | float > 0 | 1 | Curves the blend: amount = coordinate^power |

Points are in the shape's own coordinates (before `pos`, `rot`, `scale`; a `<mesh>` or `<surface>`'s point
units). The coordinate is per vertex and the step, wrap and curve per pixel, so a stripe crosses triangles
cleanly:

```xml
<!-- candy cane: a spiral of stripes over a closed tube, u + 5 v -->
<surface segments="24 60" closed="u" color="1 1 1" x="14*cos(u*2*pi)" y="v*160" z="-14*sin(u*2*pi)">
  <gradient type="uv" tile="1 5" repeat="1" edge="0.5" from="0.83 0.13 0.17" to="0.98 0.95 0.9"/>
</surface>
<!-- glowing ember: brighter towards a point, by distance -->
<sphere radius="30" color="1 1 1"><gradient type="radial" start="0 20 0" end="0 -30 0" from="1 0.8 0.3" to="0.5 0.1 0"/></sphere>
```

### `<map>`: procedural textures

A `<map>` is a texture made by a formula and evaluated per pixel, placed on the shape by a gizmo like a 3ds Max
map by its UVW Map. It lays an amount, 0..1, between `from` and `to` (sRGB colour multipliers, so with
`color="1 1 1"` they are the colours) and can raise the surface by it (`bump`). A shape or `<material>` takes up to
four; their colours multiply. A material's maps apply to every shape using it unless the shape has maps of its
own. `<map type="gradient" mapping="box|line|radial|uv" …>` is the same as `<gradient type="…" …>`, with the
gradient's attributes.

| Attribute | Type | Default | Description |
|-----------|------|---------|-------------|
| `type` | noise, checker, bricks, gradient | noise | The pattern |
| `mapping` | object, box, uv, x, y, z | object (noise), box (others) | The gizmo. `object`: the shape's own 3D space (noise only). `box`: each face takes the plane across its main axis, as Max's Box mapping. `uv`: a `<surface>`'s or `<lathe>`'s parameters. `x`, `y`, `z`: one plane across that axis |
| `size` | 1 to 3 floats | 20 (cm); 1 for uv | The period: a noise's feature size, a checker square, a brick's length and height (cm, in the shape's own units); for `uv` in u and v |
| `offset` | vec3 (cm) | 0 0 0 | Moves the pattern |
| `from`, `to` | vec3 | 1 1 1 | Multipliers at amount 0 and 1 |
| `power` | float > 0 | 1 | Curves the amount |
| `bump` | float (cm) | 0 | How far amount 1 stands out; the shading normal follows, no geometry moves |
| `octaves` | 1–6 | 3 | noise: layers of finer detail |
| `seed` | float | 0 | noise, bricks: another arrangement |
| `mortar` | float (cm) | 1 | bricks: the joint's width; amount is 1 in the joints, 0 on the bricks (so `bump` raises the bricks) |
| `bond` | float | 0.5 | bricks: how far each row shifts, in brick lengths (0.5 is running bond) |
| `vary` | 0..1 | 0 | bricks: each brick's colour varies by up to this much |

The archived material-map study shows bricks with bump and per-brick variation, a noise-bumped sphere, a checker box, and a stone material on two blocks. The procedural material definitions below reproduce these effects.

Points are in the shape's own coordinates (before `pos`, `rot`, `scale`), so a pattern moves with its shape and
scales with it. Edges of checkers and joints are filtered over a pixel.

```xml
<!-- a brick wall: running bond, raised bricks, each a little different -->
<box size="160 120 20" color="0.75 0.4 0.3">
  <map type="bricks" size="24 8" mortar="1.2" vary="0.12" to="0.95 0.92 0.85" bump="0.8"/>
</box>
<!-- a stone material: mottled and rough; every block using it keeps its own colour -->
<material id="stone" shininess="4"><map type="noise" size="6" from="0.8 0.8 0.8" to="1.15 1.15 1.15" bump="0.6"/></material>
<box size="50 40 50" material="stone" color="0.8 0.7 0.5"/>
<!-- a chequered sheet, by its own u and v -->
<surface segments="8 8" color="1 1 1" x="u*100" y="0" z="v*100"><map type="checker" mapping="uv" size="0.125" from="0.9 0.2 0.2" to="1 1 1"/></surface>
```

An unlit object still renders into the depth buffer. Its `castShadow` setting is
independent, although visible emitter geometry normally uses
`unlit="1" castShadow="0"` so it stays bright without blocking the light it
represents.

**Rotation convention:** `rot="rx ry rz"` applies rotations around X, then Y, then Z. Positive Y rotation maps the **+X** axis toward **-Z** and **+Z** toward **+X**.

### `pivotOffset` attribute

Shifts the rotation center away from the object's origin. The object is translated by `+pivotOffset`, rotated, then translated by `-pivotOffset`. Useful for hinged objects (book covers, open drawers) or any shape that should rotate around an edge instead of its center.

```xml
<!-- box rotating 45° around its left edge (half-width = -0.15) -->
<box pos="0 50 0" size="30 2 20" rot="0 0 45" pivotOffset="-15 0 0"/>
```

The `pivotOffset` is in local space, applied before the object's own `rot`. Rotation-only matrices (for normals) are unaffected.

### `<surface>`

A parametric sheet: a grid of `segments="nu nv"` quads over u, v from 0 to 1. Use it for draped, curling or
swept forms no profile gives (snow pouring off a roof, a tent cloth, a spiral post), in place of a `<mesh>`
listing every point. The points come either from three expressions in `u` and `v` or from a list:

| Attribute | Type | Default | Description |
|-----------|------|---------|-------------|
| `segments` | `nu nv` (one value: both) | 24 | Quads along u and v, 1 to 512 each |
| `x`, `y`, `z` | expression (cm) | | Each point's coordinates as functions of `u` and `v`, in the [expression](#expressions) language without braces; `{name}` still substitutes a `<let>` |
| `points` | `x y z ...` (cm) | | The (nu+1)·(nv+1) grid points, row by row with u running fastest; what a converter writes |
| `closed` | u, v, uv | (none) | The last column (row) meets the first: their normals are shared, each keeps its own u, v |
| `smooth` | 0/1 | 1 | Averaged normals |
| `twoSided` | 0/1 | 0 | Both faces, for open sheets, as on `<mesh>` |

Give either `points` or all three expressions. The front faces the direction of du × dv. Its vertices carry
u and v, so a `<gradient type="uv">` follows the sheet. It takes the common attributes and mesh modifiers.

```xml
<let name="r" value="40"/>
<surface segments="32 8" closed="u" twoSided="1" color="0.95 0.97 1"
         x="({r}+10*v)*cos(u*2*pi)" y="30*(1-v)-12*v*v*(1+0.3*sin(u*14*pi))" z="-({r}+10*v)*sin(u*2*pi)"/>
```

### `<generator>`

A generator plugin supplies a local mesh with normals and UVs. The regular transform,
material, modifier and export rules apply. See [generator plugins](../../../docs/generators.md).

```xml
<generator plugin="foliage" species="tree" height="520" spread="440" seed="23" detail="near"/>
```

### `<model>`

A glTF 2.0 file (`.glb` or `.gltf`) with its base colour texture, such as a finished character, or a model built by a
[plugin](../../../docs/model-and-panel-plugins.md).

```xml
<model name="worker" src="characters/Worker.glb" pos="0 0 0" rot="0 30 0"/>
<model name="walker" src="characters/Worker.glb" clip="walk" offset="0.4" pos="80 0 0"/>
```

| Attribute | Type | Default | Description |
|-----------|------|---------|-------------|
| `src`     | path | required, or `plugin` | The file, relative to the one that contains the element, or absolute |
| `plugin`  | name | none    | The model plugin that builds it, instead of `src`. Further attributes are the plugin's own |
| `clip`    | name | none    | The animation to play. Without one the model stands in the pose its joints have in the file |
| `speed`   | float | 1      | Clip seconds per scene second; negative plays backwards |
| `offset`  | float | 0      | Clip time in seconds when the scene starts. Give neighbours different ones so they don't step together |
| `loop`    | bool | 1       | `0` holds the last pose instead of starting again |
| `shadowProxy` | name | none | `walker` uses a joint-driven shadow mesh for an animated humanoid GLB or glTF. The default uses the original meshes. |

- glTF metres become scene centimetres, so a 1.8 m character stands 180 units tall. The model keeps
  glTF's axes, Y up and front +Z. In a `<scene up="z">` turn it with `rot="90 0 0"`.
- A clip plays in place: move the model with `pos` or a `<transform-key>` in its group. Clips are not blended.
  An unknown name is an error that lists the file's clips.
- A model inside a bent `<group>`, or under a gradient, still plays its clip, but costs much more per frame.
- The file sets colour, texture filter and wrap, roughness, metallic, specular and unlit. `color` or a
  `material` tints the texture. `material`, `shininess`, `specular` and `metallic` replace the file's finish.
- A grey vertex colour darkens the texture. A gradient on the element replaces it.
- It casts shadows when its meshes are closed. An open mesh that the file marks as double-sided gets back
  faces and casts one too. Any other open mesh is reported and casts none.
- For a crowd, use `<model src="characters/Worker.glb" clip="walk" shadowProxy="walker"/>`.
  This casts one simplified silhouette from the torso, arms, legs and shoes. Clothing, hair and
  carried items lose their individual shadow outlines. Visible geometry and SSAO stay unchanged.
  The proxy expects the named BaseMesh skeleton in metres. Missing joints fall back to ordinary
  mesh shadows. `castShadow="0"` disables both kinds of shadow.
- `<gradient>` and `<map>` children apply; modifiers do not. `--export` writes the geometry and UVs without the texture.

Not shown: normal, metallic-roughness and emissive maps, transparency, morph targets, points and lines; `--check`
warns about them. Compressed geometry, triangle strips and unknown required extensions are errors.
A file is read once per open scene, so reopen the scene after changing it on disk.

### `<mesh>`

The lowest atom: a polygon soup, for geometry no profile or modifier gives (a draped sheet, a converted
Blender mesh). Vertices as `v="x y z x y z ..."` in cm and faces as `f="i j k, i j k l, ..."` (3 to 64
vertex indices each, counter-clockwise seen from outside; a face may be concave, such as a roof's chevron end,
and is ear-clipped in its own plane); `<v x y z/>` and
`<f v="i j k"/>` children say the same for small hand-written meshes. `smooth="1"` shares vertices and averages
normals; `twoSided="1"` adds the reversed faces, for open sheets: each side keeps its own normals, and the sheet
is never turned inside out by the solid-winding check, as it encloses no volume. Takes the [common attributes](#common-attributes)
and mesh modifiers.

### `<box>`

Axis-aligned box centered at origin.

| Attribute | Type | Default | Description |
|-----------|------|---------|-------------|
| `size`    | vec3 | 1 1 1   | Width, height, depth |
| `inset`   | float/vec2 | 0 | Hollow the box into a rectangular tube. One value uses the same inset on X and Y; two values are `insetX insetY`. The opening passes fully through local Z |

### 2D profiles: `<rect>`, `<circle>`, `<ellipse>`, `<star>`

These elements define closed outlines in local XY. They require one child
`<extrude amount="…"/>` to make a renderable solid along local Z. An optional
`<bevel amount="…" bevelSegments="…"/>` follows the extrusion and rounds the
front and back rim. Later mesh modifiers operate on the finished solid.
All dimensions and modifier amounts are in centimetres. The solid is centred
on local Z, so its front face lies at `+amount/2`.

| Profile | Attributes | Defaults |
|---------|------------|----------|
| `<rect>` | `size="width height"` | `1 1` |
| `<circle>` | `radius`, `segments` (8–128) | `0.5`, `32` |
| `<ellipse>` | `size="width height"`, `segments` (8–128) | `1 1`, `48` |
| `<star>` | `outerRadius`, `innerRadius`, `points` (3–32) | `0.5`, `0.25`, `5` |

Any profile may take `<fillet radius segments/>` children before `<extrude>` to round its
corners (a rounded rectangle is a `<rect>` with a fillet); a fillet radius is clamped to half
the shorter side. The
bevel must be smaller than half the extrusion depth and leave a simple,
non-self-intersecting inset outline. If the inset would fold over, Scener
rejects that solid with a diagnostic; reduce the bevel amount. This is
especially relevant to sharp star points.

```xml
<rect size="7.6 16.2"><fillet radius="1.28" segments="8"/>
  <extrude amount="0.8"/>
  <bevel amount="0.16" bevelSegments="4"/>
</rect>
<star outerRadius="3" innerRadius="1.5" points="5">
  <extrude amount="1"/>
  <bevel amount="0.1"/>
</star>
```

### `<screen>`

A thin rounded solid with an image or another scene's camera feed mapped across its front (+Z) face.
The picture is shown at its original sRGB colors by default (`unlit="1"`),
clipped to the rounded outline, and does not cast a shadow by default. Its
aspect ratio should match `size.x / size.y` to avoid stretching. The image
alpha channel is blended over geometry behind the screen.

| Attribute | Type | Default | Description |
|-----------|------|---------|-------------|
| `size` | vec3 | 1 1 0.04 | Width, height, depth in cm |
| `radius` | float | 0 | XY corner radius in cm |
| `segments` | int | 8 | Segments per corner |
| `image` | path | (none) | PNG, JPEG, or BMP file; relative paths start at the scene asset root, absolute paths are allowed |
| `scene` | path | (none) | Instead of `image`, render a `.blks` file. Relative to the declaring scene or prefab file |
| `camera` | name | (required with `scene`) | The source camera, not a camera in the containing scene |
| `resolution` | `W H` | `640 360` | Camera texture dimensions, each from 1 to 2048 pixels |
| `sceneTime` | seconds | (follow containing scene) | Freeze the source camera and animation at a nonnegative time |

The scene asset root is the directory containing `scenes/` and `prefabs/` for
repository scenes, or the scene file's directory for other scenes. A missing
image is a load error. For a reusable prefab, give `<screen>` a default
`image`, then replace it per instance with `screenImage` on the containing
`<prefab>` tag. The override applies to descendant screens and is restored
after that instance, so copies can display different app screenshots.

```xml
<screen name="Live stage feed" pos="64 72 139" rot="90 0 0"
        size="198 132 .13" radius="1.2"
        scene="remote-speaker.blks" camera="Portrait" resolution="720 480"/>
```

In the viewport, batch renders, and reels, the source camera renders directly
to a GPU texture before the containing scene draws. The display is part of the
set: perspective, placement and foreground occlusion come from its geometry.
Matching source, camera, resolution and clock settings share a feed within one
scene. A still or a repeated time reuses the rendered texture. Source scenes
may contain image-backed screens, but scene-backed screens do not nest.

### `<decal>`

An image or baked text texture laid flat on whatever lies under it: a `size.x` by `size.y` quad facing
local +Z, drawn after lighting, depth-tested against the scene without writing
depth and pulled toward the camera so it never fights the surface it lies on.
It casts no shadow and is left out of `--check`. Lay it just above the surface
(a floor decal at Z=0.1, a wall decal on the wall face).

| Attribute | Type | Default | Description |
|-----------|------|---------|-------------|
| `size` | vec2 | 1 1 | Width and height in cm |
| `image` | path | (one source required) | PNG (with alpha), JPEG or BMP; paths as for `<screen>` |
| `text` | string | (one source required) | Single line, at most 256 UTF-8 bytes; alternate source to `image` |
| `font` | string | `sans-medium` | Text only: `sans`, `sans-medium`, `mono`, or a TTF path relative to the declaring file |
| `fontSize` | cm | 60% of the decal height | Text only: physical em height, positive and no larger than the decal height |
| `resolution` | pixels | 128 tall, width from the decal aspect | Text only: two integers in 1–2048; use the same aspect as `size` to preserve glyph proportions |
| `align` | string | center | Text only: `left`, `center`, or `right`; always vertically centered |
| `mode` | string | by source | `multiply` (default for images) darkens the lit surface toward the image colour by its alpha, so stains, grime, soot and cracks keep the scene's light and shadow; `over` (default for text) lays the image colour over the surface by its alpha, unlit, for dust and pale scuffs |
| `opacity` | float | 1 | Scales the image alpha |
| `color`, `material` | | white | Tints the image |

A decal tells a paint-over what is there: a stain reads as a stain in the
render, and an artist or image model can paint it properly.

Text decals use their parent transform and are depth-tested like image decals:
they do not face the camera, cannot draw through foreground geometry, and
are not HUD text. Text is rasterized into a transparent mipmapped texture
at scene load. The same font, resolution, layout and text share a cached
texture within a scene. Long text clips rather than wrapping. The scene
cache limits generated texture storage to 64 MiB and fonts to eight.

Use a child `<variant>` to swap the displayed text without replacing the
geometry. Up to 16 variants per decal, each with a strictly increasing
positive `at` time in seconds. Times follow the **scene** clock, not the
reel's global clock. The parent text displays until the first variant,
and the last matching texture holds. All variants are prepared before use.

```xml
<group name="Spreadsheet display">
  <box pos="27 12.5 57" size="51 1 14" color=".16 .52 .47"/>
  <decal name="Price" pos="27 11.9 57" rot="90 0 0" size="49 13"
         text="$25" font="sans-medium" fontSize="7.6"
         resolution="482 128" color="1 .95 .85">
    <variant at="6" text="$35"/>
  </decal>
</group>
```

Here the decal is parallel to the cell's front face, perpendicular to −Y.
The 0.1 cm offset from the face keeps it attached to the cell without
writing depth.


### Spatial infographic primitives

- **`<locator name="Label" pos="x y z"/>`** marks a point, without visible geometry. Put it
  at scene level or inside a scene group, not inside a reusable prefab. A reel can read it
  with `<point node="Label">`; locator names must be unique in that view.
- **`<transform-key t="2" pos="20 0 0" rot="0 0 15" scale="1 1 1" ease="smooth"/>`**
  goes inside a `<group>`. Times are nonnegative, strictly increasing scene seconds.
  Positions and Euler rotations offset the group's authoring transform in scene axes;
  scale multiplies it. Unspecified channels hold their previous key values. The implicit
  start is the unchanged authored transform; use a time-zero key to start elsewhere.
  Ease names are the same as in reels and each key eases the approach to it. Euler channels
  are unwrapped, so 0° to 360° makes a complete turn.
- **`<route>`** is a genuine depth-tested 3D connector with a round shaft, rounded joints
  and an optional cone arrowhead, not the editor's guide `<line>`. Give it 2–32
  ordered `<point pos="x y z"/>` children in the route's local scene axes (cm). Knots
  may be noncoplanar. A knot's optional `out="x y z"` handle bends the segment
  leaving it, and `in="x y z"` bends the segment entering it. A leg with either
  handle is a cubic Bézier; an omitted handle defaults to the corresponding
  one-third or two-thirds point on the chord. Handles and knots are absolute
  positions within the route's local frame, not offsets. Connect adjoining curve
  handles along the same tangent for a smooth join. Transform the complete route
  with the usual group and shape attributes. Knots are authored coordinates,
  not constraints to other objects. For a straight arrow the head must fit its
  last leg; a curved arrow reserves its head length along the sampled path.

| Route attribute | Default | Description |
|---|---|---|
| `radius`, `arrow` | `1.2`, `1` | Shaft radius in cm and whether to draw the final cone |
| `flatness` | `0.12` | Maximum Bézier tessellation tolerance in cm; smaller values subdivide more, up to 1024 samples per route |
| `headLength`, `headRadius` | 5×, 2.8× shaft radius | Arrowhead dimensions in cm |
| `period`, `phase` | `0`, `0` | Repeat interval and first pulse start, in scene seconds; zero period makes a static route |
| `travel` | `1` | Fraction of the period spent travelling at constant distance per second |
| `pulseRadius`, `pulseColor` | 2.1× shaft radius, white | Unlit pulse size and color; it scales in and out at the ends |

```xml
<route name="Feedback" radius="1.6" color="0.35 0.9 0.8" unlit="1"
       castShadow="0" period="4.5" travel=".46">
  <point pos="-50 0 4" out="-50 45 4"/>
  <point pos="50 0 4" in="50 45 4"/>
</route>
```

### `<sphere>`

UV sphere centered at origin.

| Attribute | Type  | Default | Description |
|-----------|-------|---------|-------------|
| `radius`  | float | 50      | Sphere radius in cm |
| `rings`   | int   | 16      | Latitude subdivisions |
| `slices`  | int   | 24      | Longitude subdivisions |

### `<cylinder>`

Capped cylinder along the Y axis.

| Attribute | Type  | Default | Description |
|-----------|-------|---------|-------------|
| `radius`  | float | 50      | Radius in cm |
| `height`  | float | 100     | Height along Y in cm |
| `tube`    | float | 0       | Wall thickness in cm for a hollow tube with open ends |
| `sides`   | int   | 24      | Number of radial segments |

### `<arch>`

Round-arched solid or frame extruded along Z. This is useful for Roman-arch or round-top windows and doors.

| Attribute | Type  | Default | Description |
|-----------|-------|---------|-------------|
| `width`   | float | 100     | Full outer width in cm |
| `height`  | float | 150     | Full outer height in cm |
| `depth`   | float | 20      | Extrusion depth along Z in cm |
| `tube`    | float | 0       | Frame thickness in cm. `0` yields a solid arch; a positive value yields a hollow arched frame |
| `thickness` | float | 0     | Alias for `tube`, in cm |
| `segments` | int   | 16      | Semicircle subdivisions |
| `inset` | float | 0 | Additional inset between the outer arch and hollow frame opening, in cm |

### `<window>`

A procedural fixed window. One authored element owns the perimeter frame,
optional undivided pane, optional sill and automatic wall opening. Prefer this
primitive for supported window types instead of assembling separate boxes,
arches and cutters. All generated parts select and save as one window.

Use the following schema for exact parameter names and defaults. See
[procedural-windows.md](procedural-windows.md) for runnable examples of every
preset/style, material overrides, recessed placement, open apertures, stacked
windows and reusable prefabs.

#### Window types and styles

These are the complete supported sets; identifiers are case-sensitive.

| `preset` | Outer outline | Default width × height (cm) | Default sill | Height constraint |
|----------|---------------|----------------------------|--------------|-------------------|
| `round-arch` (default) | Straight jambs and a semicircular head | 120 × 180 | Off | `height > width / 2` |
| `cottage` | Rectangle | 120 × 140 | On | Positive height |
| `gothic` | Straight jambs and two circular arcs meeting at a pointed head | 120 × 220 | Off | `height > sqrt(3) * width / 2` |

| `style` | Default frame width | Other effects |
|---------|---------------------|---------------|
| `plain` (default) | `0.06 * min(width, height)` | None |
| `storybook` | `0.10 * min(width, height)` | None; it does not add distortion, ornament or bars |

Style and preset are independent: `preset="gothic" style="storybook"` is valid.
There is no `roman`, `cartoon`, circular, opening/casement, grille or tracery
preset. `round-arch` has fixed semicircular proportions; `gothic` has fixed
pointed-arch proportions. There is no independent arch-rise/radius parameter.
Change `width`/`height` to regenerate the profile. Nonuniform `scale` stretches
finished geometry, including frame thickness; it does not recompute defaults.

#### Window-specific parameters

All lengths are centimetres before transforms. Use `0` or `1` for booleans.
Explicit values override defaults; omitted values are recomputed from the
current dimensions, style and frame width each time the scene is loaded.

| Attribute | Type | Default | Meaning / constraints |
|-----------|------|---------|-----------------------|
| `preset` | enum string | `round-arch` | One of the three presets above |
| `style` | enum string | `plain` | `plain` or `storybook` |
| `width` | positive float, cm | 120 | Full outer width of frame and cutter |
| `height` | positive float, cm | Preset table | Full outer height, including the curved head; must satisfy the preset's height constraint |
| `frameWidth` | positive float, cm | Style table | Inward offset from the sampled outer profile; must leave a nonempty inner opening |
| `depth` | positive float, cm | `1.5 * frameWidth` | Frame extrusion depth, centred on local Z=0 |
| `frameMaterial` | material ID | `material`, or `wood` if neither is set | Material shared by frame and sill |
| `glassMaterial` | material ID | `glass` | Pane material; define custom IDs with `<material>` in the containing scene |
| `pane` | boolean | 1 | Generate the pane; `0` leaves the framed aperture open |
| `paneDepth` | positive float, cm | 2 | Pane extrusion thickness |
| `paneOffset` | finite float, cm | 0 | Pane centre offset along local Z; positive is toward the front |
| `sill` | boolean | 1 for cottage, otherwise 0 | Generate the rectangular sill beneath the opening; does not mean elevation above the floor |
| `sillHeight` | positive float, cm | `frameWidth` | Sill height below the opening |
| `sillProjection` | nonnegative float, cm | `frameWidth` | Extra depth beyond the frame's front and overhang at **each** side; one value controls both |
| `cutWalls` | boolean | 1 | Register the outer profile as a cutter for matching `<wall>` elements |
| `cutDepth` | positive float, cm | `depth` | Depth of the matching volume, centred on the window; does not set the hole's final depth |
| `segments` | integer | 32 | Arc subdivisions, 8–128 inclusive; odd values round up to even; accepted/validated but geometrically unused for cottage |
| `bars` | `columns rows` (one value: both) | `1 1` | Glazing bars dividing the opening into that many panes across and up, 1–12 each; `1 1` leaves it undivided |
| `barWidth` | positive float, cm | `0.4 * frameWidth` | Face width of each bar; must be narrower than a pane cell |
| `barDepth` | positive float, cm | `depth / 2` | Bar depth along local Z, centred on the window, no deeper than `depth` |

`bars="3 4"` lays an even grid over the bounding box of the inner opening: two
uprights and three rails, clipped to the arched or pointed head, plus a rim half
a bar wide along the inside of the frame. The lattice is one solid in the frame
material, casts shadows with the frame (the patterned light a window throws on a
floor) and stays when `pane="0"` opens the aperture. Keep `barDepth` above
`paneDepth` so the bars stand proud of the glass.

For example, a 140 × 200 round-arch with storybook style defaults to a 14 cm
frame and 21 cm depth. Setting `frameWidth="8"` changes the default depth to
12 cm. An explicitly authored `depth="20"` stays 20 cm when frame width changes.

With a pane enabled, `abs(paneOffset) + paneDepth / 2 <= depth / 2` must hold.
For `depth="20" paneDepth="2"`, valid offsets are −9 through +9 cm. Positive
length parameters are validated even when their optional component is disabled:
use `pane="0"`, not `paneDepth="0"`; use `sill="0"`, not `sillHeight="0"`.
All dimensions must be finite. Leave practical clearance from the mathematical
height limit and verify that the requested frame inset leaves glass area.

#### Common attributes and their window semantics

| Attribute | Default | Window behaviour |
|-----------|---------|------------------|
| `name` | None | Names the single window element for selection and camera `<transform target="...">` overrides |
| `pos` | `0 0 0` | Centre of the outer opening's bounding rectangle in the parent frame |
| `rot` | `0 0 0` | Degrees, following the common X→Y→Z convention |
| `scale` | `1 1 1` | Unitless geometry/cutter scale; use nonzero components; reflections are supported |
| `pivotOffset` | `0 0 0` | Pivot in local centimetres for transforms |
| `material` | None | Frame/sill material fallback when `frameMaterial` is absent |
| `castShadow` | 1 | Applies to frame and sill; pane shadow casting is always off |
| `renderable` | 1 | Applies to all visible window parts; does **not** disable its wall cut |
| `unlit` | 0 | Applies to all window parts, not just the pane |

Use named materials for color and shininess. Resolved frame/glass materials
supply those values; a bare `color`, `shininess` or prefab tint is not a reliable
way to override the default wood/glass materials. A `<group material="...">`
is not a material override for its window children.

#### Coordinates, sill and wall matching

Window local X is width, Y is height, Z is depth. The front is +Z.
`width`/`height` describe the **outer frame and opening**, not clear glass area.
The optional sill extends beyond that bounding rectangle. For a Z-up scene,
`rot="90 0 0"` maps window height to world Z and its front to world −Y.

For a Z-up window with this rotation, the nominal opening bottom is
`pos.z - height / 2`. To place a 200 cm opening with its bottom at Z=60,
use `pos.z=160`. The wall origin is different: its base is at local Y=0,
not half its height. Do not add a second vertical half-height to a wall.

The sill spans `width + 2*sillProjection` horizontally. In depth it spans
`-depth/2` to `depth/2 + sillProjection`, with its top seated into the frame
by a tiny internal overlap. It does not automatically extend to the wall face.
For a centred window in a wall of thickness T, the visible front projection is
`depth/2 + sillProjection - T/2`. Increase `sillProjection` when this is too
small. This also increases the side overhang; independent dimensions are not
implemented. See the recessed-window recipe for a worked calculation.

A wall matches when its thickness axis is parallel to the window's thickness
axis, its slab intersects the window's `cutDepth` volume, and the outer profile
overlaps the wall in-plane. The window's XY plane must remain parallel to the
wall's XY plane; an in-plane rotation is allowed, an oblique cut is not.
The resulting hole uses the **exact sampled outer profile** and crosses the
complete wall thickness. A thin frame can therefore cut a thick wall without
setting `cutDepth` to that thickness. For a surface-mounted window outside the
slab, enlarge `cutDepth` enough to reach the slab; it can match more than one
wall, so do not use an unnecessarily large value.

The prepass finds windows inside ordinary groups and prefabs, before building
walls. XML order is immaterial. Window/cutter transforms include parent
transforms, nonuniform scale, reflections and named camera overrides. Moving a
window in the editor rebuilds the wall opening. Overlapping cuts remove their
union, stacked windows work, and a profile may extend beyond a wall edge.
These describe **cutting**, not a guarantee that overlapping visible frames
form sensible architecture. Window-bearing walls can also contain legacy
rectangular, round-arch and circular cutters.

#### Supported composition and current limits

- Place `<window>` at scene level or inside `<group>` / prefab content. It is
  a sibling of `<wall>`, not a child of it: walls reject child elements. Do not add a duplicate negative shape or `<opening>` for
  a procedural window with `cutWalls="1"`.
- `<window>` must have no children. Any child element, including `<array>`,
  `<extrude>`, `<shape v="0 0 35 0 35 10 28 40 15 160 6 230 6 250 0 250">` or a material definition, rejects the whole window.
  Its extrusion is built in through `depth` and `frameWidth`.
- Do not use `attach` on the window or attach-based placement for a containing
  window assembly. The cutter prepass does not resolve attach placements.
- Repeat windows with explicit `<window>` or `<prefab>` instances. Do not put
  an `<array>` on a window-containing prefab: visible prefab copies are
  expanded, but the cutter prepass does not repeat their cuts.
- Only `<wall>` geometry is cut, not `<box>` or arbitrary meshes. To use an
  insert in an existing authored hole, set `cutWalls="0"` and match the opening.
- `cutWalls="0"` does not hide geometry. `renderable="0"` does not stop cutting.
  `pane="0"` removes only the pane, retaining the frame, sill and cutter.
- Glass uses the renderer's existing opaque material rendering. It does not
  give a transparent view of outside scenery. Panes never cast shadows, so
  lighting may pass through conceptually. No window light is created; author
  a separate sun or motivated point light in the scene/group/prefab.
- Only fixed panes are supported, undivided or split by an even `bars` grid.
  Opening sashes, shutters, radial fans, tracery, bevels and custom curve
  syntax are not window parameters.
- The editor's Create controls offer all three presets, and the property
  browser displays their attributes. The browser is currently read-only;
  configure detailed parameters in XML. The editor can move/rotate/scale and
  save the window as one source element.

Unknown presets/styles, unusable dimensions/insets, out-of-frame panes,
`attach`, or children are diagnosed and produce neither window nor cutter.
Treat these diagnostics as validation failures even if the CLI exits zero.
Unknown attributes may be ignored; do not invent parameter names based on
features available in another modeller.

### `<door>`

A source-backed hinged door: one element owns the frame, fitted leaf, handles,
optional pet passage, optional upper window and exact outer-profile wall cut. All parts select, move
and save together. Dimensions and coordinate conventions match `<window>`:
local X width, Y height, +Z front; the origin is the outer bounding-box centre.
For Z-up scenes use `rot="90 0 0"` and `pos.z=height/2` at floor level.

| Attribute | Default | Meaning |
|-----------|---------|---------|
| `preset` | `rectangular` | `rectangular`, `round-arch`, `gothic`; all default to 100 × 210 cm |
| `style` | `plain` | `plain` or `storybook`, same frame-width ratios as windows |
| `width`, `height` | 100, 210 | Positive outer dimensions in cm; arched height constraints match windows |
| `frameWidth` | 6% of smaller dimension | Inward frame offset; 10% with storybook style |
| `depth` | 1.5 × frameWidth | Positive frame depth in cm |
| `leafDepth` | 4 | Positive leaf thickness, no greater than frame depth |
| `clearance` | 0.2 | Nonnegative gap in cm, inset from the frame aperture, including the floor |
| `hinge` | `left` | `left` or `right`, seen from local +Z |
| `openAngle` | 0 | Degrees, −180…180; positive swings toward +Z for either hinge side |
| `frameMaterial` | `material`, otherwise `wood` | Frame finish |
| `leafMaterial` | `material`, otherwise `wood` | Leaf finish |
| `hardwareMaterial` | `metal` | Handles and pet-passage trim |
| `handle` | 1 | Generate a round handle on both faces |
| `petWidth`, `petHeight` | 0, 0 | Both zero disable the passage; otherwise positive cm, height > width/2 |
| `petFrameWidth` | frameWidth / 2 | Positive trim width; the entire trimmed passage must fit in the leaf |
| `window` | `none` | `none`, `round`, `matching`, `rectangular`, `round-arch` or `gothic`; `matching` follows the door preset |
| `windowWidth` | 40% of door width | Positive outer window width in cm, including trim; diameter for `round` |
| `windowHeight` | 28% of door height | Positive outer height in cm; defaults to width for `round`, which requires equal width and height |
| `windowCenter` | 70% of door height | Window centre elevation in cm above the door's bottom, centred horizontally |
| `windowFrameWidth` | frameWidth / 2 | Positive inward trim width, leaving a nonempty aperture |
| `windowFrameMaterial` | frame material | Window trim finish |
| `windowGlassMaterial` | `glass` | Pane material |
| `windowPane` | 1 | `0` leaves an open aperture; only applies when `window` is enabled |
| `windowPaneDepth` | min(2, leafDepth) | Positive pane thickness in cm, no greater than leaf thickness |
| `cutWalls` | 1 | Cut matching wall slabs using the exact outer frame profile |
| `cutDepth` | depth | Positive wall-matching depth in cm |
| `segments` | 32 | Arc subdivisions, 8…128, rounded up to even |

The frame has two jambs and a head, with no bottom crosspiece. Its leaf is
derived from that same aperture with the requested construction clearance.
The closed leaf sits flush with the frame's front; the hinge axis lies at the
front inner jamb edge. `rot` rotates the entire assembly, while `openAngle`
rotates the leaf, its handles, pet trim and window, leaving the frame and wall cut fixed.
Negative angles are supported, but the author must allow clearance from the
wall/reveal and nearby furniture. Scener does not perform collision resolution.

The optional pet passage is a floor-level round arch cut through the leaf.
Its trim follows the same profile and swings with the leaf. It is an open
passage, not an independently hinged flap. It does not create a second wall cut.
The optional upper window cuts only the leaf, with trim derived from the same
profile and a pane seated inside it. `window="round"` creates a circle on any
door; `window="matching"` creates a rectangle, Roman arch or Gothic arch to
match the door preset. An explicit shape can also be used on any door.
Defaults place it wholly in the upper half of the standard door presets.
The complete outer window must fit in the leaf above the pet passage; invalid
sizes, frame insets, pane depths and overlapping openings reject the whole door.
Window dimensions have no effect while `window="none"`.

`windowPane="0"` leaves a genuine open aperture. With a pane, Scener's glass
material remains opaque and does not cast shadows, as for standalone windows;
it does not simulate transparency or create a light. The window trim spans
twice the leaf depth, with no duplicate inner leaf surfaces. All its parts
follow either hinge direction and `openAngle` as part of the one saved door.
Standalone-window `pane` and sill controls do not apply to doors. Door primitives
reject children and `attach`; use explicit sibling placements inside groups or
prefabs, without prefab arrays, as for procedural windows. Named camera
transforms operate on the whole assembly; per-camera open-angle overrides are
not implemented. The property browser shows source attributes read-only;
author detailed dimensions and opening angles in XML.

```xml
<door name="rear-door" preset="round-arch" style="storybook"
      pos="0 0 135" rot="90 0 0" width="154" height="270"
      frameWidth="10" depth="20" leafDepth="8" clearance="0.2"
      frameMaterial="wood" leafMaterial="wood" hardwareMaterial="metal"
      hinge="left" openAngle="0" petWidth="40" petHeight="48"
      petFrameWidth="2" segments="48" window="round" windowWidth="64"
      windowCenter="202" windowFrameWidth="5" />
```

Inspect [the door fixture](../../../tests/procedural_doors.blks) from front,
oblique and rear cameras to check the fixed wall opening and swung leaf.


### `<ellipsoid>`

Ellipsoid centered at origin with semi-axes along local X, Y and Z. Unlike a
scaled `<sphere>`, its normals stay correct for unequal radii.

| Attribute | Type  | Default | Description |
|-----------|-------|---------|-------------|
| `radii`   | vec3  | 5 5 5   | Semi-axes in cm |
| `taper`   | float | 1       | Cross-section scale at +Y relative to −Y, for eggs and teardrops |
| `rings`   | int   | 12      | Latitude subdivisions |
| `slices`  | int   | 16      | Longitude subdivisions |

### Character cosmetic options

A prefab declares `<option name="gloves" enabled="0"/>`; an instance can override it with its own `<option name="gloves" enabled="1"/>` child. `enabled` accepts 0 or 1. Decorative ellipsoid, sphere, capsule, box, cylinder, cone, prism and torus volumes may use `if-feature="gloves"` or `unless-feature="gloves"`. Conditions control geometry only; never attach them to bones, groups or architectural cutters. Options preserve joints, IK targets and animation, and persist in saved XML. See [the importer guide](../../../../../tools/ecstatica/IMPORT.md#cosmetic-options-in-any-cat-character).

### `<bone>`

A character joint plus its body volume, placed by constraints instead of
coordinates. Author skeletons in prefabs. The body frame is fixed: Z up, the
character faces local −Y, and its left is +X. Rotate the prefab instance to
face it elsewhere. Every joint frame starts axis-aligned with the body, so pose
angles always read in body axes. Directions are `"azimuth elevation"` degrees:
azimuth 0 is forward, 90 the character's left, −90 its right, 180 backward;
elevation 90 is up and −90 down.

| Attribute | Type | Default | Description |
|-----------|------|---------|-------------|
| `name` | string | — | Joint name for poses and IK. Name the left of a pair `left_*` |
| `aim` | 2 floats | `0 90` | Rest direction from this joint toward the bone's tip |
| `length` | float | 0 | Joint-to-tip length in cm; a child without `at` starts at the tip |
| `radius` | 1–2 floats | 5 | Girth in cm: side radius, then the other cross radius |
| `taper` | float | 1 | Tip girth relative to the base: pointed ears, tails, snouts |
| `at` | float | tip | Attach along the parent at this fraction of its length, on its surface |
| `from` | 2 floats | `aim` | Direction from the parent's axis to that surface point |
| `sink` | float | ½ min radius | How far the joint sinks below the parent surface, in cm |
| `overlap` | float | ½ min radius | Volume extension past connected joints, hiding seams |
| `segments` | int | 1 | Split into N links named `name`, `name_2` … `name_N`; `links` on CAT parts |
| `aimEnd` | 2 floats | `aim` | Last link direction; links interpolate from `aim`, curving spines, necks and tails |
| `mirror` | 0/1 | 0 | Also build the reflected subtree, renaming `left_` to `right_` |
| `foot` | 0/1 | 0 (1 on `<ankle>`) | Report rest-pose ground clearance so limb lengths can be corrected |
| `ground` | 0/1 | 1 | Root bone only: lift so the lowest rest volume touches Z=0 |
| `volume` | 0/1 | 1 (0 on `<limb>`) | Omit the body volume and keep only the joint |
| `pos` | vec3 | 0 0 0 | Root bone only: offset after grounding |

Bones ignore `rot` and `scale`. `material`, `color`, `shininess`, `rings`,
`slices` and shadow flags apply to the volume. A segmented bone's links inherit
them, `volume`, and `overlap`, and distribute `taper` along the chain. Children with `at` are assigned to
the link that owns that fraction of the chain. Generated mirror and segment
links are not saved; the file keeps what was authored.

Other shapes inside a bone use `on="azimuth elevation"` with optional `at`
(default 1) and `sink` (default 0) to sit on the bone's surface instead of
`pos`. Use this for eyes, noses, buttons and buckles. Grounding, attachments
and `on` use the untapered ellipsoid, so do not attach children near a
strongly tapered tip.

```xml
<bone name="spine" aim="0 0" aimEnd="0 8" segments="2" length="15" radius="7 6.5" material="fur">
  <bone name="neck" aim="0 50" length="5" radius="4.2">
    <bone name="head" aim="0 5" length="8" radius="7 6">
      <bone name="left_ear" at="0.35" from="55 50" aim="28 72" length="6" radius="3 1.1" taper="0.15" mirror="1"/>
      <sphere on="34 12" at="0.8" radius="1.5" material="eye"/>
    </bone>
  </bone>
  <bone name="left_shoulder" at="0.85" from="90 -55" aim="0 -88" length="6.5" radius="2.8 3" mirror="1">
    <bone name="left_forearm" aim="0 -90" length="6.5" radius="2.2">
      <bone name="left_front_paw" foot="1" aim="0 -8" length="3" radius="2.2 1.3"/>
    </bone>
  </bone>
  <bone name="tail" at="0" from="180 25" aim="180 35" aimEnd="165 85" segments="3" length="22" radius="1.8" taper="0.6"/>
</bone>
```

### CAT rig parts

`<hub>`, `<spine>`, `<tail>`, `<limb>`, `<collarbone>`, `<palm>`, `<ankle>`
and `<digit>` are bones with a role, after 3ds Max CAT. They take every
[`<bone>`](#bone) attribute; the tag tells IK and gaits what the part is.
`links="N"` is `segments` under its CAT name, and generated links keep the tag.

| Element | Role |
|---------|------|
| `<hub>` | Pelvis, ribcage or head. The root hub is the pelvis |
| `<spine>` | Links between hubs (spine, neck); the next hub chains from its tip |
| `<tail>` | Links off a hub with a free end |
| `<limb>` | Arm or leg container: zero length and no volume, placed on its hub with `at`/`from`; its first bone sinks as deep as a direct attachment would |
| `<collarbone>` | Optional first bone of an arm; arm swing skips it |
| `<palm>`, `<ankle>` | End of a limb. `<ankle>` defaults to `foot="1"` |
| `<digit>` | Finger or toe chain, attached to a palm or ankle with `at`/`from` |

Extra `<limb>` attributes:

| Attribute | Type | Default | Description |
|-----------|------|---------|-------------|
| `type` | `arm` / `leg` | from the end part | `leg` if the limb ends in an `<ankle>`, else `arm` |
| `bend` | 2 floats | legs `0 0`, arms `180 0` | Body direction the middle joint bends toward, for limb IK and gaits |
| `phase` | float | see `<gait>` | Leg step offset in cycles |

```xml
<hub name="pelvis" aim="0 90" length="12" radius="17 11" material="trousers">
  <limb name="left_leg" type="leg" at="0.25" from="90 0" mirror="1">
    <bone name="left_thigh" aim="0 -90" length="44" radius="7.5 8" taper="0.75">
      <bone name="left_calf" aim="0 -90" length="43" radius="5.5 6" taper="0.75">
        <ankle name="left_foot" aim="0 -10" length="20" radius="4.5 3.5"/>
      </bone>
    </bone>
  </limb>
  <spine name="spine" links="2" aim="0 90" aimEnd="0 86" length="24" radius="14 9.5">
    <hub name="ribcage" aim="0 90" length="20" radius="17 11">
      <limb name="left_arm" type="arm" at="0.9" from="90 0" mirror="1">
        <collarbone name="left_clavicle" aim="90 0" length="8" radius="4">
          <bone name="left_upperarm" aim="90 -82" length="29" radius="5 5.5">
            <bone name="left_forearm" aim="0 -86" length="26" radius="4.2 4.4">
              <palm name="left_hand" aim="0 -90" length="10" radius="4.5 2.2"/>
            </bone>
          </bone>
        </collarbone>
      </limb>
    </hub>
  </spine>
</hub>
```

Presets live in `prefabs/characters/presets/` (`biped`, `quadruped`). Copy one
to start a character; nothing is inherited from it afterwards.

### Timeline: `<gait>`, `<layer>`, `<clip>`

Scene time runs in seconds from 0 (`--time`, `--frames`, the editor's
Animation menu). `<scene duration="…">` sets where editor playback loops. A
prefab instance's `<gait>` and `<layer>` children evaluate in document order
on top of its pose (instance attribute, or camera `<use-pose>`) into one pose
per frame; the instance's own `<joint>`/`<ik>` entries still win.

`<gait>` walks the character along its body's forward axis (local −Y), moving
the instance. Legs are the rig's `<limb type="leg">` parts; left legs step at
phase 0, right legs at 0.5, and legs on a hub other than the root a quarter
cycle later. Feet plant on fixed points, so they never slide; the walk starts
and stops over `ramp` cycles with shorter steps, and each leg's last step lands
on the destination. Before `start` and after the walk ends, the gait only
places the body.

| Attribute | Type | Default | Description |
|-----------|------|---------|-------------|
| `start` | seconds | 0 | When the walk begins |
| `distance` | cm | — | Required. How far to walk |
| `stride` | cm | 1.2 × hip height | Distance per full cycle (two biped steps) |
| `speed` | cm/s | 0.9 × stride | Cruise speed |
| `lift` | cm | 0.07 × stride | Foot clearance in swing |
| `swing` | cycles | 0.4 | Time each foot spends in the air |
| `lead` | fraction of stride | centred stance | How far ahead of the hip a foot lands |
| `ramp` | cycles | 1 | Acceleration and deceleration |
| `bounce`, `sway` | cm | 0, 0.018 × stride | Extra pelvis bob; side-to-side sway |
| `crouch` | cm | 0 | Constant extra knee bend while walking |
| `hipTwist`, `spineTwist`, `armSwing` | degrees | 6, 4, 20 | Pelvis twist, spine counter-twist beyond it, arm swing |
| `pelvisRoll`, `footRoll` | degrees | 3, 20 | Swing-side hip drop; heel/toe pivot roll with ankle compensation |
| `armBend`, `armOut` | degrees | 15, 4 | Elbow bend (more on the forward swing); arms away from the body |
| `direction` | degrees | 0 | Walk direction from the facing: 90 sideways left, 180 backwards |
| `mode` | `line` / `spot` | `line` | `spot` walks in place (no `distance` needed) |

The pelvis also drops automatically so every foot target stays within a nearly
straight leg's reach, which produces the dip at double support.

`<layer>` plays a `pose` or a `clip`:

| Attribute | Type | Default | Description |
|-----------|------|---------|-------------|
| `pose` / `clip` / `mocap` | name / path | — | What to play; scene entries win over the character's; `mocap` is a BVH or Mixamo FBX path from the asset root |
| `start`, `end` | seconds | 0, forever | Active span; a clip's local time starts at `start` |
| `fadeIn`, `fadeOut` | seconds | 0 | Weight ramps (fade-out needs `end`) |
| `weight` | 0–1 | 1 | Peak weight |
| `mode` | `absolute` / `additive` | `absolute` | Pull keyed joints toward the pose, or add to them |
| `mask` | names | all | Joints (and everything below them) the layer affects |
| `mirror` | 0/1 | 0 | Play reflected, as a mirror pose would |
| `speed` | float | 1 | Clip or mocap playback rate |
| `mode` value `adjustment` | — | — | Alias for local `additive`; world-space adjustment is not implemented |
| `from`, `to`, `loop` | seconds, 0/1 | profile first frame, end, 0 | Mocap range within the file and looping |
| `inPlace` | 0/1 | 0 | Mocap: drop horizontal travel |
| `legs` | `ik` / `fk` | `ik` | Source-pole leg IK with support cleanup, or transferred rotations |
| `profile` | name / XML path | `mixamo` for .fbx, otherwise `bvh` | Capture calibration; `cmu` opts into leading-reference-frame conventions |
| `rootMotion` | accumulate / repeat / inPlace | accumulate | Loop translation and heading accumulation, reset, or horizontal root removal |
| `loopBlend` | seconds | 0.12 | Blend into next cycle at the seam; 0 disables |
| `contacts` | auto / none | auto | Detect low, slow supports; authored contacts still apply with none |
| `hands` | contact / fk | contact | Hand support IK or rotation transfer only |
| `handPose` | pose name | — | Override hands with a named pose; absent tracks otherwise retain rest shape |
| `ground` | cm | 0 | Support plane height in character-local coordinates |
| `contactWeight` | 0..1 | 1 | Overall support cleanup strength |

`<clip name length loop ease>` holds `<key t="seconds" pose="…" ease="…">`
entries in time order. A key is a named pose, its own `<joint>`/`<ik>`
children, or a pose refined by them. Between keys, joints missing from one key
are at rest there, and IK goals fade in or out by weight. `ease` is `smooth`
(default), `linear` or `step`; a key's `ease` shapes the blend into it.
`loop="1"` repeats every `length` (default: the last key's time) and blends
the last key back into the first; otherwise the last key holds.

### `<capture-profile>` and `<contact>`

A profile is a scene/prefab child, or the root of an external XML file named by
`layer.profile` (asset-root-relative or absolute). Built-in `bvh` uses OFFSET
rest transforms with `referenceFrame="-1" firstFrame="0"`; `cmu` uses
`referenceFrame="0" firstFrame="1"`. Both are Y-up. Built-in `mixamo` is `bvh`
with `up="z"`. Scener reads a Mixamo FBX directly, converting the first
skeletal take to Z-up centimetres in memory. An exported Mixamo BVH needs
`profile="mixamo"` explicitly. Standard `mixamorig:` joint names map
automatically. See the [examples](../../../docs/character-authoring.md#mixamo-clips).

| Profile attribute | Default | Meaning |
|---|---|---|
| `name` | — | Name used by layers in this scene or prefab |
| `up` | y | x, y, z, -x, -y, or -z source up axis |
| `forward` | derived from hips | Source-space direction vector; projected against up |
| `referenceFrame` | -1 | OFFSET rest (-1), or zero-based calibration frame |
| `firstFrame` | 0 | First playback frame; no implicit frame skipping |
| `scale` | limb-length ratio | Target centimetres per source unit |
| `floor` | ankle-height 5th percentile | Source-up floor coordinate in source units |
| `contactHeight` | 0.08 | Detection height tolerance as a fraction of source leg length |
| `contactSpeed` | 0.35 | Detection speed in source leg lengths per second |
| `contactFade` | 0.05 | Automatic support fade in/out, seconds |

Profile children `<map source="LeftHand" role="left_palm" target="left_palm"
rotation="0 0 0" tip="LeftHandMiddle1"/>` override name matching. `source` is
required. `role` identifies a semantic source joint; `target` optionally maps a
specific rig joint, `rotation` supplies a target-frame XYZ orientation offset in
degrees, and `tip` names an explicit source child for alignment. A target-only
map also works for custom names and finger joints. Supported roles are `hips`,
`chest`, `head`, `head_tip`, and left/right `thigh`, `calf`, `foot`, `toe`,
`collarbone`, `upperarm`, `forearm`, `palm`, `palm_tip`. Omitted channels retain
rest shape; the loader logs mapped finger coverage and contact counts.

Layer children `<contact limb="left_leg" start="0.2" end="0.8" fade="0.05"
weight="1" mode="plant" offset="0 0 0"/>` author support intervals in source
seconds. `limb` is left/right_leg or left/right_arm. Defaults: start 0, end clip
end, fade profile contactFade, weight 1, mode plant, offset 0 cm. An explicit
track replaces automatic detection for that limb, including gaps. `plant`
locks endpoint orientation, `pivot` preserves rotation around the support,
and `slide` preserves horizontal travel. Offset is in the character ground
frame, centimetres. Automatic contacts use pivot mode and release at clip-range
boundaries. Supports use the endpoint's bone/digit volumes on a flat plane;
there is no terrain, prop support or general collision solver. FK limbs ignore
contacts. Layer blending can soften support constraints.

Character instances and prefab roots accept `fingers="0|1"` (choose one,
default 0). An instance overrides its prefab default. Off means simple palms:
hand digit geometry, joint-list entries, capture transfer and support-volume
contributions are omitted, including thumbs. Wrist/palm motion and toes remain.
Authored finger definitions are preserved for later opt-in. `handPose` only
applies to enabled fingers. The biped study explicitly opts in; ordinary gait
and mocap studies use the simpler default.

The biped preset supplies `HandsOpen`, `HandsRelaxed`, and `HandsFist`. Its
knuckles use bone `across`: a signed fraction of the parent's second radius,
combined with longitudinal `at`. This places roots across the palm without
projecting them onto the same ellipsoid surface point. When present, `across`
selects this direct attachment instead of `from`/`sink` surface placement.

### `<capsule>`

Cylinder capped with two hemispheres, centered at origin along the Y axis.
Useful for pill shapes, table legs, railings, handles.

| Attribute | Type  | Default | Description |
|-----------|-------|---------|-------------|
| `radius`  | float | 50      | Radius in cm |
| `height`  | float | 100     | Cylinder height in cm (total = height + 2 × radius) |
| `rings`   | int   | 12      | Subdivision rings for each hemisphere |
| `slices`  | int   | 24      | Radial segments around the Y axis |

### `<prism>`

Regular N-sided prism along Y (flat-shaded).

| Attribute | Type  | Default | Description |
|-----------|-------|---------|-------------|
| `radius`  | float | 50      | Radius of circumscribed circle in cm |
| `height`  | float | 100     | Height along Y in cm |
| `sides`   | int   | 6       | Number of sides (default: hexagonal) |

### `<cone>` / `<pyramid>`

Truncated cone (frustum) along Y. `<pyramid>` is a `4`-sided default.
A cone's sides are smooth-shaded with normals that follow its slope, so a
low-sided cone still reads round; a pyramid keeps flat facets. `smooth`
overrides either: `smooth="0"` gives a faceted low-poly cone (a pine tier),
`smooth="1"` a rounded pyramid.

| Attribute   | Type  | Default | Description |
|-------------|-------|---------|-------------|
| `radius`    | float | 50      | Base radius in cm |
| `radiusTop` | float | 0       | Top radius in cm (0 = pointed) |
| `height`    | float | 100     | Height along Y in cm |
| `sides`     | int   | 24/4    | Radial segments (24 for cone, 4 for pyramid) |
| `smooth`    | int   | 1/0     | Smooth side normals (1 for cone, 0 for pyramid) |

### `<torus>`

Torus lying in the XZ plane, centered at origin. Internally constructed by
sweeping a circular cross-section (2D circle in XY) along a circular path
(circle in XZ) via loft.

| Attribute       | Type  | Default | Description |
|-----------------|-------|---------|-------------|
| `majorRadius`   | float | 50      | Distance from center to tube center, in cm |
| `minorRadius`   | float | 15      | Tube radius in cm |
| `majorSegments` | int   | 24      | Segments around the ring |
| `minorSegments` | int   | 12      | Segments around the tube |

### `<lathe>`

Revolves a named 2D profile around the Y axis to produce a rotationally
symmetric solid (bottle, vase, goblet, column, etc.). Think of it as a
potter's wheel: you define the profile in the XY plane, and the lathe sweeps
it around Y. Its vertices carry u (around, 0..1 from +X) and v (along the profile, 0..1), so a
`<gradient type="uv" tile="6 0" repeat="1" edge="0.5">` paints six stripes around it and `tile="0 3"`
three bands up it.

The referenced shape **must be open** (`closed="0"`). The first profile vertex
defines the radius of the bottom cap; the last defines the top cap. Ends at
`x="0"` produce a pointed or closed tip (the lathe places a single center
vertex for the cap).

`<lathe>` accepts the [common transform attributes](#common-attributes) and
[modifiers](#modifiers) as child elements.

| Attribute   | Type   | Default | Description |
|-------------|--------|---------|-------------|
| `shape`     | string | (required) | Name of a `<shape id="...">` defined in the scene or prefab |
| `segments`  | int    | 24      | Number of angular subdivisions around the Y axis |

```xml
<shape id="vase" closed="0">
</shape>

<lathe shape="vase" segments="32" pos="0 0 0" material="glass"/>
```

### `<loft>`

Sweeps a 2D cross-section shape along a 2D path shape to create a 3D mesh
(pipes, rails, molding, swept frames, etc.). The path shape's XY is mapped to
the world XZ plane (with Y=0) to define 3D sweep stations. The cross-section
shape is placed at each station, oriented perpendicular to the path tangent.

When `closed="1"`, the loft wraps the last ring back to the first to form a
closed loop. When `closed="0"`, the first and last rings receive flat end caps.

`<loft>` accepts the [common transform attributes](#common-attributes) and
[modifiers](#modifiers) as child elements.

| Attribute    | Type   | Default | Description |
|--------------|--------|---------|-------------|
| `pathShape`  | string | (required) | Name of a shape defining the 3D sweep path (XY→XZ) |
| `crossShape` | string | (required) | Name of a shape defining the 2D cross-section |
| `closed`     | int    | 0       | 1 to connect end ring back to start ring (loop) |
| `segments`   | int    | *pathShape points* | Number of stations along the path (defaults to the shape vertex count) |

```xml
<shape id="path_L" closed="0" v="0 0 200 0 200 100"/>

<shape id="circle_ring" closed="1" v="8 0 5.6 5.6 0 8 -5.6 5.6 -8 0 -5.6 -5.6 0 -8 5.6 -5.6"/>

<loft pathShape="path_L" crossShape="circle_ring" closed="0" segments="16" material="metal"/>
```

### `<wall>`

A wall owns its lower/upper finishes and optional baseboard, divider and ceiling
trims. Local X is length, Y is height (base at zero), and Z is thickness.
All generated parts inherit the wall's transform, selection identity,
`castShadow`, `renderable` and `unlit`. Lengths below are centimetres.

| Attribute | Default | Meaning |
|---|---|---|
| `length`, `height`, `thickness` | 400, 270, 20 | Positive wall dimensions |
| `lowerHeight` | 0 | Section boundary measured from the base, within 0..height; 0 means all upper, height means all lower |
| `lowerMaterial`, `upperMaterial` | wall material | Material of each section |
| `lowerColor`, `upperColor` | section material color | Optional sRGB overrides |
| `bottomTrimHeight` | 0 | Baseboard height, measured upward from the base; 0 disables |
| `middleTrimHeight` | 0 | Divider height, centred at lowerHeight; 0 disables |
| `topTrimHeight` | 0 | Ceiling trim height, measured down from the wall top; 0 disables |
| `trimDepth` | 2 | Positive projection beyond the wall face |
| `trimSide` | front | `front` (+Z), `back` (−Z), or `both` |
| `trimMaterial`, `trimColor` | wall material/color | Shared trim finish; explicit color overrides the material color |
| `bottomTrimDepth`, `middleTrimDepth`, `topTrimDepth` | trimDepth | Per-trim projection overrides |
| `bottomTrimMaterial`, `middleTrimMaterial`, `topTrimMaterial` | shared trim finish | Per-trim material overrides |
| `bottomTrimColor`, `middleTrimColor`, `topTrimColor` | per-trim material color | Per-trim sRGB color overrides |

The sections are adjoining solids, not coplanar painted overlays. Trims project
outward from the selected face and stay within the wall's vertical extent.
Enabled trim bands cannot overlap; a divider needs space on both sides of
`lowerHeight`. Zero dimensions, non-finite dimensions, invalid sides, overlapping
trims and child elements are rejected with a diagnostic. Use sibling windows,
doors or negative cutters, with shared group/prefab transforms when useful.

```xml
<wall length="600" height="300" thickness="24"
      lowerHeight="110" lowerColor="0.20 0.32 0.28" upperColor="0.72 0.65 0.52"
      trimMaterial="wood" bottomTrimHeight="12" middleTrimHeight="6"
      topTrimHeight="16" trimDepth="3" topTrimDepth="6"/>
<door preset="round-arch" pos="-180 110 0" width="100" height="220"/>
<window preset="gothic" pos="100 190 0" width="120" height="180"/>
```

Wall matching happens once against the structural slab. Each matching cutter's
profile is subtracted from **both sections and every trim**, even when the
trim projects beyond the cutter's depth. Doors cut baseboards down to the floor;
windows cut a divider only where the opening crosses that band. Rectangular,
round, arched and Gothic profiles, overlapping openings, and profiles crossing
section boundaries all use the same polygon subtraction. XML order is immaterial.
Procedural door/window matching uses depth overlap; negative box/arch/cylinder
cutters must span the structural slab. Cutters must remain parallel to the wall.
This is wall-specific geometry, not arbitrary mesh CSG or automatic corner mitres.
At room corners, choose lengths and trim sides so perpendicular trim runs meet
without overlapping. Detailed moulding profiles and panel relief are not generated.

### `<floor>`

An automatic rectangular floor assembled from individually colored, closed solid
elements over a recessed backing/grout slab. Its walkable top is at local Y=0,
its bottom at Y=−thickness, and width/depth extend symmetrically along X/Z.
Rotate `rot="90 0 0"` for a Z-up scene. Normal group/prefab transforms, materials,
selection, `renderable`, `unlit` and `castShadow` apply to the whole floor.

| Attribute | Default | Meaning |
|---|---|---|
| `style` | boards | `boards`, `squares`, `hexes`, `stones` |
| `width`, `depth` | 400, 400 | Positive overall footprint, cm |
| `thickness` | 18 | Total floor thickness, cm |
| `tileDepth` | 2 | Element thickness/recess to grout, positive and less than total thickness |
| `tileWidth` | 20 | Course width for boards/stones, square side length, or hex width across flats |
| `tileLength` | 120 for boards; tileWidth otherwise | Length along X for boards/stones; omit for squares/hexes |
| `gap` | 0.2 | Joint width, cm; nonnegative and less than half the smaller element dimension |
| `colorVariation` | 0.1 | Per-element brightness variation in 0..1; 0 gives uniform color |
| `seed` | 1 | Integer seed for repeatable variation and stone sizing |
| `missing` | 0 | Fraction of elements left out, 0..1: the backing (grout finish) shows where they were |
| `heightVariation` | 0 | Each element raised or sunk by up to this many cm, less than thickness − tileDepth: warped or loose boards |
| `material`, `color`, `shininess` | common shape defaults | Base element finish; a named material takes precedence over common color/shininess |
| `groutMaterial`, `groutColor` | floor finish | Backing/grout finish; explicit groutColor overrides its material color |

Boards have staggered end joints; squares form a regular grid; regular hexagons
tessellate in staggered rows. Stones are staggered paving blocks with varied
widths and clipped corners, not a random rubble/Voronoi surface. `tileLength`
may differ from `tileWidth` only for boards/stones. Change orientation using the
floor transform. Every edge element is clipped automatically to the footprint.
The backing closes joints from below; no separate authored base slab is needed.

One deterministic scalar per element multiplies all three authored sRGB
channels by a value in `[1-colorVariation, 1+colorVariation]`, clamped to `[0,1]`.
This preserves hue until clipping. Changing variation alone leaves geometry
unchanged; the same parameters and seed reproduce the same floor regardless of
load order. Stone geometry also uses the seed. Floors do not consume the global
random generator. Generation is limited to 10,000 candidate cells per floor;
invalid or excessive requests emit a diagnostic and generate no partial floor.
Children/modifiers and floor cutouts are unsupported.

```xml
<floor pos="0 0 -300" width="600" depth="600" style="boards"
       tileWidth="22" tileLength="160" gap="0.3" material="wood"
       colorVariation="0.18" seed="23" groutColor="0.10 0.07 0.04"/>
<floor pos="800 0 -300" width="500" depth="600" style="hexes"
       tileWidth="35" gap="1" color="0.52 0.55 0.58"
       colorVariation="0.2" seed="7" groutColor="0.18 0.18 0.18"/>
```

See `tests/procedural_surfaces.blks` for all four styles beside two-section walls
with automatically cut trims, doors and windows, and the workshop for a complete
room using these elements.

### `<bool-negative-box>`

A non-rendered rectangular wall cutter. It accepts the common `pos`, `rot`,
`scale`, and `pivotOffset` transforms plus `size`. Its local X is opening width,
local Y is opening height, and local Z must cross the wall thickness.

This is deliberate wall-opening metadata, not unrestricted mesh CSG: it cuts
only `<wall>` geometry, and its axes must align with the target wall's local
axes. Parent or prefab rotation is supported when the cutter and wall remain
aligned. Oblique cutters are ignored.

```xml
<!-- Custom rectangular insert: for standard windows prefer <window>. -->
<prefab>
  <bool-negative-box size="200 170 30"/>
  <box pos="-94 0 4" size="12 170 16" material="wood"/>
  <box pos="94 0 4" size="12 170 16" material="wood"/>
  <!-- top, bottom, pane, and mullions -->
</prefab>
```

Place the complete insert once: `<prefab source="window" pos="x y z"/>`.
Do not declare a duplicate child `<opening>` on the wall.

### `<bool-negative-arch>`

A non-rendered round-arch wall cutter using the same transform rules and wall-only
scope as `<bool-negative-box>`. It reads `width`, `height` and `depth`; align local
Z to the wall thickness and extend `depth` completely through both wall faces.
The legacy cutter does not read `segments`, so an independently authored arch
frame is not guaranteed to share its sampled boundary. Prefer `<window>` for
windows: it owns both the geometry and exact cutter profile. Keep this primitive
for custom inserts such as doorways.

```xml
<prefab>
  <bool-negative-arch width="220" height="235" depth="34"/>
  <arch width="220" height="235" depth="10" tube="14" segments="16" material="wood"/>
</prefab>
```

### `<bool-negative-cylinder>`

A non-rendered circular wall cutter with the same wall-only and alignment
rules as the other cutters. The cylinder axis is local Z, so `depth` must pass
fully through the wall.

| Attribute | Type | Default | Description |
|-----------|------|---------|-------------|
| `radius` | float | 50 | Opening radius in cm |
| `depth` | float | 30 | Cutter depth along local Z in cm |

```xml
<bool-negative-cylinder pos="0 180 0" radius="45" depth="30"/>
```

### `<group>`

A container that applies its transform to all children. Groups do not render geometry.

```xml
<group pos="0 200 0" rot="0 45 0">
  <box size="100 100 100"/>
  <sphere pos="100 0 0" radius="30"/>
</group>
```

#### Wrapped groups: round walls

`wrapRadius` bends everything in a group around a vertical cylinder, so a round
room is authored as a flat wall. Lay the contents out flat in the group's frame:
local X runs along the wall, local Y is up and local Z is the wall's thickness.
On load the group is wrapped about the axis parallel to local Y through
`(0, y, wrapRadius)`; X becomes arc length, so 100 cm along X stays 100 cm along
the surface at Z=0.

| Attribute | Type | Default | Description |
|-----------|------|---------|-------------|
| `wrapRadius` | float, cm | 0 (flat) | Radius of the surface at local Z=0. Positive puts the axis in front (+Z), so a wall's front is the concave inside of a round room; negative puts it behind, for a tower seen from outside |
| `wrapSegment` | degrees | 5 | Arc between the slices cut through the contents, 0.5–45; smaller is smoother |

```xml
<!-- A quarter of a round room of radius 6 m: the origin sits on the wall's inner face, mid-arc. -->
<group pos="0 600 0" rot="90 0 0" wrapRadius="600" wrapSegment="3">
  <wall pos="0 0 -15" length="942" height="300" thickness="30" material="stone"/>
  <window preset="round-arch" pos="-200 150 -15" width="120" height="200" bars="3 4" pane="0"/>
  <window preset="round-arch" pos="200 150 -15" width="120" height="200" bars="3 4" pane="0"/>
  <box pos="-200 46 8" size="140 8 16" material="stone"/>   <!-- a sill under the first window -->
</group>
```

Walls, their trims, windows and doors (with the openings they cut), prefab
instances, primitives and `<light>` positions all follow the curve; cutting
happens while the group is still flat, so keep a window in the same wrapped
group as its wall. Normals turn with the arc, so the wall shades as one smooth
surface. The objects are baked into the group's frame and share no model with
copies elsewhere. Limits: a `wrapRadius` group inside another is ignored with a
warning; `<screen>` images and characters are not wrapped; procedural `<map>`
patterns are laid over the bent shape, so bricks compress towards the ends of an
arc longer than about 90°; `--query` reports the flat `origin` of a wrapped
node beside its true wrapped `bounds`; and `--check` measures penetration
against a curved slab's bounding volume, so mark a deliberate large backdrop
inside the arc `sanityIgnore="1"`.

## Modifiers

Modifiers are child elements of mesh-producing shapes: `<box>`, `<sphere>`,
`<cylinder>`, `<capsule>`, `<arch>`, `<prism>`, `<cone>`, `<pyramid>`,
`<torus>`, `<lathe>`, and `<loft>`. They are applied in document order in
local space before the shape transform. `<array>` is also accepted as a child
of a `<prefab>` instance, where it repeats the complete prefab assembly.
`<window>` does not accept modifier children.

The deform modifiers (`taper`, `twist`, `bend`, `stretch`, `skew`) take the parameters of their 3ds Max
namesakes, so a Max user's intuitions carry over. Each acts along `axis` through a **gizmo centre** and shares
these attributes:

| Attribute | Type | Default | Description |
|-----------|------|---------|-------------|
| `axis` | x, y, z | y | The axis the effect runs along (Scener is Y-up: Max's Z is `y`) |
| `center` | vec3 (cm) | on the axis at the bottom of the bounds | The gizmo centre in the shape's own coordinates. The default puts it where a Max primitive's pivot sits: at the base, crosswise at the origin. `center="0 0 0"` is the middle of a centred primitive (`box`, `prism`, `sphere`, an extruded profile) |
| `limit` | `lower upper` (cm) | (none) | Max's Limit Effect: the effect happens between these distances from the centre along the axis, and the geometry beyond carries on rigidly (a bend goes on straight, a twist keeps its last angle) |

A vertex's coordinate along the axis is z = a / H: a its distance from the centre, H the gizmo's extent (the
mesh's size along the axis, or upper - lower when limited). Normals follow every deformation exactly (they
take the inverse transpose of its Jacobian), so smooth shading stays right.

The `<array>` modifier duplicates the mesh rather than deforming it. Place it last so copies include the effect of any preceding deform modifiers.

### `<taper>`

Scales the cross-section by 1 + amount·z + curve·z·(1 − z). With the default centre the base keeps its size and
the top is scaled by 1 + amount; with `center="0 0 0"` on a centred shape the ends are scaled by 1 ∓ amount/2.

| Attribute | Type | Default | Description |
|-----------|------|---------|-------------|
| `amount` | float | 0 | Max's Amount: how much the far end scales (−1 brings it to a point) |
| `curve` | float | 0 | Max's Curve: bows the sides out (positive) or in (negative) |
| `effect` | crosswise axes | both | Max's Effect: which crosswise axes scale, e.g. `x` or `xz` for `axis="y"`. Two tapers with different effects give different insets per side |
| `symmetry` | 0/1 | 0 | Taper both sides of the centre alike (z = abs(a) / H) |

```xml
<prism radius="40" height="200" sides="4">
  <taper amount="-0.6"/>                       <!-- base 80 cm, top 32 cm -->
</prism>
<box size="100 100 100">
  <taper center="0 0 0" amount="-1" effect="x"/><taper center="0 0 0" amount="-0.3" effect="z"/>   <!-- top 50 x 85 cm -->
</box>
```

### `<twist>`

Turns the cross-section about the axis through the centre by angle·z.

| Attribute | Type | Default | Description |
|-----------|------|---------|-------------|
| `angle` | degrees | 0 | Max's Angle: the turn over the gizmo's extent |
| `bias` | −100..100 | 0 | Max's Bias: positive gathers the turn towards the centre, negative towards the far end |

```xml
<prism radius="48" height="290" sides="4"><twist angle="38"/></prism>
```

### `<bend>`

Curls the axis through angle over the gizmo's extent, about the centre.

| Attribute | Type | Default | Description |
|-----------|------|---------|-------------|
| `angle` | degrees | 0 | Max's Angle |
| `direction` | degrees | 0 | Max's Direction: turns the bend about the axis, from the first crosswise axis (x for `axis="y"` or `"z"`, y for `"x"`) |

```xml
<cylinder radius="10" height="300"><bend angle="90"/></cylinder>                  <!-- a quarter circle from its base -->
<cylinder radius="10" height="300"><bend angle="90" limit="150 300"/></cylinder>  <!-- straight, then a hook -->
```

### `<stretch>`

Scales along the axis by 1 + stretch from the centre while the cross-section takes the opposite scale,
1/sqrt(1 + stretch), strongest at the centre and gone at z = ±1.

| Attribute | Type | Default | Description |
|-----------|------|---------|-------------|
| `stretch` | float > −1 | 0 | Max's Stretch |
| `amplify` | float | 0 | Max's Amplify: strengthens (positive) or weakens (negative) the crosswise scale |

```xml
<sphere radius="50"><stretch stretch="0.5" center="0 0 0"/></sphere>
```

### `<skew>`

Slides the cross-section by amount·z towards direction.

| Attribute | Type | Default | Description |
|-----------|------|---------|-------------|
| `amount` | cm | 0 | Max's Amount: the offset at z = 1 |
| `direction` | degrees | 0 | Max's Direction, as on `<bend>` |

```xml
<box size="40 200 40"><skew amount="30"/></box>   <!-- the top leans 30 cm towards +x -->
```

### `<array>`

Duplicates the mesh `count` times, applying a per-step translation and rotation to each copy. Useful for rows of books, shelf tiers, stair steps, or any repeating geometry. The array operates in local mesh space before the shape's own transform.

| Attribute     | Type  | Default | Description |
|---------------|-------|---------|-------------|
| `count`       | int   | 1       | Total copies (original + duplicates). Must be >= 1 |
| `translation` | vec3  | 0 0 0   | Offset per step |
| `rotation`    | vec3  | 0 0 0   | Euler rotation per step in degrees |

```xml
<!-- 8 books in a row, each 3 cm apart along X -->
<box size="2 30 20" material="fabric">
  <array count="8" translation="3 0 0"/>
</box>

<!-- Spiral staircase: 12 steps, each raised 20 cm in Y and rotated 15° around Y -->
<box size="80 5 30" material="wood">
  <array count="12" translation="0 20 0" rotation="0 15 0"/>
</box>
```

### `<extrude>`

On a 2D profile, creates a sealed solid of the specified depth centred on
local Z. Place it before `<bevel>`. On an existing 3D mesh, the legacy
modifier duplicates the mesh and bridges open boundary edges.

| Attribute | Type  | Default | Description |
|-----------|-------|---------|-------------|
| `amount`  | float | required on profiles; 10 on 3D meshes | Extrusion distance in cm |
| `axis`    | char  | z on profiles; y on 3D meshes | A 2D profile only accepts local Z; legacy mesh extrusion accepts x, y, or z |

### `<bevel>`

Rounds the front and back perimeter of an extruded 2D profile. It follows
`<extrude>` and precedes any mesh deformation modifiers. It does not bevel
arbitrary pre-existing 3D meshes.

| Attribute | Type | Default | Description |
|-----------|------|---------|-------------|
| `amount` | float | 0 | Rim radius in cm; must be less than half the extrusion depth |
| `bevelSegments` | int | 4 | Segments in the quarter-circle rim, clamped to 1–8 |

```xml
<box size="200 5 100">
  <extrude amount="20" axis="y"/>
</box>
```

### `<mirror>`

Max's Mirror: reflects the mesh across one or more planes, as a copy (welded to the original where they meet)
or in place.

| Attribute | Type | Default | Description |
|-----------|------|---------|-------------|
| `axis` | x, y, z, xy, yz, xz | x | The plane normals: `x` reflects across the YZ plane; two axes reflect across both |
| `offset` | cm | 0 | Moves the planes along their axes |
| `copy` | 0/1 | 1 | 1 adds the reflection (a symmetric object from one half); 0 replaces the mesh with it |
| `weld` | cm | 0.1 | Vertices this close after mirroring are joined |

```xml
<box size="100 200 50" pos="-50 0 0">
  <mirror axis="x" offset="50"/>
</box>
```

### `<noise>`

Max's Noise: moves each vertex by smooth 3D noise sampled at its position, for organic, uneven surfaces.
Seeded, so the result is the same on every load; a function of position, so the corners a box or prism
repeats for every face move together and the surface stays sealed.

| Attribute | Type | Default | Description |
|-----------|------|---------|-------------|
| `strength` | cm, or `x y z` | 1 | Max's Strength: the largest displacement along each axis |
| `scale` | cm | 100 | Max's Scale: the size of the bumps; smaller is rougher, below the vertex spacing every vertex moves on its own |
| `seed` | int | 1 | Max's Seed |
| `fractal` | 0/1 | 0 | Max's Fractal: add finer octaves |
| `roughness` | 0..1 | 0 | With fractal: each octave's strength relative to the last |
| `iterations` | 1..10 | 6 | With fractal: the number of octaves |

```xml
<sphere radius="50" rings="8" slices="12">
  <noise strength="8" scale="30" seed="42" fractal="1" roughness="0.5" iterations="3"/>
</sphere>
```

### `<shell>`

Max's Shell: turns a surface into a solid between an outer skin (pushed along the vertex-averaged normals)
and an inner one (pushed against them), joined by rims along the open edges. Gives an open sheet or a
container wall its thickness.

| Attribute | Type | Default | Description |
|-----------|------|---------|-------------|
| `outer` | cm | 5 | Max's Outer Amount |
| `inner` | cm | 0 | Max's Inner Amount |

```xml
<surface segments="12 6" x="u*200-100" y="20*sin(u*pi)" z="v*100" smooth="1">
  <shell outer="4"/>
</surface>
```

(`<shell amount>` inside a `<shape>` is a different step: it thickens a 2D line into an outline before
extrusion.)

## Prefabs

Prefabs are reusable object definitions stored in `prefabs/name.blk`. Each prefab file begins with an XML comment describing its default orientation (which way it "faces" at `rot="0 0 0"`). Prefabs are loaded lazily (on first reference) and cached for reuse.

Prefabs may contain point lights. Each instance creates its own transformed
light, allowing one fixture definition to keep its cord, shade, bulb, and light
source aligned under translation, rotation, and scale.

**Orientation convention:** every prefab that has a natural "front" (e.g. chair, sofa) must document which direction it faces at default rotation. Use the rotation convention above to place and orient prefabs.

Declare the orientation on the root as data as well: `<prefab up="z" front="-y">`.
`up` is `y` or `z` (the axis the prefab was authored with) and `front` is one
of `+x -x +y -y +z -z`. They do not change geometry; `scener --query` reports
them and each instance's world `front` vector, and `--check` rejects other
values. The leading comment is reported as the prefab's `description`.

### `<prefab>`

Instantiate a prefab. `pos`, `rot`, `scale`, `pivotOffset`, and `attach` apply
to the complete instance. Instance `color` is a selective tint as described
below. Prefab-wide `material`, `shininess`, `castShadow`, and `renderable`
inheritance are not currently implemented; define those on child shapes.

| Attribute | Type   | Default | Description |
|-----------|--------|---------|-------------|
| `source`  | string | (required) | Prefab file name, loads from `prefabs/<source>.blk` |
| `name`    | string | (none)     | Instance name for `attach` references — only needed when something attaches to this instance |
| `screenImage` | path | (none) | Override descendant `<screen image="...">` for this instance |

Prefab `scale` applies to its complete local transform, including named attach
points. An `<array>` child repeats the instance in its own local frame: each
step's `translation` runs along the instance's rotated, scaled axes, like the
`<array>` modifier on a shape. A `<shape>` declared inside a prefab is available
to its lathes and lofts in every view; shape ids are shared across the scene and
its prefabs, and the first definition of an id wins. A prefab-level `color` selectively replaces the diffuse color of
descendant shapes marked `tint="1"`; unmarked parts keep their own material or
color. Tinting does not replace material shininess. This lets one book prefab
produce different cover colors while its page block remains paper-colored:

```xml
<!-- prefabs/book.blk -->
<prefab>
  <box size="44 3 32" material="book_cover" tint="1"/>
  <box pos="0 6 0" size="39 6 28" material="paper"/>
</prefab>

<!-- scene -->
<prefab source="items/book" color="0.65 0.08 0.06"/>
<prefab source="items/book" pos="50 0 0" color="0.06 0.20 0.62"/>
```

Example: place 4 chairs around a dining table (table spans X=±80 cm, Z=-100 to -200 cm):

```xml
<prefab source="furniture/dining_table" name="dining_table" pos="0 0 -150"/>
<!-- chair faces +Z by default; rotY(180) = faces -Z (into table) -->
<prefab source="furniture/chair" pos="0 0 -75" rot="0 180 0"/>
<!-- chair at back: default +Z is already toward table -->
<prefab source="furniture/chair" pos="0 0 -225"/>
<!-- chair at left: rotY(90) maps +Z -> +X (toward table right) -->
<prefab source="furniture/chair" pos="-105 0 -150" rot="0 90 0"/>
<!-- chair at right: rotY(-90) maps +Z -> -X (toward table left) -->
<prefab source="furniture/chair" pos=" 105 0 -150" rot="0 -90 0"/>
```

### Attach points

Prefabs can declare named reference points using `<attach>` elements. These enable placing objects on surfaces without manual Y calculation.

**Defining attach points** — in the prefab file (`prefabs/dining_table.blk`):

```xml
<prefab>
  <attach name="center" pos="0 78 0"/>
  <attach name="edge_n" pos="0 78 -53"/>
  <attach name="edge_s" pos="0 78 53"/>
  <attach name="edge_e" pos="83 78 0"/>
  <attach name="edge_w" pos="-83 78 0"/>
  <box pos="0 75 0" size="160 6 100" material="wood"/>
  ...
</prefab>
```

Attach point positions are in the prefab's local coordinate space.

**Using attach points** — in any scene element via `attach="instanceName:slotName"`:

```xml
<prefab source="furniture/dining_table" name="dining_table" pos="0 0 -150"/>
<!-- Sphere placed on the table's center without calculating y=0.78 -->
<sphere attach="dining_table:center" radius="14" material="fabric"/>
```

When `attach` is present, the element's `pos`, `rot`, and `scale` are applied
**in the referenced instance's local frame** at the named attach point. The
element automatically inherits the instance's world-space rotation and scale.
This means objects placed with `attach` on a rotated surface remain correctly
flat on that surface without any manual rotation calculation:

```xml
<prefab source="furniture/workbench" name="main_bench" pos="-445 0 -450" rot="0 90 0"/>

<!-- Children automatically inherit the bench's rotated frame -->
<group attach="main_bench:top_surface">
  <prefab source="items/repair_book" pos="23 0 0"/> <!-- X spreads along bench length -->
</group>
```

Without `attach`, or for elements that need the old world-space behavior, omit
the attribute and place the element directly.

Prefab file `prefabs/chair.blk`:

```xml
<!-- chair: backrest at z=-0.2, front faces +Z. rotY(+90)->+X, rotY(-90)->-X -->
<prefab>
  <attach name="seat" pos="0 47.5 0"/>
  <box pos="0 45 0" size="45 5 45" material="wood"/>
  <box pos="0 75 -20" size="45 55 5" material="wood"/>
  <prism pos="-18 22 -18" radius="2.5" height="45" sides="4" material="wood"/>
  <prism pos=" 18 22 -18" radius="2.5" height="45" sides="4" material="wood"/>
  <prism pos="-18 22  18" radius="2.5" height="45" sides="4" material="wood"/>
  <prism pos=" 18 22  18" radius="2.5" height="45" sides="4" material="wood"/>
</prefab>
```

## Complete example

```xml
<scene ambient="0.1 0.1 0.12" background="0.05 0.05 0.07">
  <camera name="Front" comment="Frontal view from outside the scene" pos="0 300 800" look="0 150 0" fov="55"/>
  <camera name="Back"  comment="Rear view from behind" pos="0 300 -800" look="0 150 0" fov="55"/>

  <material id="brass" color="0.8 0.7 0.2" shininess="40"/>
  <material id="steel" color="0.6 0.6 0.65" shininess="80"/>

  <light pos="200 400 200" color="1.0 0.9 0.8" intensity="1.2" castShadows="1"/>
  <light pos="-300 200 0" color="0.8 0.8 1.0" intensity="0.6" castShadows="0"/>

  <!-- twisted brass column -->
  <box pos="-200 150 0" size="50 300 50" material="brass">
    <twist angle="45"/>
  </box>

  <!-- tapered steel pedestal -->
  <cylinder pos="0 100 0" radius="60" height="200" material="steel">
    <taper amount="0.4"/>
  </cylinder>

  <!-- group with nested transforms -->
  <group pos="200 300 0" rot="0 30 0">
    <sphere radius="50" color="0.9 0.3 0.3"/>
    <box pos="0 -80 0" size="30 30 30" color="0.3 0.3 0.9"/>
  </group>
</scene>
```

## Overlay lines and dummies

Overlay lines are rendered in a final pass with depth testing disabled, so they
appear on top of all geometry. Use them for annotation: character pose
reference, light indicators, and camera frustum visualisation.

### `<line>`

A single line segment. Inherits parent `<group>` transforms.

| Attribute | Type | Default | Description |
|-----------|------|---------|-------------|
| `start`   | vec3 | 0 0 0   | Start point in local space |
| `end`     | vec3 | 0 1 0   | End point in local space |
| `color`   | vec3 | 0.85 0.15 0.15 | Line colour |
| `camera`  | string | (all) | Optional camera name; render this annotation only while that camera is active |

```xml
<line start="0 0 0" end="0 2 0" color="1 0 0"/>
```

### `<dummy>`

Generates annotation geometry for characters, lights, or cameras. Each type
produces a fixed set of overlay lines. Inherits parent `<group>` and `attach`
transforms.

| Attribute | Type   | Default            | Description |
|-----------|--------|--------------------|-------------|
| `type`    | string | "character"        | `"character"`, `"lamp"`, or `"camera"` |
| `color`   | vec3   | 0.85 0.15 0.15     | Line colour |
| `camera`  | string | (all)               | Optional camera name; render this dummy only while that camera is active |

**`type="character"`** — a vertical spine from baseline to top, plus four
horizontal landmark circles at top, neck, pelvis, and feet:

| Attribute | Type  | Default | Description |
|-----------|-------|---------|-------------|
| `height`  | float | 50      | Character height from baseline to head, in cm |
| `ref`     | string | (none) | Optional top-level `<chardef>` name; when omitted, inline proportions are used |
| `radius`  | float | 10% of height | Landmark-circle radius for an inline character definition |
| `pose`    | string | stand | `stand`, `walk`, `look`, `reach`, `inspect`, `crouch`, `work`, or `climb` |
| `target`  | vec3 | (none) | World-space action target used to aim gaze or hand gestures |

Character dummies face local `+Z`, inherit their complete transform, and gain
simple limb lines appropriate to `pose`. Use `rot` to orient the body and
`target` to make the action legible. Define a shared character once when many
shots use the same proportions:

```xml
<chardef name="Pip" height="30" radius="3.4"
         top="1" neck="0.72" pelvis="0.34" feet="0"/>
<dummy type="character" ref="Pip" camera="OilCanDiscovery"
       pos="258 0 -862" rot="0 153 0" pose="crouch"
       target="306 8 -912" color="0.16 0.72 0.95"/>
```

Camera binding is important in a one-scene/many-camera project. Without it,
every alternate pose is visible in every camera and one actor appears as a
crowd of duplicates.

**`type="lamp"`** — three orthogonal circles (XY, XZ, YZ planes) forming a
wireframe sphere cage around the light:

| Attribute | Type  | Default | Description |
|-----------|-------|---------|-------------|
| `radius`  | float | 15      | Cage radius in cm |

**`type="camera"`** — a pyramid from camera position toward the view
 target, with a rectangular base at distance 100 cm:

| Attribute | Type  | Default | Description |
|-----------|-------|---------|-------------|
| `look`    | vec3  | 0 0 -1  | Look-at target |
| `fov`     | float | 60      | Vertical field of view in degrees |

Lamp and camera dummies are **auto-generated** for every point light and
camera in the scene — no manual XML needed. Place `<dummy type="character">`
manually at each pose reference location:

```xml
<dummy type="character" pos="-100 0 -550" height="50" color="0.85 0.15 0.15"/>
<dummy type="character" attach="tool_bench:top_surface" pos="2 0 2" height="90"/>
```
