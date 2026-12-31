# Ecstatica II motion review

Four original actors with decoded action commands, portable Scener scenes and reproducible native GIF/MP4 previews. Each sample contains 25 frames at 640×640, sampled at 24 fps over one normalized second. These are experimental reconstructed motions, not game-runtime playback: timing, root travel and some commands remain unimplemented. Each actor's conversion report lists omitted commands and unmapped parts.

| Actor / action | Portable scene |
|---|---|
| Joe — stherorun (8) | [Run](joe-run/scenes/motion.blks) |
| Fuller villager — vilwalk2 (958) | [Walk](full-villager-walk/scenes/motion.blks) |
| Slender villager — vilwalk3 (960) | [Walk](slender-villager-walk/scenes/motion.blks) |
| Goblin — gobswingfr (344) | [Swing](goblin-swing/scenes/motion.blks) |

The original GIFs, MP4s and posters are retained in the external Scener review archive. Scene, prefab, source/action JSON and conversion metadata remain versioned in Git.

## Reproduce

The checked-in scenes can be rendered directly from the repository root, without a new ISO import. Keep captures outside the source tree:

```sh
for name in joe-run full-villager-walk slender-villager-walk goblin-swing; do
  out="/tmp/scener-motion-review/$name"
  mkdir -p "$out/frames"
  scene="apps/scener/imports/animation-review/$name/scenes/motion.blks"
  scener --render "$scene" --camera Standing --frames 0:1:24 \
    --size 640x640 --format png --output-dir "$out/frames"
  swift apps/scener/tools/frames_to_gif.swift "$out/frames" Standing 24 "$out/motion.gif"
  scener --render "$scene" --camera Standing --frames 0:1:24 \
    --size 640x640 --output "$out/motion.mp4"
done
```

To reconstruct the portable samples and raw frames from the full local ISO import instead:

```sh
python3 tools/ecstatica/render_review.py \
  apps/scener/imports/ecstatica/ecstatica2 /tmp/e2-review \
  --scener "$HOME/.local/bin/scener" --frames /tmp/e2-review-frames
for name in joe-run full-villager-walk slender-villager-walk goblin-swing; do
  swift apps/scener/tools/frames_to_gif.swift \
    /tmp/e2-review-frames/$name Standing 24 /tmp/e2-review/$name/motion.gif
done
```

For an MP4, render the scene straight to video instead of encoding frames:
`scener --render SCENE --camera Standing --frames 0:END:24 --output motion.mp4`.

The output sample folders must be new; the renderer refuses to overwrite an existing sample. The scene, original action JSON, source actor JSON and conversion details are stored with every preview. No ISO is included.
