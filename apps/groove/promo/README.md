# Jamsheet App Store artwork

The layout generators, source-logo assets in `../share/`, capture recipe and
historical submission evidence are versioned. Capture files, generated layouts,
contact sheets, uploaded-media screenshots and preview videos are external
working material. They are not release-build inputs and must not be committed.
The tracked `manifest.json` describes the recorded historical capture set;
`submission-status.json` records its upload state, not the current Store status.

Use a directory outside this repository (for example the working-materials
archive) to store captures and renders:

```sh
export GROOVE_PROMO_DIR="$HOME/Jamsheet-promo"
mkdir -p "$GROOVE_PROMO_DIR/source"
# Restore the original captured JPEGs or capture fresh native UI screenshots
# according to manifest.json: skyline, afterglow, victory. Convert to JPEG
# without changing the app content and use identical dimensions.
cd apps/groove/promo
node render.cjs --check-inputs
npm install
npm run render
python3 render-creative.py --check-inputs
python3 render-creative.py
```

The screenshot renderer reads `source/{skyline,afterglow,victory}.jpg` under
`GROOVE_PROMO_DIR` and writes `macos/`, `ipad-13-draft/`, the overview sheets and
its newly generated `manifest.json` there. The Python creative renderer writes
`creative/groove-universal.png` in the same external directory, using the
tracked brand logo. Neither script writes generated media to this checkout.
The recorded iPad draft used macOS source images; use actual iPad captures
before any new iPad submission. Rendering is visual only, not a Store upload.
