---
layout: default
title: Package Manager
nav_order: 3
permalink: /package-manager/
---

# Orion Package Manager

The `orion` package manager installs the Orion SDK and runtime by default, then
installs Orion applications independently from GitHub Release artifacts. Its
commands follow the familiar Homebrew model while keeping the implementation
small, auditable, and usable from POSIX shells.

## Install Orion

Bootstrap the package manager, development headers, libraries, and shared
runtime on macOS or Linux:

```sh
curl -fsSL https://raw.githubusercontent.com/corepunch/orion-ui/main/install.sh | sudo sh
export PATH="/opt/orion/bin:$PATH"
```

The default prefix is `/opt/orion`. For an installation owned by the current
user, no administrator permission is required:

```sh
curl -fsSL https://raw.githubusercontent.com/corepunch/orion-ui/main/install.sh |
  ORION_PREFIX="$HOME/.local" sh
export PATH="$HOME/.local/bin:$PATH"
```

Set `ORION_PREFIX` on later commands when using a non-default prefix:

```sh
ORION_PREFIX="$HOME/.local" orion install scener
```

## Commands

```sh
# Browse available applications and tools
orion search
orion search editor
orion info scener

# Install one or more packages
orion install scener
orion install imageeditor terminal

# Inspect and maintain installed packages
orion list
orion update
orion uninstall scener

# Package-manager version and command summary
orion --version
orion --help
```

`orion remove` is an alias for `orion uninstall`, and `orion upgrade` is an
alias for `orion update`.

## Package Model

`orion-core` is installed during bootstrap and contains:

- The `orion` package-manager executable.
- Orion and Platform development headers.
- Orion and Platform linkable runtime libraries.
- Shared framework assets.
- Core offline documentation.

Every application and developer tool is a separate release archive. An
application package can contain its standalone executable, loadable GEM,
component plugin, application assets, and documentation. Installing one
application therefore does not install the complete suite.

Dependencies are resolved from the release index. For example,
`orion install shell` also installs the FileManager and Terminal packages that
the Shell loads as GEMs.

Package receipts are stored under `<prefix>/.orion/installed`. They record the
installed version and owned files so packages can be listed, updated, and
removed without deleting files owned by another package.

## Build Applications With The SDK

The bootstrap installation is also an Orion development SDK. Include headers
from `<prefix>/include` and link libraries from `<prefix>/lib`:

```sh
cc app.c -o app \
  -I/opt/orion/include \
  -L/opt/orion/lib \
  -lkernel -lcommctl -lcommdlg -luser -lplatform
```

Use `$HOME/.local/include` and `$HOME/.local/lib` when Orion was installed with
`ORION_PREFIX="$HOME/.local"`. Orion and its native Platform layer require no
additional third-party libraries. Add Lua only when an application uses
scripting or the interactive terminal.

## Build a macOS App Bundle

On macOS, build a Finder-launchable `.app` bundle for any standalone app with a
PNG icon in its `share` directory:

```sh
make mac-deploy APP=terminal
make mac-deploy APP=gitclient
```

The output is `build/macos/<app>.app`. The target builds the app, bundles its
Orion and app resources and non-system dynamic libraries, converts
`apps/<app>/share/icon.png` (or the Orion logo for apps without one) to the
Finder `.icns` icon, and ad-hoc signs the bundle for local launch. Override the bundle identifier with
`BUNDLE_ID=com.example.myapp`.

The primary headers are:

```c
#include <orion/ui.h>
#include <orion/gem.h>       /* Loadable GEM applications */
#include <platform/platform.h>
```

Header subdirectories are preserved, so includes used throughout the source
tree work unchanged in installed application projects.

## Security And Releases

Before extracting an archive, `orion` verifies its SHA-256 checksum against the
platform package index and rejects archive paths that are absolute or contain
parent-directory traversal.

Tagged releases publish separate packages for each supported platform:

| Platform | Identifier |
|---|---|
| macOS on Apple silicon | `macos-arm64` |
| Linux on x86-64 | `linux-x86_64` |
| Windows on x64 (MinGW) | `windows-x86_64` |

The default channel follows the latest GitHub release. Pin a specific release
when reproducibility is required:

```sh
ORION_RELEASE=v1.0.1 orion install scener
```

The release page contains one archive per package and platform, plus a
checksummed `packages-<platform>.tsv` index. SDK-enabled packages are available
from [Orion v1.0.1](https://github.com/corepunch/orion-ui/releases/tag/v1.0.1)
and later.

## Environment Variables

| Variable | Purpose | Default |
|---|---|---|
| `ORION_PREFIX` | Installation root | `/opt/orion` |
| `ORION_RELEASE` | Release tag or `latest` | `latest` |
| `ORION_REPOSITORY` | GitHub owner and repository | `corepunch/orion-ui` |
| `ORION_RELEASE_BASE` | Complete release asset URL override | unset |

`ORION_RELEASE_BASE` is useful for mirrors and offline test servers. When set,
it takes precedence over `ORION_RELEASE` and `ORION_REPOSITORY`.

## Installed Layout

```text
<prefix>/bin/                 package manager, applications, and tools
<prefix>/include/orion/       Orion development headers
<prefix>/include/platform/    Platform development headers
<prefix>/lib/                 linkable libraries and component plugins
<prefix>/lib/orion/gems/      loadable Orion applications
<prefix>/share/orion/         framework assets
<prefix>/share/<app>/         application assets
<prefix>/share/doc/orion/     framework and application documentation
<prefix>/.orion/installed/    package receipts
```

## Building Release Packages

Git Client and Ledger use the shared [Orion release](https://github.com/corepunch/orion-ui/releases/tag/v1.0.11).
Scener follows the same process. The [Platform Builds workflow](https://github.com/corepunch/orion-ui/blob/main/.github/workflows/platform-builds.yml)
builds the desktop matrix and runs package checks. The [Release Packages workflow](https://github.com/corepunch/orion-ui/blob/main/.github/workflows/release.yml)
calls it with the version in `VERSION`, collects the artifacts and stages a draft.

| Asset | For |
|---|---|
| `orion-<package>-<version>-<platform>.tar.gz`, `packages-<platform>.tsv` | the `orion` package manager |
| `<app>-<platform>.zip` / `.tar.gz`, `SHA256SUMS-<platform>.txt` | people downloading one app |

### Prepare an app for release

1. Register the app slug in `packaging/packages.tsv` and declare any Orion app
   dependencies there. For example, Git Client depends on Terminal. Check that
   `make install` stages the resources needed in the extracted archive.
2. Provide a square 1024 × 1024 PNG at `apps/<app>/share/icon.png` for macOS.
   The bundler converts it to `.icns` and uses `com.orion.<app>` as the bundle ID.
3. If the Mac ZIP will be advertised as notarized, add the slug to `APPS` in
   `packaging/macos/notarize.py` and to the three-platform asset check in
   `.github/workflows/release.yml`. Add checks to the platform workflow for
   any app-specific files or runtime behavior. Scener checks that the OBJ and
   GLB exporter plugins load from each extracted archive, and captures the
   editor opening a packaged scene on Linux.
4. For a preflight build, use Platform Builds on the candidate branch. The
   release itself runs the desktop matrix automatically.

### Sign a standalone Scener candidate

Use the same Xcode cloud signing and verification steps for a single macOS
candidate without publishing the full Orion release. Supply the release ZIP
containing `Scener.app` and its matching version.

```sh
python3 packaging/macos/notarize.py sign-scener --candidate dist/scener-macos-arm64.zip --version 1.0.16
```

The signed ZIP is under `build/macos-notarized/scener/<candidate digest>/`.
Repeat with the same input to resume an outstanding submission. Verification
checks the notarization ticket, Gatekeeper, signed exporters and the native
Asset Browser catalog with no installed packs or Python on PATH.

### Sign and publish a release

1. Push the release changes and a new `VERSION` to `main`. Release Packages
   starts automatically, runs the full Linux test suite and stages the draft.
   Record the successful build run ID. If the triggering run was lost, the
   workflow also accepts a manual dispatch with the same version and an empty
   `publish_run`.
2. On a Mac with the Apple Developer team configured in Xcode and `gh`
   authenticated for the repository, run `make mac-notarize MAC_RELEASE_RUN=<build-run-id>`
   from the release checkout. Leave `MAC_NOTARY_IDENTITY` and `MAC_NOTARY_PROFILE`
   unset for Xcode cloud signing. For local signing, set both to a Developer ID
   Application identity and a `notarytool` keychain profile. The command downloads
   the signing inputs from that exact run, waits for Apple's tickets,
   uploads the verified ZIPs to the draft and automatically starts the publish
   job with the original build run ID. It keeps its output under
   `build/macos-notarized/<build-run-id>/` and reuses completed submissions on retry.
   Set `MAC_NOTARY_TEAM` both locally and in the Actions repository variables
   to use a different Apple team.
3. The publish job verifies the uploaded ZIPs'
   bundle IDs, version, architecture, Developer ID signatures, stapled tickets
   and Gatekeeper status. It regenerates the macOS checksums and verifies the
   complete set of assets before publishing the draft. The release workflow
   then deploys GitHub Pages from the published tag.
4. Confirm the three files and SHA-256 manifests are public on the release,
   then open the app's public page to verify each download.

Release archives can be generated locally after building the repository:

```sh
sh scripts/package-release.sh 1.0.1 macos-arm64 dist
```

The package catalog is `packaging/packages.tsv`. Each row declares the package
name, description, and optional dependencies. `scripts/package-release.sh`
stages the normal `make install` output and splits it according to that catalog.

## Downloadable App Builds

`scripts/bundle-apps.sh` turns every application in `packages.tsv` into a
portable archive that runs without installation:

| Platform | Asset | Contents |
|---|---|---|
| Windows | `<app>-windows-x86_64.zip` | `<app>\bin\<app>.exe` with the Orion and MinGW DLLs beside it, `share\` |
| macOS | `<app>-macos-arm64.zip` | `<Name>.app`, built like `make mac-deploy` |
| Linux | `<app>-linux-x86_64.tar.gz` | `<app>/bin`, `<app>/lib` (Orion libraries, Lua), `<app>/share` |

Local macOS bundles use ad-hoc signing. The Mac ZIPs listed in the notarization
script use Developer ID signing and Apple notarization in the public release.
Windows SmartScreen may ask for confirmation.

Build them locally for the current platform after `make`:

```sh
make bundles                           # every app, into build/bundles
make bundles BUNDLE_APPS="ledger terminal"
```

A new app gets a download by adding a row to `packages.tsv`. The portable
bundler skips developer tools such as `orionc` that lack an app entry point.

### Download links and icons on the app page

- Add a download section to `docs/<app>/index.html` with three visible links
  for Windows x64, macOS on Apple silicon and Linux x86-64. Keep short launch
  instructions and a link to the release notes and checksums below the buttons.
- Git Client and Ledger use `/releases/latest/download/<asset>` to follow the
  newest Orion release. For a page that should point to a specific verified
  build, use `/releases/download/v<version>/<asset>` and link to that tag's
  release notes. Scener uses this form.
- Copy the inline platform SVGs from `docs/gitclient/index.html` or
  `docs/ledger/index.html`. These are Phosphor `windows-logo-fill`,
  `apple-logo-fill` and `linux-logo-fill` from revision `2b75f3a`. Preserve the
  paths and `viewBox`, use `fill: currentColor` with a 24 px display size, and
  set `aria-hidden="true"` because the link already has a visible label.
  Keep the revision comment and the [Phosphor license](https://github.com/corepunch/orion-ui/blob/main/docs/ledger/PHOSPHOR-LICENSE).
- The product icon can also serve as the favicon and page brand. Git Client
  uses `shots/icon.png` in the tab, header and download section. Ledger uses
  a debit mark for the header, and the same Phosphor platform logos for its
  Russian and German downloads.

## Installing The Complete Suite From Source

The package manager is intended for released, on-demand installations. To
install every application, GEM, tool, runtime library, asset, and document from
a source checkout instead, use:

```sh
make all
sudo make install
```

For a user-local source installation:

```sh
make install PREFIX="$HOME/.local"
```

### Ledger App Sandbox witness (not for distribution)

`make mac-ledger-sandbox-smoke` builds
`build/macos/Ledger Sandbox Smoke.app` with its own bundle identifier and an
ad-hoc signature carrying the [App Sandbox](https://developer.apple.com/documentation/xcode/configuring-the-macos-app-sandbox),
outgoing network, and [user-selected read/write](https://developer.apple.com/documentation/bundleresources/entitlements/com.apple.security.files.user-selected.read-write)
entitlements. It uses the same five-country resource filter as the downloads.
It does not replace the ordinary development bundle or GitHub download.

The separate CI witness uses a fresh macOS account. It checks the signed
entitlements, launches each packaged country with synthetic local data,
retains the first native frame, and checks that writing to a non-selected
external directory fails without leaving files. It does not test the system
picker granting access, account networking, a Mac App Store distribution
identity, or a store install. Cloud release still needs an in-app
[account deletion](https://developer.apple.com/help/app-review/guideline-reference/5-1-1-account-deletion/)
workflow and independent retention/privacy review; the witness supplies no
approval to distribute.
