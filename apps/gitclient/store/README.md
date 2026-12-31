# Orion Git Client on the Mac App Store

The [Mac listing](https://appstoreconnect.apple.com/apps/6854013446/distribution/macos/version/inflight)
uses bundle ID and SKU `com.orion.gitclient`. Run the following from the
repository root on Apple silicon with Xcode selected. The package targets
macOS 13 or later. The ordinary desktop download still uses the user's Git.

## Build and verify

Use the App Store Connect CLI to obtain a Mac App Store provisioning profile
for this bundle and the Apple Distribution identity in the signing keychain.
Set `PROFILE` to the downloaded profile, `APP_SIGN` to the distribution
identity and `INSTALLER_SIGN` to the Mac Installer Distribution identity.
Keep signing material outside version control.

```sh
asc builds next-build-number --app 6854013446 --platform MAC_OS --version 1.0
make -j3 -f packaging/macos/gitclient-store.mk package VERSION=1.0 \
  BUILD_NUMBER="$BUILD_NUMBER" PROFILE="$PROFILE" APP_SIGN="$APP_SIGN" \
  INSTALLER_SIGN="$INSTALLER_SIGN"
```

The makefile downloads checksum-pinned Git and Lua sources into
`build/gitclient-store/vendor`. The app uses the system HTTP library,
includes Git and its transport helpers, and ships the Git source archive and
build flags with the licenses. The sandbox allows outgoing connections and
read/write access to folders selected by the user. Security-scoped bookmarks
restore access to recent repositories. Optional external commands depend on
their installation, credentials and sandbox access.

The package and app are in `build/gitclient-store/<version>-<build>/`.
Check the package signature and embedded profile before uploading. Use a
development signature for local launch checks and TestFlight to exercise
Apple's processed build. Verify opening and reopening a user-selected
checkout, a clone, a line-level change, a commit, and history.

## Render screenshots offscreen

The [capture script](../../../packaging/macos/gitclient-media/capture.sh)
builds a separate macOS command-line renderer. It draws the real ribbon and
pages into CGL textures, with no desktop window, screen recording or simulated
mouse input. If CGL is unavailable the process stops. The renderer uses
ephemeral preferences, disables Git's optional writes and reads an existing
demo workspace. Use only a sample workspace whose first checkout has a changed
file and a commit to review. Each run needs a new output directory.

```sh
packaging/macos/gitclient-media/capture.sh en-US "$DEMO/workspace.gitworkspace" build/gitclient-store/en-review
```

The three 1440 × 900 JPEGs show Overview, Changes and History in that order.
The first argument is an App Store locale such as `ja` or `pt-BR`. Passing
`--all` explicitly renders every locale in `store/version`. The script runs
`asc screenshots validate` when available. It never uploads media.

The separate [fixture generator](../../../packaging/macos/gitclient-media/fixture.sh)
can create a demo in a new directory. It creates local Git repositories,
commits, linked worktrees and local file remotes. Keep this step separate
from rendering so every locale uses the same repository state.

## Localizations

The `info` and `version` folders contain App Store Connect strings files.
The app's [catalogs](../share/locale/) and [Help books](../help/) use the
same language tags except for the store tags en-US, de-DE, es-ES and fr-FR.
New Help translations share the English illustrations. Edit the original
catalogs and regenerate font subsets when adding East Asian characters.

Use the [Noto CJK masters pinned by PencilTest](../../imageeditor/penciltest/share/fonts/README.md).
The app uses the regular Japanese, Korean, Simplified Chinese and Traditional
Chinese faces. Set `MASTERS` to the directory containing the four original
OTFs, then run this from the repository root.

```sh
(
  set -e
  characters=$(mktemp)
  trap 'unlink "$characters"' EXIT
  for pair in ja:jp ko:kr zh-Hans:sc zh-Hant:tc; do
    tag=${pair%:*}
    font=NotoSansCJK${pair#*:}-Regular.otf
    cat "apps/gitclient/share/locale/$tag.xml" "share/locale/$tag.xml" \
        "apps/gitclient/help/book.$tag.xml" > "$characters"
    hb-subset "$MASTERS/$font" --text-file="$characters" \
        --output-file="apps/gitclient/share/fonts/$font"
  done
)
```
