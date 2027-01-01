# The character plugin

`models/character` is basemesh's character tool, being ported from Python piece by piece. It does not build a model yet:
there is no `model_character.c`, so `make models` leaves it out. What exists reads a character and measures it.

| File | Holds | In basemesh's `tools/characters` |
|---|---|---|
| `character.h` | the types and functions of all pieces | |
| `json.h`, `spec.h` | the specification `NAME.json` and everything that can be wrong with it | `specs.py` |
| `jpeg.h`, `sheet.h` | the drawing `NAME.jpg`, its figures and heads, without the paper | `sheets.py`, without colours |
| `drawing.h` | lengths and widths of the drawn figure | `measurements.py` |
| `outline.h` | what the drawing shows at one height | the drawn half of `silhouettes.py` |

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
