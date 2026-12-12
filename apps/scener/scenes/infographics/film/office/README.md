# Systems division

[Play the five-shot sequence](office.reel) or open the [3D set](office.blks)
in Scener. The IBM sign, cream CRTs and fluorescent ceiling suggest an early
personal-computer division. This office is a fictional setting for Byte Rivals.

| Seconds | Camera | Action |
| --- | --- | --- |
| 0–2.5 | Aisle | Track past the palm and boxes toward the window desk |
| 2.5–4 | Keys | Descend from above the keyboard to the analyst's eyeline |
| 4–6.5 | Pitch | Look past Otto toward Kit as she makes her case |
| 6.5–9 | Reply | Reverse over Kit's shoulder for Otto's response |
| 9–11 | Review | Move back into a low two-shot with the desk in front |

Each shot uses the same scene time. The camera [keys](../../../../docs/reels.md#moving-cameras)
move the lens and its target independently. The 1920 × 900 picture has no
letterboxing. Characters use flat color and cast shadows onto the lit set.
The take is silent. The recessed black mouth opens and narrows with each seeded phrase.

## Render and verify

Run from the repository root with a current Scener build. The two leads need
the CMU 19_08 and 18_08 BVHs in the [motion cache](../../../../mocap/README.md).
On a fresh checkout the acting project's fetcher downloads and verifies
the four shared workshop captures.

```sh
src=apps/scener/scenes/infographics/film/office
(cd "$src/../acting" && python3 -B -c 'from direct import captures; captures()')
sc=build/bin/scener
"$sc" --check "$src/office.blks" --all-cameras --strict
"$sc" --reel "$src/verify.reel" --check
mkdir -p build/video
out=$(mktemp -d "$PWD/build/video/office.XXXXXXXX")
"$sc" --reel "$src/office.reel" --sheet "$out/angles.png" --columns 3 \
  --sheet-times .2,2.1,2.8,3.8,4.7,6.2,6.9,8.6,10.4
"$sc" --reel "$src/office.reel" --output "$out/office.mp4" --poster "$out/office.png"
```

## Change the set

Edit [office.py](office.py) and run `python3 -B "$src/office.py"` to regenerate
the scene, both reels and the [office prefabs](../../../../prefabs/office).
Regeneration replaces direct edits to those files. Edit `SHOTS` for lens,
timing or blocking. Coordinates are centimetres with Z up. The chairs,
desks and operators share a local origin under the seat. The actors face
−Y. The keyboards sit on the 72 cm desktops. Each worker has a sitting pose,
an independent typing rhythm, a gaze track and blinks. The two support
operators have handsets attached to their heads.

The leads reuse [the workshop take](../acting/continuous.blks) with new
wardrobes and the excerpt extended to 16.72 seconds in the capture.
The [acting notes](../acting/README.md) give the sources and retargeting workflow.
The data used in this project was obtained from mocap.cs.cmu.edu.
The database was created with funding from NSF EIA-0196217.
