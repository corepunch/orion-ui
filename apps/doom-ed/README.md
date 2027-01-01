# Doom Editor

Doom-ED is now a native Orion application. It builds against the current split
Orion libraries and shared [3D math](../../orion/math/math3d.h), without a separate Doom-ED
checkout or nested UI dependency. Imported from `corepunch/doom-ed` commit
`0be92cd560120719a085a92854c6bcfffe70e679`. The root GPL-3.0 license applies.

## Build and run

From the Orion repository root:

```sh
git submodule update --init --recursive
make doom-ed
build/bin/doom-ed /path/to/hexen.wad
build/bin/doom-ed /path/to/hexen.wad --map MAP02 --3d
make doom-ed-test
```

## Game data

`make apps` also builds the editor. Pass one IWAD at launch. Map records are
decoded independently of the object catalog. A map with a BEHAVIOR lump after
BLOCKMAP has Hexen things and lines, including height, TID, special and five
arguments. Doom II and Strife use classic records with 16-bit special and tag.
Strife also has shorter wall texture and patch records.

The picker, inspector and preview share compiled definitions in
[doom2.def](profiles/doom2.def), [hexen.def](profiles/hexen.def) and
[strife.def](profiles/strife.def). Rebuild after editing GROUP or THING entries.
The selector recognizes Strife by SCRIPT00 or ENDSTRF, Hexen by BEHAVIOR and
otherwise uses Doom II. A standalone PWAD without its base resources may lack
sprites or textures. Object IDs were cross-checked against the
[Strife data](https://github.com/chocolate-doom/chocolate-doom/blob/master/src/strife/info.c)
and [actor mappings](https://github.com/ZDoom/gzdoom/blob/master/wadsrc/static/mapinfo/strife.txt).

Click a map in Project to open it. Tab switches between the map and a 3D
editing view with WASD and mouse capture. F5 [plays the map](#editing-and-play). Use Project → Save to store the map, spawn and resident Lua in an
[.orworld project](docs/worlds/project.md). Reopen with Project → Open using the same game resources.
The editor does not
write WADs, run ACS, simulate the original games or play Strife conversations.

Keep commercial files out of Git. The disc copies used for verification are
in ignored `local/discs/`. Check them there with
`shasum -a 256 -c ../../reference/discs.sha256`. The original discs contain
`DOOM2CD/DOOM2.WAD`, `HEXENCD/HEXEN.WAD` and `STRIFE1.WAD` respectively.
The historical manifest `reference/wads.sha256` records a different set of
files from the old checkout (Akbar30Bill/DOOM_wads,
`9b384dc68add3eb2f5eb7754654cafeeaea5103b`). The earlier local copy of
`hexen.wad` was removed.

## Editing and Play

The Inspector toolbar holds the tools and commands. They share one
[history](editor/history.c) of up to 100 steps for each map.

| Tool or command | Use |
| --- | --- |
| Room | Drag a rectangle. It snaps to the grid, joins rooms it touches and takes its space from a room it lies in. Overlapping another wall is refused. |
| Door | Click a wall with a room on each side, up to 128 units apart, or the opening between two rooms. A wide opening is narrowed with solid wall. |
| Delete, Backspace | Delete the selection. A room takes its objects with it, and a wall between two rooms joins them. Outside walls and needed corners stay. |
| Ctrl/Cmd+Z, Shift+Ctrl/Cmd+Z | Undo and redo, also in the 3D view. |
| F5 | Play or stop. |

In the 3D view a click paints and Alt+WASD changes heights and offsets.
[Play](editor/play.c) cannot edit. Walls and high steps stop the player, and E
opens doors, including locked ones. Stopping with Tab or F5 restores the map,
inventory and player. To keep harvests, meals and trees planted by
scripts, use the 3D view instead. Saving stops Play first. Monsters, lifts and
switches do not run.

## Resident dialogue

See the [world-building handbook](docs/worlds/index.md) and
[step-by-step Lua dialogue tutorial](docs/worlds/dialogue.md) in Russian.
Choose **Things → Place resident**, click the map, then use **Inspector → Dialogue…**.
Test the opening and apply it. Press Tab, approach the character and press E.
Pick a reply by number or click. Use **Orchard** to edit the
[orchard script](scripts/orchard.lua). A successful reply plants a map object.
Use **Harvest** on an apple tree to customize its yield. Save the world to keep the scripts, trees and inventory. See the [pie quest](docs/worlds/pie.md).
The [default script](scripts/resident.lua) is embedded at build time.

Press **1** or **2** to select food and **F** to eat. Edit the per-world
`use(item, fullness)` callback in **Project → Inventory Lua…**.
Set `hunger_seconds` (default 60) and `regrow_seconds` (default 120) in the same script. Zero pauses the corresponding timer. Saving a world preserves elapsed play time.
See the [inventory tutorial](docs/worlds/inventory.md).

## Gameplay Lua

Run from the repository root with the script explicitly selected.

```sh
make doom-ed
build/bin/doom-ed apps/doom-ed/local/discs/STRIFE1.WAD --3d --script apps/doom-ed/scripts/room.lua
```

[room.lua](scripts/room.lua) receives `enter_sector(index)` on initial entry
and sector transitions in the startup map. Indices start at zero. The only host
operation is `set_sector_light(index, level)` for that sector, with an integer
level from 0 to 255. Changes affect the in-memory map after a successful event.
Errors discard the pending change and disable the script. No Lua standard
libraries are opened. The runtime accepts text up to 32 KiB and limits the Lua
heap to 256 KiB and execution to 20,000 instructions per initialization or event.
These limits are for local prototypes. Treat downloaded scripts as untrusted.

`make DOOM_ED_LUA=0 doom-ed-test` builds and tests without the gameplay runtime.
Orion still uses its own Lua support. Run `make doom-ed-test` to restore defaults.

## Orion UI

The standalone editor uses Orion Classic with dark bevelled buttons and
square corners. Use `make doom-ed THEME_doom-ed=modern` for the standard
application theme. Run `make doom-ed` to return to Classic.


[Project](project.orion) binds a TableView to the transient `wad.maps` table.
The WAD directory supplies the marker names. Click a row or press Enter to
open it. Each map has its own window, camera and selection.

[Inspector](inspectors.orion) defines the mode toolbar and the vertex, line,
sector and thing forms. Select geometry on the map, edit a field and press
Enter or Tab to apply the value in memory. Wheel zooms around the pointer,
Ctrl-drag pans, and G changes grid spacing.

[Things](things.orion) supplies the palette and the type picker. Choose a
category and a tile to enter placement mode. Click empty space to place the
thing or drag an existing thing. The speaker opens the Sounds category.
The texture and flat palettes scroll independently.

## Verification

```sh
build/bin/doom-ed --check-wad /path/to/hexen.wad
build/bin/doom-ed /path/to/hexen.wad --offscreen --screenshot /tmp/editor.jpg
build/bin/doom-ed /path/to/hexen.wad --offscreen --3d --screenshot /tmp/preview.jpg
```

The test target exercises the WAD reader, valid and malformed imports through
the executable, and production geometry code alongside the historical suites.
`--check-wad` builds the spatial index and triangulates each map without a GPU.

Floor and ceiling tests check area, winding, coverage, world-space UVs, heights
and sky suppression. Cases include concave rooms, holes, nested islands, touching
and disconnected contours, and a 1,200-edge perimeter. Open fragments contribute
no area. Crossing boundaries fail triangulation.

To extend a room, split its wall at the ends of the new opening and close the
outline on the free side. The adjoining room inherits heights and materials.
Tests check shared wall segments, height changes and portal visibility.

The editor rebuilds an axis-aligned BSP over live sector bounds for point
queries after geometry changes. Small maps use a linear lookup. This keeps edits
independent of precomputed WAD nodes. From the camera sector, rendering and
picking visit adjacent sectors through open portals intersecting the frustum.

The WAD reader validates directory/lump bounds, record sizes and geometry
references. Backend GPU calls live in Orion's renderer; scene code uses its
`R_Gpu*` API. Routine diagnostics require `-DDOOM_ED_DEBUG=1`.

### Interactive checks with the reference Hexen WAD

1. Open MAP01. Check that the map, both texture palettes, Things, Project
   and Inspector are simultaneously visible. Scroll each palette.
2. Select a vertex at its visible center. Change X by one unit, press Enter
   and reselect it. Check the endpoints and five arguments of a nearby line.
   Switch from a two-sided line to a one-sided line and check the empty side.
3. Edit a sector light level and reselect it. Choose a thing, place it,
   change its type in the modal picker, then cancel a second type change.
4. Open MAP02 from Project. Verify that Inspector clears and that returning
   to MAP01 restores its selection. Use Tab, W and the mouse in 3D, then Tab
   back to the editor. Close the map and check that another map can open.

## Removing the old repository

The application source builds entirely from a standalone `orion-ui` checkout.
The original migration was made inside `~/Developer/mapview/ui`, whose `.git`
file referenced the parent's `.git/modules/ui`. Do not delete that parent until
all of the following have been verified on the machine holding those files:

1. Clone Orion **outside** `mapview` with `git clone --recurse-submodules
   https://github.com/corepunch/orion-ui.git ~/Developer/orion-ui` after the PR
   has merged. Do not use `git worktree`, `--shared`, or `--reference` here.
2. Preserve a separate backup of the entire old `mapview` directory, including
   hidden files, Git metadata, ignored resources and untracked maps. Record
   `git status --short --untracked-files=all` in both the parent and nested UI,
   and preserve any unpushed commits before retiring either repository.
3. Copy local WADs and local data from both old checkouts into the independent
   copy, preserving their relative paths. The conventional WAD destination is
   `apps/doom-ed/local/wads/`. Check copied files byte-for-byte (`cmp`) and use
   `reference/wads.sha256` for known reference WADs. Keep personal maps and
   other files too, even when they are absent from that reference manifest.
4. Confirm `git rev-parse --absolute-git-dir` is inside the new checkout and
   `git rev-parse --git-common-dir` resolves there too. Confirm no
   `objects/info/alternates` file references the old repository. Recursively
   check the initialized submodules as well.
5. From the new root run `make doom-ed doom-ed-test`, then `--check-wad` on
   the preserved Hexen IWAD. Launch the editor and verify map selection,
   vertex/sector editing, palettes, property inspectors and Tab/3D WASD/mouse
   navigation. Capture both views using the commands above.
6. Repeat launch and build with the old directory temporarily renamed and
   restore its name afterwards. Only retire it once the independent copy,
   verified resources and backup have all been confirmed.

A successful CI run verifies a fresh checkout and synthetic WAD imports; it
does not confirm preservation of files that exist only on your Mac. Retiring
the Doom-ED GitHub repository does not require deleting the local directory.
