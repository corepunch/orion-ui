# Editorial sets

These are original diagrammatic miniatures, not archival reconstructions. The workbench is an illustrative set, the computers simplify period silhouettes, and the opening Boston screen is blank for the title; `boston-live.blks` puts the remote speaker directly on the video wall as a scene-backed texture. The stylized stage presenter uses the stock Scener CAT biped scaffold with original costume, face, eyeglasses and gesture keys. No movie assets, role likeness scans, or game-derived geometry are used here.

| File | Camera | Use |
| --- | --- | --- |
| `garage.blks` | `Stage`, `Doorway`, `Workbench`, `BoardOverhead` | Track in to the work surface, then cut overhead to the exposed board and separate keyboard |
| `terminal.blks` | `Altair`, `AltairDetail`, `PC`, `PCDetail`, `Stage` | Cut from switches and status lights to the desktop and phosphor screen; `Stage` shows both |
| `mac.blks` | `Stage`, `Reveal`, `Detail`, `Screen` | Low dolly past the plinth lip, then cut to the desktop or overlapping windows |
| `boston.blks` | `Stage`, `AudienceAisle`, `Dais`, `VideoWall`, `StageReverse` | Wide stage, audience-eye approach, medium speaker, remote display, and reverse over the shoulder |

The cameras are 1920 × 1080; each settles at eight seconds. Camera movement holds past the last key. The sets use cool navy, workbench amber, and phosphor teal. The shots with tighter framing are for brief cutaways rather than title cards. The opening stage leaves its image wall blank for the title. In the live variant, the `Portrait` camera in `gates-feed.blks` follows shot time and renders into the physical screen.

Run `python3 apps/scener/scenes/infographics/jobs-gates/sets/build_sets.py` from the Orion UI root to regenerate the four XML sets and their presenter prefab. This script authors geometry only. Render the picture entirely in Scener. For example, with the deployed binary:

```sh
scener --render "$PWD/apps/scener/scenes/infographics/jobs-gates/sets/garage.blks" \
  --camera Workbench --time 4 --format png --output-dir /tmp/jobs-set-review
```

## Character bases

`presenter.blk` uses the leaner [Kit](../../../../prefabs/characters/rivals/kit.blk) silhouette, whose torso and arms are calibrated from Ecstatica II Joe. `gates.blk` uses the rounder torso and shoulder line of [Otto](../../../../prefabs/characters/rivals/otto.blk), based on the fuller Ecstatica II villager. The first presenter used the generic CAT biped and added separate shoulder masses without matching an actor; do not use that approach. The generator preserves the calibrated shoulder attachments, torso volumes, limb proportions, and soles. Head geometry and facial accessories are scaled to 90% about the existing neck attachment. The portraits and Boston feed use these same assets. Audience silhouettes are abstract set dressing.
