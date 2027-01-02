# The character plugin

`plugins/models/character` is Scener's native character builder. It reads an XML specification and its JPEG drawing, builds the body, clothes, head and accessories, and paints one RGB atlas shared by the body and accessories. The native tools also create and check specifications, build the shared body, and export GLB files; the retired Python tools are used only by the pinned regression runner.
The plugin supplies a skinned character with idle, walk, run, jump and jump-running clips. Each clip carries timed
translation and rotation tracks for every joint, using the full pose sequence authored by Harbor District.

The **Character** command panel opens the specification and its JPEG drawing. Front, side and back head/body points, arm stations and single-axis guides can be dragged on the drawing. A drag changes only the in-memory draft. On release the panel rebuilds a live preview through a transient host override; it does not write the XML or copy the drawing. **Save** checks that the original file is unchanged, validates the complete specification and atomically replaces the XML. If the rebuild fails, it restores the prior bytes. **Discard** reloads the file. Unsaved points remain visible when focus or selection changes, and the panel asks before changing documents or models. Preview overrides are tied to the exact model and cleared on discard, save, document switch or page destruction.

```xml
<model name="guard" plugin="character" characters="../characters" character="NAME"/>
```

| Attribute | |
|---|---|
| `characters` | `pack:ID/VERSION` or folder of `NAME.xml` and `NAME.jpg`, `characters` beside the scene by default |
| `character` | `NAME` |
| `atlas` | square texture width in pixels, `256` (default) or `512` |
| `body` | the common body, `../build/characters/base.bin` beside that folder by default |

## Installed character packs

Open **Tools → Asset Browser**. Select a character and choose **Install from Drive**
to download [Harbor District v1](https://drive.google.com/file/d/1PULgjnKwWUdhOtQGdR7kafbWezM5HsHt/view).
Anyone with the link can download this archive. No Google account or API key
is required. Select an installed character to preview its turnaround drawing.
With a scene open, double-click the row or choose **Add to Scene**. The character
is selected at the origin. Move it as needed and save the scene normally.

The standalone Mac app includes the native `scener-pack` executable beside Scener.
The Asset Browser needs no Python installation or shell tools. It checks `SCENER_PACK_INBOX`
and then Downloads for the named archive before downloading it. The SHA-256
pinned in the helper applies to all three sources. The equivalent CLI command is

```sh
build/bin/scener-pack fetch pack:harbor-district/1
```

For another trusted local pack, run `build/bin/scener-pack install FILE`
and choose **Refresh**. The browser discovers installed packs by manifest.
Only Harbor District v1 is in the downloadable catalog. A saved model uses a
versioned reference, so other users need that version installed.

```xml
<model name="guard" plugin="character" characters="pack:harbor-district/1" character="Nico"/>
```

The model and Character panel resolve this to
`~/Library/Application Support/Scener/Assets/harbor-district/1/characters`.
Set `SCENER_ASSET_ROOT` to an absolute library directory to override the root
for both installation and Scener. The pack works offline. Versions are positive
integers and install side by side. Installation refuses to overwrite an existing
version. **Save edits the installed XML for every scene using that version.**
For independent edits use a separate working library. Drive keeps the published
archive unchanged.

### Publishing

The authoring script uses Python and validates its output with `build/bin/scener-pack` from `make scener`. It stays outside the distributed app.
After the [native character build](native-character-base.md), run from Orion UI
with `BASEMESH` set to the external authoring checkout. Pick a fresh version
and output filename for each release.

```sh
python3 apps/scener/tools/character/pack.py build "$BASEMESH" harbor-district 1 "$HOME/Downloads/harbor-district-1.scenerpack"
```

The ZIP includes only top-level character XML/JPEG pairs, the shared
`build/characters/base.bin` and a format 1 manifest with SHA-256 hashes.
Keep the archive and source art outside Orion UI. Share only approved release archives.
Verify the remote checksum and record the version with the consuming project.
The pack contains editable drawings, specifications and animation data. Anyone
with public download access receives all of these files.

## Native layout

The common body file holds the bare garments, skeleton, takes and generic profile data. The default `body` path is resolved from the scene as `build/characters/base.bin`; `characters` defaults to a `characters` folder beside the scene. The native base builder writes this file. Generated body files stay outside Git.

| File | Holds | In basemesh's `tools/characters` |
|---|---|---|
| `character.h` | the types and functions of all pieces | |
| `spec_xml.h`, `spec.h` | the specification `NAME.xml` and everything that can be wrong with it | `specs.py` |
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

Specifications and drawings live in the local character folder. No name or size of a character belongs in this code.

## Working folder

The Harbor District cast lives outside Git in `~/Documents/HarborCharacters`. Nothing there has history, so back it up yourself.

| Folder | Holds |
|---|---|
| `characters/` | sources: `NAME.xml`, `NAME.jpg`, prompts and studies |
| `build/characters/base.bin` | the common body, where the plugin looks for it by default |
| `build/meshes/NAME/` | `NAME.glb` with its review pages and build stamp |
| `build/packs/` | animated packs that the Harbor District build picks up |

`make -j4 character-meshes` rebuilds the meshes whose specification, drawing, common body or tools changed. Set `CHARACTER_HOME` to use another folder; its path may not contain spaces. Scenes can set `characters` to the absolute path of `characters/`.

The root element is `<character>`. Named child elements represent fields. An element without a type holds an object. Scalar types are `string`, `number`, `bool` and `null`. A `vector` holds space-separated numbers. An `array` holds ordered `item` elements. The native editor and draft tools write the same format. Review reports remain JSON.

Use one influence on rigid parts and up to four per vertex across the entire character. GLBs store joint indices and weights as four unsigned bytes each. Only the weights are normalized. The exporter distributes rounding remainders so the four bytes sum to 255. The review command verifies these fields on the exported mesh.

## Native authoring and exports

Build the native tools with the Make targets `character-draft`, `character-rig`, `character-export`, and `character-measurements`. The draft CLI is:

```sh
build/bin/character_draft --characters DIR new NAME DRAWING.jpg [--height H] [--like NAME]
build/bin/character_draft --characters DIR fill NAME
build/bin/character_draft --characters DIR proof NAME [--out DIR]
build/bin/character_draft --characters DIR accept NAME
build/bin/character_check --characters DIR --body BASE --out REPORT_DIR NAME [NAME ...]
build/bin/character_export --characters DIR --body BASE --out EXPORT_DIR NAME [NAME ...]
```

`new` creates an unchecked draft and proof pages. `fill` adds suggested points and paint hints. `proof` makes six annotated PNG pages and a TSV point list. `accept` validates the full specification and drawing digest before atomically saving; invalid or partial drafts remain unaccepted. The editor uses the same native specification rules and saves explicitly.

For body generation, use the `character-base` target with the Harbor District pose, fit, portrait, layout and character inputs configured. The `character_rig` executable reads those inputs and writes the shared body file. The model plugin reads it relative to the scene and builds the requested character at atlas size 256 or 512.

## Regression coverage

The Python implementation is retained at one pinned Git revision for tests only. `run_character_reference.py` extracts that code into a private temporary directory, copies fixture inputs there, rebuilds the Python base there and removes the temporary tree on exit. It never writes to the source `characters` folder or the existing build output. From the Basemesh checkout, run:

```sh
python UI/apps/scener/tests/run_character_reference.py --basemesh . characters
python UI/apps/scener/tests/run_character_reference.py --basemesh . body all
python UI/apps/scener/tests/run_character_reference.py --basemesh . measurements all
python UI/apps/scener/tests/run_character_reference.py --basemesh . draft
python UI/apps/scener/tests/run_character_reference.py --basemesh . checks
python UI/apps/scener/tests/run_character_reference.py --basemesh . panel
python UI/apps/scener/tests/run_character_reference.py --basemesh . golden
```

`body all` compares all native build steps, including painted atlas pixels at both resolutions, for the published cast. The `draft` suite compares native fill, suggestions, proof pages and acceptance with the pinned reference. `golden` checks the native hand-relief bake at 256 and 512. The runner also offers `benchmark` for the stage 5c benchmark.

Stage 5d supplies the animation clips from the native base and verifies their timing and tracks. Stage 5e's native checks cover specification points, silhouettes, close-up and proof pages, stated-measurement exceptions, marks, mesh and animation integrity, skin weights, UVs, texture stretch and color likeness. Stage 5f is the Character editor described above. Stage 5g provides native draft, fill, proof and accept commands. Stage 5h exports skinned GLB with texture and clips and includes the review/read-back workflow. The native plugin path has no runtime dependency on the retired Python modules.

## Final regression result

The pinned reference is commit `8fd2709c8f583c8ab24c112a125a2cdd0be0eeb4`. The final `body all` run compared 16,781,147 values across all 16 characters and reported zero differing characters, including the 256 and 512 atlas checks. The native hand-relief arrays also match Python exactly at both sizes for the `suit-blue` and `blazer` profiles: 3,456 values with 704 NaNs at 256, and 13,824 values with 3,972 NaNs at 512. The base format includes generic hand source/layout data; the per-character build contains no character-specific constants.

## Full HD crowd benchmark

On an Apple M1 with 8 GiB of unified memory, 16 walking characters left
ample room for a 60 FPS target. With 100 characters, one of six timed
intervals fell below 60 FPS. These figures measure offscreen rendering
throughput. They exclude editor UI, display presentation and image encoding.

| Walking characters | Median FPS | Range of interval FPS | Peak process footprint, runs A / B (MB) |
| ---: | ---: | ---: | ---: |
| 0 | 405.9 | 347.0–411.0 | 90 / 91 |
| 16 | 271.0 | 258.9–273.5 | 125 / 118 |
| 100 | 64.7 | 59.5–66.2 | 194 / 192 |

The release build used `-O2` and Apple OpenGL over Metal. All scenes used
the same floor, camera and two point lights with stencil shadows enabled.
The 16 distinct GLBs played staggered walk cycles on a 90 cm grid. The
10 × 10 grid reused those assets. The output was 1920 × 1080 with
`--supersample 1 --ssao`. Scener used a 960 × 540 SSAO depth buffer.

A temporary timing loop reused the screenshot framebuffer and advanced
animation by 1/60 s per frame. It flushed each frame and waited for GPU
completion every eight frames and at each interval boundary. Each process
warmed up for one second before three two-second intervals. Run A tested
0, 16 and 100 characters in order. Run B reversed that order. The macOS
`footprint` tool reported the process peak during a separate four-second
rendering interval after the timing samples.

## Stage 5c benchmark

The pinned runner accepts `benchmark` to run the stage 5c comparison from a temporary reference tree. Use `--smoke` with the benchmark script for a single-character warm-up.

Each implementation builds the published characters serially in a fresh process, releasing each model before
starting the next one. Totals include process startup and imports. Peak RSS covers the whole worker.
C uses the prepared native `base.bin`. The pinned Python reference prepares its own base and uses temporary image files.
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
