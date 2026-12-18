# Building, posing and animating characters in Scener

Scener draws stylized characters from ellipsoids, in the spirit of Ecstatica:
soft overlapping volumes and silhouettes that read at a glance. A character is
a rig in the style of 3ds Max CAT: hubs joined by spines, limbs ending in a
palm or ankle, digits and tails. Every part is a bone: a joint plus its body
volume, placed by constraints rather than coordinates. You say which way a part
points, how long and thick it is, and where on its parent it grows from. Scener
derives every joint position, joins the volumes, mirrors limbs and puts the feet
on the ground. You never type an xyz coordinate or rotate an ellipsoid by hand.

For characters like Kit and Otto, [start with an Ecstatica I or II actor](#build-on-an-ecstatica-i-or-ii-actor).
There is no generic human starter body. The human demos use the
[Ecstatica II slender villager](../characters/villager-slim/README.md):
[biped study](../scenes/biped_study.blks) and [walk](../scenes/biped_walk.blks).
The [quadruped preset](../prefabs/characters/presets/quadruped.blk) is separate.
The old `characters/presets/biped` path resolves to the same slender actor
for compatibility. The canonical attribute tables are
in [scene-format.md](../skills/populate-simplegl-scenes/references/scene-format.md#cat-rig-parts).
Plain `<bone>` skeletons ([mira.blk](../prefabs/characters/mira.blk)) and the
older hand-placed group rig ([ellipsoid_actor.blk](../prefabs/characters/ellipsoid_actor.blk))
still work; see [Legacy group rigs](#legacy-group-rigs).

For a source-dimensioned Ecstatica example with independently bending abdomen and
ribcage volumes, see [the articulated biped study](ecstatica-biped.md), its
[scene](../scenes/ecstatica_biped_study.blks) and [prefab](../prefabs/characters/ecstatica_biped.blk).

## Build on an Ecstatica I or II actor

For production humans, match the subject's build to a calibrated Ecstatica II
actor first. Compare the candidates at the same height and in a neutral pose:
prioritize the shoulder slope, ribcage-to-waist silhouette and limb lengths
over hair and costume. The old synthetic rig survives only in test fixtures, not as a human art base. Keep the matched neutral view beside the variant while you work.
The [Byte Rivals comparison](../scenes/infographics/rivals_reference.blks)
shows how to compare shoulders, waist profiles and feet under the same camera.
The [production notes](../scenes/infographics/rivals.md) give the exact part
IDs, dimensions and render commands for Kit and Otto.

### 1. Pick a base and establish the silhouette

Browse the [two import libraries](../imports/README.md). These examples work
from a checkout without the full local disc imports.

| Starting point | Original volumes on CAT controls | Motion reference |
| --- | --- | --- |
| Ecstatica I protagonist | [Standing study](../imports/examples/ecstatica1/scenes/controlled.blks) | [Walk](../imports/examples/ecstatica1/scenes/animations/0024-walk-7-start.blks) |
| Ecstatica II Joe | [Standing study](../imports/examples/ecstatica2/scenes/controlled.blks) | [Run](../imports/examples/ecstatica2/scenes/animations/0008-stherorun.blks) |

Use the actor's `prefabs/controlled.blk` for the calibrated body and joints.
`source.blk` shows the raw definition pose, which can have raised arms.
`cat.blk` is the older neutral adaptation. For an actor without a complete
biped chain, use its preview as a visual reference.

From the repository root, render the untouched front, side and three-quarter views.

```sh
for game in ecstatica1 ecstatica2; do
  scene="apps/scener/imports/examples/$game/scenes/controlled.blks"
  scener --list-joints "$scene" --camera Front
  scener --render "$scene" --size 960x720 --format png --output-dir "build/characters/$game"
done
```

### 2. Make an editable variant

Keep the import intact. Start the new actor in its own folder with the
calibrated prefab and study scene, preserving their relative paths. For the
five [Ecstatica II recipe bases](../characters/README.md), the builder creates
the working rig, recipe, standing study, bend, reach and walk in one step.
Use a fresh output directory for each build.

```sh
python3 tools/characters/build_character.py \
  apps/scener/characters/recipes/villager-belly.json \
  --output build/characters/villager-base
```

Render the default recipe first. Compare standing height, shoulder and hip
spacing, belt angle, knee height and foot contact. For a whole-body change,
edit the [recipe controls](volume-characters.md#recipe-controls) and regenerate.
For a local change, keep the other joints and volumes fixed. Record the source
actor, part IDs, scale and changes beside the new prefab.

When adapting a region to a different rig, use the calibrated part centres,
rotations and half-axes. Align matching joints before resizing. For the
pelvis, measure each centre from the midpoint of the two thigh pivots.
Scale that displacement and the radii together, then express the centre in
the target parent joint's frame. Keep the two seat volumes on the pelvis
and the belly on the spine. Preserve the generated bind transforms in the
source. Attach new costume and face details with `on`, `at` and `sink`.

If only the head looks too large, keep the body and camera fixed. Scale the
complete head assembly about the existing neck joint, including the anchors
and pieces for eyes, ears, jaw, hair and glasses. Review front and profile,
then verify the silhouette in the actual shot at the original camera framing.
Jobs and Gates in [the Boston set](../scenes/infographics/jobs-gates/sets/README.md)
use source-derived bodies with a 10% head-only reduction.

### 3. Adapt the silhouette, then apply flat colour

| View | What to check |
| --- | --- |
| Front | Mark the upper-arm pivots. Follow the slope from the neck across the trapezius into the sleeve. Check the hip spacing separately from thigh width and taper. |
| Side with arms raised | Check belly projection, the curve of the back and the lower edge of the belt. A second trouser volume below the band can form a shelf. |
| Rear and three-quarter | Check how the paired seat volumes meet the thighs, then lower the arms and check that sleeve overlaps cover bent elbows. |
| Portrait | Turn the head both ways. Check that the rim hides the inner ear in front and rear views. Check the fit of glasses at the nose and ears in profile. |
| Feet | Check heel and toe contact in profile and on a passing step. Kit and Otto use three overlapping ellipsoids in one colour per foot. |

Give each character its own material IDs and use `unlit="1"` on visible
volumes for the infographic treatment. Check the flat silhouette at video
size. Keep the reference palette and shading in the comparison scene.

Kit and Otto use a small sleeve-coloured sphere on the rear surface of
each upper arm. Place it with `on="180 0"` just past the tip at `at="1.02"`.
Tune `sink` with the arm hanging, then flex the elbow past 90 degrees and
check the outside contour. The forearm pivot stays fixed.

[Kit and Otto](../scenes/infographics/rivals.md#faces) use overlapping
forehead and cheek spheres. Both stay fixed to the head along with the
sloping nose bridge (38), nostrils (51) and tip (52). The cheeks form the chin.
The [shared face library](../prefabs/characters/rivals/face.xml) gives each ear
an oval torus rim, a recessed centre and a closed back. Use its
`<round-glasses frame="analyst_ink"/>` with the wearer's frame material
inside the head hub. Check the eyes, brow clearance and temples in motion.

#### Recessed mouth

For Byte Rivals, include [face.xml](../prefabs/characters/rivals/face.xml)
at the prefab root. Place the cheek sphere inside the head hub using the
character’s skin palette. Kit uses these dimensions in centimetres.

```xml
<lower-face pos="0 -2.25 9.6" palette="kit" radius="11.6" drop="3.7"/>
```

The cheek sphere forms the entire lower face. Set `drop` to the distance
below its centre. Rotate the mouth around that centre so its front follows
the curve. Sink a single black ellipsoid 3.85 cm into the skin along the
surface normal. Only 0.15 cm of its 4 cm depth radius remains visible at
the centre. Omit separate chin, lip, shadow and teeth shapes.

[Speech keys](../scenes/infographics/film/acting/faces.py) scale the mouth
along X and Z and rotate it down by up to 2.5° about X. Keep depth scale
at 1. Check the resting and open profiles for a smooth cheek outline.

#### Five-part mouth

[Joe’s Ecstatica II hierarchy](../imports/examples/ecstatica2/prefabs/source.blk)
is a reference for articulated faces. His lips frame the dark interior
as the jaw opens.

![Joe’s head, the mouth assembly in place and the five parts separated vertically](images/joe-mouth.png)

The Scener render uses [Joe’s calibrated volumes](../characters/joe/prefabs/source-reference.blk).
The middle view hides the rest of the head. The right view separates the parts
in the order below. The half-axes come from the [decoded actor](../../../tools/characters/references/joe.json)
in local source units.

| Part | Joe ID | Parent | Half-axes | Role |
|---|---:|---|---|---|
| Upper lip | 54 | Head | 24, 18, 28 | Shapes the upper edge and carries the interior and teeth |
| Teeth | 53 | Upper lip | 10, 2, 5 | Thin ivory strip tucked behind the upper lip |
| Mouth interior | 44 | Upper lip | 13, 3, 15 | Dark ellipsoid visible through the opening |
| Lower lip | 55 | Jaw | 18, 6, 17 | Follows the jaw through its entire arc |
| Jaw | 39 | Head | 28, 26, 37 | Pivots independently of the cheeks and nose |

### 4. Check the motion

Use the imported clips to study pose order and weight shifts. The conversion
normalizes timing. Author the new stride, speed and gesture timing on the
working rig. Review the first moving frame, a heel strike, the passing pose,
the final plant and a bent-arm gesture. Overlap neighbouring layers by
0.5–1 second. Byte Rivals uses 0.75 seconds.

```sh
study=apps/scener/scenes/infographics
scener --check "$study/rivals_study.blks" --strict --all-cameras
scener --reel "$study/rivals.reel" --check
```

For a new cast, update the reel's actor names and reach limits to match
the measured rig. Recheck foot drift, vertical travel and hand clearance
after any change to proportions.

## Import Ecstatica characters and toggle costume features

See [the ISO importer](../../../tools/ecstatica/IMPORT.md) for direct Ecstatica I/II conversion, source records, experimental animation previews and CAT adaptations. Character `<option>` defaults can be overridden per instance. Use `if-feature` / `unless-feature` on decorative volumes; joints remain present for IK and animation. Use the selected source actor's costume options.

For preserved Ecstatica volumes under CAT controls and source-based proportion studies, use [the volume-character workflow](volume-characters.md) and [recipe library](../characters/README.md).

## Start from the matched actor

Choose the closest calibrated actor for the subject, then create a separate
variant using its recipe or calibrated prefab. Do not overwrite the source
or use the demo villager for everyone.

A character file carries everything that belongs to the character: its
skeleton and volumes, its `<material>` definitions, facial features, costume
parts, a pose library and clips. A scene restyles a character by defining a
material with the same id; scene materials, poses and clips win over the
character's own.

## Body frame and directions

- The prefab's body frame is Z up, facing local −Y, with the character's left
  at +X. Rotate the instance around Z to face it anywhere in the scene.
- Directions are `"azimuth elevation"` in degrees. Azimuth 0 is forward, 90 the
  character's left, −90 its right, 180 backward. Elevation 90 is up, −90 down.
  `aim="0 -90"` is a leg pointing straight down; `aim="180 35"` is a tail
  rising backward.
- Lengths and radii are centimetres. Every joint frame starts aligned with the
  body, so pose rotations and re-aims always read in body terms.

## CAT rig parts

| CAT part | Element | Notes |
|---|---|---|
| Pelvis, ribcage, head | `<hub>` | The root hub is the pelvis; it grounds the whole rig |
| Spine, neck | `<spine links="N">` | N links named `spine`, `spine_2` …; the next hub chains from its tip |
| Tail, ears on a chain | `<tail links="N">` | Curve with `aimEnd`, point with `taper` |
| Arm or leg | `<limb type="arm">`, `<limb type="leg">` | A zero-length container on its hub, placed with `at` and `from` |
| Collarbone | `<collarbone>` | Optional first bone of an arm |
| Limb bones | `<bone>` | Upper and lower bones, chained tip to tip |
| Hand, foot | `<palm>`, `<ankle>` | Ends the limb; an ankle reports ground clearance |
| Fingers, toes | `<digit links="N">` | Branch off a palm or ankle with `at` and `from` |

Every part takes the same placement and girth attributes as a
[`<bone>`](../skills/populate-simplegl-scenes/references/scene-format.md#bone).
`links` is `segments` under its CAT name. A limb's role drives IK and walking:
legs step, arms swing, and `<ik limb="…">` finds the limb's bones by itself.

The biped preset follows CAT's Base Human rig part for part. The reference is
CAT's own mocap mapping for that preset, as shipped with Mixamo's AutoCAT script
(`Mixamo_AutoCAT_MappingPreset.cam`):

| Human | Select a calibrated Ecstatica II actor by build |
|---|---|
| Pelvis (`SceneRootNode.Hub`) | `<hub name="pelvis">` |
| Spine1–3 (`Hub.Spine[0].SpineLink[0..2]`) | `<spine name="spine" links="3">`: `spine`, `spine_2`, `spine_3` |
| Ribcage (`Spine[0].Hub`) | `<hub name="ribcage">` |
| Neck (`Ribcage.Spine[0].SpineLink[0]`) | `<spine name="neck">` |
| Head, HeadBone001 (`….Hub`, `ArbBone[0]`) | `<hub name="head">`, extra `<bone name="hair">` |
| LCollarbone, LUpperarm, LForearm, LPalm (`Ribcage.Limb[0]`) | `left_collarbone`, `left_upperarm`, `left_forearm`, `left_palm` |
| LFinger1x–5x (`Palm.Digit[0..4]`, three knuckles) | `left_thumb`, `left_index`, `left_middle`, `left_ring`, `left_pinky`, `links="3"` |
| LThigh, LCalf, LFoot (`Pelvis.Limb[0]`, the foot is the Palm) | `left_thigh`, `left_calf`, `<ankle name="left_foot">` |
| LToe1x (`Palm.Digit[0]`, two knuckles) | `<digit name="left_toe" links="2">` |
| Platform (the leg's IK target) | `<ik limb="left_leg"/>`: the ankle's rest point plus `offset` |
| Limb[1] (the second limb of a hub is the right) | the `mirror="1"` partner, `right_*` |

Not carried over: CAT's twist segments (`BoneSeg`) only matter for skinned
meshes, and CAT's middle limbs (L/M/R) are limbs without a `left_`/`right_`
prefix.

## Build the skeleton

Work from the root outward: pelvis hub, spine, ribcage hub, neck and head hub,
then limbs, then tail and small parts.

1. **Pelvis and spine.** The pelvis hub is the root. Give the spine `links` and
   `aimEnd` to curve it (`aim="0 0" aimEnd="0 4"` for a quadruped back rising
   toward the shoulders; `aim="0 90"` for an upright biped torso). The root
   grounds itself: its lowest rest volume touches Z=0.
2. **Ribcage, neck and head.** Hubs and spines chain tip to tip (no `at`). A
   quadruped head is a short, fat hub aimed forward, so its volume sits ahead of
   the neck.
3. **Limbs.** Put a `<limb>` on its hub with `at` (fraction along the hub) and
   `from` (direction to the surface point), then chain the limb's bones inside
   it down to a `<palm>` or `<ankle>`. Author only the left side, named `left_*`,
   with `mirror="1"` on the limb. Set `bend` on a limb whose middle joint bends
   backward, like a quadruped's front elbow (`bend="180 0"`).
4. **Tail, ears, snout.** Use `links`, `aimEnd` and `taper` for curves and
   points. A cat's ears are short bones with `taper="0.15"`; a curling tail is
   `<tail links="3" aimEnd="165 85" taper="0.6">`.
5. **Details.** Put eyes, noses and buttons inside their part with
   `on="azimuth elevation"` and `at`. They snap to the part's surface. Author
   both eyes explicitly (`on="34 12"` and `on="-34 12"`); `mirror` applies to
   rig parts only. Hair, glasses and collars are ellipsoids on the head or
   ribcage the same way.

Volumes overlap their neighbours automatically (`overlap`, `sink`), which keeps
bent joints closed. Raise `sink` when a limb looks glued on, and lower it when
a joint bulges.

### Proportions that read

- Establish the character's scale sheet first: height, length and head size in
  centimetres, and how big it must appear in wide shots.
- Keep storybook proportions bold: a large head (a third to half of standing
  height for young animals), clear gaps between legs, and ears and tails that
  break the body silhouette.
- Check at thumbnail size. Ecstatica characters read because each part is a
  distinct, simple volume; do not add small ellipsoids that blur the outline.

The biped preset separates the rig's joints from its visible body masses.
Its thigh and calf volumes overlap at the knee, with a projecting kneecap volume that
follows the calf. Paired hip masses join the pelvis to the upper legs. The
ribcage carries two broad pectoral ellipsoids, and the upper arms carry shoulder
caps. These are attached shapes, so they follow the existing rig without adding
motion-capture joints.

The three-link spine uses `volume="0"` and carries one overlapping abdomen
ellipsoid. This keeps its articulation while avoiding three visible rings at
the waist. Generated links inherit `volume`, and attached shapes remain visible.
The simple hands use broad, rounded palms overlapping the wrists. The shoes
use overlapping ankle and toe volumes, with a fuller heel and short toe links;
the toe joints still articulate. These proportions keep the extremities readable
without requiring individual fingers.

Use [biped_form_study.blks](../scenes/biped_form_study.blks) to inspect front,
side and rear silhouettes, a planted crouch, and hand/foot close-ups. Fingers
remain off in that study; `biped_study.blks` shows the articulated option.

### Fix feet with numbers, not by eye

Every `<ankle>` (and any bone with `foot="1"`) reports its rest clearance when
the prefab loads:

```
warning: skeleton pelvis: foot left_hind_paw rests 3.1 cm above the ground
```

Correct the leg lengths from that number: add `gap / sin(|elevation|)` to the
most vertical limb bone. Repeat until no warnings remain. Any change to the
spine's slope can move the feet again.

`--list-joints` prints every posed joint in world centimetres, at any camera
and time, so contacts and reaches can be checked by number:

```sh
scener --list-joints apps/scener/scenes/biped_study.blks --camera Point
scener --list-joints apps/scener/scenes/biped_walk.blks --time 2.4
```

## Pose a character

A pose is a set of joint re-aims and IK goals. Keep a character's reusable
poses in its own file, as its pose library; put one-off story poses in the
scene. Select a pose for an instance with `pose="…"`, or per camera:

```xml
<!-- in the character file -->
<pose name="WaveLeft">
  <ik limb="left_arm" offset="4 -8 72" bend="150 -20"/>
  <joint target="left_palm" aim="0 90"/>
  <joint target="head" rot="0 0 15"/>
</pose>
<pose name="WaveRight" mirror="WaveLeft"/>

<!-- in the scene -->
<camera name="Hello" pos="-160 -330 140" look="0 0 100" fov="35">
  <use-pose instance="Adam" name="WaveRight"/>
</camera>
<prefab source="characters/ecstatica2-villager" name="Adam"/>
```

- **Reach with limb IK.** `<ik limb="left_arm" offset="x y z"/>` moves the hand
  from where it rests by an offset in the character's body frame (cm). "Rests"
  means the rig's *rest pose*, which for the Ecstatica characters holds the arms
  out to the sides, not where an idle arm hangs; a hand target in front of the
  body is therefore an offset from there, or a world `target="x y z"`. An
  unreachable goal is reported once per joint with the goal distance and the
  limb's reach. `pose="…"` finds poses in the scene or in that character's own
  file only (`PresentLeft` exists for Joe); an unknown pose is reported once. The
  pose works for any instance anywhere. The IK finds the limb's upper and lower
  bones and keeps the palm or ankle's orientation. `bend="azimuth elevation"`
  is the body direction the elbow or knee points toward; legs default to
  forward, arms to backward, and a limb's own `bend` overrides both.
  `<ik limb="left_leg"/>` with nothing else plants the foot where it stands.
  `weight` (0–1) blends the tip toward its goal and turns the elbow or knee
  from its current bend plane toward the pole. This keeps the bend continuous
  as a pose or layer fades in.
- **Mirror poses.** `<pose name="WaveRight" mirror="WaveLeft"/>` reflects a
  pose: `left_`/`right_` names swap, aims, bends and offsets turn to the other
  side, and rotations reflect. Saving skips the generated entries.
- **Re-aim, don't rotate.** `<joint target="head" aim="20 25"/>` points a part
  up and to its left. Aims are relative to the parent's current frame, so aim
  parents first: spine, then neck, then head. Use `rot` for turns about the
  part's own axis, such as turning an upright head (`rot="0 0 15"`), and for
  small corrections; its Euler axes are body X (left), Y (back) and Z (up).
  After limb IK, a palm or ankle `aim` reads in body terms, because the IK keeps
  its orientation.
- **World targets.** `<ik tip="left_front_paw" target="…"/>` solves the two
  joints above any named tip toward a world position in centimetres; `pole` is
  the world direction the knee or elbow bends toward. Use it for contacts with
  props in one shot; prefer limb offsets in reusable poses.
- **Plant feet.** `plant="1"` pins a foot where it stands at rest. Bend or lower
  the body and the planted feet stay on the floor.
- **Links pose by name.** A three-link tail exposes `tail`, `tail_2` and
  `tail_3`; aim the later links for a curl.

Pose in this order: root and spine, planted feet, head and gaze, reaching
limbs, then tail and ears. Check the pose from the story camera and at least
one side view, because a reach can look right from one angle and float in
another.

Choose a camera where the action reads from the silhouette. Show the actor,
gesture and target together. A three-quarter view usually reads better than a
straight front view. Keep props from hiding hands, feet or key joints.

## Animate over time

Scenes have a timeline in seconds. An instance's `<gait>` and `<layer>`
children play over it, in document order, on top of the instance's pose:

```xml
<scene up="z" duration="7.5">
  <clip name="Nod" length="1.2">
    <key t="0"/>
    <key t="0.4"><joint target="head" rot="14 0 0"/></key>
    <key t="1.2"/>
  </clip>
  <prefab source="characters/ecstatica2-villager" name="Adam">
    <gait start="0.5" distance="300" stride="46" lift="5" speed="55" footRoll="0"/>
    <layer pose="PresentRight" start="5.2" end="6.8" fadeIn="0.4" fadeOut="0.4"/>
    <layer clip="Nod" start="5.4" mode="additive"/>
  </prefab>
</scene>
```

- **Walk with `<gait>`.** Like CATMotion, a gait walks the character
  `distance` cm along its facing, starting at `start` seconds. Legs step
  through IK and planted feet never slide; the pelvis dips at double support,
  sways and twists, the spine counter-twists and arms swing. Walks start and
  stop with shorter steps. Bipeds alternate legs; quadrupeds use a lateral
  walk, front legs a quarter cycle after the hind legs. The controls follow
  CATMotion's: `stride` and `speed` (Max Stride Length, Max Step Time),
  `direction` (degrees from the facing: 90 walks sideways, 180 backwards) and
  `mode="spot"` (Walk On Spot), a limb's `phase` (LimbPhases), `footRoll`
  (FootPlatform pitch: toe-off and heel strike), `armSwing`, `armBend` and
  `armOut` (Arm Swing, Bend, CrossSwing), and `hipTwist`, `pelvisRoll`, `sway`
  and `bounce` (Pelvis Twist, Roll, WeightShift, Lift). Defaults scale with hip
  height. After the walk the instance stays where it arrived.
- **Play a pose or clip with `<layer>`.** `start`, `end`, `fadeIn` and
  `fadeOut` shape its weight over time. An `absolute` layer pulls the joints it
  keys toward its pose; an `additive` layer adds on top, so a nod plays over a
  walk. `mask="right_arm head"` limits a layer to those joints and everything
  below them, and `mirror="1"` plays it on the other side.
- **Key poses with `<clip>`.** A clip's `<key t="…">` holds a named `pose`, its
  own `<joint>`/`<ik>` entries, or both. Keys blend with smooth easing, or
  `ease="linear"`/`"step"`. `loop="1"` repeats over `length`; otherwise the
  last key holds.

## Motion capture

Follow the [animation workflow](../mocap/README.md) to choose between
CMU, Mixamo and authored motion. It includes a complete two-actor scene,
the exact workshop takes and commands for checking playback.

`<layer profile="cmu" mocap="mocap/cmu/02_01.bvh"/>` attaches a capture to a
CAT-style rig. It shares the other layers' timing, fades, masks and mirroring.
Use `profile="cmu"` for the supplied CMU conversion: frame 0 is calibration and
playback starts at frame 1. The default `profile="bvh"` uses the hierarchy's
OFFSET rest pose and plays frame 0; it does not assume the first frame is a T-pose.

### Mixamo clips

Download an animation from [Adobe Mixamo](https://www.mixamo.com/) as FBX.
Choose **Without Skin** at 30 fps for a smaller download. Save it under
`apps/scener/mocap/mixamo/`. The [example](../scenes/mixamo_study.blks) uses
`samba_dancing.fbx`. Point the actor at the file directly.

```xml
<prefab source="characters/ecstatica2-villager" name="Adam">
  <layer mocap="mocap/mixamo/samba_dancing.fbx"/>
</prefab>
```

Scener selects the Mixamo profile for `.fbx`. It reads the first take
with skeletal keys from a single Hips skeleton, converts the axes to Z up
and measures distances in centimetres. The body uses fixed rest offsets,
joint rotations and hip travel. The reader skips meshes and textures.
Scener caches the sampled motion in memory and leaves the FBX untouched.

Preview the [sample scene](../scenes/mixamo_study.blks) from the repository root.

```sh
make build/bin/scener
mkdir -p build/video
./build/bin/scener --list-joints apps/scener/scenes/mixamo_study.blks --time 0.8
./build/bin/scener --render apps/scener/scenes/mixamo_study.blks --camera Side --frames 0:4:30 --output build/video/samba.mp4
```

**Optional BVH export.** Use a new destination. Scener preserves the source
frame rate by default. Add `--fps 24` to resample an animation at 24 fps.

```sh
mkdir -p build/scener/mocap
./build/bin/scener --convert-mocap apps/scener/mocap/mixamo/samba_dancing.fbx \
  --output build/scener/mocap/samba_dancing.bvh
```

For a folder of clips, run the batch helper instead. It calls the same
Scener executable for each file.

```sh
python3 apps/scener/tools/mixamo_fbx_to_bvh.py --output-dir build/scener/clips apps/scener/mocap/mixamo/*.fbx
```

When using an exported file in the scene, place it under `mocap/mixamo/`
and set `<layer profile="mixamo" mocap="mocap/mixamo/samba_dancing.bvh"/>`.
A plain `.bvh` defaults to Y up. Keep downloaded clips and converted
animation data local.

### Custom capture profiles

A saved `<capture-profile>` in the scene, character prefab, or separate XML file
can specify `up`, `forward`, `referenceFrame`, `firstFrame`, and `<map>` entries
for source names, target joints and orientation offsets. Scale derives from the
sum of thigh and calf lengths, including bent calibration poses; an explicit
`scale` is target centimetres per source unit. See the canonical scene-format
reference for all fields. Correct the profile once and reuse it for that source rig.

Fingers are **off by default**: characters keep simple palm shapes and wrist
animation. Opt in only for close-ups or gestures that need articulated fingers:

```xml
<prefab source="my-finger-rigged-actor" name="Adam" fingers="1">
  <layer profile="cmu" mocap="mocap/cmu/02_01.bvh"/>
</prefab>
```

Set `fingers="1"` on a character file's root to change its default, or use
`fingers="0"` on an instance to override it. The option affects hand digits,
including thumbs, in geometry, joint lists, retargeting and contact support;
toes and other body motion are unaffected. It never deletes the authored rig.

Finger capture needs an actor with authored digit controls; the slender villager's original hand volumes do not supply them. BVH can contain finger joints, but their availability depends on the capture.
Limb rotations preserve axial twist. With fingers enabled, available finger
channels transfer and untracked fingers retain the preset's relaxed shape.
CMU 02_01 has only six of thirty finger joint tracks, not a complete hand
performance. Choose `handPose="HandsOpen|HandsRelaxed|HandsFist"` (one name)
to override articulated hands, or layer a masked pose for individual corrections.

`legs="ik"` keeps source knee planes, including inverted motion; `legs="fk"`
uses transferred rotations. Low, slow feet and hands produce cached support
intervals. The solver anchors support points in the character's ground frame,
fits pelvis translation to limb reach, and preserves captured roll at a pivot.
`hands="fk"` disables hand constraints; `contacts="none"` disables automatic
contacts. Authored contacts override detection for that limb:

```xml
<layer profile="cmu" mocap="mocap/cmu/02_01.bvh" handPose="HandsRelaxed">
  <contact limb="left_leg" start="0.2" end="0.8" mode="plant" fade="0.05"/>
</layer>
```

Contact times are source-clip seconds. `plant` fixes position and orientation,
`pivot` retains orientation changes around the support, and `slide` preserves
horizontal travel while enforcing support height. Explicit tracks are useful
for intentional slides and captures where automatic thresholds misclassify a
contact. The supported surface is a flat local ground plane (`ground`, cm), not
terrain or a moving prop. Pelvis fitting enforces reach; it is not a balance or
collision simulation. Contradictory simultaneous contacts may remain unreachable.

`from` / `to` select a source range. `loop="1"` accumulates root translation and
heading by default, with a short pose blend (`loopBlend`, seconds, default 0.12).
Use `rootMotion="repeat"` for an intentional reset or `rootMotion="inPlace"`
(the older `inPlace="1"` alias also works) to remove horizontal root travel.
Crop a compatible cycle before looping: a seam blend cannot make arbitrary
performances into a natural gait. Contacts release at the range boundary.

This is XML-based capture and straight/spot gait authoring. A mapping-preview UI,
path following, editable viewport footsteps and baking remain future work.
`mode="adjustment"` currently aliases local additive layers; it does not implement
CAT's world-space adjustment layers. Gait `footRoll` now rotates about heel/toe
pivots and offsets the ankle to preserve the planted point.

A camera with `follow="Adam"` keeps its `pos` and `look` relative to that
instance's root over the ground, so it tracks walks, gaits and mocap travel.

```xml
<camera name="Front" follow="Adam" pos="-260 -420 170" look="0 0 90" fov="40"/>
<prefab source="characters/ecstatica2-villager" name="Adam">
  <layer profile="cmu" mocap="mocap/cmu/13_27.bvh"/>
  <layer pose="Turn" start="4" fadeIn="0.5" mask="head"/>
</prefab>
```

[mocap_study.blks](../scenes/mocap_study.blks) is the worked example.
`tools/fetch_cmu_mocap.py` downloads twenty CMU clips and
`tools/render_mocap_videos.py` renders one MP4 per clip with
`scener --render … --frames … --output CLIP.mp4`.

Render a sequence, or scrub a single moment:

```sh
scener --render apps/scener/scenes/biped_walk.blks --camera Track --frames 0:7.5:24 --output-dir render/walk
scener --render apps/scener/scenes/biped_walk.blks --camera Side --time 2.2 --output-dir render/still
```

In the editor, **Animation → Play / Pause** (Space) plays the timeline in the
viewport, looping after the scene's `duration`; **Go to Start** (Shift+Space)
rewinds.

## Characters in 3D infographics

The [IK/FK reel](../scenes/infographics/README.md) uses the existing
Ecstatica II Joe with calibrated CAT controls to explain hand control. Both
instances share a torso-turn clip and the same initial FK arm pose; one adds
a world-space wrist constraint. The reel anchors callouts, joint chains and a
hand trail to the posed joints, reads measurements from them, and checks hand
error, arm lengths and planted feet on every frame; see [reels](reels.md).

This example uses newly authored motion. Decoded Ecstatica actions, BVH
retargeting, and procedural gaits are other available motion sources; retain
their provenance and known timing/contact limits when making an explanation.

## Editor

Select a prefab instance, open the Hierarchy tab and select a joint. Rotation
and Offset edit this instance; Mirror copies the joint pose to its partner.
Save Pose stores reusable pose data, Use Pose applies it and Shot Pose assigns
it to the active camera. The viewport move and rotate gizmos act at the joint
pivot. Moving an IK tip moves its world target. Bone pivots and parents come
from the XML (aim, length, at), so Pivot and Parent edits refuse bones; edit
the prefab source instead.

## Legacy group rigs

Plain `<bone>` skeletons without CAT parts, such as Mira, keep working. Tip IK,
poses and layers apply to them; `<ik limb="…">` and `<gait>` need `<limb>`
parts.

Older characters use named `<group>` joints holding scaled `<sphere>` parts.
Each group origin is an articulation, children are positioned in xyz, and
paired groups need explicit `pair` attributes. The pose, IK and editor tools
work on them too. A scaled sphere shades incorrectly when stretched; use
`<ellipsoid radii="…">` for new standalone ellipsoids. Prefer converting such
rigs to bones when a character is revised.

## Validate and review

From the repository root, replacing the example paths and camera name:

```sh
xmllint --noout apps/scener/prefabs/characters/kitten.blk apps/scener/scenes/kitten_study.blks
make build/bin/scener
DYLD_LIBRARY_PATH="$PWD/build/lib" ./build/bin/scener --render apps/scener/scenes/kitten_study.blks \
  --camera Stretching --size 960x720 --format png --output-dir /tmp/character-review
```

Treat `foot … rests` warnings and `IK … out of reach` messages as failures.
Inspect the render at full size and at thumbnail size. Check height,
silhouette, hand-to-target contact, foot support, joint seams, facial
readability and shadows. If the software renderer rejects stencil shadows, run
the final render with hardware GPU access; `-no-shadows` is fine for geometry
review but does not verify contact shadows.
