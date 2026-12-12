# Workshop acting test

Start with the [animation workflow](../../../../mocap/README.md) to fetch
just the four captures, try them on another rig or diagnose a bad pose.

[Expressions](expressions.reel) starts wide, moves to Kit at 1.5 seconds,
cuts to Otto as the capture changes at 4 seconds and returns to the desk
at 5.625 seconds. [faces.py](faces.py) layers separate blinks, brow beats
and speech onto the two takes. Adjust the phrase start, stop and syllable
count to change the rhythm. Each speaker has a fixed random seed so that
the mouth shapes repeat across camera cuts. See the [recessed mouth](../../../../docs/character-authoring.md#recessed-mouth) for the rig and its controls. The dialogue is silent and
the mouth movement approximates speech.

The main cut [pitch.reel](pitch.reel) plays eight seconds of [one conversation](continuous.blks) across both cameras. It uses Kit and Otto's original rigs and the previous workshop, including the flat character colors and cast shadows. Scener draws every frame. All the acting tests are silent.

[comparison.reel](comparison.reel) shows the earlier keyframes and the new motion at the same time. Both panels use the Stage camera until four seconds and the Desk camera afterward. The camera cut preserves the source clock.

[uncut.reel](uncut.reel) isolates the body performance with the same camera cut and no graphics. [argument.reel](argument.reel) switches to a second recording for Otto's response. The alternate cut shows what a more dramatic reaction costs in continuity.

## Where the motion comes from

The data used in this project was obtained from mocap.cs.cmu.edu. The database was created with funding from NSF EIA-0196217.

The [CMU two-person trials](https://mocap.cs.cmu.edu/search.php?maincat=1&subcat=1) were converted to BVH by Bruce Hahne and are available through the [CMU BVH mirror](https://github.com/una-dinosauria/cmu-mocap). Subject 19 drives Kit and subject 18 drives Otto. The main shot takes trial 08 from 5.72 to 13.72 seconds at its original speed. The alternate uses trial 08 from 0.87 to 4.87 seconds, then trial 10 from 0.16 to 3.32 seconds at 79% speed.

Use paired clips for exchanges. Keep the two source clocks together. Choose a section where the leading gesture and the response fit the dialogue. Place the actors in the room using the pelvis and hands as guides. Retain the captured weight shifts. A small additive layer on the head redirects the gaze for the camera. Check the hands against the desk, monitors and faces before adding text. The check reel measures palm joint height and head position, not mesh intersections.

## Rebuild

Run from `apps/scener` with the project Scener binary built. [direct.py](direct.py)
fetches missing captures into `mocap/cmu`, verifies their hashes and rebuilds
the body scenes and reels. [faces.py](faces.py) then reads those files and
generates the dialogue shots. Both scripts replace generated XML. Keep lasting
changes in the corresponding generator. These shots use CMU files and need no Mixamo account.

```sh
set -eu
src=scenes/infographics/film/acting
sc=../../build/bin/scener
python3 "$src/direct.py"
python3 -B "$src/faces.py"
"$sc" --reel "$src/verify.reel" --check
mkdir -p ../../build/video
out=$(mktemp -d ../../build/video/acting.XXXXXXXX)
for cut in pitch comparison argument expressions
do
  "$sc" --reel "$src/$cut.reel" --output "$out/$cut.mp4"
done
echo "$out"
```

Voice recording, phoneme alignment and hand contact with props remain separate passes.
