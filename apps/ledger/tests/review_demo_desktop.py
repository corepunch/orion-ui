"""Native offscreen online-first onboarding and disabled cloud demo gate; no cloud requests.
Run after building test_ledger_cloud_startup_test; --proof optionally saves PNGs.
"""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile
import time

from review_1c_desktop import ROOT, ids, port, rc, wait, take_shot


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--proof", type=Path)
    parser.add_argument("--dark", action="store_true")
    parser.add_argument("--app", type=Path, help="Optional native offscreen QA driver")
    parser.add_argument("--guest", action="store_true",
                        help="OPT-IN: exercise an already qualified isolated guest-cloud backend; never run against an unapproved service")
    parser.add_argument("--guest-profile",choices=("de-2026","ru-2026"),default="de-2026")
    args = parser.parse_args()
    if args.guest and not args.app:
        parser.error("--guest requires an explicit qualified QA driver and its isolated cloud resource configuration")
    proof = args.proof.resolve() if args.proof else None
    if proof:
        proof.mkdir(parents=True, exist_ok=True)
    controls = ids(ROOT / "build/generated/apps/ledger/ledger.h")
    app = args.app.resolve() if args.app else ROOT / "build/bin/test_ledger_cloud_startup_test"
    with tempfile.TemporaryDirectory(prefix="ledger-demo-route-") as directory:
        home = Path(directory)
        env = dict(os.environ, HOME=directory, CFFIXED_USER_HOME=directory,
                   XDG_CONFIG_HOME=directory)
        p = port()
        with (home / "app.log").open("w") as log:
            proc = subprocess.Popen([str(app), "--visual-qa", str(p)] + (["--dark"] if args.dark else []), cwd=ROOT,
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

                window("Welcome to Ledger")
                aligned("ID_STORAGE_PICK_LOGIN", "ID_STORAGE_PICK_SIGNUP",
                        "ID_STORAGE_PICK_DEMO", "Welcome to Ledger")
                screenshot("welcome")
                click("ID_STORAGE_PICK_LOGIN", "Welcome to Ledger")
                window("Ledger account")
                aligned("ID_STORAGE_AUTH_CANCEL", "ID_STORAGE_AUTH_SUBMIT",
                        "ID_STORAGE_AUTH_FIELDS", "Ledger account")
                assert rect("ID_STORAGE_AUTH_EMAIL", "Ledger account")[::2] == rect("ID_STORAGE_AUTH_PASSWORD", "Ledger account")[::2]
                screenshot("signin")
                click("ID_STORAGE_AUTH_SUBMIT", "Ledger account")
                window("Welcome to Ledger")
                rc(p, "click_ctrl 2 Welcome to Ledger")
                window("Ledger account")
                click("ID_STORAGE_AUTH_CANCEL", "Ledger account")
                window("Welcome to Ledger")
                click("ID_STORAGE_PICK_SIGNUP", "Welcome to Ledger")
                window("Ledger account")
                aligned("ID_STORAGE_AUTH_CANCEL", "ID_STORAGE_AUTH_SUBMIT",
                        "ID_STORAGE_AUTH_FIELDS", "Ledger account")
                assert rect("ID_STORAGE_AUTH_EMAIL", "Ledger account")[::2] == rect("ID_STORAGE_AUTH_PASSWORD", "Ledger account")[::2]
                screenshot("signup")
                # Initial focus must be email; Tab must move into the masked password
                # field without appending to email. No submit/network with these values.
                time.sleep(.15)
                rc(p, "type qa@example.invalid")
                email = f'get_text {controls["ID_STORAGE_AUTH_EMAIL"]} Ledger account'
                password = f'get_text {controls["ID_STORAGE_AUTH_PASSWORD"]} Ledger account'
                assert "qa@example.invalid" in rc(p, email)
                rc(p, "key 9")
                rc(p, "type qa-only")
                assert rc(p, email).splitlines()[0] == "text qa@example.invalid"
                assert rc(p, password).splitlines()[0] == "text "
                rc(p, "key 27")
                window("Welcome to Ledger")
                assert not list(home.rglob("infobase.xml")), "Cancel must not create a book"
                click("ID_STORAGE_PICK_DEMO", "Welcome to Ledger")
                window("Open demo company")
                if args.guest:
                    aligned("ID_DEMO_PICK_CANCEL", "ID_DEMO_PICK_OPEN",
                            "ID_DEMO_PICK_DATABASE", "Open demo company")
                    screenshot("demo-picker")
                    selected = rc(p, f'get_text {controls["ID_DEMO_PICK_DATABASE"]} Open demo company')
                    expected = 'Musterfirma GmbH (DEMO)' if args.guest_profile=='de-2026' else 'ООО "Ромашка"'
                    assert expected in selected, selected
                    click("ID_DEMO_PICK_OPEN", "Open demo company")
                    # An explicitly enabled, qualified guest must proceed directly
                    # to the editable sample, never prompt for email/password.
                    deadline = time.monotonic() + 180
                    while time.monotonic() < deadline and proc.poll() is None:
                        windows = rc(p, "list_windows")
                        assert "Ledger account" not in windows, "Guest path displayed credential dialog"
                        if "Главное" in windows or "Home" in windows:
                            break
                        time.sleep(.1)
                    else:
                        raise AssertionError("Guest did not open the cloud sample")
                    screenshot("cloud-demo-open")
                    print("Native online welcome → configured reviewed demo → anonymous cloud company; no credential prompt.")
                else:
                    windows = window("Open demo company")
                    assert "Ledger account" not in windows
                    time.sleep(.2)
                    assert "No reviewed cloud demo is configured" in rc(p, "get_text 1 Open demo company")
                    screenshot("cloud-demo-unavailable")
                    rc(p, "click_ctrl 2 Open demo company")
                    window("Welcome to Ledger")
                    print("Native online welcome → unavailable (no false local sample choices) → welcome; no credential prompt.")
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
