# Byte Rivals

Kit builds a computer. Otto writes a paint program. A star that looks perfect on one machine breaks on the next. Their fix leads to a fight over who can sell the software.

This is an original fictional story. The arithmetic counts connections in a simplified compatibility model. Each app needs either one interface per machine or one common interface, with one implementation of the common interface per machine. The counts say nothing about engineering hours.

The [systems division office](office/README.md) is a separate animated set
with Kit and Otto, six staff and five moving cameras.

## Edit the film

Open [film.reel](film.reel) in Scener. The reel contains all graphics, type, motion and cuts. Each shot references an editable Scener set. The eight sets use the original Kit and Otto prefabs from the [character study](../rivals.md).

| Time | Picture |
| --- | --- |
| 0:00–0:24 | The rooftop, Kit's garage and Otto's loft |
| 0:24–0:40 | Two machines draw the star differently |
| 0:40–0:56 | Four apps and six computers require 24 direct connections |
| 0:56–1:20 | Otto proposes a shared interface with ten connections |
| 1:20–1:36 | A new game tests the idea, then the star lights up six screens |
| 1:36–1:44 | Two angles on the same workshop performance |
| 1:44–2:00 | Licensing, then the question of who sets the rules |

[design.py](design.py) generates the native XML from editable design parameters. It uses Python 3.9 or later and the standard library. Regenerating replaces this folder's generated scene and reel XML. Make lasting procedural edits in the generator. Scener can render the supplied XML directly.

## Stage direction

The [workshop acting tests](acting/README.md) are separate from the
two-minute cut. To use captured movement in another shot, follow the
[animation workflow](../../../mocap/README.md) for sources, clip timing,
face layers and camera cuts.

Keep the actors' materials unlit. Leave shadow casting on so a moving arm or head can interrupt the key light on a nearby object. The skyline, mountains and windows use layered graphic scenery. The physical floor, cabinets, rail, shelves, desk and computer housing receive light and shadows. The screen emits a flat graphic.

[studio.blks](studio.blks) uses the Stage and Desk cameras for the film and Shelf for inspection. The labels are single sheets without extrusion. Each label uses its folder's front surface and sits 0.18 mm above it to prevent depth flicker. The center is 76 mm above the shelf with up to 4.5 mm of vertical variation and 2.2 degrees of rotation. The label height stays fixed. A seeded layout keeps the arrangement identical across views and frames.

## Render on macOS

Run from the repository root with the Scener binary built. Give each run a fresh destination. The final step adds the original stereo score without re-encoding Scener's picture, then checks decoded timestamps. None of the commands opens an audio device.

```sh
set -eu
mkdir -p build/video
out=$(mktemp -d "$PWD/build/video/byte-rivals.XXXXXXXX")
temp=$(mktemp -d)
trap 'rm -f "$temp/score" "$temp/finish" "$temp/music.wav" "$temp/music.m4a" "$temp/picture.mp4"; rmdir "$temp"' EXIT
cd apps/scener
src=scenes/infographics/film
sc=../../build/bin/scener
"$sc" --reel "$src/workshop.reel" --output "$out/workshop.mp4"
"$sc" --reel "$src/workshop.reel" --time 8.5 --output "$out/spines.png"
"$sc" --reel "$src/film.reel" --output "$temp/picture.mp4" --poster "$out/cover.png" \
  --sheet "$out/scenes.png" --columns 4 \
  --sheet-times 3.2,14,22,30,38.8,46.6,54.1,62.2,70.3,78.4,86.2,94.5,97.6,100.68,110,118.3
clang -std=c99 -O2 "$src/reel/score.c" -o "$temp/score"
"$temp/score" "$temp/music.wav"
afconvert -f m4af -d aac -b 192000 "$temp/music.wav" "$temp/music.m4a"
clang -Wno-deprecated-declarations -fobjc-arc -framework AVFoundation -framework Foundation \
  -framework CoreMedia -framework CoreVideo "$src/reel/finish.m" -o "$temp/finish"
"$temp/finish" "$temp/picture.mp4" "$temp/music.m4a" "$out/byte-rivals.mp4"
echo "$out"
```

The music follows fifteen four-bar phrases at 120 BPM. The film uses on-screen storytelling and has no voice-over. The ten-second workshop preview is silent.
