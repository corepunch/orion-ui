## Build, run and deployment

The active app builds from `~/Developer/mapview/ui`, two levels above this
folder. Read [CLI.md](../../CLI.md) for CLI flags, screenshot quality, scene up-axis,
validation and self-contained macOS deployment. Older standalone `simplegl`
commands in historical documents do not describe the current build.

```sh
make -C ../.. build/bin/scener build/bin/test_scener_input_test
cd ../..
DYLD_LIBRARY_PATH="$PWD/build/lib" ./build/bin/test_scener_input_test
python3 apps/scener/deploy.py --prefix "$HOME/.local"
python3 apps/scener/tests/test_cli.py "$HOME/.local/bin/scener"
python3 apps/scener/tests/test_shadow_backend.py "$HOME/.local/bin/scener"
```

Scener is built from the Orion repository root and uses Orion's platform,
windowing, controls, and rendering libraries. C11 standard, `-Wall -Wextra`.

## Run-time

```sh
./build/bin/scener apps/scener/scenes/sample_room.blks
./build/bin/scener --render apps/scener/scenes/sample_room.blks --camera Cam2 --output-dir render
```
Use the deployed `scener --help` and `scener --version` to verify the active
installation. Build and deploy again after renderer changes; exercise the
deployed command from the consuming project's working directory.
