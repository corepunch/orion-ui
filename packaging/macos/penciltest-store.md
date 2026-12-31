# PencilTest for the Mac App Store

Build from a clean checkout of the exact release commit, including pinned
submodules. The native Mac app uses the same `com.orion.penciltest` bundle ID
as iPad, allowing both platform versions to be associated with the existing
App Store Connect app. The standalone Mac build uses the host architecture;
today's Apple Silicon release is arm64. Intel or a separately prepared
universal binary may be packaged only after all runtime libraries have the
same architecture slice(s).

The release requires the external six-project pack, with its exact filenames
listed in [the Pencil Test architecture guide](../../apps/imageeditor/ARCHITECTURE.md#optional-coloring-example-pack).
It must come from the approved original artwork directory and must remain
outside the checkout. The package staging checks the index, exact file set and
SHA-256 of every staged project against that directory.

```sh
export PENCILTEST_EXAMPLE_DIR=/path/to/PencilTest
make -f packaging/macos/penciltest-store.mk package \
  VERSION=1.0.2 BUILD_NUMBER=12 \
  PROFILE=/path/to/penciltest-mac.provisionprofile \
  APP_SIGN='Apple Distribution: …' \
  INSTALLER_SIGN='3rd Party Mac Developer Installer: …'
```

The output is `build/penciltest-mac-store/1.0.2-12/PencilTest-1.0.2-12.pkg`.
The script does not upload to App Store Connect. To build just the native
binary and resources, use `app` instead of `package`; to use an existing
verified Lua source archive, supply `LUA_TARBALL=/path/to/lua-5.5.1.tar.gz`.
The pinned Lua source SHA-256 is checked before unpacking. SQLite/networking
or other app-specific plugins are not included; only PencilTest's six runtime
libraries are staged from the linked native build. External dylibs are rejected.

The package uses the same Orion native bundler, correct PencilTest artwork,
its active language catalogs and privacy manifest. The App Sandbox grants
user-selected read/write document access only. Signing checks the profile's
App ID, team, expiration and certificate match, verifies every nested library
and the final app, then runs `productbuild` and verifies the installer signature.
All removable extended attributes are cleared before signing. OSX attaches
its own immutable `com.apple.provenance` attribute even after `xattr -c`;
this is the sole accepted exception, and the actual Installer payload is also
checked for any other attributes (especially `com.apple.quarantine`) or
Finder/resource metadata.

Before uploading, test an actual launch and opening, editing and saving a
selected document in the signed sandbox, verify the approved screenshots and
listing metadata, and run the App Store Connect readiness checks.
