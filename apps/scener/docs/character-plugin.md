# The character plugin

`models/character` is basemesh's character tool, being ported from Python piece by piece. It builds the body, the clothes,
the head and everything worn from a specification and its drawing. It lays out UVs and paints one RGB atlas shared by the body and accessories.
The plugin supplies a static skinned character. It does not supply animation clips yet.

```xml
<model name="guard" plugin="character" characters="../characters" character="NAME"/>
```

| Attribute | |
|---|---|
| `characters` | folder of `NAME.json` and `NAME.jpg`, `characters` beside the scene by default |
| `character` | `NAME` |
| `atlas` | square texture width in pixels, `256` (default) or `512` |
| `body` | the common body, `../build/characters/base.bin` beside that folder by default |

basemesh writes the common body with `python -m tools.characters base`. It holds the bare garments, the skeleton and the
takes. They are private: keep the file out of git.

| File | Holds | In basemesh's `tools/characters` |
|---|---|---|
| `character.h` | the types and functions of all pieces | |
| `json.h`, `spec.h` | the specification `NAME.json` and everything that can be wrong with it | `specs.py` |
| `jpeg.h`, `sheet.h` | the drawing `NAME.jpg`, its figures and heads, without the paper | `sheets.py`, without colours |
| `drawing.h` | lengths and widths of the drawn figure | `measurements.py` |
| `outline.h` | what the drawing shows at one height | the drawn half of `silhouettes.py` |
| `body.h` | the types and functions of everything below | |
| `mesh.h` | the common body, the skeleton, turning and welding | `bodyfile.py`, `rig.py` |
| `picture.h` | colours of the drawing, with covers and gaps filled | the rest of `sheets.py` |
| `sections.h` | trunk and arms inside the drawing | `sections.py` |
| `cuts.h`, `portrait.h` | the cut of the garment, the face on the base head | `cuts.py`, `landmarks.py` |
| `skull.h`, `ears.h` | the drawn head, the skin behind the ears | `skull.py`, `ears.py` |
| `yoke.h`, `torso.h` | the loops of chest and shoulders, neck and arms, the stance | `yoke.py`, `torso.py` |
| `fitting.h`, `follow.h` | bone lengths and build, then every ring to the outline | `fitting.py`, `outline.py` |
| `limbs.h`, `crown.h`, `relax.h` | initial charts, crown and UV relaxation | `pixel_uv.py`, `landmarks.py`, `chart_relax.py` |
| `stand.h`, `canvas.h` | alignment with the drawing and atlas rasterization | `sheets.py`, `garments.py` |
| `clothes.h`, `faces.h`, `swatches.h` | clothing, faces and accessory colours | `garments.py`, `heads.py`, `accessories.py` |
| `wear.h`, `hair.h` | worn objects, curls, buns and tresses | `accessories.py`, `hair.py` |
| `make.h` | all steps in order | `export.py` |
| `model_character.c` | the plugin: joints and parts for Scener | |

Specifications and drawings stay in basemesh. No name or size of a character belongs in this code.

## Agreeing with Python

Until the port is complete, Python is the reference, to the last digit that matters:

- Pillow decides the colours. libjpeg enlarges chroma in another way since version 7, so `jpeg.h` does it itself.
- `character.h` switches off fused multiply-add. It rounds once where Python rounds twice, which moves a height that
  falls on a row to the row beside it.
- `nearbyint` is Python's `round`: halves go to the even number.

```sh
cd BASEMESH
python UI/apps/scener/tests/test_character_measurements.py
```

compares every number for every character, again with randomly moved points and stated measurements, and the messages
about several hundred broken specifications. It also reads damaged files with the address and undefined-behaviour
sanitizers on. `spec`, `sheet` or `drawing` as an argument tests the pieces up to there.

`test_character_body.py` compares the body. `record` first saves what Python has after every step; then a step starts from
Python's result before it, and `all` runs the whole way. Run `clothes`, `faces` and `swatches` separately to compare
pixels at both resolutions on identical Python charts. Small geometry differences can move a relaxed chart by several
texels. For the complete build, `all` compares chart strain and samples colour on corresponding triangles at both
resolutions. It allows up to 25% more strain, a mean difference of four colour levels per group and 3 mm for curl tips.

```sh
python -m tools.characters base
python UI/apps/scener/tests/test_character_body.py record
python UI/apps/scener/tests/test_character_body.py all
python UI/apps/scener/tests/test_character_body.py damaged
```

`damaged` runs hundreds of broken specifications and body files. All of it runs with sanitizers and with junk in fresh
memory: Scener builds many characters in one process, and memory that only happens to be empty in a small test is not there.

## Stage 5c benchmark

From the BaseMesh checkout, with its Python dependencies and an up-to-date common body, run
`python -B UI/apps/scener/tests/benchmark_character.py` with UI replaced by the Orion checkout path.
Use `--smoke` for the first character only. Set `BASEMESH` to the checkout path when running
`test_plugins.py` to check the full cast in Scener at both atlas sizes.

Each implementation builds the published characters serially in a fresh process, releasing each model before
starting the next one. Totals include process startup and imports. Peak RSS covers the whole worker.
C uses the prepared `base.bin`. Python prepares its base from source and uses temporary image files.
Neither run includes compilation, generating the shared binary, rendering, writing GLB or painting a 512 master.

One run on an Apple M1 with 8 GiB, Python 3.14 and C compiled with `-O2`, at 256 × 256 pixels:

| 16 characters | Wall time | Peak RSS |
|---|---:|---:|
| Scener C | 25.049 s | 177.67 MiB |
| BaseMesh Python | 204.323 s | 777.11 MiB |

| Character | C (s) | Python (s) |
|---|---:|---:|
| Nico | 1.8701 | 10.2718 |
| Marcus | 1.6354 | 8.6299 |
| Stan | 1.5512 | 9.0614 |
| Adrian | 1.6171 | 8.5316 |
| Wade | 1.5097 | 8.5103 |
| Jay | 1.4524 | 9.1891 |
| Leon | 1.4050 | 20.4243 |
| Sam | 1.6662 | 22.6175 |
| Skater | 1.5555 | 14.3029 |
| Jersey | 1.4409 | 8.5877 |
| Hawaiian | 1.7013 | 20.5979 |
| Plaid | 1.5907 | 24.3320 |
| Photographer | 1.4604 | 13.9705 |
| Suit | 1.4360 | 8.6528 |
| Punk | 1.5277 | 7.8070 |
| Worker | 1.3969 | 8.1467 |
