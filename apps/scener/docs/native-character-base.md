# Native character base generation

Scener writes the shared character body store directly in C. The generator reads
Harbor District's male pose plist, generic fit model inputs, profile charts and
the selected character specification. The first published character, Nico
(order 0), supplies the specimen frame used by the shared base. No Python base
store is an input to generation.

Run these commands from BaseMesh with the macOS Swift and C toolchain and a
matching UI checkout selected by `SCENER_UI_ROOT`.

```sh
make scener-character-base
make scener-character-build-all
make -j2 scener-character-test
```

The test builds in a temporary directory with Python and uv blocked on PATH.
It checks each published GLB, the rig against the imported FBX motion data and
the structure of the shared base.

Keep the private artwork under BaseMesh's `.local/harbor-district/` outside Git.
Restore `animations/male/mixamo` or run `make scener-motions ARCHIVE=/path/to/motions.zip`.
Restore `scener-patterns-<profile>.plist` for each primary profile. These masters
contain garment fits, UV layouts in skin-part order and portrait calibration.
They are independent of character drawings and motion tracks. To import a new
master from an existing wardrobe export, run
`make scener-patterns-import FITS=/path/to/character-fit-inputs SCENER_FIT_PROFILE=suit-blue`.
The importer refuses to overwrite an existing master. Creating new patterns from
Harbor District recipes still requires the separate Python wardrobe pipeline.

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
