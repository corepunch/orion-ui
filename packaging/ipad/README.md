# Image Editor, Pencil Test and Jamsheet on iPad

Make builds standalone, statically linked apps using the Apple SDK command-line
tools. The default deployment target is iOS/iPadOS 15. The same build rules handle
[Jamsheet on Apple TV](../../apps/groove/docs/apple-tv.md) with `make tvos`.

```sh
make ipad-all                         # all three device bundles
make ipad APP=imageeditor         # one device bundle
make ipad APP=groove              # Jamsheet device bundle
make ipad APP=ledger              # Ledger with embedded Lua
make ipad APP=comics              # Standalone Comics device bundle
make ipad-run APP=comics          # Build and launch Comics in Simulator
make ipad-run APP=groove          # build, install, launch Jamsheet in Simulator
make ipad-simulator APP=penciltest
make ipad-run APP=penciltest       # build, install, launch in Simulator
make list-devices
make ipad-deploy APP=imageeditor         # auto-select the only connected iPad
make ipad-deploy APP=penciltest          # auto-select the only connected iPad
make ipad-deploy APP=penciltest DEVICE="iPad name or identifier"  # explicit device
make ipad-mac APP=penciltest       # signed iPad build on Apple silicon Mac
```

`APP` defaults to `imageeditor`. If `DEVICE` is omitted for deployment,
the Makefile auto-selects the sole available physical iPad, ignoring simulators,
iPhones, and unavailable devices. It fails if there are zero or multiple eligible
iPads. `DEVICE` may also select a device or simulator by name or
UDID. Device installation uses an installed development certificate and a
matching provisioning profile from `~/Library/MobileDevice/Provisioning Profiles`.
Use `PROFILE=/path/to/profile.mobileprovision` for another location. You can
also set `TEAM=...` and `BUNDLE_ID=...`. Defaults are `com.orion.imageeditor`,
`com.orion.penciltest` and `com.orion.groove`, so the apps coexist and have
independent Documents and settings directories. Use a distinct bundle identifier
for each app.

Outputs are `build/ipad/<SDK>-<ARCH>/<app>/<app>.app`. Advanced builds can invoke
`make -f packaging/ipad/build.mk APP=penciltest SDK=iphoneos IOS_MIN=15.0 app`
and override `BUILD_DIR` or `ARCH`. Set the marketing version and build number
separately with `IOS_VERSION` and `IOS_BUILD_NUMBER`, for example
`make ipad APP=penciltest IOS_VERSION=1.0.1 IOS_BUILD_NUMBER=9`.
The `orionc` resource compiler runs on the
host; all app and framework code is compiled with the selected iOS SDK.
If `Simulator.app` is absent but a simulator runtime is available, `ipad-run`
still installs and launches the app through `simctl` without opening a window.

Ledger downloads Lua 5.5.1 from lua.org on its first build, checks the SHA-256
digest and builds a static library for the selected SDK and architecture.
For an offline build, put the official `lua-5.5.1.tar.gz` in
`build/ipad/vendor/` first. The iOS app does not use a desktop Lua installation.

The UIKit backend lives in the `platform` submodule, under `platform/ios`.
Commit changes in that submodule as well as the parent repository when saving
this port. See `platform/ios/README.md` for the native lifecycle contract.

The app fills its scene's safe area and lays out its document viewport and
timeline when the display changes. Rotation resizes the view, preserving the
artwork's pixel dimensions. One finger or Apple Pencil draws; Pencil movement
includes coalesced samples. Two-finger dragging scrolls through the existing
framework routing. Hardware shortcuts use Orion accelerators. Text controls
request the software keyboard.

Each display callback drains queued input, including wakeup sentinels, before
painting once. Window dragging and resizing defer painting to that frame;
all coalesced touch samples remain available for drawing strokes.

Open uses the native Files picker starting in the app's Documents directory.
Files already there open directly; external files are copied into Documents with
a unique name so subsequent saves use permanent app-owned storage. Save / Save As
uses a native filename prompt and confirms replacement of existing files.
Pencil Test defaults to `.flc`; Image Editor defaults to `.png`. Documents are
visible in Files and through file sharing. Framework and app resources are
bundled under `share/`; dynamic editor components are linked and registered
statically on iOS.

## Icons

`icons/penciltest.png` uses the top animation artwork and
`icons/imageeditor.png` uses the bottom brush artwork from the supplied image.
They were extracted with the built-in imagegen tool. The edit prompts asked to
preserve each icon's artwork and colors, remove the labels and surrounding
page margin, and extend its tile background to square edges for the iPad mask.
`tools/ipad/bundle.py` produces the required icon sizes with `sips` and compiles
the asset catalog with `actool`.

Jamsheet uses `apps/groove/share/icon.png` as its universal 1024×1024 master.
The same opaque PNG ships with the app's shared resources and supplies every
iPad icon size. It was redrawn with the built-in imagegen tool from the supplied
music-note character reference, preserving its headphones, wink, glossy yellow
and orange artwork, and blue radial background. The background extends to the
square edges so iPadOS applies the outer mask. The generation prompt is saved
in `apps/groove/share/icon-prompt.txt`.
