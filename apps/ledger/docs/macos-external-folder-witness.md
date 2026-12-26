# macOS: qualify an explicitly selected external book and export folder

**Open release gate.** The signed, ad-hoc sandbox smoke verifies local
container books and refusal of an unselected path. It does not show that
a human selected a folder in the native macOS panel. This separate witness
requires a disposable macOS account with a real desktop, a QA app containing
the sandbox build and both folder-consent changes, and no existing app or book
state. It is not a test of a Mac App Store distribution identity, production
Appwrite, or a store install.

## Run

Build with `make mac-ledger-sandbox-smoke build/bin/ledger-fixture-check`.
From the same checkout:

```sh
tool=packaging/macos/ledger_external_folder_witness.py
app="$PWD/build/macos/Ledger Sandbox Smoke.app"
python3 -B "$tool" prepare --checker build/bin/ledger-fixture-check
# Set witness to the fresh absolute directory printed on the last line.
python3 -B "$tool" deny --app "$app" --witness "$witness"
```

The negative process must exit with Ledger's writer-lock refusal and leave the
unselected directory empty. Run it before using any native panels. Do not use
another app's bookmarks, a debug entitlement, or a file-access override.

1. Launch the same signed QA app normally, choose **Work offline** and Germany.
   Open `book/infobase.xml` in the witness directory. When the second native
   prompt asks for the book folder, deliberately select `unselected` first and
   observe refusal. Launch again and explicitly select `book` in that panel.
2. Open the already posted synthetic document **QA-ORIGINAL-01** and choose
   **Issued Original...**, the standard HTML form, then **Issue**. Export to
   `exports/issued.html`, explicitly granting the separate `exports` folder
   at the second panel. Quit the app normally.
3. Launch a new process, reopen the same book using the same two native
   selections, and export the retained document to `exports/reopened.html`.
   Deliberately select `exports/existing.html` in an additional protected
   export and observe the refusal. Do not edit or replace the sentinel manually.
4. Use **File → Export Offline Book Copy...** to write
   `exports/offline-copy.xml`, granting `exports` again. Quit the app.
5. Check every artifact against the native seed and retained record:

   ```sh
   python3 -B "$tool" verify --app "$app" --witness "$witness"
   ```

Record the exact app commit and the verifier's binary, backup and retained
output hashes. Record the observed macOS panel accept/cancel/refusal steps
separately. The verifier checks the actual refusal process and durable files
but cannot infer whether a person clicked a particular button. No real book,
account, password, or contact with Appwrite is needed.
