# Native character base generation

Scener writes the shared character body store directly in C. The generator reads
Harbor District's male pose plist, generic fit model inputs, profile charts and
the selected character specification. The first published character, Nico
(order 0), supplies the specimen frame used by the shared base. No Python base
store is an input to generation.

Prepare the generic inputs from the BaseMesh checkout with its cached Python
environment:

```sh
uv run --offline --no-project --python 3.14 --with-requirements requirements.txt \
  python -B -m src.harbor_district.build --out build/harbor-district \
  --character-fit-inputs
```

The exporter reads the first published character's configured garment profile,
style and hem fit and emits layouts for every configured garment profile. It
writes `character-fit-inputs/male/poses.plist`, fit models and profile inputs.
Keep each profile layout's face list in the original skin-part order; hand
relief baking depends on that raster order.

From the UI checkout, build the shared base with the explicit source paths:

```sh
make character-base \
  CHARACTER_POSES=/path/to/build/harbor-district/male/poses.plist \
  CHARACTER_FIT_INPUTS=/path/to/build/harbor-district/character-fit-inputs \
  CHARACTER_PORTRAIT=/path/to/build/harbor-district/character-fit-inputs/profiles/suit-blue/portrait.plist \
  CHARACTER_LAYOUT=/path/to/build/harbor-district/character-fit-inputs/profiles/suit-blue/layout.plist \
  CHARACTER_DIR=/path/to/characters CHARACTER_NAME=Nico \
  CHARACTER_BASE_OUT=build/characters/base-native-generated.bin
```

The generated store has 244 arrays. Compared with the retained Python reference,
243 arrays are byte-identical, including all clips, fit records, topology,
anchors, head fields, both profile hand atlases and mesh shade. `mesh.chart` has
intermediate UV differences. Exporting all 16 characters from each base with
the same C `character_export` produced byte-identical GLBs, including embedded
PNG images, mesh data and animation data. This keeps the native output check on
the deliverable Scener consumes rather than extending the atlas intermediates.

The final native acceptance base is generated at
`build/characters/base-native-generated.bin`; it is a local build artifact and
is not tracked in Git. `make character-base-check` uses the same generation
inputs and validates the store without needing a reference file. Separate
processes with the same inputs produced identical output bytes. A native
16-character serial 256-pixel build took 29.31 seconds of summed per-character
builder time and peaked at 182.45 MiB RSS on the development host; this does
not measure simultaneous crowd frame time.
