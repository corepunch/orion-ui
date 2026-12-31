# Third-party prototype artwork

The retained `RESTPOSE.png` and optional historical PNG atlases contain
Microsoft Clippit (Clippy), the Microsoft Office Assistant. Character artwork
and animation data belong to Microsoft and are not relicensed under Orion's
software license.

Source: `third-party/clippitMS/CLIPPIT.ACS` as preserved in
https://github.com/Dimava/codex-clippy . The extraction's frame order and images
were repacked with `tools/import_assistant_clippy.py`; no extractor source code
is included. The preservation repository explicitly does not grant rights to
Microsoft artwork. This attribution is provenance, not a redistribution license.

Only `RESTPOSE.png` is retained for the original HTML design mockups. The
historical animation catalog (`../../animations.lua`) remains a metadata-only
fixture: tests compare its clip names with the four original skinned `.mdl`
models that Ledger actually ships, without loading the PNG atlases.

The full PNG sheets are optional historical reference material kept outside
Git. To regenerate an authorized local reference pack (without downloading
anything or changing tracked test fixtures), run:

```sh
python3 tools/import_assistant_clippy.py /path/to/codex-clippy --output /path/to/reference-pack
```

This produces its own `animations.lua` and `assets/clippy/*.png` in the external
output directory. No such output is required by the Ledger tests or runtime.
