# Jamsheet on Apple TV

Build from the repository root with Make and the Apple TV SDK. The device
bundle targets tvOS 16 or later and uses `com.orion.groove`. Both build
commands work without a connected device or a running simulator.

```sh
make tvos
make tvos-simulator
```

Bundles are in `build/tvos/<SDK>-<ARCH>/groove/groove.app`. To launch with
an installed tvOS runtime, run `make tvos-run DEVICE=<UDID>` with the
simulator identifier. The desktop preview below needs no tvOS runtime.

## Make a song with the remote

The timeline opens on track 1, bar 1. The green cursor shows one step on the
selected channel. It expands to the full block when you edit it and turns red
if a placement is blocked. The mark under the ruler shows the precise beat.
Directional clicks and swipes move the cursor. Hold a direction to keep moving.
Focus stops at the edge of a menu or sound list. Select activates the focused
item when you release the clickpad. Play/Pause controls playback throughout
the editor, including while you position or resize a block.

The top row groups command icons, tempo and playback. The four red lights mark
the beat. The large bar number follows playback while playing and the cursor
while paused. The clock shows elapsed and total time, and the two meters show
the left and right output levels.

The strip beneath the icons names the focused command or what Select will do
next. For example, choose Copy on a block and the strip changes to “Paste riff”
while you position the copy. Press Select to paste or Back to cancel.

1. Select an empty beat. Left and Right audition sounds. Up and Down change
   instrument families. Each family remembers the last sound you tried.
2. Select a sound to see its length on the timeline. Move the outline to the
   desired track and beat. Select again to place it. Back cancels the placement.
   If a block would overlap another or extend past the song limit, choose another
   position.
3. Press Play/Pause to hear the song. Move down to another track and add a
   second sound. The mixer keeps playing during edits.
4. Select a block to move, resize, copy or delete it. Copies retain the block's
   length and gain. Move and resize take effect when confirmed. Back cancels.
5. Press Back from the grid or Up from track 1 to reach the top bar.
   Use Step to move by bar, beat or quarter beat. Play here starts at the
   cursor. Track provides mute,
   solo and an extra lane when one is free. Tempo changes by one with Left and
   Right or ten with Up and Down. Select applies the change.
6. Choose Songs to save, open, start fresh or try one of the three demos.
   Replacing a saved song and discarding unsaved edits require confirmation.
   From the top bar, Down returns to the timeline and Back returns to tvOS.
   Returning to the top bar restores the last focused command.

## Storage and platform support

Save explicitly before leaving. The five numbered slots store arrangements
made from the bundled library in local preferences. Each slot is limited to
64 KiB. Jamsheet checks the project before replacing an existing slot. The
temporary project file is removed after the operation. Recordings, external
file import, media export and sharing are unavailable in the TV editor.

## Desktop verification

Run the same form and editor on the desktop with the ordinary Groove binary.
Arrow keys, Return, Escape and Space correspond to directions, Select, Back
and Play/Pause. Desktop slots are ordinary projects under `TV Songs` in the
application settings directory. The desktop preview does not access Apple TV
preferences.

```sh
make build/bin/groove
build/bin/groove --tv --demo
```

The Groove tests drive the editor through Orion accelerators. On Apple TV,
also verify swipe and click direction, sustained presses, native Back from
the command row, safe margins, sound output and reopening a saved song after
a relaunch. Open Control Center while holding a direction or Select and check
that navigation stops and the pending Select is cancelled.

## App Store captures

The [capture driver](../../../tools/groove_audio/tv/README.md) plays Victory
Lights in the desktop TV editor. It drives the same remote commands and records
the mixer in sync with the timeline. Use it to reproduce localized 1080p store
screenshots and previews.
