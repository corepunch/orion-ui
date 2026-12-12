# Animating Scener characters

Run the commands below from the repository root. Scener reads BVH and Mixamo FBX
files directly and applies the recorded joint movement to the character's own rig.
The character prefab supplies the body, costume and proportions.

## Choose a source

| What you need | Where to start | How to use it |
| --- | --- | --- |
| A quick rig test | [Bundled CMU walk](cmu/02_01.bvh) | Put `<layer profile="cmu" mocap="mocap/cmu/02_01.bvh"/>` inside the actor's `<prefab>`. Works offline. |
| Two people reacting to each other | [CMU two-person trials](https://mocap.cs.cmu.edu/search.php?maincat=1&subcat=1) | Pick both performers from the same trial. Follow the workshop example below. |
| A single gesture or action | [CMU catalogue](https://mocap.cs.cmu.edu/) and the [study clip list](../tools/fetch_cmu_mocap.py) | Run `python3 apps/scener/tools/fetch_cmu_mocap.py` for the study set. Try `13_27` for waving and pointing, `13_14` for laughter or `13_01` for sitting down and getting up. |
| An animation from [Adobe Mixamo](https://www.mixamo.com/) | Download an FBX without skin at 30 fps | Point `mocap` at the raw FBX. The [sample scene](../scenes/mixamo_study.blks) expects `mocap/mixamo/samba_dancing.fbx`. [BVH export](../docs/character-authoring.md#mixamo-clips) is optional. |
| A walk with a precise stopping point or a timed gesture | [Kit and Otto's entrance](../scenes/infographics/rivals.blks) | Use `<gait>` for the walk and `<clip>` keys for the gesture. The [character study](../scenes/infographics/rivals.md) explains the Ecstatica I and II references and the 0.75-second blends. |

The workshop uses Bruce Hahne's MotionBuilder-friendly conversion of the
CMU data from the [BVH mirror](https://github.com/una-dinosauria/cmu-mocap).
For another take, look up the subject and trial in the catalogue. Subject 19,
trial 08 maps to [data/019/19_08.bvh](https://github.com/una-dinosauria/cmu-mocap/blob/master/data/019/19_08.bvh).
Save the raw BVH under `apps/scener/mocap/cmu/`. The directory uses three
digits for the subject on the mirror, while the file retains its original name.
Use `profile="cmu"` for this conversion so playback skips its calibration frame.
For other BVH packs start with `profile="bvh"` and check the rest pose, axes
and joint names against the [capture profile guide](../docs/character-authoring.md#motion-capture).

Keep downloaded BVH and FBX files local. Only the small CMU walk is tracked.
For reproducibility, record the source, clip ID, conversion settings, crop
and credit alongside the scene. The workshop records SHA-256 hashes in
[direct.py](../scenes/infographics/film/acting/direct.py).

**CMU credit**

> The data used in this project was obtained from mocap.cs.cmu.edu. The database was created with funding from NSF EIA-0196217.

## Preview the workshop from a fresh checkout

The workshop uses four files outside the general study set. The call to
`captures()` fetches missing files and checks all four hashes. It leaves the
checked-in scenes and reels untouched. Python 3.9+ and the standard library
are enough for this step. Rendering needs a GPU-enabled Scener session.

```sh
set -eu
make build/bin/scener
sc=./build/bin/scener
src=apps/scener/scenes/infographics/film/acting
(cd "$src" && python3 -B -c 'from direct import captures; captures()')
"$sc" --reel "$src/verify.reel" --check
"$sc" --check "$src/proposal.blks" --strict --all-cameras
"$sc" --check "$src/objection.blks" --strict --all-cameras
mkdir -p build/video
out=$(mktemp -d build/video/acting.XXXXXXXX)
"$sc" --reel "$src/expressions.reel" --sheet "$out/poses.png" \
  --sheet-times .54,1.5,2.7,3.95,4,4.38,4.7,5.63,7.5 --columns 3
"$sc" --reel "$src/expressions.reel" --output "$out/dialogue.mp4"
echo "$out"
```

[verify.reel](../scenes/infographics/film/acting/verify.reel) checks the
continuous performance for body movement, palm height and horizontal head
position. Inspect the dialogue sheet separately for hand collisions, visible
jumps and headroom. The two frames around 4 seconds straddle the change of take.

## Apply a take to another shot

These are the source times in seconds. Kit uses subject 19 and Otto uses
subject 18. Keep both actors on the same crop and playback speed.

| Scene | Kit / Otto | From | To | Speed | Screen time |
| --- | --- | ---: | ---: | ---: | ---: |
| [Continuous conversation](../scenes/infographics/film/acting/continuous.blks) | `19_08` / `18_08` | 5.72 | 13.72 | 1 | 8 s |
| [Kit's proposal](../scenes/infographics/film/acting/proposal.blks) | `19_08` / `18_08` | 0.87 | 4.87 | 1 | 4 s |
| [Otto's reply](../scenes/infographics/film/acting/objection.blks) | `19_10` / `18_10` | 0.16 | 3.32 | 0.79 | 4 s |

Save this minimal example as a new `.blks` file under `apps/scener/scenes/`.
It uses the first row above. To substitute your own CAT biped, change the
prefab source, keep the capture layer and adjust the placement after previewing.

```xml
<scene up="z" duration="8" background="1 .965 .875">
  <camera name="Stage" pos="0 -480 145" look="0 0 100" fov="28"/>
  <sun dir=".58 .76 -.91" intensity=".96" castShadows="1"/>
  <prefab name="Kit" source="characters/rivals/kit" pos="-76 16 0" rot="0 0 58">
    <layer profile="cmu" mocap="mocap/cmu/19_08.bvh" from="5.72" to="13.72" hands="fk"/>
  </prefab>
  <prefab name="Otto" source="characters/rivals/otto" pos="93 26 0" rot="0 0 127">
    <layer profile="cmu" mocap="mocap/cmu/18_08.bvh" from="5.72" to="13.72" hands="fk"/>
  </prefab>
</scene>
```

- **Stage the actors.** Positions are centimetres, Z is up and the last
  rotation is yaw in degrees. Check the pelvis, head and palms at the start,
  broadest gesture and end. For example, run
  `./build/bin/scener --list-joints apps/scener/scenes/infographics/film/acting/proposal.blks --time 2.4`.
  Use `hands="fk"` to let gestures follow the capture without hand planting.
- **Set the timing.** Source duration on screen is `(to - from) / speed`.
  Layer `start` and `end` use scene seconds. A non-looping capture holds its
  last pose after `to` while the layer stays active. Use `rootMotion="inPlace"`
  when the shot requires removing horizontal travel.
- **Direct the gaze.** Put a head correction after the body layer, for
  example `<layer mode="additive" clip="KitLook" mask="head"/>`. Define the
  matching clip in the scene. See the keys in
  [explain.blks](../scenes/infographics/film/acting/explain.blks).
- **Change performance.** For similar poses, overlap the outgoing and incoming
  layers by 0.5–1 second and match `fadeOut` and `fadeIn` to that overlap.
  If the actors move to different starting positions, cut to the replying
  actor. [expressions.reel](../scenes/infographics/film/acting/expressions.reel)
  keeps `time="t"` across Kit's two angles, then uses `time="t-4"` for both
  angles of Otto's take so the second camera continues the gesture.

## Add facial motion and regenerate

Edit the `stage()` calls in [direct.py](../scenes/infographics/film/acting/direct.py)
for body timing, actor positions and gaze. Its cast entries contain the subject,
X, Y, yaw and a list of head keys. Each key holds time, pitch, roll and turn.
When adding a capture to the downloader, include the file's SHA-256 digest
in `FILES` and check the subject folder in the mirror.

Edit the `take()` calls in [faces.py](../scenes/infographics/film/acting/faces.py)
for close-up cameras, blink times, brow poses and speech. A phrase tuple
`(.21, 1.19, 3)` gives three mouth openings between 0.21 and 1.19 seconds
of that take. A fixed seed keeps the jaw and mouth consistent across angles.
This approximates silent speech. For a new rig, provide named groups
`left_eye`, `right_eye`, `left_brow`, `right_brow`, `jaw` and `mouth`
like [Kit](../prefabs/characters/rivals/kit.blk).

The following commands replace the generated workshop XML. Save lasting
changes in the generators first. Run the preview checks again afterward.

```sh
src=apps/scener/scenes/infographics/film/acting
python3 -B "$src/direct.py"
python3 -B "$src/faces.py"
```

For editing the two-minute film, see the [film guide](../scenes/infographics/film/README.md).
The [acting tests](../scenes/infographics/film/acting/README.md) render separately.
