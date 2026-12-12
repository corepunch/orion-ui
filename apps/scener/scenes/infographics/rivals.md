# Byte Rivals

Kit pitches a computer. Otto counters with software. Both turn to the viewer and shrug as the two ideas come together. This silent 12-second study keeps both characters in the same full-body shot throughout.

## What to edit

- [Kit](../../prefabs/characters/rivals/kit.blk) and [Otto](../../prefabs/characters/rivals/otto.blk) use the Scener [CAT biped](../../prefabs/characters/presets/biped.blk). Each carries its own palette, costume and chin gesture. Every visible part uses flat, unlit color.
- [The animated scene](rivals.blks) contains the gaits, shared poses and four clips. The walk blends into the pitch from 2.50 to 3.25 s. Each actor blends directly between the pitch and counter poses from 5.625 to 6.375 s. The last two layers overlap for 0.75 s starting at 8.625 s. Otto mirrors the gestures and starts the last response 120 ms after Kit.
- [The reel](rivals.reel) adds the title, names, graphic symbols and timing strip. The prop graphics are editorial cues. The actors do not physically grasp them.
- [The model study](rivals_study.blks) shows both in the same neutral stance. Use Portrait and Profile to compare the faces, Front and Side for proportions, and Standing, Rear, BackQuarter and Shoes for the rest of the silhouette.

## Scale and staging

All distances are in Scener centimetres. The open stage uses Z up with soles at zero. Each character faces local −Y, turned 22.5° inward. Each walks 144 cm to stop 79 cm from the centre. The flat ground marks follow the prefab origins. The camera leaves the centre open for gestures and the outer edges for type.

| Actor | Height with hair | Shoulder joint span | Hip height | Thigh + calf | Stride |
| --- | ---: | ---: | ---: | ---: | ---: |
| Kit | 200.4 | 28.2 | 103.2 | 46 + 50 | 78 |
| Otto | 194.1 | 32.8 | 101.2 | 45 + 49 | 86 |

Shoulder span is the distance between the upper-arm pivots. Hip height is the thigh pivot above the floor. Measure both in the Front camera with `scener --list-joints apps/scener/scenes/infographics/rivals_study.blks --camera Front`.

## Faces

The forehead and cheek spheres stay fixed to the head. The cheek sphere forms the entire jawline. The shared `<lower-face>` uses one [recessed black mouth](../../docs/character-authoring.md#recessed-mouth). During speech only the mouth changes shape. Check that the profile stays round as it opens.

Kit follows [Joe](../../characters/joe/prefabs/source-reference.blk) and Otto follows [the round-bellied villager](../../characters/villager-belly/prefabs/source-reference.blk). The bridge (38), nostrils (51) and tip (52) share the character's blush colour. The bridges lean forward by 23.2° and 25.3° respectively, following the calibrated models. The radii and lengths are fitted to the cartoon faces. Check that the bridge ends inside the tip in Profile and that the eyes stay clear in Portrait.

[face.xml](../../prefabs/characters/rivals/face.xml) defines the ears and round glasses for the whole cast. Each ear uses a skin-coloured torus over a closed back. The blush centre sits 0.75 cm behind the outer edge of the rim. It disappears as the ear turns edge-on. The office analyst wears two open torus frames joined by a bridge, with arms that reach the ears. Attach the glasses directly to the head so blinking and brow motion leave the frames still.

After editing either lead, regenerate the office cast from the repository root with `(cd apps/scener/scenes/infographics/film/office && python3 -B -c 'import office; office.cast()')`.

## Reference observations

The proportions use the [calibrated Ecstatica II measurements](../../../../tools/characters/references/README.md) as a base. The following ratios use the standing height of each rig, including hair.

| Local reference | Shoulder span / height | Hip height / height |
| --- | ---: | ---: |
| Slender villager | 14.0% | 50.9% |
| Athletic Joe | 16.2% | 50.6% |
| Fuller villager | 22.9% | 42.2% |
| Round-bellied villager | 23.2% | 42.8% |

[The comparison](rivals_reference.reel) places the project’s calibrated Joe and round-bellied villager beside the two flat-color characters. The shoulder marks use the upper-arm pivots. The [Waists camera](rivals_reference.blks) raises the arms, matches scale within each pair and aligns the hips at 93.5 cm for a clear profile. In this cropped view the reference feet are intentionally above ground. The comparison leaves the original overlapping villager eyebrows in place.

The pelvis parts use the local calibrated controls from [Joe](../../characters/joe/recipe.json) and [the round-bellied villager](../../characters/villager-belly/recipe.json). For each source, subtract the midpoint of the thigh pivots from the part centre, scale by the ratio of target to source chest half-width (15 / 11.799 for Kit and 18 / 16.353 for Otto), and add the target hip height relative to the parent joint. The rotations retain the source tilt, with the belt fitted to the revised waist.

Kit uses Joe’s body, seat and belt. Otto shares Kit’s seat parts 33 and 34, thigh radii, taper and 18 cm hip spacing. His torso uses the villager’s part 77, with the extra width and forward reach reduced by half relative to Kit. The waist half-width is 16.27 cm, between 13.4 and 19.14. Both characters have sloping upper backs and plain sleeves. Each shoe consists of a heel, sloping midfoot and elongated toe. The midfoot is 5.68 cm thick perpendicular to its slope. The heel attachment uses the same `midfoot_radius` so edits preserve its position. Both end volumes contact the floor 7.2 cm below the ankle.

Scener eases knee flex as the character accelerates and stops. It evaluates leg reach after rolling the feet. This avoids applying the entire knee bend at the first moving frame. During an arm fade, the elbow gradually turns toward the bend direction as the wrist approaches its goal. The reel checks vertical travel against each resting pelvis as well as both foot plants.

The local Ecstatica II action records for `vilwalk2` (958) and `vilwalk3` (960) contain 10 and 12 keys. Each repeats its phase pattern roughly half a cycle later. The pointing records `point` (1038) and `bpoint` (1523) have 15 and 6 keys. The study pairs alternating steps with gestures of differing length and emphasis. Scener generates foot plants and interpolates new keys. The animated scene reads only the two local rivals prefabs. The comparison still also reads the two calibrated source prefabs. The [import notes](../../imports/animation-review/README.md) document limits on reconstructing the original timing.

## Render from the repository root

Use a GPU-enabled session with Scener on the path. The reel checks both entrances, foot placement after the walk, wrist heights and projected hand spacing at every frame boundary.

```sh
mkdir -p build/video/byte-rivals-v5
scener --reel apps/scener/scenes/infographics/rivals_reference.reel --time 0 --output build/video/byte-rivals-v5/comparison.png
scener --reel apps/scener/scenes/infographics/rivals.reel --check
scener --reel apps/scener/scenes/infographics/rivals.reel \
  --output build/video/byte-rivals-v5/byte-rivals.mp4 \
  --poster build/video/byte-rivals-v5/byte-rivals.png \
  --sheet build/video/byte-rivals-v5/motion-sheet.png --columns 3 \
  --sheet-times .76,2.1,3.8,5.22,6.6,7.88,9.5,10.36,11.8
```

For a clean shot without graphics, render the Stage camera directly. Scener includes the last sample with `--frames`.

```sh
scener --render apps/scener/scenes/infographics/rivals.blks \
  --camera Stage --size 1920x1080 --frames 0:11.958333:24 \
  --output build/video/byte-rivals-v5/stage.mp4
```
