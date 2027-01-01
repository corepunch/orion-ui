# The character plugin

`models/character` is basemesh's character tool, being ported from Python piece by piece. It builds the body, the clothes,
the head and everything worn from a specification and its drawing. It has no texture and no clips yet, so characters
stand in one clay colour.

```xml
<model name="guard" plugin="character" characters="../characters" character="NAME"/>
```

| Attribute | |
|---|---|
| `characters` | folder of `NAME.json` and `NAME.jpg`, `characters` beside the scene by default |
| `character` | `NAME` |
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
Python's result before it, and `all` runs the whole way. Curls are the one exception in `all`: how far they rise depends on
the chart, which is not laid out yet.

```sh
python -m tools.characters base
python UI/apps/scener/tests/test_character_body.py record
python UI/apps/scener/tests/test_character_body.py all
python UI/apps/scener/tests/test_character_body.py damaged
```

`damaged` runs hundreds of broken specifications and body files. All of it runs with sanitizers and with junk in fresh
memory: Scener builds many characters in one process, and memory that only happens to be empty in a small test is not there.
