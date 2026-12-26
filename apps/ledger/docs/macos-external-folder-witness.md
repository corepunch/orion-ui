# macOS: qualify an explicitly selected external export folder

**Open release gate; developer QA only.** The signed ad-hoc sandbox smoke
launches the explicit local QA fixture inside its own container and refuses an
unselected outside directory. It does not show that a person selected a folder
in the native macOS panel. This separate operator witness verifies the actual
external **output** grant for protected original and portable book copy
exports, using a local fixture in the separate signed QA executable. It does
not add a local book picker or editable offline mode to the online-only
commercial Ledger. It is not a test of a Mac App Store distribution identity,
production Appwrite, or a store install.

Use a disposable macOS account with a real desktop, no existing QA app
container or book state. Do not run these commands against a normal account's
files. Build the dedicated QA bundle and fixture checker:

```sh
make mac-ledger-sandbox-smoke build/bin/ledger-fixture-check
tool=packaging/macos/ledger_external_folder_witness.py
app="$PWD/build/macos/Ledger Sandbox Smoke.app"
python3 -B "$tool" prepare --checker build/bin/ledger-fixture-check --app "$app"
# Set witness to the fresh absolute directory printed on the last line.
witness='<printed absolute directory>'
fixture="$HOME/Library/Containers/com.orion.ledger.sandbox-smoke/Data/Library/Application Support/CorePunch/$(basename "$witness")"
python3 -B "$tool" deny --app "$app" --witness "$witness"
```

Prepare verifies the exact signed QA app, initializes a fresh container using
its explicit offscreen fixture route, and places the native synthetic posted
but unissued document inside that container. Deny must exit with the
writer-lock refusal and leave the unselected outside directory empty, before
any native panel grants. Do not use another app's bookmarks, a debug
entitlement, or a file-access override.

1. In the disposable account, launch the same signed QA binary using only its
   explicit **inside-container** fixture, not a local picker or product
   onboarding:

   ```sh
   "$app/Contents/MacOS/ledger" --storage local --config de-2026 --lang en --no-assistant --data "$fixture"
   ```

2. Open the already posted synthetic document **QA-ORIGINAL-01**, click its
   **Original...** button and choose **Rechnung**, the standard HTML form.
   Confirm **Yes** in **Issue Original**. Choose `exports/issued.html` beneath
   the witness directory and deliberately cancel the second native folder
   consent panel first. Confirm no output exists. Re-export the retained
   original and explicitly grant the exact separate `exports` folder in the
   native folder panel. Quit the QA app normally.
3. Launch the same explicit fixture again (step 1). Export the retained original
   to `exports/reopened.html`, explicitly granting the exact folder if prompted.
   Deliberately choose `exports/existing.html` in another protected export and
   observe refusal. Do not edit or replace the sentinel manually.
4. Use **File → Export Book Copy...** to write `exports/book-copy.xml`,
   explicitly granting the separate `exports` folder. This is a portable
   snapshot, not an editable local product book. Quit normally.
5. Verify the signed-binary identity, exact pre-issue backup, two byte-identical
   native original exports, complete portable book copy, retained archive
   digest and untouched no-overwrite sentinel:

   ```sh
   python3 -B "$tool" verify --app "$app" --witness "$witness"
   ```

Record the actual app commit and verifier hashes, and the separately observed
macOS native cancel/accept/refusal steps. Byte evidence cannot infer a human
clicked a particular button. A positive external folder grant remains open
until an isolated operator completes these steps. No real book, account,
password, cloud call or product local editing is needed.
