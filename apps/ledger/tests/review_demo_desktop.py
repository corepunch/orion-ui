"""Native offscreen online onboarding. The default run cancels before any cloud requests.
Run after building test_ledger_cloud_startup_test; --proof optionally saves PNGs.
"""
import argparse
import json
import os
import shutil
from pathlib import Path
import subprocess
import tempfile
import time
import xml.etree.ElementTree as ET

from review_1c_desktop import ROOT, ids, port, rc, wait, take_shot


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--proof", type=Path)
    parser.add_argument("--dark", action="store_true")
    parser.add_argument("--lang", choices=("en", "ru", "de"), default="en")
    parser.add_argument("--app", type=Path, help="Optional native offscreen QA driver")
    parser.add_argument("--guest", action="store_true",
                        help="OPT-IN: exercise an already qualified isolated guest-cloud backend; never run against an unapproved service")
    parser.add_argument("--guest-profile",choices=("de-2026","ru-2026"),default="de-2026")
    parser.add_argument("--verify-guest-save", action="store_true",
                        help="Also edit, reopen and restore one field in the new anonymous demo company")
    args = parser.parse_args()
    german = args.guest_profile == "de-2026"
    expected = 'Musterfirma GmbH (DEMO)' if german else 'ООО "Ромашка"'
    if args.verify_guest_save and not args.guest:
        parser.error("--verify-guest-save requires --guest")
    if args.guest and not args.app:
        parser.error("--guest requires an explicit qualified QA driver and its isolated cloud resource configuration")
    proof = args.proof.resolve() if args.proof else None
    if proof:
        proof.mkdir(parents=True, exist_ok=True)
    translations = {}
    if args.lang != "en":
        catalog = ET.parse(ROOT / f"build/share/ledger/locale/{args.lang}.xml")
        translations = {x.get("source"): x.text for x in catalog.findall("string")
                        if x.text and x.get("obsolete") != "true"}

    def tr(source):
        return translations.get(source, source)

    welcome, account, demo = map(tr, ("Welcome to Ledger", "Ledger account", "Open demo company"))
    controls = ids(ROOT / "build/generated/apps/ledger/ledger.h")
    app = args.app.resolve() if args.app else ROOT / "build/bin/test_ledger_cloud_startup_test"
    with tempfile.TemporaryDirectory(prefix="ledger-demo-route-") as directory:
        home = Path(directory)
        env = dict(os.environ, HOME=directory, CFFIXED_USER_HOME=directory,
                   XDG_CONFIG_HOME=directory)
        if not args.guest:
            # Exercise the real enabled forms without editing the shared build or contacting Appwrite.
            stage = home / "preview"
            (stage / "bin").mkdir(parents=True)
            (stage / "lib").symlink_to(app.parent.parent / "lib", target_is_directory=True)
            app = Path(shutil.copy2(app, stage / "bin"))
            share = stage / "share" / "ledger"
            share.mkdir(parents=True)
            built = ROOT / "build/share"
            (share.parent / "orion").symlink_to(built / "orion", target_is_directory=True)
            for item in (built / "ledger").iterdir():
                if item.name != "appwrite-v5.json":
                    (share / item.name).symlink_to(item, target_is_directory=item.is_dir())
            config = json.loads((built / "ledger/appwrite-v5.json").read_text())
            config.update(project_id="fixture-project", enabled=True, signup=True, public_demo=True,
                          reviewed_example=args.guest_profile,
                          reviewed_example_name=expected)
            (share / "appwrite-v5.json").write_text(json.dumps(config))
        p = port()
        with (home / "app.log").open("w") as log:
            mode = "--visual-guest-save" if args.verify_guest_save else "--visual-qa"
            proc = subprocess.Popen([str(app), mode, str(p), args.guest_profile, "--lang", args.lang] + (["--dark"] if args.dark else []), cwd=ROOT,
                                    env=env, stdout=log, stderr=log)
            try:
                def window(title):
                    # RC can accept a socket just before the UI registers its query handler.
                    for attempt in range(10):
                        try:
                            return wait(proc, "list_windows", p, title)
                        except RuntimeError as err:
                            if "no query handler" not in str(err) or attempt == 9:
                                raise
                            time.sleep(.1)

                def click(key, title):
                    return rc(p, f"click_ctrl {controls[key]} {title}")

                def screenshot(name):
                    if proof:
                        take_shot(p, proof / (name + ".png"))

                def rect(key, title):
                    response = rc(p, f"get_ctrl_rect {controls[key]} {title}")
                    return tuple(map(int, response.splitlines()[0].split()[1:]))

                def aligned(first, second, whole, title):
                    a, b, full = (rect(k, title) for k in (first, second, whole))
                    print(title, a, b, full)
                    assert a[1] == b[1] and a[2:] == b[2:], (a, b)
                    assert b[0] - a[0] - a[2] == 8, (a, b)
                    assert a[0] == full[0] and abs(b[0] + b[2] - full[0] - full[2]) <= 1, (a, b, full)

                window(welcome)
                screenshot("welcome")
                if not args.guest:
                    aligned("ID_STORAGE_PICK_LOGIN", "ID_STORAGE_PICK_SIGNUP",
                            "ID_STORAGE_PICK_DEMO", welcome)
                    click("ID_STORAGE_PICK_LOGIN", welcome)
                    window(account)
                    aligned("ID_STORAGE_AUTH_CANCEL", "ID_STORAGE_AUTH_SUBMIT",
                            "ID_STORAGE_AUTH_FIELDS", account)
                    assert rect("ID_STORAGE_AUTH_EMAIL", account)[::2] == rect("ID_STORAGE_AUTH_PASSWORD", account)[::2]
                    screenshot("signin")
                    click("ID_STORAGE_AUTH_SUBMIT", account)
                    hint = f'get_text {controls["ID_STORAGE_AUTH_HINT"]} {account}'
                    wait(proc, hint, p, tr("Enter your email address."))
                    rc(p, "type qa@example.invalid")
                    click("ID_STORAGE_AUTH_SUBMIT", account)
                    wait(proc, hint, p, tr("Enter your password."))
                    screenshot("signin-validation")
                    click("ID_STORAGE_AUTH_CANCEL", account)
                    window(welcome)
                    click("ID_STORAGE_PICK_SIGNUP", welcome)
                    window(account)
                    aligned("ID_STORAGE_AUTH_CANCEL", "ID_STORAGE_AUTH_SUBMIT",
                            "ID_STORAGE_AUTH_FIELDS", account)
                    assert rect("ID_STORAGE_AUTH_EMAIL", account)[::2] == rect("ID_STORAGE_AUTH_PASSWORD", account)[::2]
                    screenshot("signup")
                    # Initial focus must be email; Tab must move into the masked password
                    # field without appending to email. No submit/network with these values.
                    time.sleep(.15)
                    rc(p, "type qa@example.invalid")
                    email = f'get_text {controls["ID_STORAGE_AUTH_EMAIL"]} {account}'
                    password = f'get_text {controls["ID_STORAGE_AUTH_PASSWORD"]} {account}'
                    assert "qa@example.invalid" in rc(p, email)
                    rc(p, "key 9")
                    rc(p, "type qa-only")
                    assert rc(p, email).splitlines()[0] == "text qa@example.invalid"
                    assert rc(p, password).splitlines()[0] == "text "
                    rc(p, "key 27")
                    window(welcome)
                    assert not list(home.rglob("infobase.xml")), "Cancel must not create a book"
                click("ID_STORAGE_PICK_DEMO", welcome)
                window(demo)
                aligned("ID_DEMO_PICK_CANCEL", "ID_DEMO_PICK_OPEN",
                        "ID_DEMO_PICK_COMPANY", demo)
                logo = rect("ID_DEMO_PICK_LOGO", demo)
                notice = rect("ID_DEMO_PICK_NOTICE", demo)
                assert logo[2] == logo[3] and logo[1] + logo[3] < notice[1], (logo, notice)
                screenshot("demo-picker")
                selected = rc(p, f'get_text {controls["ID_DEMO_PICK_DATABASE"]} {demo}')
                assert expected in selected, selected
                country = rc(p, f'get_text {controls["ID_DEMO_PICK_COUNTRY"]} {demo}')
                assert ("Deutschland" if german else "Российская Федерация") in country, country
                if args.guest:
                    click("ID_DEMO_PICK_OPEN", demo)
                    # An explicitly enabled, qualified guest must proceed directly
                    # to the editable sample, never prompt for email/password.
                    deadline = time.monotonic() + 180
                    seen_progress = False
                    while time.monotonic() < deadline and proc.poll() is None:
                        try:
                            windows = rc(p, "list_windows", timeout=10)
                        except TimeoutError:
                            continue
                        assert account not in windows, "Guest path displayed credential dialog"
                        if tr("Ledger connection") in windows and not seen_progress:
                            seen_progress = True
                            screenshot("connecting")
                        if tr("Cannot open cloud book") in windows or tr("Cloud book not saved") in windows:
                            screenshot("cloud-error")
                            raise AssertionError("Guest cloud operation failed")
                        if tr("Home") in windows or "Главное" in windows or "Home" in windows:
                            if not args.verify_guest_save:
                                break
                            text = (home / "app.log").read_text(errors="replace")
                            if "Guest save and restore: PASS" in text:
                                print(f"Guest field saved, reopened and restored in {expected}.")
                                break
                        time.sleep(.25)
                    else:
                        summary = [line for line in (home / "app.log").read_text(errors="replace").splitlines()
                                   if line.startswith(("Guest reopen:", "Guest save and restore:", "Ledger visual QA:"))]
                        raise AssertionError(f"Guest did not complete the walkthrough. {summary}")
                    screenshot("cloud-demo-open")
                    print("Native online welcome → configured reviewed demo → anonymous cloud company; no credential prompt.")
                else:
                    click("ID_DEMO_PICK_CANCEL", demo)
                    windows = window(welcome)
                    assert account not in windows
                    print("Native online welcome → named demo → cancel → welcome, without credentials.")
                assert not list(home.rglob("infobase.xml")), "Online demo must never seed a local book"
                assert not (home / "Library/Application Support/CorePunch/ledger-demos").exists()
            finally:
                if proc.poll() is None:
                    try:
                        rc(p, "stop")
                        proc.wait(timeout=3)
                    except (OSError, RuntimeError, subprocess.TimeoutExpired):
                        proc.terminate()
                        proc.wait(timeout=5)


if __name__ == "__main__":
    main()
