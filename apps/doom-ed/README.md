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
build/bin/doom-ed /path/to/hexen.wad --map MAP02 --plan
make doom-ed-test
```

## Game data

`make apps` also builds the editor. Pass one IWAD at launch. Map records are
decoded independently of the object catalog. A map with a BEHAVIOR lump after
BLOCKMAP has Hexen things and lines, including height, TID, special and five
arguments. Doom II and Strife use classic records with 16-bit special and tag.
Strife also has shorter wall texture and patch records.

The item list, settings and 3D views share compiled definitions in
[doom2.def](profiles/doom2.def), [hexen.def](profiles/hexen.def) and
[strife.def](profiles/strife.def). Rebuild after editing GROUP or THING entries.
The selector recognizes Strife by SCRIPT00 or ENDSTRF, Hexen by BEHAVIOR and
otherwise uses Doom II. A standalone PWAD without its base resources may lack
sprites or textures. Object IDs were cross-checked against the
[Strife data](https://github.com/chocolate-doom/chocolate-doom/blob/master/src/strife/info.c)
and [actor mappings](https://github.com/ZDoom/gzdoom/blob/master/wadsrc/static/mapinfo/strife.txt).

File → Open Game Map… opens a map, and File → New World starts an empty one. [Build and
Plan](#build-plan-and-play) edit it, and F5 plays it. File → Save stores the map,
start and resident Lua in an [.orworld project](docs/worlds/project.md). Reopen
it with File → Open World… using the same game resources. The editor does not
write WADs, run ACS, simulate the original games or play Strife conversations.

Keep commercial files out of Git. The disc copies used for verification are
in ignored `local/discs/`. Check them there with
`shasum -a 256 -c ../../reference/discs.sha256`. The original discs contain
`DOOM2CD/DOOM2.WAD`, `HEXENCD/HEXEN.WAD` and `STRIFE1.WAD` respectively.
The historical manifest `reference/wads.sha256` records a different set of
files from the old checkout (Akbar30Bill/DOOM_wads,
`9b384dc68add3eb2f5eb7754654cafeeaea5103b`). The earlier local copy of
`hexen.wad` was removed.

## Build, Plan and Play

Every world is a window of its own. It fills the workspace until Window → Restore
or Maximize puts worlds side by side. The toolbar holds the three views, and the
[nine slots](editor/items.c) at the bottom hold what a click does.

| View | Use |
| --- | --- |
| Build | Walk through the world and change what the crosshair points at. Click to look around, Esc to free the mouse. |
| Plan | Draw rooms and doors and move objects from above. The item list is docked on the left and the Inspector of the selected object on the right. The View menu hides either one. Tab switches between Plan and Build. |
| Play | Try the world with F5. Walls, steps and doors work. Tab or F5 stops. |

| Key or button | Use |
| --- | --- |
| 1 to 9 | Take the item in that slot. The same key puts it away. |
| E | Choose from all items. Press a number over an item to put it in that slot. |
| Click | Use the item: cover a wall or floor, put an object down, make a door. With an empty hand, open the settings. |
| Right click | Settings of a room, wall, corner or object: the Inspector in Plan, a popup in Build. |
| Scroll in Build | Raise or lower a floor or ceiling, slide a wall picture, turn an object. Hold Shift to slide the picture sideways. |
| Delete | Remove the selected object in Plan, or the one under the crosshair in Build. |
| Middle click in Build | Take a copy of what the crosshair points at. |
| Delete, Backspace | Delete the object in Build, or the selection in Plan. A room takes its objects with it. Outside walls and needed corners stay. |
| Ctrl/Cmd+Z, Shift+Ctrl/Cmd+Z | Undo and redo up to 100 steps for each world. |
| Space in Plan | Put the player here. |

Room snaps to the grid, joins rooms it touches and takes its space from a room it
lies in. Overlapping another wall is refused. Door needs a room on each side, up to
128 units apart, or an opening between two rooms, which it narrows with solid wall.
Corners, in the item list, draws walls of any shape. In Plan a wall picture covers
every wall of a room. In Plan the wheel zooms, Ctrl-drag pans and G changes the grid.

[Play](editor/play.c) cannot edit. Stopping restores the map, inventory and player.
If something was gathered, eaten or planted, it asks whether to keep that as one
undoable step. Saving stops Play first. Monsters, lifts and switches do not run.

## Resident dialogue

See the [world-building handbook](docs/worlds/index.md) and
[step-by-step Lua dialogue tutorial](docs/worlds/dialogue.md) in Russian.
Press E, choose a character and click the floor. Right-click the character and use
**Dialogue…**. Test the opening and apply it. Press F5, approach the character and press E.
Pick a reply by number or click. Use **Orchard** to edit the
[orchard script](scripts/orchard.lua). A successful reply plants a map object.
Use **Harvest** on an apple tree to customize its yield. Save the world to keep the scripts, trees and inventory. See the [pie quest](docs/worlds/pie.md).
The [default script](scripts/resident.lua) is embedded at build time.

Press **1** or **2** to select food and **F** to eat. Edit the per-world
`use(item, fullness)` callback in **World → Inventory Lua…**.
Set `hunger_seconds` (default 60) and `regrow_seconds` (default 120) in the same script. Zero pauses the corresponding timer. Time passes only in Play. Saving a world preserves elapsed play time.
See the [inventory tutorial](docs/worlds/inventory.md).

## Gameplay Lua

Run from the repository root with the script explicitly selected.

```sh
make doom-ed
build/bin/doom-ed apps/doom-ed/local/discs/STRIFE1.WAD --script apps/doom-ed/scripts/room.lua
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


[workspace.orion](workspace.orion) defines the menus, their shortcuts, the toolbar, the
slots and the small floor plan. [workspace.c](editor/windows/workspace.c) creates the
application chrome, docks the panes and runs the commands. The chrome owns every world
window, so a dialog blocks all of them and Quit asks about each unsaved world. Worlds
keep their own camera, selection and history.

[settings.orion](settings.orion) holds the settings of a room, wall, corner and object.
The same forms are docked as the Inspector and open as popups. A number applies while it
is typed, once it is complete and in range. Enter or Tab brings it into range. Esc in a
popup cancels its changes. [items.orion](items.orion) is the list of all items, docked in
Plan or opened with E. It also picks one picture or object type for the settings.
[tool_art.h](editor/tool_art.h) draws Room, Door and Corners in the style of the sprites.
[project.orion](project.orion) lists the maps of the WAD from the transient `wad.maps` table.
[aim.c](editor/aim.c) finds what the crosshair points at from the map geometry.

## Verification

```sh
build/bin/doom-ed --check-wad /path/to/hexen.wad
build/bin/doom-ed /path/to/hexen.wad --offscreen --screenshot /tmp/editor.jpg
build/bin/doom-ed /path/to/hexen.wad --offscreen --plan --screenshot /tmp/plan.jpg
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
independent of precomputed WAD nodes. From the camera sector, rendering
visits adjacent sectors through open portals intersecting the frustum.

The WAD reader validates directory/lump bounds, record sizes and geometry
references. Backend GPU calls live in Orion's renderer; scene code uses its
`R_Gpu*` API. Routine diagnostics require `-DDOOM_ED_DEBUG=1`.

### Interactive checks with the reference Hexen WAD

1. Open MAP01. It starts in Build. Click, look around and walk. Check that the
   outline and the hint follow the crosshair over floors, walls and objects.
2. Cover a floor and a wall, scroll the floor, put down an object, copy it with
   the middle button and delete it. Undo every step.
3. Press Tab. Select a room, a line, a corner and an object. Change a number
   and a picture of each in the Inspector, then undo. Check the arguments of a line with a special.
4. Choose File → New World. Draw two rooms that touch, add a door, press F5 and walk
   through it. Open MAP02, then return to the new world from the Window menu.
5. Quit and check that it asks about the unsaved world.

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
   Build and Plan editing, the item list, settings and Tab/WASD/mouse
   navigation. Capture both views using the commands above.
6. Repeat launch and build with the old directory temporarily renamed and
   restore its name afterwards. Only retire it once the independent copy,
   verified resources and backup have all been confirmed.

A successful CI run verifies a fresh checkout and synthetic WAD imports; it
does not confirm preservation of files that exist only on your Mac. Retiring
the Doom-ED GitHub repository does not require deleting the local directory.
