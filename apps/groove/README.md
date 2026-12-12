# Building Jamsheet

The default Make build does not require `third_party/shine/`. WAV, M4A (AAC),
and MP4 export remain available through their existing backends. MP3 import
uses minimp3 and is independent of Shine.

MP3 export is optional. With `third_party/shine/` present, define
`GROOVE_USE_SHINE` (`-DGROOVE_USE_SHINE`) to compile the encoder and expose
MP3 in the export dialog:

```sh
make -B build/bin/groove GROOVE_USE_SHINE=1
```

Use `GROOVE_USE_SHINE=0` to build without it. Pass `-B` when switching this
option so Make rebuilds outputs compiled with the previous flags.
The same option is accepted by `packaging/ipad/build.mk`.

The committed Xcode project and its generator define `GROOVE_USE_SHINE` for
both macOS and iPadOS, including Xcode Cloud builds. GitHub Actions also
enables it for builds, tests, and release packages. These builds require the
vendored Shine folder. To build without Shine in Xcode, remove the definition
from the project's **Preprocessor Macros** setting. See
[the Xcode instructions](../../tools/xcode/README.md).

Shine's upstream revision, license, and local changes are documented in
`third_party/shine/README.orion.md` when that optional folder is present.

## Song sharing

**Share Song…** opens the system share sheet with an MP3. With a sharing
host configured, it can also create an unlisted browser listening link
and optionally include the editable project. See [hosting and verification](docs/share-links.md).

## Sound library

All built-in sounds are free to audition and use in songs. Drag any sound
from the library onto a compatible track.

## Apple release checks

Use the `groove-macos` and universal iOS `groove-ipad` schemes from the linked Xcode
instructions. Test the exact signed builds that will be uploaded.

- On iPhone, check that the toolbar sits inside the safe area in both orientations.
  In portrait, verify that the timeline and sample library share the screen.
  In landscape, select Samples, hold a card, and drag it onto a track after the
  Timeline tab opens. Rotate back and verify the clip and sample filter.
- On iPad, save a named song, reopen it from My Songs, and verify that Save
  updates the same song. Export a project copy to Files, import it, and save
  it to My Songs. Test with the onscreen keyboard in both orientations.
- On macOS, open and save songs in a folder outside the app sandbox using
  the native dialogs. Check the window close button and Command-Q with edits.
- On both platforms, cancel a switch away from an edited song, then save and
  switch. Reopen a project with an embedded recording and verify audio and
  video export. On iPad, also verify the microphone and Photos permission flows.
