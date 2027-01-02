# Scener

Current Orion build, batch rendering and deployment instructions are in
[CLI.md](CLI.md).

The [Scener website](https://corepunch.github.io/orion-ui/scener/) (source in
`docs/scener/`) shows renders, the agent workflow and a timed comparison with
Blender on the [showcase scenes](scenes/showcase/README.md).

Scener is a scene and animation editor evolving toward a **studio for 3D
infographics**: editable 3D subjects, character motion, explanatory graphics,
and reproducible still/video output. [Reels](docs/reels.md) are programmable
XML motion graphics that Scener renders natively, 3D layers and graphics alike,
straight to MP4; see the [infographic studio guide](docs/infographic-studio.md)
for the direction and the IK/FK example.

Its modular OpenGL renderer uses real-time **stencil shadow volumes**.
Shadows are a first-class composition tool: position lights and
casters to create long silhouettes, pools of light, strong contrast, and
dramatic architectural shots. Scenes are described in XML and built from
walls, furniture, primitives, reusable prefabs, and articulated characters.

Scener is an Orion application. Its renderer is implemented by small C modules
with shared declarations in **`simplegl.h`**. Scene parsing has no external XML
or shader-file dependency; windowing, input, image output, and UI are provided
by Orion and its platform layer.

## Workflow

For an animated explanation, author the scene and motion, then a `.reel` that
places the scene as a layer and adds type, callouts anchored to joints, trails
and measured readouts as expressions of time. `scener --reel` checks the
motion and renders the poster and MP4 in one process. The
[IK vs FK reel](scenes/infographics/README.md) demonstrates this with an
Ecstatica II character, real two-bone IK, projected joint chains, a hand
trail, and measured displacement.

Scene rendering also supports the illustration workflow below.

The illustration workflow is AI prompt → 3D scene → native render → AI overpaint.

First, generate a 3D scene with AI via a prompt. Use SimpleGL to render it
from multiple cameras — the same lighting, shadows, and spatial relationships
stay consistent across every angle. Then feed those renders back to AI as
image-to-image references to draw over into final art. The 3D scene acts as a
**multi-view anchor** that keeps compositions, silhouettes, occlusions, and
lighting coherent when an illustration needs multiple shots of the same
location.

The [cinematic overpaint section](#from-scene-layout-to-cinematic-overpaint)
below walks through a concrete example using the Workshop scene.

## Build & run

```sh
make scener
./build/bin/scener apps/scener/scenes/sample_room.blks
```

Run these commands from the Orion repository root. Scener uses Orion's native
platform backend and OpenGL renderer on macOS, Linux, and Windows.

For XML authoring, start with the canonical
[`scene-format.md`](skills/populate-simplegl-scenes/references/scene-format.md)
reference. It documents `.blks` scenes, `.blk` prefabs, every supported tag
and attribute, defaults, units, transforms, materials, lights, cameras,
primitives, groups, cutters, modifiers, attachments, validation, and rendering.

For ellipsoid characters and camera-specific poses, use the
[character authoring guide](docs/character-authoring.md) and
[character population skill](skills/populate-scener-characters/SKILL.md).
The [animation workflow](mocap/README.md) covers finding clips, applying them
to a rig, directing two actors, adding expressions and checking a render.
The [pose study](docs/character-pose-study.md) contains a working prefab,
three reproducible poses, and an assessment of animation and IK gaps.

Install Scener together with every Orion application, GEM, runtime library,
asset, example, and offline documentation file with:

```sh
make install
```

`PREFIX` defaults to `/opt/orion`; add `/opt/orion/bin` to `PATH` after
installation. Package recipes can override the prefix and stage without
modifying the host, for example
`make install PREFIX=/usr DESTDIR="$PWD/package-root"`. A dependent project
should treat Scener as an external tool:

```make
SCENER ?= scener

.PHONY: check-scener render-scenes
check-scener:
  @command -v "$(SCENER)" >/dev/null || { \
    echo "scener is required"; exit 1; \
  }

render-scenes: check-scener
	$(SCENER) --render scenes/main.blks --camera Main --output-dir build/render
```

This keeps Orion and its platform implementation private to the installed
suite; downstream projects do not need either repository as a submodule. A
Homebrew formula can call the same target with `PREFIX=#{prefix}`.

**Viewport controls** — Press `F` to frame the selection or the whole scene
when nothing is selected. Drag the middle mouse button to orbit that point.
Hold `Shift` while dragging to pan or `Ctrl` to zoom. The wheel also zooms.
Without a middle button, use `Alt` + left drag with the same modifiers.

Hold the right mouse button to look around and fly with `W A S D`,
`Q` / `E` for down / up, and `Shift` for faster movement. Right-click
cancels object creation first. Open **View → Viewport Navigation** to change bindings.
On the **Mouse** tab, click an action, then drag with the middle button,
right button, or Alt + left button. Hold Shift or Ctrl when starting the drag
to include them. Release to assign, or press Esc to cancel. If another action
owns the gesture, the two bindings swap. **Add Gesture** gives the selected
action another binding, taking it from its previous owner if needed.
**Remove Gesture** clears just the selected binding.

On the **Keyboard** tab, click a row or select it and press Enter. Press the
new shortcut, or press Esc to cancel. If another action uses that shortcut,
try a different combination. Ctrl shortcuts use Command on macOS.
Fly movement keys are separate from editor shortcuts. **Reset Defaults**
restores both mouse and keyboard bindings. Closing the panel saves changes.

Rendering diagnostics are selected from
the View menu. Shadow-volume and stencil diagnostics are rendered as red
overlays; they are not the normal camera view.

## Reusable prefab variation

Prefab instances support complete `pos`, `rot`, `scale`, and `pivotOffset`
transforms. Their named attach points follow the same transform. A prefab may
mark selected child shapes with `tint="1"`; `color` on an instance then
replaces only those shapes' diffuse color while preserving their material
shininess and leaving unmarked parts unchanged.

```xml
<!-- The book prefab marks covers tintable, but not its paper page block. -->
<prefab source="items/book" color="0.58 0.08 0.06"/>
<prefab source="items/book" pos="0.5 0 0" color="0.08 0.22 0.56"/>
```

Scener supports camera-specific transforms and poses, layered character clips,
procedural gaits, BVH and Mixamo FBX retargeting, FK posing, and two-bone IK. General object
animation tracks, named multi-color material slots, a dedicated per-camera
visibility/state system, general object/layer inspection, orthographic and
aspect-safe story cameras, general material texture mapping beyond screens,
and area lights or soft shadows remain future work. Prefab-wide
`material`, `shininess`, `castShadow`, and `renderable` inheritance are also
not implemented; child shapes continue to own those properties.

Reusable phone and tablet promo models, image-backed screens, and camera scenes
are documented in [device-promo.md](docs/device-promo.md). Their bodies use
2D profiles with child `<fillet>`, `<extrude>` and `<bevel>` modifiers;
the same pipeline supports `<rect>`, `<circle>`, `<ellipse>`, and `<star>`.

## Rendering modes

### Agent and batch rendering

Use `--render` after modifying a `.blks` scene or any referenced `.blk`
prefab. Scener creates an OpenGL context without displaying application UI,
loads the scene, and writes one clean render per camera without editor overlays:

```sh
./build/bin/scener --render apps/scener/scenes/sample_room.blks
```

The required argument is a `.blks` scene or `.blk` prefab. A prefab opened
directly uses Scener's default preview camera and lights. Resolution defaults
to `1280x800`, JPEG is the default format, all scene cameras are rendered by
default, and output defaults to the current directory. Camera names
become filenames such as `Main.jpg`. Inspect scene cameras or override
each optional value:

```sh
./build/bin/scener --list-cameras apps/scener/scenes/sample_room.blks
./build/bin/scener --render apps/scener/scenes/sample_room.blks \
  --size 1600x900 --camera Main --format jpg --output-dir build/room-renders
```

Use `--format png` or `--format jpg`; the selected extension is added to every
camera filename automatically.

Inspect the complete command syntax or installed version without creating a
window or OpenGL context:

```sh
./build/bin/scener --help
./build/bin/scener --version
```

The process exits nonzero when the scene, camera, output directory, graphics
context, or image write fails, so it can be used directly as an automated
re-render step.

Normal rendering uses filled materials, every scene light, and each light's
`castShadows` setting to produce the full lit stencil-shadow result. This is
the default for both interactive and batch camera views:

```sh
./build/bin/scener --render apps/scener/scenes/sample_room.blks
```

Choose **View → Toggle Ambient Occlusion** or render with `--ssao` to add
contact shading from ambient light. SSAO is off by default. See the
[SSAO options and comparison commands](CLI.md#screen-space-ambient-occlusion).

Render with the same filled materials and lighting but disable stencil
shadows. This is useful for determining whether a visual artifact comes from
scene geometry or a shadow volume:

```sh
./build/bin/scener --render apps/scener/scenes/sample_room.blks -no-shadows
```

Render scene geometry as unlit white wireframes:

```sh
./build/bin/scener --render apps/scener/scenes/sample_room.blks -wireframe
```

The same batch interface makes direct mode comparisons reproducible:

```sh
./build/bin/scener --render apps/scener/scenes/sample_room.blks --camera Main --output-dir render/shaded
./build/bin/scener --render apps/scener/scenes/sample_room.blks --camera Main -no-shadows --output-dir render/unshadowed
./build/bin/scener --render apps/scener/scenes/sample_room.blks --camera Main -wireframe --output-dir render/wireframe
```

Interpret these outputs as follows:

- `render/shaded/Main.jpg` is the expected production camera view: filled,
  material-colored, lit, and shadowed.
- `render/unshadowed/Main.jpg` is still filled and lit, but receives no stencil
  shadows.
- `render/wireframe/Main.jpg` shows unlit white scene geometry. For the
  upstream red shadow-volume diagnostic, use `-d 2`.
- Dense black triangular streaks in a default render are not wireframe mode.
  On a supported GPU they can indicate an invalid or open shadow-casting mesh.
  The known-bad Apple Software Renderer is rejected for shadow exports.
  Compare against `-no-shadows`, then repair the
  caster topology or set `castShadow="0"` only when the object intentionally
  must not cast a shadow.

## From scene layout to cinematic overpaint

[`scenes/books/wondertown/workshop.blks`](scenes/books/wondertown/workshop.blks)
is a fully dressed toymaker's workshop assembled from reusable prefabs and
simple primitives. A monumental desk with carved legs dominates the back wall;
a stocked commode and ornate cuckoo clock hang beside a moonlit window. On the
opposite side, a workbench bristles with tools, books, jars, and curios, while
a wooden ladder climbs to a loft stacked with crates. Sawdust scatters the
floorboards. A single blue lamp and a cold moonbeam through the door flap
provide dramatic low-key lighting that pushes long shadows across every
surface.

The archived overhead wireframe documents the workshop layout. The scene itself remains editable.

Eleven named cameras follow Pip — a thumb-scale toymaker figure — through every
story beat: entering through the moonlit door, discovering clues on the
commode, crouching under the desk toward a copper oil can, climbing the
workbench leg, and traversing the ladder into the loft. Each camera reuses the
same geometry, materials, and lights, so spatial relationships lock regardless
of framing.

The archived comparison uses the untouched SimpleGL output as an image-to-image
guide for an AI overpaint. Material detail and atmosphere are added, but the
camera, silhouettes, object placement, occlusion, lighting direction, and
major cast-shadow shapes are constrained by the source render.

`LadderTraversal` shows Pip working the rusty winch from the ladder in a wide vertical composition. The original render and its overpaint are retained in the external Scener review archive.

Reproduce any camera in the scene with:

```sh
./build/bin/scener --render apps/scener/scenes/books/wondertown/workshop.blks \
  --camera LadderTraversal --format png --output-dir /tmp/workshop-review
```

## Why these choices

- **Core-profile GL with explicit vertex buffers.** Meshes, overlays, gizmos,
  and homogeneous stencil-shadow volumes use dedicated VAOs/VBOs and GLSL
  programs, so the renderer does not depend on compatibility-only immediate
  mode calls.
- **Own tiny XML parser**, not tinyxml/libxml. Pulling in libxml2 means
  linking a large C library (and its dependency chain) for a schema that's
  really just `<tag attr="val">`. tinyxml2 is closer to reasonable, but it's
  C++ and still an extra file/dependency to vendor. The recursive-descent C
  parser covers the schema below without another runtime dependency. If your
  scenes get much more complex you'd
  want to swap in a real parser — the loader code is isolated in
  `xml_parse()`/`load_scene()` so that's a contained change.
- **Wall profiles share one cutout path.** Wall sections and trims subtract the
  same door/window/negative profiles before extrusion. This preserves matching
  apertures across colors and projecting trim bands, including curved, stacked
  and overlapping openings. It remains wall-specific geometry, not arbitrary CSG.
- **Scene evaluation owns shadow rebuilding.** `scene_set_time()` rebuilds animated
  character geometry and marks the cached shadow volumes stale, so batch animation
  retains the same lighting and shadow behavior as still renders. Unchanged scenes
  reuse their volumes, which the renderer builds the first time a view needs them.

## Renderer design: Doom 3

The renderer is modelled on Doom 3 BFG: unified per-light lighting with stencil shadow volumes, and the
same engineering around it. Geometry is stored once and placed by matrices; the GPU holds it in a few large
buffers; each frame runs a front end (cull, sort, build, upload) and then a back end that only draws; lights
are culled by the screen rectangle of their bounds and shadows by the box they can reach.
[ARCHITECTURE.md](ARCHITECTURE.md#the-renderer-follows-doom-3) maps every part to the Doom 3 source and
lists what was deliberately not taken.

What this buys on the Christmas Market scene (5936 objects, 38 lights, 36 of them shadow-casting lamps): the
frame went from not finishing to about half a second, and peak memory from 4.5 GB to about 310 MB, of which
about 120 MB is the empty application.

## Shadow algorithm

Stencil shadow volumes, one light per pass:

1. **Depth-filling pass** – everything at `ambient * color` (plus the sky mirrored in glossy surfaces), with
   depth writes on.
2. For each shadow-casting light, inside the light's scissor rectangle:
   a. **Stencil pass** – the volumes of the casters whose shadow can reach the lit part of the screen, color and
      depth writes off. A caster the camera cannot be inside is drawn **z-pass**, silhouette sides only; the
      others **z-fail** (Carmack's Reverse) with light and dark caps, which stays correct when the camera is in
      the shadow. Extruded vertices are homogeneous directions (`w=0`) and depth clamp prevents clipping; if
      depth clamp is unavailable, stencil shadows are disabled and the lights render without shadows.
   b. **Lit pass** – the lit objects, diffuse plus specular, additively blended, only where stencil is `0`.
3. Lights that cast no shadows get the lit pass without the stencil test.

A point light with falloff has a `range` where it stops lighting and shadowing; by default it is where the
light's contribution has fallen to 5% (`LIGHT_CUTOFF`), so strong lights reach farther than weak ones.

`make zpass`, `make run-zpass` and `make test-zpass` build the older all-z-pass variant (`USE_ZPASS`) as
separate `*-zpass` binaries.

Silhouette detection needs a *flat* face normal per triangle (`Mesh.triN`) — kept separate from the shading
normal (`Vertex.nrm`) so the shadow math never cares how a mesh happens to be shaded.

## XML scene authoring

Scene construction, placement conventions, prefab rules, the complete XML
schema, and required CLI validation live in the canonical
[`scene-format.md`](skills/populate-simplegl-scenes/references/scene-format.md)
reference. Agents creating or changing scene and prefab XML must also follow
the [`populate-simplegl-scenes`](skills/populate-simplegl-scenes/SKILL.md)
workflow.

## Known limitations

- Multiple shadow-casting lights work, but each adds shadow-volume geometry
  and rendering passes. Animated scene evaluation also rebuilds those volumes.
- Non-uniform scale (`scale="1 1 3"` on a rotated object) will slightly
  distort shading normals — normals use the rotation part of the transform
  only, not a full inverse-transpose. Fine for boxes/furniture; would matter
  for a heavily stretched sphere.
- Image textures are supported on `<screen>` surfaces; general material
  texture mapping is not implemented.
- Wall cutters must be parallel to the wall; oblique and arbitrary mesh CSG are unsupported.
- Reels render from the CLI; the editor does not preview them yet. See the
  [reel limits](docs/reels.md#limits).

## Procedural windows

Use `<window preset="round-arch|cottage|gothic">` for a fixed window whose
outer profile also cuts matching walls. Frame, pane and optional sill share one
source element; `style="storybook"` supplies a thicker frame default.
The Create menu includes all three presets. See the [window format reference](skills/populate-simplegl-scenes/references/scene-format.md#window)
and [three-window review scene](tests/procedural_windows.blks).

## Procedural walls and floors

`<wall>` supports `lowerHeight`, separate `lowerMaterial`/`upperMaterial` or
`lowerColor`/`upperColor`, and optional `bottomTrimHeight`, `middleTrimHeight`,
`topTrimHeight`. Set `trimMaterial`, `trimDepth` and `trimSide` once, with optional
per-trim overrides. Door and window openings cut all sections and trims together.

`<floor style="boards|squares|hexes|stones">` (choose one style) fills its footprint
with clipped edge pieces over a backing slab. Set `tileWidth`, `tileLength`,
`gap`, `colorVariation` and `seed`; the top remains at local Y=0. The workshop now
uses these elements for its two-tone walls, rails and staggered board floor.

See the [wall/floor schema](skills/populate-simplegl-scenes/references/scene-format.md#wall)
and [surface review scene](tests/procedural_surfaces.blks) for parameters and examples.
