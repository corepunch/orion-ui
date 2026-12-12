# Xcode projects

Generate Jamsheet's native macOS and iPadOS targets with Python 3.9 or newer:

```sh
python3 tools/xcode/generate.py groove --unsigned
open apps/groove/groove.xcodeproj
```

Choose the `groove-macos` or `groove-ipad` scheme. The iPad scheme supports
Simulator and physical iPads (iPadOS 16+); the Mac target requires macOS 12+.
For device builds, select a team in **Signing & Capabilities** and keep automatic
signing enabled. Simulator builds need no certificate. Local macOS builds can
use ad hoc signing without a team; signed archives use the configured team and
Apple Development identity, then Xcode re-signs them for the chosen distribution
method during export.

The macOS target enables Hardened Runtime in both configurations. Release builds
request a secure timestamp and omit debug entitlements. To distribute outside the
Mac App Store, archive `groove-macos` in Xcode. Then choose **Distribute App →
Developer ID → Automatically manage signing** in Organizer. Xcode can create the
Developer ID Application certificate for an authorized team account. A development
certificate alone cannot satisfy notarization. Upload through Organizer to notarize
the app, then export the accepted result.

For a local Developer ID export, the generator also writes
`Generated/DeveloperIDExportOptions.plist`, retaining the project's signing team:

```sh
xcodebuild -project apps/groove/groove.xcodeproj -scheme groove-macos \
  -configuration Release -destination 'generic/platform=macOS' \
  -archivePath build/xcode/groove.xcarchive -allowProvisioningUpdates archive
xcodebuild -exportArchive -archivePath build/xcode/groove.xcarchive \
  -exportPath build/xcode/DeveloperID \
  -exportOptionsPlist apps/groove/groove.xcodeproj/Generated/DeveloperIDExportOptions.plist \
  -allowProvisioningUpdates
```

This command exports the signed app; notarization still runs through Organizer or
`notarytool`. Verify the exported app with `codesign -dvvv`: it must show a
Developer ID Application authority, the `runtime` flag and a `Timestamp`.

The macOS target enables App Sandbox in Debug and Release, with read/write access
to files selected through Open and Save dialogs. Its signing entitlements live in
`Generated/macos.entitlements`; commit this file alongside the generated plists.
After changing entitlements, create and upload a new archive. To verify an archive:

```sh
codesign -d --entitlements - /path/to/groove.xcarchive/Products/Applications/groove.app
```

The output must contain `com.apple.security.app-sandbox` with a Boolean `true` value.
Sandboxed macOS apps automatically use native Open, Save, and folder panels to
grant access to the selected files; unsandboxed apps retain Orion's custom picker.

The generator is opt-in and does not modify or invoke the Makefile. Each app's
project lives beside its sources: `apps/<app>/<app>.xcodeproj`. Commit the project,
its `Generated/` info plists and shared schemes so Xcode Cloud can discover it.
Xcode creates unity sources, the resource compiler and generated form headers in
DerivedData at build time, so a fresh checkout needs no pre-generated C files.
The source list is refreshed on every build, including newly added framework
modules such as localization. No build products are written into the app folder.
The navigator and Compile Sources phases reference generated unity files:
`u_user.c`, `u_kernel.c`, `u_commctl.c`, `u_commdlg.c`, `u_groove.c`,
`u_audio_input.m` and the target's `u_platform_macos.m` or `u_platform_ipad.m`.
Each unity file includes the module's sources; individual implementation files
in C and Objective-C are not listed or compiled separately. The Engine, Application
and Native Sources groups follow the same structure as Orca's Xcode projects. Generated files appear
after the first build; the application form and resources remain directly accessible.
The normal `build/generated/` headers and Makefile-built binaries/libraries are
not used. Framework code is statically linked, using the SDK's libxml2; no
Homebrew packages, XcodeGen or CocoaPods are required. App resources, fonts,
shaders, demos and icons are bundled for running and debugging in Xcode.
The `groove-ipad` scheme builds the universal iPhone and iPad app with the same
bundle identifier. Its scheme name also identifies the existing Xcode Cloud
workflow. Both targets use `AppIcon`, generated from `apps/groove/share/icon.png` in
DerivedData. Xcode compiles the asset catalog and merges its icon metadata into
the app's Info.plist; replacing the source PNG updates both targets on the next build.

Jamsheet's generated Info.plists declare `ITSAppUsesNonExemptEncryption` as Boolean
`false`: the Apple builds use only system-provided encryption. Keep this declaration
in the generator so regenerating the project preserves it. Revisit it if Jamsheet or
its linked libraries gain non-exempt encryption. New uploads include the declaration;
already-uploaded builds still need their export compliance questionnaire completed.

Only Jamsheet is supported initially. Adding or removing sources inside existing
modules needs no project regeneration, including common-dialog sources. Regenerate
after changing the generator's module layout or build settings.
Existing source edits and `.orion` changes rebuild normally. IDs and generated
files are deterministic; unchanged files retain their timestamps. With
`--unsigned`, regeneration preserves existing signing settings, bundle IDs and
shared schemes. Use `--settings-from /path/to/old.xcodeproj` to migrate those
settings, or `--output /path/to/folder` for a different project parent directory.

In Xcode Cloud, select this committed project and the `groove-ipad` or
`groove-macos` shared scheme. Cloud checks out public Git submodules automatically;
grant it access to `corepunch/platform` if that repository is private. See
[Apple's dependency setup](https://developer.apple.com/documentation/xcode/making-dependencies-available-to-xcode-cloud).
Choose a development team in Xcode before configuring a signed archive workflow.
No custom pre-clone or post-clone script is needed.

Both Xcode configurations define `GROOVE_USE_SHINE`, so Xcode Cloud builds
include MP3 export using the committed `apps/groove/third_party/shine/` sources.
GitHub Actions enables the same feature for its Make builds, tests, and release
packages through `GROOVE_USE_SHINE=1`. Local Make builds keep Shine optional.

When the development certificate and profile used by `ipad-deploy` are installed,
omit `--unsigned` to configure manual signing with the exact same selector from
`tools/ipad/sign.py`. It picks the newest matching, unexpired development profile
with an available signing identity. The default bundle ID is `com.orion.groove`.
Overrides are `--team`, `--profile`, `--bundle-id`; `TEAM` and `PROFILE` environment
variables are also accepted. Certificates and profiles are never copied into the
generated project.

Build from the command line:

```sh
xcodebuild -project apps/groove/groove.xcodeproj \
  -scheme groove-macos -derivedDataPath build/xcode/DerivedData build
xcodebuild -project apps/groove/groove.xcodeproj \
  -scheme groove-ipad -destination 'generic/platform=iOS Simulator' \
  -derivedDataPath build/xcode/DerivedData-ipad build
# Compile for a device before configuring signing:
xcodebuild -project apps/groove/groove.xcodeproj \
  -scheme groove-ipad -destination 'generic/platform=iOS' \
  -derivedDataPath build/xcode/DerivedData-device CODE_SIGNING_ALLOWED=NO build
```
